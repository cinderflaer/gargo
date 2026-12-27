/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodFastParsers.h"

#ifdef MOZ_FIREBLOOD_GECKO

namespace mozilla::net {

/* static */
int32_t FirebloodFastParsers::ParseUrl(const uint8_t* aPtr, size_t aLen,
                                       FbParsedUrl* aOut) {
  return fb_parse_url(aPtr, aLen, aOut);
}

/* static */
int32_t FirebloodFastParsers::ParseHttpResponseHead(
    const uint8_t* aPtr, size_t aLen, FbHttpResponseHead* aOutHead,
    FbHttpHeader* aOutHeaders, size_t aMaxHeaders) {
  return fb_parse_http_response_head(aPtr, aLen, aOutHead, aOutHeaders,
                                     aMaxHeaders);
}

/* static */
int32_t FirebloodFastParsers::ParseMime(const uint8_t* aPtr, size_t aLen,
                                        FbParsedMime* aOut) {
  return fb_parse_mime(aPtr, aLen, aOut);
}

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO
