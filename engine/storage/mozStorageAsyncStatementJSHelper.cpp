/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsIXPConnect.h"
#include "mozStorageAsyncStatement.h"
#include "mozStorageService.h"

#include "nsString.h"
#include "nsServiceManagerUtils.h"

#include "mozStorageAsyncStatementJSHelper.h"

#include "mozStorageAsyncStatementParams.h"

#include "jsapi.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "js/String.h"
#  include "fireblood_gecko.h"
#endif
#include "js/PropertyAndElement.h"  // JS_DefineProperty, JS_DefinePropertyById

#include "xpc_make_class.h"

namespace mozilla {
namespace storage {

////////////////////////////////////////////////////////////////////////////////
//// AsyncStatementJSHelper

nsresult AsyncStatementJSHelper::getParams(AsyncStatement* aStatement,
                                           JSContext* aCtx, JSObject* aScopeObj,
                                           JS::Value* _params) {
  MOZ_ASSERT(NS_IsMainThread());

#ifdef DEBUG
  int32_t state;
  (void)aStatement->GetState(&state);
  NS_ASSERTION(state == mozIStorageAsyncStatement::MOZ_STORAGE_STATEMENT_READY,
               "Invalid state to get the params object - all calls will fail!");
#endif

  JS::Rooted<JSObject*> scope(aCtx, aScopeObj);

  if (!aStatement->mStatementParamsHolder) {
    dom::GlobalObject global(aCtx, scope);
    if (global.Failed()) {
      return NS_ERROR_UNEXPECTED;
    }

    nsCOMPtr<nsPIDOMWindowInner> window =
        do_QueryInterface(global.GetAsSupports());

    auto params = MakeRefPtr<AsyncStatementParams>(window, aStatement);
    auto paramsHolder = MakeRefPtr<AsyncStatementParamsHolder>(params);

    aStatement->mStatementParamsHolder =
        new nsMainThreadPtrHolder<AsyncStatementParamsHolder>(
            "Statement::mStatementParamsHolder", paramsHolder);
  }

  RefPtr<AsyncStatementParams> params(
      aStatement->mStatementParamsHolder->Get());
  JSObject* obj = params->WrapObject(aCtx, nullptr);
  if (!obj) {
    return NS_ERROR_UNEXPECTED;
  }

  _params->setObject(*obj);
  return NS_OK;
}

NS_IMETHODIMP_(MozExternalRefCountType) AsyncStatementJSHelper::AddRef() {
  return 2;
}
NS_IMETHODIMP_(MozExternalRefCountType) AsyncStatementJSHelper::Release() {
  return 1;
}
NS_INTERFACE_MAP_BEGIN(AsyncStatementJSHelper)
  NS_INTERFACE_MAP_ENTRY(nsIXPCScriptable)
  NS_INTERFACE_MAP_ENTRY(nsISupports)
NS_INTERFACE_MAP_END

////////////////////////////////////////////////////////////////////////////////
//// nsIXPCScriptable

#define XPC_MAP_CLASSNAME AsyncStatementJSHelper
#define XPC_MAP_QUOTED_CLASSNAME "AsyncStatementJSHelper"
#define XPC_MAP_FLAGS \
  (XPC_SCRIPTABLE_WANT_RESOLVE | XPC_SCRIPTABLE_ALLOW_PROP_MODS_DURING_RESOLVE)
#include "xpc_map_end.h"

NS_IMETHODIMP
AsyncStatementJSHelper::Resolve(nsIXPConnectWrappedNative* aWrapper,
                                JSContext* aCtx, JSObject* aScopeObj, jsid aId,
                                bool* resolvedp, bool* _retval) {
  if (!aId.isString()) return NS_OK;

  // Cast to async via mozI* since direct from nsISupports is ambiguous.
  JS::Rooted<JSObject*> scope(aCtx, aScopeObj);
  JS::Rooted<JS::PropertyKey> id(aCtx, aId);
  mozIStorageAsyncStatement* iAsyncStmt =
      static_cast<mozIStorageAsyncStatement*>(aWrapper->Native());
  AsyncStatement* stmt = static_cast<AsyncStatement*>(iAsyncStmt);

#ifdef DEBUG
  {
    nsISupports* supp = aWrapper->Native();
    nsCOMPtr<mozIStorageAsyncStatement> isStatement(do_QueryInterface(supp));
    NS_ASSERTION(isStatement, "How is this not an async statement?!");
  }
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  int32_t fb_helper_prop = 0;
  {
    JSLinearString* str = id.toLinearString();
    size_t propLen = JS::GetLinearStringLength(str);
    if (propLen == 6) {
      JS::AutoCheckCannotGC nogc;
      if (JS::LinearStringHasLatin1Chars(str)) {
        fb_helper_prop = fb_mod_storage_jshelper_prop(
            reinterpret_cast<const uint8_t*>(
                JS::GetLatin1LinearStringChars(nogc, str)),
            static_cast<uint64_t>(propLen));
      } else {
        uint8_t asciiBuf[6];
        const char16_t* chars = JS::GetTwoByteLinearStringChars(nogc, str);
        bool allAscii = true;
        for (size_t i = 0; i < propLen; ++i) {
          if (chars[i] > 127) {
            allAscii = false;
            break;
          }
          asciiBuf[i] = static_cast<uint8_t>(chars[i]);
        }
        if (allAscii) {
          fb_helper_prop = fb_mod_storage_jshelper_prop(
              asciiBuf, static_cast<uint64_t>(propLen));
        }
      }
    }
  }
  if (fb_helper_prop == 3) {
#else
  if (::JS_LinearStringEqualsLiteral(id.toLinearString(), "params")) {
#endif
    JS::Rooted<JS::Value> val(aCtx);
    nsresult rv = getParams(stmt, aCtx, scope, val.address());
    NS_ENSURE_SUCCESS(rv, rv);
    *_retval = ::JS_DefinePropertyById(aCtx, scope, id, val, JSPROP_RESOLVING);
    *resolvedp = true;
    return NS_OK;
  }

  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////
//// AsyncStatementParamsHolder

NS_IMPL_ISUPPORTS0(AsyncStatementParamsHolder);

AsyncStatementParamsHolder::AsyncStatementParamsHolder(
    AsyncStatementParams* aParams)
    : mParams(aParams) {}

AsyncStatementParams* AsyncStatementParamsHolder::Get() const {
  MOZ_ASSERT(mParams);
  return mParams;
}

AsyncStatementParamsHolder::~AsyncStatementParamsHolder() {
  MOZ_ASSERT(NS_IsMainThread());
  // We are considered dead at this point, so any wrappers for row or params
  // need to lose their reference to the statement.
  mParams->mStatement = nullptr;
}

}  // namespace storage
}  // namespace mozilla
