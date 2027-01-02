/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "HTMLListAccessible.h"

#include "AccAttributes.h"
#include "States.h"
#include "mozilla/a11y/Role.h"
#include "nsAccessibilityService.h"
#include "nsCoreUtils.h"
#include "nsLayoutUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::a11y;

////////////////////////////////////////////////////////////////////////////////
// HTMLListAccessible
////////////////////////////////////////////////////////////////////////////////

role HTMLListAccessible::NativeRole() const {
  a11y::role r = GetAccService()->MarkupRole(mContent);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<a11y::role>(fb_widget_a11y_list_role_or_default(
      static_cast<uint32_t>(r), static_cast<uint32_t>(roles::NOTHING),
      static_cast<uint32_t>(roles::LIST)));
#else
  return r != roles::NOTHING ? r : roles::LIST;
#endif
}

uint64_t HTMLListAccessible::NativeState() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_widget_a11y_list_native_state(HyperTextAccessible::NativeState(),
                                          states::READONLY);
#else
  return HyperTextAccessible::NativeState() | states::READONLY;
#endif
}

////////////////////////////////////////////////////////////////////////////////
// HTMLLIAccessible
////////////////////////////////////////////////////////////////////////////////

HTMLLIAccessible::HTMLLIAccessible(nsIContent* aContent, DocAccessible* aDoc)
    : HyperTextAccessible(aContent, aDoc) {
  mType = eHTMLLiType;
}

role HTMLLIAccessible::NativeRole() const {
  a11y::role r = GetAccService()->MarkupRole(mContent);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<a11y::role>(fb_widget_a11y_list_role_or_default(
      static_cast<uint32_t>(r), static_cast<uint32_t>(roles::NOTHING),
      static_cast<uint32_t>(roles::LISTITEM)));
#else
  return r != roles::NOTHING ? r : roles::LISTITEM;
#endif
}

uint64_t HTMLLIAccessible::NativeState() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_widget_a11y_list_native_state(HyperTextAccessible::NativeState(),
                                          states::READONLY);
#else
  return HyperTextAccessible::NativeState() | states::READONLY;
#endif
}

nsRect HTMLLIAccessible::BoundsInAppUnits() const {
  nsRect rect = AccessibleWrap::BoundsInAppUnits();

  LocalAccessible* bullet = Bullet();
  nsIFrame* frame = GetFrame();
  MOZ_ASSERT(!(bullet && !frame), "Cannot have a bullet if there is no frame");

  if (bullet && frame &&
      frame->StyleList()->mListStylePosition !=
          StyleListStylePosition::Inside) {
    nsRect bulletRect = bullet->BoundsInAppUnits();
    return rect.Union(bulletRect);
  }

  return rect;
}

LocalAccessible* HTMLLIAccessible::Bullet() const {
  LocalAccessible* firstChild = LocalFirstChild();
  if (firstChild && firstChild->NativeRole() == roles::LISTITEM_MARKER) {
    return firstChild;
  }

  return nullptr;
}

////////////////////////////////////////////////////////////////////////////////
// HTMLListBulletAccessible
////////////////////////////////////////////////////////////////////////////////

role HTMLListBulletAccessible::NativeRole() const {
  return roles::LISTITEM_MARKER;
}

uint64_t HTMLListBulletAccessible::NativeState() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_widget_a11y_list_native_state(TextLeafAccessible::NativeState(),
                                          states::READONLY);
#else
  return TextLeafAccessible::NativeState() | states::READONLY;
#endif
}

already_AddRefed<AccAttributes> HTMLListBulletAccessible::NativeAttributes() {
  auto attributes = MakeRefPtr<AccAttributes>();
  return attributes.forget();
}

/* static */
void HTMLListBulletAccessible::ComputeText(nsIContent* aMarker,
                                           nsAString& aText) {
  if (Maybe<nsString> cssAlt = nsCoreUtils::GetCssAltContent(aMarker)) {
    aText = *cssAlt;
    return;
  }
  nsLayoutUtils::GetMarkerSpokenText(aMarker, aText);
}
