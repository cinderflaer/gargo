/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "Quotes.h"
#include "mozilla/ClearOnShutdown.h"
#include "mozilla/StaticPtr.h"
#include "mozilla/intl/Locale.h"
#include "nsTHashMap.h"
#include "nsPrintfCString.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::intl;

namespace {
struct LangQuotesRec {
  const char* mLangs;
  Quotes mQuotes;
};

#include "cldr-quotes.inc"

static StaticAutoPtr<nsTHashMap<nsCStringHashKey, Quotes>> sQuotesForLang;
}  // anonymous namespace

namespace mozilla {
namespace intl {

const Quotes* QuotesForLang(const nsAtom* aLang) {
  MOZ_ASSERT(NS_IsMainThread());

  // On first use, initialize the hashtable from our CLDR-derived data array.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_quo_missing_table(sQuotesForLang ? 1u : 0u) != 0u) {
#else
  if (!sQuotesForLang) {
#endif
    sQuotesForLang = new nsTHashMap<nsCStringHashKey, Quotes>(32);
    ClearOnShutdown(&sQuotesForLang);
    for (const auto& i : sLangQuotes) {
      const char* s = i.mLangs;
      size_t len;
      while ((len = strlen(s))) {
        sQuotesForLang->InsertOrUpdate(nsDependentCString(s, len), i.mQuotes);
        s += len + 1;
      }
    }
  }

  nsAtomCString langStr(aLang);
  const Quotes* entry = sQuotesForLang->Lookup(langStr).DataPtrOrNull();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_quo_has_entry(entry ? 1u : 0u) != 0u) {
#else
  if (entry) {
#endif
    // Found an exact match for the requested lang.
    return entry;
  }

  // Try parsing lang as a Locale, then see if we can match it with region or
  // script subtags, if present, or just the primary language tag.
  // Note that the locale code (if well-formed) will have been canonicalized by
  // the attribute-mapping code, so we can rely on the expected casing for each
  // type of subtag.
  Locale loc;
  auto result = LocaleParser::TryParse(langStr, loc);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_quo_parse_err(result.isErr() ? 1u : 0u) != 0u) {
#else
  if (result.isErr()) {
#endif
    return nullptr;
  }
  // Extract the primary language tag.
  const Span<const char> langAsSpan = loc.Language().Span();
  nsAutoCString lang(langAsSpan.data(), langAsSpan.size());
  const auto langLen = lang.Length();
  // See if we can match language + region.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_quo_has_region(loc.Region().Present() ? 1u : 0u) != 0u) {
#else
  if (loc.Region().Present()) {
#endif
    lang.Append('-');
    lang.Append(loc.Region().Span());
    if ((entry = sQuotesForLang->Lookup(lang).DataPtrOrNull())) {
      return entry;
    }
    lang.Truncate(langLen);
  }
  // See if we can match language + script.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_quo_has_script(loc.Script().Present() ? 1u : 0u) != 0u) {
#else
  if (loc.Script().Present()) {
#endif
    lang.Append('-');
    lang.Append(loc.Script().Span());
    if ((entry = sQuotesForLang->Lookup(lang).DataPtrOrNull())) {
      return entry;
    }
    lang.Truncate(langLen);
  }
  // OK, just try the primary language tag alone.
#ifdef MOZ_FIREBLOOD_GECKO
  entry = sQuotesForLang->Lookup(lang).DataPtrOrNull();
  if (fb_xpcom_quo_has_fallback(entry ? 1u : 0u) != 0u) {
    return entry;
  }
#else
  if ((entry = sQuotesForLang->Lookup(lang).DataPtrOrNull())) {
    return entry;
  }
#endif

  return nullptr;
}

}  // namespace intl
}  // namespace mozilla
