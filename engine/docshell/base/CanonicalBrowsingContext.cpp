/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/dom/CanonicalBrowsingContext.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#include <algorithm>

#include "ContentAnalysis.h"
#include "ErrorList.h"
#include "SessionHistoryEntry.h"
#include "mozilla/CheckedInt.h"
#include "mozilla/Components.h"
#include "mozilla/ErrorResult.h"
#include "mozilla/EventForwards.h"
#include "mozilla/AsyncEventDispatcher.h"
#include "mozilla/dom/BrowserParent.h"
#include "mozilla/dom/BrowsingContextBinding.h"
#include "mozilla/dom/BrowsingContextGroup.h"
#include "mozilla/dom/ChromeUtils.h"
#include "mozilla/dom/ContentParent.h"
#include "mozilla/dom/EventTarget.h"
#include "mozilla/dom/Navigation.h"
#include "mozilla/dom/NavigationUtils.h"
#include "mozilla/dom/PBrowserParent.h"
#include "mozilla/dom/PBackgroundSessionStorageCache.h"
#include "mozilla/dom/PWindowGlobalParent.h"
#include "mozilla/dom/Promise.h"
#include "mozilla/dom/Promise-inl.h"
#include "mozilla/dom/WindowGlobalParent.h"
#include "mozilla/dom/ContentProcessManager.h"
#include "mozilla/dom/MediaController.h"
#include "mozilla/dom/MediaControlService.h"
#include "mozilla/dom/ContentPlaybackController.h"
#include "mozilla/dom/SessionStorageManager.h"
#include "mozilla/ipc/ProtocolUtils.h"
#include "mozilla/layers/CompositorBridgeChild.h"
#include "mozilla/layout/RemotePrintJobParent.h"
#include "mozilla/net/DocumentLoadListener.h"
#include "mozilla/NullPrincipal.h"
#include "mozilla/ScopedPrefs.h"
#include "mozilla/StaticPrefs_browser.h"
#include "mozilla/StaticPrefs_docshell.h"
#include "mozilla/StaticPrefs_fission.h"
#include "mozilla/StaticPrefs_security.h"
#include "mozilla/glean/DomMetrics.h"
#include "mozilla/ProfilerMarkers.h"
#include "nsILayoutHistoryState.h"
#include "nsIParentalControlsService.h"
#include "nsIPrintSettings.h"
#include "nsIPrintSettingsService.h"
#include "nsISupports.h"
#include "nsIWebNavigation.h"
#include "nsDocShell.h"
#include "nsDocShellLoadTypes.h"
#include "nsFrameLoader.h"
#include "nsFrameLoaderOwner.h"
#include "nsGlobalWindowOuter.h"
#include "nsIContentAnalysis.h"
#include "nsIHttpChannel.h"
#include "nsIWebBrowserChrome.h"
#include "nsIXULRuntime.h"
#include "nsAboutProtocolUtils.h"
#include "nsNetUtil.h"
#include "nsDocShellLoadState.h"
#include "nsSHistory.h"
#include "nsSecureBrowserUI.h"
#include "nsQueryObject.h"
#include "nsBrowserStatusFilter.h"
#include "nsIBrowser.h"
#include "nsTHashSet.h"
#include "nsISessionStoreFunctions.h"
#include "nsIXPConnect.h"
#include "nsImportModule.h"
#include "UnitTransforms.h"
#include "nsIOpenWindowInfo.h"
#include "nsOpenWindowInfo.h"

using namespace mozilla::ipc;

extern mozilla::LazyLogModule gAutoplayPermissionLog;
extern mozilla::LazyLogModule gNavigationAPILog;
extern mozilla::LazyLogModule gSHLog;
extern mozilla::LazyLogModule gSHIPBFCacheLog;

#define AUTOPLAY_LOG(msg, ...) \
  MOZ_LOG(gAutoplayPermissionLog, LogLevel::Debug, (msg, ##__VA_ARGS__))

static mozilla::LazyLogModule sPBContext("PBContext");

// Global count of canonical browsing contexts with the private attribute set
static uint32_t gNumberOfPrivateContexts = 0;

static void IncreasePrivateCount() {
  gNumberOfPrivateContexts++;
  MOZ_LOG(sPBContext, mozilla::LogLevel::Debug,
          ("%s: Private browsing context count %d -> %d", __func__,
           gNumberOfPrivateContexts - 1, gNumberOfPrivateContexts));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc_pb_count_multiple(gNumberOfPrivateContexts) != 0) {
    return;
  }

  static bool sHasSeenPrivateContext = false;
  if (fb_media_cbc_has_seen_pb(sHasSeenPrivateContext ? 1 : 0) == 0) {
    sHasSeenPrivateContext = true;
    mozilla::glean::dom_parentprocess::private_window_used.Set(true);
  }
#else
  if (gNumberOfPrivateContexts > 1) {
    return;
  }

  static bool sHasSeenPrivateContext = false;
  if (!sHasSeenPrivateContext) {
    sHasSeenPrivateContext = true;
    mozilla::glean::dom_parentprocess::private_window_used.Set(true);
  }
#endif
}

static void DecreasePrivateCount() {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_cbc_pb_count_positive(gNumberOfPrivateContexts) != 0);
  gNumberOfPrivateContexts--;

  MOZ_LOG(sPBContext, mozilla::LogLevel::Debug,
          ("%s: Private browsing context count %d -> %d", __func__,
           gNumberOfPrivateContexts + 1, gNumberOfPrivateContexts));
  if (fb_media_cbc_should_fire_pb_exit(
          gNumberOfPrivateContexts,
          mozilla::StaticPrefs::browser_privatebrowsing_autostart() ? 1 : 0) !=
      0) {
    nsCOMPtr<nsIObserverService> observerService =
        mozilla::services::GetObserverService();
    if (fb_media_cbc_has_observer_svc(observerService != nullptr ? 1 : 0) !=
        0) {
      MOZ_LOG(sPBContext, mozilla::LogLevel::Debug,
              ("%s: last-pb-context-exited fired", __func__));
      observerService->NotifyObservers(nullptr, "last-pb-context-exited",
                                       nullptr);
    }
  }
#else
  MOZ_ASSERT(gNumberOfPrivateContexts > 0);
  gNumberOfPrivateContexts--;

  MOZ_LOG(sPBContext, mozilla::LogLevel::Debug,
          ("%s: Private browsing context count %d -> %d", __func__,
           gNumberOfPrivateContexts + 1, gNumberOfPrivateContexts));
  if (!gNumberOfPrivateContexts &&
      !mozilla::StaticPrefs::browser_privatebrowsing_autostart()) {
    nsCOMPtr<nsIObserverService> observerService =
        mozilla::services::GetObserverService();
    if (observerService) {
      MOZ_LOG(sPBContext, mozilla::LogLevel::Debug,
              ("%s: last-pb-context-exited fired", __func__));
      observerService->NotifyObservers(nullptr, "last-pb-context-exited",
                                       nullptr);
    }
  }
#endif
}

namespace geckoprofiler::markers {

class BFCacheNotCachedMarker
    : public mozilla::BaseMarkerType<BFCacheNotCachedMarker> {
 public:
  static constexpr const char* Name = "BFCacheNotCached";
  static constexpr const char* Description =
      "Page not stored in the BFCache during navigation.";

  using MS = mozilla::MarkerSchema;
  static constexpr MS::PayloadField PayloadFields[] = {
      {"url", MS::InputType::CString, "URL", MS::Format::Url},
      {"blockedBy", MS::InputType::CString, "Blocked By", MS::Format::String}};

  static constexpr MS::Location Locations[] = {MS::Location::MarkerChart,
                                               MS::Location::MarkerTable};
  static constexpr const char* TableLabel =
      "{marker.data.url} blocked by {marker.data.blockedBy}";
  static constexpr const char* ChartLabel = "{marker.name}";
};

}  // namespace geckoprofiler::markers

namespace mozilla::dom {

extern mozilla::LazyLogModule gUserInteractionPRLog;

#define USER_ACTIVATION_LOG(msg, ...) \
  MOZ_LOG(gUserInteractionPRLog, LogLevel::Debug, (msg, ##__VA_ARGS__))

CanonicalBrowsingContext::CanonicalBrowsingContext(WindowContext* aParentWindow,
                                                   BrowsingContextGroup* aGroup,
                                                   uint64_t aBrowsingContextId,
                                                   uint64_t aOwnerProcessId,
                                                   uint64_t aEmbedderProcessId,
                                                   BrowsingContext::Type aType,
                                                   FieldValues&& aInit)
    : BrowsingContext(aParentWindow, aGroup, aBrowsingContextId, aType,
                      std::move(aInit)),
      mProcessId(aOwnerProcessId),
      mEmbedderProcessId(aEmbedderProcessId),
      mPermanentKey(JS::NullValue()) {
  // You are only ever allowed to create CanonicalBrowsingContexts in the
  // parent process.
  MOZ_RELEASE_ASSERT(XRE_IsParentProcess());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc_is_top(IsTop() ? 1 : 0) != 0) {
    mScopedPrefs = MakeRefPtr<ScopedPrefs>();
  }
#else
  if (IsTop()) {
    mScopedPrefs = MakeRefPtr<ScopedPrefs>();
  }
#endif

  // The initial URI in a BrowsingContext is always "about:blank".
  MOZ_ALWAYS_SUCCEEDS(
      NS_NewURI(getter_AddRefs(mCurrentRemoteURI), "about:blank"));

  mozilla::HoldJSObjects(this);
}

CanonicalBrowsingContext::~CanonicalBrowsingContext() {
  mPermanentKey.setNull();

  mozilla::DropJSObjects(this);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc_has_session_history(mSessionHistory != nullptr ? 1 : 0) !=
      0) {
    mSessionHistory->SetBrowsingContext(nullptr);
  }
#else
  if (mSessionHistory) {
    mSessionHistory->SetBrowsingContext(nullptr);
  }
#endif
}

/* static */
already_AddRefed<CanonicalBrowsingContext> CanonicalBrowsingContext::Get(
    uint64_t aId) {
  MOZ_RELEASE_ASSERT(XRE_IsParentProcess());
  return BrowsingContext::Get(aId).downcast<CanonicalBrowsingContext>();
}

/* static */
CanonicalBrowsingContext* CanonicalBrowsingContext::Cast(
    BrowsingContext* aContext) {
  MOZ_RELEASE_ASSERT(XRE_IsParentProcess());
  return static_cast<CanonicalBrowsingContext*>(aContext);
}

/* static */
const CanonicalBrowsingContext* CanonicalBrowsingContext::Cast(
    const BrowsingContext* aContext) {
  MOZ_RELEASE_ASSERT(XRE_IsParentProcess());
  return static_cast<const CanonicalBrowsingContext*>(aContext);
}

already_AddRefed<CanonicalBrowsingContext> CanonicalBrowsingContext::Cast(
    already_AddRefed<BrowsingContext> aContext) {
  MOZ_RELEASE_ASSERT(XRE_IsParentProcess());
  return aContext.downcast<CanonicalBrowsingContext>();
}

bool CanonicalBrowsingContext::IsKnownInSubTree(uint64_t aProcessId) {
  bool isKnownInTree = false;
  PreOrderWalk([&](BrowsingContext* aContext) {
#ifdef MOZ_FIREBLOOD_GECKO
    const bool owned = aContext->Canonical()->IsOwnedByProcess(aProcessId);
    if (fb_media_cbc_matches_pid(owned ? aProcessId : (aProcessId + 1),
                                 aProcessId) != 0) {
      isKnownInTree = true;
      return WalkFlag::Stop;
    }
#else
    if (aContext->Canonical()->IsOwnedByProcess(aProcessId)) {
      isKnownInTree = true;
      return WalkFlag::Stop;
    }
#endif
    return WalkFlag::Next;
  });

  return isKnownInTree;
}

ContentParent* CanonicalBrowsingContext::GetContentParent() const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc_is_parent_pid(mProcessId) != 0) {
    return nullptr;
  }

  ContentProcessManager* cpm = ContentProcessManager::GetSingleton();
  if (fb_media_cbc_has_cpm(cpm != nullptr ? 1 : 0) == 0) {
    return nullptr;
  }
  return cpm->GetContentProcessById(ContentParentId(mProcessId));
#else
  if (mProcessId == 0) {
    return nullptr;
  }

  ContentProcessManager* cpm = ContentProcessManager::GetSingleton();
  if (!cpm) {
    return nullptr;
  }
  return cpm->GetContentProcessById(ContentParentId(mProcessId));
#endif
}

void CanonicalBrowsingContext::GetCurrentRemoteType(nsACString& aRemoteType,
                                                    ErrorResult& aRv) const {
  // If we're in the parent process, dump out the void string.
  if (mProcessId == 0) {
    aRemoteType = RemoteType::NotRemote().Stringify();
    return;
  }

  ContentParent* cp = GetContentParent();
  if (!cp) {
    aRv.Throw(NS_ERROR_UNEXPECTED);
    return;
  }

  aRemoteType = cp->GetRemoteType().Stringify();
}

void CanonicalBrowsingContext::SetOwnerProcessId(uint64_t aProcessId) {
  MOZ_LOG(GetLog(), LogLevel::Debug,
          ("SetOwnerProcessId for 0x%08" PRIx64 " (0x%08" PRIx64
           " -> 0x%08" PRIx64 ")",
           Id(), mProcessId, aProcessId));

  mProcessId = aProcessId;
}

nsISecureBrowserUI* CanonicalBrowsingContext::GetSecureBrowserUI() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_top_parent_none(IsTop() ? 1 : 0)) {
#else
  if (!IsTop()) {
#endif
    return nullptr;
  }
  if (!mSecureBrowserUI) {
    mSecureBrowserUI = MakeRefPtr<nsSecureBrowserUI>(this);
  }
  return mSecureBrowserUI;
}

void CanonicalBrowsingContext::ReplacedBy(
    CanonicalBrowsingContext* aNewContext,
    const NavigationIsolationOptions& aRemotenessOptions) {
  MOZ_ASSERT(!aNewContext->mWebProgress);
  MOZ_ASSERT(!aNewContext->mSessionHistory);
  MOZ_ASSERT(IsTop() && aNewContext->IsTop());

  mIsReplaced = true;
  aNewContext->mIsReplaced = false;

  if (mStatusFilter) {
    mStatusFilter->RemoveProgressListener(mDocShellProgressBridge);
    mStatusFilter = nullptr;
  }

  mWebProgress->ContextReplaced(aNewContext);
  aNewContext->mWebProgress = std::move(mWebProgress);
  aNewContext->mScopedPrefs = mScopedPrefs;

  // Use the Transaction for the fields which need to be updated whether or not
  // the new context has been attached before.
  // SetWithoutSyncing can be used if context hasn't been attached.
  Transaction txn;
  txn.SetBrowserId(GetBrowserId());
  txn.SetIsAppTab(GetIsAppTab());
  txn.SetIsMiniWindow(GetIsMiniWindow());
  txn.SetIsCaptivePortalTab(GetIsCaptivePortalTab());
  txn.SetHasSiblings(GetHasSiblings());
  txn.SetTopLevelCreatedByWebContent(GetTopLevelCreatedByWebContent());
  txn.SetHistoryID(GetHistoryID());
  txn.SetExplicitActive(GetExplicitActive());
  txn.SetEmbedderColorSchemes(GetEmbedderColorSchemes());
  txn.SetHasRestoreData(GetHasRestoreData());
  txn.SetShouldDelayMediaFromStart(GetShouldDelayMediaFromStart());
  txn.SetForceOffline(GetForceOffline());
  txn.SetInnerSizeSpoofedForRFP(GetInnerSizeSpoofedForRFP());
  txn.SetIPAddressSpace(GetIPAddressSpace());
  txn.SetParentalControlsEnabled(GetParentalControlsEnabled());

  if (!GetLanguageOverride().IsEmpty()) {
    // Reapply language override to update the corresponding realm.
    txn.SetLanguageOverrideInternal(GetLanguageOverride());
  }
  if (!GetTimezoneOverride().IsEmpty()) {
    // Reapply timezone override to update the corresponding realm.
    txn.SetTimezoneOverride(GetTimezoneOverride());
  }

  // Propagate some settings on BrowsingContext replacement so they're not lost
  // on bfcached navigations. These are important for GeckoView (see bug
  // 1781936).
  txn.SetAllowJavascript(GetAllowJavascript());
  txn.SetForceEnableTrackingProtection(GetForceEnableTrackingProtection());
  txn.SetUserAgentOverride(GetUserAgentOverride());
  txn.SetSuspendMediaWhenInactive(GetSuspendMediaWhenInactive());
  txn.SetDisplayMode(GetDisplayMode());
  txn.SetForceDesktopViewport(GetForceDesktopViewport());
  txn.SetIsUnderHiddenEmbedderElement(GetIsUnderHiddenEmbedderElement());

  // Propagate the WatchedByDevTools state so that cross-group navigations can
  // be tracked by DevTools. Never set the flag if DevTools are not open, would
  // trigger a crash (bug 2073442).
#ifdef MOZ_FIREBLOOD_GECKO
  bool watched =
      fb_media_cbc2_is_watched_dt_copy(
          GetWatchedByDevToolsInternal() ? 1 : 0,
          ChromeUtils::IsDevToolsOpened() ? 1 : 0) != 0;
#else
  bool watched =
      GetWatchedByDevToolsInternal() && ChromeUtils::IsDevToolsOpened();
#endif
  txn.SetWatchedByDevToolsInternal(watched);

  // When using site-specific zoom, we let the frontend manage the zoom level
  // of BFCache'd contexts. Overriding those zoom levels can cause weirdness
  // like bug 1846141. We always copy to new contexts to avoid bug 1914149.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_should_copy_zoom(
          aNewContext->EverAttached() ? 1 : 0,
          StaticPrefs::browser_zoom_siteSpecific() ? 1 : 0)) {
#else
  if (!aNewContext->EverAttached() ||
      !StaticPrefs::browser_zoom_siteSpecific()) {
#endif
    txn.SetFullZoom(GetFullZoom());
    txn.SetTextZoom(GetTextZoom());
  }

  // Propagate the default load flags so that the TRR mode flags are forwarded
  // to the new browsing context. See bug 1828643.
  txn.SetDefaultLoadFlags(GetDefaultLoadFlags());

  // As this is a different BrowsingContext, set InitialSandboxFlags to the
  // current flags in the new context so that they also apply to any initial
  // about:blank documents created in it.
  txn.SetSandboxFlags(GetSandboxFlags());
  txn.SetInitialSandboxFlags(GetSandboxFlags());
  txn.SetTargetTopLevelLinkClicksToBlankInternal(
      TargetTopLevelLinkClicksToBlank());
  if (aNewContext->EverAttached()) {
    MOZ_ALWAYS_SUCCEEDS(txn.Commit(aNewContext));
  } else {
    txn.CommitWithoutSyncing(aNewContext);
  }

  aNewContext->mRestoreState = mRestoreState.forget();
  Transaction selfTxn;
  selfTxn.SetHasRestoreData(false);
  selfTxn.SetExplicitActive(ExplicitActiveStatus::Inactive);
  MOZ_ALWAYS_SUCCEEDS(selfTxn.Commit(this));

  // XXXBFCache name handling is still a bit broken in Fission in general,
  // at least in case name should be cleared.
  if (aRemotenessOptions.mTryUseBFCache) {
    MOZ_ASSERT(!aNewContext->EverAttached());
    aNewContext->mFields.SetWithoutSyncing<IDX_Name>(GetName());
    // We don't copy over HasLoadedNonInitialDocument here, we'll actually end
    // up loading a new initial document at this point, before the real load.
    // The real load will then end up setting HasLoadedNonInitialDocument to
    // true.
  }

  if (mSessionHistory) {
    mSessionHistory->SetBrowsingContext(aNewContext);
    // At this point we will be creating a new ChildSHistory in the child.
    // That means that the child's epoch will be reset, so it makes sense to
    // reset the epoch in the parent too.
    mSessionHistory->SetEpoch(0, Nothing());
    mSessionHistory.swap(aNewContext->mSessionHistory);
    RefPtr<ChildSHistory> childSHistory = ForgetChildSHistory();
    aNewContext->SetChildSHistory(childSHistory);
  }

  BackgroundSessionStorageManager::PropagateManager(Id(), aNewContext->Id());

#ifdef ANDROID
  // Transfer the app link launch type to the replacement BC (e.g., COOP swap).
  aNewContext->mAndroidAppLinkLaunchType =
      std::exchange(mAndroidAppLinkLaunchType, 0);
#endif

  // Transfer the ownership of the priority active status from the old context
  // to the new context.
  aNewContext->mPriorityActive = mPriorityActive;
  mPriorityActive = false;

  MOZ_ASSERT(aNewContext->mLoadingEntries.IsEmpty());
  mLoadingEntries.SwapElements(aNewContext->mLoadingEntries);
  MOZ_ASSERT(!aNewContext->mActiveEntry);
  mActiveEntry.swap(aNewContext->mActiveEntry);

  aNewContext->mPermanentKey = mPermanentKey;
  mPermanentKey.setNull();
}

void CanonicalBrowsingContext::UpdateSecurityState() {
  if (mSecureBrowserUI) {
    mSecureBrowserUI->RecomputeSecurityFlags();
  }
}

void CanonicalBrowsingContext::GetWindowGlobals(
    nsTArray<RefPtr<WindowGlobalParent>>& aWindows) {
  aWindows.SetCapacity(GetWindowContexts().Length());
  for (auto& window : GetWindowContexts()) {
    aWindows.AppendElement(static_cast<WindowGlobalParent*>(window.get()));
  }
}

WindowGlobalParent* CanonicalBrowsingContext::GetCurrentWindowGlobal() const {
  return static_cast<WindowGlobalParent*>(GetCurrentWindowContext());
}

WindowGlobalParent* CanonicalBrowsingContext::GetParentWindowContext() {
  return static_cast<WindowGlobalParent*>(
      BrowsingContext::GetParentWindowContext());
}

WindowGlobalParent* CanonicalBrowsingContext::GetTopWindowContext() {
  return static_cast<WindowGlobalParent*>(
      BrowsingContext::GetTopWindowContext());
}

already_AddRefed<nsIWidget>
CanonicalBrowsingContext::GetParentProcessWidgetContaining() {
  // If our document is loaded in-process, such as chrome documents, get the
  // widget directly from our outer window. Otherwise, try to get the widget
  // from the toplevel content's browser's element.
  nsCOMPtr<nsIWidget> widget;
  if (nsGlobalWindowOuter* window = nsGlobalWindowOuter::Cast(GetDOMWindow())) {
    widget = window->GetNearestWidget();
  } else if (Element* topEmbedder = Top()->GetEmbedderElement()) {
    widget = nsContentUtils::WidgetForContent(topEmbedder);
    if (!widget) {
      widget = nsContentUtils::WidgetForDocument(topEmbedder->OwnerDoc());
    }
  }

  if (widget) {
    widget = widget->GetTopLevelWidget();
  }

  return widget.forget();
}

already_AddRefed<nsIBrowserDOMWindow>
CanonicalBrowsingContext::GetBrowserDOMWindow() {
  RefPtr<CanonicalBrowsingContext> chromeTop = TopCrossChromeBoundary();
  nsGlobalWindowOuter* topWin;
#ifdef MOZ_FIREBLOOD_GECKO
  topWin = nsGlobalWindowOuter::Cast(chromeTop->GetDOMWindow());
  if (fb_media_cbc2_is_chrome_win_top(
          topWin ? 1 : 0, (topWin && topWin->IsChromeWindow()) ? 1 : 0)) {
#else
  if ((topWin = nsGlobalWindowOuter::Cast(chromeTop->GetDOMWindow())) &&
      topWin->IsChromeWindow()) {
#endif
    return do_AddRef(topWin->GetBrowserDOMWindow());
  }
  return nullptr;
}

already_AddRefed<WindowGlobalParent>
CanonicalBrowsingContext::GetEmbedderWindowGlobal() {
  if (auto* parent = GetParentWindowContext()) {
    return do_AddRef(parent);
  }
  if (mCrossGroupEmbedderWindowId) {
    return WindowGlobalParent::GetByInnerWindowId(mCrossGroupEmbedderWindowId);
  }
  return nullptr;
}

CanonicalBrowsingContext*
CanonicalBrowsingContext::GetParentCrossChromeBoundary() {
  RefPtr<WindowGlobalParent> parent = GetEmbedderWindowGlobal();
  return parent ? parent->BrowsingContext() : nullptr;
}

CanonicalBrowsingContext* CanonicalBrowsingContext::TopCrossChromeBoundary() {
  CanonicalBrowsingContext* bc = this;
  while (auto* parent = bc->GetParentCrossChromeBoundary()) {
    bc = parent;
  }
  return bc;
}

Nullable<WindowProxyHolder> CanonicalBrowsingContext::GetTopChromeWindow() {
  RefPtr<CanonicalBrowsingContext> bc = TopCrossChromeBoundary();
  if (bc->IsChrome()) {
    return WindowProxyHolder(bc.forget());
  }
  return nullptr;
}

nsISHistory* CanonicalBrowsingContext::GetSessionHistory() {
  if (!IsTop()) {
    return Cast(Top())->GetSessionHistory();
  }

  // Check GetChildSessionHistory() to make sure that this BrowsingContext has
  // session history enabled.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_get_sh_create(mSessionHistory ? 1 : 0,
                                     GetChildSessionHistory() ? 1 : 0)) {
#else
  if (!mSessionHistory && GetChildSessionHistory()) {
#endif
    mSessionHistory = MakeRefPtr<nsSHistory>(this);
  }

  return mSessionHistory;
}

