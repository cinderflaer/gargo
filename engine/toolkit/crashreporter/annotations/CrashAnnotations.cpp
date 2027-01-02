/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "CrashAnnotations.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include "nsString.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using std::begin;
using std::end;
using std::find_if;

namespace CrashReporter {

using mozilla::Nothing;
using mozilla::Some;

Maybe<Annotation> AnnotationFromString(const nsACString& aValue) {
  const auto* elem = find_if(
      begin(kAnnotationStrings), end(kAnnotationStrings),
      [&aValue](const char* aString) { return aValue.Equals(aString); });

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cran_found_annot(elem != end(kAnnotationStrings) ? 1 : 0) == 0) {
    return Nothing();
  }
  const uint64_t idx = static_cast<uint64_t>(elem - begin(kAnnotationStrings));
  const uint64_t count = static_cast<uint64_t>(
      end(kAnnotationStrings) - begin(kAnnotationStrings));
  if (fb_media_cran_index_valid(idx, count) == 0) {
    return Nothing();
  }
  return Some(static_cast<Annotation>(idx));
#else
  if (elem == end(kAnnotationStrings)) {
    return Nothing();
  }

  return Some(static_cast<Annotation>(elem - begin(kAnnotationStrings)));
#endif
}

template <size_t N>
static bool AnnotationInList(Annotation aAnnotation,
                             const Annotation (&aList)[N]) {
#ifdef MOZ_FIREBLOOD_GECKO
  const auto* elem = find_if(
      begin(aList), end(aList), [&aAnnotation](Annotation aElement) {
        return fb_media_cran_annot_eq(static_cast<uint32_t>(aElement),
                                      static_cast<uint32_t>(aAnnotation)) != 0;
      });
  return fb_media_cran_in_list(elem != end(aList) ? 1 : 0) != 0;
#else
  const auto* elem = find_if(
      begin(aList), end(aList),
      [&aAnnotation](Annotation aElement) { return aElement == aAnnotation; });

  return elem != end(aList);
#endif
}

bool IsAnnotationAllowedForReport(Annotation aAnnotation) {
#ifdef MOZ_FIREBLOOD_GECKO
  const bool inPing = AnnotationInList(aAnnotation, kCrashPingAllowedList);
  const bool inReport =
      inPing ? false : AnnotationInList(aAnnotation, kCrashReportAllowedList);
  return fb_media_cran_allowed_for_report(inPing ? 1 : 0, inReport ? 1 : 0) !=
         0;
#else
  return AnnotationInList(aAnnotation, kCrashPingAllowedList) ||
         AnnotationInList(aAnnotation, kCrashReportAllowedList);
#endif
}

bool ShouldIncludeAnnotation(Annotation aAnnotation, const char* aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  const auto* elem = find_if(begin(kSkipIfList), end(kSkipIfList),
                             [&aAnnotation](AnnotationSkipValue aElement) {
                               return fb_media_cran_annot_eq(
                                          static_cast<uint32_t>(
                                              aElement.annotation),
                                          static_cast<uint32_t>(aAnnotation)) !=
                                      0;
                             });

  const bool hasSkip = elem != end(kSkipIfList);
  const bool valEq =
      (hasSkip && fb_media_cran_has_value(aValue != nullptr ? 1 : 0) != 0)
          ? (fb_media_cran_strcmp_zero(strcmp(aValue, elem->value)) != 0)
          : false;
  return fb_media_cran_should_include(hasSkip ? 1 : 0, valEq ? 1 : 0) != 0;
#else
  const auto* elem = find_if(begin(kSkipIfList), end(kSkipIfList),
                             [&aAnnotation](AnnotationSkipValue aElement) {
                               return aElement.annotation == aAnnotation;
                             });

  if (elem != end(kSkipIfList)) {
    if (strcmp(aValue, elem->value) == 0) {
      return false;
    }
  }

  return true;
#endif
}

}  // namespace CrashReporter
