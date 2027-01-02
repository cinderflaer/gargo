/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ExtensionSetting.h"
#include "ExtensionEventManager.h"

#include "mozilla/dom/ExtensionSettingBinding.h"
#include "nsIGlobalObject.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::extensions {

NS_IMPL_CYCLE_COLLECTING_ADDREF(ExtensionSetting);
NS_IMPL_CYCLE_COLLECTING_RELEASE(ExtensionSetting)
NS_IMPL_CYCLE_COLLECTION_WRAPPERCACHE(ExtensionSetting, mGlobal,
                                      mExtensionBrowser, mOnChangeEventMgr);

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(ExtensionSetting)
  NS_WRAPPERCACHE_INTERFACE_MAP_ENTRY
  NS_INTERFACE_MAP_ENTRY(nsISupports)
NS_INTERFACE_MAP_END

NS_IMPL_WEBEXT_EVENTMGR(ExtensionSetting, u"onChange"_ns, OnChange)

ExtensionSetting::ExtensionSetting(nsIGlobalObject* aGlobal,
                                   ExtensionBrowser* aExtensionBrowser,
                                   const nsAString& aNamespace)
    : mGlobal(aGlobal),
      mExtensionBrowser(aExtensionBrowser),
      mAPINamespace(aNamespace) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(fb_media_eset_has_global(mGlobal != nullptr ? 1 : 0) !=
                        0);
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_eset_has_browser(mExtensionBrowser != nullptr ? 1 : 0) != 0);
#else
  MOZ_DIAGNOSTIC_ASSERT(mGlobal);
  MOZ_DIAGNOSTIC_ASSERT(mExtensionBrowser);
#endif
}

/* static */
bool ExtensionSetting::IsAllowed(JSContext* aCx, JSObject* aGlobal) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_eset_is_allowed() != 0;
#else
  return true;
#endif
}

JSObject* ExtensionSetting::WrapObject(JSContext* aCx,
                                       JS::Handle<JSObject*> aGivenProto) {
#ifdef MOZ_FIREBLOOD_GECKO
  JSObject* wrapper =
      dom::ExtensionSetting_Binding::Wrap(aCx, this, aGivenProto);
  return fb_media_eset_has_wrapper(wrapper != nullptr ? 1 : 0) != 0 ? wrapper
                                                                    : nullptr;
#else
  return dom::ExtensionSetting_Binding::Wrap(aCx, this, aGivenProto);
#endif
}

nsIGlobalObject* ExtensionSetting::GetParentObject() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_eset_has_parent(mGlobal != nullptr ? 1 : 0) != 0
             ? mGlobal.get()
             : nullptr;
#else
  return mGlobal;
#endif
}

}  // namespace mozilla::extensions
