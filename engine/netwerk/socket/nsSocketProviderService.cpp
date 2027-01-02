/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsSocketProviderService.h"

#include "mozilla/ClearOnShutdown.h"
#include "nsCRT.h"
#include "nsError.h"
#include "nsISocketProvider.h"
#include "nsNSSComponent.h"
#include "nsSOCKSSocketProvider.h"
#include "nsSSLSocketProvider.h"
#include "nsString.h"
#include "nsTLSSocketProvider.h"
#include "nsThreadUtils.h"
#include "nsUDPSocketProvider.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

mozilla::StaticRefPtr<nsSocketProviderService>
    nsSocketProviderService::gSingleton;

////////////////////////////////////////////////////////////////////////////////

already_AddRefed<nsISocketProviderService>
nsSocketProviderService::GetOrCreate() {
  RefPtr<nsSocketProviderService> inst;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_sps_has_singleton(gSingleton ? 1u : 0u) != 0) {
    inst = gSingleton;
  } else {
    inst = new nsSocketProviderService();
    gSingleton = inst;
    if (fb_net_sps_run_on_main(NS_IsMainThread() ? 1u : 0u) != 0) {
      mozilla::ClearOnShutdown(&gSingleton);
    } else {
      NS_DispatchToMainThread(NS_NewRunnableFunction(
          "net::nsSocketProviderService::GetOrCreate",
          []() -> void { mozilla::ClearOnShutdown(&gSingleton); }));
    }
  }
#else
  if (gSingleton) {
    inst = gSingleton;
  } else {
    inst = new nsSocketProviderService();
    gSingleton = inst;
    if (NS_IsMainThread()) {
      mozilla::ClearOnShutdown(&gSingleton);
    } else {
      NS_DispatchToMainThread(NS_NewRunnableFunction(
          "net::nsSocketProviderService::GetOrCreate",
          []() -> void { mozilla::ClearOnShutdown(&gSingleton); }));
    }
  }
#endif
  return inst.forget();
}

NS_IMPL_ISUPPORTS(nsSocketProviderService, nsISocketProviderService)

////////////////////////////////////////////////////////////////////////////////

NS_IMETHODIMP
nsSocketProviderService::GetSocketProvider(const char* type,
                                           nsISocketProvider** result) {
  nsCOMPtr<nsISocketProvider> inst;
#ifdef MOZ_FIREBLOOD_GECKO
  const uint64_t typeLen = type ? static_cast<uint64_t>(strlen(type)) : 0u;
  const int32_t kind = fb_net_sps_provider_kind(
      reinterpret_cast<const uint8_t*>(type), typeLen);
  if (kind == 1 &&
      fb_net_sps_nss_ready(XRE_IsParentProcess() ? 1u : 0u,
                           EnsureNSSInitializedChromeOrContent() ? 1u : 0u) !=
          0) {
    inst = new nsSSLSocketProvider();
  } else if (kind == 2 &&
             fb_net_sps_nss_ready(
                 XRE_IsParentProcess() ? 1u : 0u,
                 EnsureNSSInitializedChromeOrContent() ? 1u : 0u) != 0) {
    inst = new nsTLSSocketProvider();
  } else if (kind == 3) {
    inst = new nsSOCKSSocketProvider(NS_SOCKS_VERSION_5);
  } else if (kind == 4) {
    inst = new nsSOCKSSocketProvider(NS_SOCKS_VERSION_4);
  } else if (kind == 5) {
    inst = new nsUDPSocketProvider();
  } else {
    return NS_ERROR_UNKNOWN_SOCKET_TYPE;
  }
#else
  if (!nsCRT::strcmp(type, "ssl") && XRE_IsParentProcess() &&
      EnsureNSSInitializedChromeOrContent()) {
    inst = new nsSSLSocketProvider();
  } else if (!nsCRT::strcmp(type, "starttls") && XRE_IsParentProcess() &&
             EnsureNSSInitializedChromeOrContent()) {
    inst = new nsTLSSocketProvider();
  } else if (!nsCRT::strcmp(type, "socks")) {
    inst = new nsSOCKSSocketProvider(NS_SOCKS_VERSION_5);
  } else if (!nsCRT::strcmp(type, "socks4")) {
    inst = new nsSOCKSSocketProvider(NS_SOCKS_VERSION_4);
  } else if (!nsCRT::strcmp(type, "udp")) {
    inst = new nsUDPSocketProvider();
  } else {
    return NS_ERROR_UNKNOWN_SOCKET_TYPE;
  }
#endif
  inst.forget(result);
  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////
