/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsRefreshObservers.h"

#include "mozilla/Likely.h"
#include "nsPresContext.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

ManagedPostRefreshObserver::ManagedPostRefreshObserver(nsPresContext* aPc,
                                                       Action&& aAction)
    : mPresContext(aPc), mAction(std::move(aAction)) {}

ManagedPostRefreshObserver::ManagedPostRefreshObserver(nsPresContext* aPc)
    : mPresContext(aPc) {
  MOZ_ASSERT(mPresContext, "Can't observe without a nsPresContext");
}

ManagedPostRefreshObserver::~ManagedPostRefreshObserver() = default;

void ManagedPostRefreshObserver::Cancel() {
  // Caller holds a strong reference, so no need to reference stuff from here.
  auto action = std::move(mAction);
  mAction = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rfob_has_action(action ? 1 : 0)) {
#else
  if (action) {
#endif
    action(true);
  }
  mPresContext = nullptr;
}

void ManagedPostRefreshObserver::DidRefresh() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (MOZ_UNLIKELY(fb_gfx_rfob_no_action(mAction ? 1 : 0))) {
    return;
  }

  RefPtr<ManagedPostRefreshObserver> thisObject = this;
  auto action = std::move(mAction);
  mAction = nullptr;
  Unregister unregister = action(false);
  if (fb_gfx_rfob_should_unregister(static_cast<int32_t>(unregister),
                                    static_cast<int32_t>(Unregister::Yes))) {
    RefPtr<nsPresContext> pc = std::move(mPresContext);
    if (fb_gfx_rfob_has_pc(pc ? 1 : 0)) {
      pc->UnregisterManagedPostRefreshObserver(this);
    }
  } else {
    mAction = std::move(action);
  }
#else
  if (MOZ_UNLIKELY(!mAction)) {
    return;
  }

  RefPtr<ManagedPostRefreshObserver> thisObject = this;
  auto action = std::move(mAction);
  mAction = nullptr;
  Unregister unregister = action(false);
  if (unregister == Unregister::Yes) {
    if (RefPtr<nsPresContext> pc = std::move(mPresContext)) {
      // We have to null-check mPresContext here because in theory, mAction
      // could've ended up in `Cancel` being called, which would clear
      // mPresContext. In that case, we're already unregistered so no need to
      // do anything.
      pc->UnregisterManagedPostRefreshObserver(this);
    }
  } else {
    mAction = std::move(action);
  }
#endif
}

}  // namespace mozilla
