/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "RemoteCompositorSession.h"

#include "gfxPlatform.h"
#include "mozilla/VsyncDispatcher.h"
#include "mozilla/gfx/GPUProcessManager.h"
#include "mozilla/layers/APZChild.h"
#include "mozilla/layers/CompositorBridgeChild.h"
#include "mozilla/layers/GeckoContentController.h"
#include "nsIWidget.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif
#if defined(MOZ_WIDGET_ANDROID)
#  include "mozilla/layers/UiCompositorControllerChild.h"
#endif  // defined(MOZ_WIDGET_ANDROID)

namespace mozilla {
namespace layers {

using namespace gfx;
using namespace widget;

RemoteCompositorSession::RemoteCompositorSession(
    nsIWidget* aWidget, CompositorBridgeChild* aChild,
    CompositorWidgetDelegate* aWidgetDelegate, RefPtr<APZChild>&& aAPZ,
    const LayersId& aRootLayerTreeId)
    : CompositorSession(aWidget, aWidgetDelegate, aChild, aRootLayerTreeId),
      mAPZ(std::move(aAPZ)) {
  GPUProcessManager::Get()->RegisterRemoteProcessSession(this);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rcsn_has_apz(mAPZ ? 1 : 0)) {
#else
  if (mAPZ) {
#endif
    mAPZ->SetCompositorSession(this);
  }
}

RemoteCompositorSession::~RemoteCompositorSession() {
  // This should have been shutdown first.
  MOZ_ASSERT(!mCompositorBridgeChild);
#if defined(MOZ_WIDGET_ANDROID)
  MOZ_ASSERT(!mUiCompositorControllerChild);
#endif  // defined(MOZ_WIDGET_ANDROID)
}

void RemoteCompositorSession::NotifySessionLost() {
  // Hold a reference to mWidget since NotifyCompositorSessionLost may
  // release the last reference mid-execution.
  RefPtr<nsIWidget> widget(mWidget);
  // Re-entrancy should be impossible: when we are being notified of a lost
  // session, we have by definition not shut down yet. We will shutdown, but
  // then will be removed from the notification list.
  widget->NotifyCompositorSessionLost(this);
}

CompositorBridgeParent* RemoteCompositorSession::GetInProcessBridge() const {
  return nullptr;
}

void RemoteCompositorSession::SetContentController(
    GeckoContentController* aController) {
  MOZ_ASSERT(mAPZ);

  mContentController = aController;
  mAPZ->SetController(aController);

  // mAPZ is the PAPZ child actor, and stays unconnected up to this point so
  // that no message can arrive before the controller is set. See the comment
  // on APZChild in APZChild.h for why the controller cannot be supplied at
  // creation time.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rcsn_send_apz_failed(
          mCompositorBridgeChild->SendPAPZConstructor(mAPZ, LayersId{0}) ? 1 : 0)) {
#else
  if (!mCompositorBridgeChild->SendPAPZConstructor(mAPZ, LayersId{0})) {
#endif
    // Break the reference cycle formed by SetController() above explicitly,
    // because the call to APZChild::ActorDestroy() which breaks the cycle will
    // only happen if SendPAPZConstructor() succeeds.
    mAPZ->ReleaseController();
  }
}

GeckoContentController* RemoteCompositorSession::GetContentController() {
  return mContentController.get();
}

nsIWidget* RemoteCompositorSession::GetWidget() const { return mWidget; }

RefPtr<IAPZCTreeManager> RemoteCompositorSession::GetAPZCTreeManager() const {
  return mAPZ;
}

void RemoteCompositorSession::Shutdown() {
  mContentController = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rcsn_has_apz(mAPZ ? 1 : 0)) {
    mAPZ->SetCompositorSession(nullptr);
    mAPZ->Destroy();
  }
  if (fb_gfx_rcsn_has_bridge_child(mCompositorBridgeChild ? 1 : 0)) {
    mCompositorBridgeChild->Destroy();
    mCompositorBridgeChild = nullptr;
  }
#else
  if (mAPZ) {
    mAPZ->SetCompositorSession(nullptr);
    mAPZ->Destroy();
  }
  if (mCompositorBridgeChild) {
    mCompositorBridgeChild->Destroy();
    mCompositorBridgeChild = nullptr;
  }
#endif
  mCompositorWidgetDelegate = nullptr;
  mWidget = nullptr;
#if defined(MOZ_WIDGET_ANDROID)
  if (mUiCompositorControllerChild) {
    mUiCompositorControllerChild->Destroy();
    mUiCompositorControllerChild = nullptr;
  }
#endif  // defined(MOZ_WIDGET_ANDROID)
  GPUProcessManager::Get()->UnregisterRemoteProcessSession(this);
}

}  // namespace layers
}  // namespace mozilla
