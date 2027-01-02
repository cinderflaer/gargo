/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ScrollSnapInfo.h"

#include "mozilla/StaticPrefs_layout.h"
#include "mozilla/WritingModes.h"
#include "mozilla/dom/Element.h"
#include "nsIContent.h"
#include "nsPoint.h"
#include "nsRect.h"
#include "nsStyleStruct.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

ScrollSnapInfo::ScrollSnapInfo()
    : mScrollSnapStrictnessX(StyleScrollSnapStrictness::None),
      mScrollSnapStrictnessY(StyleScrollSnapStrictness::None) {}

bool ScrollSnapInfo::HasScrollSnapping() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_snap_has_snapping(static_cast<int32_t>(mScrollSnapStrictnessX),
                                  static_cast<int32_t>(mScrollSnapStrictnessY),
                                  static_cast<int32_t>(
                                      StyleScrollSnapStrictness::None)) != 0;
#else
  return mScrollSnapStrictnessY != StyleScrollSnapStrictness::None ||
         mScrollSnapStrictnessX != StyleScrollSnapStrictness::None;
#endif
}

bool ScrollSnapInfo::HasSnapPositions() const {
  if (!HasScrollSnapping()) {
    return false;
  }

  for (const auto& target : mSnapTargets) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_gfx_snap_target_active(
            target.mSnapPoint.mX ? 1 : 0,
            static_cast<int32_t>(mScrollSnapStrictnessX),
            target.mSnapPoint.mY ? 1 : 0,
            static_cast<int32_t>(mScrollSnapStrictnessY),
            static_cast<int32_t>(StyleScrollSnapStrictness::None)) != 0) {
#else
    if ((target.mSnapPoint.mX &&
         mScrollSnapStrictnessX != StyleScrollSnapStrictness::None) ||
        (target.mSnapPoint.mY &&
         mScrollSnapStrictnessY != StyleScrollSnapStrictness::None)) {
#endif
      return true;
    }
  }
  return false;
}

void ScrollSnapInfo::InitializeScrollSnapStrictness(
    WritingMode aWritingMode, const nsStyleDisplay* aDisplay) {
  if (aDisplay->mScrollSnapType.strictness == StyleScrollSnapStrictness::None) {
    return;
  }

  mScrollSnapStrictnessX = StyleScrollSnapStrictness::None;
  mScrollSnapStrictnessY = StyleScrollSnapStrictness::None;

#ifdef MOZ_FIREBLOOD_GECKO
  int32_t axisIdx = -1;
  switch (aDisplay->mScrollSnapType.axis) {
    case StyleScrollSnapAxis::X:
      axisIdx = 0;
      break;
    case StyleScrollSnapAxis::Y:
      axisIdx = 1;
      break;
    case StyleScrollSnapAxis::Block:
      axisIdx = 2;
      break;
    case StyleScrollSnapAxis::Inline:
      axisIdx = 3;
      break;
    case StyleScrollSnapAxis::Both:
      axisIdx = 4;
      break;
  }
  const int32_t flags =
      fb_gfx_snap_axes_flags(axisIdx, aWritingMode.IsVertical() ? 1 : 0);
  if (flags & 1) {
    mScrollSnapStrictnessX = aDisplay->mScrollSnapType.strictness;
  }
  if (flags & 2) {
    mScrollSnapStrictnessY = aDisplay->mScrollSnapType.strictness;
  }
#else
  switch (aDisplay->mScrollSnapType.axis) {
    case StyleScrollSnapAxis::X:
      mScrollSnapStrictnessX = aDisplay->mScrollSnapType.strictness;
      break;
    case StyleScrollSnapAxis::Y:
      mScrollSnapStrictnessY = aDisplay->mScrollSnapType.strictness;
      break;
    case StyleScrollSnapAxis::Block:
      if (aWritingMode.IsVertical()) {
        mScrollSnapStrictnessX = aDisplay->mScrollSnapType.strictness;
      } else {
        mScrollSnapStrictnessY = aDisplay->mScrollSnapType.strictness;
      }
      break;
    case StyleScrollSnapAxis::Inline:
      if (aWritingMode.IsVertical()) {
        mScrollSnapStrictnessY = aDisplay->mScrollSnapType.strictness;
      } else {
        mScrollSnapStrictnessX = aDisplay->mScrollSnapType.strictness;
      }
      break;
    case StyleScrollSnapAxis::Both:
      mScrollSnapStrictnessX = aDisplay->mScrollSnapType.strictness;
      mScrollSnapStrictnessY = aDisplay->mScrollSnapType.strictness;
      break;
  }
#endif
}

void ScrollSnapInfo::ForEachValidTargetFor(
    const nsPoint& aDestination,
    const std::function<bool(const SnapTarget&)>& aFunc) const {
  for (const auto& target : mSnapTargets) {
    nsPoint snapPoint(
        mScrollSnapStrictnessX != StyleScrollSnapStrictness::None &&
                target.mSnapPoint.mX
            ? *target.mSnapPoint.mX
            : aDestination.x,
        mScrollSnapStrictnessY != StyleScrollSnapStrictness::None &&
                target.mSnapPoint.mY
            ? *target.mSnapPoint.mY
            : aDestination.y);
    nsRect snappedPort = nsRect(snapPoint, mSnapportSize);
    // Ignore snap points if snapping to the point would leave the snap area
    // outside of the snapport.
    // https://drafts.csswg.org/css-scroll-snap-1/#snap-scope
    //
    // NOTE: We don't use BaseRect::Intersects() here since the function returns
    // false in cases where the given rectangle is empty.
    if (!snappedPort.EdgeInclusiveIntersection(target.mSnapArea)) {
      continue;
    }

    if (!aFunc(target)) {
      break;
    }
  }
}

nscoord ScrollSnapRange::FindNearestSnapPoint(nscoord aDestination,
                                              nscoord aSnapportSize) const {
  const nscoord tolerance = StaticPrefs::layout_disable_pixel_alignment()
                                ? 0
                                : CSSPixel::ToAppUnits(CSSCoord(0.5f));
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_snap_nearest(aDestination, Start(), End(), aSnapportSize,
                             tolerance);
#else
  return std::clamp(aDestination, Start(),
                    std::max(Start(), End() - aSnapportSize + tolerance));
#endif
}

std::ostream& operator<<(std::ostream& aStream,
                         const ScrollSnapInfo::SnapTarget& aTarget) {
  nsAutoString string;
  const nsIContent* content = reinterpret_cast<nsIContent*>(aTarget.mTargetId);
  if (content->IsElement()) {
    content->AsElement()->Describe(string,
                                   dom::Element::DescriptionKind::IdOnly);
  } else {
    string.AppendPrintf("(not an element)");
  }
  return aStream << NS_LossyConvertUTF16toASCII(string).get();
}

std::ostream& operator<<(std::ostream& aStream,
                         const ScrollSnapInfo::SnapTarget* aTarget) {
  return aStream << *aTarget;
}

}  // namespace mozilla
