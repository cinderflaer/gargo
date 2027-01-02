/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/widget/NativeMenuSupport.h"

#include "DBusMenu.h"
#include "MainThreadUtils.h"
#include "NativeMenuGtk.h"
#include "mozilla/StaticPrefs_widget.h"
#include "nsWindow.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla::widget {

void NativeMenuSupport::CreateNativeMenuBar(nsIWidget* aParent,
                                            dom::Element* aMenuBarElement) {
  MOZ_RELEASE_ASSERT(NS_IsMainThread(),
                     "Attempting to create native menu bar on wrong thread!");

#ifdef MOZ_ENABLE_DBUS
#  ifdef MOZ_FIREBLOOD_GECKO
  const bool prefOn =
      aMenuBarElement && StaticPrefs::widget_gtk_global_menu_enabled();
  const bool dbusOk = prefOn && DBusMenuFunctions::Init();
  if (fb_widget_natmenusup_can_create_bar(aMenuBarElement ? 1u : 0u,
                                          prefOn ? 1u : 0u, dbusOk ? 1u : 0u)) {
#  else
  if (aMenuBarElement && StaticPrefs::widget_gtk_global_menu_enabled() &&
      DBusMenuFunctions::Init()) {
#  endif
    if (auto window = nsWindow::FromWidget(aParent)) {
      window->SetDBusMenuBar(DBusMenuBar::Create(aMenuBarElement));
    }
  }
#endif
}

already_AddRefed<NativeMenu> NativeMenuSupport::CreateNativePopupMenu(
    dom::Element* aPopup) {
  return MakeAndAddRef<NativeMenuGtk>(aPopup);
}

bool NativeMenuSupport::ShouldUseNativeAnchoredMenus() { return false; }

bool NativeMenuSupport::ShouldUseNativeContextMenus() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_widget_natmenusup_use_context(NativeMenuGtk::CanUse() ? 1u : 0u) !=
         0u;
#else
  return NativeMenuGtk::CanUse();
#endif
}

}  // namespace mozilla::widget
