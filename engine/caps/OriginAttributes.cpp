/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/OriginAttributes.h"

#include "mozilla/Assertions.h"
#include "mozilla/Preferences.h"
#include "mozilla/dom/BlobURLProtocolHandler.h"
#include "mozilla/dom/quota/QuotaManager.h"
#include "nsCharSeparatedTokenizer.h"
#include "nsIEffectiveTLDService.h"
#include "nsIURI.h"
#include "nsNetCID.h"
#include "nsNetUtil.h"
#include "nsString.h"
#include "nsURLHelper.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

static const char kSourceChar = ':';
static const char kSanitizedChar = '+';

namespace mozilla {

static void MakeTopLevelInfo(const nsACString& aScheme, const nsACString& aHost,
                             bool aForeignByAncestorContext, bool aUseSite,
                             nsAString& aTopLevelInfo) {
  if (!aUseSite) {
    aTopLevelInfo.Assign(NS_ConvertUTF8toUTF16(aHost));
    return;
  }

  // Note: If you change the serialization of the partition-key, please update
  // StoragePrincipalHelper.cpp too.

  nsAutoCString site;
  site.AssignLiteral("(");
  site.Append(aScheme);
  site.Append(",");
  site.Append(aHost);
  if (aForeignByAncestorContext) {
    site.Append(",f");
  }
  site.AppendLiteral(")");

  aTopLevelInfo.Assign(NS_ConvertUTF8toUTF16(site));
}

static void PopulateTopLevelInfoFromURI(const bool aIsTopLevelDocument,
                                        nsIURI* aURI,
                                        bool aForeignByAncestorContext,
                                        bool aIsFirstPartyEnabled, bool aForced,
                                        bool aUseSite,
                                        nsString OriginAttributes::* aTarget,
                                        OriginAttributes& aOriginAttributes) {
  nsresult rv;

  if (!aURI) {
    return;
  }

  // If the prefs are off or this is not a top level load, bail out.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_oattr_clear_fpd_a(aIsFirstPartyEnabled ? 1 : 0, aIsTopLevelDocument ? 1 : 0, aForced ? 1 : 0) != 0) {
#else
  if ((!aIsFirstPartyEnabled || !aIsTopLevelDocument) && !aForced) {
#endif
    return;
  }

  nsAString& topLevelInfo = aOriginAttributes.*aTarget;

  nsAutoCString scheme;
  nsCOMPtr<nsIURI> uri = aURI;
  // The URI could be nested (for example view-source:http://example.com), in
  // that case we want to get the innermost URI (http://example.com).
  nsCOMPtr<nsINestedURI> nestedURI;
  do {
    NS_ENSURE_SUCCESS_VOID(uri->GetScheme(scheme));
    nestedURI = do_QueryInterface(uri);
    // We can't just use GetInnermostURI on the nested URI, since that would
    // also unwrap some about: URIs to hidden moz-safe-about: URIs, which we do
    // not want. Thus we loop through with GetInnerURI until the URI isn't
    // nested anymore or we encounter a about: scheme.
#ifdef MOZ_FIREBLOOD_GECKO
  } while (nestedURI &&
           fb_mod_oa_scheme_kind(
               reinterpret_cast<const uint8_t*>(scheme.get()),
               static_cast<uint64_t>(scheme.Length())) != 1 &&
           NS_SUCCEEDED(nestedURI->GetInnerURI(getter_AddRefs(uri))));
#else
  } while (nestedURI && !scheme.EqualsLiteral("about") &&
           NS_SUCCEEDED(nestedURI->GetInnerURI(getter_AddRefs(uri))));
#endif

  // Use the creator origin's URI if we're passed a blob URI.
#ifdef MOZ_FIREBLOOD_GECKO
  int32_t fb_scheme_kind = fb_mod_oa_scheme_kind(
      reinterpret_cast<const uint8_t*>(scheme.get()),
      static_cast<uint64_t>(scheme.Length()));
  if (fb_scheme_kind == 2) {
    nsCOMPtr<nsIPrincipal> blobPrincipal;
    NS_ENSURE_TRUE_VOID(dom::BlobURLProtocolHandler::GetBlobURLPrincipal(
        uri, aOriginAttributes, getter_AddRefs(blobPrincipal)));
    uri = blobPrincipal->GetURI();
    NS_ENSURE_TRUE_VOID(uri);
    NS_ENSURE_SUCCESS_VOID(uri->GetScheme(scheme));
    fb_scheme_kind = fb_mod_oa_scheme_kind(
        reinterpret_cast<const uint8_t*>(scheme.get()),
        static_cast<uint64_t>(scheme.Length()));
  }

