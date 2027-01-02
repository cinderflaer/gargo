/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsComponentManagerUtils.h"
#include "nsIMutableArray.h"
#include "nsUrlClassifierInfo.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ISUPPORTS(nsUrlClassifierPositiveCacheEntry,
                  nsIUrlClassifierPositiveCacheEntry)

nsUrlClassifierPositiveCacheEntry::nsUrlClassifierPositiveCacheEntry()
#ifdef MOZ_FIREBLOOD_GECKO
    : expirySec(fb_media_uci_default_expiry()) {}
#else
    : expirySec(-1) {}
#endif

NS_IMETHODIMP
nsUrlClassifierPositiveCacheEntry::GetExpiry(int64_t* aExpiry) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_uci_no_out_ptr(aExpiry ? 1 : 0) != 0) {
#else
  if (!aExpiry) {
#endif
    return NS_ERROR_NULL_POINTER;
  }

  *aExpiry = expirySec;
  return NS_OK;
}

NS_IMETHODIMP
nsUrlClassifierPositiveCacheEntry::GetFullhash(nsACString& aFullHash) {
  aFullHash = fullhash;
  return NS_OK;
}

NS_IMPL_ISUPPORTS(nsUrlClassifierCacheEntry, nsIUrlClassifierCacheEntry)

nsUrlClassifierCacheEntry::nsUrlClassifierCacheEntry() : expirySec(-1) {}

NS_IMETHODIMP
nsUrlClassifierCacheEntry::GetPrefix(nsACString& aPrefix) {
  aPrefix = prefix;
  return NS_OK;
}

NS_IMETHODIMP
nsUrlClassifierCacheEntry::GetExpiry(int64_t* aExpiry) {
  if (!aExpiry) {
    return NS_ERROR_NULL_POINTER;
  }

  *aExpiry = expirySec;
  return NS_OK;
}

NS_IMETHODIMP
nsUrlClassifierCacheEntry::GetMatches(nsIArray** aMatches) {
  if (!aMatches) {
    return NS_ERROR_NULL_POINTER;
  }

  nsCOMPtr<nsIMutableArray> array(do_CreateInstance(NS_ARRAY_CONTRACTID));

#ifdef MOZ_FIREBLOOD_GECKO
  for (uint32_t i = 0;
       fb_media_uci_has_match_idx(i, static_cast<uint64_t>(matches.Length())) !=
       0;
       i = fb_media_uci_next_idx(i)) {
#else
  for (uint32_t i = 0; i < matches.Length(); i++) {
#endif
    array->AppendElement(matches[i]);
  }

  NS_ADDREF(*aMatches = array);

  return NS_OK;
}

NS_IMPL_ISUPPORTS(nsUrlClassifierCacheInfo, nsIUrlClassifierCacheInfo)

nsUrlClassifierCacheInfo::nsUrlClassifierCacheInfo() = default;

NS_IMETHODIMP
nsUrlClassifierCacheInfo::GetTable(nsACString& aTable) {
  aTable = table;
  return NS_OK;
}

NS_IMETHODIMP
nsUrlClassifierCacheInfo::GetEntries(nsIArray** aEntries) {
  if (!aEntries) {
    return NS_ERROR_NULL_POINTER;
  }

  nsCOMPtr<nsIMutableArray> array(do_CreateInstance(NS_ARRAY_CONTRACTID));

#ifdef MOZ_FIREBLOOD_GECKO
  for (uint32_t i = 0;
       fb_media_uci_has_entry_idx(i, static_cast<uint64_t>(entries.Length())) !=
       0;
       i = fb_media_uci_next_idx(i)) {
#else
  for (uint32_t i = 0; i < entries.Length(); i++) {
#endif
    array->AppendElement(entries[i]);
  }

  NS_ADDREF(*aEntries = array);

  return NS_OK;
}
