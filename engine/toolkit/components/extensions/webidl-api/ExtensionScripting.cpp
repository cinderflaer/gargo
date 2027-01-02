/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ExtensionScripting.h"
#include "ExtensionEventManager.h"

#include "mozilla/dom/ExtensionScriptingBinding.h"
#include "nsIGlobalObject.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::extensions {

NS_IMPL_CYCLE_COLLECTING_ADDREF(ExtensionScripting);
NS_IMPL_CYCLE_COLLECTING_RELEASE(ExtensionScripting)
NS_IMPL_CYCLE_COLLECTION_WRAPPERCACHE(ExtensionScripting, mGlobal,
                                      mExtensionBrowser);

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(ExtensionScripting)
  NS_WRAPPERCACHE_INTERFACE_MAP_ENTRY
  NS_INTERFACE_MAP_ENTRY(nsISupports)
NS_INTERFACE_MAP_END

ExtensionScripting::ExtensionScripting(nsIGlobalObject* aGlobal,
                                       ExtensionBrowser* aExtensionBrowser)
    : mGlobal(aGlobal), mExtensionBrowser(aExtensionBrowser) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(fb_media_escr_has_global(mGlobal != nullptr ? 1 : 0) !=
                        0);
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_escr_has_browser(mExtensionBrowser != nullptr ? 1 : 0) != 0);
#else
  MOZ_DIAGNOSTIC_ASSERT(mGlobal);
  MOZ_DIAGNOSTIC_ASSERT(mExtensionBrowser);
#endif
}

/* static */
bool ExtensionScripting::IsAllowed(JSContext* aCx, JSObject* aGlobal) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_escr_is_allowed() != 0;
#else
  return true;
#endif
}

JSObject* ExtensionScripting::WrapObject(JSContext* aCx,
                                         JS::Handle<JSObject*> aGivenProto) {
#ifdef MOZ_FIREBLOOD_GECKO
  JSObject* wrapper =
      dom::ExtensionScripting_Binding::Wrap(aCx, this, aGivenProto);
  return fb_media_escr_has_wrapper(wrapper != nullptr ? 1 : 0) != 0 ? wrapper
                                                                    : nullptr;
#else
  return dom::ExtensionScripting_Binding::Wrap(aCx, this, aGivenProto);
#endif
}

nsIGlobalObject* ExtensionScripting::GetParentObject() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_escr_has_parent(mGlobal != nullptr ? 1 : 0) != 0
             ? mGlobal.get()
             : nullptr;
#else
  return mGlobal;
#endif
}

}  // namespace mozilla::extensions
