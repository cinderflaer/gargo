/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/dom/CSSTransformComponent.h"

#include "mozilla/AlreadyAddRefed.h"
#include "mozilla/Assertions.h"
#include "mozilla/CSSPropertyId.h"
#include "mozilla/ErrorResult.h"
#include "mozilla/dom/CSSMatrixComponent.h"
#include "mozilla/dom/CSSPerspective.h"
#include "mozilla/dom/CSSRotate.h"
#include "mozilla/dom/CSSScale.h"
#include "mozilla/dom/CSSSkew.h"
#include "mozilla/dom/CSSSkewX.h"
#include "mozilla/dom/CSSSkewY.h"
#include "mozilla/dom/CSSTransformComponentBinding.h"
#include "mozilla/dom/CSSTranslate.h"
#include "mozilla/dom/DOMMatrix.h"
#include "nsCycleCollectionParticipant.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::dom {

CSSTransformComponent::CSSTransformComponent(
    nsCOMPtr<nsISupports> aParent, bool aIs2D,
    TransformComponentType aTransformComponentType)
    : mParent(std::move(aParent)),
      mIs2D(aIs2D),
      mTransformComponentType(aTransformComponentType) {
  MOZ_ASSERT(mParent);
}

NS_IMPL_CYCLE_COLLECTING_ADDREF(CSSTransformComponent)
NS_IMPL_CYCLE_COLLECTING_RELEASE(CSSTransformComponent)
NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(CSSTransformComponent)
  NS_WRAPPERCACHE_INTERFACE_MAP_ENTRY
  NS_INTERFACE_MAP_ENTRY(nsISupports)
NS_INTERFACE_MAP_END
NS_IMPL_CYCLE_COLLECTION_WRAPPERCACHE(CSSTransformComponent, mParent)

nsISupports* CSSTransformComponent::GetParentObject() const { return mParent; }

JSObject* CSSTransformComponent::WrapObject(JSContext* aCx,
                                            JS::Handle<JSObject*> aGivenProto) {
  return CSSTransformComponent_Binding::Wrap(aCx, this, aGivenProto);
}

// start of CSSTransformComponent Web IDL implementation

// https://drafts.css-houdini.org/css-typed-om-1/#dom-csstransformcomponent-is2d
bool CSSTransformComponent::Is2D() const { return mIs2D; }

// https://drafts.css-houdini.org/css-typed-om-1/#dom-csstransformcomponent-is2d
void CSSTransformComponent::SetIs2D(bool aArg) {
  switch (GetTransformComponentType()) {
    // https://drafts.css-houdini.org/css-typed-om-1/#dom-cssskew-is2d
    case TransformComponentType::Skew:
    case TransformComponentType::SkewX:
    case TransformComponentType::SkewY:
    // https://drafts.css-houdini.org/css-typed-om-1/#dom-cssperspective-is2d
    case TransformComponentType::Perspective:
      break;

    default:
      mIs2D = aArg;
  }
}

// https://drafts.css-houdini.org/css-typed-om-1/#dom-csstransformcomponent-tomatrix
already_AddRefed<DOMMatrix> CSSTransformComponent::ToMatrix(ErrorResult& aRv) {
  // Step 1.
  auto matrix = [this](ErrorResult& aRv) -> RefPtr<DOMMatrix> {
    switch (GetTransformComponentType()) {
      case TransformComponentType::Translate: {
        return GetAsCSSTranslate().ToMatrix(aRv);
      }

      case TransformComponentType::Rotate: {
        return GetAsCSSRotate().ToMatrix(aRv);
      }

      case TransformComponentType::Scale: {
        return GetAsCSSScale().ToMatrix(aRv);
      }

      case TransformComponentType::Skew: {
        return GetAsCSSSkew().ToMatrix(aRv);
      }

      case TransformComponentType::SkewX: {
        return GetAsCSSSkewX().ToMatrix(aRv);
      }

      case TransformComponentType::SkewY: {
        return GetAsCSSSkewY().ToMatrix(aRv);
      }

      case TransformComponentType::Perspective: {
        return GetAsCSSPerspective().ToMatrix(aRv);
      }

      case TransformComponentType::MatrixComponent: {
        return GetAsCSSMatrixComponent().ToMatrix(aRv);
      }
    }
    MOZ_MAKE_COMPILER_ASSUME_IS_UNREACHABLE("Bad type value!");
  }(aRv);

  if (aRv.Failed()) {
    return nullptr;
  }

  // Step 2.
  return matrix.forget();
}

