/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsILineIterator.h"

#include "nsIFrame.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

void LineFrameFinder::Scan(nsIFrame* aFrame) {
  if (mDone) {
    return;
  }

  if (!mFirstFrame) {
    mFirstFrame = aFrame;
  }

  const LogicalRect rect = aFrame->GetLogicalRect(mWM, mContainerSize);
  if (rect.ISize(mWM) == 0) {
    return;
  }
  // If pos.I() is inside this frame - this is it
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_lff_contains(rect.IStart(mWM), rect.IEnd(mWM), mPos.I(mWM)) != 0) {
#else
  if (rect.IStart(mWM) <= mPos.I(mWM) && rect.IEnd(mWM) > mPos.I(mWM)) {
#endif
    mClosestFromStart = mClosestFromEnd = aFrame;
    mDone = true;
    return;
  }
  if (rect.IStart(mWM) < mPos.I(mWM)) {
    if (!mClosestFromStart ||
        rect.IEnd(mWM) >
            mClosestFromStart->GetLogicalRect(mWM, mContainerSize).IEnd(mWM)) {
      mClosestFromStart = aFrame;
    }
  } else {
    if (!mClosestFromEnd ||
        rect.IStart(mWM) <
            mClosestFromEnd->GetLogicalRect(mWM, mContainerSize).IStart(mWM)) {
      mClosestFromEnd = aFrame;
    }
  }
}

void LineFrameFinder::Finish(nsIFrame** aFrameFound,
                             bool* aPosIsBeforeFirstFrame,
                             bool* aPosIsAfterLastFrame) {
  if (!mClosestFromStart && !mClosestFromEnd) {
    // All frames were zero-width. Just take the first one.
    mClosestFromStart = mClosestFromEnd = mFirstFrame;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  int32_t edgeFlags = fb_gfx_lff_edge_flags(
      mIsReversed ? 1 : 0, mClosestFromStart ? 1 : 0, mClosestFromEnd ? 1 : 0);
  *aPosIsBeforeFirstFrame = (edgeFlags & 1) != 0;
  *aPosIsAfterLastFrame = (edgeFlags & 2) != 0;
  int32_t pick = fb_gfx_lff_pick_null(
      mClosestFromStart == mClosestFromEnd ? 1 : 0, mClosestFromStart ? 1 : 0,
      mClosestFromEnd ? 1 : 0);
  if (pick == 0 || pick == 2) {
    *aFrameFound = mClosestFromStart;
  } else if (pick == 1) {
    *aFrameFound = mClosestFromEnd;
  } else {  // we're between two frames
    int32_t side = fb_gfx_lff_pick_between(
        mPos.I(mWM),
        mClosestFromStart->GetLogicalRect(mWM, mContainerSize).IEnd(mWM),
        mClosestFromEnd->GetLogicalRect(mWM, mContainerSize).IStart(mWM));
    *aFrameFound = (side == 0) ? mClosestFromStart : mClosestFromEnd;
  }
#else
  *aPosIsBeforeFirstFrame = mIsReversed ? !mClosestFromEnd : !mClosestFromStart;
  *aPosIsAfterLastFrame = mIsReversed ? !mClosestFromStart : !mClosestFromEnd;
  if (mClosestFromStart == mClosestFromEnd) {
    *aFrameFound = mClosestFromStart;
  } else if (!mClosestFromStart) {
    *aFrameFound = mClosestFromEnd;
  } else if (!mClosestFromEnd) {
    *aFrameFound = mClosestFromStart;
  } else {  // we're between two frames
    nscoord delta =
        mClosestFromEnd->GetLogicalRect(mWM, mContainerSize).IStart(mWM) -
        mClosestFromStart->GetLogicalRect(mWM, mContainerSize).IEnd(mWM);
    if (mPos.I(mWM) <
        mClosestFromStart->GetLogicalRect(mWM, mContainerSize).IEnd(mWM) +
            delta / 2) {
      *aFrameFound = mClosestFromStart;
    } else {
      *aFrameFound = mClosestFromEnd;
    }
  }
#endif
}

}  // namespace mozilla
