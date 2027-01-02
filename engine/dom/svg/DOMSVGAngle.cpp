/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "DOMSVGAngle.h"

#include "SVGAnimatedOrient.h"
#include "mozilla/SVGContentUtils.h"
#include "mozilla/dom/SVGAngleBinding.h"
#include "mozilla/dom/SVGSVGElement.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla::dom {

NS_SVG_VAL_IMPL_CYCLE_COLLECTION_WRAPPERCACHED(DOMSVGAngle, mSVGElement)

DOMSVGAngle::DOMSVGAngle(SVGSVGElement* aSVGElement)
    : mSVGElement(aSVGElement), mType(AngleType::CreatedValue) {
  mVal = new SVGAnimatedOrient();
  mVal->Init();
}

JSObject* DOMSVGAngle::WrapObject(JSContext* aCx,
                                  JS::Handle<JSObject*> aGivenProto) {
  return SVGAngle_Binding::Wrap(aCx, this, aGivenProto);
}

uint16_t DOMSVGAngle::UnitType() const {
  uint16_t unitType;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_anim_1(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::AnimValue)) != 0u) {
#else
  if (mType == AngleType::AnimValue) {
#endif
    mSVGElement->FlushAnimations();
    unitType = mVal->mAnimValUnit;
  } else {
    unitType = mVal->mBaseValUnit;
  }
  return SVGAnimatedOrient::IsValidUnitType(unitType)
             ? unitType
             : SVGAngle_Binding::SVG_ANGLETYPE_UNKNOWN;
}

float DOMSVGAngle::Value() const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_anim_2(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::AnimValue)) != 0u) {
#else
  if (mType == AngleType::AnimValue) {
#endif
    mSVGElement->FlushAnimations();
    return mVal->GetAnimValue();
  }
  return mVal->GetBaseValue();
}

void DOMSVGAngle::SetValue(float aValue, ErrorResult& aRv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_anim_3(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::AnimValue)) != 0u) {
#else
  if (mType == AngleType::AnimValue) {
#endif
    aRv.ThrowNoModificationAllowedError("Animated values cannot be set");
    return;
  }
  bool isBaseVal = mType == AngleType::BaseValue;
  SVGContentUtils::NormalizeFloat(aValue);
  mVal->SetBaseValue(aValue, mVal->mBaseValUnit,
                     isBaseVal ? mSVGElement.get() : nullptr, isBaseVal);
}

float DOMSVGAngle::ValueInSpecifiedUnits() const {
  float value =
      (mType == AngleType::AnimValue) ? mVal->mAnimVal : mVal->mBaseVal;
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_dom_clamp_finite_f32(value);
#else
  return std::clamp(value, std::numeric_limits<float>::lowest(),
                    std::numeric_limits<float>::max());
#endif
}

void DOMSVGAngle::SetValueInSpecifiedUnits(float aValue, ErrorResult& aRv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_anim_4(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::AnimValue)) != 0u) {
#else
  if (mType == AngleType::AnimValue) {
#endif
    aRv.ThrowNoModificationAllowedError("Animated values cannot be set");
    return;
  }
  SVGContentUtils::NormalizeFloat(aValue);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_base_1(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::BaseValue)) != 0u) {
#else
  if (mType == AngleType::BaseValue) {
#endif
    mVal->SetBaseValueInSpecifiedUnits(aValue, mSVGElement);
  } else {
    mVal->mBaseVal = aValue;
  }
}

void DOMSVGAngle::NewValueSpecifiedUnits(uint16_t aUnitType,
                                         float aValueInSpecifiedUnits,
                                         ErrorResult& aRv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_anim_5(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::AnimValue)) != 0u) {
#else
  if (mType == AngleType::AnimValue) {
#endif
    aRv.ThrowNoModificationAllowedError("Animated values cannot be set");
    return;
  }
  if (!SVGAnimatedOrient::IsValidUnitType(aUnitType)) {
    aRv.ThrowNotSupportedError("Unknown unit type");
    return;
  }
  SVGContentUtils::NormalizeFloat(aValueInSpecifiedUnits);
  mVal->NewValueSpecifiedUnits(
      aUnitType, aValueInSpecifiedUnits,
      mType == AngleType::BaseValue ? mSVGElement.get() : nullptr);
}

void DOMSVGAngle::ConvertToSpecifiedUnits(uint16_t aUnitType,
                                          ErrorResult& aRv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_anim_6(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::AnimValue)) != 0u) {
#else
  if (mType == AngleType::AnimValue) {
#endif
    aRv.ThrowNoModificationAllowedError("Animated values cannot be set");
    return;
  }
  if (!SVGAnimatedOrient::IsValidUnitType(aUnitType)) {
    aRv.ThrowNotSupportedError("Unknown unit type");
    return;
  }
  mVal->ConvertToSpecifiedUnits(
      aUnitType, mType == AngleType::BaseValue ? mSVGElement.get() : nullptr);
}

void DOMSVGAngle::SetValueAsString(const nsAString& aValue, ErrorResult& aRv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_anim_7(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::AnimValue)) != 0u) {
#else
  if (mType == AngleType::AnimValue) {
#endif
    aRv.ThrowNoModificationAllowedError("Animated values cannot be set");
    return;
  }
  bool isBaseVal = mType == AngleType::BaseValue;
  aRv = mVal->SetBaseValueString(
      aValue, isBaseVal ? mSVGElement.get() : nullptr, isBaseVal);
}

void DOMSVGAngle::GetValueAsString(nsAString& aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_svga2_anim_8(static_cast<uint32_t>(mType), static_cast<uint32_t>(AngleType::AnimValue)) != 0u) {
#else
  if (mType == AngleType::AnimValue) {
#endif
    mSVGElement->FlushAnimations();
    mVal->GetAnimAngleValueString(aValue);
  } else {
    mVal->GetBaseAngleValueString(aValue);
  }
}

}  // namespace mozilla::dom
