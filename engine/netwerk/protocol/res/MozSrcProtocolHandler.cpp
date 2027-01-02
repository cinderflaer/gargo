/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "MozSrcProtocolHandler.h"

#include "mozilla/ClearOnShutdown.h"
#include "mozilla/ModuleUtils.h"
#include "mozilla/Omnijar.h"
#include "nsThreadUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#define MOZSRC_SCHEME "moz-src"

namespace mozilla {
namespace net {

NS_IMPL_QUERY_INTERFACE(MozSrcProtocolHandler, nsISubstitutingProtocolHandler,
                        nsIProtocolHandler, nsISupportsWeakReference)
NS_IMPL_ADDREF_INHERITED(MozSrcProtocolHandler, SubstitutingProtocolHandler)
NS_IMPL_RELEASE_INHERITED(MozSrcProtocolHandler, SubstitutingProtocolHandler)

mozilla::StaticMutex MozSrcProtocolHandler::sMutex;
mozilla::StaticRefPtr<MozSrcProtocolHandler> MozSrcProtocolHandler::sSingleton;

already_AddRefed<MozSrcProtocolHandler> MozSrcProtocolHandler::GetSingleton() {
  StaticMutexAutoLock lock(sMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_msrc_has_singleton(sSingleton ? 1u : 0u) == 0) {
#else
  if (!sSingleton) {
#endif
    RefPtr<MozSrcProtocolHandler> handler = new MozSrcProtocolHandler();
    if (NS_WARN_IF(NS_FAILED(handler->Init()))) {
      return nullptr;
    }
    sSingleton = handler;
    auto prevent_shutdown_race = [] {
      StaticMutexAutoLock lock(sMutex);
      sSingleton = nullptr;
    };
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_net_msrc_run_on_main(NS_IsMainThread() ? 1u : 0u) != 0) {
#else
    if (NS_IsMainThread()) {
#endif
      RunOnShutdown(std::move(prevent_shutdown_race));
    } else {
      NS_DispatchToMainThread(NS_NewRunnableFunction(
          "MozSrcProtocolHandler::RunOnShutdown",
          [prevent_shutdown_race = std::move(prevent_shutdown_race)]() mutable {
            RunOnShutdown(std::move(prevent_shutdown_race));
          }));
    }
  }
  return do_AddRef(sSingleton);
}

MozSrcProtocolHandler::MozSrcProtocolHandler()
    : SubstitutingProtocolHandler(MOZSRC_SCHEME) {}

nsresult MozSrcProtocolHandler::Init() {
  nsresult rv = mozilla::Omnijar::GetURIString(mozilla::Omnijar::GRE, mGREURI);
  NS_ENSURE_SUCCESS(rv, rv);

  mGREURI.AppendLiteral(MOZSRC_SCHEME);

  return NS_OK;
}

bool MozSrcProtocolHandler::ResolveSpecialCases(const nsACString& aHost,
                                                const nsACString& aPath,
                                                const nsACString& aPathname,
                                                nsACString& aResult) {
  aResult = mGREURI;
  aResult.Append(aPathname);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_net_msrc_resolve_ok(1u) != 0;
#else
  return true;
#endif
}

nsresult MozSrcProtocolHandler::GetSubstitutionInternal(const nsACString& aRoot,
                                                        nsIURI** aResult) {
  nsAutoCString uri;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_msrc_subst_ok(
          ResolveSpecialCases(aRoot, "/"_ns, "/"_ns, uri) ? 1u : 0u) == 0) {
#else
  if (!ResolveSpecialCases(aRoot, "/"_ns, "/"_ns, uri)) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }

  return NS_NewURI(aResult, uri);
}

}  // namespace net
}  // namespace mozilla
