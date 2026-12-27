/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_net_FirebloodSlabStore_h
#define mozilla_net_FirebloodSlabStore_h

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstddef>
#include <cstdint>

#include "fireblood_gecko/fireblood_gecko.h"

namespace mozilla::net {

/**
 * RAII C++ adapter over libfireblood_gecko's single-mmap LRU ringbuffer HTTP
 * disk cache (replaces small-file sprawl under netwerk/cache2/entries/).
 */
class FirebloodSlabStore final {
 public:
  FirebloodSlabStore() = default;
  ~FirebloodSlabStore();

  FirebloodSlabStore(const FirebloodSlabStore&) = delete;
  FirebloodSlabStore& operator=(const FirebloodSlabStore&) = delete;

  bool Open(const char* aPath, uint64_t aCapacityBytes = 0,
            uint64_t aMaxEntryBytes = 0, uint64_t aMaxIndexBytes = 0);
  void Close();
  bool IsOpen() const { return mHandle != 0; }

  int32_t Put(const uint8_t* aKey, size_t aKeyLen, const uint8_t* aMeta,
              size_t aMetaLen, const uint8_t* aBody, size_t aBodyLen);
  int32_t Get(const uint8_t* aKey, size_t aKeyLen, uint8_t* aOutBuf,
              size_t aOutCap, size_t* aOutLen, size_t* aOutMetaLen);
  int32_t Delete(const uint8_t* aKey, size_t aKeyLen);
  uint64_t Prune(uint64_t aTargetUsedBytes);
  bool GetStats(FbCacheStats* aOut) const;

 private:
  uint64_t mHandle = 0;
};

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO

#endif  // mozilla_net_FirebloodSlabStore_h
