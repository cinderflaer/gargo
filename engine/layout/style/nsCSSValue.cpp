/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/* representation of simple property values within CSS declarations */

#include "nsCSSValue.h"

#include "gfxFontConstants.h"
#include "imgRequestProxy.h"
#include "mozilla/CORSMode.h"
#include "mozilla/FontPropertyTypes.h"
#include "mozilla/ServoBindings.h"
#include "mozilla/ServoStyleSet.h"
#include "mozilla/ServoTypes.h"
#include "mozilla/StyleSheetInlines.h"
#include "mozilla/css/ImageLoader.h"
#include "mozilla/dom/Document.h"
#include "nsCSSProps.h"
#include "nsContentUtils.h"
#include "nsDeviceContext.h"
#include "nsNetUtil.h"
#include "nsPresContext.h"
#include "nsStyleUtil.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::css;
using namespace mozilla::dom;

nsCSSValue::nsCSSValue(float aValue, nsCSSUnit aUnit) : mUnit(aUnit) {
  MOZ_ASSERT(eCSSUnit_Null == aUnit, "not a float value");
  mValue = aValue;
  MOZ_ASSERT(!std::isnan(mValue));
}

nsCSSValue::nsCSSValue(const nsCSSValue& aCopy) : mUnit(aCopy.mUnit) {
  if (eCSSUnit_Null != mUnit) {
    mValue = aCopy.mValue;
    MOZ_ASSERT(!std::isnan(mValue));
  } else {
    MOZ_ASSERT_UNREACHABLE("unknown unit");
  }
}

nsCSSValue& nsCSSValue::operator=(const nsCSSValue& aCopy) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_cssv_is_self_neq(this == &aCopy ? 1 : 0) != 0) {
    this->~nsCSSValue();
    new (this) nsCSSValue(aCopy);
  }
#else
  if (this != &aCopy) {
    this->~nsCSSValue();
    new (this) nsCSSValue(aCopy);
  }
#endif
  return *this;
}

nsCSSValue& nsCSSValue::operator=(nsCSSValue&& aOther) {
  MOZ_ASSERT(this != &aOther, "Self assigment with rvalue reference");

  Reset();
  mUnit = aOther.mUnit;
  mValue = aOther.mValue;
  aOther.mUnit = eCSSUnit_Null;

  return *this;
}

bool nsCSSValue::operator==(const nsCSSValue& aOther) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_cssv_eq_unit(static_cast<int32_t>(mUnit),
                          static_cast<int32_t>(aOther.mUnit)) == 0) {
    return false;
  }
#else
  if (mUnit != aOther.mUnit) {
    return false;
  }
#endif
  return mValue == aOther.mValue;
}

nscoord nsCSSValue::GetPixelLength() const {
  MOZ_ASSERT(IsPixelLengthUnit(), "not a fixed length unit");

#ifdef MOZ_FIREBLOOD_GECKO
  int32_t kind = -1;
  switch (mUnit) {
    case eCSSUnit_Pixel:
      kind = 0;
      break;
    case eCSSUnit_Pica:
      kind = 1;
      break;
    case eCSSUnit_Point:
      kind = 2;
      break;
    case eCSSUnit_Inch:
      kind = 3;
      break;
    case eCSSUnit_Millimeter:
      kind = 4;
      break;
    case eCSSUnit_Centimeter:
      kind = 5;
      break;
    case eCSSUnit_Quarter:
      kind = 6;
      break;
    default:
      NS_ERROR("should never get here");
      return 0;
  }
  return nsPresContext::CSSPixelsToAppUnits(
      fb_gfx_cssv_px_length(mValue, kind));
#else
  double scaleFactor;
  switch (mUnit) {
    case eCSSUnit_Pixel:
      return nsPresContext::CSSPixelsToAppUnits(mValue);
    case eCSSUnit_Pica:
      scaleFactor = 16.0;
      break;
    case eCSSUnit_Point:
      scaleFactor = 4 / 3.0;
      break;
    case eCSSUnit_Inch:
      scaleFactor = 96.0;
      break;
    case eCSSUnit_Millimeter:
      scaleFactor = 96 / 25.4;
      break;
    case eCSSUnit_Centimeter:
      scaleFactor = 96 / 2.54;
      break;
    case eCSSUnit_Quarter:
      scaleFactor = 96 / 101.6;
      break;
    default:
      NS_ERROR("should never get here");
      return 0;
  }
  return nsPresContext::CSSPixelsToAppUnits(float(mValue * scaleFactor));
#endif
}

void nsCSSValue::SetPercentValue(float aValue) {
  Reset();
  mUnit = eCSSUnit_Percent;
  mValue = aValue;
  MOZ_ASSERT(!std::isnan(mValue));
}

void nsCSSValue::SetFloatValue(float aValue, nsCSSUnit aUnit) {
  MOZ_ASSERT(IsFloatUnit(aUnit), "not a float value");
  Reset();
  if (IsFloatUnit(aUnit)) {
    mUnit = aUnit;
    mValue = aValue;
    MOZ_ASSERT(!std::isnan(mValue));
  }
}
