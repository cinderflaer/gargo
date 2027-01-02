/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/* Unix-specific local file uri parsing */
#include "mozilla/Utf8.h"
#include "nsEscape.h"
#include "nsIFile.h"
#include "nsNativeCharsetUtils.h"
#include "nsURLHelper.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using mozilla::IsUtf8;

nsresult net_GetURLSpecFromActualFile(nsIFile* aFile, nsACString& result) {
  nsresult rv;
  nsAutoCString nativePath, ePath;
  nsAutoString path;

  rv = aFile->GetNativePath(nativePath);
  if (NS_FAILED(rv)) return rv;

  // Convert to unicode and back to check correct conversion to native charset
  NS_CopyNativeToUnicode(nativePath, path);
  NS_CopyUnicodeToNative(path, ePath);

  // Use UTF8 version if conversion was successful
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_urlhu_use_utf8(nativePath == ePath ? 1u : 0u) != 0) {
    CopyUTF16toUTF8(path, ePath);
  } else {
    ePath = std::move(nativePath);
  }
#else
  if (nativePath == ePath) {
    CopyUTF16toUTF8(path, ePath);
  } else {
    ePath = std::move(nativePath);
  }
#endif

  nsAutoCString escPath;
  constexpr auto prefix = "file://"_ns;

  // Escape the path with the directory mask
#ifdef MOZ_FIREBLOOD_GECKO
  const bool escOk =
      NS_EscapeURL(ePath.get(), -1, esc_Directory + esc_Forced, escPath);
  if (fb_net_urlhu_escaped_ok(escOk ? 1u : 0u) != 0) {
    escPath.Insert(prefix, 0);
  } else {
    escPath.Assign(prefix + ePath);
  }
#else
  if (NS_EscapeURL(ePath.get(), -1, esc_Directory + esc_Forced, escPath)) {
    escPath.Insert(prefix, 0);
  } else {
    escPath.Assign(prefix + ePath);
  }
#endif

  // esc_Directory does not escape the semicolons, so if a filename
  // contains semicolons we need to manually escape them.
  // This replacement should be removed in bug #473280
  escPath.ReplaceSubstring(";", "%3b");
  result = std::move(escPath);
  return NS_OK;
}

nsresult net_GetFileFromURLSpec(const nsACString& aURL, nsIFile** result) {
  nsresult rv;

  nsAutoCString directory, fileBaseName, fileExtension, path;

  rv = net_ParseFileURL(aURL, directory, fileBaseName, fileExtension);
  if (NS_FAILED(rv)) return rv;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_urlhu_part_non_empty(directory.IsEmpty() ? 1u : 0u) != 0) {
#else
  if (!directory.IsEmpty()) {
#endif
    rv = NS_EscapeURL(directory, esc_Directory | esc_AlwaysCopy, path,
                      mozilla::fallible);
    if (NS_FAILED(rv)) return rv;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_urlhu_part_non_empty(fileBaseName.IsEmpty() ? 1u : 0u) != 0) {
#else
  if (!fileBaseName.IsEmpty()) {
#endif
    rv = NS_EscapeURL(fileBaseName, esc_FileBaseName | esc_AlwaysCopy, path,
                      mozilla::fallible);
    if (NS_FAILED(rv)) return rv;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_urlhu_part_non_empty(fileExtension.IsEmpty() ? 1u : 0u) != 0) {
#else
  if (!fileExtension.IsEmpty()) {
#endif
    path += '.';
    rv = NS_EscapeURL(fileExtension, esc_FileExtension | esc_AlwaysCopy, path,
                      mozilla::fallible);
    if (NS_FAILED(rv)) return rv;
  }

  NS_UnescapeURL(path);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_urlhu_has_embedded_nul(static_cast<uint64_t>(path.Length()),
                                    static_cast<uint64_t>(strlen(path.get()))) !=
      0) {
    return NS_ERROR_FILE_INVALID_PATH;
  }
#else
  if (path.Length() != strlen(path.get())) return NS_ERROR_FILE_INVALID_PATH;
#endif

  return NS_NewNativeLocalFile(path, result);
}
