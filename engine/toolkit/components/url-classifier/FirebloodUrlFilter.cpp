/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodUrlFilter.h"

#ifdef MOZ_FIREBLOOD_GECKO

namespace mozilla::net {

FirebloodUrlFilter::~FirebloodUrlFilter() { (void)Close(); }

bool FirebloodUrlFilter::Open(uint64_t aMaxRules) {
  (void)Close();
  mHandle = fb_filter_open(aMaxRules);
  return mHandle != 0;
}

int32_t FirebloodUrlFilter::Close() {
  if (mHandle == 0) {
    return FB_OK;
  }
  int32_t rc = fb_filter_close(mHandle);
  if (rc == FB_OK) {
    mHandle = 0;
  }
  return rc;
}

int32_t FirebloodUrlFilter::AddDomain(const uint8_t* aDomain, size_t aDomainLen,
                                      uint32_t aResourceMask,
                                      uint32_t aRuleFlags) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_filter_add_domain(mHandle, aDomain, aDomainLen, aResourceMask,
                              aRuleFlags);
}

int32_t FirebloodUrlFilter::AddPattern(const uint8_t* aPat, size_t aPatLen,
                                       uint32_t aResourceMask,
                                       uint32_t aRuleFlags) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_filter_add_pattern(mHandle, aPat, aPatLen, aResourceMask,
                               aRuleFlags);
}

int32_t FirebloodUrlFilter::Match(const uint8_t* aHost, size_t aHostLen,
                                  const uint8_t* aUrl, size_t aUrlLen,
                                  uint32_t aResourceType,
                                  uint32_t aReqFlags) const {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_filter_match(mHandle, aHost, aHostLen, aUrl, aUrlLen, aResourceType,
                         aReqFlags);
}

int32_t FirebloodUrlFilter::Clear() {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_filter_clear(mHandle);
}

bool FirebloodUrlFilter::GetStats(FbFilterStats* aOut) const {
  return mHandle != 0 && aOut != nullptr &&
         fb_filter_stats(mHandle, aOut) == FB_OK;
}

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO
