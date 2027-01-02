/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ExtensionMockAPI.h"
#include "ExtensionEventManager.h"

#include "mozilla/dom/ExtensionMockAPIBinding.h"
#include "mozilla/extensions/ExtensionPort.h"
#include "nsIGlobalObject.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace extensions {

NS_IMPL_CYCLE_COLLECTING_ADDREF(ExtensionMockAPI);
NS_IMPL_CYCLE_COLLECTING_RELEASE(ExtensionMockAPI)
NS_IMPL_CYCLE_COLLECTION_WRAPPERCACHE(ExtensionMockAPI, mGlobal,
                                      mExtensionBrowser, mOnTestEventMgr);

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(ExtensionMockAPI)
  NS_WRAPPERCACHE_INTERFACE_MAP_ENTRY
  NS_INTERFACE_MAP_ENTRY(nsISupports)
NS_INTERFACE_MAP_END

NS_IMPL_WEBEXT_EVENTMGR_WITH_DATAMEMBER(ExtensionMockAPI, u"onTestEvent"_ns,
                                        OnTestEvent, mOnTestEventMgr)

ExtensionMockAPI::ExtensionMockAPI(nsIGlobalObject* aGlobal,
                                   ExtensionBrowser* aExtensionBrowser)
    : mGlobal(aGlobal), mExtensionBrowser(aExtensionBrowser) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(fb_media_emck_has_global(mGlobal != nullptr ? 1 : 0) !=
                        0);
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_emck_has_browser(mExtensionBrowser != nullptr ? 1 : 0) != 0);
#else
  MOZ_DIAGNOSTIC_ASSERT(mGlobal);
  MOZ_DIAGNOSTIC_ASSERT(mExtensionBrowser);
#endif
}

/* static */
bool ExtensionMockAPI::IsAllowed(JSContext* aCx, JSObject* aGlobal) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_emck_is_allowed() != 0;
#else
  return true;
#endif
}

JSObject* ExtensionMockAPI::WrapObject(JSContext* aCx,
                                       JS::Handle<JSObject*> aGivenProto) {
#ifdef MOZ_FIREBLOOD_GECKO
  JSObject* wrapper =
      dom::ExtensionMockAPI_Binding::Wrap(aCx, this, aGivenProto);
  return fb_media_emck_has_wrapper(wrapper != nullptr ? 1 : 0) != 0 ? wrapper
                                                                    : nullptr;
#else
  return dom::ExtensionMockAPI_Binding::Wrap(aCx, this, aGivenProto);
#endif
}

nsIGlobalObject* ExtensionMockAPI::GetParentObject() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_emck_has_parent(mGlobal != nullptr ? 1 : 0) != 0
             ? mGlobal.get()
             : nullptr;
#else
  return mGlobal;
#endif
}

void ExtensionMockAPI::GetPropertyAsErrorObject(
    JSContext* aCx, JS::MutableHandle<JS::Value> aRetval) {
  ExtensionAPIBase::GetWebExtPropertyAsJSValue(aCx, u"propertyAsErrorObject"_ns,
                                               aRetval);
}

void ExtensionMockAPI::GetPropertyAsString(DOMString& aRetval) {
  GetWebExtPropertyAsString(u"getPropertyAsString"_ns, aRetval);
}

}  // namespace extensions
}  // namespace mozilla
