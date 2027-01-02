/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "BounceTrackingSite.h"

#include "nsIEffectiveTLDService.h"
#include "nsIPrincipal.h"
#include "nsIURI.h"
#include "nsNetUtil.h"
#include "nsServiceManagerUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

BounceTrackingSite::BounceTrackingSite(
    const nsACString& aSiteHost, const OriginAttributes& aOriginAttributes)
    : mSiteHost(aSiteHost) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_bts_should_normalize(IsNull())) {
#else
  if (!IsNull()) {
#endif
    mOriginAttributes = NormalizeOriginAttributes(aOriginAttributes);
  }
}

// static
bool BounceTrackingSite::ShouldTrackPrincipal(nsIPrincipal* aPrincipal) {
  MOZ_ASSERT(aPrincipal);

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_bts_should_track(aPrincipal->GetIsContentPrincipal(),
                                    net::SchemeIsHttpOrHttps(aPrincipal)) != 0;
#else
  // Only track content principals.
  if (!aPrincipal->GetIsContentPrincipal()) {
    return false;
  }

  // Skip non http(s) schemes.
  if (!net::SchemeIsHttpOrHttps(aPrincipal)) {
    return false;
  }

  return true;
#endif
}

// static
Result<BounceTrackingSite, nsresult> BounceTrackingSite::FromPrincipal(
    nsIPrincipal* aPrincipal) {
#ifdef MOZ_FIREBLOOD_GECKO
  NS_ENSURE_TRUE(fb_media_bts_has_principal(aPrincipal != nullptr),
                 Err(NS_ERROR_INVALID_ARG));
#else
  NS_ENSURE_TRUE(aPrincipal, Err(NS_ERROR_INVALID_ARG));
#endif

  if (!ShouldTrackPrincipal(aPrincipal)) {
    return BounceTrackingSite();
  }

  nsAutoCString siteHost;
  nsresult rv = aPrincipal->GetBaseDomain(siteHost);
  NS_ENSURE_SUCCESS(rv, Err(rv));
#ifdef MOZ_FIREBLOOD_GECKO
  NS_WARNING_ASSERTION(
      fb_media_bts_host_nonzero(static_cast<uint64_t>(siteHost.Length())),
      "Tracked principal has no site.");
#else
  NS_WARNING_ASSERTION(!siteHost.IsEmpty(), "Tracked principal has no site.");
#endif

  return BounceTrackingSite(siteHost, aPrincipal->OriginAttributesRef());
}

// static
Result<BounceTrackingSite, nsresult> BounceTrackingSite::FromURI(
    nsIURI* aURI, const OriginAttributes& aOriginAttributes) {
#ifdef MOZ_FIREBLOOD_GECKO
  NS_ENSURE_TRUE(fb_media_bts_has_uri(aURI != nullptr),
                 Err(NS_ERROR_INVALID_ARG));
#else
  NS_ENSURE_TRUE(aURI, Err(NS_ERROR_INVALID_ARG));
#endif

  if (!net::SchemeIsHttpOrHttps(aURI)) {
    return BounceTrackingSite();
  }

  nsresult rv;
  nsCOMPtr<nsIEffectiveTLDService> tldService =
      do_GetService(NS_EFFECTIVETLDSERVICE_CONTRACTID, &rv);
  NS_ENSURE_SUCCESS(rv, Err(rv));

  nsAutoCString siteHost;
  if (NS_FAILED(tldService->GetSchemelessSite(aURI, siteHost))) {
    return BounceTrackingSite();
  }
  MOZ_ASSERT(!siteHost.IsEmpty(), "siteHost should not be empty.");

  return BounceTrackingSite(siteHost, aOriginAttributes);
}

// static
BounceTrackingSite BounceTrackingSite::FromSiteHost(
    const nsACString& aSiteHost, const OriginAttributes& aOriginAttributes) {
  return BounceTrackingSite(aSiteHost, aOriginAttributes);
}

}  // namespace mozilla