SessionHistoryEntry* CanonicalBrowsingContext::GetActiveSessionHistoryEntry() {
  return mActiveEntry;
}

void CanonicalBrowsingContext::SetActiveSessionHistoryEntryFromBFCache(
    SessionHistoryEntry* aEntry) {
  mActiveEntry = aEntry;
}

bool CanonicalBrowsingContext::HasHistoryEntry(SessionHistoryEntry* aEntry) {
  // XXX Should we check also loading entries?
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_cbc_has_history_entry(aEntry ? 1 : 0,
                                        mActiveEntry == aEntry ? 1 : 0) != 0;
#else
  return aEntry && mActiveEntry == aEntry;
#endif
}

void CanonicalBrowsingContext::SwapHistoryEntries(
    SessionHistoryEntry* aOldEntry, SessionHistoryEntry* aNewEntry) {
  // XXX Should we check also loading entries?
  if (mActiveEntry != aOldEntry) {
    return;
  }

  MOZ_LOG(gSHLog, LogLevel::Verbose,
          ("Swapping History Entries: mActiveEntry=%p, aNewEntry=%p. ",
           mActiveEntry.get(), aNewEntry));
  if (!aNewEntry) {
    mActiveEntry = nullptr;
    return;
  }

  mActiveEntry = aNewEntry;
}

void CanonicalBrowsingContext::AddLoadingSessionHistoryEntry(
    uint64_t aLoadId, SessionHistoryEntry* aEntry) {
  (void)SetHistoryID(aEntry->DocshellID());
  mLoadingEntries.AppendElement(
      LoadingSessionHistoryEntry{aLoadId, aEntry, aEntry == mActiveEntry});
}

already_AddRefed<SessionHistoryEntry> CanonicalBrowsingContext::GetChildSHEntry(
    SessionHistoryEntry** aParentEntry) {
  nsISHistory* shistory = GetSessionHistory();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_get_child_sh_skip(shistory ? 1 : 0,
                                         GetParent() ? 1 : 0)) {
#else
  if (!shistory || !GetParent()) {
#endif
    return nullptr;
  }

  RefPtr<SessionHistoryEntry> parentSHE =
      GetParent()->Canonical()->GetActiveSessionHistoryEntry();
  if (!parentSHE) {
    return nullptr;
  }

  int32_t index = -1;
  for (BrowsingContext* sibling : GetParent()->Children()) {
    ++index;
    if (sibling == this) {
      break;
    }
  }

  RefPtr<SessionHistoryEntry> entry;
  parentSHE->GetChildAt(index, getter_AddRefs(entry));
  parentSHE.forget(aParentEntry);
  return entry.forget();
}

// Whether the in-progress history load or reload of aParentEntry
// may restore its frames from session history.
static bool MayRestoreSubframes(SessionHistoryEntry* aParentEntry) {
  uint32_t loadType = aParentEntry->Info().LoadType();

  bool dynamicallyAddedChild = false;
  aParentEntry->HasDynamicallyAddedChild(&dynamicallyAddedChild);

  // XXX For history traversal, RemoveDynEntries will have cleared dynamic
  // entries and dynamicallyAddedChild will be false once we get here.
  // The order enforced by AddChild should avoid confusion between dynamic and
  // static children anyway.
  // Checking dynamicallyAddedChild might not be needed anymore.
  MOZ_ASSERT_IF(
      loadType != LOAD_REFRESH && !(loadType & nsIDocShell::LOAD_CMD_RELOAD),
      !dynamicallyAddedChild);

  // Never restore subframes for shift-reload or refresh.
  // Also don't reload the child frame from history if the parent frame has
  // expired from cache.
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_cbc2_may_restore_subframes(
             IsForceReloadType(loadType) ? 1 : 0,
             loadType == LOAD_REFRESH ? 1 : 0, dynamicallyAddedChild ? 1 : 0,
             loadType == LOAD_RELOAD_NORMAL ? 1 : 0,
             aParentEntry->SharedInfo()->mExpired ? 1 : 0,
             StaticPrefs::docshell_shistory_restoreSubframesOnReload() ? 1
                                                                       : 0) !=
         0;
#else
  return !IsForceReloadType(loadType) && loadType != LOAD_REFRESH &&
         !dynamicallyAddedChild &&
         (loadType != LOAD_RELOAD_NORMAL ||
          (!aParentEntry->SharedInfo()->mExpired &&
           StaticPrefs::docshell_shistory_restoreSubframesOnReload()));
#endif
}

void CanonicalBrowsingContext::InitHasPlannedNavigationForWebDriver(
    nsIURI* aCreationURI) {
  nsCOMPtr<nsIURI> uri = aCreationURI;
  bool checkForRecursion = true;

  // A parser-created frame whose parent is being loaded from session history
  // loads its own entry rather than its original src, see
  // nsDocShell::MaybeHandleSubframeHistory.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_init_wd_subframe(GetParent() ? 1 : 0,
                                        CreatedDynamically() ? 1 : 0)) {
#else
  if (GetParent() && !CreatedDynamically()) {
#endif
    RefPtr<SessionHistoryEntry> parentSHE;
    RefPtr<SessionHistoryEntry> entry =
        GetChildSHEntry(getter_AddRefs(parentSHE));
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc2_is_init_wd_restore_match(
            entry ? 1 : 0, parentSHE->Info().LoadType(),
            static_cast<uint32_t>(nsIDocShell::LOAD_CMD_HISTORY |
                                  nsIDocShell::LOAD_CMD_RELOAD),
            (entry && MayRestoreSubframes(parentSHE)) ? 1 : 0)) {
#else
    if (entry &&
        (parentSHE->Info().LoadType() &
         (nsIDocShell::LOAD_CMD_HISTORY | nsIDocShell::LOAD_CMD_RELOAD)) &&
        MayRestoreSubframes(parentSHE)) {
#endif
      uri = entry->Info().GetURI();
      checkForRecursion = false;
    }
  }

  // WebDriver BiDi doesn't count loading about:blank into a new context as a
  // navigation.
  if (!uri || NS_IsAboutBlankAllowQueryAndFragment(uri)) {
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  mHasPlannedNavigationForWebDriver =
      fb_media_cbc2_is_init_wd_planned(
          checkForRecursion ? 1 : 0,
          (checkForRecursion &&
           net::DocumentLoadListener::IsRecursiveFrameLoad(
               uri, GetParentWindowContext()))
              ? 1
              : 0) != 0;
#else
  mHasPlannedNavigationForWebDriver =
      !checkForRecursion || !net::DocumentLoadListener::IsRecursiveFrameLoad(
                                uri, GetParentWindowContext());
#endif
}

void CanonicalBrowsingContext::AdoptChildSHEntry(
    Maybe<LoadingSessionHistoryInfo>& aLoadingInfo) {
  RefPtr<SessionHistoryEntry> parentSHE;
  RefPtr<SessionHistoryEntry> entry =
      GetChildSHEntry(getter_AddRefs(parentSHE));
  if (!entry) {
    return;
  }

  // Adopt the entry's docshell ID so later navigations can still
  // match this BC back to it.
  (void)SetHistoryID(entry->DocshellID());

  uint32_t loadType = parentSHE->Info().LoadType();

  MOZ_ASSERT(!IsForceReloadType(loadType),
             "Should've purged entry in PrepareReloadEntry");
  if (!MayRestoreSubframes(parentSHE)) {
    parentSHE->RemoveChild(entry);
    return;
  }

  entry->SetLoadType(loadType);
  aLoadingInfo.emplace(entry);
  mLoadingEntries.AppendElement(LoadingSessionHistoryEntry{
      aLoadingInfo.value().mLoadId, entry.get(), entry == mActiveEntry});
}

UniquePtr<LoadingSessionHistoryInfo>
CanonicalBrowsingContext::CreateLoadingSessionHistoryEntryForLoad(
    nsDocShellLoadState* aLoadState, SessionHistoryEntry* existingEntry,
    nsIChannel* aChannel) {
  RefPtr<SessionHistoryEntry> entry;
  const LoadingSessionHistoryInfo* existingLoadingInfo =
      aLoadState->GetLoadingSessionHistoryInfo();
  MOZ_ASSERT_IF(!existingLoadingInfo, !existingEntry);
  if (existingLoadingInfo) {
    if (existingEntry) {
      entry = existingEntry;
    } else {
      MOZ_ASSERT(!existingLoadingInfo->mLoadIsFromSessionHistory);

      SessionHistoryEntry::LoadingEntry* loadingEntry =
          SessionHistoryEntry::GetByLoadId(existingLoadingInfo->mLoadId);
      MOZ_LOG(gSHLog, LogLevel::Verbose,
              ("SHEntry::GetByLoadId(%" PRIu64 ") -> %p",
               existingLoadingInfo->mLoadId, entry.get()));
      if (!loadingEntry) {
        return nullptr;
      }
      entry = loadingEntry->mEntry;
    }

    // If the entry was updated, update also the LoadingSessionHistoryInfo.
    auto lshi =
        std::make_unique<LoadingSessionHistoryInfo>(entry, existingLoadingInfo);
    aLoadState->SetLoadingSessionHistoryInfo(std::move(lshi));
    existingLoadingInfo = aLoadState->GetLoadingSessionHistoryInfo();
    (void)SetHistoryEntryCount(entry->BCHistoryLength());
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_media_cbc2_is_create_lshi_refresh_reuse(
                 aLoadState->LoadType() == LOAD_REFRESH ? 1 : 0,
                 ShouldAddEntryForRefresh(aLoadState->URI(),
                                          aLoadState->PostDataStream())
                     ? 1
                     : 0,
                 mActiveEntry ? 1 : 0)) {
#else
  } else if (aLoadState->LoadType() == LOAD_REFRESH &&
             !ShouldAddEntryForRefresh(aLoadState->URI(),
                                       aLoadState->PostDataStream()) &&
             mActiveEntry) {
#endif
    entry = mActiveEntry;
  } else {
    entry = MakeRefPtr<SessionHistoryEntry>(aLoadState, aChannel);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc2_is_create_lshi_subframe(
            IsTop() ? 1 : 0, mActiveEntry ? 1 : 0,
            mLoadingEntries.IsEmpty() ? 1 : 0)) {
#else
    if (!IsTop() && (mActiveEntry || !mLoadingEntries.IsEmpty())) {
#endif
      entry->SetIsSubFrame(true);
    }
    entry->SetDocshellID(GetHistoryID());
    entry->SetIsDynamicallyAdded(CreatedDynamically());
    entry->SetForInitialLoad(true);
  }
  MOZ_DIAGNOSTIC_ASSERT(entry);

  if (aLoadState->GetNavigationType() == NavigationType::Replace) {
    MaybeReuseNavigationKeyFromActiveEntry(entry);
  }

  UniquePtr<LoadingSessionHistoryInfo> loadingInfo;
  if (existingLoadingInfo) {
    loadingInfo =
        std::make_unique<LoadingSessionHistoryInfo>(*existingLoadingInfo);
  } else {
    loadingInfo = std::make_unique<LoadingSessionHistoryInfo>(entry);
    mLoadingEntries.AppendElement(LoadingSessionHistoryEntry{
        loadingInfo->mLoadId, entry, entry == mActiveEntry});
  }

  // When adding a new entry we need to make sure that the navigation object
  // gets it's entries list initialized to the contiguous entries ending in the
  // new entry.
  if (Navigation::IsAPIEnabled()) {
    bool sessionHistoryLoad =
        existingLoadingInfo && existingLoadingInfo->mLoadIsFromSessionHistory;

    MOZ_LOG_FMT(gNavigationAPILog, LogLevel::Debug,
                "Determining navigation type from loadType={}",
                aLoadState->LoadType());
    Maybe<NavigationType> navigationType =
        NavigationUtils::NavigationTypeFromLoadType(aLoadState->LoadType());
    if (!navigationType) {
      MOZ_LOG_FMT(gNavigationAPILog, LogLevel::Debug,
                  "Failed to determine navigation type");
      return loadingInfo;
    }

    WindowGlobalParent* previousWindowGlobal = GetCurrentWindowGlobal();
    loadingInfo->mPreviousEntry =
        PreviousSessionHistoryInfo::CreateValidatedPreviousEntry(
            entry, mActiveEntry, navigationType,
            previousWindowGlobal ? previousWindowGlobal->DocumentPrincipal()
                                 : nullptr);

    MOZ_LOG_FMT(
        gNavigationAPILog, LogLevel::Verbose, "Previous entry was {}.",
        fmt::ptr(loadingInfo->mPreviousEntry
                     .map([](auto& aValue) {
                       return aValue.mSameOriginSessionHistoryInfo.ptrOr(
                           nullptr);
                     })
                     .ptrOr(nullptr)));

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc2_is_create_lshi_set_trig(
            existingLoadingInfo ? 1 : 0,
            (existingLoadingInfo &&
             existingLoadingInfo->mTriggeringNavigationType)
                ? 1
                : 0)) {
#else
    if (!existingLoadingInfo ||
        !existingLoadingInfo->mTriggeringNavigationType) {
#endif
      loadingInfo->mTriggeringNavigationType = navigationType;
    }

    MOZ_LOG_FMT(gNavigationAPILog, LogLevel::Verbose,
                "Triggering navigation type was {}.", *navigationType);

    GetContiguousEntriesForLoad(*loadingInfo, entry);

    if (MOZ_LOG_TEST(gNavigationAPILog, LogLevel::Debug)) {
      int32_t index = 0;
      MOZ_LOG_FMT(gNavigationAPILog, LogLevel::Debug,
                  "Preparing contiguous for {} ({}load))",
                  entry->Info().GetURI()->GetSpecOrDefault(),
                  sessionHistoryLoad ? "history " : "");
      for (const auto& entry : loadingInfo->mContiguousEntries) {
        MOZ_LOG_FMT(gNavigationAPILog, LogLevel::Debug,
                    "{}+- {} SHI {} {}\n   URL = {}",
                    (mActiveEntry && entry == mActiveEntry->Info()) ? ">" : " ",
                    index++, entry.NavigationKey().ToString().get(),
                    entry.NavigationId().ToString().get(),
                    entry.GetURI()->GetSpecOrDefault());
      }
    }

    [[maybe_unused]] auto pred = [&](auto& entry) {
      return entry.NavigationKey() == loadingInfo->mInfo.NavigationKey();
    };
    if (StaticPrefs::dom_navigation_api_strict_enabled()) {
      // https://bugzil.la/1989045
      MOZ_DIAGNOSTIC_ASSERT(
          std::any_of(loadingInfo->mContiguousEntries.begin(),
                      loadingInfo->mContiguousEntries.end(), pred),
          "The target entry now needs to be a part of the contiguous list of "
          "entries.");
    } else {
      MOZ_ASSERT(
          std::any_of(loadingInfo->mContiguousEntries.begin(),
                      loadingInfo->mContiguousEntries.end(), pred),
          "The target entry now needs to be a part of the contiguous list of "
          "entries.");
    }
  }

  MOZ_ASSERT(SessionHistoryEntry::GetByLoadId(loadingInfo->mLoadId)->mEntry ==
             entry);

  return loadingInfo;
}

UniquePtr<LoadingSessionHistoryInfo>
CanonicalBrowsingContext::ReplaceLoadingSessionHistoryEntryForLoad(
    LoadingSessionHistoryInfo* aInfo, nsIChannel* aNewChannel) {
  MOZ_ASSERT(aInfo);
  MOZ_ASSERT(aNewChannel);

  SessionHistoryInfo newInfo =
      SessionHistoryInfo(aNewChannel, aInfo->mInfo.LoadType(),
                         aInfo->mInfo.GetPartitionedPrincipalToInherit(),
                         aInfo->mInfo.GetPolicyContainer());

  for (size_t i = 0; i < mLoadingEntries.Length(); ++i) {
    if (mLoadingEntries[i].mLoadId == aInfo->mLoadId) {
      RefPtr<SessionHistoryEntry> loadingEntry = mLoadingEntries[i].mEntry;
      loadingEntry->ReplaceInfo(&newInfo);

      if (!IsTop()) {
        loadingEntry->SetIsSubFrame(aInfo->mInfo.IsSubFrame());
      }
      loadingEntry->SetDocshellID(GetHistoryID());
      loadingEntry->SetIsDynamicallyAdded(CreatedDynamically());

#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_media_cbc2_is_replace_lshi_reuse_key(
              aInfo->mTriggeringNavigationType ? 1 : 0,
              (aInfo->mTriggeringNavigationType &&
               *aInfo->mTriggeringNavigationType == NavigationType::Replace)
                  ? 1
                  : 0)) {
#else
      if (aInfo->mTriggeringNavigationType &&
          *aInfo->mTriggeringNavigationType == NavigationType::Replace) {
#endif
        MaybeReuseNavigationKeyFromActiveEntry(loadingEntry);
      }

      auto result =
          std::make_unique<LoadingSessionHistoryInfo>(loadingEntry, aInfo);
      if (Navigation::IsAPIEnabled()) {
        MOZ_LOG_FMT(gNavigationAPILog, LogLevel::Debug,
                    "CanonicalBrowsingContext::"
                    "ReplaceLoadingSessionHistoryEntryForLoad: "
                    "Recreating the contiguous entries list after redirected "
                    "navigation "
                    "to {}.",
                    ToMaybeRef(result->mInfo.GetURI())
                        .map(std::mem_fn(&nsIURI::GetSpecOrDefault))
                        .valueOr("(null URI)."_ns));
        WindowGlobalParent* previousWindowGlobal = GetCurrentWindowGlobal();
        result->mPreviousEntry =
            PreviousSessionHistoryInfo::CreateValidatedPreviousEntry(
                loadingEntry, mActiveEntry,
                NavigationUtils::NavigationTypeFromLoadType(
                    result->mInfo.LoadType()),
                previousWindowGlobal ? previousWindowGlobal->DocumentPrincipal()
                                     : nullptr);
        GetContiguousEntriesForLoad(*result, loadingEntry);
      }
      return result;
    }
  }
  return nullptr;
}

UniquePtr<LoadingSessionHistoryInfo>
CanonicalBrowsingContext::RetargetLoadingSessionHistoryEntry(
    CanonicalBrowsingContext* aSource, const LoadingSessionHistoryInfo& aInfo,
    nsIChannel* aChannel) {
  MOZ_ASSERT(aSource);
  MOZ_ASSERT(aSource != this);
  MOZ_ASSERT(aChannel);
  MOZ_ASSERT(!mActiveEntry);

  Maybe<LoadingSessionHistoryEntry> sourceEntry;
  for (size_t i = 0; i < aSource->mLoadingEntries.Length(); ++i) {
    if (aSource->mLoadingEntries[i].mLoadId == aInfo.mLoadId) {
      sourceEntry.emplace(std::move(aSource->mLoadingEntries[i]));
      aSource->mLoadingEntries.RemoveElementAt(i);
      break;
    }
  }
  SessionHistoryEntry::RemoveLoadId(aInfo.mLoadId);

  SessionHistoryInfo newInfo(aChannel, aInfo.mInfo.LoadType(),
                             aInfo.mInfo.GetPartitionedPrincipalToInherit(),
                             aInfo.mInfo.GetPolicyContainer());

  // A refresh can reuse the active entry of aSource, whose data belongs to the
  // document left behind: only carry over what was given to this load.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_retarget_carry_over(
          sourceEntry ? 1 : 0,
          (sourceEntry && sourceEntry->mWasActiveEntry) ? 1 : 0)) {
#else
  if (sourceEntry && !sourceEntry->mWasActiveEntry) {
#endif
    nsCOMPtr<nsIInputStream> postData = aInfo.mInfo.GetPostData();
    newInfo.SetPostData(postData);
    newInfo.SetNavigationAPIState(aInfo.mInfo.GetNavigationAPIState());
  }

  nsCOMPtr<nsIHttpChannel> httpChannel = do_QueryInterface(aChannel);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_retarget_no_save_layout(
          httpChannel ? 1 : 0,
          (httpChannel && nsDocShell::ShouldDiscardLayoutState(httpChannel))
              ? 1
              : 0)) {
#else
  if (httpChannel && nsDocShell::ShouldDiscardLayoutState(httpChannel)) {
#endif
    newInfo.SetSaveLayoutStateFlag(false);
  }

  auto entry = MakeRefPtr<SessionHistoryEntry>(&newInfo);
  entry->SetDocshellID(GetHistoryID());
  entry->SetIsDynamicallyAdded(CreatedDynamically());
  entry->SetForInitialLoad(true);

  auto result = std::make_unique<LoadingSessionHistoryInfo>(entry);
  mLoadingEntries.AppendElement(
      LoadingSessionHistoryEntry{result->mLoadId, entry});

  // The load replaces the initial about:blank of the new tab.
  if (aInfo.mTriggeringNavigationType) {
    result->mPreviousEntry = Some(PreviousSessionHistoryInfo{});
    result->mTriggeringNavigationType = Some(NavigationType::Replace);
    if (Navigation::IsAPIEnabled()) {
      GetContiguousEntriesForLoad(*result, entry);
    }
  }
  return result;
}

void CanonicalBrowsingContext::GetContiguousEntriesForLoad(
    LoadingSessionHistoryInfo& aLoadingInfo,
    const RefPtr<SessionHistoryEntry>& aEntry) {
  MOZ_DIAGNOSTIC_ASSERT(Navigation::IsAPIEnabled());
  nsCOMPtr<nsIURI> uri =
      mActiveEntry ? mActiveEntry->GetURIOrInheritedForAboutBlankOrSrcdoc()
                   : nullptr;
  nsCOMPtr<nsIURI> targetURI = aEntry->GetURIOrInheritedForAboutBlankOrSrcdoc();
  bool sameOrigin =
      NS_SUCCEEDED(nsContentUtils::GetSecurityManager()->CheckSameOriginURI(
          targetURI, uri, false, false));

  MOZ_DIAGNOSTIC_ASSERT(aLoadingInfo.mTriggeringNavigationType);
  NavigationType navigationType =
      aLoadingInfo.mTriggeringNavigationType.valueOr(NavigationType::Push);
  bool found = false;
  bool replaced = false;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_contig_enter(sameOrigin ? 1 : 0,
                                    aEntry->ForInitialLoad() ? 1 : 0)) {
#else
  if (sameOrigin || !aEntry->ForInitialLoad()) {
#endif
    RefPtr<SessionHistoryEntry> entry =
        !aEntry->ForInitialLoad() ? aEntry : mActiveEntry;

    while (!found) {
      nsSHistory::WalkContiguousEntriesInOrder(
          entry, [activeEntry = entry, targetEntry = aEntry,
                  entries = &aLoadingInfo.mContiguousEntries, navigationType,
                  &found, &replaced](auto* aEntry) {
            nsCOMPtr<SessionHistoryEntry> entry = do_QueryObject(aEntry);
            found = found || targetEntry->GetID() == entry->GetID();
            MOZ_ASSERT(entry);
            if (navigationType == NavigationType::Replace &&
                entry->GetID() == activeEntry->GetID()) {
              // https://html.spec.whatwg.org/#finalize-a-cross-document-navigation
              // In the case of a replace navigation, the target entry takes
              // the place of the active entry and all following entries are
              // kept.
              entries->AppendElement(targetEntry->Info());
              replaced = true;
              return true;
            }

            entries->AppendElement(entry->Info());

            // In the case of a push navigation, we end up keeping the
            // current active entry but drop all following entries.
            return !(navigationType == NavigationType::Push &&
                     entry->GetID() == activeEntry->GetID());
          });

#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_media_cbc2_is_contig_break(
              found ? 1 : 0, mActiveEntry ? 1 : 0,
              (mActiveEntry && entry->GetID() == mActiveEntry->GetID()) ? 1 : 0,
              sameOrigin ? 1 : 0)) {
#else
      if (found || !mActiveEntry || entry->GetID() == mActiveEntry->GetID() ||
          !sameOrigin) {
#endif
        break;
      }

      entry = mActiveEntry;
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_contig_append_tail(replaced ? 1 : 0,
                                          aEntry->ForInitialLoad() ? 1 : 0,
                                          found ? 1 : 0)) {
#else
  if (!replaced && (aEntry->ForInitialLoad() || !found)) {
#endif
    aLoadingInfo.mContiguousEntries.AppendElement(aEntry->Info());
  }
}

void CanonicalBrowsingContext::MaybeReuseNavigationKeyFromActiveEntry(
    SessionHistoryEntry* aEntry) {
  MOZ_ASSERT(aEntry);

  // https://html.spec.whatwg.org/#finalize-a-cross-document-navigation
  // 9. If entryToReplace is null, then: ...
  //    Otherwise: ...
  //      4. If historyEntry's document state's origin is same origin with
  //         entryToReplace's document state's origin, then set
  //         historyEntry's navigation API key to entryToReplace's
  //         navigation API key.
  if (!mActiveEntry) {
    return;
  }

  nsCOMPtr<nsIURI> uri = mActiveEntry->GetURIOrInheritedForAboutBlankOrSrcdoc();
  nsCOMPtr<nsIURI> targetURI = aEntry->GetURIOrInheritedForAboutBlankOrSrcdoc();
  bool sameOrigin =
      NS_SUCCEEDED(nsContentUtils::GetSecurityManager()->CheckSameOriginURI(
          targetURI, uri, false, false));
  if (!sameOrigin) {
    return;
  }

  aEntry->SetNavigationKey(mActiveEntry->Info().NavigationKey());
}

using PrintPromise = CanonicalBrowsingContext::PrintPromise;
// Clients must call StaticCloneForPrintingCreated or
// NoStaticCloneForPrintingWillBeCreated before the underlying promise can
// resolve.
class PrintListenerAdapter final : public nsIWebProgressListener {
 public:
  explicit PrintListenerAdapter(PrintPromise::Private* aPromise)
      : mPromise(aPromise) {}

  NS_DECL_ISUPPORTS

  // NS_DECL_NSIWEBPROGRESSLISTENER
  NS_IMETHOD OnStateChange(nsIWebProgress* /*aWebProgress*/,
                           nsIRequest* /*aRequest*/, uint32_t aStateFlags,
                           nsresult /*aStatus*/) override {
    MOZ_ASSERT(NS_IsMainThread());
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc2_is_print_state_done(
            aStateFlags,
            static_cast<uint32_t>(nsIWebProgressListener::STATE_STOP),
            static_cast<uint32_t>(nsIWebProgressListener::STATE_IS_DOCUMENT),
            mPromise ? 1 : 0)) {
#else
    if (aStateFlags & nsIWebProgressListener::STATE_STOP &&
        aStateFlags & nsIWebProgressListener::STATE_IS_DOCUMENT && mPromise) {
#endif
      mPrintJobFinished = true;
      if (mHaveSetBrowsingContext) {
        mPromise->Resolve(mClonedStaticBrowsingContext, __func__);
        mPromise = nullptr;
      }
    }
    return NS_OK;
  }
  NS_IMETHOD OnStatusChange(nsIWebProgress* /*aWebProgress*/,
                            nsIRequest* /*aRequest*/, nsresult aStatus,
                            const char16_t* /*aMessage*/) override {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc2_is_print_status_reject(aStatus == NS_OK ? 1 : 0,
                                             mPromise ? 1 : 0)) {
#else
    if (aStatus != NS_OK && mPromise) {
#endif
      mPromise->Reject(aStatus, __func__);
      mPromise = nullptr;
    }
    return NS_OK;
  }
  NS_IMETHOD OnProgressChange(nsIWebProgress* /*aWebProgress*/,
                              nsIRequest* /*aRequest*/,
                              int32_t /*aCurSelfProgress*/,
                              int32_t /*aMaxSelfProgress*/,
                              int32_t /*aCurTotalProgress*/,
                              int32_t /*aMaxTotalProgress*/) override {
    return NS_OK;
  }
  NS_IMETHOD OnLocationChange(nsIWebProgress* /*aWebProgress*/,
                              nsIRequest* /*aRequest*/, nsIURI* /*aLocation*/,
                              uint32_t /*aFlags*/) override {
    return NS_OK;
  }
  NS_IMETHOD OnSecurityChange(nsIWebProgress* /*aWebProgress*/,
                              nsIRequest* /*aRequest*/,
                              uint32_t /*aState*/) override {
    return NS_OK;
  }
  NS_IMETHOD OnContentBlockingEvent(nsIWebProgress* /*aWebProgress*/,
                                    nsIRequest* /*aRequest*/,
                                    uint32_t /*aEvent*/) override {
    return NS_OK;
  }

  void StaticCloneForPrintingCreated(
      MaybeDiscardedBrowsingContext&& aClonedStaticBrowsingContext) {
    MOZ_ASSERT(NS_IsMainThread());
    mClonedStaticBrowsingContext = std::move(aClonedStaticBrowsingContext);
    mHaveSetBrowsingContext = true;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc2_is_print_static_resolve(mPrintJobFinished ? 1 : 0,
                                              mPromise ? 1 : 0)) {
#else
    if (mPrintJobFinished && mPromise) {
#endif
      mPromise->Resolve(mClonedStaticBrowsingContext, __func__);
      mPromise = nullptr;
    }
  }

  void NoStaticCloneForPrintingWillBeCreated() {
    StaticCloneForPrintingCreated(nullptr);
  }

 private:
  ~PrintListenerAdapter() = default;

  RefPtr<PrintPromise::Private> mPromise;
  MaybeDiscardedBrowsingContext mClonedStaticBrowsingContext = nullptr;
  bool mHaveSetBrowsingContext = false;
  bool mPrintJobFinished = false;
};

NS_IMPL_ISUPPORTS(PrintListenerAdapter, nsIWebProgressListener)

already_AddRefed<Promise> CanonicalBrowsingContext::PrintJS(
    nsIPrintSettings* aPrintSettings, ErrorResult& aRv) {
  RefPtr<Promise> promise = Promise::Create(GetIncumbentGlobal(), aRv);
  if (NS_WARN_IF(aRv.Failed())) {
    return promise.forget();
  }

  Print(aPrintSettings)
      ->Then(
          GetCurrentSerialEventTarget(), __func__,
          [promise](MaybeDiscardedBrowsingContext) {
            promise->MaybeResolveWithUndefined();
          },
          [promise](nsresult aResult) { promise->MaybeReject(aResult); });
  return promise.forget();
}

RefPtr<PrintPromise> CanonicalBrowsingContext::Print(
    nsIPrintSettings* aPrintSettings) {
  bool needContentAnalysis = false;
  nsCOMPtr<nsIContentAnalysis> contentAnalysis =
      mozilla::components::nsIContentAnalysis::Service();
  (void)NS_WARN_IF(!contentAnalysis);
  if (contentAnalysis) {
    nsresult rv = contentAnalysis->GetIsActive(&needContentAnalysis);
    (void)NS_WARN_IF(NS_FAILED(rv));
  }
  if (needContentAnalysis) {
    auto done = MakeRefPtr<PrintPromise::Private>(__func__);
    contentanalysis::ContentAnalysis::PrintToPDFToDetermineIfPrintAllowed(
        this, aPrintSettings)
        ->Then(
            GetCurrentSerialEventTarget(), __func__,
            [done, aPrintSettings = RefPtr{aPrintSettings},
             self = RefPtr{this}](
                contentanalysis::ContentAnalysis::PrintAllowedResult aResponse)
                MOZ_CAN_RUN_SCRIPT_BOUNDARY_LAMBDA mutable {
                  if (aResponse.mAllowed) {
                    self->PrintWithNoContentAnalysis(
                            aPrintSettings, false,
                            aResponse.mCachedStaticDocumentBrowsingContext)
                        ->ChainTo(done.forget(), __func__);
                  } else {
                    // Since we are not doing the second print in this case,
                    // release the clone that is no longer needed.
                    self->ReleaseClonedPrint(
                        aResponse.mCachedStaticDocumentBrowsingContext);
                    done->Reject(NS_ERROR_CONTENT_BLOCKED, __func__);
                  }
                },
            [done, self = RefPtr{this}](
                contentanalysis::ContentAnalysis::PrintAllowedError
                    aErrorResponse) MOZ_CAN_RUN_SCRIPT_BOUNDARY_LAMBDA {
              // Since we are not doing the second print in this case, release
              // the clone that is no longer needed.
              self->ReleaseClonedPrint(
                  aErrorResponse.mCachedStaticDocumentBrowsingContext);
              done->Reject(aErrorResponse.mError, __func__);
            });
    return done;
  }
  return PrintWithNoContentAnalysis(aPrintSettings, false, nullptr);
}

void CanonicalBrowsingContext::ReleaseClonedPrint(
    const MaybeDiscardedBrowsingContext& aClonedStaticBrowsingContext) {
  auto* browserParent = GetBrowserParent();
  if (NS_WARN_IF(!browserParent)) {
    return;
  }
  (void)browserParent->SendDestroyPrintClone(aClonedStaticBrowsingContext);
}

RefPtr<PrintPromise> CanonicalBrowsingContext::PrintWithNoContentAnalysis(
    nsIPrintSettings* aPrintSettings, bool aForceStaticDocument,
    const MaybeDiscardedBrowsingContext& aCachedStaticDocument) {
  auto promise = MakeRefPtr<PrintPromise::Private>(__func__);
  auto listener = MakeRefPtr<PrintListenerAdapter>(promise);
  if (IsInProcess()) {
    RefPtr<nsGlobalWindowOuter> outerWindow =
        nsGlobalWindowOuter::Cast(GetDOMWindow());
    if (NS_WARN_IF(!outerWindow)) {
      promise->Reject(NS_ERROR_FAILURE, __func__);
      return promise;
    }

    ErrorResult rv;
    listener->NoStaticCloneForPrintingWillBeCreated();
    outerWindow->Print(aPrintSettings,
                       /* aRemotePrintJob = */ nullptr, listener,
                       /* aDocShellToCloneInto = */ nullptr,
                       nsGlobalWindowOuter::IsPreview::No,
                       nsGlobalWindowOuter::IsForWindowDotPrint::No,
                       /* aPrintPreviewCallback = */ nullptr,
                       /* aCachedBrowsingContext = */ nullptr, rv);
    if (rv.Failed()) {
      promise->Reject(rv.StealNSResult(), __func__);
    }
    return promise;
  }

  auto* browserParent = GetBrowserParent();
  if (NS_WARN_IF(!browserParent)) {
    promise->Reject(NS_ERROR_FAILURE, __func__);
    return promise;
  }

  nsCOMPtr<nsIPrintSettingsService> printSettingsSvc =
      do_GetService("@mozilla.org/gfx/printsettings-service;1");
  if (NS_WARN_IF(!printSettingsSvc)) {
    promise->Reject(NS_ERROR_FAILURE, __func__);
    return promise;
  }

  nsresult rv;
  nsCOMPtr<nsIPrintSettings> printSettings = aPrintSettings;
  if (!printSettings) {
    rv =
        printSettingsSvc->CreateNewPrintSettings(getter_AddRefs(printSettings));
    if (NS_WARN_IF(NS_FAILED(rv))) {
      promise->Reject(rv, __func__);
      return promise;
    }
  }

  embedding::PrintData printData;
  rv = printSettingsSvc->SerializeToPrintData(printSettings, &printData);
  if (NS_WARN_IF(NS_FAILED(rv))) {
    promise->Reject(rv, __func__);
    return promise;
  }

  auto remotePrintJob = MakeRefPtr<layout::RemotePrintJobParent>(printSettings);
  printData.remotePrintJob() =
      browserParent->Manager()->SendPRemotePrintJobConstructor(remotePrintJob);
  if (NS_WARN_IF(!printData.remotePrintJob())) {
    promise->Reject(NS_ERROR_FAILURE, __func__);
    return promise;
  }

  remotePrintJob->RegisterListener(listener);

  if (!aCachedStaticDocument.IsNullOrDiscarded()) {
    // There is no cloned static browsing context that
    // SendPrintClonedPage() will return, so indicate this
    // so listener can resolve its promise.
    listener->NoStaticCloneForPrintingWillBeCreated();
    if (NS_WARN_IF(!browserParent->SendPrintClonedPage(
            this, printData, aCachedStaticDocument))) {
      promise->Reject(NS_ERROR_FAILURE, __func__);
    }
  } else {
    RefPtr<PBrowserParent::PrintPromise> printPromise =
        browserParent->SendPrint(this, printData, aForceStaticDocument);
    printPromise->Then(
        GetMainThreadSerialEventTarget(), __func__,
        [listener](MaybeDiscardedBrowsingContext cachedStaticDocument) {
          // promise will get resolved by the listener
          listener->StaticCloneForPrintingCreated(
              std::move(cachedStaticDocument));
        },
        [promise](ResponseRejectReason /*reason*/) {
          NS_WARNING("SendPrint() failed");
          promise->Reject(NS_ERROR_FAILURE, __func__);
        });
  }
  return promise.forget();
}

void CanonicalBrowsingContext::CallOnTopDescendants(
    const FunctionRef<CallState(CanonicalBrowsingContext*)>& aCallback,
    TopDescendantKind aKind) {
  // Calling with All on something other than a chrome root is unlikely to be
  // what you want, so lacking a use-case for it, we assert against it for now.
  MOZ_ASSERT_IF(aKind == TopDescendantKind::All,
                IsChrome() && !GetParentCrossChromeBoundary());
  // Similarly, calling with {NonNested,All} on a non-top bc is unlikely to be
  // what you want.
  MOZ_ASSERT_IF(aKind != TopDescendantKind::ChildrenOnly, IsTop());

  if (!IsInProcess()) {
    // We rely on top levels having to be embedded in the parent process, so
    // we can only have top level descendants if embedded here...
    return;
  }

  const auto* ourTop = Top();

  AutoTArray<RefPtr<BrowsingContextGroup>, 32> groups;
  BrowsingContextGroup::GetAllGroups(groups);
  for (auto& browsingContextGroup : groups) {
    for (auto& topLevel : browsingContextGroup->Toplevels()) {
      if (topLevel == ourTop) {
        // A nested toplevel can't be a descendant of our same toplevel.
        continue;
      }

      // Walk up the CanonicalBrowsingContext tree, looking for a match.
      const bool topLevelIsRelevant = [&] {
        auto* current = topLevel->Canonical();
        while (auto* parent = current->GetParentCrossChromeBoundary()) {
          if (parent == this) {
            return true;
          }
          // If we've reached aKind's stop condition, break out early.
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_media_cbc2_is_top_desc_stop(
                  aKind == TopDescendantKind::ChildrenOnly ? 1 : 0,
                  aKind == TopDescendantKind::NonNested ? 1 : 0,
                  parent->IsTop() ? 1 : 0)) {
#else
          if (aKind == TopDescendantKind::ChildrenOnly ||
              (aKind == TopDescendantKind::NonNested && parent->IsTop())) {
#endif
            return false;
          }
          current = parent;
        }
        return false;
      }();

      if (!topLevelIsRelevant) {
        continue;
      }

      if (aCallback(topLevel->Canonical()) == CallState::Stop) {
        return;
      }
    }
  }
}

void CanonicalBrowsingContext::SessionHistoryCommit(
    uint64_t aLoadId, const nsID& aChangeID, uint32_t aLoadType,
    bool aCloneEntryChildren, bool aChannelExpired, uint32_t aCacheKey) {
  MOZ_LOG(gSHLog, LogLevel::Verbose,
          ("CanonicalBrowsingContext::SessionHistoryCommit %p %" PRIu64, this,
           aLoadId));
  MOZ_ASSERT(aLoadId != UINT64_MAX,
             "Must not send special about:blank loadinfo to parent.");
  for (size_t i = 0; i < mLoadingEntries.Length(); ++i) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc2_is_sh_commit_id_match(mLoadingEntries[i].mLoadId,
                                            aLoadId)) {
#else
    if (mLoadingEntries[i].mLoadId == aLoadId) {
#endif
      nsSHistory* shistory = static_cast<nsSHistory*>(GetSessionHistory());
      if (!shistory) {
        SessionHistoryEntry::RemoveLoadId(aLoadId);
        mLoadingEntries.RemoveElementAt(i);
        return;
      }

      RefPtr<SessionHistoryEntry> newActiveEntry = mLoadingEntries[i].mEntry;

      uint64_t innerWindowId = 0;
      WindowGlobalParent* wgp = GetCurrentWindowGlobal();
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_media_cbc2_is_sh_commit_inner_match(
              wgp ? 1 : 0,
              (wgp && newActiveEntry->SharedInfo()->InnerWindowId() ==
                          wgp->InnerWindowId())
                  ? 1
                  : 0,
              (wgp && wgp->DocumentHistoryLoadId() == aLoadId) ? 1 : 0)) {
#else
      if (wgp && (newActiveEntry->SharedInfo()->InnerWindowId() ==
                      wgp->InnerWindowId() ||
                  wgp->DocumentHistoryLoadId() == aLoadId)) {
#endif
        innerWindowId = wgp->InnerWindowId();
      }
      newActiveEntry->SharedInfo()->SetInnerWindowId(innerWindowId);

      if (aCacheKey != 0) {
        newActiveEntry->SetCacheKey(aCacheKey);
      }

      if (aChannelExpired) {
        newActiveEntry->SharedInfo()->mExpired = true;
      }

      bool loadFromSessionHistory = !newActiveEntry->ForInitialLoad();
      newActiveEntry->SetForInitialLoad(false);
      SessionHistoryEntry::RemoveLoadId(aLoadId);
      mLoadingEntries.RemoveElementAt(i);

      int32_t indexOfHistoryLoad = -1;
      if (loadFromSessionHistory) {
        RefPtr<SessionHistoryEntry> root =
            nsSHistory::GetRootSHEntry(newActiveEntry);
        indexOfHistoryLoad = shistory->GetIndexOfEntry(root);
        if (indexOfHistoryLoad < 0) {
          // Entry has been removed from the session history.
          return;
        }
      }

      CallerWillNotifyHistoryIndexAndLengthChanges caller(shistory);

      // If there is a name in the new entry, clear the name of all contiguous
      // entries. This is for https://html.spec.whatwg.org/#history-traversal
      // Step 4.4.2.
      nsAutoString nameOfNewEntry;
      newActiveEntry->GetName(nameOfNewEntry);
      if (!nameOfNewEntry.IsEmpty()) {
        nsSHistory::WalkContiguousEntries(newActiveEntry,
                                          [](SessionHistoryEntry* aEntry) {
                                            aEntry->SetName(EmptyString());
                                          });
      }

      MOZ_LOG(gSHLog, LogLevel::Verbose,
              ("SessionHistoryCommit called with mActiveEntry=%p, "
               "newActiveEntry=%p, ",
               mActiveEntry.get(), newActiveEntry.get()));

      bool addEntry = ShouldUpdateSessionHistory(aLoadType);
      if (IsTop()) {
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_media_cbc2_is_sh_commit_clear_dyn(
                mActiveEntry ? 1 : 0,
                (mActiveEntry && mActiveEntry->GetFrameLoader()) ? 1 : 0)) {
#else
        if (mActiveEntry && !mActiveEntry->GetFrameLoader()) {
#endif
          bool sharesDocument = true;
          mActiveEntry->SharesDocumentWith(newActiveEntry, &sharesDocument);
          if (!sharesDocument) {
            // If the old page won't be in the bfcache,
            // clear the dynamic entries.
            RemoveDynEntriesFromActiveSessionHistoryEntry();
          }
        }

        if (LOAD_TYPE_HAS_FLAGS(aLoadType,
                                nsIWebNavigation::LOAD_FLAGS_REPLACE_HISTORY)) {
          // Replace the current entry with the new entry.
          int32_t index = shistory->GetTargetIndexForHistoryOperation();

          // If we're trying to replace an inexistant shistory entry then we
          // should append instead.
#ifdef MOZ_FIREBLOOD_GECKO
          addEntry = fb_media_cbc2_is_sh_commit_add_neg(index) != 0;
#else
          addEntry = index < 0;
#endif
          MOZ_LOG_FMT(gSHLog, LogLevel::Verbose,
                      "IsTop: Replacing history with addEntry={}", addEntry);

          if (!addEntry) {
            shistory->ReplaceEntry(index, newActiveEntry);
          }
          mActiveEntry = newActiveEntry;
#ifdef MOZ_FIREBLOOD_GECKO
        } else if (fb_media_cbc2_is_sh_commit_refresh_skip(
                       LOAD_TYPE_HAS_FLAGS(
                           aLoadType, nsIWebNavigation::LOAD_FLAGS_IS_REFRESH)
                           ? 1
                           : 0,
                       ShouldAddEntryForRefresh(newActiveEntry) ? 1 : 0,
                       mActiveEntry ? 1 : 0)) {
#else
        } else if (LOAD_TYPE_HAS_FLAGS(
                       aLoadType, nsIWebNavigation::LOAD_FLAGS_IS_REFRESH) &&
                   !ShouldAddEntryForRefresh(newActiveEntry) && mActiveEntry) {
#endif
          MOZ_LOG_FMT(gSHLog, LogLevel::Verbose,
                      "IsTop: Refresh without adding entry");
          addEntry = false;
          shistory->ForEachReplicatedEntryOf(
              mActiveEntry, [&](SessionHistoryEntry* aCopy) {
                aCopy->ReplaceWith(*newActiveEntry);
              });
        } else if (!loadFromSessionHistory && mActiveEntry) {
          MOZ_LOG_FMT(gSHLog, LogLevel::Verbose, "IsTop: Adding new entry");
          mActiveEntry = newActiveEntry;
        } else if (!mActiveEntry) {
          MOZ_LOG_FMT(gSHLog, LogLevel::Verbose,
                      "IsTop: No active entry, adding new entry");
          mActiveEntry = newActiveEntry;
        } else {
          MOZ_LOG_FMT(gSHLog, LogLevel::Verbose,
                      "IsTop: Loading from session history");
          mActiveEntry = newActiveEntry;
        }

        if (loadFromSessionHistory) {
          // XXX Synchronize browsing context tree and session history tree?
          shistory->InternalSetRequestedIndex(indexOfHistoryLoad);
          shistory->UpdateIndex();

          if (IsTop()) {
            mActiveEntry->SetWireframe(Nothing());
          }
        } else if (addEntry) {
          shistory->AddEntry(mActiveEntry);
          shistory->InternalSetRequestedIndex(-1);
        }
      } else {
        // FIXME The old implementations adds it to the parent's mLSHE if there
        //       is one, need to figure out if that makes sense here (peterv
        //       doesn't think it would).
        if (loadFromSessionHistory) {
          if (mActiveEntry) {
            // mActiveEntry is null if we're loading iframes from session
            // history while also parent page is loading from session history.
            // In that case there isn't anything to sync.
            mActiveEntry->SyncTreesForSubframeNavigation(newActiveEntry, Top(),
                                                         this);
          }
          MOZ_LOG_FMT(gSHLog, LogLevel::Verbose,
                      "NotTop: Loading from session history");
          mActiveEntry = newActiveEntry;
          shistory->InternalSetRequestedIndex(indexOfHistoryLoad);
          // FIXME UpdateIndex() here may update index too early (but even the
          //       old implementation seems to have similar issues).
          shistory->UpdateIndex();
        } else if (addEntry) {
          if (mActiveEntry) {
            if (LOAD_TYPE_HAS_FLAGS(
                    aLoadType, nsIWebNavigation::LOAD_FLAGS_REPLACE_HISTORY) ||
                (LOAD_TYPE_HAS_FLAGS(aLoadType,
                                     nsIWebNavigation::LOAD_FLAGS_IS_REFRESH) &&
                 !ShouldAddEntryForRefresh(newActiveEntry))) {
              shistory->ForEachReplicatedEntryOf(
                  mActiveEntry, [&](SessionHistoryEntry* aCopy) {
                    aCopy->ReplaceWith(*newActiveEntry);
                  });
              MOZ_LOG_FMT(gSHLog, LogLevel::Verbose,
                          "NotTop: replace current active entry");
            } else {
              // AddNestedSHEntry does update the index of the session
              // history!
              MOZ_LOG_FMT(gSHLog, LogLevel::Verbose,
                          "NotTop: Adding entry with an active entry");
              shistory->AddNestedSHEntry(mActiveEntry, newActiveEntry, Top(),
                                         aCloneEntryChildren);
              mActiveEntry = newActiveEntry;
            }
          } else {
            SessionHistoryEntry* parentEntry = GetParent()->mActiveEntry;
            // XXX What should happen if parent doesn't have mActiveEntry?
            //     Or can that even happen ever?
            if (parentEntry) {
              MOZ_LOG_FMT(gSHLog, LogLevel::Verbose,
                          "NotTop: Adding entry without an active entry");
              mActiveEntry = newActiveEntry;
              // FIXME Using IsInProcess for aUseRemoteSubframes isn't quite
              //       right, but aUseRemoteSubframes should be going away.
              parentEntry->AddChild(
                  mActiveEntry,
#ifdef MOZ_FIREBLOOD_GECKO
                  fb_media_cbc2_is_sh_commit_child_off(
                      CreatedDynamically() ? 1 : 0,
                      CreatedDynamically() ? 0 : GetParent()->IndexOf(this)),
#else
                  CreatedDynamically() ? -1 : GetParent()->IndexOf(this),
#endif
                  IsInProcess());
            }
          }
          shistory->InternalSetRequestedIndex(-1);
        }
      }

      ResetSHEntryHasUserInteractionCache();

      HistoryCommitIndexAndLength(aChangeID, caller);

      shistory->LogHistory();

      return;
    }
    // XXX Should the loading entries before [i] be removed?
  }
  // FIXME Should we throw an error if we don't find an entry for
  // aSessionHistoryEntryId?
}

already_AddRefed<nsDocShellLoadState> CanonicalBrowsingContext::CreateLoadInfo(
    SessionHistoryEntry* aEntry, NavigationType aNavigationType) {
  const SessionHistoryInfo& info = aEntry->Info();
  RefPtr loadState = MakeRefPtr<nsDocShellLoadState>(info.GetURI());
  info.FillLoadInfo(*loadState);
  auto loadingInfo = std::make_unique<LoadingSessionHistoryInfo>(aEntry);
  loadingInfo->mTriggeringNavigationType = Some(aNavigationType);
  mLoadingEntries.AppendElement(LoadingSessionHistoryEntry{
      loadingInfo->mLoadId, aEntry, aEntry == mActiveEntry});
  loadState->SetLoadingSessionHistoryInfo(std::move(loadingInfo));

  return loadState.forget();
}

void CanonicalBrowsingContext::NotifyOnHistoryReload(
    uint32_t aReloadFlags, bool& aCanReload,
    Maybe<NotNull<RefPtr<nsDocShellLoadState>>>& aLoadState) {
  MOZ_DIAGNOSTIC_ASSERT(!aLoadState);

  aCanReload = true;
  nsISHistory* shistory = GetSessionHistory();
  NS_ENSURE_TRUE_VOID(shistory);

  shistory->NotifyOnHistoryReload(&aCanReload);
  if (!aCanReload) {
    return;
  }

  bool reloadActiveEntry = false;
  if (mActiveEntry) {
    shistory->PrepareReloadEntry(mActiveEntry, aReloadFlags);
    aLoadState.emplace(WrapMovingNotNull(
        RefPtr{CreateLoadInfo(mActiveEntry, NavigationType::Reload)}));
    reloadActiveEntry = true;
  } else if (!mLoadingEntries.IsEmpty()) {
    RefPtr<SessionHistoryEntry> loadingEntry =
        mLoadingEntries.LastElement().mEntry;
    shistory->PrepareReloadEntry(loadingEntry, aReloadFlags);
    aLoadState.emplace(WrapMovingNotNull(
        RefPtr{CreateLoadInfo(loadingEntry, NavigationType::Reload)}));
    reloadActiveEntry = false;
  }

  if (aLoadState) {
    // Use 0 as the offset, since aLoadState will be be used for reload.
    aLoadState.ref()->SetLoadIsFromSessionHistory(0, reloadActiveEntry);
  }
  // If we don't have an active entry and we don't have a loading entry then
  // the nsDocShell will create a load state based on its document.
}

// Returns aPrincipal if it is a content principal, its precursor if it is a
// null principal, and nullptr otherwise.
static already_AddRefed<nsIPrincipal> GetPrincipalOrPrecursor(
    nsIPrincipal* aPrincipal) {
  if (aPrincipal->GetIsContentPrincipal()) {
    return do_AddRef(aPrincipal);
  }
  if (aPrincipal->GetIsNullPrincipal()) {
    return aPrincipal->GetPrecursorPrincipal();
  }
  return nullptr;
}

// Whether reloading aInfo would reproduce the origin of the document in aWgp.
// about:blank, about:srcdoc and data: entries get their origin from the entry
// when reloaded: the first two inherit the stored principal, data: takes it as
// the precursor of its null principal.
static bool ReloadWouldInheritDocumentPrincipal(
    WindowGlobalParent* aWgp, const SessionHistoryInfo* aInfo) {
  nsIURI* uri = aInfo->GetURI();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_reload_inherit_skip(
          NS_IsAboutBlankOrSrcdoc(uri) ? 1 : 0,
          uri->SchemeIs("data") ? 1 : 0)) {
#else
  if (!NS_IsAboutBlankOrSrcdoc(uri) && !uri->SchemeIs("data")) {
#endif
    return true;
  }

  nsIPrincipal* inherited = aInfo->GetPrincipalToInherit();
  if (!inherited) {
    inherited = aInfo->GetTriggeringPrincipal();
  }
  if (!inherited) {
    return false;
  }

  nsCOMPtr<nsIPrincipal> entryPrincipal = GetPrincipalOrPrecursor(inherited);
  nsCOMPtr<nsIPrincipal> documentPrincipal =
      GetPrincipalOrPrecursor(aWgp->DocumentPrincipal());
  if (!entryPrincipal) {
    return !documentPrincipal;
  }
  return entryPrincipal->Equals(documentPrincipal);
}

bool CanonicalBrowsingContext::CreateSharedState(
    SessionHistoryInfo* aInfo, const NewSessionHistorySharedState& aNewState,
    bool* aWasCreated) {
  if (aWasCreated) {
    *aWasCreated = false;
  }
  WindowGlobalParent* wgp = GetCurrentWindowGlobal();
  if (!wgp) {
    return false;
  }

  // The request must name the entry's own state.
  if (SHEntrySharedParentState::Lookup(aNewState.mId)) {
#ifdef MOZ_FIREBLOOD_GECKO
    return fb_media_cbc2_is_shared_state_id_eq(aInfo->SharedId(),
                                               aNewState.mId) != 0;
#else
    return aInfo->SharedId() == aNewState.mId;
#endif
  }

  // The state gets the document's own principals, so it lets content do
  // nothing the document couldn't. Only the id comes from content, and it must
  // be one this process minted.
  if (!nsContentUtils::IsProcessSpecificIdFrom(
          aNewState.mId, wgp->GetContentParent()->ChildID())) {
    return false;
  }

  RefPtr<SHEntrySharedParentState> sharedState = new SHEntrySharedParentState(
      wgp->DocumentPrincipal(), wgp->DocumentPrincipal(),
      wgp->DocumentPartitionedPrincipal(), aNewState.mPolicyContainer,
      aNewState.mContentType);
  sharedState->ChangeId(aNewState.mId);
  sharedState->SetInnerWindowId(wgp->InnerWindowId());
  aInfo->SetSharedState(sharedState);
  if (aWasCreated) {
    *aWasCreated = true;
  }
  return true;
}

bool CanonicalBrowsingContext::ValidateSessionHistoryInfo(
    SessionHistoryInfo* aInfo) {
  WindowGlobalParent* wgp = GetCurrentWindowGlobal();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_val_sh_wgp_bad(
          wgp ? 1 : 0, (wgp && wgp->DocumentPrincipal()) ? 1 : 0)) {
#else
  if (!wgp || !wgp->DocumentPrincipal()) {
#endif
    return false;
  }

  // Content can only name shared state bound to its own document. Anything else
  // belongs to some other document, possibly in another tab, or is the fresh
  // state the deserializer gave an id the parent didn't know.
  SHEntrySharedParentState* sharedState =
      SHEntrySharedParentState::Lookup(aInfo->SharedId());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_val_sh_state_bad(
          sharedState ? 1 : 0,
          (sharedState && sharedState->InnerWindowId() == wgp->InnerWindowId())
              ? 1
              : 0)) {
#else
  if (!sharedState || sharedState->InnerWindowId() != wgp->InnerWindowId()) {
#endif
    return false;
  }
  // If aInfo is bound to a session history, it must be ours.
  if (sharedState->mSHistory) {
    const nsCOMPtr<nsISHistory> boundHistory =
        do_QueryReferent(sharedState->mSHistory);
    if (boundHistory != GetSessionHistory()) {
      return false;
    }
  }

  // Content may only store a URI its own process could have loaded, e.g. no
  // file: URI from a web content process. Entries whose URI inherits a
  // principal (about:blank, about:srcdoc, data:) are kept from inheriting
  // another origin's by InheritDocumentPrincipalIfNeeded.
  ContentParent* contentParent = wgp->GetContentParent();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_val_sh_uri_bad(
          aInfo->GetURI() ? 1 : 0, contentParent ? 1 : 0,
          (aInfo->GetURI() && contentParent &&
           ContentTriggeredURILoadIsAllowed(aInfo->GetURI(),
                                            contentParent->GetRemoteType()))
              ? 1
              : 0)) {
#else
  if (!aInfo->GetURI() || !contentParent ||
      !ContentTriggeredURILoadIsAllowed(aInfo->GetURI(),
                                        contentParent->GetRemoteType())) {
#endif
    return false;
  }

  // For a network origin require that its site was loaded in this process.
  // A sandboxed document's own site could be held only at the precursor level,
  // so accept down to that level, which also admits the document's own
  // same-site navigations. Opaque and non-network URIs are covered above.
  // Use the innermost URI so a nested URI such as view-source: is checked by
  // the origin it wraps, not the outer scheme.
  nsCOMPtr<nsIURI> innermostURI = NS_GetInnermostURI(aInfo->GetURI());
  if (innermostURI && net::SchemeIsHttpOrHttps(innermostURI)) {
    nsCOMPtr<nsIPrincipal> uriPrincipal = BasePrincipal::CreateContentPrincipal(
        innermostURI, wgp->DocumentPrincipal()->OriginAttributesRef());
    if (!uriPrincipal ||
        !contentParent->LoadedOrigins()->Has(
            uriPrincipal, LoadedOriginSet::Level::PrecursorOnly,
            OriginAttributes::STRIP_ALL)) {
      return false;
    }
  }

  // srcdoc content is only ever loaded into a subframe, under an about:srcdoc
  // URI.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_val_sh_srcdoc_bad(
          aInfo->GetSrcdocData().isSome() ? 1 : 0,
          NS_IsAboutSrcdoc(aInfo->GetURI()) ? 1 : 0, IsTopContent() ? 1 : 0)) {
#else
  if (aInfo->GetSrcdocData().isSome() &&
      (!NS_IsAboutSrcdoc(aInfo->GetURI()) || IsTopContent())) {
#endif
    return false;
  }

  return true;
}

void CanonicalBrowsingContext::InheritDocumentPrincipalIfNeeded() {
  WindowGlobalParent* wgp = GetCurrentWindowGlobal();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_inherit_doc_skip(wgp ? 1 : 0, mActiveEntry ? 1 : 0)) {
#else
  if (!wgp || !mActiveEntry) {
#endif
    return;
  }

  SHEntrySharedParentState* sharedState = mActiveEntry->SharedInfo();
  if (sharedState->InnerWindowId() != wgp->InnerWindowId() ||
      ReloadWouldInheritDocumentPrincipal(wgp, &mActiveEntry->Info())) {
    return;
  }
  // We only get here when content gave an entry created by a non-inheriting
  // load a URI that inherits, which document.open() does when called from a
  // same-origin about:srcdoc or about:blank frame: the document takes the
  // caller's URI, but its origin is unchanged. Loading the entry again would
  // inherit what that load stored, its principal to inherit (a link click
  // stores the linking document's, possibly another site's) or else its
  // triggering principal (system for the URL bar), rather than the document's
  // origin, which is what the spec's document state stores for this. The
  // principals come from the parent's WindowGlobalParent, and the state is
  // bound to this document, so this only ever gives the document its own
  // origin. Its other entries share the state, but either don't inherit or are
  // this document too.
  sharedState->mPrincipalToInherit = wgp->DocumentPrincipal();
  sharedState->mPartitionedPrincipalToInherit =
      wgp->DocumentPartitionedPrincipal();
}

void CanonicalBrowsingContext::MaybeRebindActiveEntry(
    WindowGlobalParent* aPrevious, WindowGlobalParent* aCurrent) {
  const uint64_t loadId = aCurrent->DocumentHistoryLoadId();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_rebind_skip(
          mActiveEntry ? 1 : 0, loadId, aPrevious->DocumentHistoryLoadId(),
          (mActiveEntry && mActiveEntry->SharedInfo()->InnerWindowId() ==
                               aPrevious->InnerWindowId())
              ? 1
              : 0,
          aPrevious->DocumentPrincipal()->Equals(aCurrent->DocumentPrincipal())
              ? 1
              : 0)) {
#else
  if (!mActiveEntry || loadId == 0 ||
      loadId != aPrevious->DocumentHistoryLoadId() ||
      mActiveEntry->SharedInfo()->InnerWindowId() !=
          aPrevious->InnerWindowId() ||
      !aPrevious->DocumentPrincipal()->Equals(aCurrent->DocumentPrincipal())) {
#endif
    return;
  }
  mActiveEntry->SharedInfo()->SetInnerWindowId(aCurrent->InnerWindowId());
}

void CanonicalBrowsingContext::SetActiveSessionHistoryEntry(
    const Maybe<nsPoint>& aPreviousScrollPos, SessionHistoryInfo* aInfo,
    uint32_t aLoadType, uint32_t aUpdatedCacheKey, const nsID& aChangeID,
    bool aKeepSharedState) {
  nsISHistory* shistory = GetSessionHistory();
  if (!shistory) {
    return;
  }
  CallerWillNotifyHistoryIndexAndLengthChanges caller(shistory);

  RefPtr<SessionHistoryEntry> oldActiveEntry = mActiveEntry;
  if (aPreviousScrollPos.isSome() && oldActiveEntry) {
    oldActiveEntry->SetScrollPosition(aPreviousScrollPos.ref().x,
                                      aPreviousScrollPos.ref().y);
  }
  mActiveEntry = MakeRefPtr<SessionHistoryEntry>(aInfo);
  mActiveEntry->SetDocshellID(GetHistoryID());
  // Entries of the same document share its state. The old entry can belong to
  // another document, e.g. one a javascript: URL replaced, whose state must not
  // replace the one aInfo was validated with.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_set_active_adopt(
          oldActiveEntry ? 1 : 0, aKeepSharedState ? 1 : 0,
          (oldActiveEntry && oldActiveEntry->SharedInfo()->InnerWindowId() ==
                                 mActiveEntry->SharedInfo()->InnerWindowId())
              ? 1
              : 0)) {
#else
  if (oldActiveEntry && !aKeepSharedState &&
      oldActiveEntry->SharedInfo()->InnerWindowId() ==
          mActiveEntry->SharedInfo()->InnerWindowId()) {
#endif
    mActiveEntry->AdoptBFCacheEntry(oldActiveEntry);
  }
  if (aUpdatedCacheKey != 0) {
    mActiveEntry->SharedInfo()->mCacheKey = aUpdatedCacheKey;
  }

  if (IsTop()) {
    Maybe<int32_t> previousEntryIndex, loadedEntryIndex;
    shistory->AddToRootSessionHistory(true, oldActiveEntry, this, mActiveEntry,
                                      aLoadType, &previousEntryIndex,
                                      &loadedEntryIndex);
  } else {
    if (oldActiveEntry) {
      shistory->AddNestedSHEntry(oldActiveEntry, mActiveEntry, Top(), true);
#ifdef MOZ_FIREBLOOD_GECKO
    } else if (fb_media_cbc2_is_set_active_parent_pair(
                   GetParent() ? 1 : 0,
                   (GetParent() && GetParent()->mActiveEntry) ? 1 : 0)) {
#else
    } else if (GetParent() && GetParent()->mActiveEntry) {
#endif
      GetParent()->mActiveEntry->AddChild(
          mActiveEntry, CreatedDynamically() ? -1 : GetParent()->IndexOf(this),
          UseRemoteSubframes());
    }
  }

  MOZ_LOG(gSHLog, LogLevel::Verbose,
          ("SetActiveSessionHistoryEntry called with oldActiveEntry=%p, "
           "mActiveEntry=%p. ",
           oldActiveEntry.get(), mActiveEntry.get()));

  ResetSHEntryHasUserInteractionCache();

  shistory->InternalSetRequestedIndex(-1);

  // FIXME Need to do the equivalent of EvictDocumentViewersOrReplaceEntry.
  HistoryCommitIndexAndLength(aChangeID, caller);

  static_cast<nsSHistory*>(shistory)->LogHistory();
}

void CanonicalBrowsingContext::ReplaceActiveSessionHistoryEntry(
    SessionHistoryInfo* aInfo) {
  if (!mActiveEntry) {
    return;
  }

  // aInfo comes from the entry stored in the current document's docshell, whose
  // interaction state does not get updated. So we instead propagate state from
  // the previous canonical entry. See bug 1917369.
  const bool hasUserInteraction = mActiveEntry->GetHasUserInteraction();
  mActiveEntry->ReplaceInfo(aInfo);
  mActiveEntry->SetHasUserInteraction(hasUserInteraction);
  // Notify children of the update
  nsSHistory* shistory = static_cast<nsSHistory*>(GetSessionHistory());
  if (shistory) {
    shistory->NotifyOnHistoryReplaceEntry();
    shistory->NotifyOnEntryUpdated(mActiveEntry);
  }

  ResetSHEntryHasUserInteractionCache();

  if (IsTop()) {
    mActiveEntry->SetWireframe(Nothing());
  }

  MOZ_LOG(gSHLog, LogLevel::Verbose,
          ("Replacing active session history entry"));
  // FIXME Need to do the equivalent of EvictDocumentViewersOrReplaceEntry.
}

void CanonicalBrowsingContext::RemoveDynEntriesFromActiveSessionHistoryEntry() {
  nsISHistory* shistory = GetSessionHistory();
  // In theory shistory can be null here if the method is called right after
  // CanonicalBrowsingContext::ReplacedBy call.
  NS_ENSURE_TRUE_VOID(shistory);
  RefPtr<SessionHistoryEntry> root = nsSHistory::GetRootSHEntry(mActiveEntry);
  shistory->RemoveDynEntries(shistory->GetIndexOfEntry(root), mActiveEntry);
}

void CanonicalBrowsingContext::RemoveFromSessionHistory(const nsID& aChangeID) {
  nsSHistory* shistory = static_cast<nsSHistory*>(GetSessionHistory());
  if (shistory) {
    CallerWillNotifyHistoryIndexAndLengthChanges caller(shistory);
    RefPtr<SessionHistoryEntry> root = nsSHistory::GetRootSHEntry(mActiveEntry);
    bool didRemove;
    AutoTArray<nsID, 16> ids({GetHistoryID()});
    shistory->RemoveEntries(ids, shistory->GetIndexOfEntry(root), &didRemove);
    if (didRemove) {
      RefPtr<BrowsingContext> rootBC = shistory->GetBrowsingContext();
      if (rootBC) {
        if (!rootBC->IsInProcess()) {
          if (ContentParent* cp = rootBC->Canonical()->GetContentParent()) {
            (void)cp->SendDispatchLocationChangeEvent(rootBC);
          }
        } else if (rootBC->GetDocShell()) {
          rootBC->GetDocShell()->DispatchLocationChangeEvent();
        }
      }
    }
    HistoryCommitIndexAndLength(aChangeID, caller);
  }
}

// https://html.spec.whatwg.org/#apply-the-history-step
// This might not seem to be #apply-the-history-step, but it is in fact exactly
// what it is.
Maybe<int32_t> CanonicalBrowsingContext::HistoryGo(
    int32_t aOffset, uint64_t aHistoryEpoch, bool aRequireUserInteraction,
    bool aUserActivation, bool aCheckForCancelation,
    Maybe<ContentParentId> aContentId,
    std::function<void(nsresult)>&& aResolver) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_hist_go_bad_req(aRequireUserInteraction ? 1 : 0,
                                       aOffset)) {
#else
  if (aRequireUserInteraction && aOffset != -1 && aOffset != 1) {
#endif
    NS_ERROR(
        "aRequireUserInteraction may only be used with an offset of -1 or 1");
    return Nothing();
  }

  nsSHistory* shistory = static_cast<nsSHistory*>(GetSessionHistory());
  if (!shistory) {
    return Nothing();
  }

  CheckedInt<int32_t> index = shistory->GetTargetIndexForHistoryOperation();
  MOZ_LOG(gSHLog, LogLevel::Debug,
          ("HistoryGo(%d->%d) epoch %" PRIu64 "/id %" PRIu64, aOffset,
           (index + aOffset).value(), aHistoryEpoch,
           (uint64_t)(aContentId.isSome() ? aContentId.value() : 0)));

  while (true) {
    index += aOffset;
    if (!index.isValid()) {
      MOZ_LOG(gSHLog, LogLevel::Debug, ("Invalid index"));
      return Nothing();
    }

    // Check for user interaction if desired, except for the first and last
    // history entries. We compare with >= to account for the case where
    // aOffset >= length.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc2_is_hist_go_break(
            StaticPrefs::browser_navigation_requireUserInteraction() ? 1 : 0,
            aRequireUserInteraction ? 1 : 0, index.value(),
            shistory->Length())) {
#else
    if (!StaticPrefs::browser_navigation_requireUserInteraction() ||
        !aRequireUserInteraction || index.value() >= shistory->Length() - 1 ||
        index.value() <= 0) {
#endif
      break;
    }
    if (shistory->HasUserInteractionAtIndex(index.value())) {
      break;
    }
  }

  // Implement aborting additional history navigations from within the same
  // event spin of the content process.

  uint64_t epoch;
  bool sameEpoch = false;
  Maybe<ContentParentId> id;
  shistory->GetEpoch(epoch, id);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_hist_go_same_epoch(aContentId == id ? 1 : 0, epoch,
                                          aHistoryEpoch)) {
#else
  if (aContentId == id && epoch >= aHistoryEpoch) {
#endif
    sameEpoch = true;
    MOZ_LOG(gSHLog, LogLevel::Debug, ("Same epoch/id"));
  }
  // Don't update the epoch until we know if the target index is valid

  // GoToIndex checks that index is >= 0 and < length.
  nsTArray<nsSHistory::LoadEntryResult> loadResults;
  const int32_t oldRequestedIndex = shistory->GetRequestedIndex();

  nsresult rv = shistory->GotoIndex(this, index.value(), loadResults, sameEpoch,
                                    aOffset == 0, aUserActivation);
  if (NS_FAILED(rv)) {
    MOZ_LOG(gSHLog, LogLevel::Debug,
            ("Dropping HistoryGo - bad index or same epoch (not in same doc)"));
    return Nothing();
  }

  for (auto& loadResult : loadResults) {
    if (nsresult result =
            loadResult.mBrowsingContext->EnsureSourceSandboxAllowsNavigation(
                loadResult.mLoadState);
        NS_FAILED(result)) {
      aResolver(result);
      MOZ_LOG(gSHLog, LogLevel::Debug,
              ("Dropping HistoryGo - sandbox check failed"));
      shistory->InternalSetRequestedIndex(oldRequestedIndex);
      return Nothing();
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_hist_go_set_epoch(epoch, aHistoryEpoch,
                                         aContentId == id ? 1 : 0)) {
#else
  if (epoch < aHistoryEpoch || aContentId != id) {
#endif
    MOZ_LOG(gSHLog, LogLevel::Debug, ("Set epoch"));
    shistory->SetEpoch(aHistoryEpoch, aContentId);
  }
  int32_t requestedIndex = shistory->GetRequestedIndex();
  RefPtr traversable = Top();
  nsSHistory::LoadURIs(loadResults, aCheckForCancelation, aResolver,
                       traversable);
  return Some(requestedIndex);
}

// https://html.spec.whatwg.org/#performing-a-navigation-api-traversal
// Sub-steps for step 12
void CanonicalBrowsingContext::NavigationTraverse(
    const nsID& aKey, uint64_t aHistoryEpoch, bool aUserActivation,
    bool aCheckForCancelation, Maybe<ContentParentId> aContentId,
    std::function<void(nsresult)>&& aResolver) {
  MOZ_LOG_FMT(gNavigationAPILog, LogLevel::Debug, "Traverse navigation to {}",
              aKey.ToString().get());
  nsSHistory* shistory = static_cast<nsSHistory*>(GetSessionHistory());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_nav_trav_skip(shistory ? 1 : 0, mActiveEntry ? 1 : 0)) {
#else
  if (!shistory || !mActiveEntry) {
#endif
    return aResolver(NS_ERROR_DOM_INVALID_STATE_ERR);
  }
  RefPtr<SessionHistoryEntry> targetEntry;
  // 12.1 Let navigableSHEs be the result of getting session history entries
  //      given navigable.
  nsSHistory::WalkClosestContiguousEntriesFrom(
      mActiveEntry, [&targetEntry, aKey](auto* aEntry) {
        auto* entry = static_cast<SessionHistoryEntry*>(aEntry);
        if (entry->Info().NavigationKey() == aKey) {
          targetEntry = entry;
          return false;
        }
        return true;
      });

  // Step 12.2
  if (!targetEntry) {
    return aResolver(NS_ERROR_DOM_INVALID_STATE_ERR);
  }

  // Step 12.3
  if (targetEntry->Info().NavigationKey() ==
      mActiveEntry->Info().NavigationKey()) {
    return aResolver(NS_OK);
  }

  nsCOMPtr targetRoot = nsSHistory::GetRootSHEntry(targetEntry);
  nsCOMPtr activeRoot = nsSHistory::GetRootSHEntry(mActiveEntry);
  if (!targetRoot || !activeRoot) {
    return aResolver(NS_ERROR_DOM_INVALID_STATE_ERR);
  }

  int32_t targetIndex = shistory->GetIndexOfEntry(targetRoot);
  int32_t activeIndex = shistory->GetIndexOfEntry(activeRoot);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_nav_trav_bad_idx(targetIndex, activeIndex)) {
#else
  if (targetIndex == -1 || activeIndex == -1) {
#endif
    return aResolver(NS_ERROR_DOM_INVALID_STATE_ERR);
  }

  int32_t offset = targetIndex - activeIndex;

  int32_t requestedIndex = shistory->GetTargetIndexForHistoryOperation();
  // Step 12.3
  if (requestedIndex == targetIndex) {
    return aResolver(NS_OK);
  }

  // Reset the requested index since this is not a relative traversal, and the
  // offset is overriding any currently ongoing history traversals.
  shistory->InternalSetRequestedIndex(-1);

  HistoryGo(offset, aHistoryEpoch, false, aUserActivation, aCheckForCancelation,
            aContentId, std::move(aResolver));
}

JSObject* CanonicalBrowsingContext::WrapObject(
    JSContext* aCx, JS::Handle<JSObject*> aGivenProto) {
  return CanonicalBrowsingContext_Binding::Wrap(aCx, this, aGivenProto);
}

void CanonicalBrowsingContext::DispatchWheelZoomChange(bool aIncrease) {
  Element* element = Top()->GetEmbedderElement();
  if (!element) {
    return;
  }

  auto event = aIncrease ? u"DoZoomEnlarge"_ns : u"DoZoomReduce"_ns;
  auto dispatcher = MakeRefPtr<AsyncEventDispatcher>(
      element, event, CanBubble::eYes, ChromeOnlyDispatch::eYes);
  dispatcher->PostDOMEvent();
}

void CanonicalBrowsingContext::CanonicalDiscard() {
  // Top (tab) BC case: mTabMediaController is only ever created on the
  // top-level BC, so this tears down the tab's own controller.
  if (mTabMediaController) {
    mTabMediaController->Shutdown();
    mTabMediaController = nullptr;
  }

  // Child BC case: a child never owns mTabMediaController, but the tab's
  // controller may still hold audibility state for this context. Clear it now
  // so audiblechange fires correctly when an audible iframe is removed.
  // GetMediaController() forwards to Top() for a child, so it returns the tab's
  // controller (the one handled above for a top BC) rather than recreating a
  // controller for this child.
  if (!IsTop()) {
    if (RefPtr<MediaController> mc = GetMediaController()) {
      mc->NotifyBrowsingContextDiscarded(Id());
    }
  }

  if (mCurrentLoad) {
    mCurrentLoad->Cancel(NS_BINDING_ABORTED,
                         "CanonicalBrowsingContext::CanonicalDiscard"_ns);
  }

  if (mWebProgress) {
    RefPtr<BrowsingContextWebProgress> progress = mWebProgress;
    progress->ContextDiscarded();
  }

  if (IsTop()) {
    BackgroundSessionStorageManager::RemoveManager(Id());
  }

  CancelSessionStoreUpdate();

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_discard_pb_dec(UsePrivateBrowsing() ? 1 : 0,
                                      EverAttached() ? 1 : 0,
                                      IsContent() ? 1 : 0)) {
#else
  if (UsePrivateBrowsing() && EverAttached() && IsContent()) {
#endif
    DecreasePrivateCount();
  }
}

void CanonicalBrowsingContext::CanonicalAttach() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_attach_pb_inc(UsePrivateBrowsing() ? 1 : 0,
                                     IsContent() ? 1 : 0)) {
#else
  if (UsePrivateBrowsing() && IsContent()) {
#endif
    IncreasePrivateCount();
  }
}

void CanonicalBrowsingContext::AddPendingDiscard() {
  MOZ_ASSERT(!mFullyDiscarded);
  mPendingDiscards++;
}

void CanonicalBrowsingContext::RemovePendingDiscard() {
  mPendingDiscards--;
  if (!mPendingDiscards) {
    mFullyDiscarded = true;
    auto listeners = std::move(mFullyDiscardedListeners);
    for (const auto& listener : listeners) {
      listener(Id());
    }
  }
}

void CanonicalBrowsingContext::AddFinalDiscardListener(
    std::function<void(uint64_t)>&& aListener) {
  if (mFullyDiscarded) {
    aListener(Id());
    return;
  }
  mFullyDiscardedListeners.AppendElement(std::move(aListener));
}

void CanonicalBrowsingContext::SetForceAppWindowActive(bool aForceActive,
                                                       ErrorResult& aRv) {
  MOZ_DIAGNOSTIC_ASSERT(IsChrome());
  MOZ_DIAGNOSTIC_ASSERT(IsTop());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_set_force_app_bad(IsChrome() ? 1 : 0,
                                         IsTop() ? 1 : 0)) {
#else
  if (!IsChrome() || !IsTop()) {
#endif
    return aRv.ThrowNotAllowedError(
        "You shouldn't need to force this BrowsingContext to be active, use "
        ".isActive instead");
  }
  if (mForceAppWindowActive == aForceActive) {
    return;
  }
  mForceAppWindowActive = aForceActive;
  RecomputeAppWindowVisibility();
}

void CanonicalBrowsingContext::IncrementDocumentPiPWindowCount() {
  MOZ_ASSERT(IsChrome());
  MOZ_ASSERT(IsTop());

  mDocumentPiPWindowCount++;

  // An inactive window shouldn't be able to open PiP windows, but a race is
  // possible. Either way, deal with the count consistently.
  MOZ_ASSERT(IsActive(),
             "App window should be active when content opens PiP windows");

  if (mDocumentPiPWindowCount == 1) {
    RecomputeAppWindowVisibility();
  }
}

void CanonicalBrowsingContext::DecrementDocumentPiPWindowCount() {
  MOZ_ASSERT(IsChrome() && IsTop());
  MOZ_ASSERT(mDocumentPiPWindowCount > 0);

  mDocumentPiPWindowCount--;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_pip_cnt_zero(mDocumentPiPWindowCount)) {
#else
  if (mDocumentPiPWindowCount == 0) {
#endif
    RecomputeAppWindowVisibility();
  }
}

void CanonicalBrowsingContext::RecomputeAppWindowVisibility() {
  MOZ_RELEASE_ASSERT(IsChrome());
  MOZ_RELEASE_ASSERT(IsTop());

  const bool wasAlreadyActive = IsActive();

  nsCOMPtr<nsIWidget> widget;
  if (auto* docShell = GetDocShell()) {
    widget = nsDocShell::Cast(docShell)->GetMainWidget();
  }

  (void)NS_WARN_IF(!widget);
#ifdef MOZ_FIREBLOOD_GECKO
  const bool isNowActive =
      fb_media_cbc2_is_app_win_active(
          ForceAppWindowActive() ? 1 : 0, mDocumentPiPWindowCount,
          widget ? 1 : 0, (widget && widget->IsFullyOccluded()) ? 1 : 0,
          (widget && widget->SizeMode() == nsSizeMode_Minimized) ? 1 : 0) != 0;
#else
  const bool isNowActive = ForceAppWindowActive() ||
                           mDocumentPiPWindowCount > 0 ||
                           (widget && !widget->IsFullyOccluded() &&
                            widget->SizeMode() != nsSizeMode_Minimized);
#endif

  if (isNowActive == wasAlreadyActive) {
    return;
  }

  SetIsActiveInternal(isNowActive, IgnoreErrors());
  if (widget) {
    // Pause if we are not active, resume if we are active.
    widget->PauseOrResumeCompositor(!isNowActive);
  }
}

void CanonicalBrowsingContext::AdjustPrivateBrowsingCount(
    bool aPrivateBrowsing) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc2_is_adj_pb_skip(IsDiscarded() ? 1 : 0,
                                   EverAttached() ? 1 : 0,
                                   IsChrome() ? 1 : 0)) {
#else
  if (IsDiscarded() || !EverAttached() || IsChrome()) {
#endif
    return;
  }

  MOZ_DIAGNOSTIC_ASSERT(aPrivateBrowsing == UsePrivateBrowsing());
  if (aPrivateBrowsing) {
    IncreasePrivateCount();
  } else {
    DecreasePrivateCount();
  }
}

void CanonicalBrowsingContext::NotifyStartDelayedAutoplayMedia() {
  WindowContext* windowContext = GetCurrentWindowContext();
  if (!windowContext) {
    return;
  }

  // As this function would only be called when user click the play icon on the
  // tab bar. That's clear user intent to play, so gesture activate the window
  // context so that the block-autoplay logic allows the media to autoplay.
  windowContext->NotifyUserGestureActivation();
  AUTOPLAY_LOG("NotifyStartDelayedAutoplayMedia for chrome bc 0x%08" PRIx64,
               Id());
  StartDelayedAutoplayMediaComponents();
  // Notfiy all content browsing contexts which are related with the canonical
  // browsing content tree to start delayed autoplay media.

  Group()->EachParent([&](ContentParent* aParent) {
    (void)aParent->SendStartDelayedAutoplayMediaComponents(this);
  });
}

uint32_t CanonicalBrowsingContext::CountSiteOrigins(
    GlobalObject& /*aGlobal*/,
    const Sequence<OwningNonNull<BrowsingContext>>& aRoots) {
  nsTHashSet<nsCString> uniqueSiteOrigins;

  for (const auto& root : aRoots) {
    root->PreOrderWalk([&](BrowsingContext* aContext) {
      WindowGlobalParent* windowGlobalParent =
          aContext->Canonical()->GetCurrentWindowGlobal();
      if (windowGlobalParent) {
        nsIPrincipal* documentPrincipal =
            windowGlobalParent->DocumentPrincipal();

        bool isContentPrincipal = documentPrincipal->GetIsContentPrincipal();
        if (isContentPrincipal) {
          nsCString siteOrigin;
          documentPrincipal->GetSiteOrigin(siteOrigin);
          uniqueSiteOrigins.Insert(siteOrigin);
        }
      }
    });
  }

  return uniqueSiteOrigins.Count();
}

/* static */
bool CanonicalBrowsingContext::IsPrivateBrowsingActive() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_cbc_is_private_active(
             static_cast<uint64_t>(gNumberOfPrivateContexts)) != 0;
#else
  return gNumberOfPrivateContexts > 0;
#endif
}

void CanonicalBrowsingContext::UpdateMediaControlAction(
    const MediaControlAction& aAction) {
  if (IsDiscarded()) {
    return;
  }
  ContentMediaControlKeyHandler::HandleMediaControlAction(this, aAction);
  Group()->EachParent([&](ContentParent* aParent) {
    (void)aParent->SendUpdateMediaControlAction(this, aAction);
  });
}

void CanonicalBrowsingContext::UpdateMediaSessionInterrupt(
    AudioFocusInterruptAction aAction) {
  if (IsDiscarded()) {
    return;
  }
  ContentMediaControlKeyHandler::HandleAudioFocusInterrupt(this, aAction);
  Group()->EachParent([&](ContentParent* aParent) {
    (void)aParent->SendUpdateMediaSessionInterrupt(this, aAction);
  });
}

void CanonicalBrowsingContext::LoadURI(nsIURI* aURI,
                                       const LoadURIOptions& aOptions,
                                       ErrorResult& aError) {
  RefPtr<nsDocShellLoadState> loadState;
  nsresult rv = nsDocShellLoadState::CreateFromLoadURIOptions(
      aURI, aOptions, getter_AddRefs(loadState));
  MOZ_ASSERT(rv != NS_ERROR_MALFORMED_URI);

  if (NS_FAILED(rv)) {
    aError.Throw(rv);
    return;
  }

  // Set the captive portal tab flag on the browsing context if requested
  if (loadState->GetIsCaptivePortalTab()) {
    (void)SetIsCaptivePortalTab(true);
  }

  LoadURI(loadState, true);
}

void CanonicalBrowsingContext::FixupAndLoadURIString(
    const nsAString& aURI, const LoadURIOptions& aOptions,
    ErrorResult& aError) {
  RefPtr<nsDocShellLoadState> loadState;
  nsresult rv = nsDocShellLoadState::CreateFromLoadURIOptions(
      this, aURI, aOptions, getter_AddRefs(loadState));

  if (rv == NS_ERROR_MALFORMED_URI) {
    DisplayLoadError(aURI);
    return;
  }

  if (NS_FAILED(rv)) {
    aError.Throw(rv);
    return;
  }

  // Set the captive portal tab flag on the browsing context if requested
  if (loadState->GetIsCaptivePortalTab()) {
    (void)SetIsCaptivePortalTab(true);
  }

  LoadURI(loadState, true);
}

void CanonicalBrowsingContext::GoBack(
    const Optional<int32_t>& aCancelContentJSEpoch,
    bool aRequireUserInteraction, bool aUserActivation) {
  if (IsDiscarded()) {
    return;
  }

  // Stop any known network loads if necessary.
  if (mCurrentLoad) {
    mCurrentLoad->Cancel(NS_BINDING_CANCELLED_OLD_LOAD, ""_ns);
  }

  if (RefPtr<nsDocShell> docShell = nsDocShell::Cast(GetDocShell())) {
    if (aCancelContentJSEpoch.WasPassed()) {
      docShell->SetCancelContentJSEpoch(aCancelContentJSEpoch.Value());
    }
    docShell->GoBack(aRequireUserInteraction, aUserActivation);
  } else if (ContentParent* cp = GetContentParent()) {
    Maybe<int32_t> cancelContentJSEpoch;
    if (aCancelContentJSEpoch.WasPassed()) {
      cancelContentJSEpoch = Some(aCancelContentJSEpoch.Value());
    }
    (void)cp->SendGoBack(this, cancelContentJSEpoch, aRequireUserInteraction,
                         aUserActivation);
  }
}
void CanonicalBrowsingContext::GoForward(
    const Optional<int32_t>& aCancelContentJSEpoch,
    bool aRequireUserInteraction, bool aUserActivation) {
  if (IsDiscarded()) {
    return;
  }

  // Stop any known network loads if necessary.
  if (mCurrentLoad) {
    mCurrentLoad->Cancel(NS_BINDING_CANCELLED_OLD_LOAD, ""_ns);
  }

  if (RefPtr<nsDocShell> docShell = nsDocShell::Cast(GetDocShell())) {
    if (aCancelContentJSEpoch.WasPassed()) {
      docShell->SetCancelContentJSEpoch(aCancelContentJSEpoch.Value());
    }
    docShell->GoForward(aRequireUserInteraction, aUserActivation);
  } else if (ContentParent* cp = GetContentParent()) {
    Maybe<int32_t> cancelContentJSEpoch;
    if (aCancelContentJSEpoch.WasPassed()) {
      cancelContentJSEpoch.emplace(aCancelContentJSEpoch.Value());
    }
    (void)cp->SendGoForward(this, cancelContentJSEpoch, aRequireUserInteraction,
                            aUserActivation);
  }
}
void CanonicalBrowsingContext::GoToIndex(
    int32_t aIndex, const Optional<int32_t>& aCancelContentJSEpoch,
    bool aUserActivation) {
  if (IsDiscarded()) {
    return;
  }

  // Stop any known network loads if necessary.
  if (mCurrentLoad) {
    mCurrentLoad->Cancel(NS_BINDING_CANCELLED_OLD_LOAD, ""_ns);
  }

  if (RefPtr<nsDocShell> docShell = nsDocShell::Cast(GetDocShell())) {
    if (aCancelContentJSEpoch.WasPassed()) {
      docShell->SetCancelContentJSEpoch(aCancelContentJSEpoch.Value());
    }
    docShell->GotoIndex(aIndex, aUserActivation);
  } else if (ContentParent* cp = GetContentParent()) {
    Maybe<int32_t> cancelContentJSEpoch;
    if (aCancelContentJSEpoch.WasPassed()) {
      cancelContentJSEpoch.emplace(aCancelContentJSEpoch.Value());
    }
    (void)cp->SendGoToIndex(this, aIndex, cancelContentJSEpoch,
                            aUserActivation);
  }
}

void CanonicalBrowsingContext::Reload(uint32_t aReloadFlags) {
  if (IsDiscarded()) {
    return;
  }

  // Stop any known network loads if necessary.
  if (mCurrentLoad) {
    mCurrentLoad->Cancel(NS_BINDING_CANCELLED_OLD_LOAD, ""_ns);
  }

  if (RefPtr<nsDocShell> docShell = nsDocShell::Cast(GetDocShell())) {
    docShell->Reload(aReloadFlags);
  } else if (ContentParent* cp = GetContentParent()) {
    (void)cp->SendReload(this, aReloadFlags);
  }
}

void CanonicalBrowsingContext::Stop(uint32_t aStopFlags) {
  if (IsDiscarded()) {
    return;
  }

  // Stop any known network loads if necessary.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_stop_cancel_net(
          mCurrentLoad ? 1 : 0, aStopFlags,
          static_cast<uint32_t>(nsIWebNavigation::STOP_NETWORK))) {
#else
  if (mCurrentLoad && (aStopFlags & nsIWebNavigation::STOP_NETWORK)) {
#endif
    mCurrentLoad->Cancel(NS_BINDING_ABORTED,
                         "CanonicalBrowsingContext::Stop"_ns);
  }

  // Ask the docshell to stop to handle loads that haven't
  // yet reached here, as well as non-network activity.
  if (auto* docShell = nsDocShell::Cast(GetDocShell())) {
    docShell->Stop(aStopFlags);
  } else if (ContentParent* cp = GetContentParent()) {
    (void)cp->SendStopLoad(this, aStopFlags);
  }
}

void CanonicalBrowsingContext::PendingRemotenessChange::ProcessLaunched() {
  if (!mPromise) {
    return;
  }

  if (mContentParentKeepAlive) {
    // If our new content process is still unloading from a previous process
    // switch, wait for that unload to complete before continuing.
    auto found = mTarget->FindUnloadingHost(mContentParentKeepAlive->ChildID());
    if (found != mTarget->mUnloadingHosts.end()) {
      found->mCallbacks.AppendElement(
          [self = RefPtr{this}]()
              MOZ_CAN_RUN_SCRIPT_BOUNDARY_LAMBDA { self->ProcessReady(); });
      return;
    }
  }

  ProcessReady();
}

void CanonicalBrowsingContext::PendingRemotenessChange::ProcessReady() {
  if (!mPromise) {
    return;
  }

  MOZ_ASSERT(!mProcessReady);
  mProcessReady = true;
  MaybeFinish();
}

void CanonicalBrowsingContext::PendingRemotenessChange::MaybeFinish() {
  if (!mPromise) {
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_rem_ready_skip(mProcessReady ? 1 : 0,
                                      mWaitingForPrepareToChange ? 1 : 0)) {
#else
  if (!mProcessReady || mWaitingForPrepareToChange) {
#endif
    return;
  }

  // If this BrowsingContext is embedded within the parent process, perform the
  // process switch directly.
  nsresult rv = mTarget->IsTopContent() ? FinishTopContent() : FinishSubframe();
  if (NS_FAILED(rv)) {
    NS_WARNING("Error finishing PendingRemotenessChange!");
    Cancel(rv);
  } else {
    Clear();
  }
}

// Logic for finishing a toplevel process change embedded within the parent
// process. Due to frontend integration the logic differs substantially from
// subframe process switches, and is handled separately.
nsresult CanonicalBrowsingContext::PendingRemotenessChange::FinishTopContent() {
  MOZ_DIAGNOSTIC_ASSERT(mTarget->IsTop(),
                        "We shouldn't be trying to change the remoteness of "
                        "non-remote iframes");

  // Abort if our ContentParent died while process switching.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_rem_cp_dead(
          mContentParentKeepAlive ? 1 : 0,
          (mContentParentKeepAlive && mContentParentKeepAlive->IsShuttingDown())
              ? 1
              : 0)) {
#else
  if (mContentParentKeepAlive &&
      NS_WARN_IF(mContentParentKeepAlive->IsShuttingDown())) {
#endif
    return NS_ERROR_FAILURE;
  }

  // While process switching, we need to check if any of our ancestors are
  // discarded or no longer current, in which case the process switch needs to
  // be aborted.
  RefPtr<CanonicalBrowsingContext> target(mTarget);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_rem_target_dead(target->IsDiscarded() ? 1 : 0,
                                       target->AncestorsAreCurrent() ? 1 : 0)) {
#else
  if (target->IsDiscarded() || !target->AncestorsAreCurrent()) {
#endif
    return NS_ERROR_FAILURE;
  }

  Element* browserElement = target->GetEmbedderElement();
  if (!browserElement) {
    return NS_ERROR_FAILURE;
  }

  nsCOMPtr<nsIBrowser> browser = browserElement->AsBrowser();
  if (!browser) {
    return NS_ERROR_FAILURE;
  }

  RefPtr<nsFrameLoaderOwner> frameLoaderOwner = do_QueryObject(browserElement);
  MOZ_RELEASE_ASSERT(frameLoaderOwner,
                     "embedder browser must be nsFrameLoaderOwner");

  // If we're process switching a browsing context in private browsing
  // mode we might decrease the private browsing count to '0', which
  // would make us fire "last-pb-context-exited" and drop the private
  // session. To prevent that we artificially increment the number of
  // private browsing contexts with '1' until the process switch is done.
  bool usePrivateBrowsing = mTarget->UsePrivateBrowsing();
  if (usePrivateBrowsing) {
    IncreasePrivateCount();
  }

  auto restorePrivateCount = MakeScopeExit([usePrivateBrowsing]() {
    if (usePrivateBrowsing) {
      DecreasePrivateCount();
    }
  });

  // Tell frontend code that this browser element is about to change process.
  nsresult rv = browser->BeforeChangeRemoteness();
  if (NS_FAILED(rv)) {
    return rv;
  }

  // Some frontend code checks the value of the `remote` attribute on the
  // browser to determine if it is remote, so update the value.
  browserElement->SetBoolAttr(nsGkAtoms::remote, !!mContentParentKeepAlive);

  // The process has been created, hand off to nsFrameLoaderOwner to finish
  // the process switch.
  ErrorResult error;
  RefPtr keepAlive = mContentParentKeepAlive.get();
  RefPtr specificGroup = mSpecificGroup;
  frameLoaderOwner->ChangeRemotenessToProcess(keepAlive, mOptions,
                                              specificGroup, error);
  if (error.Failed()) {
    return error.StealNSResult();
  }

  // Tell frontend the load is done.
  bool loadResumed = false;
  rv = browser->FinishChangeRemoteness(mPendingSwitchId, &loadResumed);
  if (NS_WARN_IF(NS_FAILED(rv))) {
    return rv;
  }

  // We did it! The process switch is complete.
  RefPtr<nsFrameLoader> frameLoader = frameLoaderOwner->GetFrameLoader();
  RefPtr<BrowserParent> newBrowser = frameLoader->GetBrowserParent();
  if (!newBrowser) {
    if (mContentParentKeepAlive) {
      // Failed to create the BrowserParent somehow! Abort the process switch
      // attempt.
      return NS_ERROR_UNEXPECTED;
    }

    if (!loadResumed) {
      RefPtr<nsDocShell> newDocShell = frameLoader->GetDocShell(error);
      if (error.Failed()) {
        return error.StealNSResult();
      }

      rv = newDocShell->ResumeRedirectedLoad(mPendingSwitchId);
      if (NS_FAILED(rv)) {
        return rv;
      }
    }
  } else if (!loadResumed) {
    newBrowser->ResumeLoad(mPendingSwitchId);
  }

  mPromise->Resolve(
      std::pair{newBrowser,
                RefPtr{frameLoader->GetBrowsingContext()->Canonical()}},
      __func__);
  return NS_OK;
}

nsresult CanonicalBrowsingContext::PendingRemotenessChange::FinishSubframe() {
  MOZ_DIAGNOSTIC_ASSERT(!mOptions.mReplaceBrowsingContext,
                        "Cannot replace BC for subframe");
  MOZ_DIAGNOSTIC_ASSERT(!mTarget->IsTop());

  // While process switching, we need to check if any of our ancestors are
  // discarded or no longer current, in which case the process switch needs to
  // be aborted.
  RefPtr<CanonicalBrowsingContext> target(mTarget);
  if (target->IsDiscarded() || !target->AncestorsAreCurrent()) {
    return NS_ERROR_FAILURE;
  }

  if (NS_WARN_IF(!mContentParentKeepAlive)) {
    return NS_ERROR_FAILURE;
  }

  RefPtr<WindowGlobalParent> embedderWindow = target->GetParentWindowContext();
  if (NS_WARN_IF(!embedderWindow) || NS_WARN_IF(!embedderWindow->CanSend())) {
    return NS_ERROR_FAILURE;
  }

  RefPtr<BrowserParent> embedderBrowser = embedderWindow->GetBrowserParent();
  if (NS_WARN_IF(!embedderBrowser)) {
    return NS_ERROR_FAILURE;
  }

  // If we're creating a new remote browser, and the host process is already
  // dead, abort the process switch.
  if (mContentParentKeepAlive != embedderBrowser->Manager() &&
      NS_WARN_IF(mContentParentKeepAlive->IsShuttingDown())) {
    return NS_ERROR_FAILURE;
  }

  RefPtr<BrowserParent> oldBrowser = target->GetBrowserParent();
  target->SetCurrentBrowserParent(nullptr);

  // If we were in a remote frame, trigger unloading of the remote window. The
  // previous BrowserParent is registered in `mUnloadingHosts` and will only be
  // cleared when the BrowserParent is fully destroyed.
#ifdef MOZ_FIREBLOOD_GECKO
  bool wasRemote =
      fb_media_cbc3_is_rem_was_remote(
          oldBrowser ? 1 : 0,
          (oldBrowser && oldBrowser->GetBrowsingContext() == target) ? 1 : 0) !=
      0;
#else
  bool wasRemote = oldBrowser && oldBrowser->GetBrowsingContext() == target;
#endif
  if (wasRemote) {
    MOZ_DIAGNOSTIC_ASSERT(oldBrowser != embedderBrowser);
    MOZ_DIAGNOSTIC_ASSERT(oldBrowser->IsDestroyed() ||
                          oldBrowser->GetBrowserBridgeParent());

    // `oldBrowser` will clear the `UnloadingHost` status once the actor has
    // been destroyed.
    if (oldBrowser->CanSend()) {
      target->StartUnloadingHost(oldBrowser->Manager()->ChildID());
      (void)oldBrowser->SendWillChangeProcess();
      oldBrowser->Destroy();
    }
  }

  // Update which process is considered the current owner
  target->SetOwnerProcessId(mContentParentKeepAlive->ChildID());

  // If we're switching from remote to local, we don't need to create a
  // BrowserBridge, and can instead perform the switch directly.
  if (mContentParentKeepAlive == embedderBrowser->Manager()) {
    MOZ_DIAGNOSTIC_ASSERT(
        mPendingSwitchId,
        "We always have a PendingSwitchId, except for print-preview loads, "
        "which will never perform a process-switch to being in-process with "
        "their embedder");
    MOZ_DIAGNOSTIC_ASSERT(wasRemote,
                          "Attempt to process-switch from local to local?");

    target->SetCurrentBrowserParent(embedderBrowser);
    (void)embedderWindow->SendMakeFrameLocal(target, mPendingSwitchId);
    mPromise->Resolve(std::pair{embedderBrowser, target}, __func__);
    return NS_OK;
  }

  // The BrowsingContext will be remote, either as an already-remote frame
  // changing processes, or as a local frame becoming remote. Construct a new
  // BrowserBridgeParent to host the remote content.
  target->SetCurrentBrowserParent(nullptr);

  MOZ_DIAGNOSTIC_ASSERT(target->UseRemoteTabs() && target->UseRemoteSubframes(),
                        "Not supported without fission");
  uint32_t chromeFlags = nsIWebBrowserChrome::CHROME_REMOTE_WINDOW |
                         nsIWebBrowserChrome::CHROME_FISSION_WINDOW;
#ifdef MOZ_FIREBLOOD_GECKO
  chromeFlags = fb_media_cbc3_rem_chrome_flags(
      chromeFlags, target->UsePrivateBrowsing() ? 1 : 0,
      static_cast<uint32_t>(nsIWebBrowserChrome::CHROME_PRIVATE_WINDOW));
#else
  if (target->UsePrivateBrowsing()) {
    chromeFlags |= nsIWebBrowserChrome::CHROME_PRIVATE_WINDOW;
  }
#endif

  nsCOMPtr<nsIPrincipal> initialPrincipal =
      NullPrincipal::Create(target->OriginAttributesRef());
  RefPtr openWindowInfo = MakeRefPtr<nsOpenWindowInfo>();
  openWindowInfo->mPrincipalToInheritForAboutBlank = initialPrincipal;
  WindowGlobalInit windowInit =
      WindowGlobalActor::AboutBlankInitializer(target, initialPrincipal);

  // Create and initialize our new BrowserBridgeParent.
  TabId tabId(nsContentUtils::GenerateTabId());
  RefPtr bridge = MakeRefPtr<BrowserBridgeParent>();
  nsresult rv =
      bridge->InitWithProcess(embedderBrowser, mContentParentKeepAlive.get(),
                              windowInit, chromeFlags, tabId);
  if (NS_WARN_IF(NS_FAILED(rv))) {
    // If we've already destroyed our previous document, make a best-effort
    // attempt to recover from this failure and show the crashed tab UI. We only
    // do this in the previously-remote case, as previously in-process frames
    // will have their navigation cancelled, and will remain visible.
    if (wasRemote) {
      target->ShowSubframeCrashedUI(oldBrowser->GetBrowserBridgeParent());
    }
    return rv;
  }

  // Tell the embedder process a remoteness change is in-process. When this is
  // acknowledged, reset the in-flight ID if it used to be an in-process load.
  RefPtr<BrowserParent> newBrowser = bridge->GetBrowserParent();
  {
    // If we weren't remote, mark our embedder window browser as unloading until
    // our embedder process has acked our MakeFrameRemote message.
    Maybe<uint64_t> clearChildID;
    if (!wasRemote) {
      clearChildID = Some(embedderBrowser->Manager()->ChildID());
      target->StartUnloadingHost(*clearChildID);
    }
    auto callback = [target, clearChildID](auto&&) {
      if (clearChildID) {
        target->ClearUnloadingHost(*clearChildID);
      }
    };

    ManagedEndpoint<PBrowserBridgeChild> endpoint =
        embedderBrowser->OpenPBrowserBridgeEndpoint(bridge);
    MOZ_DIAGNOSTIC_ASSERT(endpoint.IsValid());
    embedderWindow->SendMakeFrameRemote(target, std::move(endpoint), tabId,
                                        newBrowser->GetLayersId(), callback,
                                        callback);
  }

  // Resume the pending load in our new process.
  if (mPendingSwitchId) {
    newBrowser->ResumeLoad(mPendingSwitchId);
  }

  // We did it! The process switch is complete.
  mPromise->Resolve(std::pair{newBrowser, target}, __func__);
  return NS_OK;
}

