/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "TextLeafAccessible.h"

#include "mozilla/a11y/Role.h"
#include "nsCoreUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla::a11y;

////////////////////////////////////////////////////////////////////////////////
// TextLeafAccessible
////////////////////////////////////////////////////////////////////////////////

TextLeafAccessible::TextLeafAccessible(nsIContent* aContent,
                                       DocAccessible* aDoc)
    : LinkableAccessible(aContent, aDoc) {
  mType = eTextLeafType;
  mGenericTypes |= eText;
  mStateFlags |= eNoKidsFromDOM;
}

TextLeafAccessible::~TextLeafAccessible() = default;

role TextLeafAccessible::NativeRole() const {
  nsIFrame* frame = GetFrame();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_a11y_textleaf_is_static(
          (frame && frame->IsGeneratedContentFrame()) ? 1 : 0,
          nsCoreUtils::IsPseudoElement(GetContent()) ? 1 : 0)) {
    return roles::STATICTEXT;
  }
#else
  if ((frame && frame->IsGeneratedContentFrame()) ||
      nsCoreUtils::IsPseudoElement(GetContent())) {
    return roles::STATICTEXT;
  }
#endif

  return roles::TEXT_LEAF;
}

void TextLeafAccessible::AppendTextTo(nsAString& aText, uint32_t aStartOffset,
                                      uint32_t aLength) {
  aText.Append(Substring(mText, aStartOffset, aLength));
}

ENameValueFlag TextLeafAccessible::DirectName(nsString& aName) const {
  // Text node, ARIA can't be used.
  aName = mText;
  return eNameOK;
}

bool TextLeafAccessible::HasPrimaryAction() const {
  // Even though it's possible to add a click listener to a text leaf, it
  // cannot be triggered by the user, so it is effectively irrelevant.
  // Therefore, a text leaf can only be actionable through an ancestor; see
  // ActionAncestor.
  return false;
}
