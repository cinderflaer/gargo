/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsCOMPtr.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

nsresult nsQueryInterfaceISupports::operator()(const nsIID& aIID,
                                               void** aAnswer) const {
  nsresult status;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cmp_has_raw_ptr(mRawPtr ? 1u : 0u) != 0u) {
    status = mRawPtr->QueryInterface(aIID, aAnswer);
  } else {
    status = static_cast<nsresult>(
        fb_xpcom_cmp_null_err(static_cast<uint32_t>(NS_ERROR_NULL_POINTER)));
  }
#else
  if (mRawPtr) {
    status = mRawPtr->QueryInterface(aIID, aAnswer);
  } else {
    status = NS_ERROR_NULL_POINTER;
  }
#endif

  return status;
}

nsresult nsQueryInterfaceISupportsWithError::operator()(const nsIID& aIID,
                                                        void** aAnswer) const {
  nsresult status;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cmp_has_raw_ptr_err(mRawPtr ? 1u : 0u) != 0u) {
    status = mRawPtr->QueryInterface(aIID, aAnswer);
  } else {
    status = static_cast<nsresult>(
        fb_xpcom_cmp_null_err2(static_cast<uint32_t>(NS_ERROR_NULL_POINTER)));
  }

  if (fb_xpcom_cmp_has_err_ptr(mErrorPtr ? 1u : 0u) != 0u) {
    *mErrorPtr = status;
  }
#else
  if (mRawPtr) {
    status = mRawPtr->QueryInterface(aIID, aAnswer);
  } else {
    status = NS_ERROR_NULL_POINTER;
  }

  if (mErrorPtr) {
    *mErrorPtr = status;
  }
#endif
  return status;
}
