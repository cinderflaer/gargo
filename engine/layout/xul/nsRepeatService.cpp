/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

//
// Eric Vaughan
// Netscape Communications
//
// See documentation in associated header file
//

#include "nsRepeatService.h"

#include "mozilla/StaticPtr.h"
#include "mozilla/dom/Document.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

static StaticAutoPtr<nsRepeatService> gRepeatService;

nsRepeatService::nsRepeatService()
    : mCallback(nullptr), mCallbackData(nullptr) {}

nsRepeatService::~nsRepeatService() {
  NS_ASSERTION(!mCallback && !mCallbackData,
               "Callback was not removed before shutdown");
}

/* static */
nsRepeatService* nsRepeatService::GetInstance() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rpts_need_instance(gRepeatService ? 1 : 0)) {
#else
  if (!gRepeatService) {
#endif
    gRepeatService = new nsRepeatService();
  }
  return gRepeatService;
}

/*static*/
void nsRepeatService::Shutdown() { gRepeatService = nullptr; }

void nsRepeatService::Start(Callback aCallback, void* aCallbackData,
                            dom::Document* aDocument,
                            const nsACString& aCallbackName,
                            uint32_t aInitialDelay) {
  MOZ_ASSERT(aCallback != nullptr, "null ptr");

  mCallback = aCallback;
  mCallbackData = aCallbackData;
  mCallbackName = aCallbackName;

  mRepeatTimer = NS_NewTimer(GetMainThreadSerialEventTarget());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rpts_has_timer(mRepeatTimer ? 1 : 0)) {
#else
  if (mRepeatTimer) {
#endif
    InitTimerCallback(aInitialDelay);
  }
}

void nsRepeatService::Stop(Callback aCallback, void* aCallbackData) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rpts_callback_mismatch(mCallback == aCallback ? 1 : 0,
                                    mCallbackData == aCallbackData ? 1 : 0)) {
    return;
  }

  // printf("Stopping repeat timer\n");
  if (fb_gfx_rpts_has_timer(mRepeatTimer ? 1 : 0)) {
    mRepeatTimer->Cancel();
    mRepeatTimer = nullptr;
  }
#else
  if (mCallback != aCallback || mCallbackData != aCallbackData) {
    return;
  }

  // printf("Stopping repeat timer\n");
  if (mRepeatTimer) {
    mRepeatTimer->Cancel();
    mRepeatTimer = nullptr;
  }
#endif
  mCallback = nullptr;
  mCallbackData = nullptr;
}

void nsRepeatService::InitTimerCallback(uint32_t aInitialDelay) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_rpts_has_timer(mRepeatTimer ? 1 : 0)) {
#else
  if (!mRepeatTimer) {
#endif
    return;
  }

  mRepeatTimer->InitWithNamedFuncCallback(
      [](nsITimer* aTimer, void* aClosure) {
        // Use gRepeatService instead of nsRepeatService::GetInstance() (because
        // we don't want nsRepeatService::GetInstance() to re-create a new
        // instance for us, if we happen to get invoked after
        // nsRepeatService::Shutdown() has nulled out gRepeatService).
        nsRepeatService* rs = gRepeatService;
#ifdef MOZ_FIREBLOOD_GECKO
        if (!fb_gfx_rpts_has_service(rs ? 1 : 0)) {
          return;
        }

        if (fb_gfx_rpts_has_callback(rs->mCallback ? 1 : 0)) {
          rs->mCallback(rs->mCallbackData);
        }
#else
        if (!rs) {
          return;
        }

        if (rs->mCallback) {
          rs->mCallback(rs->mCallbackData);
        }
#endif

        rs->InitTimerCallback(REPEAT_DELAY);
      },
      nullptr, aInitialDelay, nsITimer::TYPE_ONE_SHOT, mCallbackName);
}
