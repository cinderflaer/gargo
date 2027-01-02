/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "BounceTrackingRecord.h"
#include "mozilla/Logging.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

extern LazyLogModule gBounceTrackingProtectionLog;

NS_IMPL_ISUPPORTS(BounceTrackingRecord, nsIBounceTrackingRecord);

void BounceTrackingRecord::SetInitialSite(const BounceTrackingSite& aSite) {
  mInitialSite = aSite;
}

const BounceTrackingSite& BounceTrackingRecord::InitialSite() const {
  return mInitialSite;
}

void BounceTrackingRecord::SetFinalSite(const BounceTrackingSite& aSite) {
  mFinalSite = aSite;
}

const BounceTrackingSite& BounceTrackingRecord::FinalSite() const {
  return mFinalSite;
}

void BounceTrackingRecord::AddBounceSite(const BounceTrackingSite& aSite) {
  mBounceSites.Insert(aSite);
  MOZ_LOG_FMT(gBounceTrackingProtectionLog, LogLevel::Debug, "{}: {}",
              __FUNCTION__, *this);
}

const BounceTrackingRecord::BounceSiteSet& BounceTrackingRecord::BounceSites()
    const {
  return mBounceSites;
}

void BounceTrackingRecord::RemoveBounceSites(
    const OriginAttributes& aOriginAttributes) {
  OriginAttributes originAttributes =
      BounceTrackingSite::NormalizeOriginAttributes(aOriginAttributes);
  mBounceSites.RemoveIf([&](const BounceTrackingSite& aSite) {
#ifdef MOZ_FIREBLOOD_GECKO
    return fb_media_btr_should_remove_site(
        aSite.IsNull(), aSite.OriginAttributesRef() == originAttributes);
#else
    return !aSite.IsNull() && aSite.OriginAttributesRef() == originAttributes;
#endif
  });
  MOZ_LOG_FMT(gBounceTrackingProtectionLog, LogLevel::Debug, "{}: {}",
              __FUNCTION__, *this);
}

bool BounceTrackingRecord::HasBounceSiteHost(
    const nsACString& aSiteHost) const {
  MOZ_ASSERT(!aSiteHost.IsEmpty());
  for (const BounceTrackingSite& site : mBounceSites) {
    if (site.SiteHost() == aSiteHost) {
      return true;
    }
  }
  return false;
}

bool BounceTrackingRecord::HasOriginAttributesMatching(
    OriginAttributesPredicate aPredicate) const {
  auto matches = [&](const BounceTrackingSite& aSite) {
#ifdef MOZ_FIREBLOOD_GECKO
    return !aSite.IsNull() &&
           fb_media_btr_site_active(aSite.IsNull(),
                                    aPredicate(aSite.OriginAttributesRef()));
#else
    return !aSite.IsNull() && aPredicate(aSite.OriginAttributesRef());
#endif
  };
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_btr_matches_any_endpoint(matches(mInitialSite),
                                        matches(mFinalSite))) {
#else
  if (matches(mInitialSite) || matches(mFinalSite)) {
#endif
    return true;
  }
  for (const BounceTrackingSite& site : mBounceSites) {
    if (matches(site)) {
      return true;
    }
  }
  return false;
}

bool BounceTrackingRecord::HasSiteHost(
    const nsACString& aSiteHost, OriginAttributesPredicate aPredicate) const {
  MOZ_ASSERT(!aSiteHost.IsEmpty());
  auto matches = [&](const BounceTrackingSite& aSite) {
    return aSite.SiteHost() == aSiteHost &&
           aPredicate(aSite.OriginAttributesRef());
  };
  if (matches(mInitialSite) || matches(mFinalSite)) {
    return true;
  }
  for (const BounceTrackingSite& site : mBounceSites) {
    if (matches(site)) {
      return true;
    }
  }
  return false;
}

void BounceTrackingRecord::AddUserActivationSite(
    const BounceTrackingSite& aSite) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_btr_can_add_activation(aSite.IsNull())) {
#else
  if (!aSite.IsNull()) {
#endif
    mUserActivationHosts.Insert(aSite.SiteHost());
  }
}

const nsTHashSet<nsCStringHashKey>&
BounceTrackingRecord::GetUserActivationHosts() const {
  return mUserActivationHosts;
}

void BounceTrackingRecord::ClearUserActivationHosts() {
  mUserActivationHosts.Clear();
}

// nsIBounceTrackingRecord

NS_IMETHODIMP BounceTrackingRecord::GetInitialHost(nsACString& aResult) {
  aResult = mInitialSite.SiteHost();
  return NS_OK;
}

NS_IMETHODIMP BounceTrackingRecord::GetFinalHost(nsACString& aResult) {
  aResult = mFinalSite.SiteHost();
  return NS_OK;
}

NS_IMETHODIMP BounceTrackingRecord::GetBounceHosts(
    nsTArray<nsCString>& aResult) {
  for (const BounceTrackingSite& site : mBounceSites) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_btr_should_append_host(
            site.IsNull(), aResult.Contains(site.SiteHost()))) {
#else
    if (!site.IsNull() && !aResult.Contains(site.SiteHost())) {
#endif
      aResult.AppendElement(site.SiteHost());
    }
  }
  return NS_OK;
}

}  // namespace mozilla