  if (fb_scheme_kind == 1) {
    MakeTopLevelInfo(scheme, nsLiteralCString(ABOUT_URI_FIRST_PARTY_DOMAIN),
                     aForeignByAncestorContext, aUseSite, topLevelInfo);
    return;
  }

  // If a null principal URI was provided, extract the UUID portion of the URI
  // to use for the first-party domain.
  if (fb_scheme_kind == 3) {
    // Get the UUID portion of the URI, ignoring the precursor principal.
    nsAutoCString filePath;
    rv = uri->GetFilePath(filePath);
    MOZ_ASSERT(NS_SUCCEEDED(rv));
    // Remove the `{}` characters from both ends.
    filePath.Mid(filePath, 1, filePath.Length() - 2);
    filePath.AppendLiteral(".mozilla");
    // Store the generated file path.
    topLevelInfo = NS_ConvertUTF8toUTF16(filePath);
    return;
  }

  // Add-on and ai: principals should never get any first-party domain
  // attributes in order to guarantee their storage integrity when switching
  // FPI on and off.
  if (fb_scheme_kind == 4 || fb_scheme_kind == 5) {
    return;
  }
#else
  if (scheme.EqualsLiteral("blob")) {
    nsCOMPtr<nsIPrincipal> blobPrincipal;
    NS_ENSURE_TRUE_VOID(dom::BlobURLProtocolHandler::GetBlobURLPrincipal(
        uri, aOriginAttributes, getter_AddRefs(blobPrincipal)));
    uri = blobPrincipal->GetURI();
    NS_ENSURE_TRUE_VOID(uri);
    NS_ENSURE_SUCCESS_VOID(uri->GetScheme(scheme));
  }

  if (scheme.EqualsLiteral("about")) {
    MakeTopLevelInfo(scheme, nsLiteralCString(ABOUT_URI_FIRST_PARTY_DOMAIN),
                     aForeignByAncestorContext, aUseSite, topLevelInfo);
    return;
  }

  // If a null principal URI was provided, extract the UUID portion of the URI
  // to use for the first-party domain.
  if (scheme.EqualsLiteral("moz-nullprincipal")) {
    // Get the UUID portion of the URI, ignoring the precursor principal.
    nsAutoCString filePath;
    rv = uri->GetFilePath(filePath);
    MOZ_ASSERT(NS_SUCCEEDED(rv));
    // Remove the `{}` characters from both ends.
    filePath.Mid(filePath, 1, filePath.Length() - 2);
    filePath.AppendLiteral(".mozilla");
    // Store the generated file path.
    topLevelInfo = NS_ConvertUTF8toUTF16(filePath);
    return;
  }

  // Add-on and ai: principals should never get any first-party domain
  // attributes in order to guarantee their storage integrity when switching
  // FPI on and off.
  if (scheme.EqualsLiteral("moz-extension") || scheme.EqualsLiteral("ai")) {
    return;
  }
#endif

  nsCOMPtr<nsIEffectiveTLDService> tldService =
      do_GetService(NS_EFFECTIVETLDSERVICE_CONTRACTID);
  MOZ_ASSERT(tldService);
  NS_ENSURE_TRUE_VOID(tldService);

  nsAutoCString baseDomain;
  rv = tldService->GetBaseDomain(uri, 0, baseDomain);
  if (NS_SUCCEEDED(rv)) {
    MakeTopLevelInfo(scheme, baseDomain, aForeignByAncestorContext, aUseSite,
                     topLevelInfo);
    return;
  }

  // Saving before rv is overwritten.
  bool isIpAddress = (rv == NS_ERROR_HOST_IS_IP_ADDRESS);
  bool isInsufficientDomainLevels = (rv == NS_ERROR_INSUFFICIENT_DOMAIN_LEVELS);

  nsAutoCString host;
  rv = uri->GetHost(host);
  NS_ENSURE_SUCCESS_VOID(rv);

