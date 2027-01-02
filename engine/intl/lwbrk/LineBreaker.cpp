/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/intl/LineBreaker.h"

#include "icu4x/diplomat_runtime.hpp"
#include "icu4x/LineBreakIteratorLatin1.hpp"
#include "icu4x/LineBreakIteratorUtf16.hpp"
#include "icu4x/LineSegmenter.hpp"
#include "icu4x/Locale.hpp"
#include "LineBreakCache.h"
#include "nsTArray.h"
#include "nsThreadUtils.h"
#include "mozilla/CheckedInt.h"
#include "mozilla/ClearOnShutdown.h"
#include "mozilla/intl/Segmenter.h"
#include "mozilla/intl/UnicodeProperties.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#include <mutex>

using namespace icu4x;
using namespace mozilla;
using namespace mozilla::intl;

static LineBreakStrictness ConvertLineBreakRuleToICU4X(LineBreakRule aLevel) {
#ifdef MOZ_FIREBLOOD_GECKO
  uint8_t code = 3u;
  switch (aLevel) {
    case LineBreakRule::Auto:
      code = 0u;
      break;
    case LineBreakRule::Strict:
      code = 1u;
      break;
    case LineBreakRule::Loose:
      code = 2u;
      break;
    case LineBreakRule::Normal:
      code = 3u;
      break;
    case LineBreakRule::Anywhere:
      code = 4u;
      break;
  }
  switch (fb_xpcom_lwbrk_strictness_to_int(code)) {
    case 0:
      return LineBreakStrictness::Strict;
    case 1:
      return LineBreakStrictness::Loose;
    case 3:
      return LineBreakStrictness::Anywhere;
    default:
      return LineBreakStrictness::Normal;
  }
#else
  switch (aLevel) {
    case LineBreakRule::Auto:
      return LineBreakStrictness::Strict;
    case LineBreakRule::Strict:
      return LineBreakStrictness::Strict;
    case LineBreakRule::Loose:
      return LineBreakStrictness::Loose;
    case LineBreakRule::Normal:
      return LineBreakStrictness::Normal;
    case LineBreakRule::Anywhere:
      return LineBreakStrictness::Anywhere;
  }
  MOZ_ASSERT_UNREACHABLE("should have been handled already");
  return LineBreakStrictness::Normal;
#endif
}

static LineBreakWordOption ConvertWordBreakRuleToICU4X(
    WordBreakRule aWordBreak) {
#ifdef MOZ_FIREBLOOD_GECKO
  uint8_t code = 0u;
  switch (aWordBreak) {
    case WordBreakRule::Normal:
      code = 0u;
      break;
    case WordBreakRule::BreakAll:
      code = 1u;
      break;
    case WordBreakRule::KeepAll:
      code = 2u;
      break;
  }
  switch (fb_xpcom_lwbrk_word_option_to_int(code)) {
    case 1:
      return LineBreakWordOption::BreakAll;
    case 2:
      return LineBreakWordOption::KeepAll;
    default:
      return LineBreakWordOption::Normal;
  }
#else
  switch (aWordBreak) {
    case WordBreakRule::Normal:
      return LineBreakWordOption::Normal;
    case WordBreakRule::BreakAll:
      return LineBreakWordOption::BreakAll;
    case WordBreakRule::KeepAll:
      return LineBreakWordOption::KeepAll;
  }
  MOZ_ASSERT_UNREACHABLE("should have been handled already");
  return LineBreakWordOption::Normal;
#endif
}

static capi::LineSegmenter* sLineSegmenter = nullptr;
static capi::Locale* sZhLocale = nullptr;

static capi::LineSegmenter* GetDefaultLineSegmenter() {
  static std::once_flag sOnce;

  std::call_once(sOnce, [] {
    sLineSegmenter = capi::icu4x_LineSegmenter_create_auto_mv1();
  });

  return sLineSegmenter;
}

static bool UseDefaultLineSegmenter(WordBreakRule aWordBreak,
                                    LineBreakRule aLevel,
                                    bool aIsChineseOrJapanese) {
#ifdef MOZ_FIREBLOOD_GECKO
  const uint8_t wb = aWordBreak == WordBreakRule::Normal ? 0u : 1u;
  const uint8_t lv = aLevel == LineBreakRule::Auto     ? 0u
                     : aLevel == LineBreakRule::Strict ? 1u
                                                       : 2u;
  return fb_xpcom_lwbrk_use_default_seg(wb, lv, aIsChineseOrJapanese ? 1u : 0u) !=
         0;
#else
  return aWordBreak == WordBreakRule::Normal &&
         (aLevel == LineBreakRule::Strict || aLevel == LineBreakRule::Auto) &&
         !aIsChineseOrJapanese;
#endif
}

static void InitDefaultLocale() {
  static std::once_flag sOnce;
  std::call_once(sOnce, [] {
    auto locale = capi::icu4x_Locale_from_string_mv1(
        diplomat::capi::DiplomatStringView{"zh", 2});
    if (locale.is_ok) {
      sZhLocale = locale.ok;
    }
  });
}

static capi::LineSegmenter* GetLineSegmenter(bool aUseDefault,
                                             WordBreakRule aWordBreak,
                                             LineBreakRule aLevel,
                                             bool aIsChineseOrJapanese) {
  if (aUseDefault) {
    MOZ_ASSERT(
        UseDefaultLineSegmenter(aWordBreak, aLevel, aIsChineseOrJapanese));
    return GetDefaultLineSegmenter();
  }

  if (!sZhLocale && aIsChineseOrJapanese) {
    InitDefaultLocale();
  }

  LineBreakOptionsV2 options;
  options.word_option = ConvertWordBreakRuleToICU4X(aWordBreak);
  options.strictness = ConvertLineBreakRuleToICU4X(aLevel);
  auto locale = aIsChineseOrJapanese ? sZhLocale : nullptr;

  return capi::icu4x_LineSegmenter_create_lstm_with_options_v2_mv1(
      locale, options.AsFFI());
}

void LineBreaker::ComputeBreakPositions(Span<const char16_t> aText,
                                        WordBreakRule aWordBreak,
                                        LineBreakRule aLevel,
                                        bool aIsChineseOrJapanese,
                                        Span<uint8_t> aBreakBefore) {
  MOZ_ASSERT(aText.Length() == aBreakBefore.Length());

  const size_t length = aText.Length();
  if (length == 1) {
    // Although UAX#14 LB2 rule requires never breaking at the start of text
    // (SOT), ICU4X line segmenter API is designed to match other segmenter in
    // UAX#29 to always break at the start of text. Hence the optimization
    // here to avoid calling into ICU4X line segmenter.
    aBreakBefore[0] = 1;
    return;
  }

  // We only cache line-breaks if we think the text is likely to hit the slow
  // (LSTM) codepath in icu_segmenter. To avoid scanning the entire text just
  // to make that decision, we probe every /kStride/ characters.
  bool useCache = [=]() {
    const uint32_t kStride = 8;
    for (uint32_t i = 0; i < length; i += kStride) {
      if (intl::UnicodeProperties::IsScriptioContinua(aText[i])) {
        return true;
      }
    }
    return false;
  }();
  Maybe<LineBreakCache::Entry> entry;
  if (useCache) {
    LineBreakCache::KeyType key{aText.Elements(), length, aWordBreak, aLevel,
                                aIsChineseOrJapanese};
    entry.emplace(LineBreakCache::Cache()->Lookup(key));
    if (*entry) {
      auto& breakBefore = entry->Data().mBreaks;
      LineBreakCache::CopyAndFill(breakBefore, aBreakBefore);
      return;
    }
  }

  std::fill(aBreakBefore.begin(), aBreakBefore.end(), 0);

  CheckedInt<int32_t> checkedLength = length;
  if (checkedLength.isValid()) {
    const bool useDefault =
        UseDefaultLineSegmenter(aWordBreak, aLevel, aIsChineseOrJapanese);
    auto lineSegmenter =
        GetLineSegmenter(useDefault, aWordBreak, aLevel, aIsChineseOrJapanese);
    auto segmenter = LineSegmenter::FromFFI(lineSegmenter);
    auto iterator =
        segmenter->segment16(std::u16string_view{aText.Elements(), length});

    while (true) {
      const int32_t nextPos = iterator->next();
      if (nextPos < 0 || nextPos >= checkedLength.value()) {
        break;
      }
      aBreakBefore[nextPos] = 1;
    }

    if (!useDefault) {
      capi::icu4x_LineSegmenter_destroy_mv1(lineSegmenter);
    }
  }

  if (useCache) {
    // As a very simple memory saving measure we trim off trailing elements
    // that are false before caching.
    auto* afterLastTrue = aBreakBefore.Elements() + length;
    while (!*(afterLastTrue - 1)) {
      if (--afterLastTrue == aBreakBefore.Elements()) {
        break;
      }
    }

    entry->Set(LineBreakCache::EntryType{
        nsString(aText.Elements(), aText.Length()),
        nsTArray<uint8_t>(aBreakBefore.Elements(),
                          afterLastTrue - aBreakBefore.Elements()),
        aWordBreak, aLevel, aIsChineseOrJapanese});
  }
}

