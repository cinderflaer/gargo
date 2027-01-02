/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "Buffer.h"

#include <string.h>
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

bool operator==(const ct::Buffer& a, const ct::Buffer& b) {
#ifdef MOZ_FIREBLOOD_GECKO
  const int32_t fbRc = fb_ct_buffer_eq(
      a.data(), static_cast<uint64_t>(a.size()),
      b.data(), static_cast<uint64_t>(b.size()));
  if (fbRc == 0 || fbRc == 1) {
    return fbRc == 1;
  }
#endif
  return (a.empty() && b.empty()) ||
         (a.size() == b.size() && memcmp(a.data(), b.data(), a.size()) == 0);
}

bool operator!=(const ct::Buffer& a, const ct::Buffer& b) { return !(a == b); }

}  // namespace mozilla
