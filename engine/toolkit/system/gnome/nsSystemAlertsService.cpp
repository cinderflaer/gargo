/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsComponentManagerUtils.h"
#include "nsSystemAlertsService.h"
#include "nsAlertsIconListener.h"
#include "mozilla/Components.h"
#include "mozilla/WidgetUtilsGtk.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#ifdef MOZ_ENABLE_DBUS
#  include "rust/src/PortalAlertsService.h"
#endif

NS_IMPL_COMPONENT_FACTORY(nsIAlertsService) {
#ifdef MOZ_ENABLE_DBUS
  if (mozilla::widget::ShouldUsePortal(
          mozilla::widget::PortalKind::Notification)) {
    nsCOMPtr<nsIAlertsService> service;
    if (NS_SUCCEEDED(new_portal_alerts_service(NS_GET_IID(nsIAlertsService),
                                               getter_AddRefs(service)))) {
      return service.forget();
    }
    return nullptr;
  }

  RefPtr service = mozilla::MakeRefPtr<nsSystemAlertsService>();
  if (NS_FAILED(service->Init())) {
    return nullptr;
  }
  return service.forget().downcast<nsIAlertsService>();
#else
  // The libnotify backend requires D-Bus as well.
  return nullptr;
#endif
}

NS_IMPL_ADDREF(nsSystemAlertsService)
NS_IMPL_RELEASE(nsSystemAlertsService)

NS_INTERFACE_MAP_BEGIN(nsSystemAlertsService)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIAlertsService)
  NS_INTERFACE_MAP_ENTRY(nsIAlertsService)
  NS_INTERFACE_MAP_ENTRY(nsIAlertsDoNotDisturb)
NS_INTERFACE_MAP_END

nsSystemAlertsService::nsSystemAlertsService() = default;

nsSystemAlertsService::~nsSystemAlertsService() = default;

nsresult nsSystemAlertsService::Init() { return NS_OK; }

NS_IMETHODIMP nsSystemAlertsService::ShowAlert(
    nsIAlertNotification* /*aAlert*/, nsIObserver* /*aAlertListener*/) {
  return NS_ERROR_NOT_IMPLEMENTED;  // Implemented in nsAlertsService
}

NS_IMETHODIMP nsSystemAlertsService::ShowAlertWithCallbacks(
    nsIAlertNotification* aAlert, nsIAlertCallbacks* aAlertCallbacks) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sals_has_alert(aAlert != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  NS_ENSURE_ARG(aAlert);
#endif

  nsAutoString alertName;
  nsresult rv = aAlert->GetName(alertName);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sals_rv_failed(NS_FAILED(rv) ? 1 : 0) != 0) {
    return rv;
  }
#else
  NS_ENSURE_SUCCESS(rv, rv);
#endif

  RefPtr<nsAlertsIconListener> alertListener =
      new nsAlertsIconListener(this, aAlert, alertName);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sals_has_listener(alertListener != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_OUT_OF_MEMORY;
  }

  if (fb_media_sals_is_suppressed(mSuppressForScreenSharing ? 1 : 0) != 0) {
    alertListener->SendClosed();
    return NS_OK;
  }
#else
  if (!alertListener) return NS_ERROR_OUT_OF_MEMORY;

  if (mSuppressForScreenSharing) {
    alertListener->SendClosed();
    return NS_OK;
  }
#endif

  AddListener(alertName, alertListener);
  return alertListener->InitAlert(aAlert, aAlertCallbacks);
}

NS_IMETHODIMP nsSystemAlertsService::CloseAlert(const nsAString& aAlertName,
                                                bool /*aContextClosed*/) {
  RefPtr<nsAlertsIconListener> listener = mActiveListeners.Get(aAlertName);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sals_has_listener(listener != nullptr ? 1 : 0) == 0) {
    return NS_OK;
  }
#else
  if (!listener) {
    return NS_OK;
  }
