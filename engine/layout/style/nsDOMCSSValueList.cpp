/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/* DOM object representing lists of values in DOM computed style */

#include "nsDOMCSSValueList.h"

#include <utility>

#include "mozilla/ErrorResult.h"
#include "nsString.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::dom;

nsDOMCSSValueList::nsDOMCSSValueList(bool aCommaDelimited)
    : CSSValue(), mCommaDelimited(aCommaDelimited) {}

nsDOMCSSValueList::~nsDOMCSSValueList() = default;

void nsDOMCSSValueList::AppendCSSValue(already_AddRefed<CSSValue> aValue) {
  RefPtr<CSSValue> val = aValue;
  mCSSValues.AppendElement(std::move(val));
}

void nsDOMCSSValueList::GetCssText(nsAString& aCssText) {
  aCssText.Truncate();

  uint32_t count = mCSSValues.Length();

  nsAutoString separator;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_dcvl_is_comma_delim(mCommaDelimited ? 1 : 0)) {
    separator.AssignLiteral(", ");
  } else {
    separator.Assign(char16_t(' '));
  }

  nsAutoString tmpStr;
  for (uint32_t i = 0; fb_gfx_dcvl_has_more(i, count); ++i) {
    CSSValue* cssValue = mCSSValues[i];
    NS_ASSERTION(cssValue,
                 "Eek!  Someone filled the value list with null CSSValues!");
    if (fb_gfx_dcvl_has_value(cssValue ? 1 : 0)) {
      cssValue->GetCssText(tmpStr);
      if (fb_gfx_dcvl_val_empty(tmpStr.IsEmpty() ? 1 : 0)) {
#ifdef DEBUG_caillon
        NS_ERROR("Eek!  An empty CSSValue!  Bad!");
#endif
        continue;
      }
      // If this isn't the first item in the list, then
      // it's ok to append a separator.
      if (fb_gfx_dcvl_need_separator(aCssText.IsEmpty() ? 1 : 0)) {
        aCssText.Append(separator);
      }
      aCssText.Append(tmpStr);
    }
  }
#else
  if (mCommaDelimited) {
    separator.AssignLiteral(", ");
  } else {
    separator.Assign(char16_t(' '));
  }

  nsAutoString tmpStr;
  for (uint32_t i = 0; i < count; ++i) {
    CSSValue* cssValue = mCSSValues[i];
    NS_ASSERTION(cssValue,
                 "Eek!  Someone filled the value list with null CSSValues!");
    if (cssValue) {
      cssValue->GetCssText(tmpStr);
      if (tmpStr.IsEmpty()) {
#ifdef DEBUG_caillon
        NS_ERROR("Eek!  An empty CSSValue!  Bad!");
#endif
        continue;
      }
      // If this isn't the first item in the list, then
      // it's ok to append a separator.
      if (!aCssText.IsEmpty()) {
        aCssText.Append(separator);
      }
      aCssText.Append(tmpStr);
    }
  }
#endif
}
