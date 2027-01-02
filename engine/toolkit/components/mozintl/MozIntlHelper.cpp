/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "MozIntlHelper.h"
#include "nsBidiUtils.h"
#include "nsJSUtils.h"
#include "jsapi.h"
#include "js/experimental/Intl.h"   // JS::AddMozDateTimeFormatConstructor
#include "js/PropertyAndElement.h"  // JS_DefineFunctions
#include "js/PropertySpec.h"
#include "js/Wrapper.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

NS_IMPL_ISUPPORTS(MozIntlHelper, mozIMozIntlHelper)

MozIntlHelper::MozIntlHelper() = default;

NS_IMETHODIMP
MozIntlHelper::AddGetCalendarInfo(JS::Handle<JS::Value> val, JSContext* cx) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_mih_is_object_val(val.isObject())) {
#else
  if (!val.isObject()) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  // We might be adding functions to a Window.
  JS::Rooted<JSObject*> realIntlObj(
      cx, js::CheckedUnwrapDynamic(&val.toObject(), cx));
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_mih_has_unwrapped(realIntlObj != nullptr)) {
#else
  if (!realIntlObj) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  JSAutoRealm ar(cx, realIntlObj);

#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_mih_define_ok(JS::AddMozGetCalendarInfo(cx, realIntlObj))) {
#else
  if (!JS::AddMozGetCalendarInfo(cx, realIntlObj)) {
#endif
    return NS_ERROR_FAILURE;
  }

  return NS_OK;
}

NS_IMETHODIMP
MozIntlHelper::AddDateTimeFormatConstructor(JS::Handle<JS::Value> val,
                                            JSContext* cx) {
  if (!val.isObject()) {
    return NS_ERROR_INVALID_ARG;
  }

  // We might be adding this constructor to a Window
  JS::Rooted<JSObject*> realIntlObj(
      cx, js::CheckedUnwrapDynamic(&val.toObject(), cx));
  if (!realIntlObj) {
    return NS_ERROR_INVALID_ARG;
  }

  JSAutoRealm ar(cx, realIntlObj);

  if (!JS::AddMozDateTimeFormatConstructor(cx, realIntlObj)) {
    return NS_ERROR_FAILURE;
  }

  return NS_OK;
}

NS_IMETHODIMP
MozIntlHelper::AddDisplayNamesConstructor(JS::Handle<JS::Value> val,
                                          JSContext* cx) {
  if (!val.isObject()) {
    return NS_ERROR_INVALID_ARG;
  }

  // We might be adding this constructor to a Window
  JS::Rooted<JSObject*> realIntlObj(
      cx, js::CheckedUnwrapDynamic(&val.toObject(), cx));
  if (!realIntlObj) {
    return NS_ERROR_INVALID_ARG;
  }

  JSAutoRealm ar(cx, realIntlObj);

  if (!JS::AddMozDisplayNamesConstructor(cx, realIntlObj)) {
    return NS_ERROR_FAILURE;
  }

  return NS_OK;
}

NS_IMETHODIMP
MozIntlHelper::StringHasRTLChars(JS::Handle<JS::Value> str, JSContext* cx,
                                 bool* res) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_mih_is_string_val(str.isString())) {
#else
  if (!str.isString()) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  nsAutoJSString string;
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_mih_init_ok(string.init(cx, str))) {
#else
  if (!string.init(cx, str)) {
#endif
    return NS_ERROR_FAILURE;
  }

  *res = HasRTLChars(
      Span(static_cast<const char16_t*>(string.get()), string.Length()));
  return NS_OK;
}
