/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ExtensionAlarms.h"
#include "ExtensionEventManager.h"

#include "mozilla/dom/ExtensionAlarmsBinding.h"
#include "nsIGlobalObject.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace extensions {

NS_IMPL_CYCLE_COLLECTING_ADDREF(ExtensionAlarms);
NS_IMPL_CYCLE_COLLECTING_RELEASE(ExtensionAlarms)
NS_IMPL_CYCLE_COLLECTION_WRAPPERCACHE(ExtensionAlarms, mGlobal,
                                      mExtensionBrowser, mOnAlarmEventMgr);

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(ExtensionAlarms)
  NS_WRAPPERCACHE_INTERFACE_MAP_ENTRY
  NS_INTERFACE_MAP_ENTRY(nsISupports)
NS_INTERFACE_MAP_END

NS_IMPL_WEBEXT_EVENTMGR(ExtensionAlarms, u"onAlarm"_ns, OnAlarm)

ExtensionAlarms::ExtensionAlarms(nsIGlobalObject* aGlobal,
                                 ExtensionBrowser* aExtensionBrowser)
    : mGlobal(aGlobal), mExtensionBrowser(aExtensionBrowser) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(fb_media_eala_has_global(mGlobal != nullptr ? 1 : 0) !=
                        0);
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_eala_has_browser(mExtensionBrowser != nullptr ? 1 : 0) != 0);
#else
  MOZ_DIAGNOSTIC_ASSERT(mGlobal);
  MOZ_DIAGNOSTIC_ASSERT(mExtensionBrowser);
#endif
}

/* static */
bool ExtensionAlarms::IsAllowed(JSContext* aCx, JSObject* aGlobal) {
  // TODO(Bug 1725478): this API visibility should be gated by the "alarms"
  // permission.
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_eala_is_allowed() != 0;
#else
  return true;
#endif
}

JSObject* ExtensionAlarms::WrapObject(JSContext* aCx,
                                      JS::Handle<JSObject*> aGivenProto) {
#ifdef MOZ_FIREBLOOD_GECKO
  JSObject* wrapper =
      dom::ExtensionAlarms_Binding::Wrap(aCx, this, aGivenProto);
  return fb_media_eala_has_wrapper(wrapper != nullptr ? 1 : 0) != 0 ? wrapper
                                                                    : nullptr;
#else
  return dom::ExtensionAlarms_Binding::Wrap(aCx, this, aGivenProto);
#endif
}

nsIGlobalObject* ExtensionAlarms::GetParentObject() const { return mGlobal; }

}  // namespace extensions
}  // namespace mozilla