void LineBreaker::ComputeBreakPositions(Span<const uint8_t> aText,
                                        WordBreakRule aWordBreak,
                                        LineBreakRule aLevel,
                                        bool aIsChineseOrJapanese,
                                        Span<uint8_t> aBreakBefore) {
  MOZ_ASSERT(aText.Length() == aBreakBefore.Length());

  const size_t length = aText.Length();
  if (length == 1) {
    // Although UAX#14 LB2 rule requires never breaking at the start of text
    // (SOT), ICU4X line segmenter API is designed to match other segmenter in
    // UAX#29 to always break at the start of text. Hence the optimization
    // here to avoid calling into ICU4X line segmenter.
    aBreakBefore[0] = 1;
    return;
  }

  std::fill(aBreakBefore.begin(), aBreakBefore.end(), 0);

  CheckedInt<int32_t> checkedLength = length;
  if (!checkedLength.isValid()) {
    return;
  }

  const bool useDefault =
      UseDefaultLineSegmenter(aWordBreak, aLevel, aIsChineseOrJapanese);
#ifdef MOZ_FIREBLOOD_GECKO
  if (useDefault &&
      fb_linebreak_compute_latin1(
          aText.Elements(), static_cast<uint64_t>(length),
          aBreakBefore.Elements(),
          static_cast<uint64_t>(aBreakBefore.Length())) == FB_OK) {
    return;
  }
#endif
  auto lineSegmenter =
      GetLineSegmenter(useDefault, aWordBreak, aLevel, aIsChineseOrJapanese);
  auto segmenter = icu4x::LineSegmenter::FromFFI(lineSegmenter);
  auto iterator = segmenter->segment_latin1(
      diplomat::span<const uint8_t>{aText.Elements(), length});

  while (true) {
    const int32_t nextPos = iterator->next();
    if (nextPos < 0 || nextPos >= checkedLength.value()) {
      break;
    }
    aBreakBefore[nextPos] = 1;
  }

  if (!useDefault) {
    capi::icu4x_LineSegmenter_destroy_mv1(lineSegmenter);
  }
}

void LineBreaker::Shutdown() {
  if (sLineSegmenter) {
    capi::icu4x_LineSegmenter_destroy_mv1(sLineSegmenter);
  }
  if (sZhLocale) {
    capi::icu4x_Locale_destroy_mv1(sZhLocale);
  }

  sLineSegmenter = nullptr;
  sZhLocale = nullptr;
}
