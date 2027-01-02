/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsBrowserStatusFilter.h"
#include "nsITimer.h"
#include "nsString.h"
#include "nsThreadUtils.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

//-----------------------------------------------------------------------------
// nsBrowserStatusFilter <public>
//-----------------------------------------------------------------------------

nsBrowserStatusFilter::nsBrowserStatusFilter(bool aDisableStateChangeFilters)
    : mTarget(GetMainThreadSerialEventTarget()),
      mCurProgress(0),
      mMaxProgress(0),
      mCurrentPercentage(0),
      mStatusIsDirty(true),
      mIsLoadingDocument(false),
      mDelayedStatus(false),
      mDelayedProgress(false),
      mDisableStateChangeFilters(aDisableStateChangeFilters) {}

nsBrowserStatusFilter::~nsBrowserStatusFilter() {
  if (mTimer) {
    mTimer->Cancel();
  }
}

//-----------------------------------------------------------------------------
// nsBrowserStatusFilter::nsISupports
//-----------------------------------------------------------------------------

NS_IMPL_CYCLE_COLLECTION_WEAK(nsBrowserStatusFilter, mListener, mTarget)

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(nsBrowserStatusFilter)
  NS_INTERFACE_MAP_ENTRY(nsIWebProgress)
  NS_INTERFACE_MAP_ENTRY(nsIWebProgressListener)
  NS_INTERFACE_MAP_ENTRY(nsIWebProgressListener2)
  NS_INTERFACE_MAP_ENTRY(nsISupportsWeakReference)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIWebProgress)
NS_INTERFACE_MAP_END

NS_IMPL_CYCLE_COLLECTING_ADDREF(nsBrowserStatusFilter)
NS_IMPL_CYCLE_COLLECTING_RELEASE(nsBrowserStatusFilter)

//-----------------------------------------------------------------------------
// nsBrowserStatusFilter::nsIWebProgress
//-----------------------------------------------------------------------------

NS_IMETHODIMP
nsBrowserStatusFilter::AddProgressListener(nsIWebProgressListener* aListener,
                                           uint32_t /*aNotifyMask*/) {
  mListener = aListener;
  return NS_OK;
}

NS_IMETHODIMP
nsBrowserStatusFilter::RemoveProgressListener(
    nsIWebProgressListener* aListener) {
  if (aListener == mListener) {
    mListener = nullptr;
  }
  return NS_OK;
}

NS_IMETHODIMP
nsBrowserStatusFilter::GetBrowsingContextXPCOM(
    mozilla::dom::BrowsingContext** /*aResult*/) {
  MOZ_ASSERT_UNREACHABLE("nsBrowserStatusFilter::GetBrowsingContextXPCOM");
  return NS_ERROR_NOT_IMPLEMENTED;
}

mozilla::dom::BrowsingContext* nsBrowserStatusFilter::GetBrowsingContext() {
  MOZ_ASSERT_UNREACHABLE("nsBrowserStatusFilter::GetBrowsingContext");
  return nullptr;
}

