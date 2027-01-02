/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "TemporaryAccessGrantObserver.h"

#include "mozilla/AppShutdown.h"
#include "mozilla/ClearOnShutdown.h"
#include "mozilla/PermissionManager.h"
#include "mozilla/Services.h"
#include "nsIObserverService.h"
#include "nsTHashtable.h"
#include "nsXULAppAPI.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

StaticAutoPtr<TemporaryAccessGrantObserver::ObserversTable>
    TemporaryAccessGrantObserver::sObservers;

TemporaryAccessGrantObserver::TemporaryAccessGrantObserver(
    PermissionManager* aPM, nsIPrincipal* aPrincipal, const nsACString& aType)
    : mPM(aPM), mPrincipal(aPrincipal), mType(aType) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_tago_is_parent(XRE_IsParentProcess() ? 1 : 0) != 0,
             "Enforcing temporary access grant lifetimes can only be done in "
             "the parent process");
#else
  MOZ_ASSERT(XRE_IsParentProcess(),
             "Enforcing temporary access grant lifetimes can only be done in "
             "the parent process");
#endif
}

NS_IMPL_ISUPPORTS(TemporaryAccessGrantObserver, nsIObserver, nsINamed)

// static
void TemporaryAccessGrantObserver::Create(PermissionManager* aPM,
                                          nsIPrincipal* aPrincipal,
                                          const nsACString& aType) {
  MOZ_ASSERT(XRE_IsParentProcess());
  MOZ_ASSERT(NS_IsMainThread());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_tago_no_observers(sObservers ? 1 : 0) != 0) {
    // Prevent us from resurrection during shutdown. Note that ClearOnShutdown
    // would kill us right away in this case, but we want to return with no-op.
    if (fb_media_tago_is_shutdown(
            AppShutdown::IsInOrBeyond(ShutdownPhase::XPCOMWillShutdown) ? 1
                                                                        : 0) !=
        0) {
      return;
    }
#else
  if (!sObservers) {
    // Prevent us from resurrection during shutdown. Note that ClearOnShutdown
    // would kill us right away in this case, but we want to return with no-op.
    if (AppShutdown::IsInOrBeyond(ShutdownPhase::XPCOMWillShutdown)) {
      return;
    }
#endif
    sObservers = new ObserversTable();
    // PermissionManager shuts down in this phase, so we should avoid to keep
    // references to it for longer. Clearing will cancel all outstanding timers
    // and clear the table. This is safe as the timers have been created from
    // and target to the main thread (so we do not need an explicit Cancel).
    ClearOnShutdown(&sObservers, ShutdownPhase::XPCOMWillShutdown);
  }
  sObservers->LookupOrInsertWith(
      std::make_pair(nsCOMPtr<nsIPrincipal>(aPrincipal), nsCString(aType)),
      [&]() -> nsCOMPtr<nsITimer> {
        // Only create a new observer if we don't have a matching
        // entry in our hashtable.
        nsCOMPtr<nsITimer> timer;
        RefPtr<TemporaryAccessGrantObserver> observer =
            new TemporaryAccessGrantObserver(aPM, aPrincipal, aType);
#ifdef MOZ_FIREBLOOD_GECKO
        nsresult rv = NS_NewTimerWithObserver(getter_AddRefs(timer), observer,
                                              fb_media_tago_day_ms(),
                                              nsITimer::TYPE_ONE_SHOT);

        if (fb_media_tago_rv_ok(NS_SUCCEEDED(rv) ? 1 : 0) != 0) {
#else
        nsresult rv = NS_NewTimerWithObserver(getter_AddRefs(timer), observer,
                                              24 * 60 * 60 * 1000,  // 24 hours
                                              nsITimer::TYPE_ONE_SHOT);

        if (NS_SUCCEEDED(rv)) {
#endif
          observer->SetTimer(timer);
          return timer;
        }
        timer->Cancel();
        return nullptr;
      });
}

void TemporaryAccessGrantObserver::SetTimer(nsITimer* aTimer) {
  mTimer = aTimer;
}

NS_IMETHODIMP
TemporaryAccessGrantObserver::Observe(nsISupports* aSubject, const char* aTopic,
                                      const char16_t* aData) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_tago_is_timer_topic(strcmp(aTopic, NS_TIMER_CALLBACK_TOPIC)) !=
      0) {
#else
  if (strcmp(aTopic, NS_TIMER_CALLBACK_TOPIC) == 0) {
#endif
    (void)mPM->RemoveFromPrincipal(mPrincipal, mType);

    MOZ_ASSERT(sObservers);
    sObservers->Remove(std::make_pair(mPrincipal, mType));
  }

  return NS_OK;
}

NS_IMETHODIMP
TemporaryAccessGrantObserver::GetName(nsACString& aName) {
  aName.AssignLiteral("TemporaryAccessGrantObserver");
  return NS_OK;
}
