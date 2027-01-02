/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/storage/StoragePathUtil.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include <cctype>

#include "nsEscape.h"
#include "nsString.h"

namespace mozilla::storage {

void PreparePathForURI(nsACString& aPath) {
#ifdef _WIN32
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_storage_is_win_verbatim_prefix(
          reinterpret_cast<const uint8_t*>(aPath.BeginReading()),
          static_cast<uint64_t>(aPath.Length())) != 0) {
    aPath.Cut(0, 4);
  }

  aPath.ReplaceChar('\\', '/');
  if (fb_mod_storage_is_drive_prefix(
          reinterpret_cast<const uint8_t*>(aPath.BeginReading()),
          static_cast<uint64_t>(aPath.Length())) != 0) {
    aPath.Insert('/', 0);
  }
#else
  if (aPath.Find(R"(\\?\)") == 0) {
    aPath.Cut(0, 4);
  }

  aPath.ReplaceChar('\\', '/');
  if (aPath.Length() >= 2 && std::isalpha(aPath[0]) && aPath[1] == ':') {
    aPath.Insert('/', 0);
  }
#endif
#endif
  nsAutoCString escaped;
  if (NS_EscapeURLSpan(aPath, esc_FilePath | esc_Forced, escaped)) {
    aPath = escaped;
  }
}

}  // namespace mozilla::storage
