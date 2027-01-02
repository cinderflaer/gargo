/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FileSystemHelpers.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#include "nsString.h"

namespace mozilla::dom::fs {

bool IsValidName(const mozilla::dom::fs::Name& aName) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (aName.IsVoid() || aName.Length() == 0) {
    return false;
  }
#  ifdef XP_WIN
  const uint32_t rejectBackslash = 1u;
#  else
  const uint32_t rejectBackslash = 0u;
#  endif
  return fb_dom_fs_is_valid_name_u16(
             reinterpret_cast<const uint16_t*>(aName.BeginReading()),
             aName.Length(), rejectBackslash) != 0;
#else
  return !(aName.IsVoid() || aName.Length() == 0 ||
#  ifdef XP_WIN
           aName.FindChar('\\') != kNotFound ||
#  endif
           aName.FindChar('/') != kNotFound || aName.EqualsLiteral(".") ||
           aName.EqualsLiteral(".."));
#endif
}

}  // namespace mozilla::dom::fs