void CanonicalBrowsingContext::PendingRemotenessChange::Cancel(nsresult aRv) {
  if (!mPromise) {
    return;
  }

  mPromise->Reject(aRv, __func__);
  Clear();
}

void CanonicalBrowsingContext::PendingRemotenessChange::Clear() {
  // Make sure we don't die while we're doing cleanup.
  RefPtr<PendingRemotenessChange> kungFuDeathGrip(this);
  if (mTarget) {
    MOZ_DIAGNOSTIC_ASSERT(mTarget->mPendingRemotenessChange == this);
    mTarget->mPendingRemotenessChange = nullptr;
  }

  // When this PendingRemotenessChange was created, it was given a
  // `mContentParentKeepAlive`.
  mContentParentKeepAlive = nullptr;

  // If we were given a specific group, stop keeping that group alive manually.
  if (mSpecificGroup) {
    mSpecificGroup->RemoveKeepAlive();
    mSpecificGroup = nullptr;
  }

  mPromise = nullptr;
  mTarget = nullptr;
}

CanonicalBrowsingContext::PendingRemotenessChange::PendingRemotenessChange(
    CanonicalBrowsingContext* aTarget, RemotenessPromise::Private* aPromise,
    uint64_t aPendingSwitchId, const NavigationIsolationOptions& aOptions)
    : mTarget(aTarget),
      mPromise(aPromise),
      mPendingSwitchId(aPendingSwitchId),
      mOptions(aOptions) {}

CanonicalBrowsingContext::PendingRemotenessChange::~PendingRemotenessChange() {
  MOZ_ASSERT(
      !mPromise && !mTarget && !mContentParentKeepAlive && !mSpecificGroup,
      "should've already been Cancel() or Complete()-ed");
}

BrowserParent* CanonicalBrowsingContext::GetBrowserParent() const {
  return mCurrentBrowserParent;
}

void CanonicalBrowsingContext::SetCurrentBrowserParent(
    BrowserParent* aBrowserParent) {
  MOZ_DIAGNOSTIC_ASSERT(!mCurrentBrowserParent || !aBrowserParent,
                        "BrowsingContext already has a current BrowserParent!");
  MOZ_DIAGNOSTIC_ASSERT_IF(aBrowserParent, aBrowserParent->CanSend());
  MOZ_DIAGNOSTIC_ASSERT_IF(aBrowserParent,
                           aBrowserParent->Manager()->ChildID() == mProcessId);

  // BrowserParent must either be directly for this BrowsingContext, or the
  // manager out our embedder WindowGlobal.
  MOZ_DIAGNOSTIC_ASSERT_IF(
      aBrowserParent && aBrowserParent->GetBrowsingContext() != this,
      GetParentWindowContext() &&
          GetParentWindowContext()->Manager() == aBrowserParent);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_set_bp_render(aBrowserParent ? 1 : 0,
                                     IsTopContent() ? 1 : 0,
                                     ManuallyManagesActiveness() ? 1 : 0)) {
#else
  if (aBrowserParent && IsTopContent() && !ManuallyManagesActiveness()) {
#endif
    aBrowserParent->SetRenderLayers(IsActive());
  }

  mCurrentBrowserParent = aBrowserParent;
}

bool CanonicalBrowsingContext::ManuallyManagesActiveness() const {
  auto* el = GetEmbedderElement();
#ifdef MOZ_FIREBLOOD_GECKO
  const int32_t hasEl = el ? 1 : 0;
  const int32_t isXul = hasEl && el->IsXULElement() ? 1 : 0;
  const int32_t hasAttr =
      isXul && el->HasAttr(nsGkAtoms::manualactiveness) ? 1 : 0;
  return fb_media_cbc_manually_manages_activeness(hasEl, isXul, hasAttr) != 0;
#else
  return el && el->IsXULElement() && el->HasAttr(nsGkAtoms::manualactiveness);
#endif
}

RefPtr<CanonicalBrowsingContext::RemotenessPromise>
CanonicalBrowsingContext::ChangeRemoteness(
    const NavigationIsolationOptions& aOptions, uint64_t aPendingSwitchId) {
  MOZ_DIAGNOSTIC_ASSERT(IsContent(),
                        "cannot change the process of chrome contexts");
  MOZ_DIAGNOSTIC_ASSERT(
      IsTop() == IsEmbeddedInProcess(0),
      "toplevel content must be embedded in the parent process");
  MOZ_DIAGNOSTIC_ASSERT(!aOptions.mReplaceBrowsingContext || IsTop(),
                        "Cannot replace BrowsingContext for subframes");
  MOZ_DIAGNOSTIC_ASSERT(
      aOptions.mSpecificGroupId == 0 || aOptions.mReplaceBrowsingContext,
      "Cannot specify group ID unless replacing BC");
  MOZ_DIAGNOSTIC_ASSERT(aPendingSwitchId || !IsTop(),
                        "Should always have aPendingSwitchId for top-level "
                        "frames");

  if (!AncestorsAreCurrent()) {
    NS_WARNING("An ancestor context is no longer current");
    return RemotenessPromise::CreateAndReject(NS_ERROR_FAILURE, __func__);
  }

  // Ensure our embedder hasn't been destroyed or asked to shutdown already.
  RefPtr<WindowGlobalParent> embedderWindowGlobal = GetEmbedderWindowGlobal();
  if (!embedderWindowGlobal) {
    NS_WARNING("Non-embedded BrowsingContext");
    return RemotenessPromise::CreateAndReject(NS_ERROR_UNEXPECTED, __func__);
  }

  if (!embedderWindowGlobal->CanSend()) {
    NS_WARNING("Embedder already been destroyed.");
    return RemotenessPromise::CreateAndReject(NS_ERROR_NOT_AVAILABLE, __func__);
  }

  RefPtr<BrowserParent> embedderBrowser =
      embedderWindowGlobal->GetBrowserParent();
  if (embedderBrowser && embedderBrowser->Manager()->IsShuttingDown()) {
    NS_WARNING("Embedder already asked to shutdown.");
    return RemotenessPromise::CreateAndReject(NS_ERROR_NOT_AVAILABLE, __func__);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_chg_rem_non_remote_bad(
          aOptions.mRemoteType.IsNotRemote() ? 1 : 0, IsTop() ? 1 : 0,
          GetEmbedderElement() ? 1 : 0)) {
#else
  if (aOptions.mRemoteType.IsNotRemote() &&
      (!IsTop() || !GetEmbedderElement())) {
#endif
    NS_WARNING("Cannot load non-remote subframes");
    return RemotenessPromise::CreateAndReject(NS_ERROR_FAILURE, __func__);
  }

  // Cancel ongoing remoteness changes.
  if (mPendingRemotenessChange) {
    mPendingRemotenessChange->Cancel(NS_ERROR_ABORT);
    MOZ_DIAGNOSTIC_ASSERT(!mPendingRemotenessChange, "Should have cleared");
  }

  auto promise = MakeRefPtr<RemotenessPromise::Private>(__func__);
  promise->UseDirectTaskDispatch(__func__);

  RefPtr change = MakeRefPtr<PendingRemotenessChange>(
      this, promise, aPendingSwitchId, aOptions);
  mPendingRemotenessChange = change;

  // If we're replacing BrowsingContext, determine which BrowsingContextGroup
  // we'll switch into, taking into account load options.
  if (aOptions.mReplaceBrowsingContext) {
    change->mSpecificGroup =
        aOptions.mSpecificGroupId
            ? BrowsingContextGroup::GetOrCreate(aOptions.mSpecificGroupId)
            : BrowsingContextGroup::Create(aOptions.mShouldCrossOriginIsolate);
    change->mSpecificGroup->AddKeepAlive();
  }

  // Call `prepareToChangeRemoteness` in parallel with starting a new process
  // for <browser> loads.
  if (IsTop() && GetEmbedderElement()) {
    nsCOMPtr<nsIBrowser> browser = GetEmbedderElement()->AsBrowser();
    if (!browser) {
      change->Cancel(NS_ERROR_FAILURE);
      return promise.forget();
    }

    RefPtr<Promise> blocker;
    nsresult rv = browser->PrepareToChangeRemoteness(getter_AddRefs(blocker));
    if (NS_FAILED(rv)) {
      change->Cancel(rv);
      return promise.forget();
    }

    // Mark prepareToChange as unresolved, and wait for it to become resolved.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc3_is_chg_rem_blocker_wait(
            blocker ? 1 : 0,
            (blocker && blocker->State() == Promise::PromiseState::Resolved)
                ? 1
                : 0)) {
#else
    if (blocker && blocker->State() != Promise::PromiseState::Resolved) {
#endif
      change->mWaitingForPrepareToChange = true;
      blocker->AddCallbacksWithCycleCollectedArgs(
          [change](JSContext*, JS::Handle<JS::Value>, ErrorResult&)
              MOZ_CAN_RUN_SCRIPT_BOUNDARY_LAMBDA {
                change->mWaitingForPrepareToChange = false;
                change->MaybeFinish();
              },
          [change](JSContext*, JS::Handle<JS::Value> aValue, ErrorResult&) {
            change->Cancel(
                Promise::TryExtractNSResultFromRejectionValue(aValue));
          });
    }
  }

  // Switching a subframe to be local within it's embedding process.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_chg_rem_local_switch(
          embedderBrowser ? 1 : 0,
          (embedderBrowser &&
           aOptions.mRemoteType == embedderBrowser->Manager()->GetRemoteType())
              ? 1
              : 0)) {
#else
  if (embedderBrowser &&
      aOptions.mRemoteType == embedderBrowser->Manager()->GetRemoteType()) {
#endif
    MOZ_DIAGNOSTIC_ASSERT(
        aPendingSwitchId,
        "We always have a PendingSwitchId, except for print-preview loads, "
        "which will never perform a process-switch to being in-process with "
        "their embedder");
    MOZ_DIAGNOSTIC_ASSERT(!aOptions.mReplaceBrowsingContext);
    MOZ_DIAGNOSTIC_ASSERT(aOptions.mRemoteType.IsKnown());
    MOZ_DIAGNOSTIC_ASSERT(!aOptions.mRemoteType.IsNotRemote());
    MOZ_DIAGNOSTIC_ASSERT(!change->mWaitingForPrepareToChange);
    MOZ_DIAGNOSTIC_ASSERT(!change->mSpecificGroup);

    // Switching to local, so we don't need to create a new process, and will
    // instead use our embedder process.
    change->mContentParentKeepAlive =
        embedderBrowser->Manager()->AddKeepAlive(BrowserId());
    change->ProcessLaunched();
    return promise.forget();
  }

  // Switching to the parent process.
  if (aOptions.mRemoteType.IsNotRemote()) {
    change->ProcessLaunched();
    return promise.forget();
  }

  // If we're aiming to end up in a new process of the same type as our old
  // process, and then putting our previous document in the BFCache, try to stay
  // in the same process to avoid creating new processes unnecessarily.
  RefPtr<ContentParent> existingProcess = GetContentParent();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_chg_rem_reuse_proc(
          existingProcess ? 1 : 0,
          (existingProcess && existingProcess->IsShuttingDown()) ? 1 : 0,
          aOptions.mReplaceBrowsingContext ? 1 : 0,
          (existingProcess &&
           aOptions.mRemoteType == existingProcess->GetRemoteType())
              ? 1
              : 0)) {
#else
  if (existingProcess && !existingProcess->IsShuttingDown() &&
      aOptions.mReplaceBrowsingContext &&
      aOptions.mRemoteType == existingProcess->GetRemoteType()) {
#endif
    change->mContentParentKeepAlive =
        existingProcess->AddKeepAlive(BrowserId());
    change->ProcessLaunched();
    return promise.forget();
  }

  // Try to predict which BrowsingContextGroup will be used for the final load
  // in this BrowsingContext. This has to be accurate if switching into an
  // existing group, as it will control what pool of processes will be used
  // for process selection.
  //
  // It's _technically_ OK to provide a group here if we're actually going to
  // switch into a brand new group, though it's sub-optimal, as it can
  // restrict the set of processes we're using.
  BrowsingContextGroup* finalGroup =
      aOptions.mReplaceBrowsingContext ? change->mSpecificGroup.get() : Group();

#ifdef MOZ_FIREBLOOD_GECKO
  bool preferUsed =
      fb_media_cbc3_is_chg_rem_prefer_used(
          StaticPrefs::browser_tabs_remote_subframesPreferUsed() ? 1 : 0,
          IsTop() ? 1 : 0) != 0;
#else
  bool preferUsed =
      StaticPrefs::browser_tabs_remote_subframesPreferUsed() && !IsTop();
#endif

  change->mContentParentKeepAlive =
      ContentParent::GetNewOrUsedLaunchingBrowserProcess(
          /* aRemoteType = */ aOptions.mRemoteType,
          /* aGroup = */ finalGroup,
          /* aPriority = */ hal::PROCESS_PRIORITY_FOREGROUND,
          /* aPreferUsed = */ preferUsed,
          /* aBrowserId */ BrowserId());
  if (!change->mContentParentKeepAlive) {
    change->Cancel(NS_ERROR_FAILURE);
    return promise.forget();
  }

  if (change->mContentParentKeepAlive->IsLaunching()) {
    change->mContentParentKeepAlive
        ->WaitForLaunchAsync(/* aPriority */ hal::PROCESS_PRIORITY_FOREGROUND,
                             /* aBrowserId */ BrowserId())
        ->Then(
            GetMainThreadSerialEventTarget(), __func__,
            [change](UniqueContentParentKeepAlive&&)
                MOZ_CAN_RUN_SCRIPT_BOUNDARY_LAMBDA {
                  change->ProcessLaunched();
                },
            [change]() { change->Cancel(NS_ERROR_FAILURE); });
  } else {
    change->ProcessLaunched();
  }
  return promise.forget();
}

void CanonicalBrowsingContext::SetCrossGroupEmbedderElement(
    Element* aEmbedder) {
  MOZ_DIAGNOSTIC_ASSERT(IsTop() && aEmbedder);

  mCrossGroupEmbedderWindowId = aEmbedder->OwnerDoc()->InnerWindowID();

  if (nsCOMPtr<nsIBrowser> browser = aEmbedder->AsBrowser()) {
    JS::Rooted<JS::Value> key(RootingCx());
    if (NS_SUCCEEDED(browser->GetPermanentKey(&key)) && key.isObject()) {
      mPermanentKey = key;
    }
  }
}

MediaController* CanonicalBrowsingContext::GetMediaController() {
  // We would only create one media controller per tab, so accessing the
  // controller via the top-level browsing context.
  if (GetParent()) {
    return Cast(Top())->GetMediaController();
  }

  MOZ_ASSERT(!GetParent(),
             "Must access the controller from the top-level browsing context!");
  // Only content browsing context can create media controller, we won't create
  // controller for chrome document, such as the browser UI.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_get_mc_create(
          mTabMediaController ? 1 : 0, IsDiscarded() ? 1 : 0,
          IsContent() ? 1 : 0)) {
#else
  if (!mTabMediaController && !IsDiscarded() && IsContent()) {
#endif
    mTabMediaController = MakeRefPtr<MediaController>(Id());
  }
  return mTabMediaController;
}

bool CanonicalBrowsingContext::HasCreatedMediaController() const {
  return !!mTabMediaController;
}

bool CanonicalBrowsingContext::SupportsLoadingInParent(
    nsDocShellLoadState* aLoadState, uint64_t* aOuterWindowId) {
  // We currently don't support initiating loads in the parent when they are
  // watched by devtools. This is because devtools tracks loads using content
  // process notifications, which happens after the load is initiated in this
  // case. Devtools clears all prior requests when it detects a new navigation,
  // so it drops the main document load that happened here.
  if (WatchedByDevTools()) {
    return false;
  }

  // Session-history-in-parent implementation relies currently on getting a
  // round trip through a child process.
  if (aLoadState->LoadIsFromSessionHistory()) {
    return false;
  }

  // DocumentChannel currently only supports connecting channels into the
  // content process, so we can only support schemes that will always be loaded
  // there for now. Restrict to just http(s) for simplicity.
  if (!net::SchemeIsHttpOrHttps(aLoadState->URI())) {
    return false;
  }

  if (WindowGlobalParent* global = GetCurrentWindowGlobal()) {
    nsCOMPtr<nsIURI> currentURI = global->GetDocumentURI();
    if (currentURI) {
      nsCOMPtr<nsIURI> uri = aLoadState->URI();
      bool newURIHasRef = false;
      uri->GetHasRef(&newURIHasRef);
      bool equalsExceptRef = false;
      uri->EqualsExceptRef(currentURI, &equalsExceptRef);

#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_media_cbc3_is_sup_load_same_doc(equalsExceptRef ? 1 : 0,
                                             newURIHasRef ? 1 : 0)) {
#else
      if (equalsExceptRef && newURIHasRef) {
#endif
        // This navigation is same-doc WRT the current one, we should pass it
        // down to the docshell to be handled.
        return false;
      }
    }

    // If unloading the current document will cause a beforeunload listener to
    // run, then we need to start the load in that process after we fire the
    // event.
    if (PreOrderWalkFlag([&](BrowsingContext* aBC) {
          WindowContext* wc = aBC->GetCurrentWindowContext();
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_media_cbc3_is_sup_load_before_unload(
                  wc ? 1 : 0, (wc && wc->NeedsBeforeUnload()) ? 1 : 0)) {
#else
          if (wc && wc->NeedsBeforeUnload()) {
#endif
            // We can stop as soon as we know at least one beforeunload listener
            // exists.
            return WalkFlag::Stop;
          }
          return WalkFlag::Next;
        }) == WalkFlag::Stop) {
      return false;
    }

    *aOuterWindowId = global->OuterWindowId();
  }
  return true;
}

bool CanonicalBrowsingContext::AttemptSpeculativeLoadInParent(
    nsDocShellLoadState* aLoadState) {
  // We currently only support starting loads directly from the
  // CanonicalBrowsingContext for top-level BCs.
  // We currently only support starting loads directly from the
  // CanonicalBrowsingContext for top-level BCs.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_spec_load_skip(IsTopContent() ? 1 : 0,
                                      GetContentParent() ? 1 : 0)) {
#else
  if (!IsTopContent() || !GetContentParent()) {
#endif
    return false;
  }

  uint64_t outerWindowId = 0;
  if (!SupportsLoadingInParent(aLoadState, &outerWindowId)) {
    return false;
  }

  // If we successfully open the DocumentChannel, then it'll register
  // itself using aLoadIdentifier and be kept alive until it completes
  // loading.
  return net::DocumentLoadListener::SpeculativeLoadInParent(this, aLoadState);
}

bool CanonicalBrowsingContext::StartDocumentLoad(
    net::DocumentLoadListener* aLoad) {
  mCurrentLoad = aLoad;

  if (NS_FAILED(SetCurrentLoadIdentifier(Some(aLoad->GetLoadIdentifier())))) {
    mCurrentLoad = nullptr;
    return false;
  }

  return true;
}

void CanonicalBrowsingContext::EndDocumentLoad(bool aContinueNavigating) {
  mCurrentLoad = nullptr;

  if (!aContinueNavigating) {
    // Resetting the current load identifier on a discarded context
    // has no effect when a document load has finished.
    (void)SetCurrentLoadIdentifier(Nothing());
  }
}

already_AddRefed<nsIURI> CanonicalBrowsingContext::GetCurrentURI() const {
  nsCOMPtr<nsIURI> currentURI;
  if (nsIDocShell* docShell = GetDocShell()) {
    MOZ_ALWAYS_SUCCEEDS(
        nsDocShell::Cast(docShell)->GetCurrentURI(getter_AddRefs(currentURI)));
  } else {
    currentURI = mCurrentRemoteURI;
  }
  return currentURI.forget();
}

void CanonicalBrowsingContext::SetCurrentRemoteURI(nsIURI* aCurrentRemoteURI) {
  MOZ_ASSERT(!GetDocShell());
  mCurrentRemoteURI = aCurrentRemoteURI;
}

void CanonicalBrowsingContext::ResetSHEntryHasUserInteractionCache() {
  WindowContext* topWc = GetTopWindowContext();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_reset_sh_ui_ok(
          topWc ? 1 : 0, (topWc && topWc->IsDiscarded()) ? 1 : 0)) {
#else
  if (topWc && !topWc->IsDiscarded()) {
#endif
    MOZ_ALWAYS_SUCCEEDS(topWc->SetSHEntryHasUserInteraction(false));
  }
}

void CanonicalBrowsingContext::HistoryCommitIndexAndLength() {
  nsID changeID = {};
  CallerWillNotifyHistoryIndexAndLengthChanges caller(nullptr);
  HistoryCommitIndexAndLength(changeID, caller);
}

void CanonicalBrowsingContext::HistoryCommitIndexAndLength(
    const nsID& aChangeID,
    const CallerWillNotifyHistoryIndexAndLengthChanges& aProofOfCaller) {
  if (!IsTop()) {
    Cast(Top())->HistoryCommitIndexAndLength(aChangeID, aProofOfCaller);
    return;
  }

  nsCOMPtr<nsISHistory> shistory = GetSessionHistory();
  if (!shistory) {
    return;
  }
  int32_t index = 0;
  shistory->GetIndex(&index);
  int32_t length = shistory->GetCount();

  GetChildSessionHistory()->SetIndexAndLength(index, length, aChangeID);

  shistory->EvictOutOfRangeDocumentViewers(index);

  nsTArray<NavigationEntriesTruncation> truncations;
  if (Navigation::IsAPIEnabled()) {
    PreOrderWalk([&truncations](BrowsingContext* aContext) {
      RefPtr<SessionHistoryEntry> activeEntry =
          aContext->Canonical()->GetActiveSessionHistoryEntry();
      if (!activeEntry) {
        return;
      }
      uint32_t count = 0;
      nsSHistory::WalkContiguousEntriesInOrder(activeEntry,
                                               [&count](SessionHistoryEntry*) {
                                                 ++count;
                                                 return true;
                                               });
      if (count) {
        truncations.AppendElement(NavigationEntriesTruncation{aContext, count});
      }
    });
  }

  Group()->EachParent([&](ContentParent* aParent) {
    (void)aParent->SendHistoryCommitIndexAndLength(this, index, length,
                                                   aChangeID, truncations);
  });

  shistory->NotifyOnHistoryCommit();
}

