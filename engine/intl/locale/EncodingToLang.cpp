/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/intl/EncodingToLang.h"
#include "nsGkAtoms.h"
#include "nsLanguageAtomService.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::intl;

// Parallel arrays of Encoding and corresponding Lang atoms,
// in rough order of frequency.

// Unfortunately, the `mozilla::NotNull` hack that was used to
// declare the encoding pointers in C++ does not allow putting
// the pointers in a static array without a run-time initializer,
// so our options are:
// 1. Putting the pointers in a static array in Rust, at a distance.
// 2. Run-time initializer.
// 3. Using pointer pointers, as seen here.
const mozilla::NotNull<const mozilla::Encoding*>*
    EncodingToLang::kEncodingsByRoughFrequency[] = {
#define _(encoding, lang) &encoding,
#include "EncodingsByFrequency.inc"
#undef _
};

// This one isn't constant, as it gets adjusted during Initialize().
// static
nsAtom* EncodingToLang::sLangs[] = {
#define _(encoding, lang) lang,
#include "EncodingsByFrequency.inc"
#undef _
};

nsAtom* EncodingToLang::sLangsWithoutLocale[] = {
#define _(encoding, lang) lang,
#include "EncodingsByFrequency.inc"
#undef _
};

// static
nsAtom* EncodingToLang::Lookup(NotNull<const mozilla::Encoding*> aEncoding,
                               bool aIgnoreLocale) {
#ifdef MOZ_FIREBLOOD_GECKO
  nsAtom** langs =
      (fb_xpcom_e2l_use_no_locale(aIgnoreLocale ? 1u : 0u) != 0u)
          ? sLangsWithoutLocale
          : sLangs;
  // Linear search should be fine, since in the vast, vast majority of cases,
  // the search stops at the first or second item.
  unsigned int i = 0;
  for (; i < std::size(kEncodingsByRoughFrequency); i++) {
    if (fb_xpcom_e2l_is_same_enc(*kEncodingsByRoughFrequency[i] == aEncoding ? 1u : 0u) != 0u) {
      return langs[i];
    }
  }
#else
  nsAtom** langs = aIgnoreLocale ? sLangsWithoutLocale : sLangs;
  // Linear search should be fine, since in the vast, vast majority of cases,
  // the search stops at the first or second item.
  unsigned int i = 0;
  for (; i < std::size(kEncodingsByRoughFrequency); i++) {
    if (*kEncodingsByRoughFrequency[i] == aEncoding) {
      return langs[i];
    }
  }
#endif
  MOZ_ASSERT(false, "The encoding is always supposed to be found in the array");
  return langs[0];
}

// static
void EncodingToLang::Initialize() {
  sLangs[0] = nsLanguageAtomService::GetService()->GetLocaleLanguage();
  // We logically hold a strong ref to the first occurrence
  // and a non-owning pointer to the rest.
  NS_ADDREF(sLangs[0]);
  for (size_t i = 1; i < std::size(sLangs); ++i) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_e2l_lang_missing(sLangs[i] ? 1u : 0u) != 0u) {
#else
    if (!sLangs[i]) {
#endif
      sLangs[i] = sLangs[0];
    }
  }

  sLangsWithoutLocale[0] = nsGkAtoms::en_us;
  for (size_t i = 1; i < std::size(sLangsWithoutLocale); ++i) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_e2l_noloc_missing(sLangsWithoutLocale[i] ? 1u : 0u) != 0u) {
#else
    if (!sLangsWithoutLocale[i]) {
#endif
      sLangsWithoutLocale[i] = sLangsWithoutLocale[0];
    }
  }
}

// static
void EncodingToLang::Shutdown() { NS_RELEASE(sLangs[0]); }
