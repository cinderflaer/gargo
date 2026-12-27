/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodSlabStore.h"

#ifdef MOZ_FIREBLOOD_GECKO

namespace mozilla::net {

FirebloodSlabStore::~FirebloodSlabStore() { Close(); }

bool FirebloodSlabStore::Open(const char* aPath, uint64_t aCapacityBytes,
                              uint64_t aMaxEntryBytes,
                              uint64_t aMaxIndexBytes) {
  Close();
  if (!aPath) {
    return false;
  }
  mHandle =
      fb_cache_open(aPath, aCapacityBytes, aMaxEntryBytes, aMaxIndexBytes);
  return mHandle != 0;
}

void FirebloodSlabStore::Close() {
  if (mHandle != 0) {
    fb_cache_close(mHandle);
    mHandle = 0;
  }
}

int32_t FirebloodSlabStore::Put(const uint8_t* aKey, size_t aKeyLen,
                                const uint8_t* aMeta, size_t aMetaLen,
                                const uint8_t* aBody, size_t aBodyLen) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_cache_put(mHandle, aKey, aKeyLen, aMeta, aMetaLen, aBody, aBodyLen);
}

int32_t FirebloodSlabStore::Get(const uint8_t* aKey, size_t aKeyLen,
                                uint8_t* aOutBuf, size_t aOutCap,
                                size_t* aOutLen, size_t* aOutMetaLen) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  uint64_t bodyLen = 0;
  uint64_t metaLen = 0;
  int32_t rc =
      fb_cache_get(mHandle, aKey, aKeyLen, aOutBuf, aOutCap,
                   aOutLen ? &bodyLen : nullptr,
                   aOutMetaLen ? &metaLen : nullptr);
  if (aOutLen) {
    *aOutLen = static_cast<size_t>(bodyLen);
  }
  if (aOutMetaLen) {
    *aOutMetaLen = static_cast<size_t>(metaLen);
  }
  return rc;
}

int32_t FirebloodSlabStore::Delete(const uint8_t* aKey, size_t aKeyLen) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_cache_delete(mHandle, aKey, aKeyLen);
}

uint64_t FirebloodSlabStore::Prune(uint64_t aTargetUsedBytes) {
  if (mHandle == 0) {
    return 0;
  }
  return fb_cache_prune(mHandle, aTargetUsedBytes);
}

bool FirebloodSlabStore::GetStats(FbCacheStats* aOut) const {
  return mHandle != 0 && aOut != nullptr && fb_cache_stats(mHandle, aOut) == FB_OK;
}

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO
