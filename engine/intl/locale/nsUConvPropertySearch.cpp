/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsUConvPropertySearch.h"
#include "nsCRT.h"
#include "nsString.h"
#include "mozilla/BinarySearch.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace {

struct PropertyComparator {
  const nsCString& mKey;
  explicit PropertyComparator(const nsCString& aKey) : mKey(aKey) {}
  int operator()(const nsUConvProp& aProperty) const {
    return Compare(mKey, nsDependentCString(aProperty.mKey));
  }
};

}  // namespace

// static
nsresult nsUConvPropertySearch::SearchPropertyValue(
    const nsUConvProp aProperties[], int32_t aNumberOfProperties,
    const nsACString& aKey, nsACString& aValue) {
  using mozilla::BinarySearchIf;

  const nsCString& flat = PromiseFlatCString(aKey);
  size_t index;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ups_count_nonneg(aNumberOfProperties) != 0u &&
      fb_xpcom_ups_search_found(
          BinarySearchIf(aProperties, static_cast<size_t>(fb_xpcom_ups_zero_start()),
                         aNumberOfProperties, PropertyComparator(flat),
                         &index)
              ? 1u
              : 0u) != 0u) {
    nsDependentCString val(aProperties[index].mValue,
                           aProperties[index].mValueLength);
    aValue.Assign(val);
    return static_cast<nsresult>(fb_xpcom_ups_search_ok());
  }
#else
  if (BinarySearchIf(aProperties, 0, aNumberOfProperties,
                     PropertyComparator(flat), &index)) {
    nsDependentCString val(aProperties[index].mValue,
                           aProperties[index].mValueLength);
    aValue.Assign(val);
    return NS_OK;
  }
#endif

  aValue.Truncate();
  return NS_ERROR_FAILURE;
}
