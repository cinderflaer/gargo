/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "DragTracker.h"

#include "InputData.h"
#include "mozilla/Logging.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

static mozilla::LazyLogModule sApzDrgLog("apz.drag");
#define DRAG_LOG(...) MOZ_LOG(sApzDrgLog, LogLevel::Debug, (__VA_ARGS__))

namespace mozilla {
namespace layers {

DragTracker::DragTracker() : mInDrag(false) {}

/*static*/
bool DragTracker::StartsDrag(const MouseInput& aInput) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_drag_starts(aInput.IsLeftButton() ? 1 : 0,
                            aInput.mType == MouseInput::MOUSE_DOWN ? 1 : 0) !=
         0;
#endif
  return aInput.IsLeftButton() && aInput.mType == MouseInput::MOUSE_DOWN;
}

/*static*/
bool DragTracker::EndsDrag(const MouseInput& aInput) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_drag_ends(
             aInput.IsLeftButton() ? 1 : 0,
             aInput.mType == MouseInput::MOUSE_UP ? 1 : 0,
             aInput.mType == MouseInput::MOUSE_DRAG_END ? 1 : 0) != 0;
#endif
  // On Windows, we don't receive a MOUSE_UP at the end of a drag if an
  // actual drag session took place. As a backup, we detect the end of the
  // drag using the MOUSE_DRAG_END event, which normally is routed directly
  // to content, but we're specially routing to APZ for this purpose. Bug
  // 1265105 tracks a solution to this at the Windows widget layer; once
  // that is implemented, this workaround can be removed.
  return (aInput.IsLeftButton() && aInput.mType == MouseInput::MOUSE_UP) ||
         aInput.mType == MouseInput::MOUSE_DRAG_END;
}

void DragTracker::Update(const MouseInput& aInput) {
  if (StartsDrag(aInput)) {
    DRAG_LOG("Starting drag\n");
    mInDrag = true;
  } else if (EndsDrag(aInput)) {
    DRAG_LOG("Ending drag\n");
    mInDrag = false;
    mOnScrollbar = Nothing();
  }
}

bool DragTracker::InDrag() const { return mInDrag; }

bool DragTracker::IsOnScrollbar(bool aOnScrollbar) {
  if (!mOnScrollbar) {
    DRAG_LOG("Setting hitscrollbar %d\n", aOnScrollbar);
    mOnScrollbar = Some(aOnScrollbar);
  }
  return mOnScrollbar.value();
}

}  // namespace layers
}  // namespace mozilla
