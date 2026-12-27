/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_net_FirebloodCookieStore_h
#define mozilla_net_FirebloodCookieStore_h

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstddef>
#include <cstdint>

#include "fireblood_gecko/fireblood_gecko.h"

namespace mozilla::net {

/**
 * RAII C++ adapter over libfireblood_gecko's 16-shard RFC 6265 + Gecko v17
 * in-RAM cookie store and `Cookie:` request-header builder.
 */
class FirebloodCookieStore final {
 public:
  FirebloodCookieStore() = default;
  ~FirebloodCookieStore();

  FirebloodCookieStore(const FirebloodCookieStore&) = delete;
  FirebloodCookieStore& operator=(const FirebloodCookieStore&) = delete;

  bool Open(uint64_t aMaxEntries = 0);
  int32_t Close();
  bool IsOpen() const { return mHandle != 0; }

  int32_t Set(const uint8_t* aHost, size_t aHostLen, const uint8_t* aPath,
              size_t aPathLen, const uint8_t* aName, size_t aNameLen,
              const uint8_t* aValue, size_t aValueLen, const uint8_t* aOa,
              size_t aOaLen, uint64_t aExpiryMs, uint32_t aFlags);
  int32_t MatchHeader(const uint8_t* aHost, size_t aHostLen,
                      const uint8_t* aPath, size_t aPathLen,
                      const uint8_t* aOa, size_t aOaLen, uint64_t aNowMs,
                      uint32_t aReqFlags, uint8_t* aOutBuf, size_t aOutCap,
                      uint64_t* aOutLen) const;
  int32_t Delete(const uint8_t* aHost, size_t aHostLen, const uint8_t* aPath,
                 size_t aPathLen, const uint8_t* aName, size_t aNameLen,
                 const uint8_t* aOa, size_t aOaLen);
  uint64_t PurgeExpired(uint64_t aNowMs);
  bool GetStats(FbCookieStats* aOut) const;

 private:
  uint64_t mHandle = 0;
};

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO

#endif  // mozilla_net_FirebloodCookieStore_h
