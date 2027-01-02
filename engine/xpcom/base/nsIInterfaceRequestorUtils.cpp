/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsIInterfaceRequestorUtils.h"

#include "nsIInterfaceRequestor.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

nsresult nsGetInterface::operator()(const nsIID& aIID,
                                    void** aInstancePtr) const {
  nsresult status;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_iru_has_source(mSource ? 1u : 0u) != 0u) {
    nsCOMPtr<nsIInterfaceRequestor> factoryPtr = do_QueryInterface(mSource);
    if (fb_xpcom_iru_has_factory(factoryPtr ? 1u : 0u) != 0u) {
      status = factoryPtr->GetInterface(aIID, aInstancePtr);
    } else {
      status = NS_ERROR_NO_INTERFACE;
    }
  } else {
    status = static_cast<nsresult>(
        fb_xpcom_iru_null_err(static_cast<uint32_t>(NS_ERROR_NULL_POINTER)));
  }

  if (fb_xpcom_iru_status_failed(static_cast<uint32_t>(status)) != 0u) {
    *aInstancePtr = nullptr;
  }
  if (fb_xpcom_iru_has_err_ptr(mErrorPtr ? 1u : 0u) != 0u) {
    *mErrorPtr = status;
  }
#else
  if (mSource) {
    nsCOMPtr<nsIInterfaceRequestor> factoryPtr = do_QueryInterface(mSource);
    if (factoryPtr) {
      status = factoryPtr->GetInterface(aIID, aInstancePtr);
    } else {
      status = NS_ERROR_NO_INTERFACE;
    }
  } else {
    status = NS_ERROR_NULL_POINTER;
  }

  if (NS_FAILED(status)) {
    *aInstancePtr = nullptr;
  }
  if (mErrorPtr) {
    *mErrorPtr = status;
  }
#endif
  return status;
}
