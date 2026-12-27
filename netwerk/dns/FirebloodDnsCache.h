/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_net_FirebloodDnsCache_h
#define mozilla_net_FirebloodDnsCache_h

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstddef>
#include <cstdint>

#include "fireblood_gecko/fireblood_gecko.h"

namespace mozilla::net {

/**
 * C++ adapter over libfireblood_gecko's 16-shard fixed-cap TTL+grace DNS cache
 * with O(1) wake/network-change epoch invalidation and stall detection.
 */
class FirebloodDnsCache final {
 public:
  static int32_t Put(const uint8_t* aHost, size_t aHostLen, bool aIsIpv6,
                     const uint8_t* aAddr, size_t aAddrLen, bool aIsNegative,
                     uint64_t aNowMs, uint64_t aTtlMs, uint64_t aGraceMs);
  static int32_t Lookup(const uint8_t* aHost, size_t aHostLen, uint64_t aNowMs,
                        FbDnsResult* aOut);
  static uint64_t BumpEpoch();
  static bool RecordProbe(uint64_t aLatencyMs, uint64_t aThresholdMs = 2500);
  static bool GetStats(FbDnsStats* aOut);
  static void Clear();
};

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO

#endif  // mozilla_net_FirebloodDnsCache_h
