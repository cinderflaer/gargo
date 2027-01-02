/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsCOMArray.h"

#include "mozilla/OperatorNewExtensions.h"
#include "nsCOMPtr.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

// This specialization is private to nsCOMArray.
// It exists solely to automatically zero-out newly created array elements.
template <>
class nsTArrayElementTraits<nsISupports*> {
  typedef nsISupports* E;

 public:
  // Zero out the value
  static inline void Construct(E* aE) {
    new (mozilla::KnownNotNull, static_cast<void*>(aE)) E();
  }
  // Invoke the copy-constructor in place.
  template <class A>
  static inline void Construct(E* aE, const A& aArg) {
    new (mozilla::KnownNotNull, static_cast<void*>(aE)) E(aArg);
  }
  // Construct in place.
  template <class... Args>
  static inline void Emplace(E* aE, Args&&... aArgs) {
    new (mozilla::KnownNotNull, static_cast<void*>(aE))
        E(std::forward<Args>(aArgs)...);
  }
  // Invoke the destructor in place.
  static inline void Destruct(E* aE) { aE->~E(); }
};

static void ReleaseObjects(nsTArray<nsISupports*>& aArray);

// implementations of non-trivial methods in nsCOMArray_base

nsCOMArray_base::nsCOMArray_base(const nsCOMArray_base& aOther) {
  // make sure we do only one allocation
  mArray.SetCapacity(aOther.Count());
  AppendObjects(aOther);
}

nsCOMArray_base::~nsCOMArray_base() { Clear(); }

int32_t nsCOMArray_base::IndexOf(nsISupports* aObject,
                                 uint32_t aStartIndex) const {
  return mArray.IndexOf(aObject, aStartIndex);
}

int32_t nsCOMArray_base::IndexOfObject(nsISupports* aObject) const {
  nsCOMPtr<nsISupports> supports = do_QueryInterface(aObject);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_carr2_has_supports(supports ? 1u : 0u) == 0u)) {
    return fb_xpcom_carr2_not_found();
  }
#else
  if (NS_WARN_IF(!supports)) {
    return -1;
  }
#endif

  uint32_t i, count;
  int32_t retval = -1;
  count = mArray.Length();
  for (i = 0; i < count; ++i) {
    nsCOMPtr<nsISupports> arrayItem = do_QueryInterface(mArray[i]);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_carr2_item_matches(arrayItem == supports ? 1u : 0u) != 0u) {
#else
    if (arrayItem == supports) {
#endif
      retval = i;
      break;
    }
  }
  return retval;
}

bool nsCOMArray_base::EnumerateForwards(nsBaseArrayEnumFunc aFunc,
                                        void* aData) const {
#ifdef MOZ_FIREBLOOD_GECKO
  for (uint32_t index = 0; index < mArray.Length();
       index = fb_xpcom_carr2_next_idx(index)) {
    if (fb_xpcom_carr2_enum_stop((*aFunc)(mArray[index], aData) ? 1u : 0u) !=
        0u) {
#else
  for (uint32_t index = 0; index < mArray.Length(); ++index) {
    if (!(*aFunc)(mArray[index], aData)) {
#endif
      return false;
    }
  }

  return true;
}

bool nsCOMArray_base::EnumerateBackwards(nsBaseArrayEnumFunc aFunc,
                                         void* aData) const {
  for (uint32_t index = mArray.Length(); index--;) {
    if (!(*aFunc)(mArray[index], aData)) {
      return false;
    }
  }

  return true;
}

bool nsCOMArray_base::InsertObjectAt(nsISupports* aObject, int32_t aIndex) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_carr2_insert_ok((uint32_t)aIndex,
                               static_cast<uint32_t>(mArray.Length())) == 0u) {
#else
  if ((uint32_t)aIndex > mArray.Length()) {
#endif
    return false;
  }

  mArray.InsertElementAt(aIndex, aObject);

  NS_IF_ADDREF(aObject);
  return true;
}

void nsCOMArray_base::InsertElementAt(uint32_t aIndex, nsISupports* aElement) {
  mArray.InsertElementAt(aIndex, aElement);
  NS_IF_ADDREF(aElement);
}

void nsCOMArray_base::InsertElementAt(uint32_t aIndex,
                                      already_AddRefed<nsISupports> aElement) {
  mArray.InsertElementAt(aIndex, aElement.take());
}

bool nsCOMArray_base::InsertObjectsAt(const nsCOMArray_base& aObjects,
                                      int32_t aIndex) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_xpcom_comarr_can_insert((uint32_t)aIndex,
                                  static_cast<uint32_t>(mArray.Length()))) {
#else
  if ((uint32_t)aIndex > mArray.Length()) {
#endif
    return false;
  }

  mArray.InsertElementsAt(aIndex, aObjects.mArray);

  // need to addref all these
  uint32_t count = aObjects.Length();
  for (uint32_t i = 0; i < count; ++i) {
    NS_IF_ADDREF(aObjects[i]);
  }

  return true;
}

void nsCOMArray_base::InsertElementsAt(uint32_t aIndex,
                                       const nsCOMArray_base& aElements) {
  mArray.InsertElementsAt(aIndex, aElements.mArray);

  // need to addref all these
  uint32_t count = aElements.Length();
  for (uint32_t i = 0; i < count; ++i) {
    NS_IF_ADDREF(aElements[i]);
  }
}

void nsCOMArray_base::InsertElementsAt(uint32_t aIndex,
                                       nsISupports* const* aElements,
                                       uint32_t aCount) {
  mArray.InsertElementsAt(aIndex, aElements, aCount);

  // need to addref all these
  for (uint32_t i = 0; i < aCount; ++i) {
    NS_IF_ADDREF(aElements[i]);
  }
}

void nsCOMArray_base::ReplaceObjectAt(nsISupports* aObject, int32_t aIndex) {
  mArray.EnsureLengthAtLeast(aIndex + 1);
  nsISupports* oldObject = mArray[aIndex];
  // Make sure to addref first, in case aObject == oldObject
  NS_IF_ADDREF(mArray[aIndex] = aObject);
  NS_IF_RELEASE(oldObject);
}

bool nsCOMArray_base::RemoveObject(nsISupports* aObject) {
  bool result = mArray.RemoveElement(aObject);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_carr2_remove_ok(result ? 1u : 0u) != 0u) {
#else
  if (result) {
#endif
    NS_IF_RELEASE(aObject);
  }
  return result;
}

bool nsCOMArray_base::RemoveObjectAt(int32_t aIndex) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_comarr_can_remove_at(uint32_t(aIndex),
                                    static_cast<uint32_t>(mArray.Length())) != 0u) {
#else
  if (uint32_t(aIndex) < mArray.Length()) {
#endif
    nsISupports* element = mArray[aIndex];

    mArray.RemoveElementAt(aIndex);
    NS_IF_RELEASE(element);
    return true;
  }

  return false;
}

void nsCOMArray_base::RemoveElementAt(uint32_t aIndex) {
  nsISupports* element = mArray[aIndex];
  mArray.RemoveElementAt(aIndex);
  NS_IF_RELEASE(element);
}

bool nsCOMArray_base::RemoveObjectsAt(int32_t aIndex, int32_t aCount) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_comarr_range_valid(uint32_t(aIndex), uint32_t(aCount),
                                  static_cast<uint32_t>(mArray.Length()))) {
#else
  if (uint32_t(aIndex) + uint32_t(aCount) <= mArray.Length()) {
#endif
    nsTArray<nsISupports*> elementsToDestroy(aCount);
    elementsToDestroy.AppendElements(mArray.Elements() + aIndex, aCount);
    mArray.RemoveElementsAt(aIndex, aCount);
    ReleaseObjects(elementsToDestroy);
    return true;
  }

  return false;
}

void nsCOMArray_base::RemoveElementsAt(uint32_t aIndex, uint32_t aCount) {
  nsTArray<nsISupports*> elementsToDestroy(aCount);
  elementsToDestroy.AppendElements(mArray.Elements() + aIndex, aCount);
  mArray.RemoveElementsAt(aIndex, aCount);
  ReleaseObjects(elementsToDestroy);
}

// useful for destructors
void ReleaseObjects(nsTArray<nsISupports*>& aArray) {
#ifdef MOZ_FIREBLOOD_GECKO
  for (uint32_t i = 0;
       fb_xpcom_carr2_has_count(static_cast<uint32_t>(aArray.Length())) != 0u &&
       i < aArray.Length();
       ++i) {
#else
  for (uint32_t i = 0; i < aArray.Length(); ++i) {
#endif
    NS_IF_RELEASE(aArray[i]);
  }
}

void nsCOMArray_base::Clear() {
  nsTArray<nsISupports*> objects = std::move(mArray);
  ReleaseObjects(objects);
}

bool nsCOMArray_base::SetCount(int32_t aNewCount) {
  NS_ASSERTION(aNewCount >= 0, "SetCount(negative index)");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_carr2_new_count_neg(aNewCount) != 0u) {
#else
  if (aNewCount < 0) {
#endif
    return false;
  }

  int32_t count = mArray.Length();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_comarr_should_shrink(count, aNewCount) != 0u) {
    RemoveObjectsAt(aNewCount, fb_xpcom_carr2_sub_len(count, aNewCount));
#else
  if (count > aNewCount) {
    RemoveObjectsAt(aNewCount, mArray.Length() - aNewCount);
#endif
  }
  mArray.SetLength(aNewCount);
  return true;
}
