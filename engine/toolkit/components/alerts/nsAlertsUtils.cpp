/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsAlertsUtils.h"

#include "mozIDOMWindow.h"
#include "nsCOMPtr.h"
#include "nsContentUtils.h"
#include "nsIURI.h"
#include "nsIWindowMediator.h"
#include "nsServiceManagerUtils.h"
#include "nsString.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

/* static */
bool nsAlertsUtils::IsActionablePrincipal(nsIPrincipal* aPrincipal) {
#ifdef MOZ_FIREBLOOD_GECKO
  const bool hasPrin = aPrincipal != nullptr;
  const bool isSysOrExp =
      hasPrin ? nsContentUtils::IsSystemOrExpandedPrincipal(aPrincipal)
              : false;
  const bool isNull = hasPrin ? aPrincipal->GetIsNullPrincipal() : false;
  return fb_media_alru_is_actionable(hasPrin ? 1 : 0, isSysOrExp ? 1 : 0,
                                     isNull ? 1 : 0) != 0;
#else
  return aPrincipal &&
         !nsContentUtils::IsSystemOrExpandedPrincipal(aPrincipal) &&
         !aPrincipal->GetIsNullPrincipal();
#endif
}

/* static */
void nsAlertsUtils::GetSourceHostPort(nsIPrincipal* aPrincipal,
                                      nsAString& aHostPort) {
  aHostPort.Truncate();
  if (!IsActionablePrincipal(aPrincipal)) {
    return;
  }
  nsAutoCString hostPort;
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_media_alru_rv_failed(
                     NS_FAILED(aPrincipal->GetHostPort(hostPort)) ? 1 : 0) !=
                 0)) {
    return;
  }
#else
  if (NS_WARN_IF(NS_FAILED(aPrincipal->GetHostPort(hostPort)))) {
    return;
  }
#endif
  CopyUTF8toUTF16(hostPort, aHostPort);
}

/* static */
nsresult nsAlertsUtils::GetOrigin(nsIPrincipal* aPrincipal,
                                  nsACString& aOrigin) {
  aOrigin.SetIsVoid(true);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_alru_can_get_origin(IsActionablePrincipal(aPrincipal) ? 1 : 0) ==
      0) {
    return NS_OK;
  }
#else
  if (!IsActionablePrincipal(aPrincipal)) {
    return NS_OK;
  }
#endif
  return aPrincipal->GetOrigin(aOrigin);
}

/* static */
bool nsAlertsUtils::HasOpenBrowserWindows() {
  nsCOMPtr<nsIWindowMediator> winMediator =
      do_GetService(NS_WINDOWMEDIATOR_CONTRACTID);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_alru_has_mediator(winMediator != nullptr ? 1 : 0) == 0) {
    return false;
  }
#else
  if (!winMediator) {
    return false;
  }
#endif
  nsCOMPtr<mozIDOMWindowProxy> browserWindow;
#ifdef MOZ_FIREBLOOD_GECKO
  const bool rvOk = NS_SUCCEEDED(
      winMediator->GetMostRecentBrowserWindow(getter_AddRefs(browserWindow)));
  return fb_media_alru_has_browser_win(rvOk ? 1 : 0,
                                       browserWindow != nullptr ? 1 : 0) != 0;
#else
  return NS_SUCCEEDED(winMediator->GetMostRecentBrowserWindow(
             getter_AddRefs(browserWindow))) &&
         browserWindow;
#endif
}
