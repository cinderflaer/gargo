/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "MemoryPressureObserver.h"

#include "mozilla/Services.h"
#include "nsCOMPtr.h"
#include "nsDependentString.h"
#include "nsIObserverService.h"
#include "nsLiteralString.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace layers {

MemoryPressureObserver::MemoryPressureObserver(
    MemoryPressureListener* aListener)
    : mListener(aListener) {}

MemoryPressureObserver::~MemoryPressureObserver() {
  // If this assertion is hit we probably forgot to unregister the observer.
  MOZ_ASSERT(!mListener);
}

already_AddRefed<MemoryPressureObserver> MemoryPressureObserver::Create(
    MemoryPressureListener* aListener) {
  nsCOMPtr<nsIObserverService> service = services::GetObserverService();

#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_mpo_has_service(service ? 1 : 0)) {
#else
  if (!service) {
#endif
    return nullptr;
  }

  RefPtr<MemoryPressureObserver> observer =
      new MemoryPressureObserver(aListener);

  bool useWeakRef = false;
  service->AddObserver(observer, "memory-pressure", useWeakRef);

  return observer.forget();
}

void MemoryPressureObserver::Unregister() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_mpo_should_abort_unregister(mListener ? 1 : 0)) {
    return;
  }

  nsCOMPtr<nsIObserverService> service = services::GetObserverService();
  if (fb_gfx_mpo_has_service(service ? 1 : 0)) {
    service->RemoveObserver(this, "memory-pressure");
  }
#else
  if (!mListener) {
    return;
  }

  nsCOMPtr<nsIObserverService> service = services::GetObserverService();
  if (service) {
    service->RemoveObserver(this, "memory-pressure");
  }
#endif

  mListener = nullptr;
}

NS_IMETHODIMP
MemoryPressureObserver::Observe(nsISupports* aSubject, const char* aTopic,
                                const char16_t* aData) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_mpo_should_observe(
          fb_gfx_mpo_has_listener(mListener ? 1 : 0),
          mListener ? strcmp(aTopic, "memory-pressure") : 1)) {
    auto reason_string = nsDependentString(aData);
    MemoryPressureReason reason = static_cast<MemoryPressureReason>(
        fb_gfx_mpo_select_reason(
            StringBeginsWith(reason_string, u"low-memory-ongoing"_ns) ? 1 : 0,
            StringBeginsWith(reason_string, u"heap-minimize"_ns) ? 1 : 0,
            static_cast<int32_t>(MemoryPressureReason::LOW_MEMORY_ONGOING),
            static_cast<int32_t>(MemoryPressureReason::HEAP_MINIMIZE),
            static_cast<int32_t>(MemoryPressureReason::LOW_MEMORY)));
    mListener->OnMemoryPressure(reason);
  }
#else
  if (mListener && strcmp(aTopic, "memory-pressure") == 0) {
    MemoryPressureReason reason = MemoryPressureReason::LOW_MEMORY;
    auto reason_string = nsDependentString(aData);
    if (StringBeginsWith(reason_string, u"low-memory-ongoing"_ns)) {
      reason = MemoryPressureReason::LOW_MEMORY_ONGOING;
    } else if (StringBeginsWith(reason_string, u"heap-minimize"_ns)) {
      reason = MemoryPressureReason::HEAP_MINIMIZE;
    }
    mListener->OnMemoryPressure(reason);
  }
#endif

  return NS_OK;
}

NS_IMPL_ISUPPORTS(MemoryPressureObserver, nsIObserver)

}  // namespace layers
}  // namespace mozilla
