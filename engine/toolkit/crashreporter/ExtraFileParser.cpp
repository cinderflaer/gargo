/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ExtraFileParser.h"

#include "CrashAnnotations.h"
#include "mozilla/Maybe.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace CrashReporter {

using mozilla::Maybe;
using mozilla::Nothing;
using mozilla::Some;

bool ExtraFileParser::startObject() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_efp_can_start_object(mObject)) {
#else
  if (mObject) {
#endif
    return false;  // We expect only one top-level object
  }

  mObject = true;
  return true;
}

bool ExtraFileParser::endObject() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_efp_can_end_object(mObject) != 0;
#else
  return mObject;  // We should end only one object, anything else is wrong.
#endif
}

bool ExtraFileParser::propertyName(const JS::Latin1Char* aName,
                                   size_t aLength) {
  nsDependentCSubstring name(reinterpret_cast<const char*>(aName), aLength);
  mLastAnnotation = AnnotationFromString(name);

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_efp_has_annotation(mLastAnnotation.isSome()) != 0;
#else
  return mLastAnnotation.isSome();
#endif
}

bool ExtraFileParser::propertyName(const char16_t* aName, size_t aLength) {
  // We only parse UTF-8 text.
  return false;
}

bool ExtraFileParser::startArray() {
  // The .extra file should not contain arrays.
  return false;
}

bool ExtraFileParser::endArray() {
  // The .extra file should not contain arrays.
  return false;
}

bool ExtraFileParser::stringValue(const JS::Latin1Char* aStr, size_t aLength) {
  nsDependentCSubstring value(reinterpret_cast<const char*>(aStr), aLength);
  mAnnotations[*mLastAnnotation] = value;

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_efp_string_ok() != 0;
#else
  return true;
#endif
}

bool ExtraFileParser::stringValue(const char16_t* aStr, size_t aLength) {
  // We only parse UTF-8 text.
  return false;
}

bool ExtraFileParser::numberValue(double aVal) {
  // The .extra file should not contain number values.
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_efp_reject_non_string() != 0;
#else
  return false;
#endif
}

bool ExtraFileParser::booleanValue(bool aBoolean) {
  // The .extra file should not contain number values.
  return false;
}

bool ExtraFileParser::nullValue() {
  // The .extra file should not contain null values.
  return false;
}
void ExtraFileParser::error(const char* aMsg, uint32_t aLine,
                            uint32_t aColumn) {}

Maybe<AnnotationTable> ExtraFileParser::Parse(const nsACString& aJSON) {
  ExtraFileParser handler;
  AnnotationTable annotations;

#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_efp_parse_ok(JS::ParseJSONWithHandler(
          reinterpret_cast<const JS::Latin1Char*>(aJSON.BeginReading()),
          aJSON.Length(), &handler))) {
#else
  if (!JS::ParseJSONWithHandler(
          reinterpret_cast<const JS::Latin1Char*>(aJSON.BeginReading()),
          aJSON.Length(), &handler)) {
#endif
    return Nothing();
  }

  handler.getAnnotations(annotations);
  return Some(annotations);
}

}  // namespace CrashReporter
