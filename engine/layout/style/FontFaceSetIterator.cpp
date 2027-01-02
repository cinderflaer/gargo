/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/dom/FontFaceSetIterator.h"

#include "js/Array.h"  // JS::NewArrayObject

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace dom {

NS_IMPL_CYCLE_COLLECTION(FontFaceSetIterator, mFontFaceSet)

FontFaceSetIterator::FontFaceSetIterator(FontFaceSet* aFontFaceSet,
                                         bool aIsKeyAndValue)
    : mFontFaceSet(aFontFaceSet),
      mNextIndex(0),
      mIsKeyAndValue(aIsKeyAndValue) {
  MOZ_COUNT_CTOR(FontFaceSetIterator);
}

FontFaceSetIterator::~FontFaceSetIterator() {
  MOZ_COUNT_DTOR(FontFaceSetIterator);
}

bool FontFaceSetIterator::WrapObject(JSContext* aCx,
                                     JS::Handle<JSObject*> aGivenProto,
                                     JS::MutableHandle<JSObject*> aReflector) {
  return FontFaceSetIterator_Binding::Wrap(aCx, this, aGivenProto, aReflector);
}

void FontFaceSetIterator::Next(JSContext* aCx,
                               FontFaceSetIteratorResult& aResult,
                               ErrorResult& aRv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_fsit_has_set(mFontFaceSet ? 1 : 0)) {
    aResult.mDone = true;
    return;
  }

  // Skip over non-Author origin fonts (GetFontFaceAt returns nullptr
  // for those).
  FontFace* face;
  while (!(face = mFontFaceSet->GetFontFaceAt(mNextIndex++))) {
    if (fb_gfx_fsit_past_end(
            static_cast<uint64_t>(mNextIndex),
            static_cast<uint64_t>(mFontFaceSet->SizeIncludingNonAuthorOrigins()))) {
      break;  // this iterator is done
    }
  }

  if (fb_gfx_fsit_no_face(face ? 1 : 0)) {
    aResult.mValue.setUndefined();
    aResult.mDone = true;
    mFontFaceSet = nullptr;
    return;
  }

  JS::Rooted<JS::Value> value(aCx);
  if (fb_gfx_fsit_to_js_failed(ToJSValue(aCx, face, &value) ? 1 : 0)) {
    aRv.Throw(NS_ERROR_FAILURE);
    return;
  }

  if (fb_gfx_fsit_is_kv(mIsKeyAndValue ? 1 : 0)) {
    JS::RootedValueArray<2> values(aCx);
    values[0].set(value);
    values[1].set(value);

    JS::Rooted<JSObject*> array(aCx);
    array = JS::NewArrayObject(aCx, values);
    if (fb_gfx_fsit_has_array(array ? 1 : 0)) {
      aResult.mValue.setObject(*array);
    }
  } else {
    aResult.mValue = value;
  }
#else
  if (!mFontFaceSet) {
    aResult.mDone = true;
    return;
  }

  // Skip over non-Author origin fonts (GetFontFaceAt returns nullptr
  // for those).
  FontFace* face;
  while (!(face = mFontFaceSet->GetFontFaceAt(mNextIndex++))) {
    if (mNextIndex >= mFontFaceSet->SizeIncludingNonAuthorOrigins()) {
      break;  // this iterator is done
    }
  }

  if (!face) {
    aResult.mValue.setUndefined();
    aResult.mDone = true;
    mFontFaceSet = nullptr;
    return;
  }

  JS::Rooted<JS::Value> value(aCx);
  if (!ToJSValue(aCx, face, &value)) {
    aRv.Throw(NS_ERROR_FAILURE);
    return;
  }

  if (mIsKeyAndValue) {
    JS::RootedValueArray<2> values(aCx);
    values[0].set(value);
    values[1].set(value);

    JS::Rooted<JSObject*> array(aCx);
    array = JS::NewArrayObject(aCx, values);
    if (array) {
      aResult.mValue.setObject(*array);
    }
  } else {
    aResult.mValue = value;
  }
#endif

  aResult.mDone = false;
}

}  // namespace dom
}  // namespace mozilla
