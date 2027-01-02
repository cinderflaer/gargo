/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/DebuggerOnGCRunnable.h"

#include <utility>

#include "js/Debug.h"
#include "mozilla/CycleCollectedJSContext.h"
#include "mozilla/SchedulerGroup.h"
#include "mozilla/dom/ScriptSettings.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

/* static */
nsresult DebuggerOnGCRunnable::Enqueue(JSContext* aCx,
                                       const JS::GCDescription& aDesc) {
  auto gcEvent = aDesc.toGCEvent(aCx);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dgc_has_event(gcEvent ? 1u : 0u) == 0u) {
#else
  if (!gcEvent) {
#endif
    return NS_ERROR_OUT_OF_MEMORY;
  }

  RefPtr<DebuggerOnGCRunnable> runOnGC =
      new DebuggerOnGCRunnable(std::move(gcEvent));
  return NS_DispatchToCurrentThread(runOnGC);
}

NS_IMETHODIMP
DebuggerOnGCRunnable::Run() {
  dom::AutoJSAPI jsapi;
  jsapi.Init();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dgc_fire_ok(
          JS::dbg::FireOnGarbageCollectionHook(jsapi.cx(), std::move(mGCData))
              ? 1u
              : 0u) == 0u) {
    return NS_ERROR_OUT_OF_MEMORY;
  }
  return static_cast<nsresult>(fb_xpcom_dgc_run_ok());
#else
  if (!JS::dbg::FireOnGarbageCollectionHook(jsapi.cx(), std::move(mGCData))) {
    return NS_ERROR_OUT_OF_MEMORY;
  }
  return NS_OK;
#endif
}

nsresult DebuggerOnGCRunnable::Cancel() {
  mGCData = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_dgc_cancel_ok());
#else
  return NS_OK;
#endif
}

}  // namespace mozilla
