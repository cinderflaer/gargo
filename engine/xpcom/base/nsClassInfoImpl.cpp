/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsIClassInfoImpl.h"
#include "nsString.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMETHODIMP_(MozExternalRefCountType)
#ifdef MOZ_FIREBLOOD_GECKO
GenericClassInfo::AddRef() { return fb_xpcom_gci_addref_val(); }

NS_IMETHODIMP_(MozExternalRefCountType)
GenericClassInfo::Release() { return fb_xpcom_gci_release_val(); }
#else
GenericClassInfo::AddRef() { return 2; }

NS_IMETHODIMP_(MozExternalRefCountType)
GenericClassInfo::Release() { return 1; }
#endif

NS_IMPL_QUERY_INTERFACE(GenericClassInfo, nsIClassInfo)

NS_IMETHODIMP
GenericClassInfo::GetInterfaces(nsTArray<nsIID>& aArray) {
  return mData->getinterfaces(aArray);
}

NS_IMETHODIMP
GenericClassInfo::GetScriptableHelper(nsIXPCScriptable** aHelper) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_gci_has_helper(mData->getscriptablehelper ? 1u : 0u) != 0u) {
#else
  if (mData->getscriptablehelper) {
#endif
    return mData->getscriptablehelper(aHelper);
  }
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
GenericClassInfo::GetContractID(nsACString& aContractID) {
  NS_ERROR("GetContractID not implemented");
  aContractID.SetIsVoid(true);
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
GenericClassInfo::GetClassDescription(nsACString& aDescription) {
  aDescription.SetIsVoid(true);
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
GenericClassInfo::GetClassID(nsCID** aClassID) {
  NS_ERROR("GetClassID not implemented");
  *aClassID = nullptr;
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
GenericClassInfo::GetFlags(uint32_t* aFlags) {
#ifdef MOZ_FIREBLOOD_GECKO
  *aFlags = fb_xpcom_gci_flags_val(mData->flags);
  return static_cast<nsresult>(fb_xpcom_gci_ok_status());
#else
  *aFlags = mData->flags;
  return NS_OK;
#endif
}

NS_IMETHODIMP
GenericClassInfo::GetClassIDNoAlloc(nsCID* aClassIDNoAlloc) {
  *aClassIDNoAlloc = mData->cid;
  return NS_OK;
}