NS_IMETHODIMP
nsBrowserStatusFilter::GetDOMWindow(mozIDOMWindowProxy** /*aResult*/) {
  MOZ_ASSERT_UNREACHABLE("nsBrowserStatusFilter::GetDOMWindow");
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsBrowserStatusFilter::GetIsTopLevel(bool* aIsTopLevel) {
  *aIsTopLevel = false;
  MOZ_ASSERT_UNREACHABLE("nsBrowserStatusFilter::GetIsTopLevel");
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsBrowserStatusFilter::GetIsLoadingDocument(bool* /*aIsLoadingDocument*/) {
  MOZ_ASSERT_UNREACHABLE("nsBrowserStatusFilter::GetIsLoadingDocument");
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsBrowserStatusFilter::GetLoadType(uint32_t* aLoadType) {
  *aLoadType = 0;
  MOZ_ASSERT_UNREACHABLE("nsBrowserStatusFilter::GetLoadType");
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsBrowserStatusFilter::GetTarget(nsIEventTarget** aTarget) {
  nsCOMPtr<nsIEventTarget> target = mTarget;
  target.forget(aTarget);
  return NS_OK;
}

NS_IMETHODIMP
nsBrowserStatusFilter::SetTarget(nsIEventTarget* aTarget) {
  mTarget = aTarget;
  return NS_OK;
}

//-----------------------------------------------------------------------------
// nsBrowserStatusFilter::nsIWebProgressListener
//-----------------------------------------------------------------------------

NS_IMETHODIMP
nsBrowserStatusFilter::OnStateChange(nsIWebProgress* aWebProgress,
                                     nsIRequest* aRequest, uint32_t aStateFlags,
                                     nsresult aStatus) {
  if (!mListener) {
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  int32_t stateKind =
      fb_media_statf_state_kind(aStateFlags, STATE_START, STATE_STOP);
  if (stateKind == 1) {
    // Reset members on beginning of document loading, but we don't want
    // subframe document loading followed by the root document loading
    // resets members accidentally, so for non-toplevel load we check if
    // there hasn't been a document load started.
    if (fb_media_statf_is_start_doc(aStateFlags, STATE_START,
                                    STATE_IS_DOCUMENT) != 0) {
      bool isTopLevel = false;
      aWebProgress->GetIsTopLevel(&isTopLevel);
      if (fb_media_statf_should_reset(mIsLoadingDocument ? 1 : 0,
                                      isTopLevel ? 1 : 0) != 0) {
        ResetMembers();
      }
      mIsLoadingDocument = true;
    }
  } else if (stateKind == 2) {
#else
  if (aStateFlags & STATE_START) {
    // Reset members on beginning of document loading, but we don't want
    // subframe document loading followed by the root document loading
    // resets members accidentally, so for non-toplevel load we check if
    // there hasn't been a document load started.
    if (aStateFlags & STATE_IS_DOCUMENT) {
      bool isTopLevel = false;
      aWebProgress->GetIsTopLevel(&isTopLevel);
      if (!mIsLoadingDocument || isTopLevel) {
        ResetMembers();
      }
      mIsLoadingDocument = true;
    }
  } else if (aStateFlags & STATE_STOP) {
#endif
    // Flush pending status / progress update during document loading.
    if (mIsLoadingDocument) {
      bool isLoadingDocument = true;
      aWebProgress->GetIsLoadingDocument(&isLoadingDocument);
      mIsLoadingDocument &= isLoadingDocument;

      if (mTimer) {
        mTimer->Cancel();
        CallDelayedProgressListeners();

        // CallDelayedProgressListeners() may trigger OnStatusChange and/or
        // OnProgressChange handlers, which can run JS and may even call
        // RemoveProgressListener.
        if (!mListener) {
          return NS_OK;
        }
      }
    }
  } else {
    // No need to forward this state change.
    return NS_OK;
  }

  // Only notify listener for STATE_IS_NETWORK or STATE_IS_REDIRECTED_DOCUMENT
  // unless mDisableStateChangeFilters is set.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_statf_should_notify(mDisableStateChangeFilters ? 1 : 0,
                                   aStateFlags, STATE_IS_NETWORK,
                                   STATE_IS_REDIRECTED_DOCUMENT) != 0) {
#else
  if (mDisableStateChangeFilters || aStateFlags & STATE_IS_NETWORK ||
      aStateFlags & STATE_IS_REDIRECTED_DOCUMENT) {
#endif
    nsCOMPtr<nsIWebProgressListener> listener = mListener;
    return listener->OnStateChange(aWebProgress, aRequest, aStateFlags,
                                   aStatus);
  }

  return NS_OK;
}

NS_IMETHODIMP
nsBrowserStatusFilter::OnProgressChange(nsIWebProgress* /*aWebProgress*/,
                                        nsIRequest* /*aRequest*/,
                                        int32_t /*aCurSelfProgress*/,
                                        int32_t /*aMaxSelfProgress*/,
                                        int32_t aCurTotalProgress,
                                        int32_t aMaxTotalProgress) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sf_no_listener(mListener ? 1 : 0) != 0) {
#else
  if (!mListener) {
#endif
    return NS_OK;
  }

  //
  // limit frequency of calls to OnProgressChange
  //

  mCurProgress = (int64_t)aCurTotalProgress;
  mMaxProgress = (int64_t)aMaxTotalProgress;

  if (mDelayedProgress) {
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sf_needs_progress_update(mDelayedStatus ? 1 : 0) != 0) {
#else
  if (!mDelayedStatus) {
#endif
    MaybeSendProgress();
    StartDelayTimer();
  }

  mDelayedProgress = true;

  return NS_OK;
}

NS_IMETHODIMP
nsBrowserStatusFilter::OnLocationChange(nsIWebProgress* aWebProgress,
                                        nsIRequest* aRequest, nsIURI* aLocation,
                                        uint32_t aFlags) {
  if (!mListener) {
    return NS_OK;
  }

  nsCOMPtr<nsIWebProgressListener> listener = mListener;
  return listener->OnLocationChange(aWebProgress, aRequest, aLocation, aFlags);
}

NS_IMETHODIMP
nsBrowserStatusFilter::OnStatusChange(nsIWebProgress* /*aWebProgress*/,
                                      nsIRequest* /*aRequest*/,
                                      nsresult /*aStatus*/,
                                      const char16_t* aMessage) {
  if (!mListener) {
    return NS_OK;
  }

  //
  // limit frequency of calls to OnStatusChange
  //
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sf_should_mark_dirty(mStatusIsDirty ? 1 : 0,
                                    mCurrentStatusMsg.Equals(aMessage) ? 1 : 0) !=
      0) {
#else
  if (mStatusIsDirty || !mCurrentStatusMsg.Equals(aMessage)) {
#endif
    mStatusIsDirty = true;
    mStatusMsg = aMessage;
  }

  if (mDelayedStatus) {
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sf_needs_status_update(mDelayedProgress ? 1 : 0) != 0) {
#else
  if (!mDelayedProgress) {
#endif
    MaybeSendStatus();
    StartDelayTimer();
  }

  mDelayedStatus = true;

  return NS_OK;
}

NS_IMETHODIMP
nsBrowserStatusFilter::OnSecurityChange(nsIWebProgress* aWebProgress,
                                        nsIRequest* aRequest, uint32_t aState) {
  if (!mListener) {
    return NS_OK;
  }

  nsCOMPtr<nsIWebProgressListener> listener = mListener;
  return listener->OnSecurityChange(aWebProgress, aRequest, aState);
}

NS_IMETHODIMP
nsBrowserStatusFilter::OnContentBlockingEvent(nsIWebProgress* aWebProgress,
                                              nsIRequest* aRequest,
                                              uint32_t aEvent) {
  if (!mListener) {
    return NS_OK;
  }

  nsCOMPtr<nsIWebProgressListener> listener = mListener;
  return listener->OnContentBlockingEvent(aWebProgress, aRequest, aEvent);
}

//-----------------------------------------------------------------------------
// nsBrowserStatusFilter::nsIWebProgressListener2
//-----------------------------------------------------------------------------
NS_IMETHODIMP
nsBrowserStatusFilter::OnProgressChange64(nsIWebProgress* aWebProgress,
                                          nsIRequest* aRequest,
                                          int64_t aCurSelfProgress,
                                          int64_t aMaxSelfProgress,
                                          int64_t aCurTotalProgress,
                                          int64_t aMaxTotalProgress) {
  // XXX truncates 64-bit to 32-bit
#ifdef MOZ_FIREBLOOD_GECKO
  return OnProgressChange(aWebProgress, aRequest,
                          fb_media_sf_trunc_i32(aCurSelfProgress),
                          fb_media_sf_trunc_i32(aMaxSelfProgress),
                          fb_media_sf_trunc_i32(aCurTotalProgress),
                          fb_media_sf_trunc_i32(aMaxTotalProgress));
#else
  return OnProgressChange(aWebProgress, aRequest, (int32_t)aCurSelfProgress,
                          (int32_t)aMaxSelfProgress, (int32_t)aCurTotalProgress,
                          (int32_t)aMaxTotalProgress);
#endif
}

NS_IMETHODIMP
nsBrowserStatusFilter::OnRefreshAttempted(nsIWebProgress* aWebProgress,
                                          nsIURI* aUri, uint32_t aDelay,
                                          bool aSameUri, bool* allowRefresh) {
  nsCOMPtr<nsIWebProgressListener2> listener = do_QueryInterface(mListener);
  if (!listener) {
    *allowRefresh = true;
    return NS_OK;
  }

  return listener->OnRefreshAttempted(aWebProgress, aUri, aDelay, aSameUri,
                                      allowRefresh);
}

//-----------------------------------------------------------------------------
// nsBrowserStatusFilter <private>
//-----------------------------------------------------------------------------

void nsBrowserStatusFilter::ResetMembers() {
  mMaxProgress = 0;
  mCurProgress = 0;
  mCurrentPercentage = 0;
  mStatusIsDirty = true;
  // We don't reset mIsLoadingDocument here.
  // It's controlled by OnStateChange based on webProgress states.
}

void nsBrowserStatusFilter::MaybeSendProgress() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_statf_progress_invalid(mCurProgress, mMaxProgress) != 0) {
    return;
  }

  // check our percentage
  int32_t percentage = fb_media_statf_progress_pct(mCurProgress, mMaxProgress);

  // The progress meter only updates for increases greater than 3 percent
  if (fb_media_statf_pct_advanced(percentage, mCurrentPercentage) != 0) {
#else
  if (mCurProgress > mMaxProgress || mCurProgress <= 0) {
    return;
  }

  // check our percentage
  int32_t percentage = (int32_t)double(mCurProgress) * 100 / mMaxProgress;

  // The progress meter only updates for increases greater than 3 percent
  if (percentage > (mCurrentPercentage + 3)) {
#endif
    mCurrentPercentage = percentage;
    // XXX truncates 64-bit to 32-bit
    nsCOMPtr<nsIWebProgressListener> listener = mListener;
    listener->OnProgressChange(nullptr, nullptr, 0, 0, (int32_t)mCurProgress,
                               (int32_t)mMaxProgress);
  }
}

void nsBrowserStatusFilter::MaybeSendStatus() {
  if (mStatusIsDirty) {
    nsCOMPtr<nsIWebProgressListener> listener = mListener;
    listener->OnStatusChange(nullptr, nullptr, NS_OK, mStatusMsg.get());
    mCurrentStatusMsg = mStatusMsg;
    mStatusIsDirty = false;
  }
}

nsresult nsBrowserStatusFilter::StartDelayTimer() {
  NS_ASSERTION(!DelayInEffect(), "delay should not be in effect");

  return NS_NewTimerWithFuncCallback(getter_AddRefs(mTimer), TimeoutHandler,
                                     this, 160, nsITimer::TYPE_ONE_SHOT,
                                     "nsBrowserStatusFilter::TimeoutHandler"_ns,
                                     mTarget);
}

void nsBrowserStatusFilter::CallDelayedProgressListeners() {
  mTimer = nullptr;

  if (!mListener) {
    return;
  }

  if (mDelayedStatus) {
    mDelayedStatus = false;
    MaybeSendStatus();
  }

  if (mDelayedProgress) {
    mDelayedProgress = false;
    if (mListener) {
      MaybeSendProgress();
    }
  }
}

void nsBrowserStatusFilter::TimeoutHandler(nsITimer* /*aTimer*/,
                                           void* aClosure) {
  RefPtr self = static_cast<nsBrowserStatusFilter*>(aClosure);
  if (!self) {
    NS_ERROR("no self");
    return;
  }

  self->CallDelayedProgressListeners();
}

NS_IMETHODIMP
nsBrowserStatusFilter::GetDocumentRequest(nsIRequest** aRequest) {
  *aRequest = nullptr;
  return NS_ERROR_NOT_IMPLEMENTED;
}
