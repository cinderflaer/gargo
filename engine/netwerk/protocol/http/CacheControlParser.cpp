/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "CacheControlParser.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

CacheControlParser::CacheControlParser(nsACString const& aHeader)
    : Tokenizer(aHeader, nullptr, "-_"),
      mMaxAgeSet(false),
      mMaxAge(0),
      mMaxStaleSet(false),
      mMaxStale(0),
      mMinFreshSet(false),
      mMinFresh(0),
      mStaleWhileRevalidateSet(false),
      mStaleWhileRevalidate(0),
      mNoCache(false),
      mNoStore(false),
      mPublic(false),
      mPrivate(false),
      mImmutable(false) {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    FbCacheControlFull fbCc{};
    if (fb_http_cache_parse_cc_full(
            reinterpret_cast<const uint8_t*>(aHeader.BeginReading()),
            static_cast<uint64_t>(aHeader.Length()), &fbCc) == 1) {
      mNoCache = (fbCc.flags & FB_CCF_NO_CACHE) != 0;
      mNoStore = (fbCc.flags & FB_CCF_NO_STORE) != 0;
      mPublic = (fbCc.flags & FB_CCF_PUBLIC) != 0;
      mPrivate = (fbCc.flags & FB_CCF_PRIVATE) != 0;
      mImmutable = (fbCc.flags & FB_CCF_IMMUTABLE) != 0;
      mMaxAgeSet = (fbCc.flags & FB_CCF_MAX_AGE_SET) != 0;
      mMaxAge = fbCc.max_age;
      mMaxStaleSet = (fbCc.flags & FB_CCF_MAX_STALE_SET) != 0;
      mMaxStale = fbCc.max_stale;
      mMinFreshSet = (fbCc.flags & FB_CCF_MIN_FRESH_SET) != 0;
      mMinFresh = fbCc.min_fresh;
      mStaleWhileRevalidateSet = (fbCc.flags & FB_CCF_SWR_SET) != 0;
      mStaleWhileRevalidate = fbCc.stale_while_revalidate;
      return;
    }
  }
#endif
  SkipWhites();
  if (!CheckEOF()) {
    Directive();
  }
}

void CacheControlParser::Directive() {
  nsAutoCString word;
  do {
    SkipWhites();
    if (!ReadWord(word)) {
      return;
    }

    ToLowerCase(word);
    if (word == "no-cache") {
      mNoCache = true;
      IgnoreDirective();  // ignore any optionally added values
    } else if (word == "no-store") {
      mNoStore = true;
    } else if (word == "max-age") {
      mMaxAgeSet = SecondsValue(&mMaxAge);
    } else if (word == "max-stale") {
      mMaxStaleSet = SecondsValue(&mMaxStale, PR_UINT32_MAX);
    } else if (word == "min-fresh") {
      mMinFreshSet = SecondsValue(&mMinFresh);
    } else if (word == "stale-while-revalidate") {
      mStaleWhileRevalidateSet = SecondsValue(&mStaleWhileRevalidate);
    } else if (word == "public") {
      mPublic = true;
    } else if (word == "private") {
      mPrivate = true;
    } else if (word == "immutable") {
      mImmutable = true;
    } else {
      IgnoreDirective();
    }

    SkipWhites();
    if (CheckEOF()) {
      return;
    }

  } while (CheckChar(','));

  NS_WARNING("Unexpected input in Cache-control header value");
}

bool CacheControlParser::SecondsValue(uint32_t* seconds, uint32_t defaultVal) {
  SkipWhites();
  if (!CheckChar('=')) {
    IgnoreDirective();
    *seconds = defaultVal;
#ifdef MOZ_FIREBLOOD_GECKO
    return fb_http_cc_seconds_result(0u, defaultVal) == 1;
#else
    return !!defaultVal;
#endif
  }

  SkipWhites();
  if (!ReadInteger(seconds)) {
    NS_WARNING("Unexpected value in Cache-control header value");
    IgnoreDirective();
    *seconds = defaultVal;
#ifdef MOZ_FIREBLOOD_GECKO
    return fb_http_cc_seconds_result(0u, defaultVal) == 1;
#else
    return !!defaultVal;
#endif
  }

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_http_cc_seconds_result(1u, defaultVal) == 1;
#else
  return true;
#endif
}

void CacheControlParser::IgnoreDirective() {
  Token t;
  while (Next(t)) {
    if (t.Equals(Token::Char(',')) || t.Equals(Token::EndOfFile())) {
      Rollback();
      break;
    }
    if (t.Equals(Token::Char('"'))) {
      SkipUntil(Token::Char('"'));
      if (!CheckChar('"')) {
        NS_WARNING(
            "Missing quoted string expansion in Cache-control header value");
        break;
      }
    }
  }
}

bool CacheControlParser::MaxAge(uint32_t* seconds) {
  *seconds = mMaxAge;
  return mMaxAgeSet;
}

bool CacheControlParser::MaxStale(uint32_t* seconds) {
  *seconds = mMaxStale;
  return mMaxStaleSet;
}

bool CacheControlParser::MinFresh(uint32_t* seconds) {
  *seconds = mMinFresh;
  return mMinFreshSet;
}

bool CacheControlParser::StaleWhileRevalidate(uint32_t* seconds) {
  *seconds = mStaleWhileRevalidate;
  return mStaleWhileRevalidateSet;
}

bool CacheControlParser::NoCache() { return mNoCache; }

bool CacheControlParser::NoStore() { return mNoStore; }

bool CacheControlParser::Public() { return mPublic; }

bool CacheControlParser::Private() { return mPrivate; }

bool CacheControlParser::Immutable() { return mImmutable; }

}  // namespace net
}  // namespace mozilla
