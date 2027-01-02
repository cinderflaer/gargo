/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/dom/ChildProcessChannelListener.h"

#include "mozilla/ipc/Endpoint.h"
#include "nsDocShellLoadState.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace dom {

static StaticRefPtr<ChildProcessChannelListener> sCPCLSingleton;

void ChildProcessChannelListener::RegisterCallback(uint64_t aIdentifier,
                                                   Callback&& aCallback) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_cpcl_id_nonzero(aIdentifier) != 0);
  auto args = mChannelArgs.Extract(aIdentifier);
  if (fb_media_cpcl_has_args(args ? 1 : 0) != 0) {
#else
  if (auto args = mChannelArgs.Extract(aIdentifier)) {
#endif
    nsresult rv =
        aCallback(args->mLoadState, std::move(args->mStreamFilterEndpoints),
                  args->mTiming);
    args->mResolver(rv);
  } else {
    mCallbacks.InsertOrUpdate(aIdentifier, std::move(aCallback));
  }
}

void ChildProcessChannelListener::OnChannelReady(
    nsDocShellLoadState* aLoadState, uint64_t aIdentifier,
    nsTArray<Endpoint>&& aStreamFilterEndpoints, nsDOMNavigationTiming* aTiming,
    Resolver&& aResolver) {
#ifdef MOZ_FIREBLOOD_GECKO
  auto callback = mCallbacks.Extract(aIdentifier);
  if (fb_media_cpcl_has_cb(callback ? 1 : 0) != 0) {
#else
  if (auto callback = mCallbacks.Extract(aIdentifier)) {
#endif
    nsresult rv =
        (*callback)(aLoadState, std::move(aStreamFilterEndpoints), aTiming);
    aResolver(rv);
  } else {
    mChannelArgs.InsertOrUpdate(
        aIdentifier, CallbackArgs{aLoadState, std::move(aStreamFilterEndpoints),
                                  aTiming, std::move(aResolver)});
  }
}

ChildProcessChannelListener::~ChildProcessChannelListener() {
  for (const auto& args : mChannelArgs.Values()) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cpcl_has_pending(args.mResolver ? 1 : 0) != 0) {
      args.mResolver(NS_ERROR_FAILURE);
    }
#else
    args.mResolver(NS_ERROR_FAILURE);
#endif
  }
}

already_AddRefed<ChildProcessChannelListener>
ChildProcessChannelListener::GetSingleton() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cpcl_no_singleton(sCPCLSingleton ? 1 : 0) != 0) {
#else
  if (!sCPCLSingleton) {
#endif
    sCPCLSingleton = new ChildProcessChannelListener();
    ClearOnShutdown(&sCPCLSingleton);
  }
  RefPtr<ChildProcessChannelListener> cpcl = sCPCLSingleton;
  return cpcl.forget();
}

}  // namespace dom
}  // namespace mozilla
