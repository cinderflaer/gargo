/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_net_FirebloodUrlFilter_h
#define mozilla_net_FirebloodUrlFilter_h

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstddef>
#include <cstdint>

#include "fireblood_gecko/fireblood_gecko.h"
#include "nsStringFwd.h"

namespace mozilla::net {

/**
 * RAII C++ adapter over libfireblood_gecko's zero-alloc-lookup URL tracker and
 * classifier engine (O(labels) domain-suffix hash + allowlist precedence).
 */
class FirebloodUrlFilter final {
 public:
  FirebloodUrlFilter() = default;
  ~FirebloodUrlFilter();

  FirebloodUrlFilter(const FirebloodUrlFilter&) = delete;
  FirebloodUrlFilter& operator=(const FirebloodUrlFilter&) = delete;

  static FirebloodUrlFilter* Global();
  static int32_t CheckRequest(const nsACString& aHost, const nsACString& aSpec,
                              uint32_t aResMask, bool aThirdParty,
                              bool aIsHttps);

  bool Open(uint64_t aMaxRules = 0);
  int32_t Close();
  bool IsOpen() const { return mHandle != 0; }

  int32_t AddDomain(const uint8_t* aDomain, size_t aDomainLen,
                    uint32_t aResourceMask, uint32_t aRuleFlags);
  int32_t AddPattern(const uint8_t* aPat, size_t aPatLen,
                     uint32_t aResourceMask, uint32_t aRuleFlags);
  int32_t Match(const uint8_t* aHost, size_t aHostLen, const uint8_t* aUrl,
                size_t aUrlLen, uint32_t aResourceType,
                uint32_t aReqFlags) const;
  int32_t Clear();
  bool GetStats(FbFilterStats* aOut) const;

 private:
  uint64_t mHandle = 0;
};

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO

#endif  // mozilla_net_FirebloodUrlFilter_h
