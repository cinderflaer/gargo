/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "CryptoTask.h"

#include "nsNSSComponent.h"
#include "nsNetCID.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

nsresult CryptoTask::Dispatch() {
  // Ensure that NSS is initialized, since presumably CalculateResult
  // will use NSS functions
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_sec_ctask_can_dispatch(
          EnsureNSSInitializedChromeOrContent() ? 1u : 0u, 1u)) {
    return NS_ERROR_FAILURE;
  }
#else
  if (!EnsureNSSInitializedChromeOrContent()) {
    return NS_ERROR_FAILURE;
  }
#endif

  // The stream transport service (note: not the socket transport service) can
  // be used to perform background tasks or I/O that would otherwise block the
  // main thread.
  nsCOMPtr<nsIEventTarget> target(
      do_GetService(NS_STREAMTRANSPORTSERVICE_CONTRACTID));
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_sec_ctask_target_ready(target ? 1u : 0u)) {
    return NS_ERROR_FAILURE;
  }
#else
  if (!target) {
    return NS_ERROR_FAILURE;
  }
#endif
  return target->Dispatch(this, NS_DISPATCH_NORMAL);
}

NS_IMETHODIMP
CryptoTask::Run() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_ctask_run_bg(NS_IsMainThread() ? 1u : 0u)) {
#else
  if (!NS_IsMainThread()) {
#endif
    mRv = CalculateResult();
    NS_DispatchToMainThread(this);
  } else {
    // back on the main thread
    CallCallback(mRv);
  }
  return NS_OK;
}

}  // namespace mozilla
