/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "extIWebNavigation.h"
#include "mozilla/extensions/ExtensionsParent.h"
#include "mozilla/dom/BrowsingContext.h"
#include "mozilla/dom/ContentParent.h"
#include "mozilla/dom/ScriptSettings.h"
#include "jsapi.h"
#include "js/PropertyAndElement.h"  // JS_SetProperty
#include "nsImportModule.h"
#include "xpcpublic.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace extensions {

ExtensionsParent::ExtensionsParent() = default;
ExtensionsParent::~ExtensionsParent() = default;

extIWebNavigation* ExtensionsParent::WebNavigation() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_extp_no_webnav(mWebNavigation ? 1 : 0) != 0) {
#else
  if (!mWebNavigation) {
#endif
    mWebNavigation = do_ImportESModule(
        "resource://gre/modules/WebNavigation.sys.mjs", "WebNavigationManager");
  }
  return mWebNavigation;
}

void ExtensionsParent::ActorDestroy(ActorDestroyReason aWhy) {}

static inline JS::Handle<JS::Value> ToJSBoolean(bool aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_extp_bool_flag(aValue ? 1 : 0) != 0 ? JS::TrueHandleValue
                                                      : JS::FalseHandleValue;
#else
  return aValue ? JS::TrueHandleValue : JS::FalseHandleValue;
#endif
}

JS::Value FrameTransitionDataToJSValue(const FrameTransitionData& aData) {
  JS::Rooted<JS::Value> ret(dom::RootingCx(), JS::UndefinedValue());
  {
    dom::AutoJSAPI jsapi;
    MOZ_ALWAYS_TRUE(jsapi.Init(xpc::PrivilegedJunkScope()));
    JSContext* cx = jsapi.cx();

    JS::Rooted<JSObject*> obj(cx, JS_NewPlainObject(cx));
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_extp_has_obj(obj ? 1 : 0) != 0 &&
        fb_media_extp_all_props_ok(
            JS_SetProperty(cx, obj, "forward_back",
                           ToJSBoolean(aData.forwardBack()))
                ? 1
                : 0,
            JS_SetProperty(cx, obj, "form_submit",
                           ToJSBoolean(aData.formSubmit()))
                ? 1
                : 0,
            JS_SetProperty(cx, obj, "reload", ToJSBoolean(aData.reload())) ? 1
                                                                           : 0,
            JS_SetProperty(cx, obj, "server_redirect",
                           ToJSBoolean(aData.serverRedirect()))
                ? 1
                : 0,
            JS_SetProperty(cx, obj, "client_redirect",
                           ToJSBoolean(aData.clientRedirect()))
                ? 1
                : 0) != 0) {
#else
    if (obj &&
        JS_SetProperty(cx, obj, "forward_back",
                       ToJSBoolean(aData.forwardBack())) &&
        JS_SetProperty(cx, obj, "form_submit",
                       ToJSBoolean(aData.formSubmit())) &&
        JS_SetProperty(cx, obj, "reload", ToJSBoolean(aData.reload())) &&
        JS_SetProperty(cx, obj, "server_redirect",
                       ToJSBoolean(aData.serverRedirect())) &&
        JS_SetProperty(cx, obj, "client_redirect",
                       ToJSBoolean(aData.clientRedirect()))) {
#endif
      ret.setObject(*obj);
    }
  }
  return ret;
}

ipc::IPCResult ExtensionsParent::RecvDocumentChange(
    MaybeDiscardedBrowsingContext&& aBC, FrameTransitionData&& aTransitionData,
    nsIURI* aLocation) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_extp_bc_invalid(aBC.IsNullOrDiscarded() ? 1 : 0) != 0) {
#else
  if (aBC.IsNullOrDiscarded()) {
#endif
    return IPC_OK();
  }

  JS::Rooted<JS::Value> transitionData(
      dom::RootingCx(), FrameTransitionDataToJSValue(aTransitionData));

  WebNavigation()->OnDocumentChange(aBC.get(), transitionData, aLocation);
  return IPC_OK();
}

ipc::IPCResult ExtensionsParent::RecvHistoryChange(
    MaybeDiscardedBrowsingContext&& aBC, FrameTransitionData&& aTransitionData,
    nsIURI* aLocation, bool aIsHistoryStateUpdated,
    bool aIsReferenceFragmentUpdated) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_extp_bc_invalid(aBC.IsNullOrDiscarded() ? 1 : 0) != 0) {
#else
  if (aBC.IsNullOrDiscarded()) {
#endif
    return IPC_OK();
  }

  JS::Rooted<JS::Value> transitionData(
      dom::RootingCx(), FrameTransitionDataToJSValue(aTransitionData));

  WebNavigation()->OnHistoryChange(aBC.get(), transitionData, aLocation,
                                   aIsHistoryStateUpdated,
                                   aIsReferenceFragmentUpdated);
  return IPC_OK();
}

ipc::IPCResult ExtensionsParent::RecvStateChange(
    MaybeDiscardedBrowsingContext&& aBC, nsIURI* aRequestURI, nsresult aStatus,
    uint32_t aStateFlags) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_extp_bc_invalid(aBC.IsNullOrDiscarded() ? 1 : 0) != 0) {
#else
  if (aBC.IsNullOrDiscarded()) {
#endif
    return IPC_OK();
  }

  WebNavigation()->OnStateChange(aBC.get(), aRequestURI, aStatus, aStateFlags);
  return IPC_OK();
}

ipc::IPCResult ExtensionsParent::RecvCreatedNavigationTarget(
    MaybeDiscardedBrowsingContext&& aBC,
    MaybeDiscardedBrowsingContext&& aSourceBC, const nsCString& aURL) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_extp_bc_or_src_bad(aBC.IsNullOrDiscarded() ? 1 : 0,
                                  aSourceBC.IsNull() ? 1 : 0) != 0) {
#else
  if (aBC.IsNullOrDiscarded() || aSourceBC.IsNull()) {
#endif
    return IPC_OK();
  }

  WebNavigation()->OnCreatedNavigationTarget(
      aBC.get(), aSourceBC.GetMaybeDiscarded(), aURL);
  return IPC_OK();
}

ipc::IPCResult ExtensionsParent::RecvDOMContentLoaded(
    MaybeDiscardedBrowsingContext&& aBC, nsIURI* aDocumentURI) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_extp_bc_invalid(aBC.IsNullOrDiscarded() ? 1 : 0) != 0) {
#else
  if (aBC.IsNullOrDiscarded()) {
#endif
    return IPC_OK();
  }

  WebNavigation()->OnDOMContentLoaded(aBC.get(), aDocumentURI);
  return IPC_OK();
}

}  // namespace extensions
}  // namespace mozilla
