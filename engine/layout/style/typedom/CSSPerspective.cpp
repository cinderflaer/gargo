/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/dom/CSSPerspective.h"

#include "TypedOMUtils.h"
#include "mozilla/AlreadyAddRefed.h"
#include "mozilla/ErrorResult.h"
#include "mozilla/RefPtr.h"
#include "mozilla/ServoStyleConsts.h"
#include "mozilla/dom/BindingDeclarations.h"
#include "mozilla/dom/CSSKeywordValue.h"
#include "mozilla/dom/CSSKeywordValueBinding.h"
#include "mozilla/dom/CSSNumericValue.h"
#include "mozilla/dom/CSSUnitValue.h"
#include "mozilla/dom/DOMMatrix.h"
#include "nsCOMPtr.h"
#include "nsReadableUtils.h"
#include "nsString.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::dom {

CSSPerspective::CSSPerspective(nsCOMPtr<nsISupports> aParent, bool aIs2D,
                               OwningCSSPerspectiveValue aLength)
    : CSSTransformComponent(std::move(aParent), aIs2D,
                            TransformComponentType::Perspective),
      mLength(std::move(aLength)) {}

// static
RefPtr<CSSPerspective> CSSPerspective::Create(
    nsCOMPtr<nsISupports> aParent,
    const StylePerspectiveComponent& aPerspectiveComponent) {
  const auto& styleLength = aPerspectiveComponent.length;

  OwningCSSPerspectiveValue length;

  if (styleLength.IsNumeric()) {
    length.SetAsCSSNumericValue() =
        CSSNumericValue::Create(aParent, styleLength.AsNumeric());
  } else {
    length.SetAsCSSKeywordValue() =
        CSSKeywordValue::Create(aParent, styleLength.AsKeyword());
  }

  return MakeAndAddRef<CSSPerspective>(std::move(aParent), /* aIs2Da */ false,
                                       std::move(length));
}

NS_IMPL_ISUPPORTS_CYCLE_COLLECTION_INHERITED_0(CSSPerspective,
                                               CSSTransformComponent)
NS_IMPL_CYCLE_COLLECTION_INHERITED(CSSPerspective, CSSTransformComponent,
                                   mLength)

JSObject* CSSPerspective::WrapObject(JSContext* aCx,
                                     JS::Handle<JSObject*> aGivenProto) {
  return CSSPerspective_Binding::Wrap(aCx, this, aGivenProto);
}

// start of CSSPerspective Web IDL implementation

// https://drafts.css-houdini.org/css-typed-om-1/#dom-cssperspective-cssperspective
//
//  static
already_AddRefed<CSSPerspective> CSSPerspective::Constructor(
    const GlobalObject& aGlobal, const CSSPerspectiveValue& aLength,
    ErrorResult& aRv) {
  nsCOMPtr<nsISupports> global = aGlobal.GetAsSupports();

  // Step 1 & 2.
  auto length = ConstructLength(global, aLength, aRv);
  if (aRv.Failed()) {
    return nullptr;
  }

  // Step 3.
  return MakeAndAddRef<CSSPerspective>(std::move(global), /* aIs2D */ false,
                                       std::move(length));
}

void CSSPerspective::GetLength(OwningCSSPerspectiveValue& aRetVal) const {
  aRetVal = mLength;
}

void CSSPerspective::SetLength(const CSSPerspectiveValue& aArg,
                               ErrorResult& aRv) {
  auto length = ConstructLength(mParent, aArg, aRv);
  if (aRv.Failed()) {
    return;
  }

  mLength = std::move(length);
}

// end of CSSPerspective Web IDL implementation

already_AddRefed<DOMMatrix> CSSPerspective::ToMatrix(ErrorResult& aRv) {
  auto matrix = MakeRefPtr<DOMMatrix>(mParent);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_cps_not_numeric(mLength.IsCSSNumericValue() ? 1 : 0)) {
#else
  if (!mLength.IsCSSNumericValue()) {
#endif
    return matrix.forget();
  }

  auto length = mLength.GetAsCSSNumericValue()->ToStyleUnitValue("px"_ns, aRv);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_cps_failed(aRv.Failed() ? 1 : 0)) {
#else
  if (aRv.Failed()) {
#endif
    return nullptr;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  matrix->PerspectiveSelf(
      static_cast<float>(fb_gfx_cps_clamp_min_length(static_cast<double>(length->value))));
#else
  matrix->PerspectiveSelf(std::max(length->value, 1.0f));
#endif

  return matrix.forget();
}

void CSSPerspective::ToCssTextWithProperty(const CSSPropertyId& aPropertyId,
                                           nsACString& aDest) const {
  aDest.Append("perspective("_ns);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_cps_is_numeric_value(mLength.IsCSSNumericValue() ? 1 : 0)) {
#else
  if (mLength.IsCSSNumericValue()) {
#endif
    mLength.GetAsCSSNumericValue()->ToCssTextWithProperty(aPropertyId, aDest);
  } else {
    mLength.GetAsCSSKeywordValue()->ToCssTextWithProperty(aPropertyId, aDest);
  }

  aDest.Append(")"_ns);
}

// Step 1-2 of:
// https://drafts.css-houdini.org/css-typed-om-1/#dom-cssperspective-cssperspective
//
// static
OwningCSSPerspectiveValue CSSPerspective::ConstructLength(
    nsCOMPtr<nsISupports> aGlobal, const CSSPerspectiveValue& aLength,
    ErrorResult& aRv) {
  OwningCSSPerspectiveValue result;

  // Step 1.
  if (aLength.IsCSSNumericValue()) {
    auto& length = aLength.GetAsCSSNumericValue();

    // Step 1.1.
    if (!length.GetNumericType().MatchesLength()) {
      aRv.ThrowTypeError("Numeric length must match <length>");
      return result;
    }

    result.SetAsCSSNumericValue() = length;
    return result;
  }

  // Step 2.
  CSSKeywordish keywordish;
  ToCSSKeywordish(aLength, keywordish);

  // Step 2.1.
  RefPtr<CSSKeywordValue> length =
      CSSKeywordValue::Create(std::move(aGlobal), keywordish);

  // Step 2.2.
  if (!length->GetValue().Equals("none"_ns,
                                 nsCaseInsensitiveUTF8StringComparator)) {
    aRv.ThrowTypeError(
        "Keyword length must match case-insensitive keyword 'none'");
    return result;
  }

  result.SetAsCSSKeywordValue() = std::move(length);
  return result;
}

const CSSPerspective& CSSTransformComponent::GetAsCSSPerspective() const {
  MOZ_DIAGNOSTIC_ASSERT(mTransformComponentType ==
                        TransformComponentType::Perspective);

  return *static_cast<const CSSPerspective*>(this);
}

CSSPerspective& CSSTransformComponent::GetAsCSSPerspective() {
  MOZ_DIAGNOSTIC_ASSERT(mTransformComponentType ==
                        TransformComponentType::Perspective);

  return *static_cast<CSSPerspective*>(this);
}

}  // namespace mozilla::dom
