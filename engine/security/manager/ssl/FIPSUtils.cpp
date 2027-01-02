/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FIPSUtils.h"

#include "nsISupportsImpl.h"
#include "nss.h"
#include "pk11pub.h"
#include "secmod.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace psm {

NS_IMPL_ISUPPORTS(FIPSUtils, nsIFIPSUtils)

NS_IMETHODIMP
FIPSUtils::GetCanToggleFIPS(bool* aCanToggleFIPS) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_fips_has_out(aCanToggleFIPS ? 1u : 0u) == 0) {
    return NS_ERROR_INVALID_POINTER;
  }

  if (fb_sec_fips_nss_ready(NSS_IsInitialized() ? 1u : 0u) == 0) {
    return NS_ERROR_NOT_AVAILABLE;
  }
#else
  NS_ENSURE_ARG_POINTER(aCanToggleFIPS);

  if (!NSS_IsInitialized()) {
    return NS_ERROR_NOT_AVAILABLE;
  }
#endif

  *aCanToggleFIPS = SECMOD_CanDeleteInternalModule();
  return NS_OK;
}

NS_IMETHODIMP
FIPSUtils::ToggleFIPSMode() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_fips_nss_ready(NSS_IsInitialized() ? 1u : 0u) == 0) {
    return NS_ERROR_NOT_AVAILABLE;
  }

  SECMODModule* internal = SECMOD_GetInternalModule();
  if (fb_sec_fips_has_module(internal ? 1u : 0u) == 0) {
    return NS_ERROR_FAILURE;
  }

  if (fb_sec_fips_delete_ok(
          SECMOD_DeleteInternalModule(internal->commonName) == SECSuccess
              ? 1u
              : 0u) == 0) {
    return NS_ERROR_FAILURE;
  }
#else
  if (!NSS_IsInitialized()) {
    return NS_ERROR_NOT_AVAILABLE;
  }

  // The way to toggle FIPS mode in NSS is extremely obscure. Basically, we
  // delete the internal module, and it gets replaced with the opposite module
  // (i.e. if it was FIPS before, then it becomes non-FIPS next).
  // SECMOD_GetInternalModule() returns a pointer to a local copy of the
  // internal module stashed in NSS.  We don't want to delete it since it will
  // cause much pain in NSS.
  SECMODModule* internal = SECMOD_GetInternalModule();
  if (!internal) {
    return NS_ERROR_FAILURE;
  }

  if (SECMOD_DeleteInternalModule(internal->commonName) != SECSuccess) {
    return NS_ERROR_FAILURE;
  }
#endif

  return NS_OK;
}

NS_IMETHODIMP
FIPSUtils::GetIsFIPSEnabled(bool* aIsFIPSEnabled) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_fips_has_out(aIsFIPSEnabled ? 1u : 0u) == 0) {
    return NS_ERROR_INVALID_POINTER;
  }

  if (fb_sec_fips_nss_ready(NSS_IsInitialized() ? 1u : 0u) == 0) {
    return NS_ERROR_NOT_AVAILABLE;
  }
#else
  NS_ENSURE_ARG_POINTER(aIsFIPSEnabled);

  if (!NSS_IsInitialized()) {
    return NS_ERROR_NOT_AVAILABLE;
  }
#endif

  *aIsFIPSEnabled = PK11_IsFIPS();
  return NS_OK;
}

}  // namespace psm
}  // namespace mozilla
