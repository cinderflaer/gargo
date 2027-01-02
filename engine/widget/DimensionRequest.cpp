/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "DimensionRequest.h"

#include "mozilla/Try.h"
#include "nsIBaseWindow.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla {

nsresult DimensionRequest::SupplementFrom(nsIBaseWindow* aSource) {
  NS_ENSURE_ARG_POINTER(aSource);
  int32_t x = 0, y = 0, width = 0, height = 0;

#ifdef MOZ_FIREBLOOD_GECKO
  bool needsPosition =
      fb_widget_dimreq_needs_axis(mX.isSome() ? 1 : 0, mY.isSome() ? 1 : 0) !=
      0;
  bool needsSize = fb_widget_dimreq_needs_axis(mWidth.isSome() ? 1 : 0,
                                               mHeight.isSome() ? 1 : 0) != 0;

  if (!fb_widget_dimreq_should_supplement(needsPosition ? 1 : 0,
                                          needsSize ? 1 : 0)) {
    return NS_OK;
  }
#else
  bool needsPosition = mX.isSome() != mY.isSome();
  bool needsSize = mWidth.isSome() != mHeight.isSome();

  if (!needsPosition && !needsSize) {
    return NS_OK;
  }
#endif

  MOZ_TRY(aSource->GetPositionAndSize(
      needsPosition ? &x : nullptr, needsPosition ? &y : nullptr,
      needsSize ? &width : nullptr, needsSize ? &height : nullptr));

  if (needsPosition) {
    if (mX.isNothing()) {
      mX.emplace(x);
    }
    if (mY.isNothing()) {
      mY.emplace(y);
    }
  }
  if (needsSize) {
    if (mWidth.isNothing()) {
      mWidth.emplace(width);
    }
    if (mHeight.isNothing()) {
      mHeight.emplace(height);
    }
  }

  MOZ_ASSERT(mX.isSome() == mY.isSome());
  MOZ_ASSERT(mWidth.isSome() == mHeight.isSome());
  return NS_OK;
}

nsresult DimensionRequest::ApplyOuterTo(nsIBaseWindow* aTarget) {
  NS_ENSURE_ARG_POINTER(aTarget);
  MOZ_ASSERT(mX.isSome() == mY.isSome(),
             "Missing dimensions should have been completed.");
  MOZ_ASSERT(mWidth.isSome() == mHeight.isSome(),
             "Missing dimensions should have been completed.");

  bool havePosition = mX.isSome() && mY.isSome();
  bool haveSize = mWidth.isSome() && mHeight.isSome();

#ifdef MOZ_FIREBLOOD_GECKO
  switch (fb_widget_dimreq_apply_mode(havePosition ? 1 : 0,
                                      haveSize ? 1 : 0)) {
    case 0:
      return NS_OK;
    case 3:
      return aTarget->SetPositionAndSize(*mX, *mY, *mWidth, *mHeight, true);
    case 2:
      return aTarget->SetPosition(*mX, *mY);
    case 1:
      return aTarget->SetSize(*mWidth, *mHeight, true);
    default:
      break;
  }
#else
  if (!havePosition && !haveSize) {
    return NS_OK;
  }

  if (havePosition && haveSize) {
    return aTarget->SetPositionAndSize(*mX, *mY, *mWidth, *mHeight, true);
  }

  if (havePosition) {
    return aTarget->SetPosition(*mX, *mY);
  }

  if (haveSize) {
    return aTarget->SetSize(*mWidth, *mHeight, true);
  }
#endif

  MOZ_ASSERT_UNREACHABLE();
  return NS_ERROR_UNEXPECTED;
}

}  // namespace mozilla
