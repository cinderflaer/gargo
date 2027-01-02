/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// HttpLog.h should generally be included first
#include "HttpLog.h"

// Log on level :5, instead of default :4.
#undef LOG
#define LOG(args) LOG5(args)
#undef LOG_ENABLED
#define LOG_ENABLED() LOG5_ENABLED()

#include <algorithm>
#include <utility>

#include "ConnectionHandle.h"
#include "ETWTools.h"
#include "HttpConnectionUDP.h"
#include "NullHttpTransaction.h"
#include "SpeculativeTransaction.h"
#include "mozilla/Components.h"
#include "mozilla/PerfStats.h"
#include "mozilla/ProfilerMarkers.h"
#include "mozilla/SpinEventLoopUntil.h"
#include "mozilla/StaticPrefs_network.h"
#include "mozilla/glean/NetwerkMetrics.h"
#include "mozilla/glean/NetwerkProtocolHttpMetrics.h"
#include "mozilla/net/DNS.h"
#include "mozilla/net/DashboardTypes.h"
#include "nsCOMPtr.h"
#include "nsHttpConnectionMgr.h"
#include "nsHttpHandler.h"
#include "nsIClassOfService.h"
#include "nsIDNSByTypeRecord.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif
#include "nsIDNSListener.h"
#include "nsIDNSRecord.h"
#include "nsIDNSService.h"
#include "nsIHttpChannelInternal.h"
#include "nsIPipe.h"
#include "nsIRequestContext.h"
#include "nsISocketTransport.h"
#include "nsISocketTransportService.h"
#include "nsITransport.h"
#include "nsIXPConnect.h"
#include "nsInterfaceRequestorAgg.h"
#include "nsNetCID.h"
#include "nsNetSegmentUtils.h"
#include "nsNetUtil.h"
#include "nsQueryObject.h"
#include "nsSocketTransportService2.h"
#include "nsStreamUtils.h"

using namespace mozilla;

namespace geckoprofiler::markers {

struct UrlMarker : public BaseMarkerType<UrlMarker> {
  static constexpr const char* Name = "Url";
  // "SpeculativeConnect", "DispatchTransaction" and "ProcessNewTransaction"
  // only differ by their name.
  static constexpr bool ETWStoreName = true;
  using MS = MarkerSchema;
  static constexpr MS::Location Locations[] = {
      MS::Location::MarkerChart,
      MS::Location::MarkerTable,
  };
  static constexpr MS::PayloadField PayloadFields[] = {
      {"url", MS::InputType::CString, nullptr, MS::Format::Url},
      {"duration", MS::InputType::TimeDuration, "Duration",
       MS::Format::Duration},
      // Bug 1618687 - Use channelId to segment "Waiting for Socket Thread".
      {"channelId", MS::InputType::Uint64, nullptr, MS::Format::Integer},
  };
  static constexpr const char* TableLabel = "{marker.data.url}";
  static void StreamJSONMarkerData(
      mozilla::baseprofiler::SpliceableJSONWriter& aWriter,
      const mozilla::ProfilerString8View& aURL, const TimeDuration& aDuration,
      uint64_t aChannelId) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr_has_url_len(static_cast<uint64_t>(aURL.Length()))) {
      aWriter.StringProperty("url", aURL);
    }
    if (fb_http_cmgr_duration_nonzero(aDuration.IsZero() ? 1u : 0u)) {
      aWriter.DoubleProperty("duration", aDuration.ToMilliseconds());
    }
#else
    if (aURL.Length() != 0) {
      aWriter.StringProperty("url", aURL);
    }
    if (!aDuration.IsZero()) {
      aWriter.DoubleProperty("duration", aDuration.ToMilliseconds());
    }
#endif
    aWriter.IntProperty("channelId", static_cast<int64_t>(aChannelId));
  }

  // TODO: Remove once bug 2071910 is fixed.
  static void TranslateMarkerInputToSchema(
      void* aContext, const mozilla::ProfilerString8View& aURL,
      const TimeDuration& aDuration, uint64_t aChannelId) {
    ETW::OutputMarkerSchema(aContext, UrlMarker{}, aURL, aDuration, aChannelId);
  }
};

}  // namespace geckoprofiler::markers

namespace mozilla::net {

//-----------------------------------------------------------------------------

NS_IMPL_ISUPPORTS(nsHttpConnectionMgr, nsIObserver, nsINamed)

//-----------------------------------------------------------------------------

nsHttpConnectionMgr::nsHttpConnectionMgr() {
  LOG(("Creating nsHttpConnectionMgr @%p\n", this));
}

nsHttpConnectionMgr::~nsHttpConnectionMgr() {
  LOG(("Destroying nsHttpConnectionMgr @%p\n", this));
  MOZ_ASSERT(mCoalescingHash.Count() == 0);
  if (mTimeoutTick) mTimeoutTick->Cancel();
}

nsresult nsHttpConnectionMgr::EnsureSocketThreadTarget() {
  if (mIsShuttingDown) return NS_OK;

  nsCOMPtr<nsIEventTarget> sts;
  nsCOMPtr<nsIIOService> ioService = components::IO::Service();
  if (ioService) {
    nsCOMPtr<nsISocketTransportService> realSTS =
        components::SocketTransport::Service();
    sts = do_QueryInterface(realSTS);
  }

  auto lock = mSocketThreadTarget.Lock();

  // do nothing if already initialized or if we've shut down
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr_ensure_sts_skip(*lock ? 1u : 0u, mIsShuttingDown ? 1u : 0u)) {
    return NS_OK;
  }

  *lock = sts;

  return static_cast<nsresult>(fb_http_cmgr_sts_result(
      sts ? 1u : 0u, static_cast<int32_t>(NS_OK),
      static_cast<int32_t>(NS_ERROR_NOT_AVAILABLE)));
#else
  if (*lock || mIsShuttingDown) return NS_OK;

  *lock = sts;

  return sts ? NS_OK : NS_ERROR_NOT_AVAILABLE;
#endif
}

nsresult nsHttpConnectionMgr::Init(
    uint16_t maxUrgentExcessiveConns, uint16_t maxConns,
    uint16_t maxPersistConnsPerHost, uint16_t maxPersistConnsPerProxy,
    uint16_t maxRequestDelay, bool throttleEnabled, uint32_t throttleSuspendFor,
    uint32_t throttleResumeFor, uint32_t throttleHoldTime,
    uint32_t throttleMaxTime, bool beConservativeForProxy) {
  LOG(("nsHttpConnectionMgr::Init\n"));

  mMaxUrgentExcessiveConns = maxUrgentExcessiveConns;
  mMaxConns = maxConns;
  mMaxPersistConnsPerHost = maxPersistConnsPerHost;
  mMaxPersistConnsPerProxy = maxPersistConnsPerProxy;
  mMaxRequestDelay = maxRequestDelay;

  mThrottleEnabled = throttleEnabled;
  mThrottleSuspendFor = throttleSuspendFor;
  mThrottleResumeFor = throttleResumeFor;
  mThrottleHoldTime = throttleHoldTime;
  mThrottleMaxTime = TimeDuration::FromMilliseconds(throttleMaxTime);

  mBeConservativeForProxy = beConservativeForProxy;

  mIsShuttingDown = false;

  return EnsureSocketThreadTarget();
}

class BoolWrapper : public ARefBase {
 public:
  BoolWrapper() = default;
  NS_INLINE_DECL_THREADSAFE_REFCOUNTING(BoolWrapper, override)

 public:  // intentional!
  bool mBool{false};

 private:
  virtual ~BoolWrapper() = default;
};

class ConnEvent : public Runnable, public nsIRunnablePriority {
 public:
  ConnEvent(nsHttpConnectionMgr* mgr, nsConnEventHandler handler,
            int32_t iparam, ARefBase* vparam, uint32_t priority)
      : Runnable("net::ConnEvent"),
        mMgr(mgr),
        mHandler(handler),
        mIParam(iparam),
        mVParam(vparam),
        mPriority(priority) {}

  NS_DECL_ISUPPORTS_INHERITED
  NS_DECL_NSIRUNNABLEPRIORITY

  NS_IMETHOD Run() override {
    (mMgr->*mHandler)(mIParam, mVParam);
    return NS_OK;
  }

 private:
  virtual ~ConnEvent() = default;

  RefPtr<nsHttpConnectionMgr> mMgr;
  nsConnEventHandler mHandler;
  int32_t mIParam;
  RefPtr<ARefBase> mVParam;
  uint32_t mPriority;
};

NS_IMPL_ISUPPORTS_INHERITED(ConnEvent, Runnable, nsIRunnablePriority)

NS_IMETHODIMP
ConnEvent::GetPriority(uint32_t* aPriority) {
  *aPriority = mPriority;
  return NS_OK;
}

nsresult nsHttpConnectionMgr::Shutdown() {
  LOG(("nsHttpConnectionMgr::Shutdown\n"));

  RefPtr<BoolWrapper> shutdownWrapper = new BoolWrapper();
  nsCOMPtr<nsIEventTarget> target;
  {
    auto lock = mSocketThreadTarget.Lock();

    // do nothing if already shutdown
#ifdef MOZ_FIREBLOOD_GECKO
    if (!fb_http_cmgr_is_shutdown_ready(*lock ? 1u : 0u)) {
      return NS_OK;
    }
#else
    if (!*lock) return NS_OK;
#endif

    // Copy the target, then clear it to prevent further PostEvent calls from
    // succeeding.  This is how we indicate that we are shutting down.
    target = *lock;
    mIsShuttingDown = true;
    *lock = nullptr;
  }

  nsCOMPtr<nsIRunnable> event =
      new ConnEvent(this, &nsHttpConnectionMgr::OnMsgShutdown, 0,
                    shutdownWrapper, nsIRunnablePriority::PRIORITY_NORMAL);
  nsresult rv = target->Dispatch(event, NS_DISPATCH_NORMAL);

  if (NS_FAILED(rv)) {
    NS_WARNING("unable to post SHUTDOWN message");
    return rv;
  }

  // wait for shutdown event to complete
  SpinEventLoopUntil("nsHttpConnectionMgr::Shutdown"_ns,
                     [&, shutdownWrapper]() { return shutdownWrapper->mBool; });

  return NS_OK;
}

nsresult nsHttpConnectionMgr::PostEvent(nsConnEventHandler handler,
                                        int32_t iparam, ARefBase* vparam,
                                        uint32_t priority) {
  (void)EnsureSocketThreadTarget();

  nsCOMPtr<nsIEventTarget> target;
  {
    auto lock = mSocketThreadTarget.Lock();
    target = *lock;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_http_cmgr_can_post_event(target ? 1u : 0u)) {
#else
  if (!target) {
#endif
    NS_WARNING("cannot post event if not initialized");
    return NS_ERROR_NOT_INITIALIZED;
  }

  nsCOMPtr<nsIRunnable> event =
      new ConnEvent(this, handler, iparam, vparam, priority);
  return target->Dispatch(event, NS_DISPATCH_NORMAL);
}

void nsHttpConnectionMgr::PruneDeadConnectionsAfter(uint32_t timeInSeconds) {
  LOG(("nsHttpConnectionMgr::PruneDeadConnectionsAfter\n"));

  if (!mTimer) mTimer = NS_NewTimer();

  // failure to create a timer is not a fatal error, but idle connections
  // will not be cleaned up until we try to use them.
  if (mTimer) {
#ifdef MOZ_FIREBLOOD_GECKO
    mTimeOfNextWakeUp = fb_http_cmgr_next_wakeup_sec(
        static_cast<uint64_t>(timeInSeconds),
        static_cast<uint64_t>(NowInSeconds()));
    mTimer->Init(this, fb_http_cmgr_prune_delay_ms(timeInSeconds),
                 nsITimer::TYPE_ONE_SHOT);
#else
    mTimeOfNextWakeUp = timeInSeconds + NowInSeconds();
    mTimer->Init(this, timeInSeconds * 1000, nsITimer::TYPE_ONE_SHOT);
#endif
  } else {
    NS_WARNING("failed to create: timer for pruning the dead connections!");
  }
}

void nsHttpConnectionMgr::ConditionallyStopPruneDeadConnectionsTimer() {
  // Leave the timer in place if there are connections that potentially
  // need management
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t h2En =
      (!mNumIdleConns && mNumActiveConns &&
       StaticPrefs::network_http_http2_enabled())
          ? 1u
          : 0u;
  if (fb_http_cmgr_keep_prune_timer(mNumIdleConns, mNumActiveConns, h2En)) {
    return;
  }
#else
  if (mNumIdleConns ||
      (mNumActiveConns && StaticPrefs::network_http_http2_enabled())) {
    return;
  }
#endif

  LOG(("nsHttpConnectionMgr::StopPruneDeadConnectionsTimer\n"));

  // Reset mTimeOfNextWakeUp so that we can find a new shortest value.
  mTimeOfNextWakeUp = UINT64_MAX;
  if (mTimer) {
    mTimer->Cancel();
    mTimer = nullptr;
  }
}

void nsHttpConnectionMgr::ConditionallyStopTimeoutTick() {
  LOG(
      ("nsHttpConnectionMgr::ConditionallyStopTimeoutTick "
       "armed=%d active=%d\n",
       mTimeoutTickArmed, mNumActiveConns));

#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_http_cmgr_stop_timeout_tick(mTimeoutTickArmed ? 1u : 0u,
                                      mNumActiveConns)) {
    return;
  }
#else
  if (!mTimeoutTickArmed) return;

  if (mNumActiveConns) return;
#endif

  LOG(("nsHttpConnectionMgr::ConditionallyStopTimeoutTick stop==true\n"));

  mTimeoutTick->Cancel();
  mTimeoutTickArmed = false;
}

//-----------------------------------------------------------------------------
// nsHttpConnectionMgr::nsINamed
//-----------------------------------------------------------------------------

NS_IMETHODIMP
nsHttpConnectionMgr::GetName(nsACString& aName) {
  aName.AssignLiteral("nsHttpConnectionMgr");
  return NS_OK;
}

//-----------------------------------------------------------------------------
// nsHttpConnectionMgr::nsIObserver
//-----------------------------------------------------------------------------

NS_IMETHODIMP
nsHttpConnectionMgr::Observe(nsISupports* subject, const char* topic,
                             const char16_t* data) {
  LOG(("nsHttpConnectionMgr::Observe [topic=\"%s\"]\n", topic));

  if (0 == strcmp(topic, NS_TIMER_CALLBACK_TOPIC)) {
    nsCOMPtr<nsITimer> timer = do_QueryInterface(subject);
#ifdef MOZ_FIREBLOOD_GECKO
    const int32_t timerKind = fb_http_cmgr_observe_timer_kind(
        timer == mTimer ? 1u : 0u, timer == mTimeoutTick ? 1u : 0u,
        timer == mTrafficTimer ? 1u : 0u, timer == mThrottleTicker ? 1u : 0u,
        timer == mDelayedResumeReadTimer ? 1u : 0u);
    if (timerKind == 1) {
      (void)PruneDeadConnections();
    } else if (timerKind == 2) {
      TimeoutTick();
    } else if (timerKind == 3) {
      (void)PruneNoTraffic();
    } else if (timerKind == 4) {
      ThrottlerTick();
    } else if (timerKind == 5) {
      ResumeBackgroundThrottledTransactions();
    } else {
      MOZ_ASSERT(false, "unexpected timer-callback");
      LOG(("Unexpected timer object\n"));
      return NS_ERROR_UNEXPECTED;
    }
#else
    if (timer == mTimer) {
      (void)PruneDeadConnections();
    } else if (timer == mTimeoutTick) {
      TimeoutTick();
    } else if (timer == mTrafficTimer) {
      (void)PruneNoTraffic();
    } else if (timer == mThrottleTicker) {
      ThrottlerTick();
    } else if (timer == mDelayedResumeReadTimer) {
      ResumeBackgroundThrottledTransactions();
    } else {
      MOZ_ASSERT(false, "unexpected timer-callback");
      LOG(("Unexpected timer object\n"));
      return NS_ERROR_UNEXPECTED;
    }
#endif
  }

  return NS_OK;
}

//-----------------------------------------------------------------------------

nsresult nsHttpConnectionMgr::AddTransaction(HttpTransactionShell* trans,
                                             int32_t priority) {
  LOG(("nsHttpConnectionMgr::AddTransaction [trans=%p %d]\n", trans, priority));
  // Make sure a transaction is not in a pending queue.
  CheckTransInPendingQueue(trans->AsHttpTransaction());
  nsHttpTransaction* httpTrans = trans->AsHttpTransaction();
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t runnablePriority = fb_http_cmgr_tx_runnable_prio(
      (httpTrans && httpTrans->IsTRRTransaction()) ? 1u : 0u,
      nsIRunnablePriority::PRIORITY_NORMAL,
      nsIRunnablePriority::PRIORITY_MEDIUMHIGH);
#else
  uint32_t runnablePriority = nsIRunnablePriority::PRIORITY_NORMAL;
  if (httpTrans && httpTrans->IsTRRTransaction()) {
    runnablePriority = nsIRunnablePriority::PRIORITY_MEDIUMHIGH;
  }
#endif
  return PostEvent(&nsHttpConnectionMgr::OnMsgNewTransaction, priority,
                   trans->AsHttpTransaction(), runnablePriority);
}

class NewTransactionData : public ARefBase {
 public:
  NewTransactionData(nsHttpTransaction* trans, int32_t priority,
                     nsHttpTransaction* transWithStickyConn)
      : mTrans(trans),
        mPriority(priority),
        mTransWithStickyConn(transWithStickyConn) {}

  NS_INLINE_DECL_THREADSAFE_REFCOUNTING(NewTransactionData, override)

  RefPtr<nsHttpTransaction> mTrans;
  int32_t mPriority;
  RefPtr<nsHttpTransaction> mTransWithStickyConn;

 private:
  virtual ~NewTransactionData() = default;
};

nsresult nsHttpConnectionMgr::AddTransactionWithStickyConn(
    HttpTransactionShell* trans, int32_t priority,
    HttpTransactionShell* transWithStickyConn) {
  LOG(
      ("nsHttpConnectionMgr::AddTransactionWithStickyConn "
       "[trans=%p %d transWithStickyConn=%p]\n",
       trans, priority, transWithStickyConn));
  // Make sure a transaction is not in a pending queue.
  CheckTransInPendingQueue(trans->AsHttpTransaction());

  RefPtr<NewTransactionData> data =
      new NewTransactionData(trans->AsHttpTransaction(), priority,
                             transWithStickyConn->AsHttpTransaction());
  uint32_t runnablePriority = nsIRunnablePriority::PRIORITY_NORMAL;
  nsHttpTransaction* httpTrans = trans->AsHttpTransaction();
  if (httpTrans && httpTrans->IsTRRTransaction()) {
    runnablePriority = nsIRunnablePriority::PRIORITY_MEDIUMHIGH;
  }
  return PostEvent(&nsHttpConnectionMgr::OnMsgNewTransactionWithStickyConn, 0,
                   data, runnablePriority);
}

nsresult nsHttpConnectionMgr::RescheduleTransaction(HttpTransactionShell* trans,
                                                    int32_t priority) {
  LOG(("nsHttpConnectionMgr::RescheduleTransaction [trans=%p %d]\n", trans,
       priority));
  uint32_t runnablePriority = nsIRunnablePriority::PRIORITY_NORMAL;
  nsHttpTransaction* httpTrans = trans->AsHttpTransaction();
  if (httpTrans && httpTrans->IsTRRTransaction()) {
    runnablePriority = nsIRunnablePriority::PRIORITY_MEDIUMHIGH;
  }
  return PostEvent(&nsHttpConnectionMgr::OnMsgReschedTransaction, priority,
                   trans->AsHttpTransaction(), runnablePriority);
}

void nsHttpConnectionMgr::UpdateClassOfServiceOnTransaction(
    HttpTransactionShell* trans, const ClassOfService& classOfService) {
  LOG(
      ("nsHttpConnectionMgr::UpdateClassOfServiceOnTransaction [trans=%p "
       "classOfService flags=%" PRIu32 " inc=%d]\n",
       trans, static_cast<uint32_t>(classOfService.Flags()),
       classOfService.Incremental()));

  (void)EnsureSocketThreadTarget();

  nsCOMPtr<nsIEventTarget> target;
  {
    auto lock = mSocketThreadTarget.Lock();
    target = *lock;
  }

  if (!target) {
    NS_WARNING("cannot post event if not initialized");
    return;
  }

  RefPtr<nsHttpConnectionMgr> self(this);
  (void)target->Dispatch(NS_NewRunnableFunction(
      "nsHttpConnectionMgr::CallUpdateClassOfServiceOnTransaction",
      [cos{classOfService}, self{std::move(self)}, trans = RefPtr{trans}]() {
        self->OnMsgUpdateClassOfServiceOnTransaction(
            cos, trans->AsHttpTransaction());
      }));
}

nsresult nsHttpConnectionMgr::CancelTransaction(HttpTransactionShell* trans,
                                                nsresult reason) {
  LOG(("nsHttpConnectionMgr::CancelTransaction [trans=%p reason=%" PRIx32 "]\n",
       trans, static_cast<uint32_t>(reason)));
  return PostEvent(&nsHttpConnectionMgr::OnMsgCancelTransaction,
                   static_cast<int32_t>(reason), trans->AsHttpTransaction());
}

nsresult nsHttpConnectionMgr::PruneDeadConnections() {
  return PostEvent(&nsHttpConnectionMgr::OnMsgPruneDeadConnections);
}

//
// Called after a timeout. Check for active connections that have had no
// traffic since they were "marked" and nuke them.
nsresult nsHttpConnectionMgr::PruneNoTraffic() {
  LOG(("nsHttpConnectionMgr::PruneNoTraffic\n"));
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  mPruningNoTraffic = true;
  return PostEvent(&nsHttpConnectionMgr::OnMsgPruneNoTraffic);
}

nsresult nsHttpConnectionMgr::VerifyTraffic() {
  LOG(("nsHttpConnectionMgr::VerifyTraffic\n"));
  return PostEvent(&nsHttpConnectionMgr::OnMsgVerifyTraffic);
}

nsresult nsHttpConnectionMgr::DoShiftReloadConnectionCleanup() {
  return PostEvent(&nsHttpConnectionMgr::OnMsgDoShiftReloadConnectionCleanup, 0,
                   nullptr);
}

nsresult nsHttpConnectionMgr::DoShiftReloadConnectionCleanupWithConnInfo(
    nsHttpConnectionInfo* aCI) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_http_cmgr_has_conn_info(aCI ? 1u : 0u)) {
#else
  if (!aCI) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  RefPtr<nsHttpConnectionInfo> ci = aCI;
  return PostEvent(&nsHttpConnectionMgr::OnMsgDoShiftReloadConnectionCleanup, 0,
                   ci);
}

nsresult nsHttpConnectionMgr::CloseAllIdleConnections() {
  return PostEvent(&nsHttpConnectionMgr::OnMsgDoShiftReloadConnectionCleanup, 1,
                   nullptr);
}

nsresult nsHttpConnectionMgr::DoSingleConnectionCleanup(
    nsHttpConnectionInfo* aCI, uint32_t aPriority) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_http_cmgr_has_conn_info(aCI ? 1u : 0u)) {
#else
  if (!aCI) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  RefPtr<nsHttpConnectionInfo> ci = aCI;
  return PostEvent(&nsHttpConnectionMgr::OnMsgDoSingleConnectionCleanup, 0, ci,
                   aPriority);
}

class SpeculativeConnectArgs : public ARefBase {
 public:
  SpeculativeConnectArgs() = default;
  NS_INLINE_DECL_THREADSAFE_REFCOUNTING(SpeculativeConnectArgs, override)

 public:  // intentional!
  RefPtr<SpeculativeTransaction> mTrans;

  bool mFetchHTTPSRR{false};

 private:
  virtual ~SpeculativeConnectArgs() = default;
  NS_DECL_OWNINGTHREAD
};

nsresult nsHttpConnectionMgr::SpeculativeConnect(
    nsHttpConnectionInfo* ci, nsIInterfaceRequestor* callbacks, uint32_t caps,
    SpeculativeTransaction* aTransaction, bool aFetchHTTPSRR) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr_need_psm_init(IsNeckoChild() ? 1u : 0u,
                                 NS_IsMainThread() ? 1u : 0u)) {
#else
  if (!IsNeckoChild() && NS_IsMainThread()) {
#endif
    // HACK: make sure PSM gets initialized on the main thread.
    net_EnsurePSMInit();
  }

  LOG(("nsHttpConnectionMgr::SpeculativeConnect [ci=%s]\n",
       ci->HashKey().get()));

  nsCOMPtr<nsISpeculativeConnectionOverrider> overrider =
      do_GetInterface(callbacks);

  bool allow1918 = overrider ? overrider->GetAllow1918() : false;

  // Hosts that are Local IP Literals should not be speculatively
  // connected - Bug 853423.
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t isLocal =
      (!allow1918 && ci && ci->HostIsLocalIPLiteral()) ? 1u : 0u;
  if (fb_http_cmgr_spec_refuse_local(allow1918 ? 1u : 0u, ci ? 1u : 0u,
                                     isLocal)) {
#else
  if ((!allow1918) && ci && ci->HostIsLocalIPLiteral()) {
#endif
    LOG(
        ("nsHttpConnectionMgr::SpeculativeConnect skipping RFC1918 "
         "address [%s]",
         ci->Origin()));
    return NS_OK;
  }

  nsAutoCString url(ci->EndToEndSSL() ? "https://"_ns : "http://"_ns);
  url += ci->GetOrigin();
  PROFILER_MARKER("SpeculativeConnect", NETWORK, {}, UrlMarker, url,
                  TimeDuration::Zero(), 0);

  RefPtr<SpeculativeConnectArgs> args = new SpeculativeConnectArgs();

  // Wrap up the callbacks and the target to ensure they're released on the
  // target thread properly.
  nsCOMPtr<nsIInterfaceRequestor> wrappedCallbacks;
  NS_NewInterfaceRequestorAggregation(callbacks, nullptr,
                                      getter_AddRefs(wrappedCallbacks));

#ifdef MOZ_FIREBLOOD_GECKO
  caps = fb_http_cmgr_spec_caps(caps, ci->GetAnonymous() ? 1u : 0u,
                                NS_HTTP_LOAD_ANONYMOUS, NS_HTTP_ERROR_SOFTLY);
#else
  caps |= ci->GetAnonymous() ? NS_HTTP_LOAD_ANONYMOUS : 0;
  caps |= NS_HTTP_ERROR_SOFTLY;
#endif
  args->mTrans = aTransaction
                     ? aTransaction
                     : new SpeculativeTransaction(ci, wrappedCallbacks, caps);
  args->mFetchHTTPSRR = aFetchHTTPSRR;

  if (overrider) {
    args->mTrans->SetParallelSpeculativeConnectLimit(
        overrider->GetParallelSpeculativeConnectLimit());
    args->mTrans->SetIgnoreIdle(overrider->GetIgnoreIdle());
    args->mTrans->SetAllow1918(overrider->GetAllow1918());
  }

  return PostEvent(&nsHttpConnectionMgr::OnMsgSpeculativeConnect, 0, args);
}

nsresult nsHttpConnectionMgr::GetSocketThreadTarget(nsIEventTarget** target) {
  (void)EnsureSocketThreadTarget();

  auto lock = mSocketThreadTarget.Lock();
  nsCOMPtr<nsIEventTarget> temp(*lock);
  temp.forget(target);
  return NS_OK;
}

nsresult nsHttpConnectionMgr::ReclaimConnection(HttpConnectionBase* conn) {
  LOG(("nsHttpConnectionMgr::ReclaimConnection [conn=%p]\n", conn));

  (void)EnsureSocketThreadTarget();

  nsCOMPtr<nsIEventTarget> target;
  {
    auto lock = mSocketThreadTarget.Lock();
    target = *lock;
  }

  if (!target) {
    NS_WARNING("cannot post event if not initialized");
    return NS_ERROR_NOT_INITIALIZED;
  }

  RefPtr<HttpConnectionBase> connRef(conn);
  RefPtr<nsHttpConnectionMgr> self(this);
  return target->Dispatch(NS_NewRunnableFunction(
      "nsHttpConnectionMgr::CallReclaimConnection",
      [conn{std::move(connRef)}, self{std::move(self)}]() {
        self->OnMsgReclaimConnection(conn);
      }));
}

// A structure used to marshall 6 pointers across the various necessary
// threads to complete an HTTP upgrade.
class nsCompleteUpgradeData : public ARefBase {
 public:
  nsCompleteUpgradeData(nsHttpTransaction* aTrans,
                        nsIHttpUpgradeListener* aListener, bool aJsWrapped)
      : mTrans(aTrans), mUpgradeListener(aListener), mJsWrapped(aJsWrapped) {}

  NS_INLINE_DECL_THREADSAFE_REFCOUNTING(nsCompleteUpgradeData, override)

  RefPtr<nsHttpTransaction> mTrans;
  nsCOMPtr<nsIHttpUpgradeListener> mUpgradeListener;

  nsCOMPtr<nsISocketTransport> mSocketTransport;
  nsCOMPtr<nsIAsyncInputStream> mSocketIn;
  nsCOMPtr<nsIAsyncOutputStream> mSocketOut;

  bool mJsWrapped;

 private:
  virtual ~nsCompleteUpgradeData() {
    NS_ReleaseOnMainThread("nsCompleteUpgradeData.mUpgradeListener",
                           mUpgradeListener.forget());
  }
};

nsresult nsHttpConnectionMgr::CompleteUpgrade(
    HttpTransactionShell* aTrans, nsIHttpUpgradeListener* aUpgradeListener) {
  // test if aUpgradeListener is a wrapped JsObject
  nsCOMPtr<nsIXPConnectWrappedJS> wrapper = do_QueryInterface(aUpgradeListener);

  bool wrapped = !!wrapper;

  RefPtr<nsCompleteUpgradeData> data = new nsCompleteUpgradeData(
      aTrans->AsHttpTransaction(), aUpgradeListener, wrapped);
  return PostEvent(&nsHttpConnectionMgr::OnMsgCompleteUpgrade, 0, data);
}

nsresult nsHttpConnectionMgr::UpdateParam(nsParamName name, uint16_t value) {
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t param = fb_http_cmgr_pack_param(static_cast<uint32_t>(name),
                                           static_cast<uint32_t>(value));
#else
  uint32_t param = (uint32_t(name) << 16) | uint32_t(value);
#endif
  return PostEvent(&nsHttpConnectionMgr::OnMsgUpdateParam,
                   static_cast<int32_t>(param), nullptr);
}

void nsHttpConnectionMgr::ProcessPendingQForEntry(ConnectionEntry* aEntry) {
  LOG(("nsHttpConnectionMgr::ProcessPendingQForEntry [aEntry=%p]\n", aEntry));

#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_http_cmgr_should_schedule_pq(aEntry->mPendingQProcessingScheduled ? 1u
                                                                            : 0u)) {
#else
  if (aEntry->mPendingQProcessingScheduled) {
#endif
    return;
  }
  aEntry->mPendingQProcessingScheduled = true;

  RefPtr<ConnectionEntry> entry = aEntry;
  DispatchToCurrent(NS_NewRunnableFunction(
      "nsHttpConnectionMgr::ProcessPendingQForEntry",
      [self = RefPtr{this}, entry]() {
        entry->mPendingQProcessingScheduled = false;
        if (!self->ProcessPendingQForEntry(entry, false)) {
          // if we reach here, it means that we couldn't dispatch a transaction
          // for the specified connection info.  walk the connection table...
          for (const auto& ent : self->mCT.Values()) {
            if (ent.get() != entry.get() &&
                self->ProcessPendingQForEntry(ent.get(), false)) {
              break;
            }
          }
        }
      }));
}

nsresult nsHttpConnectionMgr::ProcessPendingQ(nsHttpConnectionInfo* aCI) {
  LOG(("nsHttpConnectionMgr::ProcessPendingQ [ci=%s]\n", aCI->HashKey().get()));
  RefPtr<nsHttpConnectionInfo> ci;
  if (aCI) {
    ci = aCI;
  }
  return PostEvent(&nsHttpConnectionMgr::OnMsgProcessPendingQ, 0, ci);
}

nsresult nsHttpConnectionMgr::ProcessPendingQ() {
  LOG(("nsHttpConnectionMgr::ProcessPendingQ [All CI]\n"));
  return PostEvent(&nsHttpConnectionMgr::OnMsgProcessPendingQ, 0, nullptr);
}

void nsHttpConnectionMgr::OnMsgUpdateRequestTokenBucket(int32_t,
                                                        ARefBase* param) {
  EventTokenBucket* tokenBucket = static_cast<EventTokenBucket*>(param);
  gHttpHandler->SetRequestTokenBucket(tokenBucket);
}

nsresult nsHttpConnectionMgr::UpdateRequestTokenBucket(
    EventTokenBucket* aBucket) {
  // Call From main thread when a new EventTokenBucket has been made in order
  // to post the new value to the socket thread.
  return PostEvent(&nsHttpConnectionMgr::OnMsgUpdateRequestTokenBucket, 0,
                   aBucket);
}

nsresult nsHttpConnectionMgr::ClearConnectionHistory() {
  return PostEvent(&nsHttpConnectionMgr::OnMsgClearConnectionHistory, 0,
                   nullptr);
}

void nsHttpConnectionMgr::OnMsgClearConnectionHistory(int32_t,
                                                      ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  LOG(("nsHttpConnectionMgr::OnMsgClearConnectionHistory"));

  for (auto iter = mCT.Iter(); !iter.Done(); iter.Next()) {
    RefPtr<ConnectionEntry> ent = iter.Data();
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr_should_evict_entry(ent->IsEmpty() ? 1u : 0u)) {
#else
    if (ent->IsEmpty()) {
#endif
      mPendingQEntries.Remove(ent.get());
      iter.Remove();
    }
  }
}

nsresult nsHttpConnectionMgr::CloseIdleConnection(nsHttpConnection* conn) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::CloseIdleConnection %p conn=%p", this, conn));

#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t hasCI = conn->ConnectionInfo() ? 1u : 0u;
  ConnectionEntry* ent =
      hasCI ? mCT.GetWeak(conn->ConnectionInfo()->HashKey()) : nullptr;
  const uint32_t hasEnt = ent ? 1u : 0u;
  const uint32_t closeOk =
      (hasEnt && NS_SUCCEEDED(ent->CloseIdleConnection(conn))) ? 1u : 0u;
  if (!fb_http_cmgr_close_idle_guard(hasCI, hasEnt, closeOk)) {
    return NS_ERROR_UNEXPECTED;
  }
#else
  if (!conn->ConnectionInfo()) {
    return NS_ERROR_UNEXPECTED;
  }

  ConnectionEntry* ent = mCT.GetWeak(conn->ConnectionInfo()->HashKey());

  if (!ent || NS_FAILED(ent->CloseIdleConnection(conn))) {
    return NS_ERROR_UNEXPECTED;
  }
#endif

  return NS_OK;
}

nsresult nsHttpConnectionMgr::RemoveIdleConnection(nsHttpConnection* conn) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  LOG(("nsHttpConnectionMgr::RemoveIdleConnection %p conn=%p", this, conn));

#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t hasCI = conn->ConnectionInfo() ? 1u : 0u;
  ConnectionEntry* ent =
      hasCI ? mCT.GetWeak(conn->ConnectionInfo()->HashKey()) : nullptr;
  const uint32_t hasEnt = ent ? 1u : 0u;
  const uint32_t removeOk =
      (hasEnt && NS_SUCCEEDED(ent->RemoveIdleConnection(conn))) ? 1u : 0u;
  if (fb_http_cmgr2_remove_idle_guard(hasCI, hasEnt, removeOk) == 0) {
    return NS_ERROR_UNEXPECTED;
  }
#else
  if (!conn->ConnectionInfo()) {
    return NS_ERROR_UNEXPECTED;
  }

  ConnectionEntry* ent = mCT.GetWeak(conn->ConnectionInfo()->HashKey());

  if (!ent || NS_FAILED(ent->RemoveIdleConnection(conn))) {
    return NS_ERROR_UNEXPECTED;
  }
#endif

  return NS_OK;
}

HttpConnectionBase* nsHttpConnectionMgr::FindCoalescableConnectionByHashKey(
    ConnectionEntry* ent, const CoalescingKey& key, bool justKidding,
    bool aNoHttp2, bool aNoHttp3) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(!aNoHttp2 || !aNoHttp3);
  MOZ_ASSERT(ent->mConnInfo);
  nsHttpConnectionInfo* ci = ent->mConnInfo;

  nsTArray<CoalescedConnection>* listOfWeakConns =
      mCoalescingHash.Get(key.mHash);
  if (!listOfWeakConns) {
    return nullptr;
  }

  uint32_t listLen = listOfWeakConns->Length();
  for (uint32_t j = 0; j < listLen;) {
    RefPtr<HttpConnectionBase> potentialMatch =
        do_QueryReferent(listOfWeakConns->ElementAt(j).mConn);
    if (!potentialMatch) {
      // This is a connection that needs to be removed from the list
      LOG(
          ("FindCoalescableConnectionByHashKey() found old conn %p that has "
           "null weak ptr - removing\n",
           listOfWeakConns->ElementAt(j).mConn.get()));
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_http_cmgr2_coalesce_swap_last(j, listLen) != 0) {
#else
      if (j != listLen - 1) {
#endif
        listOfWeakConns->Elements()[j] =
            listOfWeakConns->Elements()[listLen - 1];
      }
      listOfWeakConns->RemoveLastElement();
      MOZ_ASSERT(listOfWeakConns->Length() == listLen - 1);
      listLen--;
      continue;  // without adjusting iterator
    }

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr2_coalesce_skip_proto(
            aNoHttp3 ? 1u : 0u, potentialMatch->UsingHttp3() ? 1u : 0u,
            aNoHttp2 ? 1u : 0u, potentialMatch->UsingSpdy() ? 1u : 0u) != 0) {
      j++;
      continue;
    }
#else
    if (aNoHttp3 && potentialMatch->UsingHttp3()) {
      j++;
      continue;
    }
    if (aNoHttp2 && potentialMatch->UsingSpdy()) {
      j++;
      continue;
    }
#endif

    // Check this is a match and not a hash collision.
    const nsCString& matchKey = listOfWeakConns->ElementAt(j).mKey;
    if (matchKey != key.mString) {
      LOG(("FindCoalescableConnectionByHashKey() hash %" PRIu32
           " collides but key differs new=%s matched=%s - skipping\n",
           key.mHash, key.mString.get(), matchKey.get()));
      j++;
      continue;
    }

    bool couldJoin;
    if (justKidding) {
      couldJoin =
          potentialMatch->TestJoinConnection(ci->GetOrigin(), ci->OriginPort());
    } else {
      couldJoin =
          potentialMatch->JoinConnection(ci->GetOrigin(), ci->OriginPort());
    }
    if (couldJoin) {
      LOG(
          ("FindCoalescableConnectionByHashKey() found match conn=%p "
           "key=%" PRIu32 " newCI=%s matchedCI=%s join ok\n",
           potentialMatch.get(), key.mHash, ci->HashKey().get(),
           potentialMatch->ConnectionInfo()->HashKey().get()));
      return potentialMatch.get();
    }
    LOG(("FindCoalescableConnectionByHashKey() found match conn=%p key=%" PRIu32
         " newCI=%s matchedCI=%s join failed\n",
         potentialMatch.get(), key.mHash, ci->HashKey().get(),
         potentialMatch->ConnectionInfo()->HashKey().get()));

    ++j;  // bypassed by continue when weakptr fails
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr2_coalesce_list_empty(listLen) != 0) {
#else
  if (!listLen) {  // shrunk to 0 while iterating
#endif
    LOG(("FindCoalescableConnectionByHashKey() removing empty list element\n"));
    mCoalescingHash.Remove(key.mHash);
  }
  return nullptr;
}

HttpConnectionBase* nsHttpConnectionMgr::FindCoalescableConnection(
    ConnectionEntry* ent, bool justKidding, bool aNoHttp2, bool aNoHttp3) {
  MOZ_ASSERT(!aNoHttp2 || !aNoHttp3);
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(ent->mConnInfo);
  nsHttpConnectionInfo* ci = ent->mConnInfo;
  LOG(("FindCoalescableConnection %s\n", ci->HashKey().get()));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr2_coalesce_webtransport_skip(ci->GetWebTransport() ? 1u
                                                                     : 0u) !=
      0) {
#else
  if (ci->GetWebTransport()) {
#endif
    LOG(("Don't coalesce a WebTransport conn "));
    return nullptr;
  }
  // First try and look it up by origin frame
  HttpConnectionBase* conn = FindCoalescableConnectionByHashKey(
      ent, ent->OriginFrameHashKey(), justKidding, aNoHttp2, aNoHttp3);
  if (conn) {
    LOG(("FindCoalescableConnection(%s) match conn %p on frame key %" PRIu32,
         ci->HashKey().get(), conn, ent->OriginFrameHashKey().mHash));
    return conn;
  }

  // now check for DNS based keys
  // deleted conns (null weak pointers) are removed from list
  uint32_t keyLen = ent->mCoalescingKeys.Length();
  for (uint32_t i = 0; i < keyLen; ++i) {
    conn = FindCoalescableConnectionByHashKey(ent, ent->mCoalescingKeys[i],
                                              justKidding, aNoHttp2, aNoHttp3);

    auto usableEntry = [&](HttpConnectionBase* conn) {
      // This is allowed by the spec, but other browsers don't coalesce
      // so agressively, which surprises developers. See bug 1420777.
#ifdef MOZ_FIREBLOOD_GECKO
      const uint32_t aggressive =
          StaticPrefs::network_http_http2_aggressive_coalescing() ? 1u : 0u;
      if (fb_http_cmgr2_coalesce_usable_addr(aggressive, 0u, 0u) != 0) {
        return true;
      }

      NetAddr addr;
      nsresult rv = conn->GetPeerAddr(&addr);
      if (NS_FAILED(rv)) {
        return false;
      }
      addr.inet.port = 0;
      return fb_http_cmgr2_coalesce_usable_addr(
                 0u, 1u, ent->mAddresses.Contains(addr) ? 1u : 0u) != 0;
#else
      if (StaticPrefs::network_http_http2_aggressive_coalescing()) {
        return true;
      }

      // Make sure that the connection's IP address is one that is in
      // the set of IP addresses in the entry's DNS response.
      NetAddr addr;
      nsresult rv = conn->GetPeerAddr(&addr);
      if (NS_FAILED(rv)) {
        // Err on the side of not coalescing
        return false;
      }
      // We don't care about remote port when matching entries.
      addr.inet.port = 0;
      return ent->mAddresses.Contains(addr);
#endif
    };

    if (conn) {
      LOG(("Found connection with matching hash"));
      if (usableEntry(conn)) {
        LOG(("> coalescing"));
        return conn;
      } else {
        LOG(("> not coalescing as remote address not present in DNS records"));
      }
    }
  }

  LOG(("FindCoalescableConnection(%s) no matching conn\n",
       ci->HashKey().get()));
  return nullptr;
}

void nsHttpConnectionMgr::UpdateCoalescingForNewConn(
    HttpConnectionBase* newConn, ConnectionEntry* ent, bool aNoHttp3) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(newConn);
  MOZ_ASSERT(newConn->ConnectionInfo());
  MOZ_ASSERT(ent);
  MOZ_ASSERT_IF(!newConn->ConnectionInfo()->GetHappyEyeballsEnabled(),
                mCT.GetWeak(newConn->ConnectionInfo()->HashKey()) == ent);
  LOG(("UpdateCoalescingForNewConn newConn=%p aNoHttp3=%d", newConn, aNoHttp3));
  if (newConn->ConnectionInfo()->GetWebTransport()) {
    LOG(("Don't coalesce a WebTransport conn %p", newConn));
    // TODO: implement this properly in bug 1815735.
    return;
  }

  HttpConnectionBase* existingConn =
      FindCoalescableConnection(ent, true, false, false);
  if (existingConn) {
    // Prefer http3 connection, but allow an HTTP/2 connection if it is used for
    // WebSocket.
#ifdef MOZ_FIREBLOOD_GECKO
    const uint32_t newH3 = newConn->UsingHttp3() ? 1u : 0u;
    const uint32_t newSpdy = newConn->UsingSpdy() ? 1u : 0u;
    const uint32_t exH3 = existingConn->UsingHttp3() ? 1u : 0u;
    const uint32_t exSpdy = existingConn->UsingSpdy() ? 1u : 0u;
    uint32_t exTcpNonWs = 0u;
    uint32_t newTcpNonWs = 0u;
    if (newH3 && exSpdy) {
      RefPtr<nsHttpConnection> connTCP = do_QueryObject(existingConn);
      exTcpNonWs = (connTCP && !connTCP->IsForWebSocket()) ? 1u : 0u;
    } else if (exH3 && newSpdy) {
      RefPtr<nsHttpConnection> connTCP = do_QueryObject(newConn);
      newTcpNonWs = (connTCP && !connTCP->IsForWebSocket()) ? 1u : 0u;
    }
    const int32_t action = fb_http_cmgr2_coalesce_new_action(
        newH3, newSpdy, exH3, exSpdy, exTcpNonWs, newTcpNonWs,
        aNoHttp3 ? 1u : 0u);
    if (action == 1) {
      LOG(
          ("UpdateCoalescingForNewConn() found existing active H2 conn that "
           "could have served newConn, but new connection is H3, therefore "
           "close the H2 conncetion"));
      existingConn->SetCloseReason(
          ConnectionCloseReason::CLOSE_EXISTING_CONN_FOR_COALESCING);
      existingConn->DontReuse();
    } else if (action == 2) {
      LOG(
          ("UpdateCoalescingForNewConn() found existing active conn that could "
           "have served newConn "
           "graceful close of newConn=%p to migrate to existingConn %p\n",
           newConn, existingConn));
      newConn->SetCloseReason(
          ConnectionCloseReason::CLOSE_NEW_CONN_FOR_COALESCING);
      newConn->DontReuse();
      return;
    }
#else
    if (newConn->UsingHttp3() && existingConn->UsingSpdy()) {
      RefPtr<nsHttpConnection> connTCP = do_QueryObject(existingConn);
      if (connTCP && !connTCP->IsForWebSocket()) {
        LOG(
            ("UpdateCoalescingForNewConn() found existing active H2 conn that "
             "could have served newConn, but new connection is H3, therefore "
             "close the H2 conncetion"));
        existingConn->SetCloseReason(
            ConnectionCloseReason::CLOSE_EXISTING_CONN_FOR_COALESCING);
        existingConn->DontReuse();
      }
    } else if (existingConn->UsingHttp3() && newConn->UsingSpdy()) {
      RefPtr<nsHttpConnection> connTCP = do_QueryObject(newConn);
      if (connTCP && !connTCP->IsForWebSocket() && !aNoHttp3) {
        LOG(
            ("UpdateCoalescingForNewConn() found existing active H3 conn that "
             "could have served H2 newConn graceful close of newConn=%p to "
             "migrate to existingConn %p\n",
             newConn, existingConn));
        newConn->SetCloseReason(
            ConnectionCloseReason::CLOSE_NEW_CONN_FOR_COALESCING);
        newConn->DontReuse();
        return;
      }
    } else {
      LOG(
          ("UpdateCoalescingForNewConn() found existing active conn that could "
           "have served newConn "
           "graceful close of newConn=%p to migrate to existingConn %p\n",
           newConn, existingConn));
      newConn->SetCloseReason(
          ConnectionCloseReason::CLOSE_NEW_CONN_FOR_COALESCING);
      newConn->DontReuse();
      return;
    }
#endif
  }

  // This connection might go into the mCoalescingHash for new transactions to
  // be coalesced onto if it can accept new transactions
  if (!newConn->CanDirectlyActivate()) {
    return;
  }

  uint32_t keyLen = ent->mCoalescingKeys.Length();
  for (uint32_t i = 0; i < keyLen; ++i) {
    const CoalescingKey& coalescingKey = ent->mCoalescingKeys[i];
    LOG(
        ("UpdateCoalescingForNewConn() registering newConn %p %s under key "
         "%" PRIu32 "\n",
         newConn, newConn->ConnectionInfo()->HashKey().get(),
         coalescingKey.mHash));

    mCoalescingHash
        .LookupOrInsertWith(
            coalescingKey.mHash,
            [] {
              LOG(("UpdateCoalescingForNewConn() need new list element\n"));
              return std::make_unique<nsTArray<CoalescedConnection>>(1);
            })
        ->AppendElement(CoalescedConnection{
            do_GetWeakReference(
                static_cast<nsISupportsWeakReference*>(newConn)),
            coalescingKey.mString});
  }

  // this is a new connection that can be coalesced onto. hooray!
  // if there are other connection to this entry (e.g.
  // some could still be handshaking, shutting down, etc..) then close
  // them down after any transactions that are on them are complete.
  // This probably happened due to the parallel connection algorithm
  // that is used only before the host is known to speak h2.
  ent->MakeAllDontReuseExcept(newConn);
}

// This function lets a connection, after completing the NPN phase,
// report whether or not it is using spdy through the usingSpdy
// argument. It would not be necessary if NPN were driven out of
// the connection manager. The connection entry associated with the
// connection is then updated to indicate whether or not we want to use
// spdy with that host and update the coalescing hash
// entries used for de-sharding hostsnames.
void nsHttpConnectionMgr::ReportSpdyConnection(nsHttpConnection* conn,
                                               bool usingSpdy,
                                               bool disallowHttp3,
                                               ConnectionEntry* entry) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t hasCI = conn->ConnectionInfo() ? 1u : 0u;
  const uint32_t isRacing = hasCI ? (conn->IsRacing() ? 1u : 0u) : 0u;
  ConnectionEntry* ent =
      (hasCI && !isRacing)
          ? (entry ? entry : mCT.GetWeak(conn->ConnectionInfo()->HashKey()))
          : nullptr;
  if (fb_http_cmgr2_report_spdy_skip(hasCI, isRacing, ent ? 1u : 0u,
                                     usingSpdy ? 1u : 0u) != 0) {
    return;
  }
#else
  if (!conn->ConnectionInfo()) {
    return;
  }
  if (conn->IsRacing()) {
    // We are not sure if this connection will be used or not. Don't report it.
    return;
  }
  ConnectionEntry* ent =
      entry ? entry : mCT.GetWeak(conn->ConnectionInfo()->HashKey());
  if (!ent || !usingSpdy) {
    return;
  }
#endif

  ent->mUsingSpdy = true;
  mNumSpdyHttp3ActiveConns++;

  // adjust timeout timer
  uint32_t ttl = conn->TimeToLive();
  uint64_t timeOfExpire = NowInSeconds() + ttl;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr2_report_spdy_reschedule_timer(
          mTimer ? 1u : 0u, timeOfExpire, mTimeOfNextWakeUp) != 0) {
#else
  if (!mTimer || timeOfExpire < mTimeOfNextWakeUp) {
#endif
    PruneDeadConnectionsAfter(ttl);
  }

  UpdateCoalescingForNewConn(conn, ent, disallowHttp3);

  nsresult rv = ProcessPendingQ(ent->mConnInfo);
  if (NS_FAILED(rv)) {
    LOG(
        ("ReportSpdyConnection conn=%p ent=%p "
         "failed to process pending queue (%08x)\n",
         conn, ent, static_cast<uint32_t>(rv)));
  }
  rv = PostEvent(&nsHttpConnectionMgr::OnMsgProcessAllSpdyPendingQ);
  if (NS_FAILED(rv)) {
    LOG(
        ("ReportSpdyConnection conn=%p ent=%p "
         "failed to post event (%08x)\n",
         conn, ent, static_cast<uint32_t>(rv)));
  }
}

already_AddRefed<ConnectionEntry>
nsHttpConnectionMgr::HandOffHttp3OnlyConnection(HttpConnectionBase* aConn,
                                                ConnectionEntry* aFromEnt) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr2_handoff_h3_guard(
          aConn ? 1u : 0u, (aConn && aConn->ConnectionInfo()) ? 1u : 0u,
          aFromEnt ? 1u : 0u) == 0) {
#else
  if (!aConn || !aConn->ConnectionInfo() || !aFromEnt) {
#endif
    return nullptr;
  }

  RefPtr<HttpConnectionUDP> connUDP = do_QueryObject(aConn);
  if (!connUDP) {
    return nullptr;
  }

  RefPtr<nsHttpConnectionInfo> allowedCI =
      aConn->ConnectionInfo()
          ->Mutate()
          .SetHttp3Policy(Http3Policy::Allowed)
          .Finalize();

  bool unused = false;
  RefPtr<ConnectionEntry> originEnt =
      GetOrCreateConnectionEntry(allowedCI, true, false, false, &unused);
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t hasOrigin = originEnt ? 1u : 0u;
  const uint32_t sameEnt = (hasOrigin && originEnt == aFromEnt) ? 1u : 0u;
  if (fb_http_cmgr2_handoff_origin_ok(hasOrigin, sameEnt, 0u) == 0) {
    return nullptr;
  }
#else
  if (!originEnt || originEnt == aFromEnt) {
    return nullptr;
  }
#endif

  // The origin can already have its own h3 connection, because its Happy
  // Eyeballs race runs an h3 leg too. Handing this one over would only add a
  // second, which UpdateCoalescingForNewConn retires again straight away --
  // after CloseIdleConnections() below has thrown away the entry's idle
  // connections for nothing. Leave it here to be reclaimed instead. A merely
  // in-flight h3 attempt is not a reason to bail: this connection is already
  // established, and that attempt may still fail.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr2_handoff_origin_ok(
          1u, 0u, originEnt->HasUsableH3Connection() ? 1u : 0u) == 0) {
#else
  if (originEnt->HasUsableH3Connection()) {
#endif
    LOG(
        ("nsHttpConnectionMgr::HandOffHttp3OnlyConnection conn %p not handed "
         "off, ent %p already has a usable h3 connection\n",
         aConn, originEnt.get()));
    return nullptr;
  }

  LOG(
      ("nsHttpConnectionMgr::HandOffHttp3OnlyConnection conn %p from ent %p to "
       "ent %p, CI %s -> %s\n",
       aConn, aFromEnt, originEnt.get(),
       aConn->ConnectionInfo()->HashKey().get(), allowedCI->HashKey().get()));

  aFromEnt->MoveConnection(aConn, originEnt);
  connUDP->RekeyAfterHttp3OnlyHandOff(allowedCI);

  originEnt->CloseIdleConnections();

  return originEnt.forget();
}

