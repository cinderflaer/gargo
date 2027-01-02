/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "VsyncBridgeParent.h"

#include "mozilla/ipc/Endpoint.h"
#include "mozilla/layers/CompositorBridgeParent.h"
#include "mozilla/layers/CompositorThread.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using mozilla::layers::CompositorBridgeParent;
using mozilla::layers::CompositorThreadHolder;

namespace mozilla {
namespace gfx {

RefPtr<VsyncBridgeParent> VsyncBridgeParent::Start(
    Endpoint<PVsyncBridgeParent>&& aEndpoint) {
  RefPtr<VsyncBridgeParent> parent = new VsyncBridgeParent();

  RefPtr<Runnable> task = NewRunnableMethod<Endpoint<PVsyncBridgeParent>&&>(
      "gfx::VsyncBridgeParent::Open", parent, &VsyncBridgeParent::Open,
      std::move(aEndpoint));
  layers::CompositorThread()->Dispatch(task.forget());

  return parent;
}

VsyncBridgeParent::VsyncBridgeParent() : mOpen(false) {
  MOZ_COUNT_CTOR(VsyncBridgeParent);
  mCompositorThreadRef = CompositorThreadHolder::GetSingleton();
}

VsyncBridgeParent::~VsyncBridgeParent() { MOZ_COUNT_DTOR(VsyncBridgeParent); }

void VsyncBridgeParent::Open(Endpoint<PVsyncBridgeParent>&& aEndpoint) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_vbpr_bind_failed(aEndpoint.Bind(this) ? 1 : 0)) {
#else
  if (!aEndpoint.Bind(this)) {
#endif
    // We can't recover from this.
    MOZ_CRASH("Failed to bind VsyncBridgeParent to endpoint");
  }
  mOpen = true;
}

mozilla::ipc::IPCResult VsyncBridgeParent::RecvNotifyVsync(
    const VsyncEvent& aVsync, const LayersId& aLayersId) {
  CompositorBridgeParent::NotifyVsync(aVsync, aLayersId);
  return IPC_OK();
}

void VsyncBridgeParent::Shutdown() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_vbpr_need_dispatch_shutdown(
          CompositorThreadHolder::IsInCompositorThread() ? 1 : 0)) {
#else
  if (!CompositorThreadHolder::IsInCompositorThread()) {
#endif
    layers::CompositorThread()->Dispatch(
        NewRunnableMethod("gfx::VsyncBridgeParent::ShutdownImpl", this,
                          &VsyncBridgeParent::ShutdownImpl));
    return;
  }

  ShutdownImpl();
}

void VsyncBridgeParent::ShutdownImpl() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_vbpr_is_open(mOpen ? 1 : 0)) {
#else
  if (mOpen) {
#endif
    Close();
    mOpen = false;
  }
}

void VsyncBridgeParent::ActorDestroy(ActorDestroyReason aWhy) {
  mOpen = false;
  mCompositorThreadRef = nullptr;
}

}  // namespace gfx
}  // namespace mozilla