  if (isIpAddress) {
    // If the host is an IPv4/IPv6 address, we still accept it as a
    // valid topLevelInfo.
    nsAutoCString ipAddr;

    if (net_IsValidIPv6Addr(host)) {
      // According to RFC2732, the host of an IPv6 address should be an
      // IPv6reference. The GetHost() of nsIURI will only return the IPv6
      // address. So, we need to convert it back to IPv6reference here.
      ipAddr.AssignLiteral("[");
      ipAddr.Append(host);
      ipAddr.AppendLiteral("]");
    } else {
      ipAddr = host;
    }
    MakeTopLevelInfo(scheme, ipAddr, aForeignByAncestorContext, aUseSite,
                     topLevelInfo);
    return;
  }

  if (aUseSite) {
    MakeTopLevelInfo(scheme, host, aForeignByAncestorContext, aUseSite,
                     topLevelInfo);
    return;
  }

  if (isInsufficientDomainLevels) {
    nsAutoCString publicSuffix;
    rv = tldService->GetPublicSuffix(uri, publicSuffix);
    if (NS_SUCCEEDED(rv)) {
      MakeTopLevelInfo(scheme, publicSuffix, aForeignByAncestorContext,
                       aUseSite, topLevelInfo);
      return;
    }
  }
}

void OriginAttributes::SetFirstPartyDomain(const bool aIsTopLevelDocument,
                                           nsIURI* aURI, bool aForced) {
  PopulateTopLevelInfoFromURI(
      aIsTopLevelDocument, aURI, false, IsFirstPartyEnabled(), aForced,
      StaticPrefs::privacy_firstparty_isolate_use_site(),
      &OriginAttributes::mFirstPartyDomain, *this);
}

void OriginAttributes::SetFirstPartyDomain(const bool aIsTopLevelDocument,
                                           const nsACString& aDomain) {
  SetFirstPartyDomain(aIsTopLevelDocument, NS_ConvertUTF8toUTF16(aDomain));
}

void OriginAttributes::SetFirstPartyDomain(const bool aIsTopLevelDocument,
                                           const nsAString& aDomain,
                                           bool aForced) {
  // If the pref is off or this is not a top level load, bail out.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_oattr_clear_fpd_b(IsFirstPartyEnabled() ? 1 : 0, aIsTopLevelDocument ? 1 : 0, aForced ? 1 : 0) != 0) {
#else
  if ((!IsFirstPartyEnabled() || !aIsTopLevelDocument) && !aForced) {
#endif
    return;
  }

  mFirstPartyDomain = aDomain;
}

void OriginAttributes::SetPartitionKey(nsIURI* aURI,
                                       bool aForeignByAncestorContext) {
  PopulateTopLevelInfoFromURI(
      false /* aIsTopLevelDocument */, aURI, aForeignByAncestorContext,
      IsFirstPartyEnabled(), true /* aForced */,
      StaticPrefs::privacy_dynamic_firstparty_use_site(),
      &OriginAttributes::mPartitionKey, *this);
}

void OriginAttributes::SetPartitionKey(const nsACString& aOther) {
  SetPartitionKey(NS_ConvertUTF8toUTF16(aOther));
}

void OriginAttributes::SetPartitionKey(const nsAString& aOther) {
  mPartitionKey = aOther;
}

// Keep field order in sync with OriginAttributes::Hash().
void OriginAttributes::CreateSuffix(nsACString& aStr) const {
  URLParams params;
  nsAutoCString value;

  //
  // Important: While serializing any string-valued attributes, perform a
  // release-mode assertion to make sure that they don't contain characters that
  // will break the quota manager when it uses the serialization for file
  // naming.
  //

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_oattr_non_default_ucid(static_cast<uint32_t>(mUserContextId), static_cast<uint32_t>(nsIScriptSecurityManager::DEFAULT_USER_CONTEXT_ID)) != 0) {
#else
  if (mUserContextId != nsIScriptSecurityManager::DEFAULT_USER_CONTEXT_ID) {
#endif
    value.Truncate();
    value.AppendInt(mUserContextId);
    params.Set("userContextId"_ns, value);
  }

  if (mPrivateBrowsingId) {
    value.Truncate();
    value.AppendInt(mPrivateBrowsingId);
    params.Set("privateBrowsingId"_ns, value);
  }

  if (!mFirstPartyDomain.IsEmpty()) {
    nsAutoString sanitizedFirstPartyDomain(mFirstPartyDomain);
    sanitizedFirstPartyDomain.ReplaceChar(kSourceChar, kSanitizedChar);
    params.Set("firstPartyDomain"_ns,
               NS_ConvertUTF16toUTF8(sanitizedFirstPartyDomain));
  }

  if (!mGeckoViewSessionContextId.IsEmpty()) {
    nsAutoString sanitizedGeckoViewUserContextId(mGeckoViewSessionContextId);
    sanitizedGeckoViewUserContextId.ReplaceChar(
        dom::quota::QuotaManager::kReplaceChars16, kSanitizedChar);
    params.Set("geckoViewUserContextId"_ns,
               NS_ConvertUTF16toUTF8(sanitizedGeckoViewUserContextId));
  }

  if (!mPartitionKey.IsEmpty()) {
    nsAutoString sanitizedPartitionKey(mPartitionKey);
    sanitizedPartitionKey.ReplaceChar(kSourceChar, kSanitizedChar);
    params.Set("partitionKey"_ns, NS_ConvertUTF16toUTF8(sanitizedPartitionKey));
  }

  aStr.Truncate();

  params.Serialize(value, true);
  // URLParams percent-encodes every character that isn't in its unreserved set.
  // The asterisk is in the unreserved set and is serialized verbatim.
  // Since a hostname may now contain an asterisk (bug 1815926) and the
  // asterisk is illegal in file names on
  // Windows, percent-encode it explicitly. URLParams::Parse decodes it back in
  // PopulateFromSuffix.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_oa_has_wildcard(
          reinterpret_cast<const uint8_t*>(value.BeginReading()),
          static_cast<uint64_t>(value.Length())) != 0) {
    value.ReplaceSubstring("*"_ns, "%2A"_ns);
  }
#else
  value.ReplaceSubstring("*"_ns, "%2A"_ns);
#endif

  if (!value.IsEmpty()) {
    aStr.AppendLiteral("^");
    aStr.Append(value);
  }

// In debug builds, check the whole string for illegal characters too (just in
// case).
#ifdef DEBUG
  nsAutoCString str;
  str.Assign(aStr);
  MOZ_ASSERT(str.FindCharInSet(dom::quota::QuotaManager::kReplaceChars) ==
             kNotFound);
#endif
}

already_AddRefed<nsAtom> OriginAttributes::CreateSuffixAtom() const {
  nsAutoCString suffix;
  CreateSuffix(suffix);
  return NS_Atomize(suffix);
}

void OriginAttributes::CreateAnonymizedSuffix(nsACString& aStr) const {
  OriginAttributes attrs = *this;

  if (!attrs.mFirstPartyDomain.IsEmpty()) {
    attrs.mFirstPartyDomain.AssignLiteral("_anonymizedFirstPartyDomain_");
  }

  if (!attrs.mPartitionKey.IsEmpty()) {
    attrs.mPartitionKey.AssignLiteral("_anonymizedPartitionKey_");
  }

  attrs.CreateSuffix(aStr);
}

bool OriginAttributes::PopulateFromSuffix(const nsACString& aStr) {
  if (aStr.IsEmpty()) {
    return true;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_oa_is_suffix_start(
          reinterpret_cast<const uint8_t*>(aStr.BeginReading()),
          static_cast<uint64_t>(aStr.Length())) == 0) {
    return false;
  }
#else
  if (aStr[0] != '^') {
    return false;
  }
#endif

  // If a non-default mPrivateBrowsingId is passed and is not present in the
  // suffix, then it will retain the id when it should be default according
  // to the suffix. Set to default before iterating to fix this.
  mPrivateBrowsingId = nsIScriptSecurityManager::DEFAULT_PRIVATE_BROWSING_ID;

  // Checking that we are in a pristine state

  MOZ_RELEASE_ASSERT(mUserContextId == 0);
  MOZ_RELEASE_ASSERT(mPrivateBrowsingId == 0);
  MOZ_RELEASE_ASSERT(mFirstPartyDomain.IsEmpty());
  MOZ_RELEASE_ASSERT(mGeckoViewSessionContextId.IsEmpty());
  MOZ_RELEASE_ASSERT(mPartitionKey.IsEmpty());

  return URLParams::Parse(
      Substring(aStr, 1, aStr.Length() - 1), true,
      [this](const nsACString& aName, const nsACString& aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
        switch (fb_mod_oa_suffix_attr_kind(
            reinterpret_cast<const uint8_t*>(aName.BeginReading()),
            static_cast<uint64_t>(aName.Length()))) {
          case 1:
            // Ignore the added jit status
            return true;
          case 2:
#ifdef MOZ_FIREBLOOD_GECKO
            if (fb_mod_oa_is_unit_flag(
                    reinterpret_cast<const uint8_t*>(aValue.BeginReading()),
                    static_cast<uint64_t>(aValue.Length())) == 0) {
              return false;
            }
#else
            if (!aValue.EqualsLiteral("1")) {
              return false;
            }
#endif
            return true;
          case 3:
          case 4:
            // No longer supported. Silently ignore so that legacy origin
            // strings don't cause failures.
            return true;
          case 5: {
#ifdef MOZ_FIREBLOOD_GECKO
            int64_t val = 0;
            NS_ENSURE_TRUE(
                fb_mod_quota_parse_i64(
                    reinterpret_cast<const uint8_t*>(aValue.BeginReading()),
                    static_cast<uint64_t>(aValue.Length()), &val) != 0,
                false);
            NS_ENSURE_TRUE(fb_mod_oa_fits_u32_max(val) != 0, false);
#else
            nsresult rv;
            int64_t val = aValue.ToInteger64(&rv);
            NS_ENSURE_SUCCESS(rv, false);
            NS_ENSURE_TRUE(val <= UINT32_MAX, false);
#endif
            mUserContextId = static_cast<uint32_t>(val);
            return true;
          }
          case 6: {
#ifdef MOZ_FIREBLOOD_GECKO
            int64_t val = 0;
            NS_ENSURE_TRUE(
                fb_mod_quota_parse_i64(
                    reinterpret_cast<const uint8_t*>(aValue.BeginReading()),
                    static_cast<uint64_t>(aValue.Length()), &val) != 0,
                false);
            NS_ENSURE_TRUE(fb_mod_oa_validate_u32_range(val) != 0, false);
#else
            nsresult rv;
            int64_t val = aValue.ToInteger64(&rv);
            NS_ENSURE_SUCCESS(rv, false);
            NS_ENSURE_TRUE(val >= 0 && val <= UINT32_MAX, false);
#endif
            mPrivateBrowsingId = static_cast<uint32_t>(val);
            return true;
          }
          case 7: {
            nsAutoCString firstPartyDomain(aValue);
            firstPartyDomain.ReplaceChar(kSanitizedChar, kSourceChar);
            mFirstPartyDomain.Assign(NS_ConvertUTF8toUTF16(firstPartyDomain));
            return true;
          }
          case 8:
            mGeckoViewSessionContextId.Assign(NS_ConvertUTF8toUTF16(aValue));
            return true;
          case 9: {
            nsAutoCString partitionKey(aValue);
            partitionKey.ReplaceChar(kSanitizedChar, kSourceChar);
            mPartitionKey.Assign(NS_ConvertUTF8toUTF16(partitionKey));
            return true;
          }
          default:
            // No other attributes are supported.
            return false;
        }
#else
        if (aName.EqualsLiteral("disableJit")) {
          // Ignore the added jit status
          return true;
        }

        if (aName.EqualsLiteral("inBrowser")) {
          if (!aValue.EqualsLiteral("1")) {
            return false;
          }

          return true;
        }

        if (aName.EqualsLiteral("addonId") || aName.EqualsLiteral("appId")) {
          // No longer supported. Silently ignore so that legacy origin strings
          // don't cause failures.
          return true;
        }

        if (aName.EqualsLiteral("userContextId")) {
          nsresult rv;
          int64_t val = aValue.ToInteger64(&rv);
          NS_ENSURE_SUCCESS(rv, false);
          NS_ENSURE_TRUE(val <= UINT32_MAX, false);
          mUserContextId = static_cast<uint32_t>(val);

          return true;
        }

        if (aName.EqualsLiteral("privateBrowsingId")) {
          nsresult rv;
          int64_t val = aValue.ToInteger64(&rv);
          NS_ENSURE_SUCCESS(rv, false);
          NS_ENSURE_TRUE(val >= 0 && val <= UINT32_MAX, false);
          mPrivateBrowsingId = static_cast<uint32_t>(val);

          return true;
        }

        if (aName.EqualsLiteral("firstPartyDomain")) {
          nsAutoCString firstPartyDomain(aValue);
          firstPartyDomain.ReplaceChar(kSanitizedChar, kSourceChar);
          mFirstPartyDomain.Assign(NS_ConvertUTF8toUTF16(firstPartyDomain));
          return true;
        }

        if (aName.EqualsLiteral("geckoViewUserContextId")) {
          mGeckoViewSessionContextId.Assign(NS_ConvertUTF8toUTF16(aValue));
          return true;
        }

        if (aName.EqualsLiteral("partitionKey")) {
          nsAutoCString partitionKey(aValue);
          partitionKey.ReplaceChar(kSanitizedChar, kSourceChar);
          mPartitionKey.Assign(NS_ConvertUTF8toUTF16(partitionKey));
          return true;
        }

        // No other attributes are supported.
        return false;
#endif
      });
}

bool OriginAttributes::PopulateFromOrigin(const nsACString& aOrigin,
                                          nsACString& aOriginNoSuffix) {
#ifdef MOZ_FIREBLOOD_GECKO
  uint64_t fb_pos = 0;
  if (fb_mod_oa_find_suffix(
          reinterpret_cast<const uint8_t*>(aOrigin.BeginReading()),
          static_cast<uint64_t>(aOrigin.Length()), &fb_pos) == 0) {
    aOriginNoSuffix = aOrigin;
    return true;
  }
  aOriginNoSuffix = Substring(aOrigin, 0, static_cast<uint32_t>(fb_pos));
  return PopulateFromSuffix(
      Substring(aOrigin, static_cast<uint32_t>(fb_pos)));
#else
  // RFindChar is only available on nsCString.
  nsCString origin(aOrigin);
  int32_t pos = origin.RFindChar('^');

  if (pos == kNotFound) {
    aOriginNoSuffix = std::move(origin);
    return true;
  }

  aOriginNoSuffix = Substring(origin, 0, pos);
  return PopulateFromSuffix(Substring(origin, pos));
#endif
}

void OriginAttributes::SyncAttributesWithPrivateBrowsing(
    bool aInPrivateBrowsing) {
  mPrivateBrowsingId = aInPrivateBrowsing ? 1 : 0;
}

/* static */
bool OriginAttributes::IsPrivateBrowsing(const nsACString& aOrigin) {
  nsAutoCString dummy;
  OriginAttributes attrs;
  if (NS_WARN_IF(!attrs.PopulateFromOrigin(aOrigin, dummy))) {
    return false;
  }

  return attrs.IsPrivateBrowsing();
}

/* static */
bool OriginAttributes::ParsePartitionKey(const nsAString& aPartitionKey,
                                         nsAString& outScheme,
                                         nsAString& outBaseDomain,
                                         int32_t& outPort,
                                         bool& outForeignByAncestorContext) {
  outScheme.Truncate();
  outBaseDomain.Truncate();
  outPort = -1;
  outForeignByAncestorContext = false;

  // Partition keys have the format
  // "(<scheme>,<baseDomain>[,port][,foreignancestorbit])". The port and
  // ancestor bits are optional. For example: "(https,example.com,8443)" or
  // "(http,example.org)", or "(http,example.info,f)", or
  // "(http,example.biz,8443,f)". When privacy.dynamic_firstparty.use_site =
  // false, the partitionKey contains only the host, e.g. "example.com". See
  // MakeTopLevelInfo for the partitionKey serialization code.

  if (aPartitionKey.IsEmpty()) {
    return true;
  }

  // PartitionKey contains only the host.
  if (!StaticPrefs::privacy_dynamic_firstparty_use_site()) {
    outBaseDomain = aPartitionKey;
    return true;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  uint64_t fb_so = 0, fb_sl = 0, fb_ho = 0, fb_hl = 0;
  int32_t fb_port = -1, fb_foreign = 0;
  int32_t fb_rc = fb_mod_oa_parse_partition_key_u16(
      reinterpret_cast<const uint16_t*>(aPartitionKey.BeginReading()),
      static_cast<uint64_t>(aPartitionKey.Length()), &fb_so, &fb_sl, &fb_ho,
      &fb_hl, &fb_port, &fb_foreign);
  if (fb_rc == 0) {
    return false;
  }
  if (fb_rc == 1) {
    outScheme.Assign(Substring(aPartitionKey, static_cast<uint32_t>(fb_so),
                               static_cast<uint32_t>(fb_sl)));
    outBaseDomain.Assign(Substring(aPartitionKey,
                                   static_cast<uint32_t>(fb_ho),
                                   static_cast<uint32_t>(fb_hl)));
    outPort = fb_port;
    outForeignByAncestorContext = (fb_foreign != 0);
    return true;
  }
#endif

  // Smallest possible partitionKey is "(x,x)". Scheme and base domain are
  // mandatory.
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_mod_oattr_pkey_too_short(static_cast<uint64_t>(aPartitionKey.Length())) != 0)) {
#else
  if (NS_WARN_IF(aPartitionKey.Length() < 5)) {
#endif
    return false;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_mod_oattr_pkey_bad_parens(static_cast<uint32_t>(aPartitionKey.First()), static_cast<uint32_t>(aPartitionKey.Last())) != 0)) {
#else
  if (NS_WARN_IF(aPartitionKey.First() != '(' || aPartitionKey.Last() != ')')) {
#endif
    return false;
  }

  // Remove outer brackets so we can string split.
  nsAutoString str(Substring(aPartitionKey, 1, aPartitionKey.Length() - 2));

  uint32_t fieldIndex = 0;
  for (const nsAString& field : str.Split(',')) {
    if (NS_WARN_IF(field.IsEmpty())) {
      // There cannot be empty fields.
      return false;
    }

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_oattr_is_field_zero(static_cast<uint64_t>(fieldIndex)) != 0) {
#else
    if (fieldIndex == 0) {
#endif
      outScheme.Assign(field);
    #ifdef MOZ_FIREBLOOD_GECKO
    } else if (fb_mod_oattr2_is_field_1(static_cast<uint32_t>(fieldIndex)) != 0) {
    #else
    } else if (fieldIndex == 1) {
    #endif
      outBaseDomain.Assign(field);
    #ifdef MOZ_FIREBLOOD_GECKO
    } else if (fb_mod_oattr2_is_field_2(static_cast<uint32_t>(fieldIndex)) != 0) {
    #else
    } else if (fieldIndex == 2) {
    #endif
      // The first optional argument is either "f" or a port number
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_oa_is_foreign_flag_u16(
              reinterpret_cast<const uint16_t*>(field.BeginReading()),
              static_cast<uint64_t>(field.Length())) != 0) {
        outForeignByAncestorContext = true;
      } else {
        int32_t port = 0;
        if (NS_WARN_IF(fb_mod_oa_parse_port_u16(
                           reinterpret_cast<const uint16_t*>(
                               field.BeginReading()),
                           static_cast<uint64_t>(field.Length()),
                           &port) == 0)) {
          return false;
        }
        outPort = port;
      }
#else
      if (field.EqualsLiteral("f")) {
        outForeignByAncestorContext = true;
      } else {
        // Parse the port which is represented in the partitionKey string as a
        // decimal (base 10) number.
        long port = strtol(NS_ConvertUTF16toUTF8(field).get(), nullptr, 10);
        // Invalid port.
        if (NS_WARN_IF(port == 0)) {
          return false;
        }
        outPort = static_cast<int32_t>(port);
      }
#endif
    #ifdef MOZ_FIREBLOOD_GECKO
    } else if (fb_mod_oattr2_is_field_3(static_cast<uint32_t>(fieldIndex)) != 0) {
    #else
    } else if (fieldIndex == 3) {
    #endif
      // The second optional argument, if it exists, is "f" and the first
      // optional argument was a port
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_oa_is_foreign_flag_u16(
              reinterpret_cast<const uint16_t*>(field.BeginReading()),
              static_cast<uint64_t>(field.Length())) == 0 ||
          outPort != -1) {
#else
      if (!field.EqualsLiteral("f") || outPort != -1) {
#endif
        NS_WARNING("Invalid partitionKey. Invalid token.");
        return false;
      }
      outForeignByAncestorContext = true;
    } else {
      NS_WARNING("Invalid partitionKey. Too many tokens");
      return false;
    }

    fieldIndex++;
  }

  // scheme and base domain are required.
  return fieldIndex > 1;
}

/* static */
bool OriginAttributes::ExtractSiteFromPartitionKey(
    const nsAString& aPartitionKey, nsAString& aOutSite) {
  nsAutoString scheme, host;
  int32_t port;
  bool unused;
  if (!ParsePartitionKey(aPartitionKey, scheme, host, port, unused)) {
    return false;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_oattr_no_port(static_cast<int32_t>(port)) != 0) {
#else
  if (port == -1) {
#endif
    aOutSite.Assign(scheme + u"://"_ns + host);
  } else {
    aOutSite.Assign(scheme + u"://"_ns + host + u":"_ns);
    aOutSite.AppendInt(port);
  }
  return true;
}

}  // namespace mozilla
