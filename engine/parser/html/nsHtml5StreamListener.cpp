/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5StreamListener.h"

#include "nsHtml5StreamParserReleaser.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ADDREF(nsHtml5StreamListener)
NS_IMPL_RELEASE(nsHtml5StreamListener)

NS_INTERFACE_MAP_BEGIN(nsHtml5StreamListener)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIRequestObserver)
  NS_INTERFACE_MAP_ENTRY(nsIRequestObserver)
  NS_INTERFACE_MAP_ENTRY(nsIStreamListener)
  NS_INTERFACE_MAP_ENTRY(nsIThreadRetargetableStreamListener)
NS_INTERFACE_MAP_END

nsHtml5StreamListener::nsHtml5StreamListener(nsHtml5StreamParser* aDelegate)
    : mDelegateMonitor("nsHtml5StreamListener mDelegateMonitor"),
      mDelegate(aDelegate) {
  MOZ_ASSERT(aDelegate, "Must have delegate");
  aDelegate->AddRef();
}

nsHtml5StreamListener::~nsHtml5StreamListener() { DropDelegateImpl(); }

void nsHtml5StreamListener::DropDelegate() {
  MOZ_ASSERT(NS_IsMainThread(),
             "Must not call DropDelegate from non-main threads.");
  DropDelegateImpl();
}

void nsHtml5StreamListener::DropDelegateImpl() {
  mozilla::ReentrantMonitorAutoEnter autoEnter(mDelegateMonitor);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hsl_has_delegate_drop(mDelegate ? 1u : 0u) != 0u) {
    nsCOMPtr<nsIRunnable> releaser = new nsHtml5StreamParserReleaser(mDelegate);
    if (fb_xpcom_hsl_dispatch_failed(
            static_cast<uint32_t>(mDelegate.load()->DispatchToMain(releaser.forget()))) != 0u) {
      NS_WARNING("Failed to dispatch releaser event.");
    }
    mDelegate = nullptr;
  }
#else
  if (mDelegate) {
    nsCOMPtr<nsIRunnable> releaser = new nsHtml5StreamParserReleaser(mDelegate);
    if (NS_FAILED(mDelegate.load()->DispatchToMain(releaser.forget()))) {
      NS_WARNING("Failed to dispatch releaser event.");
    }
    mDelegate = nullptr;
  }
#endif
}

nsHtml5StreamParser* nsHtml5StreamListener::GetDelegate() {
  MOZ_ASSERT(NS_IsMainThread(), "Wrong thread!");
  // Since this can be called only on the main
  // thread and DropDelegate() can only be called on the main thread
  // it's OK that the monitor here doesn't protect the use of the
  // return value.
  return mDelegate;
}

NS_IMETHODIMP
nsHtml5StreamListener::CheckListenerChain() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (MOZ_UNLIKELY(fb_xpcom_hsl_check_chain_missing(mDelegate ? 1u : 0u) != 0u)) {
#else
  if (MOZ_UNLIKELY(!mDelegate)) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }
  return NS_OK;
}

NS_IMETHODIMP
nsHtml5StreamListener::OnStartRequest(nsIRequest* aRequest) {
  mozilla::ReentrantMonitorAutoEnter autoEnter(mDelegateMonitor);
#ifdef MOZ_FIREBLOOD_GECKO
  if (MOZ_UNLIKELY(fb_xpcom_hsl_start_missing(mDelegate ? 1u : 0u) != 0u)) {
#else
  if (MOZ_UNLIKELY(!mDelegate)) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }
  return mDelegate.load()->OnStartRequest(aRequest);
}

NS_IMETHODIMP
nsHtml5StreamListener::OnStopRequest(nsIRequest* aRequest, nsresult aStatus) {
  mozilla::ReentrantMonitorAutoEnter autoEnter(mDelegateMonitor);
#ifdef MOZ_FIREBLOOD_GECKO
  if (MOZ_UNLIKELY(fb_xpcom_hsl_stop_missing(mDelegate ? 1u : 0u) != 0u)) {
#else
  if (MOZ_UNLIKELY(!mDelegate)) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }
  return mDelegate.load()->OnStopRequest(aRequest, aStatus, autoEnter);
}

NS_IMETHODIMP
nsHtml5StreamListener::OnDataAvailable(nsIRequest* aRequest,
                                       nsIInputStream* aInStream,
                                       uint64_t aSourceOffset,
                                       uint32_t aLength) {
  mozilla::ReentrantMonitorAutoEnter autoEnter(mDelegateMonitor);
#ifdef MOZ_FIREBLOOD_GECKO
  if (MOZ_UNLIKELY(fb_xpcom_hsl_data_missing(mDelegate ? 1u : 0u) != 0u)) {
#else
  if (MOZ_UNLIKELY(!mDelegate)) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }
  return mDelegate.load()->OnDataAvailable(aRequest, aInStream, aSourceOffset,
                                           aLength);
}

NS_IMETHODIMP
nsHtml5StreamListener::OnDataFinished(nsresult aStatus) {
  mozilla::ReentrantMonitorAutoEnter autoEnter(mDelegateMonitor);

#ifdef MOZ_FIREBLOOD_GECKO
  if (MOZ_UNLIKELY(fb_xpcom_hsl_fin_missing(mDelegate ? 1u : 0u) != 0u)) {
#else
  if (MOZ_UNLIKELY(!mDelegate)) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }

  return mDelegate.load()->OnStopRequest(nullptr, aStatus, autoEnter);
}
