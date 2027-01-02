/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/ServoElementSnapshot.h"

#include "mozilla/GeckoBindings.h"
#include "mozilla/dom/Element.h"
#include "nsContentUtils.h"
#include "nsIContentInlines.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

ServoElementSnapshot::ServoElementSnapshot(const Element& aElement)
    : mState(0),
      mContains(Flags(0)),
      mIsTableBorderNonzero(false),
      mIsSelectListBox(false),
      mClassAttributeChanged(false),
      mIdAttributeChanged(false) {
  MOZ_COUNT_CTOR(ServoElementSnapshot);
  MOZ_ASSERT(NS_IsMainThread());
  mIsInChromeDocument = nsContentUtils::IsChromeDoc(aElement.OwnerDoc());
  mSupportsLangAttr = aElement.SupportsLangAttr();
}

void ServoElementSnapshot::AddOtherPseudoClassState(const Element& aElement) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_sesn_has_pseudo_state(HasOtherPseudoClassState() ? 1 : 0)) {
#else
  if (HasOtherPseudoClassState()) {
#endif
    return;
  }

  mIsTableBorderNonzero = Gecko_IsTableBorderNonzero(&aElement);
  mIsSelectListBox = Gecko_IsSelectListBox(&aElement);

  mContains |= Flags::OtherPseudoClassState;
}

void ServoElementSnapshot::AddAttrs(const Element& aElement,
                                    int32_t aNameSpaceID, nsAtom* aAttribute) {
  if (aNameSpaceID == kNameSpaceID_None) {
    if (aAttribute == nsGkAtoms::_class) {
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_gfx_sesn_attr_already_changed(mClassAttributeChanged ? 1 : 0)) {
#else
      if (mClassAttributeChanged) {
#endif
        return;
      }
      mClassAttributeChanged = true;
    } else if (aAttribute == nsGkAtoms::id) {
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_gfx_sesn_attr_already_changed(mIdAttributeChanged ? 1 : 0)) {
#else
      if (mIdAttributeChanged) {
#endif
        return;
      }
      mIdAttributeChanged = true;
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_sesn_should_record_attr_name(
          mChangedAttrNames.Contains(aAttribute) ? 1 : 0)) {
#else
  if (!mChangedAttrNames.Contains(aAttribute)) {
#endif
    mChangedAttrNames.AppendElement(aAttribute);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_sesn_has_attrs(HasAttrs() ? 1 : 0)) {
#else
  if (HasAttrs()) {
#endif
    return;
  }

  uint32_t attrCount = aElement.GetAttrCount();
  mAttrs.SetCapacity(attrCount);
  for (uint32_t i = 0; i < attrCount; ++i) {
    const BorrowedAttrInfo info = aElement.GetAttrInfoAt(i);
    MOZ_ASSERT(info);
    mAttrs.AppendElement(AttrArray::InternalAttr{*info.mName, *info.mValue});
  }

  mContains |= Flags::Attributes;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_sesn_has_id(aElement.HasID() ? 1 : 0)) {
#else
  if (aElement.HasID()) {
#endif
    mContains |= Flags::Id;
  }

  if (const nsAttrValue* classValue = aElement.GetClasses()) {
    // FIXME(emilio): It's pretty unfortunate that this is only relevant for
    // SVG, yet it's a somewhat expensive copy. We should be able to do
    // better!
    mClass = *classValue;
    mContains |= Flags::MaybeClass;
  }
}

void ServoElementSnapshot::AddCustomStates(Element& aElement) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_sesn_has_custom_state(static_cast<uint32_t>(mContains),
                                   static_cast<uint32_t>(Flags::CustomState))) {
#else
  if (mContains & Flags::CustomState) {
#endif
    return;
  }
  mCustomStates = aElement.EnsureCustomStates().Clone();
  mContains |= Flags::CustomState;
}
}  // namespace mozilla