#endif
  mActiveListeners.Remove(aAlertName);
  return listener->Close();
}

NS_IMETHODIMP nsSystemAlertsService::GetHistory(
    nsTArray<nsString>& /*aResult*/) {
  // Neither org.freedesktop.Notifications nor
  // org.freedesktop.portal.Notification supports getting the previous
  // notifications
  // https://specifications.freedesktop.org/notification-spec/latest/protocol.html
  // https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Notification.html
  return NS_ERROR_NOT_AVAILABLE;
}

NS_IMETHODIMP nsSystemAlertsService::GetManualDoNotDisturb(bool* /*aRetVal*/) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP nsSystemAlertsService::SetManualDoNotDisturb(
    bool /*aDoNotDisturb*/) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP nsSystemAlertsService::GetSuppressForScreenSharing(
    bool* aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sals_has_retval(aRetVal != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
  *aRetVal = fb_media_sals_suppress_flag(mSuppressForScreenSharing ? 1 : 0) != 0;
#else
  NS_ENSURE_ARG(aRetVal);
  *aRetVal = mSuppressForScreenSharing;
#endif
  return NS_OK;
}

NS_IMETHODIMP nsSystemAlertsService::SetSuppressForScreenSharing(
    bool aSuppress) {
#ifdef MOZ_FIREBLOOD_GECKO
  mSuppressForScreenSharing =
      fb_media_sals_suppress_flag(aSuppress ? 1 : 0) != 0;
#else
  mSuppressForScreenSharing = aSuppress;
#endif
  return NS_OK;
}

NS_IMETHODIMP nsSystemAlertsService::Teardown() {
  for (auto iter = mActiveListeners.Iter(); !iter.Done(); iter.Next()) {
    RefPtr<nsAlertsIconListener> listener = iter.Data().forget();
    iter.Remove();
    listener->Disconnect();
  }
  return NS_OK;
}

NS_IMETHODIMP nsSystemAlertsService::PbmTeardown() {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP nsSystemAlertsService::IsFullscreen(bool* aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sals_has_retval(aRetVal != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
  *aRetVal = fb_media_sals_is_fullscreen_default() != 0;
#else
  *aRetVal = false;
#endif
  return NS_ERROR_NOT_IMPLEMENTED;
}

bool nsSystemAlertsService::IsActiveListener(const nsAString& aAlertName,
                                             nsAlertsIconListener* aListener) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_sals_is_same_listener(
             mActiveListeners.Get(aAlertName) == aListener ? 1 : 0) != 0;
#else
  return mActiveListeners.Get(aAlertName) == aListener;
#endif
}

void nsSystemAlertsService::AddListener(const nsAString& aAlertName,
                                        nsAlertsIconListener* aListener) {
  const auto oldListener =
      mActiveListeners.WithEntryHandle(aAlertName, [&](auto&& entry) {
        RefPtr<nsAlertsIconListener> oldListener =
            entry ? entry.Data() : nullptr;
        entry.InsertOrUpdate(aListener);
        return oldListener;
      });
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_sals_has_old_listener(oldListener != nullptr ? 1 : 0) != 0) {
    // If an alert with this name already exists, close it.
    oldListener->Close();
  }
#else
  if (oldListener) {
    // If an alert with this name already exists, close it.
    oldListener->Close();
  }
#endif
}

void nsSystemAlertsService::RemoveListener(const nsAString& aAlertName,
                                           nsAlertsIconListener* aListener) {
  auto entry = mActiveListeners.Lookup(aAlertName);
#ifdef MOZ_FIREBLOOD_GECKO
  if (entry && fb_media_sals_is_same_listener(
                   entry.Data() == aListener ? 1 : 0) != 0) {
#else
  if (entry && entry.Data() == aListener) {
#endif
    // The alert may have been replaced; only remove it from the active
    // listeners map if it's the same.
    entry.Remove();
  }
}
