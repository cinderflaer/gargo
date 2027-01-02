/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "DNSUtils.h"

#include "TRRLoadInfo.h"
#include "TRRServiceChannel.h"
#include "mozilla/SyncRunnable.h"
#include "nsContentUtils.h"
#include "nsHttpHandler.h"
#include "nsIHttpChannel.h"
#include "nsIHttpChannelInternal.h"
#include "nsIIOService.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

static void InitHttpHandler() {
  nsresult rv;
  nsCOMPtr<nsIIOService> ios = do_GetIOService(&rv);
  if (NS_FAILED(rv)) {
    return;
  }

  nsCOMPtr<nsIProtocolHandler> handler;
  rv = ios->GetProtocolHandler("http", getter_AddRefs(handler));
  if (NS_FAILED(rv)) {
    return;
  }
}

// static
nsresult DNSUtils::CreateChannelHelper(nsIURI* aUri, nsIChannel** aResult) {
  *aResult = nullptr;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_dnsu_is_main_thread(NS_IsMainThread() ? 1u : 0u) != 0) {
#else
  if (NS_IsMainThread()) {
#endif
    nsresult rv;
    nsCOMPtr<nsIIOService> ios(do_GetIOService(&rv));
    NS_ENSURE_SUCCESS(rv, rv);

    return NS_NewChannel(
        aResult, aUri, nsContentUtils::GetSystemPrincipal(),
        nsILoadInfo::SEC_ALLOW_CROSS_ORIGIN_SEC_CONTEXT_IS_NULL,
        nsIContentPolicy::TYPE_OTHER,
        nullptr,  // nsICookieJarSettings
        nullptr,  // PerformanceStorage
        nullptr,  // aLoadGroup
        nullptr,  // aCallbacks
        nsIRequest::LOAD_NORMAL, ios);
  }

  // Unfortunately, we can only initialize gHttpHandler on main thread.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_dnsu_need_handler_init(gHttpHandler ? 1u : 0u) != 0) {
    nsCOMPtr<nsIEventTarget> main = GetMainThreadSerialEventTarget();
    if (fb_net_dnsu_has_main_target(main ? 1u : 0u) != 0) {
      // Forward to the main thread synchronously.
      SyncRunnable::DispatchToThread(
          main, NS_NewRunnableFunction("InitHttpHandler",
                                       []() { InitHttpHandler(); }));
    }
  }

  if (fb_net_dnsu_has_handler(gHttpHandler ? 1u : 0u) == 0) {
    return NS_ERROR_UNEXPECTED;
  }
#else
  if (!gHttpHandler) {
    nsCOMPtr<nsIEventTarget> main = GetMainThreadSerialEventTarget();
    if (main) {
      // Forward to the main thread synchronously.
      SyncRunnable::DispatchToThread(
          main, NS_NewRunnableFunction("InitHttpHandler",
                                       []() { InitHttpHandler(); }));
    }
  }

  if (!gHttpHandler) {
    return NS_ERROR_UNEXPECTED;
  }
#endif

  RefPtr<TRRLoadInfo> loadInfo =
      new TRRLoadInfo(aUri, nsIContentPolicy::TYPE_OTHER);
  return gHttpHandler->CreateTRRServiceChannel(aUri,
                                               nullptr,   // givenProxyInfo
                                               0,         // proxyResolveFlags
                                               nullptr,   // proxyURI
                                               loadInfo,  // aLoadInfo
                                               aResult);
}

}  // namespace net
}  // namespace mozilla
