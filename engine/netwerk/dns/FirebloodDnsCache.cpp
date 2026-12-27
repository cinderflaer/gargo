/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodDnsCache.h"

#ifdef MOZ_FIREBLOOD_GECKO

namespace mozilla::net {

/* static */
int32_t FirebloodDnsCache::Put(const uint8_t* aHost, size_t aHostLen,
                               bool aIsIpv6, const uint8_t* aAddr,
                               size_t aAddrLen, bool aIsNegative,
                               uint64_t aNowMs, uint64_t aTtlMs,
                               uint64_t aGraceMs) {
  return fb_dns_put(aHost, aHostLen, aIsIpv6 ? 1u : 0u, aAddr, aAddrLen,
                    aIsNegative ? 1u : 0u, aNowMs, aTtlMs, aGraceMs);
}

/* static */
int32_t FirebloodDnsCache::Lookup(const uint8_t* aHost, size_t aHostLen,
                                  uint64_t aNowMs, FbDnsResult* aOut) {
  return fb_dns_lookup(aHost, aHostLen, aNowMs, aOut);
}

/* static */
uint64_t FirebloodDnsCache::BumpEpoch() { return fb_dns_bump_epoch(); }

/* static */
bool FirebloodDnsCache::RecordProbe(uint64_t aLatencyMs,
                                    uint64_t aThresholdMs) {
  return fb_dns_record_probe(aLatencyMs, aThresholdMs) != 0;
}

/* static */
bool FirebloodDnsCache::GetStats(FbDnsStats* aOut) {
  return aOut != nullptr && fb_dns_stats(aOut) == FB_OK;
}

/* static */
void FirebloodDnsCache::Clear() { fb_dns_clear(); }

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO
