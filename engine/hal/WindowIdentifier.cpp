/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "WindowIdentifier.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "mozilla/dom/ContentChild.h"
#include "nsPIDOMWindow.h"

namespace mozilla {
namespace hal {

WindowIdentifier::WindowIdentifier()
    : mWindow(nullptr)
#ifdef DEBUG
      ,
      mIsEmpty(true)
#endif
{
}

WindowIdentifier::WindowIdentifier(nsPIDOMWindowInner* window)
    : mWindow(window) {
  mID.AppendElement(GetWindowID());
}

WindowIdentifier::WindowIdentifier(nsTArray<uint64_t>&& id,
                                   nsPIDOMWindowInner* window)
    : mID(std::move(id)), mWindow(window) {
  mID.AppendElement(GetWindowID());
}

const nsTArray<uint64_t>& WindowIdentifier::AsArray() const {
  MOZ_ASSERT(!mIsEmpty);
  return mID;
}

bool WindowIdentifier::HasTraveledThroughIPC() const {
  MOZ_ASSERT(!mIsEmpty);
  return mID.Length() >= 2;
}

void WindowIdentifier::AppendProcessID() {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_mod_winid_nonempty(mIsEmpty ? 1 : 0) != 0);
  mID.AppendElement(dom::ContentChild::GetSingleton()->GetID());
}

uint64_t WindowIdentifier::GetWindowID() const {
  MOZ_ASSERT(fb_mod_winid_nonempty(mIsEmpty ? 1 : 0) != 0);
  return fb_mod_winid_pick_id(mWindow ? 1 : 0,
                              mWindow ? mWindow->WindowID() : 0);
}

nsPIDOMWindowInner* WindowIdentifier::GetWindow() const {
  MOZ_ASSERT(fb_mod_winid_nonempty(mIsEmpty ? 1 : 0) != 0);
#else
  MOZ_ASSERT(!mIsEmpty);
  mID.AppendElement(dom::ContentChild::GetSingleton()->GetID());
}

uint64_t WindowIdentifier::GetWindowID() const {
  MOZ_ASSERT(!mIsEmpty);
  return mWindow ? mWindow->WindowID() : UINT64_MAX;
}

nsPIDOMWindowInner* WindowIdentifier::GetWindow() const {
  MOZ_ASSERT(!mIsEmpty);
#endif
  return mWindow;
}

}  // namespace hal
}  // namespace mozilla
