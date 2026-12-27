/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_net_FirebloodFastParsers_h
#define mozilla_net_FirebloodFastParsers_h

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstddef>
#include <cstdint>

#include "fireblood_gecko/fireblood_gecko.h"

namespace mozilla::net {

/**
 * Zero-allocation C++ wrapper over libfireblood_gecko's stateless RFC 3986 URL,
 * RFC 9110 HTTP/1.1 response-head, and MIME parsers.
 */
class FirebloodFastParsers final {
 public:
  static int32_t ParseUrl(const uint8_t* aPtr, size_t aLen, FbParsedUrl* aOut);
  static int32_t ParseHttpResponseHead(const uint8_t* aPtr, size_t aLen,
                                       FbHttpResponseHead* aOutHead,
                                       FbHttpHeader* aOutHeaders,
                                       size_t aMaxHeaders);
  static int32_t ParseMime(const uint8_t* aPtr, size_t aLen,
                           FbParsedMime* aOut);
};

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO

#endif  // mozilla_net_FirebloodFastParsers_h
