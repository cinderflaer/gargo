/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodEtld.h"

#ifdef MOZ_FIREBLOOD_GECKO

namespace mozilla::net {

FirebloodEtld::~FirebloodEtld() { (void)Close(); }

bool FirebloodEtld::Open(uint64_t aMaxRules) {
  (void)Close();
  mHandle = fb_etld_open(aMaxRules);
  return mHandle != 0;
}

int32_t FirebloodEtld::Close() {
  if (mHandle == 0) {
    return FB_OK;
  }
  int32_t rc = fb_etld_close(mHandle);
  if (rc == FB_OK) {
    mHandle = 0;
  }
  return rc;
}

int32_t FirebloodEtld::AddRule(const uint8_t* aRule, size_t aRuleLen,
                               uint32_t aKind) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_etld_add_rule(mHandle, aRule, aRuleLen, aKind);
}

int32_t FirebloodEtld::BaseDomain(const uint8_t* aHost, size_t aHostLen,
                                  uint32_t aAdditionalParts,
                                  FbSpan* aOutSpan) const {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_etld_base_domain(mHandle, aHost, aHostLen, aAdditionalParts,
                             aOutSpan);
}

int32_t FirebloodEtld::PublicSuffix(const uint8_t* aHost, size_t aHostLen,
                                    FbSpan* aOutSpan) const {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_etld_public_suffix(mHandle, aHost, aHostLen, aOutSpan);
}

int32_t FirebloodEtld::SameSite(const uint8_t* aHostA, size_t aLenA,
                                const uint8_t* aHostB, size_t aLenB) const {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_etld_same_site(mHandle, aHostA, aLenA, aHostB, aLenB);
}

bool FirebloodEtld::GetStats(FbEtldStats* aOut) const {
  return mHandle != 0 && aOut != nullptr &&
         fb_etld_stats(mHandle, aOut) == FB_OK;
}

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO
