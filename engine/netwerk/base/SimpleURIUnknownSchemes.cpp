/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "SimpleURIUnknownSchemes.h"

#include "mozilla/StaticPrefs_network.h"
#include "nsCharSeparatedTokenizer.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

static mozilla::LazyLogModule gURLLog("URL");

namespace mozilla::net {

nsTArray<nsCString> ParseUriSchemes(const nsCString& inputStrList) {
  nsTArray<nsCString> result;
  for (const auto& scheme : inputStrList.Split(',')) {
    nsCString* str = result.AppendElement(scheme);
    str->StripWhitespace();
  }
  return result;
}

void SimpleURIUnknownSchemes::ParseAndMergePrefSchemes() {
  AutoWriteLock lock(mSchemeLock);
  ParseAndMergePrefSchemesLocked();
}

void SimpleURIUnknownSchemes::ParseAndMergePrefSchemesLocked() {
  nsAutoCString prefListStr;
  Preferences::GetCString(SIMPLE_URI_SCHEMES_PREF, prefListStr);
  nsTArray<nsCString> prefSchemes = ParseUriSchemes(prefListStr);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_suus_has_pref_str(prefSchemes.IsEmpty() ? 1u : 0u) == 0) {
    MergeSimpleURISchemes(nsTArray<nsCString>(), mRemoteSettingsURISchemes);
    return;
  }
#endif
  MergeSimpleURISchemes(prefSchemes, mRemoteSettingsURISchemes);
}

void SimpleURIUnknownSchemes::SetAndMergeRemoteSchemes(
    const nsTArray<nsCString>& remoteSettingsList) {
  MOZ_LOG(gURLLog, LogLevel::Debug,
          ("SimpleURIUnknownSchemes::SetAndMergeRemoteSchemes()"));
  AutoWriteLock lock(mSchemeLock);

  // update the local copy of remote settings schemes in case of pref-update
  mRemoteSettingsURISchemes = remoteSettingsList.Clone();

  // update the merged list with the new remote settings schemes
  ParseAndMergePrefSchemesLocked();
}

void SimpleURIUnknownSchemes::MergeSimpleURISchemes(
    const nsTArray<nsCString>& prefList,
    const nsTArray<nsCString>& remoteSettingsList) {
  mSimpleURISchemes.Clear();
  for (const nsCString& scheme : prefList) {
    mSimpleURISchemes.Insert(scheme);
  }
  for (const nsCString& scheme : remoteSettingsList) {
    mSimpleURISchemes.Insert(scheme);
  }
}

bool SimpleURIUnknownSchemes::IsSimpleURIUnknownScheme(
    const nsACString& aScheme) {
  AutoReadLock lock(mSchemeLock);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_net_suus_contains(mSimpleURISchemes.Contains(aScheme) ? 1u : 0u) !=
         0;
#else
  return mSimpleURISchemes.Contains(aScheme);
#endif
}

void SimpleURIUnknownSchemes::GetRemoteSchemes(nsTArray<nsCString>& aArray) {
  aArray.Clear();
  AutoReadLock lock(mSchemeLock);
  for (const auto& uri : mRemoteSettingsURISchemes) {
    aArray.AppendElement(uri);
  }
}

}  // namespace mozilla::net
