/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ctypes.h"

#include "js/CallArgs.h"     // JS::CallArgs
#include "js/ErrorReport.h"  // JS_ReportErrorASCII
#include "js/experimental/CTypes.h"  // JS::CTypesCallbacks, JS::InitCTypesClass, JS::SetCTypesCallbacks
#include "js/MemoryFunctions.h"     // JS_malloc
#include "js/PropertyAndElement.h"  // JS_GetProperty
#include "js/RootingAPI.h"          // JS::Rooted, JS::Handle
#include "js/TypeDecls.h"           // JSContext, JSObject
#include "js/Value.h"               // JS::Value
#include "ErrorList.h"              // NS_OK, NS_ERROR_*
#include "nsError.h"                // NS_FAILED
#include "nsString.h"               // nsAutoCString, nsDependentSubstring
#include "nsNativeCharsetUtils.h"   // NS_CopyUnicodeToNative
#include "xpc_make_class.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::ctypes {

static char* UnicodeToNative(JSContext* cx, const char16_t* source,
                             size_t slen) {
  nsAutoCString native;
  nsDependentSubstring unicode(source, slen);
  nsresult rv = NS_CopyUnicodeToNative(unicode, native);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_ctyp_rv_failed(NS_FAILED(rv) ? 1 : 0) != 0) {
    JS_ReportErrorASCII(cx, "could not convert string to native charset");
    return nullptr;
  }

  const size_t allocLen = static_cast<size_t>(
      fb_media_ctyp_alloc_len(static_cast<uint64_t>(native.Length())));
  char* result = static_cast<char*>(JS_malloc(cx, allocLen));
  if (fb_media_ctyp_has_alloc(result != nullptr ? 1 : 0) == 0) {
    return nullptr;
  }

  memcpy(result, native.get(), allocLen);
  return result;
#else
  if (NS_FAILED(rv)) {
    JS_ReportErrorASCII(cx, "could not convert string to native charset");
    return nullptr;
  }

  char* result = static_cast<char*>(JS_malloc(cx, native.Length() + 1));
  if (!result) {
    return nullptr;
  }

  memcpy(result, native.get(), native.Length() + 1);
  return result;
#endif
}

static JS::CTypesCallbacks sCallbacks = {UnicodeToNative};

NS_IMPL_ISUPPORTS(Module, nsIXPCScriptable)

Module::Module() = default;

#define XPC_MAP_CLASSNAME Module
#define XPC_MAP_QUOTED_CLASSNAME "Module"
#define XPC_MAP_FLAGS XPC_SCRIPTABLE_WANT_CALL
#include "xpc_map_end.h"

static bool InitCTypesClassAndSetCallbacks(JSContext* cx,
                                           JS::Handle<JSObject*> scope) {
  // Init the ctypes object.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_ctyp_init_ok(JS::InitCTypesClass(cx, scope) ? 1 : 0) == 0) {
    return false;
  }
#else
  if (!JS::InitCTypesClass(cx, scope)) {
    return false;
  }
#endif

  // Set callbacks for charset conversion and such.
  JS::Rooted<JS::Value> ctypes(cx);
  if (!JS_GetProperty(cx, scope, "ctypes", &ctypes)) {
    return false;
  }

  JS::SetCTypesCallbacks(ctypes.toObjectOrNull(), &sCallbacks);

  return true;
}

NS_IMETHODIMP
Module::Call(nsIXPConnectWrappedNative* /*wrapper*/, JSContext* cx,
             JSObject* /*obj*/, const JS::CallArgs& args, bool* retval) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_ctyp_has_retval(retval != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
  if (fb_media_ctyp_arg_is_object(args.get(0).isObject() ? 1 : 0) == 0) {
    JS_ReportErrorASCII(cx, "Argument must be an object");
    return NS_ERROR_FAILURE;
  }
#else
  if (!args.get(0).isObject()) {
    JS_ReportErrorASCII(cx, "Argument must be an object");
    return NS_ERROR_FAILURE;
  }
#endif

  JS::Rooted<JSObject*> scope(cx, &args.get(0).toObject());

  if (!InitCTypesClassAndSetCallbacks(cx, scope)) {
    *retval = false;
    return NS_ERROR_FAILURE;
  }

  args.rval().setUndefined();
  *retval = true;
  return NS_OK;
}

}  // namespace mozilla::ctypes
