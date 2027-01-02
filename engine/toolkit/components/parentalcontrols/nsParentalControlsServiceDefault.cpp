/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsParentalControlsService.h"
#include "nsIFile.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ISUPPORTS(nsParentalControlsService, nsIParentalControlsService)

nsParentalControlsService::nsParentalControlsService()
#ifdef MOZ_FIREBLOOD_GECKO
    : mEnabled(fb_media_pcsd_initial_enabled(0) != 0) {
#else
    : mEnabled(false) {
#endif
  (void)mEnabled;
}

nsParentalControlsService::~nsParentalControlsService() = default;

NS_IMETHODIMP
nsParentalControlsService::GetParentalControlsEnabled(bool* aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_pcsd_has_result_ptr(aResult != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
  *aResult = fb_media_pcsd_default_enabled() != 0;
#else
  *aResult = false;
#endif
  return NS_OK;
}

NS_IMETHODIMP
nsParentalControlsService::GetBlockFileDownloadsEnabled(bool* /*aResult*/) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_pcsd_is_available() == 0) {
    return NS_ERROR_NOT_AVAILABLE;
  }
#endif
  return NS_ERROR_NOT_AVAILABLE;
}

NS_IMETHODIMP
nsParentalControlsService::GetLoggingEnabled(bool* /*aResult*/) {
  return NS_ERROR_NOT_AVAILABLE;
}

NS_IMETHODIMP
nsParentalControlsService::Log(int16_t /*aEntryType*/, bool /*blocked*/,
                               nsIURI* /*aSource*/, nsIFile* /*aTarget*/) {
  return NS_ERROR_NOT_AVAILABLE;
}

NS_IMETHODIMP
nsParentalControlsService::IsAllowed(int16_t aAction, nsIURI* /*aUri*/,
                                     bool* /*_retval*/) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_pcsd_valid_action(aAction) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  (void)aAction;
#endif
  return NS_ERROR_NOT_AVAILABLE;
}
