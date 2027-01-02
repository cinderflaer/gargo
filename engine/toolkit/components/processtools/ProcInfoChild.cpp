/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/ProcInfoChild.h"
#include "mozilla/ProcInfo.h"
#include "mozilla/ipc/Endpoint.h"
#include "base/process_util.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

/* static */
void ProcInfoChild::Create(ipc::Endpoint<PProcInfoChild>&& aEndpoint) {
  MOZ_ASSERT(NS_IsMainThread());

  nsCOMPtr<nsISerialEventTarget> taskQueue;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_pich_queue_failed(
          NS_FAILED(NS_CreateBackgroundTaskQueue("ProcInfoChild",
                                                 getter_AddRefs(taskQueue)))
              ? 1
              : 0) != 0) {
    NS_WARNING("Failed to create BackgroundTaskQueue for ProcInfoChild");
    return;
  }
#else
  if (NS_FAILED(NS_CreateBackgroundTaskQueue("ProcInfoChild",
                                             getter_AddRefs(taskQueue)))) {
    NS_WARNING("Failed to create BackgroundTaskQueue for ProcInfoChild");
    return;
  }
#endif

  taskQueue->Dispatch(NS_NewRunnableFunction(
      "ProcInfoChild::Bind", [endpoint = std::move(aEndpoint)]() mutable {
        RefPtr<ProcInfoChild> actor = new ProcInfoChild();
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_media_pich_bind_ok(endpoint.Bind(actor) ? 1 : 0) == 0) {
          NS_WARNING("Failed to bind ProcInfoChild");
        }
#else
        if (!endpoint.Bind(actor)) {
          NS_WARNING("Failed to bind ProcInfoChild");
        }
#endif
      }));
}

mozilla::ipc::IPCResult ProcInfoChild::RecvGetProcInfo(
    GetProcInfoResolver&& aResolver) {
  const base::ProcessId pid = base::GetCurrentProcId();
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_pich_valid_pid(static_cast<int32_t>(pid)) != 0);
#endif
  nsTArray<ProcInfoRequest> requests;
  requests.EmplaceBack(
      /* aPid = */ pid,
      /* aProcessType = */ ProcType::Unknown,
      /* aOrigin = */ ""_ns,
      /* aWindowInfo = */ nsTArray<WindowInfo>(),
      /* aUtilityInfo = */ nsTArray<UtilityInfo>());

  ProcInfoPromise::ResolveOrRejectValue result =
      GetProcInfoSync(std::move(requests));

  Maybe<RemoteProcInfo> remoteInfo;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_pich_is_resolve(result.IsResolve() ? 1 : 0) != 0) {
    auto entry = result.ResolveValue().lookup(pid);
    if (fb_media_pich_has_entry(entry ? 1 : 0) != 0) {
      ProcInfo& info = entry->value();
      remoteInfo.emplace(info.memory, info.cpuTime, info.cpuCycleCount,
                         std::move(info.threads));
    }
  }
#else
  if (result.IsResolve()) {
    if (auto entry = result.ResolveValue().lookup(pid)) {
      ProcInfo& info = entry->value();
      remoteInfo.emplace(info.memory, info.cpuTime, info.cpuCycleCount,
                         std::move(info.threads));
    }
  }
#endif
  aResolver(remoteInfo);
  return IPC_OK();
}

}  // namespace mozilla
