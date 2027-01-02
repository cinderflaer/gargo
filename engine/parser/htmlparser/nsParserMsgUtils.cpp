/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsIStringBundle.h"
#include "nsString.h"
#include "nsParserMsgUtils.h"
#include "nsNetCID.h"
#include "mozilla/Components.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

static nsresult GetBundle(const char* aPropFileName,
                          nsIStringBundle** aBundle) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pmu_has_prop_file(aPropFileName ? 1u : 0u) == 0u || !aBundle) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  NS_ENSURE_ARG_POINTER(aPropFileName);
  NS_ENSURE_ARG_POINTER(aBundle);
#endif

  // Create a bundle for the localization

  nsCOMPtr<nsIStringBundleService> stringService =
      mozilla::components::StringBundle::Service();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pmu_has_service(stringService ? 1u : 0u) == 0u) return NS_ERROR_FAILURE;
#else
  if (!stringService) return NS_ERROR_FAILURE;
#endif

  return stringService->CreateBundle(aPropFileName, aBundle);
}

nsresult nsParserMsgUtils::GetLocalizedStringByName(const char* aPropFileName,
                                                    const char* aKey,
                                                    nsString& oVal) {
  oVal.Truncate();

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pmu_has_key(aKey ? 1u : 0u) == 0u) {
    return NS_ERROR_INVALID_ARG;
  }

  nsCOMPtr<nsIStringBundle> bundle;
  nsresult rv = GetBundle(aPropFileName, getter_AddRefs(bundle));
  if (fb_xpcom_pmu_has_bundle_name(static_cast<uint32_t>(rv),
                                   bundle ? 1u : 0u) != 0u) {
    nsAutoString valUni;
    rv = bundle->GetStringFromName(aKey, valUni);
    if (fb_xpcom_pmu_name_succeeded(static_cast<uint32_t>(rv)) != 0u) {
      oVal.Assign(valUni);
    }
  }
#else
  NS_ENSURE_ARG_POINTER(aKey);

  nsCOMPtr<nsIStringBundle> bundle;
  nsresult rv = GetBundle(aPropFileName, getter_AddRefs(bundle));
  if (NS_SUCCEEDED(rv) && bundle) {
    nsAutoString valUni;
    rv = bundle->GetStringFromName(aKey, valUni);
    if (NS_SUCCEEDED(rv)) {
      oVal.Assign(valUni);
    }
  }
#endif

  return rv;
}

nsresult nsParserMsgUtils::GetLocalizedStringByID(const char* aPropFileName,
                                                  uint32_t aID,
                                                  nsString& oVal) {
  oVal.Truncate();

  nsCOMPtr<nsIStringBundle> bundle;
  nsresult rv = GetBundle(aPropFileName, getter_AddRefs(bundle));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pmu_has_bundle_id(static_cast<uint32_t>(rv),
                                 bundle ? 1u : 0u) != 0u) {
    nsAutoString valUni;
    rv = bundle->GetStringFromID(aID, valUni);
    if (fb_xpcom_pmu_id_succeeded(static_cast<uint32_t>(rv)) != 0u) {
      oVal.Assign(valUni);
    }
  }
#else
  if (NS_SUCCEEDED(rv) && bundle) {
    nsAutoString valUni;
    rv = bundle->GetStringFromID(aID, valUni);
    if (NS_SUCCEEDED(rv)) {
      oVal.Assign(valUni);
    }
  }
#endif

  return rv;
}
