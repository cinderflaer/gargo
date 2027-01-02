/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsRefreshTimer.h"

#include "nsIURI.h"
#include "nsIPrincipal.h"

#include "nsDocShell.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ADDREF(nsRefreshTimer)
NS_IMPL_RELEASE(nsRefreshTimer)

NS_INTERFACE_MAP_BEGIN(nsRefreshTimer)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsITimerCallback)
  NS_INTERFACE_MAP_ENTRY(nsITimerCallback)
  NS_INTERFACE_MAP_ENTRY(nsINamed)
NS_INTERFACE_MAP_END

nsRefreshTimer::nsRefreshTimer(nsDocShell* aDocShell, nsIURI* aURI,
                               nsIPrincipal* aPrincipal, int32_t aDelay)
    : mDocShell(aDocShell),
      mURI(aURI),
      mPrincipal(aPrincipal),
#ifdef MOZ_FIREBLOOD_GECKO
      mDelay(fb_media_rtmr_clamp_delay(aDelay)) {}
#else
      mDelay(aDelay) {}
#endif

nsRefreshTimer::~nsRefreshTimer() = default;

MOZ_CAN_RUN_SCRIPT_BOUNDARY NS_IMETHODIMP
nsRefreshTimer::Notify(nsITimer* aTimer) {
#ifdef MOZ_FIREBLOOD_GECKO
  const bool hasShell =
      fb_media_rtmr_has_docshell(mDocShell != nullptr ? 1 : 0) != 0;
  NS_ASSERTION(hasShell, "DocShell is somehow null");
  const bool hasTimer = fb_media_rtmr_has_timer(aTimer != nullptr ? 1 : 0) != 0;
  if (fb_media_rtmr_can_refresh(hasShell ? 1 : 0, hasTimer ? 1 : 0) != 0) {
#else
  NS_ASSERTION(mDocShell, "DocShell is somehow null");

  if (mDocShell && aTimer) {
#endif
    // Get the delay count to determine load type
    uint32_t delay = 0;
    aTimer->GetDelay(&delay);
    mDocShell->ForceRefreshURIFromTimer(mURI, mPrincipal, delay, aTimer);
  }
  return NS_OK;
}

NS_IMETHODIMP
nsRefreshTimer::GetName(nsACString& aName) {
  aName.AssignLiteral("nsRefreshTimer");
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_rtmr_has_name_len(static_cast<uint64_t>(aName.Length())) != 0);
#endif
  return NS_OK;
}