void CanonicalBrowsingContext::DeactivateDocuments(
    const SessionHistoryInfo* aPageSwapTargetInfo,
    NavigationType aNavigationType, bool aForUnload) {
  MOZ_DIAGNOSTIC_ASSERT(IsTop() && mozilla::BFCacheInParent() &&
                        (IsInProcess() || GetContentParent()));
  if (IsInProcess()) {
    BrowsingContext::DeactivateDocuments(aPageSwapTargetInfo, aNavigationType,
                                         aForUnload);
  } else {
    Maybe<SessionHistoryInfo> targetInfo =
        aPageSwapTargetInfo ? Some(*aPageSwapTargetInfo) : Nothing();
    Group()->EachParent([this, &targetInfo, aNavigationType,
                         aForUnload](ContentParent* aContentParent) {
      (void)aContentParent->SendDeactivateDocuments(
          this, GetContentParent() == aContentParent ? targetInfo : Nothing(),
          aNavigationType, aForUnload);
    });

    // When the old document unloads (aForUnload) it is destroyed rather than
    // persisted, so don't mark the subtree as entering/in BFCache.
    if (!aForUnload) {
      PreOrderWalk([&](BrowsingContext* aContext) {
        aContext->Canonical()->SetIsInBFCache(/* aIsInBFCache */ true);
        aContext->Canonical()->SetIsEnteringBFCache(
            /* aIsEnteringBFCache */ true);
      });
    }
  }

  // The unload of the old document exits fullscreen, so only a document that
  // enters BFCache needs this.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_deact_exit_fs(
          aForUnload ? 1 : 0, GetCurrentWindowGlobal() ? 1 : 0,
          (GetCurrentWindowGlobal() && GetCurrentWindowGlobal()->Fullscreen())
              ? 1
              : 0)) {
#else
  if (!aForUnload && GetCurrentWindowGlobal() &&
      GetCurrentWindowGlobal()->Fullscreen()) {
#endif
    GetCurrentWindowGlobal()->ExitTopChromeDocumentFullscreen();
  }
}

void CanonicalBrowsingContext::ReactivateDocuments(
    SessionHistoryEntry* aEntry,
    SessionHistoryEntry* aPreviousEntryForActivation,
    nsIPrincipal* aPreviousDocumentPrincipal) {
  nsTArray<NavigationReactivationData> reactivationData;

  if (Navigation::IsAPIEnabled()) {
    PreOrderWalk([&](BrowsingContext* aContext) {
      RefPtr<SessionHistoryEntry> activeEntry =
          aContext == this
              ? aEntry
              : aContext->Canonical()->GetActiveSessionHistoryEntry();
      if (!activeEntry) {
        return;
      }
      nsTArray<SessionHistoryInfo> newSHIs;
      nsSHistory::WalkContiguousEntriesInOrder(
          activeEntry, [&newSHIs](auto* aContiguousEntry) {
            newSHIs.AppendElement(aContiguousEntry->Info());
            return true;
          });
      reactivationData.AppendElement(NavigationReactivationData(
          aContext,
          aContext == this ? mActiveEntry->Info() : activeEntry->Info(),
          std::move(newSHIs)));
    });
  }

  Maybe previousEntryForActivation =
      PreviousSessionHistoryInfo::CreateValidatedPreviousEntry(
          mActiveEntry, aPreviousEntryForActivation,
          Some(NavigationType::Traverse), aPreviousDocumentPrincipal);
  if (IsInProcess()) {
    BrowsingContext::ReactivateDocuments(reactivationData,
                                         previousEntryForActivation);

  } else {
    Group()->EachParent([&](ContentParent* aContentParent) {
      nsTArray<NavigationReactivationData> processData;
      for (const auto& data : reactivationData) {
        if (data.context().get_canonical()->GetContentParent() ==
            aContentParent) {
          processData.AppendElement(data);
        }
      }
      Maybe<PreviousSessionHistoryInfo> previousEntry;
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_media_cbc3_is_react_send_prev(
              GetContentParent() == aContentParent ? 1 : 0,
              Navigation::IsAPIEnabled() ? 1 : 0)) {
#else
      if (GetContentParent() == aContentParent && Navigation::IsAPIEnabled()) {
#endif
        previousEntry = previousEntryForActivation;
      }
      (void)aContentParent->SendReactivateDocuments(this, processData,
                                                    previousEntry);
    });

    UpdateCurrentTopByBrowserId(this);
    PreOrderWalk([&](BrowsingContext* aContext) {
      aContext->Canonical()->SetIsInBFCache(/* aIsInBFCache */ false);
      aContext->Canonical()->SetIsEnteringBFCache(
          /* aIsEnteringBFCache */ false);
    });
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_react_exit_fs(
          GetCurrentWindowGlobal() ? 1 : 0,
          (GetCurrentWindowGlobal() && GetCurrentWindowGlobal()->Fullscreen())
              ? 1
              : 0)) {
#else
  if (GetCurrentWindowGlobal() && GetCurrentWindowGlobal()->Fullscreen()) {
#endif
    GetCurrentWindowGlobal()->ExitTopChromeDocumentFullscreen();
  }
}

void CanonicalBrowsingContext::SynchronizeLayoutHistoryState() {
  if (mActiveEntry) {
    if (IsInProcess()) {
      nsIDocShell* docShell = GetDocShell();
      if (docShell) {
        docShell->PersistLayoutHistoryState();

        nsCOMPtr<nsILayoutHistoryState> state;
        docShell->GetLayoutHistoryState(getter_AddRefs(state));
        if (state) {
          mActiveEntry->SetLayoutHistoryState(state);
        }
      }
    } else if (ContentParent* cp = GetContentParent()) {
      cp->SendGetLayoutHistoryState(this)->Then(
          GetCurrentSerialEventTarget(), __func__,
          [activeEntry = mActiveEntry](
              const std::tuple<RefPtr<nsILayoutHistoryState>, Maybe<Wireframe>>&
                  aResult) {
            if (std::get<0>(aResult)) {
              activeEntry->SetLayoutHistoryState(std::get<0>(aResult));
            }
            if (std::get<1>(aResult)) {
              activeEntry->SetWireframe(std::get<1>(aResult));
            }
          },
          []() {});
    }
  }
}

void CanonicalBrowsingContext::SynchronizeNavigationAPIState(
    nsIStructuredCloneContainer* aState) {
  if (mActiveEntry) {
    mActiveEntry->SetNavigationAPIState(aState);
  }
}

void CanonicalBrowsingContext::ResetScalingZoom() {
  // This currently only ever gets called in the parent process, and we
  // pass the message on to the WindowGlobalChild for the rootmost browsing
  // context.
  if (WindowGlobalParent* topWindow = GetTopWindowContext()) {
    (void)topWindow->SendResetScalingZoom();
  }
}

void CanonicalBrowsingContext::SetRestoreData(SessionStoreRestoreData* aData,
                                              ErrorResult& aError) {
  MOZ_DIAGNOSTIC_ASSERT(aData);

  nsCOMPtr<nsIGlobalObject> global = do_QueryInterface(GetParentObject());
  RefPtr<Promise> promise = Promise::Create(global, aError);
  if (aError.Failed()) {
    return;
  }

  if (NS_WARN_IF(NS_FAILED(SetHasRestoreData(true)))) {
    aError.Throw(NS_ERROR_DOM_INVALID_STATE_ERR);
    return;
  }

  mRestoreState = MakeRefPtr<RestoreState>();
  mRestoreState->mData = aData;
  mRestoreState->mPromise = promise;
}

already_AddRefed<Promise> CanonicalBrowsingContext::GetRestorePromise() {
  if (mRestoreState) {
    return do_AddRef(mRestoreState->mPromise);
  }
  return nullptr;
}

void CanonicalBrowsingContext::ClearRestoreState() {
  if (IsDiscarded()) {
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_clear_restore_skip(mRestoreState ? 1 : 0)) {
#else
  if (!mRestoreState) {
#endif
    MOZ_DIAGNOSTIC_ASSERT(!GetHasRestoreData());
    return;
  }
  if (mRestoreState->mPromise) {
    mRestoreState->mPromise->MaybeRejectWithUndefined();
  }
  mRestoreState = nullptr;

  MOZ_ALWAYS_SUCCEEDS(SetHasRestoreData(false));
}

void CanonicalBrowsingContext::RequestRestoreTabContent(
    WindowGlobalParent* aWindow) {
  MOZ_DIAGNOSTIC_ASSERT(IsTop());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_req_restore_skip(
          IsDiscarded() ? 1 : 0, mRestoreState ? 1 : 0,
          (mRestoreState && mRestoreState->mData) ? 1 : 0)) {
#else
  if (IsDiscarded() || !mRestoreState || !mRestoreState->mData) {
#endif
    return;
  }

  CanonicalBrowsingContext* context = aWindow->GetBrowsingContext();
  MOZ_DIAGNOSTIC_ASSERT(!context->IsDiscarded());

  RefPtr<SessionStoreRestoreData> data =
      mRestoreState->mData->FindDataForChild(context);

  if (context->IsTop()) {
    MOZ_DIAGNOSTIC_ASSERT(context == this);

    // We need to wait until the appropriate load event has fired before we
    // can "complete" the restore process, so if we're holding an empty data
    // object, just resolve the promise immediately.
    if (mRestoreState->mData->IsEmpty()) {
      MOZ_DIAGNOSTIC_ASSERT(!data || data->IsEmpty());
      mRestoreState->Resolve();
      ClearRestoreState();
      return;
    }

    // Since we're following load event order, we'll only arrive here for a
    // toplevel context after we've already sent down data for all child frames,
    // so it's safe to clear this reference now. The completion callback below
    // relies on the mData field being null to determine if all requests have
    // been sent out.
    mRestoreState->ClearData();
    MOZ_ALWAYS_SUCCEEDS(SetHasRestoreData(false));
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_req_restore_has_data(
          data ? 1 : 0, (data && data->IsEmpty()) ? 1 : 0)) {
#else
  if (data && !data->IsEmpty()) {
#endif
    auto onTabRestoreComplete = [self = RefPtr{this},
                                 state = RefPtr{mRestoreState}](auto) {
      state->mResolves++;
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_media_cbc3_is_req_restore_done(state->mData ? 1 : 0,
                                            state->mRequests,
                                            state->mResolves)) {
        state->Resolve();
        if (fb_media_cbc3_is_restore_state_match(
                state == self->mRestoreState ? 1 : 0)) {
          self->ClearRestoreState();
        }
      }
#else
      if (!state->mData && state->mRequests == state->mResolves) {
        state->Resolve();
        if (state == self->mRestoreState) {
          self->ClearRestoreState();
        }
      }
#endif
    };

    mRestoreState->mRequests++;

    if (data->CanRestoreInto(aWindow->GetDocumentURI())) {
      if (!aWindow->IsInProcess()) {
        aWindow->SendRestoreTabContent(WrapNotNull(data.get()),
                                       onTabRestoreComplete,
                                       onTabRestoreComplete);
        return;
      }
      data->RestoreInto(context);
    }

    // This must be called both when we're doing an in-process restore, and when
    // we didn't do a restore at all due to a URL mismatch.
    onTabRestoreComplete(true);
  }
}

void CanonicalBrowsingContext::RestoreState::Resolve() {
  MOZ_DIAGNOSTIC_ASSERT(mPromise);
  mPromise->MaybeResolveWithUndefined();
  mPromise = nullptr;
}

nsresult CanonicalBrowsingContext::WriteSessionStorageToSessionStore(
    const nsTArray<SSCacheCopy>& aSesssionStorage, uint32_t aEpoch) {
  nsCOMPtr<nsISessionStoreFunctions> sessionStoreFuncs =
      do_GetService("@mozilla.org/toolkit/sessionstore-functions;1");
  if (!sessionStoreFuncs) {
    return NS_ERROR_FAILURE;
  }

  nsCOMPtr<nsIXPConnectWrappedJS> wrapped =
      do_QueryInterface(sessionStoreFuncs);
  AutoJSAPI jsapi;
  if (!jsapi.Init(wrapped->GetJSObjectGlobal())) {
    return NS_ERROR_FAILURE;
  }

  JS::Rooted<JS::Value> key(jsapi.cx(), Top()->PermanentKey());

  Record<nsCString, Record<nsString, nsString>> storage;
  JS::Rooted<JS::Value> update(jsapi.cx());

  if (!aSesssionStorage.IsEmpty()) {
    SessionStoreUtils::ConstructSessionStorageValues(this, aSesssionStorage,
                                                     storage);
    if (!ToJSValue(jsapi.cx(), storage, &update)) {
      return NS_ERROR_FAILURE;
    }
  } else {
    update.setNull();
  }

  return sessionStoreFuncs->UpdateSessionStoreForStorage(
      Top()->GetEmbedderElement(), this, key, aEpoch, update);
}

void CanonicalBrowsingContext::UpdateSessionStoreSessionStorage(
    const std::function<void()>& aDone) {
  using DataPromise = BackgroundSessionStorageManager::DataPromise;
  BackgroundSessionStorageManager::GetData(
      this, StaticPrefs::browser_sessionstore_dom_storage_limit(),
      /* aClearSessionStoreTimer = */ true)
      ->Then(GetCurrentSerialEventTarget(), __func__,
             [self = RefPtr{this}, aDone, epoch = GetSessionStoreEpoch()](
                 const DataPromise::ResolveOrRejectValue& valueList) {
               if (valueList.IsResolve()) {
                 self->WriteSessionStorageToSessionStore(
                     valueList.ResolveValue(), epoch);
               }
               aDone();
             });
}

/* static */
void CanonicalBrowsingContext::UpdateSessionStoreForStorage(
    uint64_t aBrowsingContextId) {
  RefPtr<CanonicalBrowsingContext> browsingContext = Get(aBrowsingContextId);

  if (!browsingContext) {
    return;
  }

  browsingContext->UpdateSessionStoreSessionStorage([]() {});
}

void CanonicalBrowsingContext::MaybeScheduleSessionStoreUpdate() {
  if (!SessionStorePlatformCollection()) {
    return;
  }

  if (!IsTop()) {
    Top()->MaybeScheduleSessionStoreUpdate();
    return;
  }

  if (IsInBFCache()) {
    return;
  }

  if (mSessionStoreSessionStorageUpdateTimer) {
    return;
  }

  if (!StaticPrefs::browser_sessionstore_debug_no_auto_updates()) {
    auto result = NS_NewTimerWithFuncCallback(
        [](nsITimer*, void* aClosure) {
          auto* context = static_cast<CanonicalBrowsingContext*>(aClosure);
          context->UpdateSessionStoreSessionStorage([]() {});
        },
        this, StaticPrefs::browser_sessionstore_interval(),
        nsITimer::TYPE_ONE_SHOT,
        "CanonicalBrowsingContext::MaybeScheduleSessionStoreUpdate"_ns);

    if (result.isErr()) {
      return;
    }

    mSessionStoreSessionStorageUpdateTimer = result.unwrap();
  }
}

void CanonicalBrowsingContext::CancelSessionStoreUpdate() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_ss_timer_skip(
          mSessionStoreSessionStorageUpdateTimer ? 1 : 0)) {
#else
  if (mSessionStoreSessionStorageUpdateTimer) {
#endif
    mSessionStoreSessionStorageUpdateTimer->Cancel();
    mSessionStoreSessionStorageUpdateTimer = nullptr;
  }
}

void CanonicalBrowsingContext::SetContainerPermissionsPolicy(
    Maybe<PermissionsPolicyInfo>&& aContainerPermissionsPolicyInfo) {
  mContainerPermissionsPolicyInfo = std::move(aContainerPermissionsPolicyInfo);
}

already_AddRefed<CanonicalBrowsingContext>
CanonicalBrowsingContext::GetCrossGroupOpener() const {
  return Get(mCrossGroupOpenerId);
}

void CanonicalBrowsingContext::SetCrossGroupOpenerId(uint64_t aOpenerId) {
  MOZ_DIAGNOSTIC_ASSERT(IsTopContent());
  MOZ_DIAGNOSTIC_ASSERT(mCrossGroupOpenerId == 0,
                        "Can only set CrossGroupOpenerId once");
  mCrossGroupOpenerId = aOpenerId;
}

void CanonicalBrowsingContext::SetCrossGroupOpener(
    CanonicalBrowsingContext* aCrossGroupOpener, ErrorResult& aRv) {
  if (!IsTopContent()) {
    aRv.ThrowNotAllowedError(
        "Can only set crossGroupOpener on toplevel content");
    return;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_cross_group_opener_set(mCrossGroupOpenerId)) {
#else
  if (mCrossGroupOpenerId != 0) {
#endif
    aRv.ThrowNotAllowedError("Can only set crossGroupOpener once");
    return;
  }
  if (!aCrossGroupOpener) {
    aRv.ThrowNotAllowedError("Can't set crossGroupOpener to null");
    return;
  }

  SetCrossGroupOpenerId(aCrossGroupOpener->Id());
}

auto CanonicalBrowsingContext::FindUnloadingHost(uint64_t aChildID)
    -> nsTArray<UnloadingHost>::iterator {
  return std::find_if(
      mUnloadingHosts.begin(), mUnloadingHosts.end(),
      [&](const auto& host) {
#ifdef MOZ_FIREBLOOD_GECKO
        return fb_media_cbc3_is_find_unload_match(host.mChildID, aChildID) != 0;
#else
        return host.mChildID == aChildID;
#endif
      });
}

void CanonicalBrowsingContext::ClearUnloadingHost(uint64_t aChildID) {
  // Notify any callbacks which were waiting for the host to finish unloading
  // that it has.
  auto found = FindUnloadingHost(aChildID);
  if (found != mUnloadingHosts.end()) {
    auto callbacks = std::move(found->mCallbacks);
    mUnloadingHosts.RemoveElementAt(found);
    for (const auto& callback : callbacks) {
      callback();
    }
  }
}

void CanonicalBrowsingContext::StartUnloadingHost(uint64_t aChildID) {
  MOZ_DIAGNOSTIC_ASSERT(FindUnloadingHost(aChildID) == mUnloadingHosts.end());
  mUnloadingHosts.AppendElement(UnloadingHost{aChildID, {}});
}

void CanonicalBrowsingContext::BrowserParentDestroyed(
    BrowserParent* aBrowserParent, bool aAbnormalShutdown) {
  ClearUnloadingHost(aBrowserParent->Manager()->ChildID());

  // Handling specific to when the current BrowserParent has been destroyed.
  if (mCurrentBrowserParent == aBrowserParent) {
    mCurrentBrowserParent = nullptr;

    // If this BrowserParent is for a subframe, attempt to recover from a
    // subframe crash by rendering the subframe crashed page in the embedding
    // content.
    if (aAbnormalShutdown) {
      ShowSubframeCrashedUI(aBrowserParent->GetBrowserBridgeParent());
    }
  }
}

void CanonicalBrowsingContext::ShowSubframeCrashedUI(
    BrowserBridgeParent* aBridge) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_show_crash_skip(
          aBridge ? 1 : 0, IsDiscarded() ? 1 : 0,
          (aBridge && aBridge->CanSend()) ? 1 : 0)) {
#else
  if (!aBridge || IsDiscarded() || !aBridge->CanSend()) {
#endif
    return;
  }

  MOZ_DIAGNOSTIC_ASSERT(!aBridge->GetBrowsingContext() ||
                        aBridge->GetBrowsingContext() == this);

  // There is no longer a current inner window within this
  // BrowsingContext, update the `CurrentInnerWindowId` field to reflect
  // this.
  MOZ_ALWAYS_SUCCEEDS(SetCurrentInnerWindowId(0));

  // The owning process will now be the embedder to render the subframe
  // crashed page, switch ownership back over.
  SetOwnerProcessId(aBridge->Manager()->Manager()->ChildID());
  SetCurrentBrowserParent(aBridge->Manager());

  (void)aBridge->SendSubFrameCrashed();
}

static void LogBFCacheBlockingForDoc(BrowsingContext* aBrowsingContext,
                                     uint32_t aBFCacheCombo, bool aIsSubDoc) {
  if (aIsSubDoc) {
    nsAutoCString uri("[no uri]");
    nsCOMPtr<nsIURI> currentURI =
        aBrowsingContext->Canonical()->GetCurrentURI();
    if (currentURI) {
      uri = currentURI->GetSpecOrDefault();
    }
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug,
            (" ** Blocked for document %s", uri.get()));
  }
  if (aBFCacheCombo & BFCacheStatus::EVENT_HANDLING_SUPPRESSED) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug,
            (" * event handling suppression"));
  }
  if (aBFCacheCombo & BFCacheStatus::SUSPENDED) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * suspended Window"));
  }
  if (aBFCacheCombo & BFCacheStatus::UNLOAD_LISTENER) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * unload listener"));
  }
  if (aBFCacheCombo & BFCacheStatus::REQUEST) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * requests in the loadgroup"));
  }
  if (aBFCacheCombo & BFCacheStatus::ACTIVE_GET_USER_MEDIA) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * GetUserMedia"));
  }
  if (aBFCacheCombo & BFCacheStatus::ACTIVE_PEER_CONNECTION) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * PeerConnection"));
  }
  if (aBFCacheCombo & BFCacheStatus::CONTAINS_EME_CONTENT) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * EME content"));
  }
  if (aBFCacheCombo & BFCacheStatus::CONTAINS_MSE_CONTENT) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * MSE use"));
  }
  if (aBFCacheCombo & BFCacheStatus::HAS_ACTIVE_SPEECH_SYNTHESIS) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * Speech use"));
  }
  if (aBFCacheCombo & BFCacheStatus::HAS_USED_VR) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * used VR"));
  }
  if (aBFCacheCombo & BFCacheStatus::BEFOREUNLOAD_LISTENER) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * beforeunload listener"));
  }
  if (aBFCacheCombo & BFCacheStatus::ACTIVE_LOCK) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * has active Web Locks"));
  }
  if (aBFCacheCombo & BFCacheStatus::PAGE_LOADING) {
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * has page loading"));
  }
}

bool CanonicalBrowsingContext::AllowedInBFCache(
    const Maybe<uint64_t>& aChannelId, nsIURI* aNewURI) {
  if (MOZ_UNLIKELY(MOZ_LOG_TEST(gSHIPBFCacheLog, LogLevel::Debug))) {
    nsAutoCString uri("[no uri]");
    nsCOMPtr<nsIURI> currentURI = GetCurrentURI();
    if (currentURI) {
      uri = currentURI->GetSpecOrDefault();
    }
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, ("Checking %s", uri.get()));
  }

  if (IsInProcess()) {
    return false;
  }

  uint32_t bfcacheCombo = 0;
  if (mRestoreState) {
#ifdef MOZ_FIREBLOOD_GECKO
    bfcacheCombo = fb_media_cbc3_bfcache_combo_or(
        bfcacheCombo, static_cast<uint32_t>(BFCacheStatus::RESTORING));
#else
    bfcacheCombo |= BFCacheStatus::RESTORING;
#endif
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * during session restore"));
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_bfcache_grp_aux(
          static_cast<uint64_t>(Group()->Toplevels().Length()))) {
#else
  if (Group()->Toplevels().Length() > 1) {
#endif
    bfcacheCombo |= BFCacheStatus::NOT_ONLY_TOPLEVEL_IN_BCG;
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug,
            (" * auxiliary BrowsingContexts"));
  }

  // There are not a lot of about:* pages that are allowed to load in
  // subframes, so it's OK to allow those few about:* pages enter BFCache.
  MOZ_ASSERT(IsTop(), "Trying to put a non top level BC into BFCache");

  WindowGlobalParent* wgp = GetCurrentWindowGlobal();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_bfcache_has_uri(
          wgp ? 1 : 0, (wgp && wgp->GetDocumentURI()) ? 1 : 0)) {
#else
  if (wgp && wgp->GetDocumentURI()) {
#endif
    nsCOMPtr<nsIURI> currentURI = wgp->GetDocumentURI();
    // Exempt about:* pages from bfcache, with the exception of about:blank
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc3_is_bfcache_about_block(
            currentURI->SchemeIs("about") ? 1 : 0,
            NS_IsAboutBlankAllowQueryAndFragment(currentURI) ? 1 : 0)) {
#else
    if (currentURI->SchemeIs("about") &&
        !NS_IsAboutBlankAllowQueryAndFragment(currentURI)) {
#endif
      bfcacheCombo |= BFCacheStatus::ABOUT_PAGE;
      MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug, (" * about:* page"));
    }

    if (aNewURI) {
      bool equalUri = false;
      aNewURI->Equals(currentURI, &equalUri);
      if (equalUri) {
        // When loading the same uri, disable bfcache so that
        // nsDocShell::OnNewURI transforms the load to LOAD_NORMAL_REPLACE.
        return false;
      }
    }
  }

  // For telemetry we're collecting all the flags for all the BCs hanging
  // from this top-level BC.
  PreOrderWalk([&](BrowsingContext* aBrowsingContext) {
    WindowGlobalParent* wgp =
        aBrowsingContext->Canonical()->GetCurrentWindowGlobal();
    uint32_t subDocBFCacheCombo = wgp ? wgp->GetBFCacheStatus() : 0;
    if (wgp) {
      const Maybe<uint64_t>& singleChannelId = wgp->GetSingleChannelId();
      if (singleChannelId.isSome()) {
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_media_cbc3_is_bfcache_chan_block(
                singleChannelId.value() == 0 ? 1 : 0,
                aChannelId.isNothing() ? 1 : 0,
                (aChannelId.isSome() &&
                 singleChannelId.value() == aChannelId.value())
                    ? 1
                    : 0)) {
#else
        if (singleChannelId.value() == 0 || aChannelId.isNothing() ||
            singleChannelId.value() != aChannelId.value()) {
#endif
          subDocBFCacheCombo |= BFCacheStatus::REQUEST;
        }
      }
    }

    if (MOZ_UNLIKELY(MOZ_LOG_TEST(gSHIPBFCacheLog, LogLevel::Debug))) {
      LogBFCacheBlockingForDoc(aBrowsingContext, subDocBFCacheCombo,
                               aBrowsingContext != this);
    }

    bfcacheCombo |= subDocBFCacheCombo;
  });

  nsDocShell::ReportBFCacheComboTelemetry(bfcacheCombo);
  if (MOZ_UNLIKELY(MOZ_LOG_TEST(gSHIPBFCacheLog, LogLevel::Debug))) {
    nsAutoCString uri("[no uri]");
    nsCOMPtr<nsIURI> currentURI = GetCurrentURI();
    if (currentURI) {
      uri = currentURI->GetSpecOrDefault();
    }
    MOZ_LOG(gSHIPBFCacheLog, LogLevel::Debug,
            (" +> %s %s be blocked from going into the BFCache", uri.get(),
#ifdef MOZ_FIREBLOOD_GECKO
             fb_media_cbc3_is_bfcache_nonzero(bfcacheCombo) ? "should"
                                                            : "shouldn't"));
#else
             bfcacheCombo == 0 ? "shouldn't" : "should"));
