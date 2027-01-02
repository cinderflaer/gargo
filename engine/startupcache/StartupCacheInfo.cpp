/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "StartupCache.h"
#include "StartupCacheInfo.h"

#include "mozilla/Components.h"
#include "mozilla/RefPtr.h"
#include "mozilla/StaticPtr.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::scache;

NS_IMPL_ISUPPORTS(StartupCacheInfo, nsIStartupCacheInfo)

nsresult StartupCacheInfo::GetIgnoreDiskCache(bool* aIgnore) {
  *aIgnore = StartupCache::gIgnoreDiskCache;
  return NS_OK;
}

nsresult StartupCacheInfo::GetFoundDiskCacheOnInit(bool* aFound) {
  *aFound = StartupCache::gFoundDiskCacheOnInit;
  return NS_OK;
}

nsresult StartupCacheInfo::GetWroteToDiskCache(bool* aWrote) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_mod_scinfo_has_cache(StartupCache::gStartupCache ? 1 : 0)) {
#else
  if (!StartupCache::gStartupCache) {
#endif
    *aWrote = false;
  } else {
    MutexAutoLock lock(StartupCache::gStartupCache->mTableLock);
    *aWrote = StartupCache::gStartupCache->mRegularWriteDone;
  }
  return NS_OK;
}

nsresult StartupCacheInfo::GetDiskCachePath(nsAString& aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_mod_scinfo_has_file(
          StartupCache::gStartupCache ? 1 : 0,
          (StartupCache::gStartupCache && StartupCache::gStartupCache->mFile)
              ? 1
              : 0)) {
#else
  if (!StartupCache::gStartupCache || !StartupCache::gStartupCache->mFile) {
#endif
    return NS_OK;
  }
  nsAutoString path;
  StartupCache::gStartupCache->mFile->GetPath(path);
  aResult.Assign(path);
  return NS_OK;
}

NS_IMPL_COMPONENT_FACTORY(nsIStartupCacheInfo) {
  return MakeAndAddRef<StartupCacheInfo>().downcast<nsISupports>();
}
