/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "WebSocketEventListenerParent.h"

#include "WebSocketEventService.h"
#include "WebSocketFrame.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

NS_INTERFACE_MAP_BEGIN(WebSocketEventListenerParent)
  NS_INTERFACE_MAP_ENTRY_AMBIGUOUS(nsISupports, nsIWebSocketEventListener)
  NS_INTERFACE_MAP_ENTRY(nsIWebSocketEventListener)
NS_INTERFACE_MAP_END

NS_IMPL_ADDREF(WebSocketEventListenerParent)
NS_IMPL_RELEASE(WebSocketEventListenerParent)

WebSocketEventListenerParent::WebSocketEventListenerParent(
    uint64_t aInnerWindowID)
    : mService(WebSocketEventService::GetOrCreate()),
      mInnerWindowID(aInnerWindowID) {
  DebugOnly<nsresult> rv = mService->AddListener(mInnerWindowID, this);
  MOZ_ASSERT(NS_SUCCEEDED(rv));
}

WebSocketEventListenerParent::~WebSocketEventListenerParent() {
  MOZ_ASSERT(!mService);
}

mozilla::ipc::IPCResult WebSocketEventListenerParent::RecvClose() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_wselp_has_service(mService ? 1u : 0u) != 0) {
#else
  if (mService) {
#endif
    UnregisterListener();
    (void)Send__delete__(this);
  }

  return IPC_OK();
}

void WebSocketEventListenerParent::ActorDestroy(ActorDestroyReason aWhy) {
  UnregisterListener();
}

void WebSocketEventListenerParent::UnregisterListener() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_wselp_should_unregister(mService ? 1u : 0u) != 0) {
#else
  if (mService) {
#endif
    DebugOnly<nsresult> rv = mService->RemoveListener(mInnerWindowID, this);
    MOZ_ASSERT(NS_SUCCEEDED(rv));
    mService = nullptr;
  }
}

NS_IMETHODIMP
WebSocketEventListenerParent::WebSocketCreated(uint32_t aWebSocketSerialID,
                                               const nsAString& aURI,
                                               const nsACString& aProtocols) {
  (void)SendWebSocketCreated(aWebSocketSerialID, aURI, aProtocols);
  return NS_OK;
}

NS_IMETHODIMP
WebSocketEventListenerParent::WebSocketOpened(uint32_t aWebSocketSerialID,
                                              const nsAString& aEffectiveURI,
                                              const nsACString& aProtocols,
                                              const nsACString& aExtensions,
                                              uint64_t aHttpChannelId) {
  (void)SendWebSocketOpened(aWebSocketSerialID, aEffectiveURI, aProtocols,
                            aExtensions, aHttpChannelId);
  return NS_OK;
}

NS_IMETHODIMP
WebSocketEventListenerParent::WebSocketClosed(uint32_t aWebSocketSerialID,
                                              uint64_t aHttpChannelId,
                                              bool aWasClean, uint16_t aCode,
                                              const nsAString& aReason) {
  (void)SendWebSocketClosed(aWebSocketSerialID, aHttpChannelId, aWasClean,
                            aCode, aReason);
  return NS_OK;
}

NS_IMETHODIMP
WebSocketEventListenerParent::WebSocketMessageAvailable(
    uint32_t aWebSocketSerialID, const nsACString& aData,
    uint16_t aMessageType) {
  (void)SendWebSocketMessageAvailable(aWebSocketSerialID, aData, aMessageType);
  return NS_OK;
}

NS_IMETHODIMP
WebSocketEventListenerParent::FrameReceived(uint32_t aWebSocketSerialID,
                                            uint64_t aHttpChannelId,
                                            nsIWebSocketFrame* aFrame) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_wselp_frame_null(aFrame ? 1u : 0u) != 0) {
    return NS_ERROR_FAILURE;
  }
#else
  if (!aFrame) {
    return NS_ERROR_FAILURE;
  }
#endif

  WebSocketFrame* frame = static_cast<WebSocketFrame*>(aFrame);
  (void)SendFrameReceived(aWebSocketSerialID, aHttpChannelId, frame->Data());
  return NS_OK;
}

NS_IMETHODIMP
WebSocketEventListenerParent::FrameSent(uint32_t aWebSocketSerialID,
                                        uint64_t aHttpChannelId,
                                        nsIWebSocketFrame* aFrame) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_wselp_frame_null(aFrame ? 1u : 0u) != 0) {
    return NS_ERROR_FAILURE;
  }
#else
  if (!aFrame) {
    return NS_ERROR_FAILURE;
  }
#endif

  WebSocketFrame* frame = static_cast<WebSocketFrame*>(aFrame);
  (void)SendFrameSent(aWebSocketSerialID, aHttpChannelId, frame->Data());
  return NS_OK;
}

}  // namespace net
}  // namespace mozilla