#endif
  }

  if (StaticPrefs::docshell_shistory_bfcache_allow_unload_listeners()) {
#ifdef MOZ_FIREBLOOD_GECKO
    bfcacheCombo = fb_media_cbc3_bfcache_strip_flag(
        bfcacheCombo, static_cast<uint32_t>(BFCacheStatus::UNLOAD_LISTENER));
#else
    bfcacheCombo &= ~BFCacheStatus::UNLOAD_LISTENER;
#endif
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_bfcache_prof_marker(
          bfcacheCombo, profiler_is_collecting_markers() ? 1 : 0)) {
#else
  if (bfcacheCombo != 0 && profiler_is_collecting_markers()) {
#endif
    nsAutoCString uri("[no uri]");
    if (nsCOMPtr<nsIURI> currentURI = GetCurrentURI()) {
      uri = currentURI->GetSpecOrDefault();
    }
    nsCString blockedBy = BFCacheStatusToString(bfcacheCombo);
    PROFILER_MARKER("BFCache not cached", DOM, {}, BFCacheNotCachedMarker, uri,
                    blockedBy);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_cbc3_is_bfcache_allowed(bfcacheCombo) != 0;
#else
  return bfcacheCombo == 0;
#endif
}

struct ClearSiteWalkHistoryData {
  nsIPrincipal* mPrincipal = nullptr;
  bool mShouldClear = false;
};

// static
nsresult CanonicalBrowsingContext::ContainsSameOriginBfcacheEntry(
    SessionHistoryEntry* aEntry, mozilla::dom::BrowsingContext* aBC,
    int32_t /*aChildIndex*/, void* aData) {
  if (!aEntry) {
    return NS_OK;
  }

  nsCOMPtr<nsIPrincipal> entryPrincipal;
  nsresult rv =
      aEntry->GetPartitionedPrincipalToInherit(getter_AddRefs(entryPrincipal));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_bfcache_entry_skip(NS_FAILED(rv) ? 1 : 0,
                                          entryPrincipal ? 1 : 0)) {
#else
  if (NS_FAILED(rv) || !entryPrincipal) {
#endif
    return NS_OK;
  }

  ClearSiteWalkHistoryData* data =
      static_cast<ClearSiteWalkHistoryData*>(aData);
  if (data->mPrincipal->OriginAttributesRef() ==
      entryPrincipal->OriginAttributesRef()) {
    nsCOMPtr<nsIURI> entryURI = aEntry->GetURI();
    if (data->mPrincipal->IsSameOrigin(entryURI)) {
      data->mShouldClear = true;
    } else {
      nsSHistory::WalkHistoryEntries(aEntry, aBC,
                                     ContainsSameOriginBfcacheEntry, aData);
    }
  }
  return NS_OK;
}

// static
nsresult CanonicalBrowsingContext::ClearBfcacheByPrincipal(
    nsIPrincipal* aPrincipal) {
  NS_ENSURE_ARG_POINTER(aPrincipal);
  MOZ_DIAGNOSTIC_ASSERT(XRE_IsParentProcess());

  // Iter through all open tabs by going through all top-level browsing
  // contexts.
  AutoTArray<RefPtr<BrowsingContextGroup>, 32> groups;
  BrowsingContextGroup::GetAllGroups(groups);
  for (auto& browsingContextGroup : groups) {
    for (auto& topLevel : browsingContextGroup->Toplevels()) {
      if (topLevel->IsDiscarded()) {
        continue;
      }

      auto* bc = topLevel->Canonical();
      nsSHistory* sh = static_cast<nsSHistory*>(bc->GetSessionHistory());
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_media_cbc3_is_bfcache_sh_miss(sh ? 1 : 0)) {
#else
      if (!sh) {
#endif
        continue;
      }

      AutoTArray<RefPtr<SessionHistoryEntry>, 4> entriesToDelete;
      // We only need to traverse all top-level history items due to bfcache
      // only caching top level sites and partitioning origins. If an iframe has
      // the same origin, we only want to clear it, if the top level has the
      // same origin.
      for (RefPtr<SessionHistoryEntry>& entry : sh->Entries()) {
        // Determine whether this history entry matches the origin, or contains
        // an iframe with that origin
        ClearSiteWalkHistoryData data;
        data.mPrincipal = aPrincipal;
        CanonicalBrowsingContext::ContainsSameOriginBfcacheEntry(entry, nullptr,
                                                                 0, &data);

#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_media_cbc3_is_sh_evict_match(data.mShouldClear ? 1 : 0)) {
#else
        if (data.mShouldClear) {
#endif
          entriesToDelete.AppendElement(entry);
        }
      }
      for (RefPtr<SessionHistoryEntry>& entry : entriesToDelete) {
        sh->EvictDocumentViewerForEntry(entry);
      }
    }
  }
  return NS_OK;
}

void CanonicalBrowsingContext::SetIsActive(bool aIsActive, ErrorResult& aRv) {
#ifdef DEBUG
  if (MOZ_UNLIKELY(!GetEmbedderElement())) {
    // Cannot check manualactiveness attribute, bug 2043216.
    NS_WARNING("Setting activeness for browsingcontext without embedder");
  } else if (MOZ_UNLIKELY(!ManuallyManagesActiveness())) {
    xpc_DumpJSStack(true, true, false);
    MOZ_ASSERT_UNREACHABLE(
        "Trying to manually manage activeness of a browsing context that isn't "
        "manually managed (see manualactiveness attribute)");
  }
#endif
  SetIsActiveInternal(aIsActive, aRv);
}

void CanonicalBrowsingContext::SetTouchEventsOverride(
    dom::TouchEventsOverride aOverride, ErrorResult& aRv) {
  SetTouchEventsOverrideInternal(aOverride, aRv);
}

void CanonicalBrowsingContext::SetTargetTopLevelLinkClicksToBlank(
    bool aTargetTopLevelLinkClicksToBlank, ErrorResult& aRv) {
  SetTargetTopLevelLinkClicksToBlankInternal(aTargetTopLevelLinkClicksToBlank,
                                             aRv);
}

void CanonicalBrowsingContext::AddPageAwakeRequest() {
  MOZ_ASSERT(IsTop());
  auto count = GetPageAwakeRequestCount();
  MOZ_ASSERT(count < UINT32_MAX);
#ifdef MOZ_FIREBLOOD_GECKO
  (void)SetPageAwakeRequestCount(fb_media_cbc3_is_page_awake_inc(count));
#else
  (void)SetPageAwakeRequestCount(++count);
#endif
}

void CanonicalBrowsingContext::RemovePageAwakeRequest() {
  MOZ_ASSERT(IsTop());
  auto count = GetPageAwakeRequestCount();
  MOZ_ASSERT(count > 0);
#ifdef MOZ_FIREBLOOD_GECKO
  (void)SetPageAwakeRequestCount(fb_media_cbc3_is_page_awake_dec(count));
#else
  (void)SetPageAwakeRequestCount(--count);
#endif
}

void CanonicalBrowsingContext::CloneDocumentTreeInto(
    CanonicalBrowsingContext* aSource, const RemoteType& aRemoteType,
    embedding::PrintData&& aPrintData) {
  NavigationIsolationOptions options;
  options.mRemoteType = aRemoteType;

  mClonePromise =
      ChangeRemoteness(options, /* aPendingSwitchId = */ 0)
          ->Then(
              GetMainThreadSerialEventTarget(), __func__,
              [source = MaybeDiscardedBrowsingContext{aSource},
               data = std::move(aPrintData)](
                  const std::pair<RefPtr<BrowserParent>,
                                  RefPtr<CanonicalBrowsingContext>>& aResult)
                  -> RefPtr<GenericNonExclusivePromise> {
                const auto& [browserParent, browsingContext] = aResult;

                RefPtr<BrowserBridgeParent> bridge =
                    browserParent->GetBrowserBridgeParent();
                return browserParent
                    ->SendCloneDocumentTreeIntoSelf(source, data)
                    ->Then(
                        GetMainThreadSerialEventTarget(), __func__,
                        [bridge](
                            BrowserParent::CloneDocumentTreeIntoSelfPromise::
                                ResolveOrRejectValue&& aValue) {
                          // We're cloning a remote iframe, so we created a
                          // BrowserBridge which makes us register an OOP load
                          // (see Document::OOPChildLoadStarted), even though
                          // this isn't a real load. We call
                          // SendMaybeFireEmbedderLoadEvents here so that we do
                          // register the end of the load (see
                          // Document::OOPChildLoadDone).
                          if (bridge) {
                            (void)bridge->SendMaybeFireEmbedderLoadEvents(
                                EmbedderElementEventType::NoEvent);
                          }
#ifdef MOZ_FIREBLOOD_GECKO
                          if (fb_media_cbc3_is_clone_ok(
                                  aValue.IsResolve() ? 1 : 0,
                                  (aValue.IsResolve() && aValue.ResolveValue())
                                      ? 1
                                      : 0)) {
#else
                          if (aValue.IsResolve() && aValue.ResolveValue()) {
#endif
                            return GenericNonExclusivePromise::CreateAndResolve(
                                true, __func__);
                          }
                          return GenericNonExclusivePromise::CreateAndReject(
                              NS_ERROR_FAILURE, __func__);
                        });
              },
              [](nsresult aRv) -> RefPtr<GenericNonExclusivePromise> {
                NS_WARNING(
                    nsPrintfCString("Remote clone failed: %x\n", unsigned(aRv))
                        .get());
                return GenericNonExclusivePromise::CreateAndReject(
                    NS_ERROR_FAILURE, __func__);
              });

  mClonePromise->Then(
      GetMainThreadSerialEventTarget(), __func__,
      [self = RefPtr{this}]() { self->mClonePromise = nullptr; });
}

bool CanonicalBrowsingContext::StartApzAutoscroll(float aAnchorX,
                                                  float aAnchorY,
                                                  nsViewID aScrollId,
                                                  uint32_t aPresShellId) {
  nsCOMPtr<nsIWidget> widget;
  mozilla::layers::LayersId layersId{0};

  if (IsInProcess()) {
    nsCOMPtr<nsPIDOMWindowOuter> outer = GetDOMWindow();
    if (!outer) {
      return false;
    }

    widget = widget::WidgetUtils::DOMWindowToWidget(outer);
    if (widget) {
      layersId = widget->GetRootLayerTreeId();
    }
  } else {
    RefPtr<BrowserParent> parent = GetBrowserParent();
    if (!parent) {
      return false;
    }

    widget = parent->GetWidget();
    layersId = parent->GetLayersId();
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_apz_widget_bad(
          widget ? 1 : 0,
          (widget && widget->AsyncPanZoomEnabled()) ? 1 : 0)) {
#else
  if (!widget || !widget->AsyncPanZoomEnabled()) {
#endif
    return false;
  }

  // The anchor coordinates that are passed in are relative to the origin of the
  // screen, but we are sending them to APZ which only knows about coordinates
  // relative to the widget, so convert them accordingly.
  const LayoutDeviceIntPoint anchor =
      RoundedToInt(LayoutDevicePoint(aAnchorX, aAnchorY)) -
      widget->WidgetToScreenOffset();

  mozilla::layers::ScrollableLayerGuid guid(layersId, aPresShellId, aScrollId);

  widget->StartAsyncAutoscroll(
      ViewAs<ScreenPixel>(
          anchor, PixelCastJustification::LayoutDeviceIsScreenForBounds),
      guid);
  return true;
}

void CanonicalBrowsingContext::StopApzAutoscroll(nsViewID aScrollId,
                                                 uint32_t aPresShellId) {
  nsCOMPtr<nsIWidget> widget;
  mozilla::layers::LayersId layersId{0};

  if (IsInProcess()) {
    nsCOMPtr<nsPIDOMWindowOuter> outer = GetDOMWindow();
    if (!outer) {
      return;
    }

    widget = widget::WidgetUtils::DOMWindowToWidget(outer);
    if (widget) {
      layersId = widget->GetRootLayerTreeId();
    }
  } else {
    RefPtr<BrowserParent> parent = GetBrowserParent();
    if (!parent) {
      return;
    }

    widget = parent->GetWidget();
    layersId = parent->GetLayersId();
  }

  if (!widget || !widget->AsyncPanZoomEnabled()) {
    return;
  }

  mozilla::layers::ScrollableLayerGuid guid(layersId, aPresShellId, aScrollId);
  widget->StopAsyncAutoscroll(guid);
}

already_AddRefed<nsISHEntry>
CanonicalBrowsingContext::GetMostRecentLoadingSessionHistoryEntry() {
  if (mLoadingEntries.IsEmpty()) {
    return nullptr;
  }

  RefPtr<SessionHistoryEntry> entry = mLoadingEntries.LastElement().mEntry;
  return entry.forget();
}

already_AddRefed<BounceTrackingState>
CanonicalBrowsingContext::GetBounceTrackingState() {
  if (!mWebProgress) {
    return nullptr;
  }
  return mWebProgress->GetBounceTrackingState();
}

already_AddRefed<nsIScopedPrefs> CanonicalBrowsingContext::GetScopedPrefs() {
  return do_AddRef(Top()->mScopedPrefs);
}

bool CanonicalBrowsingContext::CanOpenModalPicker() {
  if (!mozilla::StaticPrefs::browser_disable_pickers_background_tabs()) {
    return true;
  }

  // Alway allows to open picker from chrome.
  if (IsChrome()) {
    return true;
  }

  if (!IsActive()) {
    return false;
  }

  mozilla::dom::Element* topFrameElement = GetTopFrameElement();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_picker_hidden_ext(
          mozilla::StaticPrefs::
                  browser_disable_pickers_in_hidden_extension_pages()
              ? 1
              : 0,
          Windowless() ? 1 : 0)) {
    WindowGlobalParent* wgp = GetCurrentWindowGlobal();
    if (fb_media_cbc3_is_picker_addon_ok(
            wgp ? 1 : 0,
            (wgp && BasePrincipal::Cast(wgp->DocumentPrincipal())->AddonPolicy())
                ? 1
                : 0)) {
      // This may be a HiddenExtensionPage, e.g. an extension background page.
      return true;
    }
  }

  RefPtr<Document> chromeDoc = TopCrossChromeBoundary()->GetExtantDocument();
  if (fb_media_cbc3_is_picker_chrome_unfocus(
          chromeDoc ? 1 : 0,
          (chromeDoc && chromeDoc->HasFocus(mozilla::IgnoreErrors())) ? 1
                                                                      : 0)) {
#else
  if (!mozilla::StaticPrefs::
          browser_disable_pickers_in_hidden_extension_pages() &&
      Windowless()) {
    WindowGlobalParent* wgp = GetCurrentWindowGlobal();
    if (wgp && BasePrincipal::Cast(wgp->DocumentPrincipal())->AddonPolicy()) {
      // This may be a HiddenExtensionPage, e.g. an extension background page.
      return true;
    }
  }

  RefPtr<Document> chromeDoc = TopCrossChromeBoundary()->GetExtantDocument();
  if (!chromeDoc || !chromeDoc->HasFocus(mozilla::IgnoreErrors())) {
#endif
    return false;
  }

  // Only allow web content to open a picker when it has focus. For example, if
  // the focus is on the URL bar, web content cannot open a picker, even if it
  // is the foreground tab.
  // topFrameElement may be a <browser> embedded in another <browser>. In that
  // case, verify that the full chain of <browser> elements has focus.
  while (topFrameElement) {
    RefPtr<Document> doc = topFrameElement->OwnerDoc();
    if (doc->GetActiveElement() != topFrameElement) {
      return false;
    }
    topFrameElement = doc->GetBrowsingContext()->GetTopFrameElement();
    // Eventually topFrameElement == nullptr, implying that we have reached the
    // top browser window (and chromeDoc == doc).
  }
  return true;
}

bool CanonicalBrowsingContext::ShouldEnforceParentalControls() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbc3_is_parental_always(
          StaticPrefs::security_restrict_to_adults_always() ? 1 : 0)) {
#else
  if (StaticPrefs::security_restrict_to_adults_always()) {
#endif
    return true;
  }
  if (StaticPrefs::security_restrict_to_adults_respect_platform()) {
    bool enabled;
    nsCOMPtr<nsIParentalControlsService> pcs =
        do_CreateInstance("@mozilla.org/parental-controls-service;1");
    nsresult rv = pcs->GetParentalControlsEnabled(&enabled);
    if (NS_FAILED(rv)) {
      return false;
    }
    return enabled;
  }
  return false;
}

// https://html.spec.whatwg.org/#concept-internal-location-ancestor-origin-objects-list
// Creates the internal ancestor origins list (we store it on a canonical
// browsing context). `aThisDocumentPrincipal` represents the origin for the
// document who we are computing the list for, and
// `aFrameReferrerPolicyAttribute` is the referrer policy attribute on the frame
// that hosts the document.
// For normal navigations `aFrameReferrerPolicyAttribute` will have been
// snapshotted at a spec-appropriate time and passed in here, whereas
// about:blank can read the attribute directly without the attribute having time
// to change which makes the timing consistent with "normal" documents and for
// about:blank this happens in `ContentParent::RecvUpdateAncestorOriginsList`.
void CanonicalBrowsingContext::CreateRedactedAncestorOriginsList(
    nsIPrincipal* aThisDocumentPrincipal,
    ReferrerPolicy aFrameReferrerPolicyAttribute) {
  MOZ_DIAGNOSTIC_ASSERT(aThisDocumentPrincipal);
  nsTArray<nsCOMPtr<nsIPrincipal>> ancestorPrincipals;
  // 4. if parentDoc is null, then return output
  CanonicalBrowsingContext* parent = GetParent();
  if (!parent) {
    mPossiblyRedactedAncestorOriginsList = std::move(ancestorPrincipals);
    return;
  }

  // 7. Let ancestorOrigins be parentLocation's internal ancestor origin objects
  // list.
  const Span<const nsCOMPtr<nsIPrincipal>> parentAncestorOriginsList =
      parent->GetPossiblyRedactedAncestorOriginsList();

  // 8. Let container be innerDoc's node navigable's container.
  WindowGlobalParent* ancestorWGP = GetParentWindowContext();

  // 10. If container is an iframe element, then set referrerPolicy to
  // container's referrerpolicy attribute's state's corresponding keyword.
  // Note: becomes the empty string if there is none
  auto referrerPolicy = aFrameReferrerPolicyAttribute;

  // 11. Let masked be false.
  bool masked = false;

  if (referrerPolicy == ReferrerPolicy::No_referrer) {
    // 12. If referrerPolicy is "no-referrer", then set masked to true.
    masked = true;
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_media_cbc3_is_redacted_same_origin_mask(
                 referrerPolicy == ReferrerPolicy::Same_origin ? 1 : 0,
                 ancestorWGP->DocumentPrincipal()->Equals(
                     aThisDocumentPrincipal)
                     ? 1
                     : 0)) {
#else
  } else if (referrerPolicy == ReferrerPolicy::Same_origin &&
             !ancestorWGP->DocumentPrincipal()->Equals(
                 aThisDocumentPrincipal)) {
#endif
    // 13. Otherwise, if referrerPolicy is "same-origin" and parentDoc's
    // origin is not same origin with innerDoc's origin, then set masked to
    // true.
    masked = true;
  }

  if (masked) {
    // 14. If masked is true, then append a new opaque origin to output.
    ancestorPrincipals.AppendElement(nullptr);
  } else {
    // 15. Otherwise, append parentDoc's origin to output.
    auto* principal = ancestorWGP->DocumentPrincipal();
    // when we serialize a "null principal", we leak information. Represent
    // them as actual nullptr instead.
    ancestorPrincipals.AppendElement(
        principal->GetIsNullPrincipal() ? nullptr : principal);
  }

  // 16. For each ancestorOrigin of ancestorOrigins:
  for (const auto& ancestorOrigin : parentAncestorOriginsList) {
    // 16.1 if masked is true
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cbc3_is_redacted_anc_mask(
            masked ? 1 : 0, ancestorOrigin ? 1 : 0,
            (ancestorOrigin &&
             ancestorOrigin->Equals(ancestorWGP->DocumentPrincipal()))
                ? 1
                : 0)) {
#else
    if (masked && ancestorOrigin &&
        ancestorOrigin->Equals(ancestorWGP->DocumentPrincipal())) {
#endif
      //  16.1.1. If ancestorOrigin is same origin with parentDoc's origin, then
      //  append a new opaque origin to output.
      ancestorPrincipals.AppendElement(nullptr);
    } else {
      // 16.1.2. Otherwise, append ancestorOrigin to output and set masked to
      // false. or 16.2. Otherwise, append ancestorOrigin to output.
      ancestorPrincipals.AppendElement(ancestorOrigin);
      masked = false;
    }
  }

  // 17. Return output.
  // Only we don't return it. We're in the parent process.
  mPossiblyRedactedAncestorOriginsList = std::move(ancestorPrincipals);
}

Span<const nsCOMPtr<nsIPrincipal>>
CanonicalBrowsingContext::GetPossiblyRedactedAncestorOriginsList() const {
  return mPossiblyRedactedAncestorOriginsList;
}

void CanonicalBrowsingContext::SetPossiblyRedactedAncestorOriginsList(
    nsTArray<nsCOMPtr<nsIPrincipal>> aAncestorOriginsList) {
  mPossiblyRedactedAncestorOriginsList = std::move(aAncestorOriginsList);
}

void CanonicalBrowsingContext::SetEmbedderFrameReferrerPolicy(
    ReferrerPolicy aPolicy) {
  mEmbedderFrameReferrerPolicy = aPolicy;
}

already_AddRefed<net::DocumentLoadListener>
CanonicalBrowsingContext::GetCurrentLoad() {
  return do_AddRef(this->mCurrentLoad);
}

NS_IMPL_CYCLE_COLLECTION_CLASS(CanonicalBrowsingContext)

NS_IMPL_CYCLE_COLLECTION_UNLINK_BEGIN_INHERITED(CanonicalBrowsingContext,
                                                BrowsingContext)
  tmp->mPermanentKey.setNull();
  if (tmp->mSessionHistory) {
    tmp->mSessionHistory->SetBrowsingContext(nullptr);
  }
  NS_IMPL_CYCLE_COLLECTION_UNLINK(mSessionHistory, mCurrentBrowserParent,
                                  mWebProgress,
                                  mSessionStoreSessionStorageUpdateTimer)
NS_IMPL_CYCLE_COLLECTION_UNLINK_END

NS_IMPL_CYCLE_COLLECTION_TRAVERSE_BEGIN_INHERITED(CanonicalBrowsingContext,
                                                  BrowsingContext)
  NS_IMPL_CYCLE_COLLECTION_TRAVERSE(mSessionHistory, mCurrentBrowserParent,
                                    mWebProgress,
                                    mSessionStoreSessionStorageUpdateTimer)
NS_IMPL_CYCLE_COLLECTION_TRAVERSE_END

NS_IMPL_CYCLE_COLLECTION_TRACE_BEGIN_INHERITED(CanonicalBrowsingContext,
                                               BrowsingContext)
  NS_IMPL_CYCLE_COLLECTION_TRACE_JS_MEMBER_CALLBACK(mPermanentKey)
NS_IMPL_CYCLE_COLLECTION_TRACE_END

NS_IMPL_ADDREF_INHERITED(CanonicalBrowsingContext, BrowsingContext)
NS_IMPL_RELEASE_INHERITED(CanonicalBrowsingContext, BrowsingContext)

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(CanonicalBrowsingContext)
NS_INTERFACE_MAP_END_INHERITING(BrowsingContext)

}  // namespace mozilla::dom