void CSSTransformComponent::Stringify(nsACString& aRetVal) {
  ToCssTextWithProperty(CSSPropertyId(eCSSProperty_UNKNOWN), aRetVal);
}

// end of CSSTransformComponent Web IDL implementation

bool CSSTransformComponent::IsCSSTranslate() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_ctc_is_translate(
             static_cast<uint32_t>(mTransformComponentType),
             static_cast<uint32_t>(TransformComponentType::Translate)) != 0;
#else
  return mTransformComponentType == TransformComponentType::Translate;
#endif
}

bool CSSTransformComponent::IsCSSRotate() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_ctc_is_rotate(
             static_cast<uint32_t>(mTransformComponentType),
             static_cast<uint32_t>(TransformComponentType::Rotate)) != 0;
#else
  return mTransformComponentType == TransformComponentType::Rotate;
#endif
}

bool CSSTransformComponent::IsCSSScale() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_ctc_is_scale(
             static_cast<uint32_t>(mTransformComponentType),
             static_cast<uint32_t>(TransformComponentType::Scale)) != 0;
#else
  return mTransformComponentType == TransformComponentType::Scale;
#endif
}

bool CSSTransformComponent::IsCSSSkew() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_ctc_is_skew(
             static_cast<uint32_t>(mTransformComponentType),
             static_cast<uint32_t>(TransformComponentType::Skew)) != 0;
#else
  return mTransformComponentType == TransformComponentType::Skew;
#endif
}

bool CSSTransformComponent::IsCSSSkewX() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_ctc_is_skew_x(
             static_cast<uint32_t>(mTransformComponentType),
             static_cast<uint32_t>(TransformComponentType::SkewX)) != 0;
#else
  return mTransformComponentType == TransformComponentType::SkewX;
#endif
}

bool CSSTransformComponent::IsCSSSkewY() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_ctc_is_skew_y(
             static_cast<uint32_t>(mTransformComponentType),
             static_cast<uint32_t>(TransformComponentType::SkewY)) != 0;
#else
  return mTransformComponentType == TransformComponentType::SkewY;
#endif
}

bool CSSTransformComponent::IsCSSPerspective() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_ctc_is_perspective(
             static_cast<uint32_t>(mTransformComponentType),
             static_cast<uint32_t>(TransformComponentType::Perspective)) != 0;
#else
  return mTransformComponentType == TransformComponentType::Perspective;
#endif
}

bool CSSTransformComponent::IsCSSMatrixComponent() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_ctc_is_matrix(
             static_cast<uint32_t>(mTransformComponentType),
             static_cast<uint32_t>(TransformComponentType::MatrixComponent)) != 0;
#else
  return mTransformComponentType == TransformComponentType::MatrixComponent;
#endif
}

void CSSTransformComponent::ToCssTextWithProperty(
    const CSSPropertyId& aPropertyId, nsACString& aDest) const {
  switch (GetTransformComponentType()) {
    case TransformComponentType::MatrixComponent: {
      const CSSMatrixComponent& matrixComponent = GetAsCSSMatrixComponent();

      matrixComponent.ToCssTextWithProperty(aPropertyId, aDest);
      break;
    }

    case TransformComponentType::Perspective: {
      const CSSPerspective& perspective = GetAsCSSPerspective();

      perspective.ToCssTextWithProperty(aPropertyId, aDest);
      break;
    }

    case TransformComponentType::SkewY: {
      const CSSSkewY& skewY = GetAsCSSSkewY();

      skewY.ToCssTextWithProperty(aPropertyId, aDest);
      break;
    }

    case TransformComponentType::SkewX: {
      const CSSSkewX& skewX = GetAsCSSSkewX();

      skewX.ToCssTextWithProperty(aPropertyId, aDest);
      break;
    }

    case TransformComponentType::Skew: {
      const CSSSkew& skew = GetAsCSSSkew();

      skew.ToCssTextWithProperty(aPropertyId, aDest);
      break;
    }

    case TransformComponentType::Scale: {
      const CSSScale& scale = GetAsCSSScale();

      scale.ToCssTextWithProperty(aPropertyId, aDest);
      break;
    }

    case TransformComponentType::Rotate: {
      const CSSRotate& rotate = GetAsCSSRotate();

      rotate.ToCssTextWithProperty(aPropertyId, aDest);
      break;
    }

    case TransformComponentType::Translate: {
      const CSSTranslate& translate = GetAsCSSTranslate();

      translate.ToCssTextWithProperty(aPropertyId, aDest);
      break;
    }
  }
}

}  // namespace mozilla::dom
