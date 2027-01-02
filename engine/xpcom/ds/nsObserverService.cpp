/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsObserverService.h"

#include "MainThreadUtils.h"
#include "mozilla/AppShutdown.h"
#include "mozilla/CycleCollectedJSRuntime.h"
#include "mozilla/Logging.h"
#include "mozilla/ProfilerLabels.h"
#include "mozilla/ProfilerMarkers.h"
#include "mozilla/TimeStamp.h"
#include "mozilla/Try.h"
#include "mozilla/net/NeckoCommon.h"
#include "nsComponentManagerUtils.h"
#include "nsContentUtils.h"
#include "nsCycleCollector.h"
#include "nsEnumeratorUtils.h"
#include "nsIConsoleService.h"
#include "nsIObserver.h"
#include "nsIObserverService.h"
#include "nsIScriptError.h"
#include "nsObserverList.h"
#include "nsServiceManagerUtils.h"
#include "nsString.h"
#include "nsThreadUtils.h"
#include "xpcpublic.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

// Log module for nsObserverService logging...
//
// To enable logging (see prlog.h for full details):
//
//    set MOZ_LOG=ObserverService:5
//    set MOZ_LOG_FILE=service.log
//
// This enables LogLevel::Debug level information and places all output in
// the file service.log.
static mozilla::LazyLogModule sObserverServiceLog("ObserverService");
#define LOG(x) MOZ_LOG(sObserverServiceLog, mozilla::LogLevel::Debug, x)

using namespace mozilla;

NS_IMETHODIMP
nsObserverService::CollectReports(nsIHandleReportCallback* aHandleReport,
                                  nsISupports* aData, bool aAnonymize) {
  AssertIsOnMainThread();

  struct SuspectObserver {
    SuspectObserver(const char* aTopic, size_t aReferentCount)
        : mTopic(aTopic), mReferentCount(aReferentCount) {}
    const char* mTopic;
    size_t mReferentCount;
  };

  size_t totalNumStrong = 0;
  size_t totalNumWeakAlive = 0;
  size_t totalNumWeakDead = 0;
  nsTArray<SuspectObserver> suspectObservers;

  for (auto iter = mObserverTopicTable.Iter(); !iter.Done(); iter.Next()) {
    nsObserverList* observerList = iter.Get();
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_obs2_has_list(observerList ? 1u : 0u) == 0u) {
#else
    if (!observerList) {
#endif
      continue;
    }

    size_t topicNumStrong = 0;
    size_t topicNumWeakAlive = 0;
    size_t topicNumWeakDead = 0;

    nsMaybeWeakPtrArray<nsIObserver>& observers = observerList->mObservers;
    for (uint32_t i = 0; i < observers.Length(); i++) {
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_obs2_is_weak(observers[i].IsWeak() ? 1u : 0u) != 0u) {
        nsCOMPtr<nsIObserver> ref = observers[i].GetValue();
        if (fb_xpcom_obs_is_weak_dead(ref ? 1u : 0u) != 0u) {
          topicNumWeakDead =
              static_cast<size_t>(fb_xpcom_obs2_inc_count(topicNumWeakDead));
        } else {
          topicNumWeakAlive =
              static_cast<size_t>(fb_xpcom_obs2_inc_count(topicNumWeakAlive));
        }
      } else {
        topicNumStrong =
            static_cast<size_t>(fb_xpcom_obs2_inc_count(topicNumStrong));
      }
#else
      if (observers[i].IsWeak()) {
        nsCOMPtr<nsIObserver> ref = observers[i].GetValue();
        if (ref) {
          topicNumWeakAlive++;
        } else {
          topicNumWeakDead++;
        }
      } else {
        topicNumStrong++;
      }
#endif
    }

#ifdef MOZ_FIREBLOOD_GECKO
    totalNumStrong = static_cast<size_t>(
        fb_xpcom_obs2_add_count(totalNumStrong, topicNumStrong));
    totalNumWeakAlive = static_cast<size_t>(
        fb_xpcom_obs2_add_count(totalNumWeakAlive, topicNumWeakAlive));
    totalNumWeakDead = static_cast<size_t>(
        fb_xpcom_obs2_add_count(totalNumWeakDead, topicNumWeakDead));
#else
    totalNumStrong += topicNumStrong;
    totalNumWeakAlive += topicNumWeakAlive;
    totalNumWeakDead += topicNumWeakDead;
#endif

    // Keep track of topics that have a suspiciously large number
    // of referents (symptom of leaks).
#ifdef MOZ_FIREBLOOD_GECKO
    size_t topicTotal = static_cast<size_t>(
        fb_xpcom_obs_topic_total(topicNumStrong, topicNumWeakAlive, topicNumWeakDead));
    if (fb_xpcom_obs_is_suspect(topicTotal, kSuspectReferentCount) != 0u) {
#else
    size_t topicTotal = topicNumStrong + topicNumWeakAlive + topicNumWeakDead;
    if (topicTotal > kSuspectReferentCount) {
#endif
      SuspectObserver suspect(observerList->GetKey(), topicTotal);
      suspectObservers.AppendElement(suspect);
    }
  }

  // These aren't privacy-sensitive and so don't need anonymizing.
#ifdef MOZ_FIREBLOOD_GECKO
  for (uint32_t i = 0;
       fb_xpcom_obs3_idx_lt_suspect(
           i, static_cast<uint32_t>(suspectObservers.Length())) != 0u;
       i++) {
#else
  for (uint32_t i = 0; i < suspectObservers.Length(); i++) {
#endif
    SuspectObserver& suspect = suspectObservers[i];
    nsPrintfCString suspectPath("observer-service-suspect/referent(topic=%s)",
                                suspect.mTopic);
    aHandleReport->Callback(
        /* process */ ""_ns, suspectPath, KIND_OTHER, UNITS_COUNT,
        suspect.mReferentCount,
        nsLiteralCString("A topic with a suspiciously large number of "
                         "referents.  This may be symptomatic of a leak "
                         "if the number of referents is high with "
                         "respect to the number of windows."),
        aData);
  }

  MOZ_COLLECT_REPORT(
      "observer-service/referent/strong", KIND_OTHER, UNITS_COUNT,
      totalNumStrong,
      "The number of strong references held by the observer service.");

  MOZ_COLLECT_REPORT(
      "observer-service/referent/weak/alive", KIND_OTHER, UNITS_COUNT,
      totalNumWeakAlive,
      "The number of weak references held by the observer service that are "
      "still alive.");

  MOZ_COLLECT_REPORT(
      "observer-service/referent/weak/dead", KIND_OTHER, UNITS_COUNT,
      totalNumWeakDead,
      "The number of weak references held by the observer service that are "
      "dead.");

  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////
// nsObserverService Implementation

NS_IMPL_ISUPPORTS(nsObserverService, nsIObserverService, nsObserverService,
                  nsIMemoryReporter)

nsObserverService::~nsObserverService() { Shutdown(); }

void nsObserverService::RegisterReporter() { RegisterWeakMemoryReporter(this); }

void nsObserverService::Shutdown() {
  AssertIsOnMainThread();

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_is_shutting_down(mShuttingDown ? 1u : 0u) != 0u) {
#else
  if (mShuttingDown) {
#endif
    return;
  }

  mShuttingDown = true;
  UnregisterWeakMemoryReporter(this);
  mObserverTopicTable.Clear();
}

nsresult nsObserverService::Create(const nsIID& aIID, void** aInstancePtr) {
  LOG(("nsObserverService::Create()"));

  ReleaseAssertIsOnMainThread();
  RefPtr<nsObserverService> os = new nsObserverService();

  // The memory reporter can not be immediately registered here because
  // the nsMemoryReporterManager may attempt to get the nsObserverService
  // during initialization, causing a recursive GetService.
  NS_DispatchToCurrentThread(
      NewRunnableMethod("nsObserverService::RegisterReporter", os,
                        &nsObserverService::RegisterReporter));

  return os->QueryInterface(aIID, aInstancePtr);
}

nsresult nsObserverService::EnsureValidCall() const {
  ReleaseAssertIsOnMainThread();

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs2_is_shutting_down(mShuttingDown ? 1u : 0u) != 0u) {
    NS_ERROR("Using observer service after XPCOM shutdown!");
  }
  return static_cast<nsresult>(fb_xpcom_obs2_valid_call_rv(
      mShuttingDown ? 1u : 0u,
      static_cast<uint32_t>(NS_ERROR_ILLEGAL_DURING_SHUTDOWN)));
#else
  if (mShuttingDown) {
    NS_ERROR("Using observer service after XPCOM shutdown!");
    return NS_ERROR_ILLEGAL_DURING_SHUTDOWN;
  }

  return NS_OK;
#endif
}

nsresult nsObserverService::FilterHttpOnTopics(const char* aTopic) {
  // Specifically allow some http-on-* observer notifications in the child
  // process.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs2_should_filter(
          fb_xpcom_obs2_is_necko_child(mozilla::net::IsNeckoChild() ? 1u : 0u),
          fb_xpcom_obs_http_on_allowed(reinterpret_cast<const uint8_t*>(aTopic),
                                       strlen(aTopic))) != 0u) {
#else
  if (mozilla::net::IsNeckoChild() && !strncmp(aTopic, "http-on-", 8) &&
      strcmp(aTopic, "http-on-before-stop-request") &&
      strcmp(aTopic, "http-on-failed-opening-request") &&
      strcmp(aTopic, "http-on-resource-cache-response") &&
      strcmp(aTopic, "http-on-opening-request") &&
      strcmp(aTopic, "http-on-stop-request")) {
#endif
    nsCOMPtr<nsIConsoleService> console(
        do_GetService(NS_CONSOLESERVICE_CONTRACTID));
    nsCOMPtr<nsIScriptError> error(
        do_CreateInstance(NS_SCRIPTERROR_CONTRACTID));
    error->Init(u"http-on-* observers only work in the parent process"_ns,
                ""_ns, 0, 0, nsIScriptError::warningFlag,
                "chrome javascript"_ns, false /* from private window */,
                true /* from chrome context */);
    console->LogMessage(error);

    return NS_ERROR_NOT_IMPLEMENTED;
  }

  return NS_OK;
}

NS_IMETHODIMP
nsObserverService::AddObserver(nsIObserver* aObserver, const char* aTopic,
                               bool aOwnsWeak) {
  LOG(("nsObserverService::AddObserver(%p: %s, %s)", (void*)aObserver, aTopic,
       aOwnsWeak ? "weak" : "strong"));

  MOZ_TRY(EnsureValidCall());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_is_null_arg(NS_WARN_IF(!aObserver) ? 0u : 1u,
                                NS_WARN_IF(!aTopic) ? 0u : 1u) != 0u) {
#else
  if (NS_WARN_IF(!aObserver) || NS_WARN_IF(!aTopic)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  MOZ_TRY(FilterHttpOnTopics(aTopic));

  nsObserverList* observerList = mObserverTopicTable.PutEntry(aTopic);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_has_list(observerList ? 1u : 0u) == 0u) {
#else
  if (!observerList) {
#endif
    return NS_ERROR_OUT_OF_MEMORY;
  }

  return observerList->AddObserver(aObserver, aOwnsWeak);
}

NS_IMETHODIMP
nsObserverService::RemoveObserver(nsIObserver* aObserver, const char* aTopic) {
  LOG(("nsObserverService::RemoveObserver(%p: %s)", (void*)aObserver, aTopic));

  ReleaseAssertIsOnMainThread();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_rem_shutting_down(mShuttingDown ? 1u : 0u) != 0u) {
#else
  if (mShuttingDown) {
#endif
    // The service is shutting down. Let's ignore this call.
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_rem_null_arg(NS_WARN_IF(!aObserver) ? 0u : 1u,
                                 NS_WARN_IF(!aTopic) ? 0u : 1u) != 0u) {
#else
  if (NS_WARN_IF(!aObserver) || NS_WARN_IF(!aTopic)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  nsObserverList* observerList = mObserverTopicTable.GetEntry(aTopic);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_rem_has_list(observerList ? 1u : 0u) == 0u) {
#else
  if (!observerList) {
#endif
    return NS_ERROR_FAILURE;
  }

  return observerList->RemoveObserver(aObserver);
}

NS_IMETHODIMP
nsObserverService::EnumerateObservers(const char* aTopic,
                                      nsISimpleEnumerator** anEnumerator) {
  LOG(("nsObserverService::EnumerateObservers(%s)", aTopic));

  MOZ_TRY(EnsureValidCall());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_enum_null_arg(NS_WARN_IF(!anEnumerator) ? 0u : 1u,
                                  NS_WARN_IF(!aTopic) ? 0u : 1u) != 0u) {
#else
  if (NS_WARN_IF(!anEnumerator) || NS_WARN_IF(!aTopic)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  nsObserverList* observerList = mObserverTopicTable.GetEntry(aTopic);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_enum_has_list(observerList ? 1u : 0u) == 0u) {
#else
  if (!observerList) {
#endif
    return NS_NewEmptyEnumerator(anEnumerator);
  }

  observerList->GetObserverList(anEnumerator);
  return NS_OK;
}

// Enumerate observers of aTopic and call Observe on each.
NS_IMETHODIMP nsObserverService::NotifyObservers(nsISupports* aSubject,
                                                 const char* aTopic,
                                                 const char16_t* aSomeData) {
  LOG(("nsObserverService::NotifyObservers(%s)", aTopic));

  MOZ_TRY(EnsureValidCall());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_notify_has_topic(NS_WARN_IF(!aTopic) ? 0u : 1u) == 0u) {
#else
  if (NS_WARN_IF(!aTopic)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  MOZ_ASSERT(AppShutdown::IsNoOrLegalShutdownTopic(aTopic));

#ifdef DEBUG
  // Use NotifyWhenScriptSafe for anything that can run during the GC callback.
  CycleCollectedJSRuntime* ccRuntime = CycleCollectedJSRuntime::Get();
  MOZ_ASSERT_IF(ccRuntime, !ccRuntime->IsInGCCallback());
  MOZ_ASSERT(!nsCycleCollector_isFreeingSnowWhite());
#endif

  AUTO_PROFILER_MARKER_TEXT("NotifyObservers", OTHER, MarkerStack::Capture(),
                            nsDependentCString(aTopic));
  AUTO_PROFILER_LABEL_DYNAMIC_CSTR_NONSENSITIVE(
      "nsObserverService::NotifyObservers", OTHER, aTopic);

  nsObserverList* observerList = mObserverTopicTable.GetEntry(aTopic);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_notify_has_list(observerList ? 1u : 0u) != 0u) {
#else
  if (observerList) {
#endif
    observerList->NotifyObservers(aSubject, aTopic, aSomeData);
  }

  return NS_OK;
}

NS_IMETHODIMP
nsObserverService::UnmarkGrayStrongObservers() {
  MOZ_TRY(EnsureValidCall());

  nsCOMArray<nsIObserver> strongObservers;
#ifdef MOZ_FIREBLOOD_GECKO
  for (auto iter = mObserverTopicTable.Iter();
       fb_xpcom_obs3_not_done_iter(iter.Done() ? 1u : 0u) != 0u; iter.Next()) {
#else
  for (auto iter = mObserverTopicTable.Iter(); !iter.Done(); iter.Next()) {
#endif
    nsObserverList* aObserverList = iter.Get();
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_obs3_unmark_has_list(aObserverList ? 1u : 0u) != 0u) {
#else
    if (aObserverList) {
#endif
      aObserverList->AppendStrongObservers(strongObservers);
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  for (uint32_t i = 0;
       fb_xpcom_obs3_idx_lt_strong(
           i, static_cast<uint32_t>(strongObservers.Length())) != 0u;
       ++i) {
#else
  for (uint32_t i = 0; i < strongObservers.Length(); ++i) {
#endif
    xpc_TryUnmarkWrappedGrayObject(strongObservers[i]);
  }

  return NS_OK;
}

bool nsObserverService::HasObservers(const char* aTopic) {
  AssertIsOnMainThread();
  return mObserverTopicTable.Contains(aTopic);
}

namespace {

class NotifyWhenScriptSafeRunnable : public mozilla::Runnable {
 public:
  NotifyWhenScriptSafeRunnable(nsIObserverService* aObs, nsISupports* aSubject,
                               const char* aTopic, const char16_t* aData)
      : mozilla::Runnable("NotifyWhenScriptSafeRunnable"),
        mObs(aObs),
        mSubject(aSubject),
        mTopic(aTopic) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_obs3_has_data_ptr(aData ? 1u : 0u) != 0u) {
#else
    if (aData) {
#endif
      mData.Assign(aData);
    } else {
      mData.SetIsVoid(true);
    }
  }

  NS_IMETHOD Run() override {
#ifdef MOZ_FIREBLOOD_GECKO
    const char16_t* data =
        fb_xpcom_obs3_data_is_void(mData.IsVoid() ? 1u : 0u) != 0u
            ? nullptr
            : mData.get();
#else
    const char16_t* data = mData.IsVoid() ? nullptr : mData.get();
#endif
    return mObs->NotifyObservers(mSubject, mTopic.get(), data);
  }

 private:
  nsCOMPtr<nsIObserverService> mObs;
  nsCOMPtr<nsISupports> mSubject;
  nsCString mTopic;
  nsString mData;
};

}  // namespace

nsresult nsIObserverService::NotifyWhenScriptSafe(nsISupports* aSubject,
                                                  const char* aTopic,
                                                  const char16_t* aData) {
  // It's not safe to run script in the GC callback but there is no suitable
  // scope to add a script blocker.
  CycleCollectedJSRuntime* ccRuntime = CycleCollectedJSRuntime::Get();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs_need_async_notify(
          (ccRuntime && ccRuntime->IsInGCCallback()) ? 1u : 0u,
          nsCycleCollector_isFreeingSnowWhite() ? 1u : 0u) != 0u) {
#else
  if ((ccRuntime && ccRuntime->IsInGCCallback()) ||
      nsCycleCollector_isFreeingSnowWhite()) {
#endif
    return NS_DispatchToMainThread(MakeAndAddRef<NotifyWhenScriptSafeRunnable>(
        this, aSubject, aTopic, aData));
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_obs3_not_safe_script(nsContentUtils::IsSafeToRunScript() ? 1u
                                                                        : 0u) !=
      0u) {
#else
  if (!nsContentUtils::IsSafeToRunScript()) {
#endif
    nsContentUtils::AddScriptRunner(MakeAndAddRef<NotifyWhenScriptSafeRunnable>(
        this, aSubject, aTopic, aData));
    return NS_OK;
  }

  return NotifyObservers(aSubject, aTopic, aData);
}
