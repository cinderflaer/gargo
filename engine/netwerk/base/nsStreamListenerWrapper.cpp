/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsStreamListenerWrapper.h"
#ifdef DEBUG
#  include "MainThreadUtils.h"
#endif
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

NS_IMPL_ISUPPORTS(nsStreamListenerWrapper, nsIStreamListener,
                  nsIRequestObserver, nsIMultiPartChannelListener,
                  nsIThreadRetargetableStreamListener)

NS_IMETHODIMP
nsStreamListenerWrapper::OnAfterLastPart(nsresult aStatus) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_slw_has_listener(mListener ? 1u : 0u)) {
    return NS_OK;
  }
#endif
  if (nsCOMPtr<nsIMultiPartChannelListener> listener =
          do_QueryInterface(mListener)) {
    nsresult rv = NS_OK;
    if (nsCOMPtr<nsIMultiPartChannelListener> listener =
            do_QueryInterface(mListener)) {
      rv = listener->OnAfterLastPart(aStatus);
    }
    mListener = nullptr;
    return rv;
  }
  return NS_OK;
}

NS_IMETHODIMP
nsStreamListenerWrapper::CheckListenerChain() {
  NS_ASSERTION(NS_IsMainThread(), "Should be on main thread!");
  nsresult rv = NS_OK;
  nsCOMPtr<nsIThreadRetargetableStreamListener> retargetableListener =
      do_QueryInterface(mListener, &rv);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_slw_should_forward(retargetableListener ? 1u : 0u)) {
#else
  if (retargetableListener) {
#endif
    rv = retargetableListener->CheckListenerChain();
  }
  return rv;
}

NS_IMETHODIMP
nsStreamListenerWrapper::OnDataFinished(nsresult aStatus) {
  nsCOMPtr<nsIThreadRetargetableStreamListener> retargetableListener =
      do_QueryInterface(mListener);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_slw_should_forward(retargetableListener ? 1u : 0u)) {
#else
  if (retargetableListener) {
#endif
    return retargetableListener->OnDataFinished(aStatus);
  }

  return NS_OK;
}
}  // namespace net
}  // namespace mozilla
