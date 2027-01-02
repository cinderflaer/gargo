/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// HttpLog.h should generally be included first
#include "nsHttpAuthCache.h"

#include <algorithm>

#include "HttpLog.h"
#include "mozilla/DebugOnly.h"
#include "mozilla/Services.h"
#include "nsCRT.h"
#include "nsIObserverService.h"
#include "nsNetUtil.h"
#include "nsString.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

static inline void GetAuthKey(const nsACString& scheme, const nsACString& host,
                              int32_t port, nsACString const& originSuffix,
                              nsCString& key) {
  key.Truncate();
  key.Append(originSuffix);
  key.Append(':');
  key.Append(scheme);
  key.AppendLiteral("://");
  key.Append(host);
  key.Append(':');
  key.AppendInt(port);
}

//-----------------------------------------------------------------------------
// nsHttpAuthCache <public>
//-----------------------------------------------------------------------------
NS_IMPL_ISUPPORTS(nsHttpAuthCache, nsIHttpAuthCache, nsIObserver,
                  nsISupportsWeakReference)

NS_IMETHODIMP
nsHttpAuthCache::GetEntries(nsTArray<RefPtr<nsIHttpAuthEntry>>& aEntries) {
  for (auto iter = mDB.Iter(); !iter.Done(); iter.Next()) {
    nsHttpAuthNode* node = iter.Data().get();
    for (auto& entry : node->mList) {
      auto* tmp = entry.get();
      aEntries.AppendElement(tmp);
    }
  }

  return NS_OK;
}

NS_IMETHODIMP
nsHttpAuthCache::ClearEntry(nsIHttpAuthEntry* aEntry) {
  NS_ENSURE_ARG_POINTER(aEntry);

  for (auto iter = mDB.Iter(); !iter.Done(); iter.Next()) {
    nsHttpAuthNode* node = iter.Data().get();

    for (auto& entry : node->mList) {
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_http_authc_ptr_eq_match(entry.get() == aEntry ? 1u : 0u) != 0) {
        node->mList.RemoveElement(entry);
        if (fb_http_authc_node_empty_after_remove(node->EntryCount()) != 0) {
#else
      if (entry.get() == aEntry) {
        node->mList.RemoveElement(entry);
        if (node->EntryCount() == 0) {
#endif
          iter.Remove();
        }
        return NS_OK;
      }
    }
  }
  return NS_ERROR_NOT_AVAILABLE;
}

nsHttpAuthCache::nsHttpAuthCache() : mDB(128) {
  LOG(("nsHttpAuthCache::nsHttpAuthCache %p", this));
}

// Observer registration must happen after construction: weak registration QIs
// |this| for nsISupportsWeakReference, and the transient AddRef/Release would
// destroy the object mid-construction (before its owning RefPtr exists).
void nsHttpAuthCache::Init() {
  nsCOMPtr<nsIObserverService> obsSvc = services::GetObserverService();
  if (obsSvc) {
    MOZ_ALWAYS_SUCCEEDS(
        obsSvc->AddObserver(this, "clear-origin-attributes-data", true));
  }
}

nsHttpAuthCache::~nsHttpAuthCache() {
  LOG(("nsHttpAuthCache::~nsHttpAuthCache %p", this));

  // Weak reference: auto-nulls on destruction, so no RemoveObserver needed.
  ClearAll();
}

nsresult nsHttpAuthCache::GetAuthEntryForPath(const nsACString& scheme,
                                              const nsACString& host,
                                              int32_t port,
                                              const nsACString& path,
                                              nsACString const& originSuffix,
                                              RefPtr<nsHttpAuthEntry>& entry) {
  LOG(("nsHttpAuthCache::GetAuthEntryForPath %p [path=%s]\n", this,
       PromiseFlatCString(path).get()));

  nsAutoCString key;
  nsHttpAuthNode* node = LookupAuthNode(scheme, host, port, originSuffix, key);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_authc_has_node(node ? 1u : 0u) == 0) return NS_ERROR_NOT_AVAILABLE;

  entry = node->LookupEntryByPath(path);
  LOG(("  returning %p", entry.get()));
  return fb_http_authc_entry_found(entry ? 1u : 0u) != 0
             ? NS_OK
             : NS_ERROR_NOT_AVAILABLE;
#else
  if (!node) return NS_ERROR_NOT_AVAILABLE;

  entry = node->LookupEntryByPath(path);
  LOG(("  returning %p", entry.get()));
  return entry ? NS_OK : NS_ERROR_NOT_AVAILABLE;
#endif
}

nsresult nsHttpAuthCache::GetAuthEntryForDomain(const nsACString& scheme,
                                                const nsACString& host,
                                                int32_t port,
                                                const nsACString& realm,
                                                nsACString const& originSuffix,
                                                RefPtr<nsHttpAuthEntry>& entry)

{
  LOG(("nsHttpAuthCache::GetAuthEntryForDomain %p [realm=%s]\n", this,
       PromiseFlatCString(realm).get()));

  nsAutoCString key;
  nsHttpAuthNode* node = LookupAuthNode(scheme, host, port, originSuffix, key);
  if (!node) return NS_ERROR_NOT_AVAILABLE;

  entry = node->LookupEntryByRealm(realm);
  LOG(("  returning %p", entry.get()));
  return entry ? NS_OK : NS_ERROR_NOT_AVAILABLE;
}

nsresult nsHttpAuthCache::SetAuthEntry(
    const nsACString& scheme, const nsACString& host, int32_t port,
    const nsACString& path, const nsACString& realm, const nsACString& creds,
    const nsACString& challenge, nsACString const& originSuffix,
    const nsHttpAuthIdentity* ident, nsISupports* metadata) {
  nsresult rv;

  LOG(("nsHttpAuthCache::SetAuthEntry %p [realm=%s path=%s metadata=%p]\n",
       this, PromiseFlatCString(realm).get(), PromiseFlatCString(path).get(),
       metadata));

  nsAutoCString key;
  nsHttpAuthNode* node = LookupAuthNode(scheme, host, port, originSuffix, key);

  if (!node) {
    // create a new entry node and set the given entry
    auto node = UniquePtr<nsHttpAuthNode>(new nsHttpAuthNode);
    LOG(("  new nsHttpAuthNode %p for key='%s'", node.get(), key.get()));
    rv = node->SetAuthEntry(path, realm, creds, challenge, ident, metadata);
    if (NS_FAILED(rv)) {
      return rv;
    }

    mDB.InsertOrUpdate(key, std::move(node));
    return NS_OK;
  }

  return node->SetAuthEntry(path, realm, creds, challenge, ident, metadata);
}

void nsHttpAuthCache::ClearAuthEntry(const nsACString& scheme,
                                     const nsACString& host, int32_t port,
                                     const nsACString& realm,
                                     nsACString const& originSuffix) {
  nsAutoCString key;
  GetAuthKey(scheme, host, port, originSuffix, key);
  LOG(("nsHttpAuthCache::ClearAuthEntry %p key='%s'\n", this, key.get()));
  mDB.Remove(key);
}

void nsHttpAuthCache::ClearAll() {
  LOG(("nsHttpAuthCache::ClearAll %p\n", this));
  mDB.Clear();
}

//-----------------------------------------------------------------------------
// nsHttpAuthCache <private>
//-----------------------------------------------------------------------------

nsHttpAuthNode* nsHttpAuthCache::LookupAuthNode(const nsACString& scheme,
                                                const nsACString& host,
                                                int32_t port,
                                                nsACString const& originSuffix,
                                                nsCString& key) {
  GetAuthKey(scheme, host, port, originSuffix, key);
  nsHttpAuthNode* result = mDB.Get(key);

  LOG(("nsHttpAuthCache::LookupAuthNode %p key='%s' found node=%p", this,
       key.get(), result));
  return result;
}

NS_IMETHODIMP
nsHttpAuthCache::Observe(nsISupports* subject, const char* topic,
                         const char16_t* data_unicode) {
  OriginAttributesPattern pattern;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_authc_pattern_init_ok(
          pattern.Init(nsDependentString(data_unicode)) ? 1u : 0u) == 0) {
#else
  if (!pattern.Init(nsDependentString(data_unicode))) {
#endif
    NS_ERROR("Cannot parse origin attributes pattern");
    return NS_ERROR_FAILURE;
  }

  ClearOriginData(pattern);
  return NS_OK;
}

