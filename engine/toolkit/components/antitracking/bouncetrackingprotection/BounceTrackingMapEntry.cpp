/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "BounceTrackingMapEntry.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

// BounceTrackingMapEntry

NS_IMPL_ISUPPORTS(BounceTrackingMapEntry, nsIBounceTrackingMapEntry);

NS_IMETHODIMP BounceTrackingMapEntry::GetSiteHost(nsACString& aSiteHost) {
  aSiteHost = mSite.SiteHost();
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_btme_has_site_host(static_cast<uint64_t>(aSiteHost.Length())) !=
      0);
#endif
  return NS_OK;
}
NS_IMETHODIMP BounceTrackingMapEntry::GetTimeStamp(PRTime* aTimeStamp) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_btme_has_out_param(aTimeStamp != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_btme_valid_timestamp(static_cast<int64_t>(mTimeStamp)) != 0);
#endif
  *aTimeStamp = mTimeStamp;
  return NS_OK;
}

// BounceTrackingPurgeEntry

NS_IMPL_ISUPPORTS(BounceTrackingPurgeEntry, nsIBounceTrackingPurgeEntry,
                  nsIBounceTrackingMapEntry);

NS_IMETHODIMP BounceTrackingPurgeEntry::GetSiteHost(nsACString& aSiteHost) {
  aSiteHost = mSite.SiteHost();
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_btme_has_site_host(static_cast<uint64_t>(aSiteHost.Length())) !=
      0);
#endif
  return NS_OK;
}
NS_IMETHODIMP BounceTrackingPurgeEntry::GetTimeStamp(PRTime* aTimeStamp) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_btme_has_out_param(aTimeStamp != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#endif
  *aTimeStamp = mTimeStamp;
  return NS_OK;
}

NS_IMETHODIMP BounceTrackingPurgeEntry::GetPurgeTime(PRTime* aPurgeTime) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_btme_has_out_param(aPurgeTime != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
  MOZ_DIAGNOSTIC_ASSERT(fb_media_btme_valid_purge_time(
                            static_cast<int64_t>(mPurgeTime),
                            static_cast<int64_t>(mTimeStamp)) != 0);
#endif
  *aPurgeTime = mPurgeTime;
  return NS_OK;
}

NS_IMETHODIMP BounceTrackingPurgeEntry::GetBounceTrackingRecord(
    nsIBounceTrackingRecord** aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_btme_has_out_param(aResult != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#endif
  RefPtr<BounceTrackingRecord> record = mChainRecord;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_btme_has_record(record != nullptr ? 1 : 0) == 0) {
    *aResult = nullptr;
    return NS_OK;
  }
#endif
  record.forget(aResult);
  return NS_OK;
}

}  // namespace mozilla
