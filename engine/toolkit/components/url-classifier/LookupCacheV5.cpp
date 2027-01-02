/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "LookupCacheV5.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace safebrowsing {

LookupCacheV5::LookupCacheV5(const nsACString& aTableName,
                             const nsACString& aProvider,
                             nsCOMPtr<nsIFile>& aStoreFile,
                             V5FullHashCache* aSharedCache)
    : LookupCacheV4(aTableName, aProvider, aStoreFile),
      mSharedCache(aSharedCache),
      mThreatBit(ThreatTypeBitForTable(aTableName)) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_lcv5_has_cache(mSharedCache != nullptr ? 1 : 0) != 0);
  MOZ_ASSERT(
      fb_media_lcv5_has_threat_bit(static_cast<uint32_t>(mThreatBit)) != 0);
#else
  MOZ_ASSERT(mSharedCache);
  MOZ_ASSERT(mThreatBit);
#endif
}

nsresult LookupCacheV5::CheckCache(const Completion& aCompletion, bool* aHas,
                                   bool* aConfirmed) {
  mSharedCache->Check(aCompletion, mThreatBit, aHas, aConfirmed);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_lcv5_check_ok() != 0 ? NS_OK : NS_ERROR_FAILURE;
#else
  return NS_OK;
#endif
}

// The full hashes are in the shared cache, which the Classifier sweeps once per
// update rather than once per table.
void LookupCacheV5::InvalidateExpiredCacheEntries() {}

// There is nothing to copy, since the shared cache outlives the LookupCache
// objects that an update replaces.
void LookupCacheV5::CopyFullHashCache(const LookupCache* aSource) {}

// The shared cache holds the server's answers for every V5 table, so resetting
// one table, for instance after a failed update, leaves it alone. Only an
// explicit clear empties it.
void LookupCacheV5::ClearCache() {}

void LookupCacheV5::GetCacheInfo(nsIUrlClassifierCacheInfo** aCache) const {
  mSharedCache->GetCacheInfo(mTableName, mThreatBit, aCache);
}

}  // namespace safebrowsing
}  // namespace mozilla
