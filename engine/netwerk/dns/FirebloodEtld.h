/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_net_FirebloodEtld_h
#define mozilla_net_FirebloodEtld_h

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstddef>
#include <cstdint>

#include "fireblood_gecko/fireblood_gecko.h"

namespace mozilla::net {

/**
 * RAII C++ adapter over libfireblood_gecko's zero-alloc Public Suffix List
 * (eTLD+1, public suffix, IP rejection, and SameSite) engine.
 */
class FirebloodEtld final {
 public:
  FirebloodEtld() = default;
  ~FirebloodEtld();

  FirebloodEtld(const FirebloodEtld&) = delete;
  FirebloodEtld& operator=(const FirebloodEtld&) = delete;

  bool Open(uint64_t aMaxRules = 0);
  int32_t Close();
  bool IsOpen() const { return mHandle != 0; }

  int32_t AddRule(const uint8_t* aRule, size_t aRuleLen, uint32_t aKind);
  int32_t BaseDomain(const uint8_t* aHost, size_t aHostLen,
                     uint32_t aAdditionalParts, FbSpan* aOutSpan) const;
  int32_t PublicSuffix(const uint8_t* aHost, size_t aHostLen,
                       FbSpan* aOutSpan) const;
  int32_t SameSite(const uint8_t* aHostA, size_t aLenA, const uint8_t* aHostB,
                   size_t aLenB) const;
  bool GetStats(FbEtldStats* aOut) const;

 private:
  uint64_t mHandle = 0;
};

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO

#endif  // mozilla_net_FirebloodEtld_h
