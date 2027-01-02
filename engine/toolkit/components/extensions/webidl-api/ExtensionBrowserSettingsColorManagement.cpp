/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ExtensionBrowserSettingsColorManagement.h"
#include "ExtensionEventManager.h"

#include "mozilla/dom/ExtensionBrowserSettingsColorManagementBinding.h"
#include "nsIGlobalObject.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::extensions {

NS_IMPL_CYCLE_COLLECTING_ADDREF(ExtensionBrowserSettingsColorManagement);
NS_IMPL_CYCLE_COLLECTING_RELEASE(ExtensionBrowserSettingsColorManagement)
NS_IMPL_CYCLE_COLLECTION_WRAPPERCACHE(ExtensionBrowserSettingsColorManagement,
                                      mGlobal, mExtensionBrowser, mModeSetting,
                                      mUseNativeSRGBSetting,
                                      mUseWebRenderCompositorSetting);

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(ExtensionBrowserSettingsColorManagement)
  NS_WRAPPERCACHE_INTERFACE_MAP_ENTRY
  NS_INTERFACE_MAP_ENTRY(nsISupports)
NS_INTERFACE_MAP_END

NS_IMPL_WEBEXT_SETTING(ExtensionBrowserSettingsColorManagement, u"mode"_ns,
                       Mode);
NS_IMPL_WEBEXT_SETTING(ExtensionBrowserSettingsColorManagement,
                       u"useNativeSRGB"_ns, UseNativeSRGB);
NS_IMPL_WEBEXT_SETTING(ExtensionBrowserSettingsColorManagement,
                       u"useWebRenderCompositor"_ns, UseWebRenderCompositor);

ExtensionBrowserSettingsColorManagement::
    ExtensionBrowserSettingsColorManagement(nsIGlobalObject* aGlobal,
                                            ExtensionBrowser* aExtensionBrowser)
    : mGlobal(aGlobal), mExtensionBrowser(aExtensionBrowser) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(fb_media_ebcm_has_global(mGlobal != nullptr ? 1 : 0) !=
                        0);
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_ebcm_has_browser(mExtensionBrowser != nullptr ? 1 : 0) != 0);
#else
  MOZ_DIAGNOSTIC_ASSERT(mGlobal);
  MOZ_DIAGNOSTIC_ASSERT(mExtensionBrowser);
#endif
}

/* static */
bool ExtensionBrowserSettingsColorManagement::IsAllowed(JSContext* aCx,
                                                        JSObject* aGlobal) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_ebcm_is_allowed() != 0;
#else
  return true;
#endif
}

JSObject* ExtensionBrowserSettingsColorManagement::WrapObject(
    JSContext* aCx, JS::Handle<JSObject*> aGivenProto) {
#ifdef MOZ_FIREBLOOD_GECKO
  JSObject* wrapper =
      dom::ExtensionBrowserSettingsColorManagement_Binding::Wrap(aCx, this,
                                                                 aGivenProto);
  return fb_media_ebcm_has_wrapper(wrapper != nullptr ? 1 : 0) != 0 ? wrapper
                                                                    : nullptr;
#else
  return dom::ExtensionBrowserSettingsColorManagement_Binding::Wrap(
      aCx, this, aGivenProto);
#endif
}

nsIGlobalObject* ExtensionBrowserSettingsColorManagement::GetParentObject()
    const {
  return mGlobal;
}

}  // namespace mozilla::extensions
