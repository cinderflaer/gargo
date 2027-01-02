/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "SVGDataParser.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#include "SVGContentUtils.h"
#include "nsContentUtils.h"

namespace mozilla {

SVGDataParser::SVGDataParser(const nsAString& aValue) {
  aValue.BeginReading(mIter);
  aValue.EndReading(mEnd);
}

bool SVGDataParser::SkipCommaWsp() {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    const char16_t* fbBegin = mIter.get();
    const char16_t* fbEnd = mEnd.get();
    if (fbBegin <= fbEnd) {
      uint64_t fbConsumed = 0;
      const int32_t fbRc = fb_dom_svg_skip_comma_wsp_u16(
          reinterpret_cast<const uint16_t*>(fbBegin),
          static_cast<uint64_t>(fbEnd - fbBegin), &fbConsumed);
      if (fbRc == 0 || fbRc == 1) {
        if (fbConsumed > 0) {
          mIter.advance(static_cast<ptrdiff_t>(fbConsumed));
        }
        return fbRc == 1;
      }
    }
  }
#endif
  if (!SkipWsp()) {
    // end of string
    return false;
  }
  if (*mIter != ',') {
    return true;
  }
  ++mIter;
  return SkipWsp();
}

bool SVGDataParser::SkipWsp() {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    const char16_t* fbBegin = mIter.get();
    const char16_t* fbEnd = mEnd.get();
    if (fbBegin <= fbEnd) {
      uint64_t fbConsumed = 0;
      const int32_t fbRc = fb_dom_svg_skip_wsp_u16(
          reinterpret_cast<const uint16_t*>(fbBegin),
          static_cast<uint64_t>(fbEnd - fbBegin), &fbConsumed);
      if (fbRc == 0 || fbRc == 1) {
        if (fbConsumed > 0) {
          mIter.advance(static_cast<ptrdiff_t>(fbConsumed));
        }
        return fbRc == 1;
      }
    }
  }
#endif
  while (mIter != mEnd) {
    if (!nsContentUtils::IsHTMLWhitespace(*mIter)) {
      return true;
    }
    ++mIter;
  }
  return false;
}

}  // namespace mozilla