void nsHttpConnectionMgr::ReportHttp3Connection(HttpConnectionBase* conn,
                                                ConnectionEntry* entry) {
  LOG(("nsHttpConnectionMgr::ReportHttp3Connection conn=%p", conn));
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t hasCI = conn->ConnectionInfo() ? 1u : 0u;
  ConnectionEntry* ent =
      hasCI ? (entry ? entry : mCT.GetWeak(conn->ConnectionInfo()->HashKey()))
            : nullptr;
  const uint32_t isRacing = (hasCI && ent) ? (conn->IsRacing() ? 1u : 0u) : 0u;
  if (fb_http_cmgr2_report_h3_skip(hasCI, ent ? 1u : 0u, isRacing) != 0) {
    return;
  }
#else
  if (!conn->ConnectionInfo()) {
    return;
  }
  ConnectionEntry* ent =
      entry ? entry : mCT.GetWeak(conn->ConnectionInfo()->HashKey());
  if (!ent) {
    return;
  }
  if (conn->IsRacing()) {
    // We are not sure if this connection will be used or not. Don't report it.
    return;
  }
#endif

  mNumSpdyHttp3ActiveConns++;

  UpdateCoalescingForNewConn(conn, ent, false);
  nsresult rv = ProcessPendingQ(ent->mConnInfo);
  if (NS_FAILED(rv)) {
    LOG(
        ("ReportHttp3Connection conn=%p ent=%p "
         "failed to process pending queue (%08x)\n",
         conn, ent, static_cast<uint32_t>(rv)));
  }
  rv = PostEvent(&nsHttpConnectionMgr::OnMsgProcessAllSpdyPendingQ);
  if (NS_FAILED(rv)) {
    LOG(
        ("ReportHttp3Connection conn=%p ent=%p "
         "failed to post event (%08x)\n",
         conn, ent, static_cast<uint32_t>(rv)));
  }
}

//-----------------------------------------------------------------------------
bool nsHttpConnectionMgr::DispatchPendingQ(
    nsTArray<RefPtr<PendingTransactionInfo>>& pendingQ, ConnectionEntry* ent,
    bool considerAll) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  PendingTransactionInfo* pendingTransInfo = nullptr;
  nsresult rv;
  bool dispatchedSuccessfully = false;

  // if !considerAll iterate the pending list until one is dispatched
  // successfully. Keep iterating afterwards only until a transaction fails to
  // dispatch. if considerAll == true then try and dispatch all items.
  for (uint32_t i = 0; i < pendingQ.Length();) {
    pendingTransInfo = pendingQ[i];

    bool alreadyDnsAndConnectSocketOrWaitingForTLS =
        pendingTransInfo->IsAlreadyClaimedInitializingConn();

    // The transaction could be closed after calling TryDispatchTransaction
    rv = TryDispatchTransaction(ent, alreadyDnsAndConnectSocketOrWaitingForTLS,
                                pendingTransInfo);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr3_dispatch_should_remove(
            NS_SUCCEEDED(rv) ? 1u : 0u,
            rv == NS_ERROR_NOT_AVAILABLE ? 1u : 0u,
            pendingTransInfo->Transaction()->Closed() ? 1u : 0u) != 0) {
#else
    if (NS_SUCCEEDED(rv) || (rv != NS_ERROR_NOT_AVAILABLE) ||
        pendingTransInfo->Transaction()->Closed()) {
#endif
      if (NS_SUCCEEDED(rv)) {
        LOG(("  dispatching pending transaction...\n"));
      } else {
        LOG(
            ("  removing pending transaction based on "
             "TryDispatchTransaction returning hard error %" PRIx32 "\n",
             static_cast<uint32_t>(rv)));
        if (rv == NS_ERROR_HTTP2_FALLBACK_TO_HTTP1) {
          // The transaction is about to restart under a re-keyed entry. Abandon
          // the in-flight attempt it still owns here, or that attempt completes
          // later and re-queues the restarted transaction (bug 2051415).
          nsWeakPtr weak =
              pendingTransInfo->ForgetConnectionAttemptAndActiveConn();
          if (RefPtr<ConnectionAttempt> attempt = do_QueryReferent(weak)) {
            // Detach first so the abandoned attempt's teardown won't touch the
            // transaction we Close()/Restart() below.
            attempt->ForgetRealTransaction();
            ent->RemoveConnectionAttempt(attempt, /* abandon = */ true);
          }
          pendingTransInfo->Transaction()->Close(
              NS_ERROR_HTTP2_FALLBACK_TO_HTTP1);
        }
      }
      if (pendingQ.RemoveElement(pendingTransInfo)) {
        // pendingTransInfo is now potentially destroyed
        dispatchedSuccessfully = true;
        continue;  // dont ++i as we just made the array shorter
      }

      LOG(("  transaction not found in pending queue\n"));
    }

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr3_dispatch_should_stop(dispatchedSuccessfully ? 1u : 0u,
                                           considerAll ? 1u : 0u) != 0) {
      break;
    }
#else
    if (dispatchedSuccessfully && !considerAll) break;
#endif

    ++i;
  }
  return dispatchedSuccessfully;
}

uint32_t nsHttpConnectionMgr::MaxPersistConnections(
    ConnectionEntry* ent) const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_http_max_persist_conns(
      ent->mConnInfo->UsingHttpProxy() ? 1u : 0u,
      ent->mConnInfo->UsingConnect() ? 1u : 0u,
      static_cast<uint32_t>(mMaxPersistConnsPerProxy),
      static_cast<uint32_t>(mMaxPersistConnsPerHost));
#else
  if (ent->mConnInfo->UsingHttpProxy() && !ent->mConnInfo->UsingConnect()) {
    return static_cast<uint32_t>(mMaxPersistConnsPerProxy);
  }

  return static_cast<uint32_t>(mMaxPersistConnsPerHost);
#endif
}

void nsHttpConnectionMgr::PreparePendingQForDispatching(
    ConnectionEntry* ent, nsTArray<RefPtr<PendingTransactionInfo>>& pendingQ,
    bool considerAll) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  pendingQ.Clear();

  uint32_t totalCount = ent->TotalActiveConnections();
  uint32_t maxPersistConns = MaxPersistConnections(ent);
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t availableConnections =
      fb_http_cmgr3_avail_conns(maxPersistConns, totalCount);
#else
  uint32_t availableConnections =
      maxPersistConns > totalCount ? maxPersistConns - totalCount : 0;
#endif

  // No need to try dispatching if we reach the active connection limit.
  if (!availableConnections) {
    return;
  }

  // Only have to get transactions from the queue whose window id is 0.
  if (!StaticPrefs::network_http_active_tab_priority()) {
    ent->AppendPendingQForFocusedWindow(0, pendingQ, availableConnections);
    return;
  }

  uint32_t maxFocusedWindowConnections =
      availableConnections * gHttpHandler->FocusedWindowTransactionRatio();
  MOZ_ASSERT(maxFocusedWindowConnections < availableConnections);

#ifdef MOZ_FIREBLOOD_GECKO
  maxFocusedWindowConnections =
      fb_http_cmgr3_clamp_min_one(maxFocusedWindowConnections);
#else
  if (!maxFocusedWindowConnections) {
    maxFocusedWindowConnections = 1;
  }
#endif

  // Only need to dispatch transactions for either focused or
  // non-focused window because considerAll is false.
  if (!considerAll) {
    ent->AppendPendingQForFocusedWindow(mCurrentBrowserId, pendingQ,
                                        maxFocusedWindowConnections);

    if (pendingQ.IsEmpty()) {
      ent->AppendPendingQForNonFocusedWindows(mCurrentBrowserId, pendingQ,
                                              availableConnections);
    }
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t maxNonFocusedWindowConnections = fb_http_cmgr3_non_focused_budget(
      availableConnections, maxFocusedWindowConnections);
#else
  uint32_t maxNonFocusedWindowConnections =
      availableConnections - maxFocusedWindowConnections;
#endif
  nsTArray<RefPtr<PendingTransactionInfo>> remainingPendingQ;

  ent->AppendPendingQForFocusedWindow(mCurrentBrowserId, pendingQ,
                                      maxFocusedWindowConnections);

  if (maxNonFocusedWindowConnections) {
    ent->AppendPendingQForNonFocusedWindows(
        mCurrentBrowserId, remainingPendingQ, maxNonFocusedWindowConnections);
  }

  // If the slots for either focused or non-focused window are not filled up
  // to the availability, try to use the remaining available connections
  // for the other slot (with preference for the focused window).
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr3_should_fill_non_focused(remainingPendingQ.Length(),
                                            maxNonFocusedWindowConnections) !=
      0) {
    ent->AppendPendingQForFocusedWindow(
        mCurrentBrowserId, pendingQ,
        maxNonFocusedWindowConnections - remainingPendingQ.Length());
  } else if (fb_http_cmgr3_should_fill_focused(
                 pendingQ.Length(), maxFocusedWindowConnections) != 0) {
    ent->AppendPendingQForNonFocusedWindows(
        mCurrentBrowserId, remainingPendingQ,
        maxFocusedWindowConnections - pendingQ.Length());
  }
#else
  if (remainingPendingQ.Length() < maxNonFocusedWindowConnections) {
    ent->AppendPendingQForFocusedWindow(
        mCurrentBrowserId, pendingQ,
        maxNonFocusedWindowConnections - remainingPendingQ.Length());
  } else if (pendingQ.Length() < maxFocusedWindowConnections) {
    ent->AppendPendingQForNonFocusedWindows(
        mCurrentBrowserId, remainingPendingQ,
        maxFocusedWindowConnections - pendingQ.Length());
  }
#endif

  MOZ_ASSERT(pendingQ.Length() + remainingPendingQ.Length() <=
             availableConnections);

  LOG(
      ("nsHttpConnectionMgr::PreparePendingQForDispatching "
       "focused window pendingQ.Length()=%zu"
       ", remainingPendingQ.Length()=%zu\n",
       pendingQ.Length(), remainingPendingQ.Length()));

  // Append elements in |remainingPendingQ| to |pendingQ|. The order in
  // |pendingQ| is like: [focusedWindowTrans...nonFocusedWindowTrans].
  pendingQ.AppendElements(std::move(remainingPendingQ));
}

bool nsHttpConnectionMgr::ProcessPendingQForEntry(ConnectionEntry* ent,
                                                  bool considerAll) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  LOG(
      ("nsHttpConnectionMgr::ProcessPendingQForEntry "
       "[ci=%s ent=%p active=%zu idle=%zu urgent-start-queue=%zu"
       " queued=%zu]\n",
       ent->mConnInfo->HashKey().get(), ent, ent->ActiveConnsLength(),
       ent->IdleConnectionsLength(), ent->UrgentStartQueueLength(),
       ent->PendingQueueLength()));

  if (LOG_ENABLED()) {
    ent->PrintPendingQ();
    ent->LogConnections();
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr3_queues_both_empty(
          ent->PendingQueueIsEmpty() ? 1u : 0u,
          ent->UrgentStartQueueIsEmpty() ? 1u : 0u) != 0) {
#else
  if (ent->PendingQueueIsEmpty() && ent->UrgentStartQueueIsEmpty()) {
#endif
    return false;
  }

  // Move any HTTP/3 connection that is still in active list but can no longer
  // serve new transactions.
  ent->MoveUnusableH3ConnsToPending();

  ProcessSpdyPendingQ(ent);

  bool dispatchedSuccessfully = false;

  if (!ent->UrgentStartQueueIsEmpty()) {
    nsTArray<RefPtr<PendingTransactionInfo>> pendingQ;
    ent->AppendPendingUrgentStartQ(pendingQ);
    dispatchedSuccessfully = DispatchPendingQ(pendingQ, ent, considerAll);
    for (const auto& transactionInfo : Reversed(pendingQ)) {
      ent->InsertTransaction(transactionInfo);
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr3_urgent_done_early(dispatchedSuccessfully ? 1u : 0u,
                                      considerAll ? 1u : 0u) != 0) {
#else
  if (dispatchedSuccessfully && !considerAll) {
#endif
    return dispatchedSuccessfully;
  }

  nsTArray<RefPtr<PendingTransactionInfo>> pendingQ;
  PreparePendingQForDispatching(ent, pendingQ, considerAll);

  // The only case that |pendingQ| is empty is when there is no
  // connection available for dispatching.
  if (pendingQ.IsEmpty()) {
    return dispatchedSuccessfully;
  }

  dispatchedSuccessfully |= DispatchPendingQ(pendingQ, ent, considerAll);

  // Put the leftovers into connection entry, in the same order as they
  // were before to keep the natural ordering.
  for (const auto& transactionInfo : Reversed(pendingQ)) {
    ent->InsertTransaction(transactionInfo, true);
  }

  // Only remove empty pendingQ when considerAll is true.
  if (considerAll) {
    ent->RemoveEmptyPendingQ();
  }

  MaybeRemoveEntryFromPendingSet(ent);
  return dispatchedSuccessfully;
}

bool nsHttpConnectionMgr::ProcessPendingQForEntry(nsHttpConnectionInfo* ci) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  ConnectionEntry* ent = mCT.GetWeak(ci->HashKey());
  if (ent) return ProcessPendingQForEntry(ent, false);
  return false;
}

// we're at the active connection limit if any one of the following conditions
// is true:
//  (1) at max-connections
//  (2) keep-alive enabled and at max-persistent-connections-per-server/proxy
//  (3) keep-alive disabled and at max-connections-per-server
// Note: forInnerConn is true only when we are about to create a new inner
// connection.
bool nsHttpConnectionMgr::AtActiveConnectionLimit(ConnectionEntry* ent,
                                                  uint32_t caps,
                                                  bool forInnerConn) {
  nsHttpConnectionInfo* ci = ent->mConnInfo;
  if (ci->GetWebTransport()) {
    // TODO: implement this properly in bug 1815735.
    return false;
  }

  // Enforce a single active HTTP/3 connection per entry, except when we're
  // dispatching a new inner connection through an HTTP/3 proxy.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr3_limit_h3_block(
          ci->IsHttp3ProxyConnection() ? 1u : 0u, forInnerConn ? 1u : 0u,
          ent->HasActiveH3Connection() ? 1u : 0u) != 0) {
    return true;
  }
#else
  if (!(ci->IsHttp3ProxyConnection() && forInnerConn)) {
    if (ent->HasActiveH3Connection()) {
      return true;
    }
  }
#endif

  uint32_t totalCount = ent->TotalActiveConnections();
  uint32_t maxPersistConns = MaxPersistConnections(ent);

  LOG(
      ("nsHttpConnectionMgr::AtActiveConnectionLimit [ci=%s caps=%x,"
       "totalCount=%u, maxPersistConns=%u]\n",
       ci->HashKey().get(), caps, totalCount, maxPersistConns));

  if (caps & NS_HTTP_URGENT_START) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr3_limit_urgent(totalCount, mMaxUrgentExcessiveConns,
                                   maxPersistConns) != 0) {
#else
    if (totalCount >= (mMaxUrgentExcessiveConns + maxPersistConns)) {
#endif
      LOG((
          "The number of total connections are greater than or equal to sum of "
          "max urgent-start queue length and the number of max persistent "
          "connections.\n"));
      return true;
    }
    return false;
  }

  // update maxconns if potentially limited by the max socket count
  // this requires a dynamic reduction in the max socket count to a point
  // lower than the max-connections pref.
  uint32_t maxSocketCount = gHttpHandler->MaxSocketCount();
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t nextMaxConns = fb_http_cmgr3_clamp_max_conns(mMaxConns, maxSocketCount);
  if (nextMaxConns != mMaxConns) {
    mMaxConns = nextMaxConns;
    LOG(("nsHttpConnectionMgr %p mMaxConns dynamically reduced to %u", this,
         mMaxConns));
  }

  if (fb_http_cmgr3_limit_global_hit(mNumActiveConns, mMaxConns) != 0) {
    LOG(("  num active conns == max conns\n"));
    return true;
  }

  bool result =
      fb_http_cmgr3_limit_per_host_hit(totalCount, maxPersistConns) != 0;
#else
  if (mMaxConns > maxSocketCount) {
    mMaxConns = maxSocketCount;
    LOG(("nsHttpConnectionMgr %p mMaxConns dynamically reduced to %u", this,
         mMaxConns));
  }

  // If there are more active connections than the global limit, then we're
  // done. Purging idle connections won't get us below it.
  if (mNumActiveConns >= mMaxConns) {
    LOG(("  num active conns == max conns\n"));
    return true;
  }

  bool result = (totalCount >= maxPersistConns);
#endif
  LOG(("AtActiveConnectionLimit result: %s", result ? "true" : "false"));
  return result;
}

// returns NS_OK if a connection was started
// return NS_ERROR_NOT_AVAILABLE if a new connection cannot be made due to
//        ephemeral limits
// returns other NS_ERROR on hard failure conditions
nsresult nsHttpConnectionMgr::MakeNewConnection(
    ConnectionEntry* ent, PendingTransactionInfo* pendingTransInfo) {
  LOG(("nsHttpConnectionMgr::MakeNewConnection %p ent=%p trans=%p", this, ent,
       pendingTransInfo->Transaction()));
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  if (ent->FindConnToClaim(pendingTransInfo)) {
    return NS_OK;
  }

  nsHttpTransaction* trans = pendingTransInfo->Transaction();

  // If this host is trying to negotiate a SPDY session right now,
  // don't create any new connections until the result of the
  // negotiation is known.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr3_restrict_conn_block(
          (trans->Caps() & NS_HTTP_DISALLOW_SPDY) ? 1u : 0u,
          (trans->Caps() & NS_HTTP_ALLOW_KEEPALIVE) ? 1u : 0u,
          ent->RestrictConnections() ? 1u : 0u) != 0) {
#else
  if (!(trans->Caps() & NS_HTTP_DISALLOW_SPDY) &&
      (trans->Caps() & NS_HTTP_ALLOW_KEEPALIVE) && ent->RestrictConnections()) {
#endif
    LOG(
        ("nsHttpConnectionMgr::MakeNewConnection [ci = %s] "
         "Not Available Due to RestrictConnections()\n",
         ent->mConnInfo->HashKey().get()));
    return NS_ERROR_NOT_AVAILABLE;
  }

  // We need to make a new connection. If that is going to exceed the
  // global connection limit then try and free up some room by closing
  // an idle connection to another host. We know it won't select "ent"
  // because we have already determined there are no idle connections
  // to our destination

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm_global_pressure(static_cast<uint32_t>(mNumIdleConns),
                                 static_cast<uint32_t>(mNumActiveConns),
                                 static_cast<uint32_t>(mMaxConns)) != 0 &&
      profiler_thread_is_being_profiled_for_markers()) {
#else
  if (mNumIdleConns + mNumActiveConns + 1 >= mMaxConns &&
      profiler_thread_is_being_profiled_for_markers()) {
#endif
    // The marker payload has no 16-bit integer format.
    uint32_t active = mNumActiveConns;
    uint32_t idle = mNumIdleConns;
    uint32_t maxConns = mMaxConns;
    nsCString origin(ent->mConnInfo->GetOrigin());
    PROFILER_MARKER_SIMPLE_PAYLOAD_WITH_LABEL(
        "HttpConnectionLimit", NETWORK,
        "active={marker.data.active} idle={marker.data.idle} "
        "max={marker.data.maxConns} for {marker.data.origin}",
        active, idle, maxConns, origin);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr3_global_at_cap(mNumIdleConns, mNumActiveConns, mMaxConns) !=
          0 &&
      mNumIdleConns) {
#else
  if ((mNumIdleConns + mNumActiveConns + 1 >= mMaxConns) && mNumIdleConns) {
#endif
    // If the global number of connections is preventing the opening of new
    // connections to a host without idle connections, then close them
    // regardless of their TTL.
    auto iter = mCT.ConstIter();
    while (mNumIdleConns + mNumActiveConns + 1 >= mMaxConns && !iter.Done()) {
      RefPtr<ConnectionEntry> entry = iter.Data();
      // Losing the TRR connection stalls every pending DNS lookup until it is
      // rebuilt, so it is not worth the connection slot it frees.
      if (entry->mConnInfo->GetIsTrrServiceChannel()) {
        iter.Next();
        continue;
      }
#ifdef MOZ_FIREBLOOD_GECKO
      entry->CloseIdleConnections(fb_net_hcm_idle_close_excess(
          static_cast<uint32_t>(mNumIdleConns),
          static_cast<uint32_t>(mNumActiveConns),
          static_cast<uint32_t>(mMaxConns)));
#else
      entry->CloseIdleConnections((mNumIdleConns + mNumActiveConns + 1) -
                                  mMaxConns);
#endif
      iter.Next();
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm_global_pressure_active(
          static_cast<uint32_t>(mNumIdleConns),
          static_cast<uint32_t>(mNumActiveConns),
          static_cast<uint32_t>(mMaxConns),
          StaticPrefs::network_http_http2_enabled() ? 1u : 0u) != 0) {
#else
  if ((mNumIdleConns + mNumActiveConns + 1 >= mMaxConns) && mNumActiveConns &&
      StaticPrefs::network_http_http2_enabled()) {
#endif
    // If the global number of connections is preventing the opening of new
    // connections to a host without idle connections, then close any spdy
    // ASAP.
    for (const RefPtr<ConnectionEntry>& entry : mCT.Values()) {
      if (entry->mConnInfo->GetIsTrrServiceChannel()) {
        continue;
      }
      while (entry->MakeFirstActiveSpdyConnDontReuse()) {
        // Stop on <= (particularly =) because this dontreuse
        // causes async close.
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_net_hcm_global_pressure_done(
                static_cast<uint32_t>(mNumIdleConns),
                static_cast<uint32_t>(mNumActiveConns),
                static_cast<uint32_t>(mMaxConns)) != 0) {
#else
        if (mNumIdleConns + mNumActiveConns + 1 <= mMaxConns) {
#endif
          goto outerLoopEnd;
        }
      }
    }
  outerLoopEnd:;
  }

  if (AtActiveConnectionLimit(ent, trans->Caps())) {
    return NS_ERROR_NOT_AVAILABLE;
  }

  nsresult rv = ent->CreateDnsAndConnectSocket(
      trans, trans->Caps(), false,
      trans->GetClassOfService().Flags() & nsIClassOfService::UrgentStart, true,
      pendingTransInfo);
  if (NS_FAILED(rv)) {
    /* hard failure */
    LOG(
        ("nsHttpConnectionMgr::MakeNewConnection [ci = %s trans = %p] "
         "CreateDnsAndConnectSocket() hard failure.\n",
         ent->mConnInfo->HashKey().get(), trans));
    trans->Close(rv);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_net_hcm_make_new_err_norm(rv == NS_ERROR_NOT_AVAILABLE ? 1u : 0u) !=
        0)
      rv = NS_ERROR_FAILURE;
#else
    if (rv == NS_ERROR_NOT_AVAILABLE) rv = NS_ERROR_FAILURE;
#endif
    return rv;
  }

  return NS_OK;
}

// Whether to use InnerConnectionAttempt to establish the inner connection. It
// builds on Happy Eyeballs for the outer connection, which the transaction's
// NS_HTTP_USE_HAPPY_EYEBALLS cap records.
// TODO: WebTransport stays on the legacy path until Succeeded() guards against
// an HTTP/1.1 inner connection, which WebTransport cannot fall back to.
static bool ShouldUseInnerConnectionAttempt(nsHttpConnectionInfo* aCi,
                                            nsHttpTransaction* aTrans) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_http_cmgr4_use_inner_conn_attempt(
             StaticPrefs::network_http_happy_eyeballs_tunnel_enabled() ? 1u
                                                                       : 0u,
             (aTrans->Caps() & NS_HTTP_USE_HAPPY_EYEBALLS) ? 1u : 0u,
             aCi->UsingHttpsProxy() ? 1u : 0u, aCi->UsingConnect() ? 1u : 0u,
             aTrans->IsForWebTransport() ? 1u : 0u) != 0;
#else
  return StaticPrefs::network_http_happy_eyeballs_tunnel_enabled() &&
         (aTrans->Caps() & NS_HTTP_USE_HAPPY_EYEBALLS) &&
         aCi->UsingHttpsProxy() && aCi->UsingConnect() &&
         !aTrans->IsForWebTransport();
#endif
}

// The established outer connection to the proxy of aCi, if any, which an inner
// connection is tunneled over. It lives in the proxy's wildcard entry.
already_AddRefed<HttpConnectionBase> nsHttpConnectionMgr::GetOuterConnection(
    nsHttpConnectionInfo* aCi) {
  RefPtr<nsHttpConnectionInfo> wildCardCI;
  if (NS_FAILED(aCi->CreateWildCard(getter_AddRefs(wildCardCI)))) {
    return nullptr;
  }
  // The wildcard entry itself: its connections are the outer ones.
  if (wildCardCI->HashKey().Equals(aCi->HashKey())) {
    return nullptr;
  }

  ConnectionEntry* wcEnt = mCT.GetWeak(wildCardCI->HashKey());
  if (!wcEnt) {
    return nullptr;
  }

  bool isHttp3Proxy = aCi->IsHttp3ProxyConnection();
  RefPtr<HttpConnectionBase> outer =
      GetH2orH3ActiveConn(wcEnt, isHttp3Proxy, !isHttp3Proxy);
  if (!outer) {
    outer = GetH2orH3ActiveConn(wcEnt, false, false);
  }
  return outer.forget();
}

nsresult nsHttpConnectionMgr::TryStartInnerConnection(
    ConnectionEntry* aEnt, PendingTransactionInfo* aPendingTransInfo) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  nsHttpTransaction* trans = aPendingTransInfo->Transaction();
  nsHttpConnectionInfo* ci = aEnt->mConnInfo;
  MOZ_ASSERT(ShouldUseInnerConnectionAttempt(ci, trans),
             "a transaction on the legacy path must not get here");

  // The proxy refused this transaction's CONNECT over HTTP/2, so it needs a
  // fresh outer connection instead of the shared HTTP/2 one in the wildcard
  // entry. Declining here leaves that to MakeNewConnection.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm_inner_disallow_h2(trans->Caps(),
                                   NS_HTTP_DISALLOW_HTTP2_PROXY) != 0) {
#else
  if (trans->Caps() & NS_HTTP_DISALLOW_HTTP2_PROXY) {
#endif
    LOG(("TryStartInnerConnection needs a fresh outer connection [trans=%p]",
         trans));
    return NS_ERROR_NOT_AVAILABLE;
  }

  RefPtr<HttpConnectionBase> outer = GetOuterConnection(ci);
  if (!outer) {
    return NS_ERROR_NOT_AVAILABLE;
  }

  if (AtActiveConnectionLimit(aEnt, trans->Caps(), true)) {
    LOG(("TryStartInnerConnection at limit [ci=%s]", ci->HashKey().get()));
    return NS_ERROR_NOT_AVAILABLE;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr4_try_inner_restrict_block(
          (trans->Caps() & NS_HTTP_DISALLOW_SPDY) ? 1u : 0u,
          (trans->Caps() & NS_HTTP_ALLOW_KEEPALIVE) ? 1u : 0u,
          aEnt->RestrictConnections() ? 1u : 0u) != 0) {
#else
  if (!(trans->Caps() & NS_HTTP_DISALLOW_SPDY) &&
      (trans->Caps() & NS_HTTP_ALLOW_KEEPALIVE) &&
      aEnt->RestrictConnections()) {
#endif
    LOG(("TryStartInnerConnection restricted [ci=%s]", ci->HashKey().get()));
    return NS_ERROR_NOT_AVAILABLE;
  }

  LOG(("TryStartInnerConnection [trans=%p outer=%p ci=%s]", trans, outer.get(),
       ci->HashKey().get()));
  return aEnt->StartInnerConnectionEstablishment(trans, trans->Caps(), outer,
                                                 aPendingTransInfo);
}

// returns OK if a connection is found for the transaction
//   and the transaction is started.
// returns ERROR_NOT_AVAILABLE if no connection can be found and it
//   should be queued until circumstances change
// returns other ERROR when transaction has a hard failure and should
//   not remain in the pending queue
nsresult nsHttpConnectionMgr::TryDispatchTransaction(
    ConnectionEntry* ent, bool onlyReusedConnection,
    PendingTransactionInfo* pendingTransInfo) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  nsHttpTransaction* trans = pendingTransInfo->Transaction();

  LOG(
      ("nsHttpConnectionMgr::TryDispatchTransaction without conn "
       "[trans=%p ci=%p ci=%s caps=%x onlyreused=%d active=%zu "
       "idle=%zu]\n",
       trans, ent->mConnInfo.get(), ent->mConnInfo->HashKey().get(),
       uint32_t(trans->Caps()), onlyReusedConnection, ent->ActiveConnsLength(),
       ent->IdleConnectionsLength()));

  uint32_t caps = trans->Caps();

  // 0 - If this should use spdy then dispatch it post haste.
  // 1 - If there is connection pressure then see if we can pipeline this on
  //     a connection of a matching type instead of using a new conn
  // 2 - If there is an idle connection, use it!
  // 3 - if class == reval or script and there is an open conn of that type
  //     then pipeline onto shortest pipeline of that class if limits allow
  // 4 - If we aren't up against our connection limit,
  //     then open a new one
  // 5 - Try a pipeline if we haven't already - this will be unusual because
  //     it implies a low connection pressure situation where
  //     MakeNewConnection() failed.. that is possible, but unlikely, due to
  //     global limits
  // 6 - no connection is available - queue it

  RefPtr<HttpConnectionBase> unusedSpdyPersistentConnection;

  // step 0
  // look for existing spdy connection - that's always best because it is
  // essentially pipelining without head of line blocking

  if (ent->IsHttp3ProxyConnection()) {
    RefPtr<nsHttpConnection> h2Tunnel = ent->GetH2TunnelActiveConn();
    // For WebSocket/WebTransport through H3 proxy, we need to create a TCP
    // tunnel through the H3 proxy first. But if there's already an H2 session
    // available (from a previously established tunnel), we should use that
    // instead of creating a new tunnel.
    // The WebSocket transaction doesn't have a connection set (it was queued
    // without one in DnsAndConnectSocket::SetupConn to avoid triggering reclaim
    // when we clear it here).
#ifdef MOZ_FIREBLOOD_GECKO
    const bool hcmIsWs = trans->IsWebsocketUpgrade();
    const bool hcmIsWt = !hcmIsWs ? trans->IsForWebTransport() : false;
    if (fb_net_hcm_is_ws_or_wt(hcmIsWs ? 1u : 0u, hcmIsWt ? 1u : 0u) != 0) {
#else
    if (trans->IsWebsocketUpgrade() || trans->IsForWebTransport()) {
#endif
      // First check if there's an H2 session available (from existing tunnel)
      // This handles the case where the tunnel was already established and the
      // WebSocket transaction was reset to wait for H2 negotiation.
      // We can't use GetH2orH3ActiveConn because it skips H3 proxy entries when
      // looking for H2 connections. We use GetH2TunnelActiveConn to directly
      // look for an H2 tunnel connection in the active connections.
      if (h2Tunnel) {
        LOG(
            ("TryDispatchTransaction: WebSocket through H3 proxy - using "
             "existing H2 tunnel"));
        return TryDispatchExtendedCONNECTransaction(ent, trans, h2Tunnel);
      }

      // No H2 session available yet - create a tunnel through the H3 proxy
      RefPtr<HttpConnectionBase> conn = GetH2orH3ActiveConn(ent, true, false);
      RefPtr<HttpConnectionUDP> connUDP = do_QueryObject(conn);
      if (connUDP) {
        LOG(("TryDispatchTransaction: WebSocket through HTTP/3 proxy"));
        RefPtr<HttpConnectionBase> tunnelConn;
        nsresult rv = connUDP->CreateTunnelStream(
            trans, getter_AddRefs(tunnelConn), true);
        if (NS_FAILED(rv)) {
          return rv;
        }
        ent->InsertIntoActiveConns(tunnelConn);
        tunnelConn->SetInTunnel();
        if (trans->IsWebsocketUpgrade()) {
          trans->SetIsHttp2Websocket(true);
        }
        return DispatchTransaction(ent, trans, tunnelConn);
      }
    } else {
      // Handle the case where some transactions have NS_HTTP_DISALLOW_HTTP3 set
      // while we’re using an HTTP/3 proxy. The flag applies to HTTP/3 to the
      // *origin server*, not to an HTTP/3 proxy, so we can’t reuse
      // GetH2orH3ActiveConn.
      // TODO: This is a workaround and we should revisit this.
      if (h2Tunnel) {
        LOG(("   dispatch to spdy: [conn=%p]\n", h2Tunnel.get()));
        trans->RemoveDispatchedAsBlocking(); /* just in case */
        return DispatchTransaction(ent, trans, h2Tunnel);
      }
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  const bool disallowH2 =
      fb_http_cmgr4_h2_disallow_flags(
          StaticPrefs::network_http_http2_enabled() ? 1u : 0u,
          (caps & NS_HTTP_DISALLOW_SPDY) ? 1u : 0u) != 0;
  const bool disallowH3 =
      fb_http_cmgr4_h3_disallow_flags(
          nsHttpHandler::IsHttp3Enabled() ? 1u : 0u,
          (caps & NS_HTTP_DISALLOW_HTTP3) ? 1u : 0u) != 0;
#else
  const bool disallowH2 =
      !StaticPrefs::network_http_http2_enabled() ||
      (caps & NS_HTTP_DISALLOW_SPDY);
  const bool disallowH3 =
      !nsHttpHandler::IsHttp3Enabled() || (caps & NS_HTTP_DISALLOW_HTTP3);
#endif
  RefPtr<HttpConnectionBase> conn =
      GetH2orH3ActiveConn(ent, disallowH2, disallowH3);
  if (conn) {
    LOG(("TryingDispatchTransaction: an active h2 connection exists"));
#ifdef MOZ_FIREBLOOD_GECKO
    const uint32_t h2Act = fb_http_cmgr4_dispatch_h2_existing_act(
        (trans->IsWebsocketUpgrade() || trans->IsForWebTransport()) ? 1u : 0u,
        (caps & NS_HTTP_ALLOW_KEEPALIVE) ? 1u : 0u,
        (caps & NS_HTTP_ALLOW_SPDY_WITHOUT_KEEPALIVE) ? 1u : 0u,
        conn->IsExperienced() ? 1u : 0u);
    if (h2Act == 0u) {
      RefPtr<nsHttpConnection> connTCP = do_QueryObject(conn);
      if (connTCP) {
        return TryDispatchExtendedCONNECTransaction(ent, trans, connTCP);
      }
    } else if (h2Act == 1u) {
      LOG(("   dispatch to spdy: [conn=%p]\n", conn.get()));
      trans->RemoveDispatchedAsBlocking(); /* just in case */
      nsresult rv = DispatchTransaction(ent, trans, conn);
      NS_ENSURE_SUCCESS(rv, rv);
      return NS_OK;
    } else {
      unusedSpdyPersistentConnection = conn;
    }
#else
    if (trans->IsWebsocketUpgrade() || trans->IsForWebTransport()) {
      RefPtr<nsHttpConnection> connTCP = do_QueryObject(conn);
      if (connTCP) {
        return TryDispatchExtendedCONNECTransaction(ent, trans, connTCP);
      }
    } else {
      if ((caps & NS_HTTP_ALLOW_KEEPALIVE) ||
          (caps & NS_HTTP_ALLOW_SPDY_WITHOUT_KEEPALIVE) ||
          !conn->IsExperienced()) {
        LOG(("   dispatch to spdy: [conn=%p]\n", conn.get()));
        trans->RemoveDispatchedAsBlocking(); /* just in case */
        nsresult rv = DispatchTransaction(ent, trans, conn);
        NS_ENSURE_SUCCESS(rv, rv);
        return NS_OK;
      }
      unusedSpdyPersistentConnection = conn;
    }
#endif
  }

  // If this is not a blocking transaction and the request context for it is
  // currently processing one or more blocking transactions then we
  // need to just leave it in the queue until those are complete unless it is
  // explicitly marked as unblocked.
#ifdef MOZ_FIREBLOOD_GECKO
  if (!(caps & NS_HTTP_LOAD_AS_BLOCKING)) {
    if (fb_net_hcm_not_blocking_or_unblocked(caps, NS_HTTP_LOAD_AS_BLOCKING,
                                             NS_HTTP_LOAD_UNBLOCKED) != 0) {
#else
  if (!(caps & NS_HTTP_LOAD_AS_BLOCKING)) {
    if (!(caps & NS_HTTP_LOAD_UNBLOCKED)) {
#endif
      nsIRequestContext* requestContext = trans->RequestContext();
      if (requestContext) {
        uint32_t blockers = 0;
#ifdef MOZ_FIREBLOOD_GECKO
        if (NS_SUCCEEDED(
                requestContext->GetBlockingTransactionCount(&blockers)) &&
            fb_http_cmgr4_should_wait_blockers(
                (caps & NS_HTTP_LOAD_AS_BLOCKING) ? 1u : 0u,
                (caps & NS_HTTP_LOAD_UNBLOCKED) ? 1u : 0u, blockers) != 0) {
#else
        if (NS_SUCCEEDED(
                requestContext->GetBlockingTransactionCount(&blockers)) &&
            blockers) {
#endif
          // need to wait for blockers to clear
          LOG(("   blocked by request context: [rc=%p trans=%p blockers=%d]\n",
               requestContext, trans, blockers));
          return NS_ERROR_NOT_AVAILABLE;
        }
      }
    }
  } else {
    // Mark the transaction and its load group as blocking right now to prevent
    // other transactions from being reordered in the queue due to slow syns.
    trans->DispatchedAsBlocking();
  }

  // step 1
  // If connection pressure, then we want to favor pipelining of any kind
  // h1 pipelining has been removed

  // Subject most transactions at high parallelism to rate pacing.
  // It will only be actually submitted to the
  // token bucket once, and if possible it is granted admission synchronously.
  // It is important to leave a transaction in the pending queue when blocked by
  // pacing so it can be found on cancel if necessary.
  // Transactions that cause blocking or bypass it (e.g. js/css) are not rate
  // limited.
  if (gHttpHandler->UseRequestTokenBucket()) {
    // submit even whitelisted transactions to the token bucket though they will
    // not be slowed by it
#ifdef MOZ_FIREBLOOD_GECKO
    bool runNow = fb_http_cmgr4_rate_pacing_allow(
                      trans->TryToRunPacedRequest() ? 1u : 0u,
                      static_cast<uint32_t>(mNumActiveConns),
                      static_cast<uint32_t>(mNumSpdyHttp3ActiveConns),
                      static_cast<uint32_t>(
                          gHttpHandler->RequestTokenBucketMinParallelism()),
                      (caps & NS_HTTP_LOAD_AS_BLOCKING) ? 1u : 0u,
                      (caps & NS_HTTP_LOAD_UNBLOCKED) ? 1u : 0u) != 0;
#else
    bool runNow = trans->TryToRunPacedRequest();
    if (!runNow) {
      if ((mNumActiveConns - mNumSpdyHttp3ActiveConns) <=
          gHttpHandler->RequestTokenBucketMinParallelism()) {
        runNow = true;  // white list it
      } else if (caps & (NS_HTTP_LOAD_AS_BLOCKING | NS_HTTP_LOAD_UNBLOCKED)) {
        runNow = true;  // white list it
      }
    }
#endif
    if (!runNow) {
      LOG(("   blocked due to rate pacing trans=%p\n", trans));
      return NS_ERROR_NOT_AVAILABLE;
    }
  }

  // step 2
  // consider an idle persistent connection
  bool idleConnsAllUrgent = false;
  if (caps & NS_HTTP_ALLOW_KEEPALIVE) {
    nsresult rv = TryDispatchTransactionOnIdleConn(ent, pendingTransInfo, true,
                                                   &idleConnsAllUrgent);
#ifdef MOZ_FIREBLOOD_GECKO
    const uint32_t idleAct = fb_http_cmgr4_idle_step_action(
        NS_SUCCEEDED(rv) ? 1u : 0u,
        (rv == NS_ERROR_LOCAL_NETWORK_ACCESS_DENIED) ? 1u : 0u);
    if (idleAct == 0u) {
      LOG(("   dispatched step 2 (idle) trans=%p\n", trans));
      return NS_OK;
    }
    if (idleAct == 1u) {
      LOG(("   Local network access failure in step 2 (idle) trans=%p ",
           trans));
      return NS_ERROR_LOCAL_NETWORK_ACCESS_DENIED;
    }
#else
    if (NS_SUCCEEDED(rv)) {
      LOG(("   dispatched step 2 (idle) trans=%p\n", trans));
      return NS_OK;
    }

    if (rv == NS_ERROR_LOCAL_NETWORK_ACCESS_DENIED) {
      LOG(("   Local network access failure in step 2 (idle) trans=%p ",
           trans));
      return NS_ERROR_LOCAL_NETWORK_ACCESS_DENIED;
    }
#endif
  }

  // step 3
  // consider pipelining scripts and revalidations
  // h1 pipelining has been removed

  // Don't dispatch if this transaction is waiting for HTTPS RR.
  // This usually happens when the pref "network.dns.force_waiting_https_rr" is
  // true or when echConfig is enabled.
  if (trans->WaitingForHTTPSRR()) {
    return NS_ERROR_NOT_AVAILABLE;
  }

  // step 3.5
  // The outer proxy connection lives on the wildcard entry, which only
  // ProcessNewTransaction's isWildcard path looks at. An already pending
  // transaction never goes through that again, so MakeNewConnection below
  // would just build a second outer proxy connection.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr4_step35_should_try(
          onlyReusedConnection ? 1u : 0u,
          ShouldUseInnerConnectionAttempt(ent->mConnInfo, trans) ? 1u : 0u) !=
      0) {
#else
  if (!onlyReusedConnection &&
      ShouldUseInnerConnectionAttempt(ent->mConnInfo, trans)) {
#endif
    nsresult rv = TryStartInnerConnection(ent, pendingTransInfo);
    if (NS_SUCCEEDED(rv)) {
      // Asynchronous like step 4; the transaction stays queued.
      LOG(("   dispatched step 3.5 (async inner conn) trans=%p\n", trans));
      return NS_ERROR_NOT_AVAILABLE;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_net_hcm_step_hard_err(NS_SUCCEEDED(rv) ? 1u : 0u,
                                 rv == NS_ERROR_NOT_AVAILABLE ? 1u : 0u) != 0) {
#else
    if (rv != NS_ERROR_NOT_AVAILABLE) {
#endif
      LOG(("   failed step 3.5 (%" PRIx32 ") trans=%p\n",
           static_cast<uint32_t>(rv), trans));
      // As MakeNewConnection does: DispatchPendingQ drops a transaction that
      // failed hard without closing it.
      trans->Close(rv);
      return rv;
    }
  }

  // step 4
  if (!onlyReusedConnection) {
    nsresult rv = MakeNewConnection(ent, pendingTransInfo);
    if (NS_SUCCEEDED(rv)) {
      // this function returns NOT_AVAILABLE for asynchronous connects
      LOG(("   dispatched step 4 (async new conn) trans=%p\n", trans));
      return NS_ERROR_NOT_AVAILABLE;
    }

    if (rv != NS_ERROR_NOT_AVAILABLE) {
      // not available return codes should try next step as they are
      // not hard errors. Other codes should stop now
      LOG(("   failed step 4 (%" PRIx32 ") trans=%p\n",
           static_cast<uint32_t>(rv), trans));
      return rv;
    }

    // repeat step 2 when there are only idle connections and all are urgent,
    // don't respect urgency so that non-urgent transaction will be allowed
    // to dispatch on an urgent-start-only marked connection to avoid
    // dispatch deadlocks
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr4_step4_reuse_urgent(
            (trans->GetClassOfService().Flags() & nsIClassOfService::UrgentStart)
                ? 1u
                : 0u,
            idleConnsAllUrgent ? 1u : 0u,
            static_cast<uint32_t>(ent->ActiveConnsLength()),
            static_cast<uint32_t>(MaxPersistConnections(ent))) != 0) {
#else
    if (!(trans->GetClassOfService().Flags() &
          nsIClassOfService::UrgentStart) &&
        idleConnsAllUrgent &&
        ent->ActiveConnsLength() < MaxPersistConnections(ent)) {
#endif
      rv = TryDispatchTransactionOnIdleConn(ent, pendingTransInfo, false);
      if (NS_SUCCEEDED(rv)) {
        LOG(("   dispatched step 2a (idle, reuse urgent) trans=%p\n", trans));
        return NS_OK;
      }
    }
  }

  // step 5
  // previously pipelined anything here if allowed but h1 pipelining has been
  // removed

  // step 6
  if (unusedSpdyPersistentConnection) {
    // to avoid deadlocks, we need to throw away this perfectly valid SPDY
    // connection to make room for a new one that can service a no KEEPALIVE
    // request
    unusedSpdyPersistentConnection->DontReuse();
  }

  LOG(("   not dispatched (queued) trans=%p\n", trans));
  return NS_ERROR_NOT_AVAILABLE; /* queue it */
}

nsresult nsHttpConnectionMgr::TryDispatchTransactionOnIdleConn(
    ConnectionEntry* ent, PendingTransactionInfo* pendingTransInfo,
    bool respectUrgency, bool* allUrgent) {
#ifdef MOZ_FIREBLOOD_GECKO
  bool onlyUrgent =
      fb_net_hcm_only_urgent_flag(
          static_cast<uint64_t>(ent->IdleConnectionsLength())) != 0;
#else
  bool onlyUrgent = !!ent->IdleConnectionsLength();
#endif

  nsHttpTransaction* trans = pendingTransInfo->Transaction();
  bool urgentTrans =
      trans->GetClassOfService().Flags() & nsIClassOfService::UrgentStart;

  LOG(
      ("nsHttpConnectionMgr::TryDispatchTransactionOnIdleConn, ent=%p, "
       "trans=%p, urgent=%d",
       ent, trans, urgentTrans));

  RefPtr<nsHttpConnection> conn =
      ent->GetIdleConnection(respectUrgency, urgentTrans, &onlyUrgent);

  if (allUrgent) {
    *allUrgent = onlyUrgent;
  }

  if (conn) {
    // This will update the class of the connection to be the class of
    // the transaction dispatched on it.
    ent->InsertIntoActiveConns(conn);
    nsresult rv = DispatchTransaction(ent, trans, conn);
    NS_ENSURE_SUCCESS(rv, rv);

    return NS_OK;
  }

  return NS_ERROR_NOT_AVAILABLE;
}

nsresult nsHttpConnectionMgr::TryDispatchExtendedCONNECTransaction(
    ConnectionEntry* aEnt, nsHttpTransaction* aTrans, nsHttpConnection* aConn) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(aTrans->IsWebsocketUpgrade() || aTrans->IsForWebTransport());
  MOZ_ASSERT(aConn);

  ExtendedCONNECTSupport extendedConnect = aConn->GetExtendedCONNECTSupport();
  LOG(("TryingDispatchTransaction: extended CONNECT"));
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t extAct = fb_http_cmgr5_ext_connect_act(
      static_cast<uint32_t>(extendedConnect),
      static_cast<uint32_t>(ExtendedCONNECTSupport::NO_SUPPORT),
      static_cast<uint32_t>(ExtendedCONNECTSupport::SUPPORTED),
      aTrans->IsForWebTransport() ? 1u : 0u);
  if (extAct == 1u || extAct == 2u) {
    LOG(
        ("TryingDispatchTransaction: no support for extended CONNECT over "
         "HTTP/2"));
    aTrans->DisableSpdy();
    if (extAct == 1u) {
      aTrans->Close(NS_ERROR_CONNECTION_REFUSED);
      return NS_ERROR_CONNECTION_REFUSED;
    }
    aTrans->MakeSticky();
    aTrans->MakeRestartable();
    return NS_ERROR_HTTP2_FALLBACK_TO_HTTP1;
  } else if (extAct == 3u) {
#else
  if (extendedConnect == ExtendedCONNECTSupport::NO_SUPPORT) {
    LOG(
        ("TryingDispatchTransaction: no support for extended CONNECT over "
         "HTTP/2"));
    // This is a transaction wants to do extended CONNECT and we already
    // have a h2 connection that do not support it, we should disable h2
    // for this transaction.
    aTrans->DisableSpdy();

    // WebTransport doesn’t allow to fall back to HTTP/1.1.
    if (aTrans->IsForWebTransport()) {
      // Callers from the pending queue expect a failed transaction to be
      // closed.
      aTrans->Close(NS_ERROR_CONNECTION_REFUSED);
      return NS_ERROR_CONNECTION_REFUSED;
    }

    // See the assertion in nsHttpConnectionMgr::OnMsgCompleteUpgrade.
    // Transactions used for WebSockets are expected to have
    // NS_HTTP_STICKY_CONNECTION, so we also need to call MakeRestartable to
    // allow them to restart successfully.
    aTrans->MakeSticky();
    aTrans->MakeRestartable();

    return NS_ERROR_HTTP2_FALLBACK_TO_HTTP1;
  } else if (extendedConnect == ExtendedCONNECTSupport::SUPPORTED) {
#endif
    LOG(("TryingDispatchTransaction: extended CONNECT supported"));

    // No limit for number of websockets, dispatch transaction to the
    // tunnel
    RefPtr<HttpConnectionBase> connToTunnel;
    nsresult rv =
        aConn->CreateTunnelStream(aTrans, getter_AddRefs(connToTunnel), true);
    if (rv == NS_ERROR_WEBTRANSPORT_SESSION_LIMIT_EXCEEDED) {
      LOG(
          ("TryingDispatchTransaction: WebTransport session limit "
           "exceeded"));
      return rv;
    }
    aEnt->InsertIntoExtendedCONNECTConns(connToTunnel);
    aTrans->SetConnection(nullptr);
    connToTunnel->SetInTunnel();  // tells conn it is already in tunnel
    if (aTrans->IsWebsocketUpgrade()) {
      aTrans->SetIsHttp2Websocket(true);
    }
    rv = DispatchTransaction(aEnt, aTrans, connToTunnel);
    // need to undo NonSticky bypass for transaction reset to continue
    // for correct websocket upgrade handling
    aTrans->MakeSticky();
    aTrans->SetResettingForTunnelConn(false);
    return rv;
  }

  // if we aren't sure that extended CONNECT is supported yet or we are
  // already at the connection limit then we queue the transaction
  LOG(
      ("TryingDispatchTransaction: unsure if extended CONNECT "
       "supported"));
  return NS_ERROR_NOT_AVAILABLE;
}

nsresult nsHttpConnectionMgr::DispatchTransaction(ConnectionEntry* ent,
                                                  nsHttpTransaction* trans,
                                                  HttpConnectionBase* conn) {
  uint32_t caps = trans->Caps();
  int32_t priority = trans->Priority();
  nsresult rv;

  LOG(
      ("nsHttpConnectionMgr::DispatchTransaction "
       "[ent-ci=%s %p trans=%p caps=%x conn=%p priority=%d isHttp2=%d "
       "isHttp3=%d]\n",
       ent->mConnInfo->HashKey().get(), ent, trans, caps, conn, priority,
       conn->UsingSpdy(), conn->UsingHttp3()));

  // It is possible for a rate-paced transaction to be dispatched independent
  // of the token bucket when the amount of parallelization has changed or
  // when a muxed connection (e.g. h2) becomes available.
  trans->CancelPacing(NS_OK);

  TimeStamp now = TimeStamp::Now();
  TimeDuration elapsed = now - trans->GetPendingTime();
  PerfStats::RecordMeasurement(PerfStats::Metric::HttpTransactionWaitTime,
                               elapsed);

  PROFILER_MARKER(
      "DispatchTransaction", NETWORK,
      MarkerOptions(MarkerThreadId::MainThread(),
                    MarkerTiming::Interval(trans->GetPendingTime(), now)),
      UrlMarker, trans->GetUrl(), elapsed, trans->ChannelId());

  nsAutoCString httpVersionkey("h1"_ns);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr5_dispatch_is_muxed(conn->UsingSpdy() ? 1u : 0u,
                                      conn->UsingHttp3() ? 1u : 0u) != 0) {
    LOG(
        ("Spdy Dispatch Transaction via Activate(). Transaction host = %s, "
         "Connection host = %s\n",
         trans->ConnectionInfo()->Origin(), conn->ConnectionInfo()->Origin()));
    rv = conn->Activate(trans, caps, priority);
    if (fb_http_cmgr5_dispatch_record_wait(
            NS_SUCCEEDED(rv) ? 1u : 0u,
            trans->GetPendingTime().IsNull() ? 1u : 0u) != 0) {
#else
  if (conn->UsingSpdy() || conn->UsingHttp3()) {
    LOG(
        ("Spdy Dispatch Transaction via Activate(). Transaction host = %s, "
         "Connection host = %s\n",
         trans->ConnectionInfo()->Origin(), conn->ConnectionInfo()->Origin()));
    rv = conn->Activate(trans, caps, priority);
    if (NS_SUCCEEDED(rv) && !trans->GetPendingTime().IsNull()) {
#endif
      if (conn->UsingSpdy()) {
        httpVersionkey = "h2"_ns;
        glean::http::transaction_wait_time_spdy.AccumulateRawDuration(
            now - trans->GetPendingTime());
      } else {
        httpVersionkey = "h3"_ns;
        glean::http::transaction_wait_time_http3.AccumulateRawDuration(
            now - trans->GetPendingTime());
      }
      trans->SetPendingTime(false);
    }
    return rv;
  }

  MOZ_ASSERT(conn && !conn->Transaction(),
             "DispatchTranaction() on non spdy active connection");

  rv = DispatchAbstractTransaction(ent, trans, caps, conn, priority);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm2_dispatch_stats_ok(
          NS_SUCCEEDED(rv) ? 1u : 0u,
          (NS_SUCCEEDED(rv) && trans->GetPendingTime().IsNull()) ? 1u : 0u) !=
      0) {
#else
  if (NS_SUCCEEDED(rv) && !trans->GetPendingTime().IsNull()) {
#endif
    glean::http::transaction_wait_time_http.AccumulateRawDuration(
        now - trans->GetPendingTime());
    trans->SetPendingTime(false);
  }
  return rv;
}

// Use this method for dispatching nsAHttpTransction's. It can only safely be
// used upon first use of a connection when NPN has not negotiated SPDY vs
// HTTP/1 yet as multiplexing onto an existing SPDY session requires a
// concrete nsHttpTransaction
nsresult nsHttpConnectionMgr::DispatchAbstractTransaction(
    ConnectionEntry* ent, nsAHttpTransaction* aTrans, uint32_t caps,
    HttpConnectionBase* conn, int32_t priority) {
  MOZ_ASSERT(ent);

  nsresult rv;
  MOZ_ASSERT(!conn->UsingSpdy(),
             "Spdy Must Not Use DispatchAbstractTransaction");
  LOG(
      ("nsHttpConnectionMgr::DispatchAbstractTransaction "
       "[ci=%s trans=%p caps=%x conn=%p]\n",
       ent->mConnInfo->HashKey().get(), aTrans, caps, conn));

  RefPtr<nsAHttpTransaction> transaction(aTrans);
  RefPtr<ConnectionHandle> handle = new ConnectionHandle(conn);

  // give the transaction the indirect reference to the connection.
  transaction->SetConnection(handle);

  rv = conn->Activate(transaction, caps, priority);
  if (NS_FAILED(rv)) {
    LOG(("  conn->Activate failed [rv=%" PRIx32 "]\n",
         static_cast<uint32_t>(rv)));
    DebugOnly<nsresult> rv_remove = ent->RemoveActiveConnection(conn);
    MOZ_ASSERT(NS_SUCCEEDED(rv_remove));

    // sever back references to connection, and do so without triggering
    // a call to ReclaimConnection ;-)
    transaction->SetConnection(nullptr);
    handle->Reset();  // destroy the connection
  }

  return rv;
}

nsresult nsHttpConnectionMgr::ProcessNewTransaction(nsHttpTransaction* trans) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  // since "adds" and "cancels" are processed asynchronously and because
  // various events might trigger an "add" directly on the socket thread,
  // we must take care to avoid dispatching a transaction that has already
  // been canceled (see bug 190001).
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr5_process_new_drop_canceled(
          NS_FAILED(trans->Status()) ? 1u : 0u) != 0) {
#else
  if (NS_FAILED(trans->Status())) {
#endif
    LOG(("  transaction was canceled... dropping event!\n"));
    return NS_OK;
  }

  // Make sure a transaction is not in a pending queue.
  CheckTransInPendingQueue(trans);

  trans->SetPendingTime();

  PROFILER_MARKER("ProcessNewTransaction", NETWORK,
                  MarkerThreadId::MainThread(), UrlMarker, trans->GetUrl(),
                  TimeDuration::Zero(), trans->ChannelId());

  nsresult rv = NS_OK;
  nsHttpConnectionInfo* ci = trans->ConnectionInfo();
  MOZ_ASSERT(ci);
  MOZ_ASSERT(!ci->IsHttp3() || !(trans->Caps() & NS_HTTP_DISALLOW_HTTP3));

  bool isWildcard = false;
  ConnectionEntry* ent = GetOrCreateConnectionEntry(
      ci, trans->Caps() & NS_HTTP_DISALLOW_HTTP2_PROXY,
      trans->Caps() & NS_HTTP_DISALLOW_SPDY,
      trans->Caps() & NS_HTTP_DISALLOW_HTTP3, &isWildcard);
  MOZ_ASSERT(ent);

  if (nsHttpHandler::EchConfigEnabled(ci->IsHttp3())) {
    ent->MaybeUpdateEchConfig(ci);
  }

  // Check if the transaction already has a sticky reference to a connection.
  // If so, then we can just use it directly by transferring its reference
  // to the new connection variable instead of searching for a new one

  nsAHttpConnection* wrappedConnection = trans->Connection();
  RefPtr<HttpConnectionBase> conn;
  RefPtr<PendingTransactionInfo> pendingTransInfo;
  if (wrappedConnection) conn = wrappedConnection->TakeHttpConnection();

  if (conn) {
    MOZ_ASSERT(trans->Caps() & NS_HTTP_STICKY_CONNECTION);
    LOG(
        ("nsHttpConnectionMgr::ProcessNewTransaction trans=%p "
         "sticky connection=%p\n",
         trans, conn.get()));

    if (!ent->IsInActiveConns(conn)) {
      LOG(
          ("nsHttpConnectionMgr::ProcessNewTransaction trans=%p "
           "sticky connection=%p needs to go on the active list\n",
           trans, conn.get()));

      // make sure it isn't on the idle list - we expect this to be an
      // unknown fresh connection
      MOZ_ASSERT(!ent->IsInIdleConnections(conn));
      MOZ_ASSERT(!conn->IsExperienced());

      ent->InsertIntoActiveConns(conn);  // make it active
    }

    trans->SetConnection(nullptr);
    rv = DispatchTransaction(ent, trans, conn);
  } else if (isWildcard) {
    // Determine which connections we want to use.
    // - If this is an HTTP/3 proxy connection (`isHttp3Proxy == true`), we only
    //   want to consider existing HTTP/3 connections, so we set aNoHttp2 = true
    //   and aNoHttp3 = false.
    // - Otherwise (`isHttp3Proxy == false`), we are looking for a regular
    //   HTTP/2 connection, so we set aNoHttp2 = false and aNoHttp3 = true.
    bool isHttp3Proxy = ci->IsHttp3ProxyConnection();
    RefPtr<HttpConnectionBase> conn =
        GetH2orH3ActiveConn(ent, isHttp3Proxy, !isHttp3Proxy);
    if (!conn) {
      // The wildcard entry may hold the other protocol than
      // ci->IsHttp3ProxyConnection() suggests (outer proxy raced h2/h3); accept
      // either rather than dereferencing null.
      conn = GetH2orH3ActiveConn(ent, false, false);
    }
    if (ci->UsingHttpsProxy() && ci->UsingConnect()) {
      LOG(("About to create new tunnel conn from [%p]", conn.get()));
      ConnectionEntry* specificEnt = mCT.GetWeak(ci->HashKey());

      if (!specificEnt) {
        specificEnt = new ConnectionEntry(ci, mPendingQEntries);
        mCT.InsertOrUpdate(ci->HashKey(), RefPtr{specificEnt});
      }

      ent = specificEnt;
      bool atLimit = AtActiveConnectionLimit(ent, trans->Caps(), true);
      if (atLimit) {
        LOG(("hit limit in proxy conn"));
        rv = NS_ERROR_NOT_AVAILABLE;
      } else if (!conn) {
        // The outer proxy connection should be in this wildcard entry by now
        // (MoveToWildCardConnEntry put it there). If it is not, the transaction
        // goes back on the pending queue and waits for one, as the limit case
        // above does.
        MOZ_ASSERT(false, "wildcard entry has no connection to tunnel through");
        LOG(("no active conn for proxy tunnel; pending trans=%p", trans));
        rv = NS_ERROR_NOT_AVAILABLE;
      } else if (ShouldUseInnerConnectionAttempt(ent->mConnInfo, trans)) {
        // Publish only once CONNECT, and the inner handshake for an https
        // origin, have succeeded.
        pendingTransInfo = new PendingTransactionInfo(trans);
        rv = ent->StartInnerConnectionEstablishment(trans, trans->Caps(), conn,
                                                    pendingTransInfo);
        if (NS_SUCCEEDED(rv)) {
          // The attempt takes it back out of the pending queue.
          rv = NS_ERROR_NOT_AVAILABLE;
        }
      } else {
        RefPtr<HttpConnectionBase> newTunnel;
        conn->CreateTunnelStream(trans, getter_AddRefs(newTunnel));

        ent->InsertIntoActiveConns(newTunnel);
        trans->SetConnection(nullptr);
        newTunnel->SetInTunnel();
        rv = DispatchTransaction(ent, trans, newTunnel);
        // need to undo the bypass for transaction reset for proxy
        trans->MakeNonRestartable();
      }
    } else {
      rv = DispatchTransaction(ent, trans, conn);
    }
  } else {
    if (!ent->AllowHttp2()) {
      trans->DisableSpdy();
    }
    pendingTransInfo = new PendingTransactionInfo(trans);
    rv = TryDispatchTransaction(ent, false, pendingTransInfo);
  }

  if (NS_SUCCEEDED(rv)) {
    LOG(("  ProcessNewTransaction Dispatch Immediately trans=%p\n", trans));
    return rv;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm2_process_rv_not_avail(
          static_cast<uint32_t>(rv),
          static_cast<uint32_t>(NS_ERROR_NOT_AVAILABLE)) != 0) {
#else
  if (rv == NS_ERROR_NOT_AVAILABLE) {
#endif
    if (!pendingTransInfo) {
      pendingTransInfo = new PendingTransactionInfo(trans);
    }

    ent->InsertTransaction(pendingTransInfo);
    return NS_OK;
  }

  LOG(("  ProcessNewTransaction Hard Error trans=%p rv=%" PRIx32 "\n", trans,
       static_cast<uint32_t>(rv)));
  return rv;
}

void nsHttpConnectionMgr::IncrementActiveConnCount() {
  mNumActiveConns++;
  ActivateTimeoutTick();
}

void nsHttpConnectionMgr::DecrementActiveConnCount(HttpConnectionBase* conn) {
  MOZ_DIAGNOSTIC_ASSERT(mNumActiveConns > 0);
#ifdef MOZ_FIREBLOOD_GECKO
  mNumActiveConns = fb_http_cmgr5_dec_active_count(mNumActiveConns);
  RefPtr<nsHttpConnection> connTCP = do_QueryObject(conn);
  if (fb_http_cmgr5_dec_spdy_h3_count(
          connTCP ? 1u : 0u,
          (connTCP && connTCP->EverUsedSpdy()) ? 1u : 0u) != 0) {
    mNumSpdyHttp3ActiveConns--;
  }
#else
  if (mNumActiveConns > 0) {
    mNumActiveConns--;
  }

  RefPtr<nsHttpConnection> connTCP = do_QueryObject(conn);
  if (!connTCP || connTCP->EverUsedSpdy()) mNumSpdyHttp3ActiveConns--;
#endif
  ConditionallyStopTimeoutTick();
}

void nsHttpConnectionMgr::StartedConnect() {
  mNumActiveConns++;
  ActivateTimeoutTick();  // likely disabled by RecvdConnect()
}

void nsHttpConnectionMgr::RecvdConnect() {
  MOZ_DIAGNOSTIC_ASSERT(mNumActiveConns > 0);
#ifdef MOZ_FIREBLOOD_GECKO
  mNumActiveConns = fb_net_hcm2_recvd_dec_active(mNumActiveConns);
#else
  if (mNumActiveConns > 0) {
    mNumActiveConns--;
  }
#endif

  ConditionallyStopTimeoutTick();
}

void nsHttpConnectionMgr::DispatchSpdyPendingQ(
    nsTArray<RefPtr<PendingTransactionInfo>>& pendingQ, ConnectionEntry* ent,
    HttpConnectionBase* connH2, HttpConnectionBase* connH3) {
  if (pendingQ.Length() == 0) {
    return;
  }

  nsTArray<RefPtr<PendingTransactionInfo>> leftovers;
  uint32_t index;
  // Dispatch all the transactions we can
#ifdef MOZ_FIREBLOOD_GECKO
  for (index = 0;
       fb_net_hcm2_pending_loop_ok(
           index, pendingQ.Length(),
           (connH3 && connH3->CanDirectlyActivate()) ? 1u : 0u,
           (connH2 && connH2->CanDirectlyActivate()) ? 1u : 0u) != 0;
       ++index) {
#else
  for (index = 0; index < pendingQ.Length() &&
                  ((connH3 && connH3->CanDirectlyActivate()) ||
                   (connH2 && connH2->CanDirectlyActivate()));
       ++index) {
#endif
    PendingTransactionInfo* pendingTransInfo = pendingQ[index];

    // We can not dispatch NS_HTTP_ALLOW_KEEPALIVE transactions.
    // For WebTransport case, we can't dispatch the transaction here. We need to
    // put the transaction back, so TryDispatchTransaction can be called later.
    // TODO: this is hacky and should be improved.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr5_spdy_pending_skip(
            (pendingTransInfo->Transaction()->Caps() & NS_HTTP_ALLOW_KEEPALIVE)
                ? 1u
                : 0u,
            pendingTransInfo->Transaction()->IsResettingForTunnelConn() ? 1u
                                                                        : 0u) !=
        0) {
      leftovers.AppendElement(pendingTransInfo);
      continue;
    }

    HttpConnectionBase* conn = nullptr;
    const uint32_t pick = fb_http_cmgr5_spdy_pending_pick(
        (pendingTransInfo->Transaction()->Caps() & NS_HTTP_DISALLOW_HTTP3) ? 1u
                                                                           : 0u,
        (connH3 && connH3->CanDirectlyActivate()) ? 1u : 0u,
        (pendingTransInfo->Transaction()->Caps() & NS_HTTP_DISALLOW_SPDY) ? 1u
                                                                          : 0u,
        (connH2 && connH2->CanDirectlyActivate()) ? 1u : 0u);
    if (pick == 1u) {
      conn = connH3;
    } else if (pick == 2u) {
      conn = connH2;
    } else {
      leftovers.AppendElement(pendingTransInfo);
      continue;
    }
#else
    if (!(pendingTransInfo->Transaction()->Caps() & NS_HTTP_ALLOW_KEEPALIVE) ||
        pendingTransInfo->Transaction()->IsResettingForTunnelConn()) {
      leftovers.AppendElement(pendingTransInfo);
      continue;
    }

    // Try dispatching on HTTP3 first
    HttpConnectionBase* conn = nullptr;
    if (!(pendingTransInfo->Transaction()->Caps() & NS_HTTP_DISALLOW_HTTP3) &&
        connH3 && connH3->CanDirectlyActivate()) {
      conn = connH3;
    } else if (!(pendingTransInfo->Transaction()->Caps() &
                 NS_HTTP_DISALLOW_SPDY) &&
               connH2 && connH2->CanDirectlyActivate()) {
      conn = connH2;
    } else {
      leftovers.AppendElement(pendingTransInfo);
      continue;
    }
#endif

    nsresult rv =
        DispatchTransaction(ent, pendingTransInfo->Transaction(), conn);
    if (NS_FAILED(rv)) {
      // Dispatching a transaction to an existing HTTP/2 session should not
      // fail. The only expected failure here is
      // NS_ERROR_LOCAL_NETWORK_ACCESS_DENIED (e.g., when a
      // speculative/preconnected HTTP/2 session was created before). Any other
      // rv indicates a bug.
      MOZ_ASSERT(rv == NS_ERROR_LOCAL_NETWORK_ACCESS_DENIED,
                 "Dispatch H2 transaction should only fail with Local Network "
                 "Access denied");
      LOG(("ProcessSpdyPendingQ Dispatch Transaction failed trans=%p\n",
           pendingTransInfo->Transaction()));
      pendingTransInfo->Transaction()->Close(rv);
    }
  }

  // Slurp up the rest of the pending queue into our leftovers bucket (we
  // might have some left if conn->CanDirectlyActivate returned false)
  for (; index < pendingQ.Length(); ++index) {
    PendingTransactionInfo* pendingTransInfo = pendingQ[index];
    leftovers.AppendElement(pendingTransInfo);
  }

  // Put the leftovers back in the pending queue and get rid of the
  // transactions we dispatched
  pendingQ = std::move(leftovers);
}

void nsHttpConnectionMgr::MaybeRemoveEntryFromPendingSet(ConnectionEntry* ent) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr5_can_remove_pending_set(
          ent->PendingQueueIsEmpty() ? 1u : 0u,
          ent->UrgentStartQueueIsEmpty() ? 1u : 0u) != 0) {
#else
  if (ent->PendingQueueIsEmpty() && ent->UrgentStartQueueIsEmpty()) {
#endif
    mPendingQEntries.Remove(ent);
  }
}

// This function tries to dispatch the pending h2 or h3 transactions on
// the connection entry sent in as an argument. It will do so on the
// active h2 or h3 connection either in that same entry or from the
// coalescing hash table
void nsHttpConnectionMgr::ProcessSpdyPendingQ(ConnectionEntry* ent) {
  // Look for one HTTP2 and one HTTP3 connection.
  // We may have transactions that have NS_HTTP_DISALLOW_SPDY/HTTP3 set
  // and we may need an alternative.
  HttpConnectionBase* connH3 = GetH2orH3ActiveConn(ent, true, false);
  HttpConnectionBase* connH2 = GetH2orH3ActiveConn(ent, false, true);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr6_spdy_q_active_ok(
          connH3 ? 1u : 0u, (connH3 && connH3->CanDirectlyActivate()) ? 1u : 0u,
          connH2 ? 1u : 0u,
          (connH2 && connH2->CanDirectlyActivate()) ? 1u : 0u) == 0) {
#else
  if ((!connH3 || !connH3->CanDirectlyActivate()) &&
      (!connH2 || !connH2->CanDirectlyActivate())) {
#endif
    return;
  }

  nsTArray<RefPtr<PendingTransactionInfo>> urgentQ;
  ent->AppendPendingUrgentStartQ(urgentQ);
  DispatchSpdyPendingQ(urgentQ, ent, connH2, connH3);
  for (const auto& transactionInfo : Reversed(urgentQ)) {
    ent->InsertTransaction(transactionInfo);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm2_process_spdy_stop(
          (connH3 && connH3->CanDirectlyActivate()) ? 1u : 0u,
          (connH2 && connH2->CanDirectlyActivate()) ? 1u : 0u) != 0) {
#else
  if ((!connH3 || !connH3->CanDirectlyActivate()) &&
      (!connH2 || !connH2->CanDirectlyActivate())) {
#endif
    return;
  }

  nsTArray<RefPtr<PendingTransactionInfo>> pendingQ;
  // XXX Get all transactions for SPDY currently.
  ent->AppendPendingQForNonFocusedWindows(0, pendingQ);
  DispatchSpdyPendingQ(pendingQ, ent, connH2, connH3);

  // Put the leftovers back in the pending queue.
  for (const auto& transactionInfo : pendingQ) {
    ent->InsertTransaction(transactionInfo);
  }
}

void nsHttpConnectionMgr::OnMsgProcessAllSpdyPendingQ(int32_t, ARefBase*) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::OnMsgProcessAllSpdyPendingQ\n"));
  AutoTArray<RefPtr<ConnectionEntry>, 16> entries;
  for (ConnectionEntry* entry : mPendingQEntries) {
    entries.AppendElement(entry);
  }
  for (const auto& entry : entries) {
    ProcessSpdyPendingQ(entry.get());
    MaybeRemoveEntryFromPendingSet(entry.get());
  }
}

// Given a connection entry, return an active h2 or h3 connection
// that can be directly activated or null.
HttpConnectionBase* nsHttpConnectionMgr::GetH2orH3ActiveConn(
    ConnectionEntry* ent, bool aNoHttp2, bool aNoHttp3) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr5_h2_or_h3_both_disabled(aNoHttp2 ? 1u : 0u,
                                           aNoHttp3 ? 1u : 0u) != 0) {
#else
  if (aNoHttp2 && aNoHttp3) {
#endif
    return nullptr;
  }
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(ent);

  HttpConnectionBase* conn = ent->GetH2orH3ActiveConn(aNoHttp2, aNoHttp3);
  if (conn) {
    return conn;
  }

  nsHttpConnectionInfo* ci = ent->mConnInfo;

  // there was no active HTTP2/3 connection in the connection entry, but
  // there might be one in the hash table for coalescing
  HttpConnectionBase* existingConn =
      FindCoalescableConnection(ent, false, aNoHttp2, aNoHttp3);
  if (existingConn) {
    LOG(
        ("GetH2orH3ActiveConn() request for ent %p %s "
         "found an active connection %p in the coalescing hashtable\n",
         ent, ci->HashKey().get(), existingConn));
    return existingConn;
  }

  LOG(
      ("GetH2orH3ActiveConn() request for ent %p %s "
       "did not find an active connection\n",
       ent, ci->HashKey().get()));
  return nullptr;
}

//-----------------------------------------------------------------------------

void nsHttpConnectionMgr::AbortAndCloseAllConnections(int32_t, ARefBase*) {
  if (!OnSocketThread()) {
    (void)PostEvent(&nsHttpConnectionMgr::AbortAndCloseAllConnections);
    return;
  }

  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::AbortAndCloseAllConnections\n"));
  for (auto iter = mCT.Iter(); !iter.Done(); iter.Next()) {
    RefPtr<ConnectionEntry> ent = iter.Data();

    // Close all active connections.
    ent->CloseActiveConnections();

    // Close all idle connections.
    ent->CloseIdleConnections();

    // Close tunneled connections
    ent->CloseExtendedCONNECTConnections();

    ent->ClosePendingConnections();

    // Close all pending transactions.
    ent->CancelAllTransactions(NS_ERROR_ABORT);

    // Close all half open tcp connections.
    ent->CloseAllConnectionAttempts();

    iter.Remove();
  }

  mPendingQEntries.Clear();
  mActiveTransactions[false].Clear();
  mActiveTransactions[true].Clear();
}

void nsHttpConnectionMgr::OnMsgShutdown(int32_t, ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::OnMsgShutdown\n"));

  gHttpHandler->StopRequestTokenBucket();
  AbortAndCloseAllConnections(0, nullptr);

  // If all idle connections are removed we can stop pruning dead
  // connections.
  ConditionallyStopPruneDeadConnectionsTimer();

  if (mTimeoutTick) {
    mTimeoutTick->Cancel();
    mTimeoutTick = nullptr;
    mTimeoutTickArmed = false;
  }
  if (mTimer) {
    mTimer->Cancel();
    mTimer = nullptr;
  }
  if (mTrafficTimer) {
    mTrafficTimer->Cancel();
    mTrafficTimer = nullptr;
  }
  DestroyThrottleTicker();

  mCoalescingHash.Clear();

#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t priority = fb_http_cmgr6_shutdown_prio(
      StaticPrefs::network_trr_high_priority_events() ? 1u : 0u,
      nsIRunnablePriority::PRIORITY_NORMAL,
      nsIRunnablePriority::PRIORITY_MEDIUMHIGH);
#else
  uint32_t priority = nsIRunnablePriority::PRIORITY_NORMAL;
  if (StaticPrefs::network_trr_high_priority_events()) {
    priority = nsIRunnablePriority::PRIORITY_MEDIUMHIGH;
  }
#endif

  // signal shutdown complete
  nsCOMPtr<nsIRunnable> runnable = new ConnEvent(
      this, &nsHttpConnectionMgr::OnMsgShutdownConfirm, 0, param, priority);
  NS_DispatchToMainThread(runnable);
}

void nsHttpConnectionMgr::OnMsgShutdownConfirm(int32_t priority,
                                               ARefBase* param) {
  MOZ_ASSERT(NS_IsMainThread());
  LOG(("nsHttpConnectionMgr::OnMsgShutdownConfirm\n"));

  BoolWrapper* shutdown = static_cast<BoolWrapper*>(param);
  shutdown->mBool = true;
}

void nsHttpConnectionMgr::OnMsgNewTransaction(int32_t priority,
                                              ARefBase* param) {
  nsHttpTransaction* trans = static_cast<nsHttpTransaction*>(param);

  LOG(("nsHttpConnectionMgr::OnMsgNewTransaction [trans=%p]\n", trans));
  trans->SetPriority(priority);
  nsresult rv = ProcessNewTransaction(trans);
  if (NS_FAILED(rv)) trans->Close(rv);  // for whatever its worth
}

void nsHttpConnectionMgr::OnMsgNewTransactionWithStickyConn(int32_t priority,
                                                            ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  NewTransactionData* data = static_cast<NewTransactionData*>(param);
  LOG(
      ("nsHttpConnectionMgr::OnMsgNewTransactionWithStickyConn "
       "[trans=%p, transWithStickyConn=%p, conn=%p]\n",
       data->mTrans.get(), data->mTransWithStickyConn.get(),
       data->mTransWithStickyConn->Connection()));

  MOZ_ASSERT(data->mTransWithStickyConn &&
             data->mTransWithStickyConn->Caps() & NS_HTTP_STICKY_CONNECTION);

  data->mTrans->SetPriority(data->mPriority);

  RefPtr<nsAHttpConnection> conn = data->mTransWithStickyConn->Connection();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr6_sticky_reuse_ok(
          conn ? 1u : 0u, (conn && conn->IsPersistent()) ? 1u : 0u) != 0) {
#else
  if (conn && conn->IsPersistent()) {
#endif
    // This is so far a workaround to only reuse persistent
    // connection for authentication retry. See bug 459620 comment 4
    // for details.
    LOG((" Reuse connection [%p] for transaction [%p]", conn.get(),
         data->mTrans.get()));
    data->mTrans->SetConnection(conn);
  }

  nsresult rv = ProcessNewTransaction(data->mTrans);
  if (NS_FAILED(rv)) {
    data->mTrans->Close(rv);  // for whatever its worth
  }
}

void nsHttpConnectionMgr::OnMsgReschedTransaction(int32_t priority,
                                                  ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::OnMsgReschedTransaction [trans=%p]\n", param));

  RefPtr<nsHttpTransaction> trans = static_cast<nsHttpTransaction*>(param);
  trans->SetPriority(priority);

  if (!trans->ConnectionInfo()) {
    return;
  }
  ConnectionEntry* ent = mCT.GetWeak(trans->ConnectionInfo()->HashKey());

  if (ent) {
    ent->ReschedTransaction(trans);
  }
}

void nsHttpConnectionMgr::OnMsgUpdateClassOfServiceOnTransaction(
    ClassOfService cos, ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(
      ("nsHttpConnectionMgr::OnMsgUpdateClassOfServiceOnTransaction "
       "[trans=%p]\n",
       param));

  nsHttpTransaction* trans = static_cast<nsHttpTransaction*>(param);

  ClassOfService previous = trans->GetClassOfService();
  trans->SetClassOfService(cos);

  // incremental change alone will not trigger a reschedule
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr6_cos_triggers_resched(
          previous.Flags(), cos.Flags(),
          NS_HTTP_LOAD_AS_BLOCKING | NS_HTTP_LOAD_UNBLOCKED) != 0) {
#else
  if ((previous.Flags() ^ cos.Flags()) &
      (NS_HTTP_LOAD_AS_BLOCKING | NS_HTTP_LOAD_UNBLOCKED)) {
#endif
    (void)RescheduleTransaction(trans, trans->Priority());
  }
}

void nsHttpConnectionMgr::OnMsgCancelTransaction(int32_t reason,
                                                 ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::OnMsgCancelTransaction [trans=%p]\n", param));

  nsresult closeCode = static_cast<nsresult>(reason);

  // caller holds a ref to param/trans on stack
  nsHttpTransaction* trans = static_cast<nsHttpTransaction*>(param);

  //
  // if the transaction owns a connection and the transaction is not done,
  // then ask the connection to close the transaction.  otherwise, close the
  // transaction directly (removing it from the pending queue first).
  //
  RefPtr<nsAHttpConnection> conn(trans->Connection());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr6_cancel_close_conn(conn ? 1u : 0u,
                                      trans->IsDone() ? 1u : 0u) != 0) {
#else
  if (conn && !trans->IsDone()) {
#endif
    conn->CloseTransaction(trans, closeCode);
  } else {
    ConnectionEntry* ent = nullptr;
    if (trans->ConnectionInfo()) {
      ent = mCT.GetWeak(trans->ConnectionInfo()->HashKey());
    }
    // The transaction's connection info can change after it was queued (e.g.
    // DisableSpdy() re-keys it in ProcessNewTransaction), so also look in the
    // entry it was actually inserted into.
    nsAutoCString queuedHashKey;
    trans->GetHashKeyOfConnectionEntry(queuedHashKey);
    if (RemoveTransFromConnEntry(trans, queuedHashKey) ||
        (ent && ent->RemoveTransFromPendingQ(trans))) {
      LOG(
          ("nsHttpConnectionMgr::OnMsgCancelTransaction [trans=%p]"
           " removed from pending queue\n",
           trans));
    }

    trans->Close(closeCode);

    // Cancel is a pretty strong signal that things might be hanging
    // so we want to cancel any null transactions related to this connection
    // entry. They are just optimizations, but they aren't hooked up to
    // anything that might get canceled from the rest of gecko, so best
    // to assume that's what was meant by the cancel we did receive if
    // it only applied to something in the queue.
    if (ent) {
      ent->CloseAllActiveConnsWithNullTransactcion(closeCode);
    }
  }
}

void nsHttpConnectionMgr::OnMsgProcessPendingQ(int32_t, ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  nsHttpConnectionInfo* ci = static_cast<nsHttpConnectionInfo*>(param);

  if (!ci) {
    LOG(("nsHttpConnectionMgr::OnMsgProcessPendingQ [ci=nullptr]\n"));
    // Try and dispatch everything
    for (const auto& entry : mCT.Values()) {
      (void)ProcessPendingQForEntry(entry.get(), true);
    }
    return;
  }

  LOG(("nsHttpConnectionMgr::OnMsgProcessPendingQ [ci=%s]\n",
       ci->HashKey().get()));

  // start by processing the queue identified by the given connection info.
  ConnectionEntry* ent = mCT.GetWeak(ci->HashKey());
#ifdef MOZ_FIREBLOOD_GECKO
  const bool dispatchedEnt = ent && ProcessPendingQForEntry(ent, false);
  if (fb_http_cmgr6_process_pending_fallback(
          ent ? 1u : 0u, dispatchedEnt ? 1u : 0u) != 0) {
#else
  if (!(ent && ProcessPendingQForEntry(ent, false))) {
#endif
    // if we reach here, it means that we couldn't dispatch a transaction
    // for the specified connection info.  walk the connection table...
    for (const auto& entry : mCT.Values()) {
      if (ProcessPendingQForEntry(entry.get(), false)) {
        break;
      }
    }
  }
}

nsresult nsHttpConnectionMgr::CancelTransactions(nsHttpConnectionInfo* ci,
                                                 nsresult code) {
  LOG(("nsHttpConnectionMgr::CancelTransactions %s\n", ci->HashKey().get()));

  int32_t intReason = static_cast<int32_t>(code);
  return PostEvent(&nsHttpConnectionMgr::OnMsgCancelTransactions, intReason,
                   ci);
}

void nsHttpConnectionMgr::OnMsgCancelTransactions(int32_t code,
                                                  ARefBase* param) {
  nsresult reason = static_cast<nsresult>(code);
  nsHttpConnectionInfo* ci = static_cast<nsHttpConnectionInfo*>(param);
  ConnectionEntry* ent = mCT.GetWeak(ci->HashKey());
  LOG(("nsHttpConnectionMgr::OnMsgCancelTransactions %s %p\n",
       ci->HashKey().get(), ent));
  if (ent) {
    ent->CancelAllTransactions(reason);
  }
}

void nsHttpConnectionMgr::OnMsgPruneDeadConnections(int32_t, ARefBase*) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::OnMsgPruneDeadConnections\n"));

  // Reset mTimeOfNextWakeUp so that we can find a new shortest value.
  mTimeOfNextWakeUp = UINT64_MAX;

  // Prune dead connections from entries that have idle or active connections.
  // Empty entries are always removed regardless of table size.
#ifdef MOZ_FIREBLOOD_GECKO
  bool shouldPrune =
      fb_http_cmgr6_should_prune_dead(
          mNumIdleConns, mNumActiveConns,
          StaticPrefs::network_http_http2_enabled() ? 1u : 0u) != 0;
#else
  bool shouldPrune =
      mNumIdleConns ||
      (mNumActiveConns && StaticPrefs::network_http_http2_enabled());
#endif

  for (auto iter = mCT.Iter(); !iter.Done(); iter.Next()) {
    RefPtr<ConnectionEntry> ent = iter.Data();

    LOG(("  pruning [ci=%s]\n", ent->mConnInfo->HashKey().get()));

    if (shouldPrune) {
      // Find out how long it will take for next idle connection to not
      // be reusable anymore.
      uint32_t timeToNextExpire = ent->PruneDeadConnections();

      // If time to next expire found is shorter than time to next
      // wake-up, we need to change the time for next wake-up.
      if (timeToNextExpire != UINT32_MAX) {
        uint32_t now = NowInSeconds();
        uint64_t timeOfNextExpire = now + timeToNextExpire;
        // If pruning of dead connections is not already scheduled to
        // happen or time found for next connection to expire is is
        // before mTimeOfNextWakeUp, we need to schedule the pruning to
        // happen after timeToNextExpire.
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_http_cmgr6_prune_reschedule_timer(
                mTimer ? 1u : 0u, timeOfNextExpire, mTimeOfNextWakeUp) != 0) {
#else
        if (!mTimer || timeOfNextExpire < mTimeOfNextWakeUp) {
#endif
          PruneDeadConnectionsAfter(timeToNextExpire);
        }
      } else {
        ConditionallyStopPruneDeadConnectionsTimer();
      }
    }

    ent->RemoveEmptyPendingQ();

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr6_remove_empty_entry(ent->IsEmpty() ? 1u : 0u) != 0) {
#else
    if (ent->IsEmpty()) {
#endif
      LOG(("    removing empty connection entry\n"));
      mPendingQEntries.Remove(ent.get());
      iter.Remove();
      continue;
    }

    if (shouldPrune) {
      ent->Compact();
    }
  }
}

void nsHttpConnectionMgr::OnMsgPruneNoTraffic(int32_t, ARefBase*) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::OnMsgPruneNoTraffic\n"));

  // Prune connections without traffic
  for (const RefPtr<ConnectionEntry>& ent : mCT.Values()) {
    // Close the connections with no registered traffic.
    ent->PruneNoTraffic();
  }

  mPruningNoTraffic = false;  // not pruning anymore
}

void nsHttpConnectionMgr::OnMsgVerifyTraffic(int32_t, ARefBase*) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::OnMsgVerifyTraffic\n"));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr6_verify_traffic_skip(mPruningNoTraffic ? 1u : 0u) != 0) {
#else
  if (mPruningNoTraffic) {
#endif
    // Called in the time gap when the timeout to prune notraffic
    // connections has triggered but the pruning hasn't happened yet.
    return;
  }

  mCoalescingHash.Clear();

  // Mark connections for traffic verification
  for (const auto& entry : mCT.Values()) {
    entry->ResetIPFamilyPreference();
    entry->VerifyTraffic();
  }

  // If the timer is already there. we just re-init it
  if (!mTrafficTimer) {
    mTrafficTimer = NS_NewTimer();
  }

  // failure to create a timer is not a fatal error, but dead
  // connections will not be cleaned up as nicely
  if (mTrafficTimer) {
    // Give active connections time to get more traffic before killing
    // them off. Default: 5000 milliseconds
    mTrafficTimer->Init(this, gHttpHandler->NetworkChangedTimeout(),
                        nsITimer::TYPE_ONE_SHOT);
  } else {
    NS_WARNING("failed to create timer for VerifyTraffic!");
  }
  // Calling ActivateTimeoutTick to ensure the next timeout tick is 1s.
  ActivateTimeoutTick();
}

void nsHttpConnectionMgr::OnMsgDoShiftReloadConnectionCleanup(int32_t aIdleOnly,
                                                              ARefBase* param) {
  LOG(
      ("nsHttpConnectionMgr::OnMsgDoShiftReloadConnectionCleanup "
       "[idleOnly=%d]\n",
       aIdleOnly));
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  nsHttpConnectionInfo* ci = static_cast<nsHttpConnectionInfo*>(param);

  if (ci) {
    const OriginAttributes& oa = ci->GetOriginAttributes();
    for (auto iter = mCoalescingHash.Iter(); !iter.Done(); iter.Next()) {
      iter.Data()->RemoveElementsBy([&oa](const CoalescedConnection& aEntry) {
        RefPtr<HttpConnectionBase> conn = do_QueryReferent(aEntry.mConn);
#ifdef MOZ_FIREBLOOD_GECKO
        return fb_net_hcm2_coalesce_rm_ok(
                   conn ? 1u : 0u,
                   (conn && conn->ConnectionInfo()->GetOriginAttributes() == oa)
                       ? 1u
                       : 0u) != 0;
#else
        return !conn || conn->ConnectionInfo()->GetOriginAttributes() == oa;
#endif
      });
      if (iter.Data()->IsEmpty()) {
        iter.Remove();
      }
    }
  } else if (!aIdleOnly) {
    mCoalescingHash.Clear();
  }

  bool preserveTRR = StaticPrefs::network_trr_preserve_on_background();
  for (const auto& entry : mCT.Values()) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr7_shift_cleanup_skip_entry(
            preserveTRR ? 1u : 0u,
            entry->mConnInfo->GetIsTrrServiceChannel() ? 1u : 0u,
            ci ? 1u : 0u,
            (ci && entry->mConnInfo->GetOriginAttributes() ==
                       ci->GetOriginAttributes())
                ? 1u
                : 0u) != 0) {
      continue;
    }
#else
    if (preserveTRR && entry->mConnInfo->GetIsTrrServiceChannel()) {
      continue;
    }
    if (ci &&
        entry->mConnInfo->GetOriginAttributes() != ci->GetOriginAttributes()) {
      continue;
    }
#endif
    if (aIdleOnly) {
      entry->CloseIdleConnections();
    } else {
      entry->ClosePersistentConnections();
    }
  }

  if (ci) ResetIPFamilyPreference(ci);
}

void nsHttpConnectionMgr::OnMsgDoSingleConnectionCleanup(int32_t,
                                                         ARefBase* param) {
  LOG(("nsHttpConnectionMgr::OnMsgDoSingleConnectionCleanup\n"));
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  nsHttpConnectionInfo* ci = static_cast<nsHttpConnectionInfo*>(param);

  if (!ci) {
    return;
  }

  ConnectionEntry* entry = mCT.GetWeak(ci->HashKey());
  if (entry) {
    entry->ClosePersistentConnections();
  }

  ResetIPFamilyPreference(ci);
}

void nsHttpConnectionMgr::OnMsgReclaimConnection(HttpConnectionBase* conn) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  //
  // 1) remove the connection from the active list
  // 2) if keep-alive, add connection to idle list
  // 3) post event to process the pending transaction queue
  //

  MOZ_ASSERT(conn);
  ConnectionEntry* ent = conn->ConnectionInfo()
                             ? mCT.GetWeak(conn->ConnectionInfo()->HashKey())
                             : nullptr;

  if (!ent) {
    // this can happen if the connection is made outside of the
    // connection manager and is being "reclaimed" for use with
    // future transactions. HTTP/2 tunnels work like this.
    bool isWildcard = false;
    ent = GetOrCreateConnectionEntry(conn->ConnectionInfo(), true, false, false,
                                     &isWildcard);
    LOG(
        ("nsHttpConnectionMgr::OnMsgReclaimConnection conn %p "
         "forced new hash entry %s\n",
         conn, conn->ConnectionInfo()->HashKey().get()));
  }

  MOZ_ASSERT(ent);
  RefPtr<nsHttpConnectionInfo> ci(ent->mConnInfo);

  LOG(("nsHttpConnectionMgr::OnMsgReclaimConnection [ent=%p conn=%p]\n", ent,
       conn));

  // If the connection is in the active list, remove that entry
  // and the reference held by the mActiveConns list.
  // This is never the final reference on conn as the event context
  // is also holding one that is released at the end of this function.

  RefPtr<nsHttpConnection> connTCP = do_QueryObject(conn);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr7_reclaim_dont_reuse(
          connTCP ? 1u : 0u, (connTCP && connTCP->EverUsedSpdy()) ? 1u : 0u,
          conn->Transaction() ? 1u : 0u) != 0) {
    conn->DontReuse();
  }
#else
  if (!connTCP || connTCP->EverUsedSpdy()) {
    conn->DontReuse();
  }
  if (conn->Transaction()) {
    conn->DontReuse();
  }
#endif

  if (NS_SUCCEEDED(ent->RemoveActiveConnection(conn)) ||
      NS_SUCCEEDED(ent->RemovePendingConnection(conn))) {
  } else {
    LOG(
        ("HttpConnectionBase %p not found in its connection entry, try "
         "OwnerEntry",
         conn));
    RefPtr<ConnectionEntry> entry = conn->OwnerEntry();
    if (entry) {
      entry->RemoveActiveConnection(conn);
    }
  }

  MOZ_ASSERT(conn->OwnerEntry() == nullptr);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr7_reclaim_can_idle(
          connTCP ? 1u : 0u, (connTCP && connTCP->CanReuse()) ? 1u : 0u) != 0) {
#else
  if (connTCP && connTCP->CanReuse()) {
#endif
    LOG(("  adding connection to idle list\n"));
    // Keep The idle connection list sorted with the connections that
    // have moved the largest data pipelines at the front because these
    // connections have the largest cwnds on the server.

    // The linear search is ok here because the number of idleconns
    // in a single entry is generally limited to a small number (i.e. 6)

    ent->InsertIntoIdleConnections(connTCP);
  } else {
    if (ent->IsInExtendedCONNECTConns(conn)) {
      ent->RemoveExtendedCONNECTConns(conn);
    }
    LOG(("  connection cannot be reused; closing connection\n"));
    conn->SetCloseReason(ConnectionCloseReason::CANT_REUSED);
    conn->Close(NS_ERROR_ABORT);
  }

  OnMsgProcessPendingQ(0, ci);
}

void nsHttpConnectionMgr::OnMsgCompleteUpgrade(int32_t, ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  nsresult rv = NS_OK;
  nsCompleteUpgradeData* data = static_cast<nsCompleteUpgradeData*>(param);
  MOZ_ASSERT(data->mTrans && data->mTrans->Caps() & NS_HTTP_STICKY_CONNECTION);

  RefPtr<nsAHttpConnection> conn(data->mTrans->Connection());
  LOG(
      ("nsHttpConnectionMgr::OnMsgCompleteUpgrade "
       "conn=%p listener=%p wrapped=%d\n",
       conn.get(), data->mUpgradeListener.get(), data->mJsWrapped));

  if (!conn) {
    // Delay any error reporting to happen in transportAvailableFunc
    rv = NS_ERROR_UNEXPECTED;
  } else {
    MOZ_ASSERT(!data->mSocketTransport);
    rv = conn->TakeTransport(getter_AddRefs(data->mSocketTransport),
                             getter_AddRefs(data->mSocketIn),
                             getter_AddRefs(data->mSocketOut));

    if (NS_FAILED(rv)) {
      LOG(("  conn->TakeTransport failed with %" PRIx32,
           static_cast<uint32_t>(rv)));
    }
  }

  RefPtr<nsCompleteUpgradeData> upgradeData(data);

  nsCOMPtr<nsIAsyncInputStream> socketIn;
  nsCOMPtr<nsIAsyncOutputStream> socketOut;

  // If this is for JS, the input and output sockets need to be piped over the
  // socket thread. Otherwise, the JS may attempt to read and/or write the
  // sockets on the main thread, which could cause network I/O on the main
  // thread. This is particularly bad in the case of TLS connections, because
  // PSM and NSS rely on those connections only being used on the socket
  // thread.
  if (data->mJsWrapped) {
    nsCOMPtr<nsIAsyncInputStream> pipeIn;
    uint32_t segsize = 0;
    uint32_t segcount = 0;
    net_ResolveSegmentParams(segsize, segcount);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr7_upgrade_js_pipe_ok(NS_SUCCEEDED(rv) ? 1u : 0u) != 0) {
#else
    if (NS_SUCCEEDED(rv)) {
#endif
      NS_NewPipe2(getter_AddRefs(pipeIn), getter_AddRefs(socketOut), true, true,
                  segsize, segcount);
      rv = NS_AsyncCopy(pipeIn, data->mSocketOut, gSocketTransportService,
                        NS_ASYNCCOPY_VIA_READSEGMENTS, segsize);
    }

    nsCOMPtr<nsIAsyncOutputStream> pipeOut;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_net_hcm2_upgrade_pipe_next(NS_SUCCEEDED(rv) ? 1u : 0u) != 0) {
#else
    if (NS_SUCCEEDED(rv)) {
#endif
      NS_NewPipe2(getter_AddRefs(socketIn), getter_AddRefs(pipeOut), true, true,
                  segsize, segcount);
      rv = NS_AsyncCopy(data->mSocketIn, pipeOut, gSocketTransportService,
                        NS_ASYNCCOPY_VIA_WRITESEGMENTS, segsize);
    }
  } else {
    socketIn = upgradeData->mSocketIn;
    socketOut = upgradeData->mSocketOut;
  }

  auto transportAvailableFunc = [upgradeData{std::move(upgradeData)}, socketIn,
                                 socketOut, aRv(rv)]() {
    // Handle any potential previous errors first
    // and call OnUpgradeFailed if necessary.
    nsresult rv = aRv;

    if (NS_FAILED(rv)) {
      rv = upgradeData->mUpgradeListener->OnUpgradeFailed(rv);
      if (NS_FAILED(rv)) {
        LOG(
            ("nsHttpConnectionMgr::OnMsgCompleteUpgrade OnUpgradeFailed failed."
             " listener=%p\n",
             upgradeData->mUpgradeListener.get()));
      }
      return;
    }

    rv = upgradeData->mUpgradeListener->OnTransportAvailable(
        upgradeData->mSocketTransport, socketIn, socketOut);
    if (NS_FAILED(rv)) {
      LOG(
          ("nsHttpConnectionMgr::OnMsgCompleteUpgrade OnTransportAvailable "
           "failed. listener=%p\n",
           upgradeData->mUpgradeListener.get()));
    }
  };

  if (data->mJsWrapped) {
    LOG(
        ("nsHttpConnectionMgr::OnMsgCompleteUpgrade "
         "conn=%p listener=%p wrapped=%d pass to main thread\n",
         conn.get(), data->mUpgradeListener.get(), data->mJsWrapped));
    NS_DispatchToMainThread(
        NS_NewRunnableFunction("net::nsHttpConnectionMgr::OnMsgCompleteUpgrade",
                               transportAvailableFunc));
  } else {
    transportAvailableFunc();
  }
}

void nsHttpConnectionMgr::OnMsgUpdateParam(int32_t inParam, ARefBase*) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  uint32_t param = static_cast<uint32_t>(inParam);
#ifdef MOZ_FIREBLOOD_GECKO
  uint16_t name = static_cast<uint16_t>(fb_http_cmgr7_param_name(param));
  uint16_t value = static_cast<uint16_t>(fb_http_cmgr7_param_value(param));
#else
  uint16_t name = ((param) & 0xFFFF0000) >> 16;
  uint16_t value = param & 0x0000FFFF;
#endif

  switch (name) {
    case MAX_CONNECTIONS:
      mMaxConns = value;
      break;
    case MAX_URGENT_START_Q:
      mMaxUrgentExcessiveConns = value;
      break;
    case MAX_PERSISTENT_CONNECTIONS_PER_HOST:
      mMaxPersistConnsPerHost = value;
      break;
    case MAX_PERSISTENT_CONNECTIONS_PER_PROXY:
      mMaxPersistConnsPerProxy = value;
      break;
    case MAX_REQUEST_DELAY:
      mMaxRequestDelay = value;
      break;
    case THROTTLING_ENABLED:
      SetThrottlingEnabled(!!value);
      break;
    case THROTTLING_SUSPEND_FOR:
      mThrottleSuspendFor = value;
      break;
    case THROTTLING_RESUME_FOR:
      mThrottleResumeFor = value;
      break;
    case THROTTLING_HOLD_TIME:
      mThrottleHoldTime = value;
      break;
    case THROTTLING_MAX_TIME:
      mThrottleMaxTime = TimeDuration::FromMilliseconds(value);
      break;
    case PROXY_BE_CONSERVATIVE:
      mBeConservativeForProxy = !!value;
      break;
    default:
      MOZ_ASSERT_UNREACHABLE("unexpected parameter name");
  }
}

// Read Timeout Tick handlers

void nsHttpConnectionMgr::ActivateTimeoutTick() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(
      ("nsHttpConnectionMgr::ActivateTimeoutTick() "
       "this=%p mTimeoutTick=%p\n",
       this, mTimeoutTick.get()));

  // The timer tick should be enabled if it is not already pending.
  // Upon running the tick will rearm itself if there are active
  // connections available.

#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t rearmAct = fb_http_cmgr7_activate_tick_rearm(
      mTimeoutTick ? 1u : 0u, mTimeoutTickArmed ? 1u : 0u, mTimeoutTickNext);
  if (rearmAct != 0u) {
    if (rearmAct == 2u) {
      mTimeoutTickNext = 1;
      mTimeoutTick->SetDelay(1000);
    }
    return;
  }
#else
  if (mTimeoutTick && mTimeoutTickArmed) {
    if (mTimeoutTickNext > 1) {
      mTimeoutTickNext = 1;
      mTimeoutTick->SetDelay(1000);
    }
    return;
  }
#endif

  if (!mTimeoutTick) {
    mTimeoutTick = NS_NewTimer();
    if (!mTimeoutTick) {
      NS_WARNING("failed to create timer for http timeout management");
      return;
    }
    nsCOMPtr<nsIEventTarget> target;
    {
      auto lock = mSocketThreadTarget.Lock();
      target = *lock;
    }
    if (!target) {
      NS_WARNING("cannot activate timout if not initialized or shutdown");
      return;
    }
    mTimeoutTick->SetTarget(target);
  }

  if (mIsShuttingDown) {  // Atomic
    // don't set a timer to generate an event if we're shutting down
    // (and mSocketThreadTarget might be null or garbage if we're shutting down)
    return;
  }
  MOZ_ASSERT(!mTimeoutTickArmed, "timer tick armed");
  mTimeoutTickArmed = true;
  mTimeoutTick->Init(this, 1000, nsITimer::TYPE_REPEATING_SLACK);
}

class UINT64Wrapper : public ARefBase {
 public:
  explicit UINT64Wrapper(uint64_t aUint64) : mUint64(aUint64) {}
  NS_INLINE_DECL_THREADSAFE_REFCOUNTING(UINT64Wrapper, override)

  uint64_t GetValue() { return mUint64; }

 private:
  uint64_t mUint64;
  virtual ~UINT64Wrapper() = default;
};

nsresult nsHttpConnectionMgr::UpdateCurrentBrowserId(uint64_t aId) {
  RefPtr<UINT64Wrapper> idWrapper = new UINT64Wrapper(aId);
  return PostEvent(&nsHttpConnectionMgr::OnMsgUpdateCurrentBrowserId, 0,
                   idWrapper);
}

void nsHttpConnectionMgr::SetThrottlingEnabled(bool aEnable) {
  LOG(("nsHttpConnectionMgr::SetThrottlingEnabled enable=%d", aEnable));
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  mThrottleEnabled = aEnable;

  if (mThrottleEnabled) {
    EnsureThrottleTickerIfNeeded();
  } else {
    DestroyThrottleTicker();
    ResumeReadOf(mActiveTransactions[false]);
    ResumeReadOf(mActiveTransactions[true]);
  }
}

bool nsHttpConnectionMgr::InThrottlingTimeWindow() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

#ifdef MOZ_FIREBLOOD_GECKO
  const bool endNull = mThrottlingWindowEndsAt.IsNull();
  return fb_http_cmgr7_in_throttle_window(
             endNull ? 1u : 0u,
             (!endNull && TimeStamp::NowLoRes() <= mThrottlingWindowEndsAt)
                 ? 1u
                 : 0u) != 0;
