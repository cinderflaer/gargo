/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsProperties.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

////////////////////////////////////////////////////////////////////////////////

NS_IMPL_ISUPPORTS(nsProperties, nsIProperties)

NS_IMETHODIMP
nsProperties::Get(const char* prop, const nsIID& uuid, void** result) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_prp_get_has_prop(prop ? 1u : 0u) == 0u)) {
    return NS_ERROR_INVALID_ARG;
  }

  nsCOMPtr<nsISupports> value;
  if (fb_xpcom_prp_get_found(
          nsProperties_HashBase::Get(prop, getter_AddRefs(value)) ? 1u : 0u) == 0u) {
    return NS_ERROR_FAILURE;
  }
  return (fb_xpcom_prp_get_has_val(value ? 1u : 0u) != 0u)
             ? value->QueryInterface(uuid, result)
             : NS_ERROR_NO_INTERFACE;
#else
  if (NS_WARN_IF(!prop)) {
    return NS_ERROR_INVALID_ARG;
  }

  nsCOMPtr<nsISupports> value;
  if (!nsProperties_HashBase::Get(prop, getter_AddRefs(value))) {
    return NS_ERROR_FAILURE;
  }
  return (value) ? value->QueryInterface(uuid, result) : NS_ERROR_NO_INTERFACE;
#endif
}

NS_IMETHODIMP
nsProperties::Set(const char* prop, nsISupports* value) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_prp_set_has_prop(prop ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!prop)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }
  InsertOrUpdate(prop, value);
  return NS_OK;
}

NS_IMETHODIMP
nsProperties::Undefine(const char* prop) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_prp_undef_has_prop(prop ? 1u : 0u) == 0u)) {
    return NS_ERROR_INVALID_ARG;
  }

  return (fb_xpcom_prp_undef_removed(nsProperties_HashBase::Remove(prop) ? 1u : 0u) != 0u)
             ? NS_OK
             : NS_ERROR_FAILURE;
#else
  if (NS_WARN_IF(!prop)) {
    return NS_ERROR_INVALID_ARG;
  }

  return nsProperties_HashBase::Remove(prop) ? NS_OK : NS_ERROR_FAILURE;
#endif
}

NS_IMETHODIMP
nsProperties::Has(const char* prop, bool* result) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_prp_has_has_prop(prop ? 1u : 0u) == 0u)) {
    return NS_ERROR_INVALID_ARG;
  }

  *result = fb_xpcom_prp_has_contains(nsProperties_HashBase::Contains(prop) ? 1u : 0u) != 0u;
#else
  if (NS_WARN_IF(!prop)) {
    return NS_ERROR_INVALID_ARG;
  }

  *result = nsProperties_HashBase::Contains(prop);
#endif
  return NS_OK;
}

NS_IMETHODIMP
nsProperties::GetKeys(nsTArray<nsCString>& aKeys) {
  mozilla::AppendToArray(aKeys, this->Keys());

  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////