void nsHttpAuthCache::ClearOriginData(OriginAttributesPattern const& pattern) {
  LOG(("nsHttpAuthCache::ClearOriginData %p", this));

  for (auto iter = mDB.Iter(); !iter.Done(); iter.Next()) {
    const nsACString& key = iter.Key();

    // Extract the origin attributes suffix from the key.
    int32_t colon = key.FindChar(':');
    MOZ_ASSERT(colon != kNotFound);
    nsDependentCSubstring oaSuffix = StringHead(key, colon);

    // Build the OriginAttributes object of it...
    OriginAttributes oa;
    DebugOnly<bool> rv = oa.PopulateFromSuffix(oaSuffix);
    MOZ_ASSERT(rv);

    // ...and match it against the given pattern.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_authc_should_remove_origin(pattern.Matches(oa) ? 1u : 0u) !=
        0) {
#else
    if (pattern.Matches(oa)) {
#endif
      iter.Remove();
    }
  }
}

void nsHttpAuthCache::CollectKeys(nsTArray<nsCString>& aValue) {
  AppendToArray(aValue, mDB.Keys());
}

//-----------------------------------------------------------------------------
// nsHttpAuthIdentity
//-----------------------------------------------------------------------------

void nsHttpAuthIdentity::Clear() {
  mUser.Truncate();
  mPass.Truncate();
  mDomain.Truncate();
}

bool nsHttpAuthIdentity::Equals(const nsHttpAuthIdentity& ident) const {
  // we could probably optimize this with a single loop, but why bother?
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_http_authc_ident_all_equal(mUser == ident.mUser ? 1u : 0u,
                                       mPass == ident.mPass ? 1u : 0u,
                                       mDomain == ident.mDomain ? 1u : 0u) != 0;
#else
  return mUser == ident.mUser && mPass == ident.mPass &&
         mDomain == ident.mDomain;
#endif
}

NS_IMPL_ISUPPORTS(AuthIdentity, nsIHttpAuthIdentity)

NS_IMETHODIMP
AuthIdentity::GetDomain(nsAString& aDomain) {
  aDomain = mIdent.Domain();
  return NS_OK;
}

NS_IMETHODIMP
AuthIdentity::GetUser(nsAString& aUser) {
  aUser = mIdent.User();
  return NS_OK;
}

NS_IMETHODIMP
AuthIdentity::GetPassword(nsAString& aPassword) {
  aPassword = mIdent.Password();
  return NS_OK;
}

//-----------------------------------------------------------------------------
// nsHttpAuthEntry
//-----------------------------------------------------------------------------
NS_IMPL_ISUPPORTS(nsHttpAuthEntry, nsIHttpAuthEntry)

NS_IMETHODIMP
nsHttpAuthEntry::GetRealm(nsACString& aRealm) {
  aRealm = mRealm;
  return NS_OK;
}

NS_IMETHODIMP
nsHttpAuthEntry::GetCreds(nsACString& aCreds) {
  aCreds = mCreds;
  return NS_OK;
}

NS_IMETHODIMP
nsHttpAuthEntry::GetChallenge(nsACString& aChallenge) {
  aChallenge = mChallenge;
  return NS_OK;
}

NS_IMETHODIMP
nsHttpAuthEntry::GetDomain(nsAString& aDomain) {
  aDomain = mIdent.Domain();
  return NS_OK;
}

NS_IMETHODIMP
nsHttpAuthEntry::GetUser(nsAString& aUser) {
  aUser = mIdent.User();
  return NS_OK;
}

NS_IMETHODIMP
nsHttpAuthEntry::GetPassword(nsAString& aPass) {
  aPass = mIdent.Password();
  return NS_OK;
}

NS_IMETHODIMP
nsHttpAuthEntry::GetIdentity(nsIHttpAuthIdentity** aIdentity) {
  NS_ENSURE_ARG_POINTER(aIdentity);
  RefPtr<nsIHttpAuthIdentity> ident = new AuthIdentity(mIdent);
  ident.forget(aIdentity);
  return NS_OK;
}

nsresult nsHttpAuthEntry::AddPath(const nsACString& aPath) {
  for (const auto& p : mPaths) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_http_auth_path_covered(
            reinterpret_cast<const uint8_t*>(aPath.BeginReading()),
            aPath.Length(),
            reinterpret_cast<const uint8_t*>(p.BeginReading()),
            p.Length()) == 1) {
      return NS_OK;  // subpath already exists in the list
    }
#else
    if (StringBeginsWith(aPath, p)) {
      return NS_OK;  // subpath already exists in the list
    }
#endif
  }

  mPaths.AppendElement(aPath);
  return NS_OK;
}

nsresult nsHttpAuthEntry::Set(const nsACString& path, const nsACString& realm,
                              const nsACString& creds, const nsACString& chall,
                              const nsHttpAuthIdentity* ident,
                              nsISupports* metadata) {
#ifdef MOZ_FIREBLOOD_GECKO
  const int32_t identAct = fb_http_authc_should_init_ident(
      ident ? 1u : 0u, mIdent.IsEmpty() ? 1u : 0u);
  if (identAct == 0) {
    mIdent = *ident;
  } else if (identAct == 1) {
    mIdent.Clear();
  }
#else
  if (ident) {
    mIdent = *ident;
  } else if (mIdent.IsEmpty()) {
    // If we are not given an identity and our cached identity has not been
    // initialized yet (so is currently empty), initialize it now by
    // filling it with nulls.  We need to do that because consumers expect
    // that mIdent is initialized after this function returns.
    mIdent.Clear();
  }
#endif

  nsresult rv = AddPath(path);
  if (NS_FAILED(rv)) {
    return rv;
  }

  mRealm = realm;
  mCreds = creds;
  mChallenge = chall;
  mMetaData = metadata;

  return NS_OK;
}

//-----------------------------------------------------------------------------
// nsHttpAuthNode
//-----------------------------------------------------------------------------

nsHttpAuthNode::nsHttpAuthNode() {
  LOG(("Creating nsHttpAuthNode @%p\n", this));
}

nsHttpAuthNode::~nsHttpAuthNode() {
  LOG(("Destroying nsHttpAuthNode @%p\n", this));

  mList.Clear();
}

nsHttpAuthEntry* nsHttpAuthNode::LookupEntryByPath(const nsACString& aPath) {
  // look for an entry that either matches or contains this directory.
  // ie. we'll give out credentials if the given directory is a sub-
  // directory of an existing entry.
  for (uint32_t i = 0; i < mList.Length(); ++i) {
    const auto& entry = mList[i];

    for (const auto& entryPath : entry->mPaths) {
      // proxy auth entries have no path, so require exact match on
      // empty path string.
#ifdef MOZ_FIREBLOOD_GECKO
      const int32_t matchKind = fb_http_authc_path_match_kind(
          entryPath.IsEmpty() ? 1u : 0u, aPath.IsEmpty() ? 1u : 0u);
      if (matchKind == 0) {
        return entry.get();
      } else if (matchKind == 1 && StringBeginsWith(aPath, entryPath)) {
        return entry.get();
      }
#else
      if (entryPath.IsEmpty()) {
        if (aPath.IsEmpty()) {
          return entry.get();
        }
      } else if (StringBeginsWith(aPath, entryPath)) {
        return entry.get();
      }
#endif
    }
  }
  return nullptr;
}

nsHttpAuthNode::EntryList::const_iterator nsHttpAuthNode::LookupEntryItrByRealm(
    const nsACString& realm) const {
  return std::find_if(mList.cbegin(), mList.cend(), [&realm](const auto& val) {
    return realm.Equals(val->Realm());
  });
}

nsHttpAuthEntry* nsHttpAuthNode::LookupEntryByRealm(const nsACString& realm) {
  auto itr = LookupEntryItrByRealm(realm);
  if (itr != mList.cend()) {
    return itr->get();
  }

  return nullptr;
}

nsresult nsHttpAuthNode::SetAuthEntry(const nsACString& path,
                                      const nsACString& realm,
                                      const nsACString& creds,
                                      const nsACString& challenge,
                                      const nsHttpAuthIdentity* ident,
                                      nsISupports* metadata) {
  // look for an entry with a matching realm
  RefPtr<nsHttpAuthEntry> entry = LookupEntryByRealm(realm);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_authc_should_insert_new_entry(entry ? 1u : 0u) != 0) {
#else
  if (!entry) {
#endif
    // We want the latest identity be at the begining of the list so that
    // the newest working credentials are sent first on new requests.
    // Changing a realm is sometimes used to "timeout" authrozization.
    entry = new nsHttpAuthEntry(path, realm, creds, challenge, ident, metadata);
    mList.InsertElementAt(0, entry);
  } else {
    // update the entry...
    nsresult rv = entry->Set(path, realm, creds, challenge, ident, metadata);
    NS_ENSURE_SUCCESS(rv, rv);
  }

  return NS_OK;
}

void nsHttpAuthNode::ClearAuthEntry(const nsACString& realm) {
  auto idx = LookupEntryItrByRealm(realm);
  if (idx != mList.cend()) {
    mList.RemoveElementAt(idx);
  }
}

}  // namespace net
}  // namespace mozilla