#else
  if (mThrottlingWindowEndsAt.IsNull()) {
    return true;
  }
  return TimeStamp::NowLoRes() <= mThrottlingWindowEndsAt;
#endif
}

void nsHttpConnectionMgr::TouchThrottlingTimeWindow(bool aEnsureTicker) {
  LOG(("nsHttpConnectionMgr::TouchThrottlingTimeWindow"));

  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  mThrottlingWindowEndsAt = TimeStamp::NowLoRes() + mThrottleMaxTime;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr7_touch_throttle_ensure(
          mThrottleTicker ? 1u : 0u, aEnsureTicker ? 1u : 0u,
          mThrottleEnabled ? 1u : 0u) != 0) {
#else
  if (!mThrottleTicker && MOZ_LIKELY(aEnsureTicker) &&
      MOZ_LIKELY(mThrottleEnabled)) {
#endif
    EnsureThrottleTickerIfNeeded();
  }
}

void nsHttpConnectionMgr::LogActiveTransactions(char operation) {
  if (!LOG_ENABLED()) {
    return;
  }

  nsTArray<RefPtr<nsHttpTransaction>>* trs = nullptr;
  uint32_t au, at, bu = 0, bt = 0;

  trs = mActiveTransactions[false].Get(mCurrentBrowserId);
  au = trs ? trs->Length() : 0;
  trs = mActiveTransactions[true].Get(mCurrentBrowserId);
  at = trs ? trs->Length() : 0;

  for (const auto& data : mActiveTransactions[false].Values()) {
    bu += data->Length();
  }
  bu -= au;
  for (const auto& data : mActiveTransactions[true].Values()) {
    bt += data->Length();
  }
  bt -= at;

  // Shows counts of:
  // - unthrottled transaction for the active tab
  // - throttled transaction for the active tab
  // - unthrottled transaction for background tabs
  // - throttled transaction for background tabs
  LOG(("Active transactions %c[%u,%u,%u,%u]", operation, au, at, bu, bt));
}

void nsHttpConnectionMgr::AddActiveTransaction(nsHttpTransaction* aTrans) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  uint64_t tabId = aTrans->BrowserId();
  bool throttled = aTrans->EligibleForThrottling();

  nsTArray<RefPtr<nsHttpTransaction>>* transactions =
      mActiveTransactions[throttled].GetOrInsertNew(tabId);

  MOZ_ASSERT(!transactions->Contains(aTrans));

  transactions->AppendElement(aTrans);

  LOG(("nsHttpConnectionMgr::AddActiveTransaction    t=%p tabid=%" PRIx64
       "(%d) thr=%d",
       aTrans, tabId, tabId == mCurrentBrowserId, throttled));
  LogActiveTransactions('+');

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr7_add_active_is_current_tab(tabId, mCurrentBrowserId) != 0) {
#else
  if (tabId == mCurrentBrowserId) {
#endif
    mActiveTabTransactionsExist = true;
    if (!throttled) {
      mActiveTabUnthrottledTransactionsExist = true;
    }
  }

  // Shift the throttling window to the future (actually, makes sure
  // that throttling will engage when there is anything to throttle.)
  // The |false| argument means we don't need this call to ensure
  // the ticker, since we do it just below.  Calling
  // EnsureThrottleTickerIfNeeded directly does a bit more than call
  // from inside of TouchThrottlingTimeWindow.
  TouchThrottlingTimeWindow(false);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm2_throttle_active_skip(mThrottleEnabled ? 1u : 0u) != 0) {
#else
  if (!mThrottleEnabled) {
#endif
    return;
  }

  EnsureThrottleTickerIfNeeded();
}

void nsHttpConnectionMgr::RemoveActiveTransaction(
    nsHttpTransaction* aTrans, Maybe<bool> const& aOverride) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  uint64_t tabId = aTrans->BrowserId();
  bool forActiveTab = tabId == mCurrentBrowserId;
  bool throttled = aOverride.valueOr(aTrans->EligibleForThrottling());

  nsTArray<RefPtr<nsHttpTransaction>>* transactions =
      mActiveTransactions[throttled].Get(tabId);

  if (!transactions || !transactions->RemoveElement(aTrans)) {
    // Was not tracked as active, probably just ignore.
    return;
  }

  LOG(("nsHttpConnectionMgr::RemoveActiveTransaction t=%p tabid=%" PRIx64
       "(%d) thr=%d",
       aTrans, tabId, forActiveTab, throttled));

  if (!transactions->IsEmpty()) {
    // There are still transactions of the type, hence nothing in the throttling
    // conditions has changed and we don't need to update "Exists" caches nor we
    // need to wake any now throttled transactions.
    LogActiveTransactions('-');
    return;
  }

  // To optimize the following logic, always remove the entry when the array is
  // empty.
  mActiveTransactions[throttled].Remove(tabId);
  LogActiveTransactions('-');

  if (forActiveTab) {
    // Update caches of the active tab transaction existence, since it's now
    // affected
#ifdef MOZ_FIREBLOOD_GECKO
    const bool otherHas = mActiveTabTransactionsExist &&
                          mActiveTransactions[!throttled].Contains(tabId);
    const uint32_t upd = fb_http_cmgr8_rm_active_empty_update(
        throttled ? 1u : 0u, mActiveTabUnthrottledTransactionsExist ? 1u : 0u,
        mActiveTabTransactionsExist ? 1u : 0u, otherHas ? 1u : 0u);
    mActiveTabUnthrottledTransactionsExist = (upd & 1u) != 0u;
    mActiveTabTransactionsExist = (upd & 2u) != 0u;
#else
    if (!throttled) {
      mActiveTabUnthrottledTransactionsExist = false;
    }
    if (mActiveTabTransactionsExist) {
      mActiveTabTransactionsExist =
          mActiveTransactions[!throttled].Contains(tabId);
    }
#endif
  }

  if (!mThrottleEnabled) {
    return;
  }

  bool unthrottledExist = !mActiveTransactions[false].IsEmpty();
  bool throttledExist = !mActiveTransactions[true].IsEmpty();

#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t rmAct = fb_http_cmgr8_rm_active_action(
      unthrottledExist ? 1u : 0u, throttledExist ? 1u : 0u,
      mThrottlingInhibitsReading ? 1u : 0u,
      mActiveTabUnthrottledTransactionsExist ? 1u : 0u,
      mActiveTabTransactionsExist ? 1u : 0u, forActiveTab ? 1u : 0u,
      throttled ? 1u : 0u);
  if (rmAct == 1u) {
    MOZ_ASSERT(!mActiveTabUnthrottledTransactionsExist);
    MOZ_ASSERT(!mActiveTabTransactionsExist);
    DestroyThrottleTicker();
    return;
  }
  if (rmAct == 2u) {
    LOG(("  resuming throttled for active tab"));
    ResumeReadOf(mActiveTransactions[true].Get(mCurrentBrowserId));
    return;
  }
  if (rmAct == 3u) {
    DelayedResumeBackgroundThrottledTransactions();
    return;
  }
  if (unthrottledExist || throttledExist) {
    return;
  }
#else
  if (!unthrottledExist && !throttledExist) {
    MOZ_ASSERT(!mActiveTabUnthrottledTransactionsExist);
    MOZ_ASSERT(!mActiveTabTransactionsExist);
    DestroyThrottleTicker();
    return;
  }
  if (!mThrottlingInhibitsReading) {
    return;
  }
  if (mActiveTabUnthrottledTransactionsExist) {
    return;
  }
  if (mActiveTabTransactionsExist) {
    if (forActiveTab && !throttled) {
      ResumeReadOf(mActiveTransactions[true].Get(mCurrentBrowserId));
    }
    return;
  }
  if (!unthrottledExist || forActiveTab) {
    DelayedResumeBackgroundThrottledTransactions();
    return;
  }
#endif

  LOG(("  not resuming anything"));
}

void nsHttpConnectionMgr::UpdateActiveTransaction(nsHttpTransaction* aTrans) {
  LOG(("nsHttpConnectionMgr::UpdateActiveTransaction ENTER t=%p", aTrans));

  // First remove then add.  In case of a download that is the only active
  // transaction and has just been marked as download (goes unthrottled to
  // throttled), adding first would cause it to be throttled for first few
  // milliseconds - becuause it would appear as if there were both throttled
  // and unthrottled transactions at the time.

  Maybe<bool> reversed;
  reversed.emplace(!aTrans->EligibleForThrottling());
  RemoveActiveTransaction(aTrans, reversed);

  AddActiveTransaction(aTrans);

  LOG(("nsHttpConnectionMgr::UpdateActiveTransaction EXIT t=%p", aTrans));
}

bool nsHttpConnectionMgr::ShouldThrottle(nsHttpTransaction* aTrans) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  LOG(("nsHttpConnectionMgr::ShouldThrottle trans=%p", aTrans));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm2_should_throttle_entry(mThrottlingInhibitsReading ? 1u : 0u,
                                        mThrottleEnabled ? 1u : 0u) != 0) {
#else
  if (!mThrottlingInhibitsReading || !mThrottleEnabled) {
#endif
    return false;
  }

  uint64_t tabId = aTrans->BrowserId();
  bool forActiveTab = tabId == mCurrentBrowserId;
  bool throttled = aTrans->EligibleForThrottling();

#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(mActiveTabTransactionsExist || !forActiveTab);
  bool stop = fb_http_cmgr8_should_throttle_stop(
                  mActiveTabTransactionsExist ? 1u : 0u, tabId,
                  forActiveTab ? 1u : 0u,
                  mActiveTabUnthrottledTransactionsExist ? 1u : 0u,
                  !mActiveTransactions[false].IsEmpty() ? 1u : 0u,
                  throttled ? 1u : 0u) != 0;
#else
  bool stop = [&]() {
    if (mActiveTabTransactionsExist) {
      if (!tabId) return throttled;
      if (!forActiveTab) return true;
      if (mActiveTabUnthrottledTransactionsExist) return throttled;
      return false;
    }
    MOZ_ASSERT(!forActiveTab);
    if (!mActiveTransactions[false].IsEmpty()) return throttled;
    return false;
  }();
#endif

  if (forActiveTab && !stop) {
    // This is an active-tab transaction and is allowed to read.  Hence,
    // prolong the throttle time window to make sure all 'lower-decks'
    // transactions will actually throttle.
    TouchThrottlingTimeWindow();
    return false;
  }

  // Only stop reading when in the configured throttle max-time (aka time
  // window). This window is prolonged (restarted) by a call to
  // TouchThrottlingTimeWindow called on new transaction activation or on
  // receive of response bytes of an active tab transaction.
  bool inWindow = InThrottlingTimeWindow();

  LOG(("  stop=%d, in-window=%d, delayed-bck-timer=%d", stop, inWindow,
       !!mDelayedResumeReadTimer));

#ifdef MOZ_FIREBLOOD_GECKO
  inWindow = fb_http_cmgr8_should_throttle_window(
                 forActiveTab ? 1u : 0u, inWindow ? 1u : 0u,
                 mDelayedResumeReadTimer ? 1u : 0u) != 0;
#else
  if (!forActiveTab) {
    inWindow = inWindow || mDelayedResumeReadTimer;
  }
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_net_hcm2_should_throttle_ret(stop ? 1u : 0u, inWindow ? 1u : 0u) !=
         0;
#else
  return stop && inWindow;
#endif
}

bool nsHttpConnectionMgr::IsConnEntryUnderPressure(
    nsHttpConnectionInfo* connInfo) {
  ConnectionEntry* ent = mCT.GetWeak(connInfo->HashKey());
  if (!ent) {
    // No entry, no pressure.
    return false;
  }

  return ent->PendingQueueLengthForWindow(mCurrentBrowserId) > 0;
}

bool nsHttpConnectionMgr::IsThrottleTickerNeeded() {
  LOG(("nsHttpConnectionMgr::IsThrottleTickerNeeded"));

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_http_cmgr8_ticker_needed(
             mActiveTabUnthrottledTransactionsExist ? 1u : 0u,
             mActiveTransactions[false].Count(),
             mActiveTabTransactionsExist ? 1u : 0u,
             mActiveTransactions[true].Count(),
             !mActiveTransactions[true].IsEmpty() ? 1u : 0u,
             !mActiveTransactions[false].IsEmpty() ? 1u : 0u) != 0;
#else
  if (mActiveTabUnthrottledTransactionsExist &&
      mActiveTransactions[false].Count() > 1) {
    return true;
  }
  if (mActiveTabTransactionsExist && mActiveTransactions[true].Count() > 1) {
    return true;
  }
  if (!mActiveTransactions[true].IsEmpty() &&
      !mActiveTransactions[false].IsEmpty()) {
    return true;
  }
  return false;
#endif
}

void nsHttpConnectionMgr::EnsureThrottleTickerIfNeeded() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  LOG(("nsHttpConnectionMgr::EnsureThrottleTickerIfNeeded"));
  if (!IsThrottleTickerNeeded()) {
    return;
  }

  // There is a new demand to throttle, hence unschedule delayed resume
  // of background throttled transastions.
  CancelDelayedResumeBackgroundThrottledTransactions();

  if (mThrottleTicker) {
    return;
  }

  mThrottleTicker = NS_NewTimer();
  if (mThrottleTicker) {
    MOZ_ASSERT(!mThrottlingInhibitsReading);

    mThrottleTicker->Init(this, mThrottleSuspendFor, nsITimer::TYPE_ONE_SHOT);
    mThrottlingInhibitsReading = true;
  }

  LogActiveTransactions('^');
}

// Can be called with or without the monitor held
void nsHttpConnectionMgr::DestroyThrottleTicker() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  // Nothing to throttle, hence no need for this timer anymore.
  CancelDelayedResumeBackgroundThrottledTransactions();

  MOZ_ASSERT(!mThrottleEnabled || !IsThrottleTickerNeeded());

  if (!mThrottleTicker) {
    return;
  }

  LOG(("nsHttpConnectionMgr::DestroyThrottleTicker"));
  mThrottleTicker->Cancel();
  mThrottleTicker = nullptr;

  mThrottlingInhibitsReading = false;

  LogActiveTransactions('v');
}

void nsHttpConnectionMgr::ThrottlerTick() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  mThrottlingInhibitsReading = !mThrottlingInhibitsReading;

  LOG(("nsHttpConnectionMgr::ThrottlerTick inhibit=%d",
       mThrottlingInhibitsReading));

  // If there are only background transactions to be woken after a delay, keep
  // the ticker so that we woke them only for the resume-for interval and then
  // throttle them again until the background-resume delay passes.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr8_throttler_tick_drop(
          mThrottlingInhibitsReading ? 1u : 0u,
          mDelayedResumeReadTimer ? 1u : 0u,
          IsThrottleTickerNeeded() ? 1u : 0u,
          InThrottlingTimeWindow() ? 1u : 0u) != 0) {
#else
  if (!mThrottlingInhibitsReading && !mDelayedResumeReadTimer &&
      (!IsThrottleTickerNeeded() || !InThrottlingTimeWindow())) {
#endif
    LOG(("  last tick"));
    mThrottleTicker = nullptr;
  }

  if (mThrottlingInhibitsReading) {
    if (mThrottleTicker) {
      mThrottleTicker->Init(this, mThrottleSuspendFor, nsITimer::TYPE_ONE_SHOT);
    }
  } else {
    if (mThrottleTicker) {
      mThrottleTicker->Init(this, mThrottleResumeFor, nsITimer::TYPE_ONE_SHOT);
    }

    ResumeReadOf(mActiveTransactions[false], true);
    ResumeReadOf(mActiveTransactions[true]);
  }
}

void nsHttpConnectionMgr::DelayedResumeBackgroundThrottledTransactions() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  if (mDelayedResumeReadTimer) {
    return;
  }

  LOG(("nsHttpConnectionMgr::DelayedResumeBackgroundThrottledTransactions"));
  NS_NewTimerWithObserver(getter_AddRefs(mDelayedResumeReadTimer), this,
                          mThrottleHoldTime, nsITimer::TYPE_ONE_SHOT);
}

void nsHttpConnectionMgr::CancelDelayedResumeBackgroundThrottledTransactions() {
  if (!mDelayedResumeReadTimer) {
    return;
  }

  LOG(
      ("nsHttpConnectionMgr::"
       "CancelDelayedResumeBackgroundThrottledTransactions"));
  mDelayedResumeReadTimer->Cancel();
  mDelayedResumeReadTimer = nullptr;
}

void nsHttpConnectionMgr::ResumeBackgroundThrottledTransactions() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  LOG(("nsHttpConnectionMgr::ResumeBackgroundThrottledTransactions"));
  mDelayedResumeReadTimer = nullptr;

  if (!IsThrottleTickerNeeded()) {
    DestroyThrottleTicker();
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm3_resume_bg_unthrottled(
          mActiveTransactions[false].IsEmpty() ? 1u : 0u) != 0) {
#else
  if (!mActiveTransactions[false].IsEmpty()) {
#endif
    ResumeReadOf(mActiveTransactions[false], true);
  } else {
    ResumeReadOf(mActiveTransactions[true], true);
  }
}

void nsHttpConnectionMgr::ResumeReadOf(
    nsClassHashtable<nsUint64HashKey, nsTArray<RefPtr<nsHttpTransaction>>>&
        hashtable,
    bool excludeForActiveTab) {
  for (const auto& entry : hashtable) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_net_hcm3_resume_excl_active(
            excludeForActiveTab ? 1u : 0u,
            entry.GetKey() == mCurrentBrowserId ? 1u : 0u) != 0) {
#else
    if (excludeForActiveTab && entry.GetKey() == mCurrentBrowserId) {
#endif
      // These have never been throttled (never stopped reading)
      continue;
    }
    ResumeReadOf(entry.GetRawPtr());
  }
}

void nsHttpConnectionMgr::ResumeReadOf(
    nsTArray<RefPtr<nsHttpTransaction>>* transactions) {
  MOZ_ASSERT(transactions);

  for (const auto& trans : *transactions) {
    trans->ResumeReading();
  }
}

void nsHttpConnectionMgr::NotifyConnectionOfBrowserIdChange(
    uint64_t previousId) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  nsTArray<RefPtr<nsHttpTransaction>>* transactions = nullptr;
  nsTArray<RefPtr<nsAHttpConnection>> connections;

  auto addConnectionHelper =
      [&connections](nsTArray<RefPtr<nsHttpTransaction>>* trans) {
        if (!trans) {
          return;
        }

        for (const auto& t : *trans) {
          RefPtr<nsAHttpConnection> conn = t->Connection();
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_net_hcm3_add_conn_unique(
                  conn ? 1u : 0u,
                  (conn && connections.Contains(conn)) ? 1u : 0u) != 0) {
#else
          if (conn && !connections.Contains(conn)) {
#endif
            connections.AppendElement(conn);
          }
        }
      };

  // Get unthrottled transactions with the previous and current window id.
  transactions = mActiveTransactions[false].Get(previousId);
  addConnectionHelper(transactions);
  transactions = mActiveTransactions[false].Get(mCurrentBrowserId);
  addConnectionHelper(transactions);

  // Get throttled transactions with the previous and current window id.
  transactions = mActiveTransactions[true].Get(previousId);
  addConnectionHelper(transactions);
  transactions = mActiveTransactions[true].Get(mCurrentBrowserId);
  addConnectionHelper(transactions);

  for (const auto& conn : connections) {
    conn->CurrentBrowserIdChanged(mCurrentBrowserId);
  }
}

void nsHttpConnectionMgr::OnMsgUpdateCurrentBrowserId(int32_t aLoading,
                                                      ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  uint64_t id = static_cast<UINT64Wrapper*>(param)->GetValue();

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr8_browser_id_is_same(mCurrentBrowserId, id) != 0) {
#else
  if (mCurrentBrowserId == id) {
#endif
    return;
  }

  bool activeTabWasLoading = mActiveTabTransactionsExist;

  uint64_t previousId = mCurrentBrowserId;
  mCurrentBrowserId = id;

  if (StaticPrefs::network_http_active_tab_priority()) {
    NotifyConnectionOfBrowserIdChange(previousId);
  }

  LOG(
      ("nsHttpConnectionMgr::OnMsgUpdateCurrentBrowserId"
       " id=%" PRIx64 "\n",
       mCurrentBrowserId));

  nsTArray<RefPtr<nsHttpTransaction>>* transactions = nullptr;

  // Update the "Exists" caches and resume any transactions that now deserve it,
  // changing the active tab changes the conditions for throttling.
  transactions = mActiveTransactions[false].Get(mCurrentBrowserId);
  mActiveTabUnthrottledTransactionsExist = !!transactions;

  if (!mActiveTabUnthrottledTransactionsExist) {
    transactions = mActiveTransactions[true].Get(mCurrentBrowserId);
  }
  mActiveTabTransactionsExist = !!transactions;

#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t wakeAct = fb_http_cmgr8_browser_id_wake_act(
      transactions ? 1u : 0u, activeTabWasLoading ? 1u : 0u,
      !mActiveTransactions[false].IsEmpty() ? 1u : 0u,
      !mActiveTransactions[true].IsEmpty() ? 1u : 0u);
  if (wakeAct == 1u) {
    ResumeReadOf(transactions);
    return;
  }
  if (wakeAct == 2u) {
    ResumeReadOf(mActiveTransactions[false]);
    return;
  }
  if (wakeAct == 3u) {
    ResumeReadOf(mActiveTransactions[true]);
    return;
  }
  if (wakeAct == 4u) {
    DestroyThrottleTicker();
  }
#else
  if (transactions) {
    ResumeReadOf(transactions);
    return;
  }
  if (!activeTabWasLoading) {
    return;
  }
  if (!mActiveTransactions[false].IsEmpty()) {
    ResumeReadOf(mActiveTransactions[false]);
    return;
  }
  if (!mActiveTransactions[true].IsEmpty()) {
    ResumeReadOf(mActiveTransactions[true]);
    return;
  }
  DestroyThrottleTicker();
#endif
}

void nsHttpConnectionMgr::TimeoutTick() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(mTimeoutTick, "no readtimeout tick");

  LOG(("nsHttpConnectionMgr::TimeoutTick active=%d\n", mNumActiveConns));
  // The next tick will be between 1 second and 1 hr
  // Set it to the max value here, and the TimeoutTick()s can
  // reduce it to their local needs.
  mTimeoutTickNext = 3600;  // 1hr

  for (const RefPtr<ConnectionEntry>& ent : mCT.Values()) {
    uint32_t timeoutTickNext = ent->TimeoutTick();
#ifdef MOZ_FIREBLOOD_GECKO
    mTimeoutTickNext =
        fb_http_cmgr8_timeout_tick_min(mTimeoutTickNext, timeoutTickNext);
#else
    mTimeoutTickNext = std::min(mTimeoutTickNext, timeoutTickNext);
#endif
  }

  if (mTimeoutTick) {
#ifdef MOZ_FIREBLOOD_GECKO
    mTimeoutTickNext = fb_http_cmgr8_timeout_tick_clamp(mTimeoutTickNext);
#else
    mTimeoutTickNext = std::max(mTimeoutTickNext, 1U);
#endif
    mTimeoutTick->SetDelay(mTimeoutTickNext * 1000);
  }
}

// GetOrCreateConnectionEntry finds a ent for a particular CI for use in
// dispatching a transaction according to these rules
// 1] use an ent that matches the ci that can be dispatched immediately
// 2] otherwise use an ent of wildcard(ci) than can be dispatched immediately
// 3] otherwise create an ent that matches ci and make new conn on it

ConnectionEntry* nsHttpConnectionMgr::GetOrCreateConnectionEntry(
    nsHttpConnectionInfo* specificCI, bool prohibitWildCard, bool aNoHttp2,
    bool aNoHttp3, bool* aIsWildcard, bool* aAvailableForDispatchNow) {
  if (aAvailableForDispatchNow) {
    *aAvailableForDispatchNow = false;
  }
  *aIsWildcard = false;

  // step 1
  LOG(("GetOrCreateConnectionEntry step 1"));
  ConnectionEntry* specificEnt = mCT.GetWeak(specificCI->HashKey());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm3_entry_avail(
          specificEnt ? 1u : 0u,
          (specificEnt && specificEnt->AvailableForDispatchNow()) ? 1u : 0u) !=
      0) {
#else
  if (specificEnt && specificEnt->AvailableForDispatchNow()) {
#endif
    if (aAvailableForDispatchNow) {
      *aAvailableForDispatchNow = true;
    }
    return specificEnt;
  }

  // step 1 repeated for an inverted anonymous flag; we return an entry
  // only when it has an h2 established connection that is not authenticated
  // with a client certificate.
  // When GetOrCreateConnectionEntry is called to create a wildcard entry, we
  // should not allow coalescing onto an anonymous entry. Since the anonymous
  // flag is specifically inherited from the origin info in
  // nsHttpConnectionInfo::CreateWildCard, allowing coalescing onto an anonymous
  // entry here results in inconsistency.
  if (!specificCI->IsWildCard()) {
    nsAutoCString anonInvertedKey;
    specificCI->AnonymousInvertedHashKey(anonInvertedKey);
    ConnectionEntry* invertedEnt = mCT.GetWeak(anonInvertedKey);
    if (invertedEnt) {
      HttpConnectionBase* h2orh3conn =
          GetH2orH3ActiveConn(invertedEnt, aNoHttp2, aNoHttp3);
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_http_cmgr9_coalesce_anon_ok(
              h2orh3conn ? 1u : 0u,
              (h2orh3conn && h2orh3conn->IsExperienced()) ? 1u : 0u,
              (h2orh3conn && h2orh3conn->NoClientCertAuth()) ? 1u : 0u) != 0) {
#else
      if (h2orh3conn && h2orh3conn->IsExperienced() &&
          h2orh3conn->NoClientCertAuth()) {
#endif
        MOZ_ASSERT(h2orh3conn->UsingSpdy() || h2orh3conn->UsingHttp3());
        LOG(
            ("GetOrCreateConnectionEntry is coalescing h2/3 an/onymous "
             "connections, ent=%p",
             invertedEnt));
        if (aAvailableForDispatchNow) {
          *aAvailableForDispatchNow = true;
        }
        return invertedEnt;
      }
    }
  }

  if (!specificCI->UsingHttpsProxy()) {
    prohibitWildCard = true;
  }

  // step 2
  LOG(("GetOrCreateConnectionEntry step 2 prohibitWildCard=%d, aNoHttp3=%d",
       prohibitWildCard, aNoHttp3));
  if (!prohibitWildCard) {
    RefPtr<nsHttpConnectionInfo> wildCardProxyCI;
    DebugOnly<nsresult> rv =
        specificCI->CreateWildCard(getter_AddRefs(wildCardProxyCI));
    MOZ_ASSERT(NS_SUCCEEDED(rv));
    ConnectionEntry* wildCardEnt = mCT.GetWeak(wildCardProxyCI->HashKey());
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_net_hcm3_wc_avail(
            wildCardEnt ? 1u : 0u,
            (wildCardEnt && wildCardEnt->AvailableForDispatchNow()) ? 1u
                                                                    : 0u) !=
        0) {
#else
    if (wildCardEnt && wildCardEnt->AvailableForDispatchNow()) {
#endif
      if (aAvailableForDispatchNow) {
        *aAvailableForDispatchNow = true;
      }
      *aIsWildcard = true;
      return wildCardEnt;
    }
  }

  // step 3
  LOG(("GetOrCreateConnectionEntry step 3"));
  if (!specificEnt) {
    specificEnt = new ConnectionEntry(specificCI, mPendingQEntries);
    mCT.InsertOrUpdate(specificCI->HashKey(), RefPtr{specificEnt});
  }
  return specificEnt;
}

// Whether a speculative transaction connects to an alt-svc route through a
// proxy with an inner connection. The route tells it apart from the warm-up of
// the proxy's outer connection, which has no inner connection to make.
static bool ShouldStartInnerConnectionSpeculatively(nsHttpConnectionInfo* aCi) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_http_cmgr9_should_start_inner_spec(
             StaticPrefs::network_http_happy_eyeballs_tunnel_enabled() ? 1u
                                                                       : 0u,
             aCi->GetHappyEyeballsEnabled() ? 1u : 0u,
             aCi->UsingHttpsProxy() ? 1u : 0u, aCi->UsingConnect() ? 1u : 0u,
             aCi->GetRoutedHost().IsEmpty() ? 1u : 0u) != 0;
#else
  return StaticPrefs::network_http_happy_eyeballs_tunnel_enabled() &&
         aCi->GetHappyEyeballsEnabled() && aCi->UsingHttpsProxy() &&
         aCi->UsingConnect() && !aCi->GetRoutedHost().IsEmpty();
#endif
}

void nsHttpConnectionMgr::StartInnerConnectionSpeculatively(
    ConnectionEntry* aEnt, SpeculativeTransaction* aTrans) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  if (!gHttpHandler->Active()) {
    // Do nothing if we are shutting down.
    aTrans->Close(NS_ERROR_NOT_AVAILABLE);
    return;
  }

  // Without an outer connection there is nothing to tunnel over, and nothing
  // queued to wait for one: the validation is skipped and tried again later.
  // Likewise when the entry already has an inner HTTP/3 connection, which is
  // the one requests use.
  nsresult rv = NS_ERROR_NOT_AVAILABLE;
  RefPtr<HttpConnectionBase> outer = GetOuterConnection(aEnt->mConnInfo);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr9_inner_spec_can_start(
          outer ? 1u : 0u, aEnt->HasUsableH3Connection() ? 1u : 0u,
          AtActiveConnectionLimit(aEnt, aTrans->Caps(), true) ? 1u : 0u) != 0) {
#else
  if (outer && !aEnt->HasUsableH3Connection() &&
      !AtActiveConnectionLimit(aEnt, aTrans->Caps(), true)) {
#endif
    rv = aEnt->StartInnerConnectionEstablishment(aTrans, aTrans->Caps(), outer,
                                                 nullptr);
  }
  if (NS_FAILED(rv)) {
    LOG(("StartInnerConnectionSpeculatively failed [ci=%s rv=%" PRIx32 "]",
         aEnt->mConnInfo->HashKey().get(), static_cast<uint32_t>(rv)));
    aTrans->Close(rv);
  }
}

void nsHttpConnectionMgr::DoSpeculativeConnection(
    SpeculativeTransaction* aTrans, bool aFetchHTTPSRR) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(aTrans);

  bool isWildcard = false;
  // The proxy's wildcard entry holds the outer connection, so an inner
  // connection needs the entry of its own.
  const bool inner =
      ShouldStartInnerConnectionSpeculatively(aTrans->ConnectionInfo());
  ConnectionEntry* ent = GetOrCreateConnectionEntry(
      aTrans->ConnectionInfo(), inner, aTrans->Caps() & NS_HTTP_DISALLOW_SPDY,
      aTrans->Caps() & NS_HTTP_DISALLOW_HTTP3, &isWildcard);
  if (inner) {
    StartInnerConnectionSpeculatively(ent, aTrans);
    return;
  }
  if (!aFetchHTTPSRR &&
      nsHttpHandler::EchConfigEnabled(aTrans->ConnectionInfo()->IsHttp3())) {
    // This happens when this is called from
    // SpeculativeTransaction::OnHTTPSRRAvailable. We have to update this
    // entry's echConfig so that the newly created connection can use the latest
    // echConfig.
    ent->MaybeUpdateEchConfig(aTrans->ConnectionInfo());
  }
  DoSpeculativeConnectionInternal(ent, aTrans, aFetchHTTPSRR);
}

void nsHttpConnectionMgr::DoSpeculativeConnectionInternal(
    ConnectionEntry* aEnt, SpeculativeTransaction* aTrans, bool aFetchHTTPSRR) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(aTrans);
  MOZ_ASSERT(aEnt);
  if (!gHttpHandler->Active()) {
    // Do nothing if we are shutting down.
    return;
  }

  nsIHttpChannelInternal::ProxyDNSStrategy strategy = GetProxyDNSStrategyHelper(
      aEnt->mConnInfo->ProxyType(), aEnt->mConnInfo->ProxyFlag());
  // Speculative connections can be triggered by non-Necko consumers,
  // so add an extra check to ensure HTTPS RR isn't fetched when a proxy is
  // used.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr9_spec_do_internal_fetch_rr(
          aFetchHTTPSRR ? 1u : 0u,
          (strategy == nsIHttpChannelInternal::PROXY_DNS_STRATEGY_ORIGIN) ? 1u
                                                                          : 0u) !=
          0 &&
      NS_SUCCEEDED(aTrans->FetchHTTPSRR())) {
#else
  if (aFetchHTTPSRR &&
      strategy == nsIHttpChannelInternal::PROXY_DNS_STRATEGY_ORIGIN &&
      NS_SUCCEEDED(aTrans->FetchHTTPSRR())) {
#endif
    // nsHttpConnectionMgr::DoSpeculativeConnection will be called again
    // when HTTPS RR is available.
    return;
  }

  uint32_t parallelSpeculativeConnectLimit =
      aTrans->ParallelSpeculativeConnectLimit()
          ? *aTrans->ParallelSpeculativeConnectLimit()
          : gHttpHandler->ParallelSpeculativeConnectLimit();
  bool ignoreIdle = aTrans->IgnoreIdle() ? *aTrans->IgnoreIdle() : false;
  bool allow1918 = aTrans->Allow1918() ? *aTrans->Allow1918() : false;

  bool keepAlive = aTrans->Caps() & NS_HTTP_ALLOW_KEEPALIVE;
  // An h3 connection can't reuse the entry's h2 connection, so an active h2
  // (which makes RestrictConnections() true) must not block the first h3
  // connection -- e.g. eager Alt-Svc validation. Allow it explicitly instead of
  // relying on the transaction omitting NS_HTTP_ALLOW_KEEPALIVE;
  // AtActiveConnectionLimit() below still enforces one h3 per entry.
  bool wantsFirstH3Connection =
      aTrans->ConnectionInfo()->IsHttp3() && !aEnt->HasActiveH3Connection();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr9_spec_can_create_socket(
          mNumDnsAndConnectSockets, parallelSpeculativeConnectLimit,
          ignoreIdle ? 1u : 0u, aEnt->IdleConnectionsLength(),
          wantsFirstH3Connection ? 1u : 0u, keepAlive ? 1u : 0u,
          aEnt->RestrictConnections() ? 1u : 0u,
          AtActiveConnectionLimit(aEnt, aTrans->Caps()) ? 1u : 0u) != 0) {
#else
  if (mNumDnsAndConnectSockets < parallelSpeculativeConnectLimit &&
      ((ignoreIdle &&
        (aEnt->IdleConnectionsLength() < parallelSpeculativeConnectLimit)) ||
       !aEnt->IdleConnectionsLength()) &&
      (wantsFirstH3Connection || !(keepAlive && aEnt->RestrictConnections())) &&
      !AtActiveConnectionLimit(aEnt, aTrans->Caps())) {
#endif
    nsresult rv = aEnt->CreateDnsAndConnectSocket(aTrans, aTrans->Caps(), true,
                                                  false, allow1918, nullptr);
    if (NS_FAILED(rv)) {
      LOG(
          ("DoSpeculativeConnectionInternal Transport socket creation "
           "failure: %" PRIx32 "\n",
           static_cast<uint32_t>(rv)));
      // Nothing will complete this transaction now, so release whoever is
      // waiting on it. See the fallback comment below.
      if (aTrans->IsForFallback()) {
        aTrans->InvokeCallback();
      }
    }
  } else {
    LOG(
        ("DoSpeculativeConnectionInternal Transport ci=%s "
         "not created due to existing connection count:%d",
         aEnt->mConnInfo->HashKey().get(), parallelSpeculativeConnectLimit));
    // An ordinary speculative connection is only a warm-up and can be skipped,
    // but a fallback transaction has a real transaction waiting on its
    // callback to move off a connection that may never come up (e.g. HTTP/3 to
    // an endpoint that blackholes QUIC). Dropping the callback would leave that
    // transaction stalled until the HTTP/3 connection times out, so let it fall
    // back anyway; it will get a connection from the fallback entry through the
    // regular dispatch path once one is free.
    if (aTrans->IsForFallback()) {
      aTrans->InvokeCallback();
    }
  }
}

void nsHttpConnectionMgr::DoFallbackConnection(SpeculativeTransaction* aTrans,
                                               bool aFetchHTTPSRR) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(aTrans);

  LOG(("nsHttpConnectionMgr::DoFallbackConnection"));

  bool availableForDispatchNow = false;
  bool aIsWildcard = false;
  ConnectionEntry* ent = GetOrCreateConnectionEntry(
      aTrans->ConnectionInfo(), false, aTrans->Caps() & NS_HTTP_DISALLOW_SPDY,
      aTrans->Caps() & NS_HTTP_DISALLOW_HTTP3, &aIsWildcard,
      &availableForDispatchNow);

  if (availableForDispatchNow) {
    LOG(
        ("nsHttpConnectionMgr::DoFallbackConnection fallback connection is "
         "ready for dispatching ent=%p",
         ent));
    aTrans->InvokeCallback();
    return;
  }

  DoSpeculativeConnectionInternal(ent, aTrans, aFetchHTTPSRR);
}

void nsHttpConnectionMgr::OnMsgSpeculativeConnect(int32_t, ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  SpeculativeConnectArgs* args = static_cast<SpeculativeConnectArgs*>(param);

  LOG(
      ("nsHttpConnectionMgr::OnMsgSpeculativeConnect [ci=%s, "
       "mFetchHTTPSRR=%d]\n",
       args->mTrans->ConnectionInfo()->HashKey().get(), args->mFetchHTTPSRR));
  DoSpeculativeConnection(args->mTrans, args->mFetchHTTPSRR);
}

bool nsHttpConnectionMgr::BeConservativeIfProxied(nsIProxyInfo* proxy) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
#ifdef MOZ_FIREBLOOD_GECKO
  bool hostEmpty = true;
  if (proxy) {
    nsAutoCString proxyHost;
    proxy->GetHost(proxyHost);
    hostEmpty = proxyHost.IsEmpty();
  }
  return fb_http_be_conservative_proxy(mBeConservativeForProxy ? 1u : 0u,
                                       proxy ? 1u : 0u,
                                       hostEmpty ? 1u : 0u) == 1;
#else
  if (mBeConservativeForProxy) {
    // The pref says to be conservative for proxies.
    return true;
  }

  if (!proxy) {
    // There is no proxy, so be conservative by default.
    return true;
  }

  // Be conservative only if there is no proxy host set either.
  // This logic was copied from nsSSLIOLayerAddToSocket.
  nsAutoCString proxyHost;
  proxy->GetHost(proxyHost);
  return proxyHost.IsEmpty();
#endif
}

// register a connection to receive CanJoinConnection() for particular
// origin keys
void nsHttpConnectionMgr::RegisterOriginCoalescingKey(HttpConnectionBase* conn,
                                                      const nsACString& host,
                                                      int32_t port) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  nsHttpConnectionInfo* ci = conn ? conn->ConnectionInfo() : nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm3_reg_coalesce_skip(
          ci ? 1u : 0u, (ci && conn->CanDirectlyActivate()) ? 1u : 0u) != 0) {
#else
  if (!ci || !conn->CanDirectlyActivate()) {
#endif
    return;
  }

  CoalescingKey newKey =
      nsHttpConnectionInfo::BuildOriginFrameHashKey(ci, host, port);
  mCoalescingHash.GetOrInsertNew(newKey.mHash, 1)
      ->AppendElement(CoalescedConnection{
          do_GetWeakReference(static_cast<nsISupportsWeakReference*>(conn)),
          newKey.mString});

  LOG(
      ("nsHttpConnectionMgr::RegisterOriginCoalescingKey "
       "Established New Coalescing Key %" PRIu32 " to %p %s\n",
       newKey.mHash, conn, ci->HashKey().get()));
}

bool nsHttpConnectionMgr::GetConnectionData(nsTArray<HttpRetParams>* aArg) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  for (const RefPtr<ConnectionEntry>& ent : mCT.Values()) {
    aArg->AppendElement(ent->GetConnectionData());
  }

  return true;
}

bool nsHttpConnectionMgr::GetHttp3ConnectionStatsData(
    nsTArray<Http3ConnectionStatsParams>* aArg) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  for (const RefPtr<ConnectionEntry>& ent : mCT.Values()) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr9_stats_skip_private(ent->mConnInfo->GetPrivate() ? 1u
                                                                      : 0u) !=
        0) {
#else
    if (ent->mConnInfo->GetPrivate()) {
#endif
      continue;
    }
    aArg->AppendElement(ent->GetHttp3ConnectionStatsData());
  }

  return true;
}

void nsHttpConnectionMgr::ResetIPFamilyPreference(nsHttpConnectionInfo* ci) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  ConnectionEntry* ent = mCT.GetWeak(ci->HashKey());
  if (ent) {
    ent->ResetIPFamilyPreference();
  }
}

void nsHttpConnectionMgr::ExcludeHttp2(const nsHttpConnectionInfo* ci) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::ExcludeHttp2 excluding ci %s",
       ci->HashKey().get()));
  ConnectionEntry* ent = mCT.GetWeak(ci->HashKey());
  if (!ent) {
    LOG(("nsHttpConnectionMgr::ExcludeHttp2 no entry found?!"));
    return;
  }

  ent->DisallowHttp2();
}

void nsHttpConnectionMgr::ExcludeHttp3(const nsHttpConnectionInfo* ci) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("nsHttpConnectionMgr::ExcludeHttp3 exclude ci %s", ci->HashKey().get()));
  ConnectionEntry* ent = mCT.GetWeak(ci->HashKey());
  if (!ent) {
    LOG(("nsHttpConnectionMgr::ExcludeHttp3 no entry found?!"));
    return;
  }

  ent->DontReuseHttp3Conn();
}

bool nsHttpConnectionMgr::MoveToWildCardConnEntry(
    nsHttpConnectionInfo* specificCI, nsHttpConnectionInfo* wildCardCI,
    HttpConnectionBase* proxyConn) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  MOZ_ASSERT(specificCI->UsingHttpsProxy());

  LOG(
      ("nsHttpConnectionMgr::MakeConnEntryWildCard conn %p has requested to "
       "change CI from %s to %s\n",
       proxyConn, specificCI->HashKey().get(), wildCardCI->HashKey().get()));

  ConnectionEntry* ent = mCT.GetWeak(specificCI->HashKey());
  LOG(
      ("nsHttpConnectionMgr::MakeConnEntryWildCard conn %p using ent %p (spdy "
       "%d, h3=%d)\n",
       proxyConn, ent, ent ? ent->mUsingSpdy : 0,
       ent ? ent->IsHttp3ProxyConnection() : 0));

  // Source entry is normally mUsingSpdy (H2) or IsHttp3ProxyConnection
  // (MASQUE); an HTTPS proxy over h3 is neither, so also accept an H3
  // connection directly.
  bool proxyConnIsHttp3 = proxyConn && proxyConn->UsingHttp3();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr9_move_wc_eligible(
          ent ? 1u : 0u, (ent && ent->mUsingSpdy) ? 1u : 0u,
          (ent && ent->IsHttp3ProxyConnection()) ? 1u : 0u,
          proxyConnIsHttp3 ? 1u : 0u) == 0) {
#else
  if (!ent || (!ent->mUsingSpdy && !ent->IsHttp3ProxyConnection() &&
               !proxyConnIsHttp3)) {
#endif
    LOG(
        ("nsHttpConnectionMgr::MakeConnEntryWildCard BAILING conn %p: ent=%p "
         "mUsingSpdy=%d isH3Proxy=%d proxyConnIsHttp3=%d specificCI=%s -- no "
         "wildcard entry will be created and the connection stays in the "
         "specific entry\n",
         proxyConn, ent, ent ? ent->mUsingSpdy : 0,
         ent ? ent->IsHttp3ProxyConnection() : 0, proxyConnIsHttp3,
         specificCI->HashKey().get()));
    return false;
  }

  bool isWildcard = false;
  ConnectionEntry* wcEnt =
      GetOrCreateConnectionEntry(wildCardCI, true, false, false, &isWildcard);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm3_wc_same_ent(wcEnt == ent ? 1u : 0u) != 0) {
#else
  if (wcEnt == ent) {
#endif
    // nothing to do!
    LOG(("nothing to do "));
    return true;
  }
  if (ent->mUsingSpdy) {
    wcEnt->mUsingSpdy = true;
  } else {
    MOZ_ASSERT(wcEnt->IsHttp3ProxyConnection() || proxyConnIsHttp3);
  }

  LOG(
      ("nsHttpConnectionMgr::MakeConnEntryWildCard ent %p "
       "idle=%zu active=%zu half=%zu pending=%zu\n",
       ent, ent->IdleConnectionsLength(), ent->ActiveConnsLength(),
       ent->DnsAndConnectSocketsLength(), ent->PendingQueueLength()));

  LOG(
      ("nsHttpConnectionMgr::MakeConnEntryWildCard wc-ent %p "
       "idle=%zu active=%zu half=%zu pending=%zu\n",
       wcEnt, wcEnt->IdleConnectionsLength(), wcEnt->ActiveConnsLength(),
       wcEnt->DnsAndConnectSocketsLength(), wcEnt->PendingQueueLength()));

  ent->MoveConnection(proxyConn, wcEnt);
  // Ensure other wildcard connections are closed gracefully.
  wcEnt->MakeAllDontReuseExcept(proxyConn);

  LOG((
      "nsHttpConnectionMgr::MakeConnEntryWildCard MOVED conn %p from ent %p to "
      "wc-ent %p\n",
      proxyConn, ent, wcEnt));
  return true;
}

bool nsHttpConnectionMgr::RemoveTransFromConnEntry(nsHttpTransaction* aTrans,
                                                   const nsACString& aHashKey) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  LOG(("nsHttpConnectionMgr::RemoveTransFromConnEntry: trans=%p ci=%s", aTrans,
       PromiseFlatCString(aHashKey).get()));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm3_stats_skip_empty(aHashKey.IsEmpty() ? 1u : 0u) != 0) {
#else
  if (aHashKey.IsEmpty()) {
#endif
    return false;
  }

  // Step 1: Get the transaction's connection entry.
  ConnectionEntry* entry = mCT.GetWeak(aHashKey);
  if (!entry) {
    return false;
  }

  // Step 2: Try to find the undispatched transaction.
  return entry->RemoveTransFromPendingQ(aTrans);
}

void nsHttpConnectionMgr::IncreaseNumDnsAndConnectSockets() {
  mNumDnsAndConnectSockets++;
}

void nsHttpConnectionMgr::DecreaseNumDnsAndConnectSockets() {
  MOZ_ASSERT(mNumDnsAndConnectSockets);
#ifdef MOZ_FIREBLOOD_GECKO
  mNumDnsAndConnectSockets =
      fb_http_cmgr9_dec_half_safe(mNumDnsAndConnectSockets);
#else
  if (mNumDnsAndConnectSockets) {  // just in case
    mNumDnsAndConnectSockets--;
  }
#endif
}

already_AddRefed<PendingTransactionInfo>
nsHttpConnectionMgr::FindTransactionHelper(bool removeWhenFound,
                                           ConnectionEntry* aEnt,
                                           nsAHttpTransaction* aTrans) {
  nsTArray<RefPtr<PendingTransactionInfo>>* pendingQ =
      aEnt->GetTransactionPendingQHelper(aTrans);

  int32_t index =
      pendingQ ? pendingQ->IndexOf(aTrans, 0, PendingComparator()) : -1;

  RefPtr<PendingTransactionInfo> info;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_hcm3_find_tx_found(index) != 0) {
#else
  if (index != -1) {
#endif
    info = (*pendingQ)[index];
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_cmgr9_find_tx_remove_ok(index, removeWhenFound ? 1u : 0u) !=
        0) {
#else
    if (removeWhenFound) {
#endif
      pendingQ->RemoveElementAt(index);
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_net_hcm3_rm_not_urgent(aTrans->Caps(), NS_HTTP_URGENT_START) !=
          0) {
#else
      if (!(aTrans->Caps() & NS_HTTP_URGENT_START)) {
#endif
        aEnt->OnPendingTransactionRemovedFromTable();
      }
    }
  }
  return info.forget();
}

already_AddRefed<ConnectionEntry> nsHttpConnectionMgr::FindConnectionEntry(
    const nsHttpConnectionInfo* ci) {
  return mCT.Get(ci->HashKey());
}

nsHttpConnectionMgr* nsHttpConnectionMgr::AsHttpConnectionMgr() { return this; }

void nsHttpConnectionMgr::NewIdleConnectionAdded(uint32_t timeToLive) {
  mNumIdleConns++;

  // If the added connection was first idle connection or has shortest
  // time to live among the watched connections, pruning dead
  // connections needs to be done when it can't be reused anymore.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cmgr9_idle_needs_timer_update(mTimer ? 1u : 0u, NowInSeconds(),
                                            timeToLive,
                                            mTimeOfNextWakeUp) != 0) {
#else
  if (!mTimer || NowInSeconds() + timeToLive < mTimeOfNextWakeUp) {
#endif
    PruneDeadConnectionsAfter(timeToLive);
  }
}

void nsHttpConnectionMgr::DecrementNumIdleConns() {
  MOZ_ASSERT(mNumIdleConns);
  mNumIdleConns--;
  ConditionallyStopPruneDeadConnectionsTimer();
}

// A structure used to marshall objects necessary for ServerCertificateHashaes
class nsStoreServerCertHashesData : public ARefBase {
 public:
  nsStoreServerCertHashesData(
      nsHttpConnectionInfo* aConnInfo, bool aNoSpdy, bool aNoHttp3,
      nsTArray<RefPtr<nsIWebTransportHash>>&& aServerCertHashes)
      : mConnInfo(aConnInfo),
        mNoSpdy(aNoSpdy),
        mNoHttp3(aNoHttp3),
        mServerCertHashes(std::move(aServerCertHashes)) {}

  NS_INLINE_DECL_THREADSAFE_REFCOUNTING(nsStoreServerCertHashesData, override)

  RefPtr<nsHttpConnectionInfo> mConnInfo;
  bool mNoSpdy;
  bool mNoHttp3;
  nsTArray<RefPtr<nsIWebTransportHash>> mServerCertHashes;

 private:
  virtual ~nsStoreServerCertHashesData() = default;
};

// The connection manager needs to know the hashes used for a WebTransport
// connection authenticated with serverCertHashes
nsresult nsHttpConnectionMgr::StoreServerCertHashes(
    nsHttpConnectionInfo* aConnInfo, bool aNoSpdy, bool aNoHttp3,
    nsTArray<RefPtr<nsIWebTransportHash>>&& aServerCertHashes) {
  RefPtr<nsHttpConnectionInfo> ci = aConnInfo;
  RefPtr<nsStoreServerCertHashesData> data = new nsStoreServerCertHashesData(
      ci, aNoSpdy, aNoHttp3, std::move(aServerCertHashes));
  return PostEvent(&nsHttpConnectionMgr::OnMsgStoreServerCertHashes, 0, data);
}

void nsHttpConnectionMgr::OnMsgStoreServerCertHashes(int32_t, ARefBase* param) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  nsStoreServerCertHashesData* data =
      static_cast<nsStoreServerCertHashesData*>(param);

  bool isWildcard;
  ConnectionEntry* connEnt = GetOrCreateConnectionEntry(
      data->mConnInfo, true, data->mNoSpdy, data->mNoHttp3, &isWildcard);
  MOZ_ASSERT(!isWildcard, "No webtransport with wildcard");
  connEnt->SetServerCertHashes(std::move(data->mServerCertHashes));
}

const nsTArray<RefPtr<nsIWebTransportHash>>*
nsHttpConnectionMgr::GetServerCertHashes(nsHttpConnectionInfo* aConnInfo) {
  ConnectionEntry* connEnt = mCT.GetWeak(aConnInfo->HashKey());
  if (!connEnt) {
    MOZ_ASSERT(0);
    return nullptr;
  }
  return &connEnt->GetServerCertHashes();
}

void nsHttpConnectionMgr::CheckTransInPendingQueue(nsHttpTransaction* aTrans) {
  // We only do this check on socket thread. When this function is called on
  // main thread, the transaction is newly created, so we can skip this check.
  if (!OnSocketThread()) {
    return;
  }

  nsAutoCString hashKey;
  aTrans->GetHashKeyOfConnectionEntry(hashKey);
  if (hashKey.IsEmpty()) {
    return;
  }

  bool foundInPendingQ = RemoveTransFromConnEntry(aTrans, hashKey);
  if (foundInPendingQ) {
    glean::networking::trans_found_in_pending_queue.Add(1);
  }
  MOZ_ASSERT(!foundInPendingQ);
}

bool nsHttpConnectionMgr::AllowToRetryDifferentIPFamilyForHttp3(
    nsHttpConnectionInfo* ci, nsresult aError) {
  ConnectionEntry* ent = mCT.GetWeak(ci->HashKey());
  if (!ent) {
    return false;
  }

  return ent->AllowToRetryDifferentIPFamilyForHttp3(aError);
}

void nsHttpConnectionMgr::SetRetryDifferentIPFamilyForHttp3(
    nsHttpConnectionInfo* ci, uint16_t aIPFamily) {
  ConnectionEntry* ent = mCT.GetWeak(ci->HashKey());
  if (!ent) {
    return;
  }

  ent->SetRetryDifferentIPFamilyForHttp3(aIPFamily);
}

}  // namespace mozilla::net
