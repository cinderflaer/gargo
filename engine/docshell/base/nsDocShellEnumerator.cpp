/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsDocShellEnumerator.h"

#include "nsDocShell.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

nsDocShellEnumerator::nsDocShellEnumerator(
    nsDocShellEnumerator::EnumerationDirection aDirection,
    int32_t aDocShellType, nsDocShell& aRootItem)
    : mRootItem(&aRootItem),
      mDocShellType(aDocShellType),
      mDirection(aDirection) {}

nsresult nsDocShellEnumerator::BuildDocShellArray(
    nsTArray<RefPtr<nsIDocShell>>& aItemArray) {
  MOZ_ASSERT(mRootItem);

  aItemArray.Clear();

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_dse_is_forward(
          static_cast<int32_t>(mDirection),
          static_cast<int32_t>(EnumerationDirection::Forwards)) != 0) {
#else
  if (mDirection == EnumerationDirection::Forwards) {
#endif
    return BuildArrayRecursiveForwards(mRootItem, aItemArray);
  }
  MOZ_ASSERT(mDirection == EnumerationDirection::Backwards);
  return BuildArrayRecursiveBackwards(mRootItem, aItemArray);
}

nsresult nsDocShellEnumerator::BuildArrayRecursiveForwards(
    nsDocShell* aItem, nsTArray<RefPtr<nsIDocShell>>& aItemArray) {
  nsresult rv;

  // add this item to the array
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_dse_type_match(mDocShellType, nsIDocShellTreeItem::typeAll,
                              aItem->ItemType()) != 0) {
    if (fb_media_dse_append_failed(aItemArray.AppendElement(aItem, fallible) ? 1
                                                                             : 0) !=
        0) {
      return NS_ERROR_OUT_OF_MEMORY;
    }
  }

  int32_t numChildren = aItem->ChildCount();

  for (int32_t i = 0; fb_media_dse_has_child_idx(i, numChildren) != 0; ++i) {
#else
  if (mDocShellType == nsIDocShellTreeItem::typeAll ||
      aItem->ItemType() == mDocShellType) {
    if (!aItemArray.AppendElement(aItem, fallible)) {
      return NS_ERROR_OUT_OF_MEMORY;
    }
  }

  int32_t numChildren = aItem->ChildCount();

  for (int32_t i = 0; i < numChildren; ++i) {
#endif
    RefPtr<nsDocShell> curChild = aItem->GetInProcessChildAt(i);
    MOZ_ASSERT(curChild);

    rv = BuildArrayRecursiveForwards(curChild, aItemArray);
    if (NS_FAILED(rv)) {
      return rv;
    }
  }

  return NS_OK;
}

nsresult nsDocShellEnumerator::BuildArrayRecursiveBackwards(
    nsDocShell* aItem, nsTArray<RefPtr<nsIDocShell>>& aItemArray) {
  nsresult rv;

  uint32_t numChildren = aItem->ChildCount();

#ifdef MOZ_FIREBLOOD_GECKO
  for (int32_t i = fb_media_dse_back_start(numChildren);
       fb_media_dse_back_ok(i) != 0; --i) {
#else
  for (int32_t i = numChildren - 1; i >= 0; --i) {
#endif
    RefPtr<nsDocShell> curChild = aItem->GetInProcessChildAt(i);
    MOZ_ASSERT(curChild);

    rv = BuildArrayRecursiveBackwards(curChild, aItemArray);
    if (NS_FAILED(rv)) {
      return rv;
    }
  }

  // add this item to the array
  if (mDocShellType == nsIDocShellTreeItem::typeAll ||
      aItem->ItemType() == mDocShellType) {
    if (!aItemArray.AppendElement(aItem, fallible)) {
      return NS_ERROR_OUT_OF_MEMORY;
    }
  }

  return NS_OK;
}
