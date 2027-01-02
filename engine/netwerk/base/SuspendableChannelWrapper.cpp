/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "SuspendableChannelWrapper.h"

#include "nsIStreamListener.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

NS_IMPL_ISUPPORTS(BaseSuspendableChannelWrapper, nsISuspendableChannelWrapper)

NS_IMPL_ADDREF_INHERITED(SuspendableChannelWrapper,
                         BaseSuspendableChannelWrapper)
NS_IMPL_RELEASE_INHERITED(SuspendableChannelWrapper,
                          BaseSuspendableChannelWrapper)
NS_INTERFACE_MAP_BEGIN(SuspendableChannelWrapper)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIChannel)
  NS_INTERFACE_MAP_ENTRY(nsIRequest)
  NS_INTERFACE_MAP_ENTRY(nsIChannel)
  NS_INTERFACE_MAP_ENTRY(nsISuspendableChannelWrapper)
NS_INTERFACE_MAP_END_AGGREGATED(mInnerChannel)

SuspendableChannelWrapper::SuspendableChannelWrapper(nsIChannel* aInnerChannel)
    : BaseSuspendableChannelWrapper(aInnerChannel) {}

SuspendableChannelWrapper::~SuspendableChannelWrapper() = default;

NS_IMETHODIMP
SuspendableChannelWrapper::Suspend() {
  if (mInnerOpened) {
    mInnerChannel->Suspend();
  } else {
    mSuspendCount++;
  }
  return NS_OK;
}

NS_IMETHODIMP
SuspendableChannelWrapper::Resume() {
  if (mInnerOpened) {
    mInnerChannel->Resume();
#ifdef MOZ_FIREBLOOD_GECKO
  } else {
    mSuspendCount = fb_net_scw_dec_suspend(mSuspendCount);
  }

  if (fb_net_scw_resume_should_open(mSuspendCount, mOuterOpened ? 1u : 0u,
                                    mInnerOpened ? 1u : 0u)) {
#else
  } else if (mSuspendCount > 0) {
    mSuspendCount--;
  }

  if (!mSuspendCount && mOuterOpened && !mInnerOpened) {
#endif
    mInnerOpened = true;
    MOZ_ASSERT(mListener);
    return mInnerChannel->AsyncOpen(mListener);
  }
  return NS_OK;
}

NS_IMETHODIMP
SuspendableChannelWrapper::IsPending(bool* _retval) {
  NS_ENSURE_ARG_POINTER(_retval);
  if (mInnerOpened) {
    return mInnerChannel->IsPending(_retval);
  }
#ifdef MOZ_FIREBLOOD_GECKO
  *_retval = fb_net_scw_is_pending_closed(mSuspendCount) != 0;
#else
  *_retval = mSuspendCount > 0;
#endif
  return NS_OK;
}

NS_IMETHODIMP
SuspendableChannelWrapper::AsyncOpen(nsIStreamListener* aListener) {
#ifdef MOZ_FIREBLOOD_GECKO
  int32_t fbOpen = fb_net_scw_async_open_action(
      mOuterOpened ? 1u : 0u, mInnerOpened ? 1u : 0u, mSuspendCount);
  if (fbOpen == 0) {
    return NS_ERROR_ALREADY_OPENED;
  }

  mListener = aListener;
  mOuterOpened = true;

  if (fbOpen == 1) {
    return mInnerChannel->AsyncOpen(mListener);
  }
#else
  if (mOuterOpened) {
    return NS_ERROR_ALREADY_OPENED;
  }

  mListener = aListener;
  mOuterOpened = true;

  if (mInnerOpened || !mSuspendCount) {
    return mInnerChannel->AsyncOpen(mListener);
  }
#endif

  return NS_OK;
}

NS_IMETHODIMP
SuspendableChannelWrapper::Open(nsIInputStream** _retval) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

}  // namespace net
}  // namespace mozilla
