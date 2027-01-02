/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsCOMPtr.h"
#include "nsIFile.h"
#include "nsDependentString.h"
#include "prenv.h"

#ifdef XP_WIN
#  include <windows.h>
#endif

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

// Load the path of a file saved with SaveFileToEnv
already_AddRefed<nsIFile> GetFileFromEnv(const char* name) {
  nsresult rv;
  nsCOMPtr<nsIFile> file;

#ifdef XP_WIN
  WCHAR path[_MAX_PATH];
  if (!GetEnvironmentVariableW(NS_ConvertASCIItoUTF16(name).get(), path,
                               _MAX_PATH))
    return nullptr;

  rv = NS_NewLocalFile(nsDependentString(path), getter_AddRefs(file));
  if (NS_FAILED(rv)) return nullptr;

  return file.forget();
#else
  const char* arg = PR_GetEnv(name);
#  ifdef MOZ_FIREBLOOD_GECKO
  const uint8_t first = arg ? static_cast<uint8_t>(*arg) : 0u;
  if (fb_media_cleu_has_env_str(arg != nullptr ? 1 : 0, first) == 0) {
    return nullptr;
  }
  nsDependentCString envStr(arg);
  if (fb_media_cleu_env_len_valid(static_cast<uint64_t>(envStr.Length())) ==
      0) {
    return nullptr;
  }
  rv = NS_NewNativeLocalFile(envStr, getter_AddRefs(file));
  if (fb_media_cleu_rv_failed(NS_FAILED(rv) ? 1 : 0) != 0) {
    return nullptr;
  }
  if (fb_media_cleu_has_file(file != nullptr ? 1 : 0) == 0) {
    return nullptr;
  }
  return file.forget();
#  else
  if (!arg || !*arg) {
    return nullptr;
  }

  rv = NS_NewNativeLocalFile(nsDependentCString(arg), getter_AddRefs(file));
  if (NS_FAILED(rv)) {
    return nullptr;
  }

  return file.forget();
#  endif
#endif
}

}  // namespace mozilla
