/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "AntiTrackingLog.h"
#include "ContentBlockingUserInteraction.h"
#include "AntiTrackingUtils.h"

#include "mozilla/BounceTrackingProtection.h"
#include "mozilla/dom/ContentChild.h"
#include "mozilla/PermissionManager.h"
#include "nsIPrincipal.h"
#include "nsXULAppAPI.h"
#include "prtime.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

/* static */
void ContentBlockingUserInteraction::Observe(nsIPrincipal* aPrincipal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbui_bad_principal(
          aPrincipal ? 1 : 0,
          (aPrincipal && aPrincipal->IsSystemPrincipal()) ? 1 : 0) != 0) {
#else
  if (!aPrincipal || aPrincipal->IsSystemPrincipal()) {
#endif
    // The content process may have sent us garbage data.
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cbui_is_parent(XRE_IsParentProcess() ? 1 : 0) != 0) {
#else
  if (XRE_IsParentProcess()) {
#endif
    LOG_PRIN(("Saving the userInteraction for %s", _spec), aPrincipal);

    RefPtr<PermissionManager> permManager = PermissionManager::GetInstance();
#ifdef MOZ_FIREBLOOD_GECKO
    if (NS_WARN_IF(fb_media_cbui_no_perm_mgr(permManager ? 1 : 0) != 0)) {
#else
    if (NS_WARN_IF(!permManager)) {
#endif
      LOG(("Permission manager is null, bailing out early"));
      return;
    }

    // Remember that this pref is stored in seconds!
    uint32_t expirationType = nsIPermissionManager::EXPIRE_TIME;
#ifdef MOZ_FIREBLOOD_GECKO
    uint32_t expirationTime =
        fb_media_cbui_exp_ms(StaticPrefs::privacy_userInteraction_expiration());
    int64_t when =
        fb_media_cbui_when_ms(PR_Now() / PR_USEC_PER_MSEC, expirationTime);

    uint32_t privateBrowsingId = 0;
    nsresult rv = aPrincipal->GetPrivateBrowsingId(&privateBrowsingId);
    if (fb_media_cbui_is_private(NS_SUCCEEDED(rv) ? 1 : 0, privateBrowsingId) !=
        0) {
#else
    uint32_t expirationTime =
        StaticPrefs::privacy_userInteraction_expiration() * 1000;
    int64_t when = (PR_Now() / PR_USEC_PER_MSEC) + expirationTime;

    uint32_t privateBrowsingId = 0;
    nsresult rv = aPrincipal->GetPrivateBrowsingId(&privateBrowsingId);
    if (!NS_WARN_IF(NS_FAILED(rv)) && privateBrowsingId > 0) {
#endif
      // If we are coming from a private window, make sure to store a
      // session-only permission which won't get persisted to disk.
      expirationType = nsIPermissionManager::EXPIRE_SESSION;
      when = 0;
    }

    rv = permManager->AddFromPrincipal(aPrincipal, USER_INTERACTION_PERM,
                                       nsIPermissionManager::ALLOW_ACTION,
                                       expirationType, when);
    (void)NS_WARN_IF(NS_FAILED(rv));

    if (StaticPrefs::privacy_antitracking_testing()) {
      nsCOMPtr<nsIObserverService> obs = services::GetObserverService();
      obs->NotifyObservers(
          nullptr, "antitracking-test-user-interaction-perm-added", nullptr);
    }
    return;
  }

  dom::ContentChild* cc = dom::ContentChild::GetSingleton();
  MOZ_ASSERT(cc);

  LOG_PRIN(("Asking the parent process to save the user-interaction for us: %s",
            _spec),
           aPrincipal);
  cc->SendStoreUserInteractionAsPermission(WrapNotNull(aPrincipal));
}

/* static */
bool ContentBlockingUserInteraction::Exists(nsIPrincipal* aPrincipal) {
  RefPtr<PermissionManager> permManager = PermissionManager::GetInstance();
  if (NS_WARN_IF(!permManager)) {
    return false;
  }

  uint32_t result = 0;
  nsresult rv = permManager->TestPermissionWithoutDefaultsFromPrincipal(
      aPrincipal, USER_INTERACTION_PERM, &result);
  if (NS_WARN_IF(NS_FAILED(rv))) {
    return false;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_cbui_is_allowed(result, nsIPermissionManager::ALLOW_ACTION) !=
         0;
#else
  return result == nsIPermissionManager::ALLOW_ACTION;
#endif
}

}  // namespace mozilla
