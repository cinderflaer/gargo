/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodCookieStore.h"

#ifdef MOZ_FIREBLOOD_GECKO

namespace mozilla::net {

FirebloodCookieStore::~FirebloodCookieStore() { (void)Close(); }

bool FirebloodCookieStore::Open(uint64_t aMaxEntries) {
  (void)Close();
  mHandle = fb_cookie_open(aMaxEntries);
  return mHandle != 0;
}

int32_t FirebloodCookieStore::Close() {
  if (mHandle == 0) {
    return FB_OK;
  }
  int32_t rc = fb_cookie_close(mHandle);
  if (rc == FB_OK) {
    mHandle = 0;
  }
  return rc;
}

int32_t FirebloodCookieStore::Set(const uint8_t* aHost, size_t aHostLen,
                                  const uint8_t* aPath, size_t aPathLen,
                                  const uint8_t* aName, size_t aNameLen,
                                  const uint8_t* aValue, size_t aValueLen,
                                  const uint8_t* aOa, size_t aOaLen,
                                  uint64_t aExpiryMs, uint32_t aFlags) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_cookie_set(mHandle, aHost, aHostLen, aPath, aPathLen, aName,
                       aNameLen, aValue, aValueLen, aOa, aOaLen, aExpiryMs,
                       aFlags);
}

int32_t FirebloodCookieStore::MatchHeader(
    const uint8_t* aHost, size_t aHostLen, const uint8_t* aPath,
    size_t aPathLen, const uint8_t* aOa, size_t aOaLen, uint64_t aNowMs,
    uint32_t aReqFlags, uint8_t* aOutBuf, size_t aOutCap,
    uint64_t* aOutLen) const {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_cookie_match_header(mHandle, aHost, aHostLen, aPath, aPathLen, aOa,
                                aOaLen, aNowMs, aReqFlags, aOutBuf, aOutCap,
                                aOutLen);
}

int32_t FirebloodCookieStore::Delete(const uint8_t* aHost, size_t aHostLen,
                                     const uint8_t* aPath, size_t aPathLen,
                                     const uint8_t* aName, size_t aNameLen,
                                     const uint8_t* aOa, size_t aOaLen) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_cookie_delete(mHandle, aHost, aHostLen, aPath, aPathLen, aName,
                          aNameLen, aOa, aOaLen);
}

uint64_t FirebloodCookieStore::PurgeExpired(uint64_t aNowMs) {
  if (mHandle == 0) {
    return 0;
  }
  return fb_cookie_purge_expired(mHandle, aNowMs);
}

bool FirebloodCookieStore::GetStats(FbCookieStats* aOut) const {
  return mHandle != 0 && aOut != nullptr &&
         fb_cookie_stats(mHandle, aOut) == FB_OK;
}

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO
