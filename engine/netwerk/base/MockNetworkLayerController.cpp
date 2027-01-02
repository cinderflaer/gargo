/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "MockNetworkLayerController.h"

#include "mozilla/ClearOnShutdown.h"
#include "nsIOService.h"
#include "nsNetAddr.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

static StaticRefPtr<MockNetworkLayerController> gController;

bool FindNetAddrOverride(const NetAddr& aInput, NetAddr& aOutput) {
  RefPtr<MockNetworkLayerController> controller = gController;
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_mnlc_has_controller(controller ? 1u : 0u)) {
    return false;
  }
#else
  if (!controller) {
    return false;
  }
#endif

  nsAutoCString addrPort;
  aInput.ToAddrPortString(addrPort);
  AutoReadLock lock(controller->mLock);
  return controller->mNetAddrOverrides.Get(addrPort, &aOutput);
}

bool FindBlockedTCPConnect(const NetAddr& aInput) {
  RefPtr<MockNetworkLayerController> controller = gController;
  if (!controller) {
    return false;
  }

  nsAutoCString addrPort;
  aInput.ToAddrPortString(addrPort);
  AutoReadLock lock(controller->mLock);
  return controller->mBlockedTCPConnects.Contains(addrPort);
}

bool FindPausedTCPConnect(const NetAddr& aInput) {
  RefPtr<MockNetworkLayerController> controller = gController;
  if (!controller) {
    return false;
  }

  nsAutoCString addrPort;
  aInput.ToAddrPortString(addrPort);
  AutoReadLock lock(controller->mLock);
  return controller->mPausedTCPConnects.Contains(addrPort);
}

bool FindPausedTCPWrite(const NetAddr& aInput) {
  RefPtr<MockNetworkLayerController> controller = gController;
  if (!controller) {
    return false;
  }

  nsAutoCString addrPort;
  aInput.ToAddrPortString(addrPort);
  AutoReadLock lock(controller->mLock);
  return controller->mPausedTCPWrites.Contains(addrPort);
}

bool FindBlockedUDPAddr(const NetAddr& aInput) {
  RefPtr<MockNetworkLayerController> controller = gController;
  if (!controller) {
    return false;
  }

  nsAutoCString addrPort;
  aInput.ToAddrPortString(addrPort);
  AutoReadLock lock(controller->mLock);
  return controller->mBlockedUDPAddresses.Contains(addrPort);
}

// static
already_AddRefed<nsIMockNetworkLayerController>
MockNetworkLayerController::GetSingleton() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_mnlc_needs_singleton(gController ? 1u : 0u)) {
    return do_AddRef(gController);
  }
#else
  if (gController) {
    return do_AddRef(gController);
  }
#endif

  gController = new MockNetworkLayerController();
  ClearOnShutdown(&gController);
  return do_AddRef(gController);
}

NS_IMPL_ISUPPORTS(MockNetworkLayerController, nsIMockNetworkLayerController)

NS_IMETHODIMP MockNetworkLayerController::CreateScriptableNetAddr(
    const nsACString& aIP, uint16_t aPort, nsINetAddr** aResult) {
  NetAddr rawAddr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_mnlc_init_ok(NS_FAILED(rawAddr.InitFromString(aIP)) ? 1u : 0u)) {
    return NS_ERROR_FAILURE;
  }
#else
  if (NS_FAILED(rawAddr.InitFromString(aIP))) {
    return NS_ERROR_FAILURE;
  }
#endif

  rawAddr.inet.port = PR_htons(aPort);

  RefPtr<nsNetAddr> netaddr = new nsNetAddr(&rawAddr);
  netaddr.forget(aResult);
  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::AddNetAddrOverride(nsINetAddr* aFrom,
                                                             nsINetAddr* aTo) {
  MOZ_ASSERT(NS_IsMainThread());

  NetAddr fromAddr;
  aFrom->GetNetAddr(&fromAddr);
  NetAddr toAddr;
  aTo->GetNetAddr(&toAddr);
  nsAutoCString addrPort;
  fromAddr.ToAddrPortString(addrPort);
  {
    AutoWriteLock lock(mLock);
    mNetAddrOverrides.InsertOrUpdate(addrPort, toAddr);
  }
  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::ClearNetAddrOverrides() {
  MOZ_ASSERT(NS_IsMainThread());
  {
    AutoWriteLock lock(mLock);
    mNetAddrOverrides.Clear();
  }
  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::BlockTCPConnect(nsINetAddr* aAddr) {
  MOZ_ASSERT(NS_IsMainThread());

  NetAddr addr;
  aAddr->GetNetAddr(&addr);
  nsAutoCString addrPort;
  addr.ToAddrPortString(addrPort);
  {
    AutoWriteLock lock(mLock);
    mBlockedTCPConnects.Insert(addrPort);
  }

  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::ClearBlockedTCPConnect() {
  MOZ_ASSERT(NS_IsMainThread());

  AutoWriteLock lock(mLock);
  mBlockedTCPConnects.Clear();
  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::PauseTCPConnect(nsINetAddr* aAddr) {
  MOZ_ASSERT(NS_IsMainThread());

  NetAddr addr;
  aAddr->GetNetAddr(&addr);
  nsAutoCString addrPort;
  addr.ToAddrPortString(addrPort);
  {
    AutoWriteLock lock(mLock);
    mPausedTCPConnects.Insert(addrPort);
  }

  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::ClearPausedTCPConnect() {
  MOZ_ASSERT(NS_IsMainThread());

  AutoWriteLock lock(mLock);
  mPausedTCPConnects.Clear();
  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::PauseTCPWrite(nsINetAddr* aAddr) {
  MOZ_ASSERT(NS_IsMainThread());

  NetAddr addr;
  aAddr->GetNetAddr(&addr);
  nsAutoCString addrPort;
  addr.ToAddrPortString(addrPort);
  {
    AutoWriteLock lock(mLock);
    mPausedTCPWrites.Insert(addrPort);
  }

  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::ClearPausedTCPWrite() {
  MOZ_ASSERT(NS_IsMainThread());

  AutoWriteLock lock(mLock);
  mPausedTCPWrites.Clear();
  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::BlockUDPAddrIO(nsINetAddr* aAddr) {
  MOZ_ASSERT(NS_IsMainThread());

  NetAddr addr;
  aAddr->GetNetAddr(&addr);
  nsAutoCString addrPort;
  addr.ToAddrPortString(addrPort);
  {
    AutoWriteLock lock(mLock);
    mBlockedUDPAddresses.Insert(addrPort);
  }

  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::ClearBlockedUDPAddr() {
  MOZ_ASSERT(NS_IsMainThread());

  AutoWriteLock lock(mLock);
  mBlockedUDPAddresses.Clear();
  return NS_OK;
}

bool FindFailedUDPAddr(const NetAddr& aInput) {
  RefPtr<MockNetworkLayerController> controller = gController;
  if (!controller) {
    return false;
  }

  nsAutoCString addrPort;
  aInput.ToAddrPortString(addrPort);
  AutoReadLock lock(controller->mLock);
  return controller->mFailedUDPAddresses.Contains(addrPort);
}

NS_IMETHODIMP MockNetworkLayerController::FailUDPAddrIO(nsINetAddr* aAddr) {
  MOZ_ASSERT(NS_IsMainThread());

  NetAddr addr;
  aAddr->GetNetAddr(&addr);
  nsAutoCString addrPort;
  addr.ToAddrPortString(addrPort);
  {
    AutoWriteLock lock(mLock);
    mFailedUDPAddresses.Insert(addrPort);
  }

  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::ClearFailedUDPAddr() {
  MOZ_ASSERT(NS_IsMainThread());

  AutoWriteLock lock(mLock);
  mFailedUDPAddresses.Clear();
  return NS_OK;
}

bool FindWouldBlockUDPAddr(const NetAddr& aInput) {
  RefPtr<MockNetworkLayerController> controller = gController;
  if (!controller) {
    return false;
  }

  nsAutoCString addrPort;
  aInput.ToAddrPortString(addrPort);
  AutoReadLock lock(controller->mLock);
  return controller->mWouldBlockUDPAddresses.Contains(addrPort);
}

NS_IMETHODIMP MockNetworkLayerController::WouldBlockUDPAddrIO(
    nsINetAddr* aAddr) {
  MOZ_ASSERT(NS_IsMainThread());

  NetAddr addr;
  aAddr->GetNetAddr(&addr);
  nsAutoCString addrPort;
  addr.ToAddrPortString(addrPort);
  {
    AutoWriteLock lock(mLock);
    mWouldBlockUDPAddresses.Insert(addrPort);
  }

  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::ClearWouldBlockUDPAddr() {
  MOZ_ASSERT(NS_IsMainThread());

  AutoWriteLock lock(mLock);
  mWouldBlockUDPAddresses.Clear();
  return NS_OK;
}

bool FindResetUDPAddr(const NetAddr& aInput) {
  RefPtr<MockNetworkLayerController> controller = gController;
  if (!controller) {
    return false;
  }

  nsAutoCString addrPort;
  aInput.ToAddrPortString(addrPort);
  AutoReadLock lock(controller->mLock);
  return controller->mResetUDPAddresses.Contains(addrPort);
}

NS_IMETHODIMP MockNetworkLayerController::ResetUDPAddrIO(nsINetAddr* aAddr) {
  MOZ_ASSERT(NS_IsMainThread());

  NetAddr addr;
  aAddr->GetNetAddr(&addr);
  nsAutoCString addrPort;
  addr.ToAddrPortString(addrPort);
  {
    AutoWriteLock lock(mLock);
    mResetUDPAddresses.Insert(addrPort);
  }

  return NS_OK;
}

NS_IMETHODIMP MockNetworkLayerController::ClearResetUDPAddr() {
  MOZ_ASSERT(NS_IsMainThread());

  AutoWriteLock lock(mLock);
  mResetUDPAddresses.Clear();
  return NS_OK;
}

}  // namespace mozilla::net

static bool ToNetAddr(uint16_t aFamily, const uint8_t* aAddr, uint16_t aPort,
                      mozilla::net::NetAddr& aOut) {
#ifdef MOZ_FIREBLOOD_GECKO
  const int32_t kind = fb_net_mnlc_addr_family_kind(
      static_cast<uint32_t>(aFamily), static_cast<uint32_t>(AF_INET),
      static_cast<uint32_t>(AF_INET6));
  if (kind == 1) {
    aOut.inet.family = AF_INET;
    aOut.inet.port = htons(aPort);
    memcpy(&aOut.inet.ip, aAddr, 4);
    return true;
  }
  if (kind == 2) {
    aOut.inet6.family = AF_INET6;
    aOut.inet6.port = htons(aPort);
    memcpy(&aOut.inet6.ip.u8, aAddr, 16);
    return true;
  }
  return false;
#else
  if (aFamily == AF_INET) {
    aOut.inet.family = AF_INET;
    aOut.inet.port = htons(aPort);
    memcpy(&aOut.inet.ip, aAddr, 4);
    return true;
  }
  if (aFamily == AF_INET6) {
    aOut.inet6.family = AF_INET6;
    aOut.inet6.port = htons(aPort);
    memcpy(&aOut.inet6.ip.u8, aAddr, 16);
    return true;
  }
  return false;
#endif
}

// Lets neqo_glue apply the mock UDP would-block list when it does its own I/O.
extern "C" bool moz_mock_network_udp_send_would_block(uint16_t aFamily,
                                                      const uint8_t* aAddr,
                                                      uint16_t aPort) {
  mozilla::net::NetAddr addr;
  return ToNetAddr(aFamily, aAddr, aPort, addr) &&
         mozilla::net::FindWouldBlockUDPAddr(addr);
}

// Lets neqo_glue apply the mock UDP reset list when it does its own I/O.
extern "C" bool moz_mock_network_udp_send_reset(uint16_t aFamily,
                                                const uint8_t* aAddr,
                                                uint16_t aPort) {
  mozilla::net::NetAddr addr;
  return ToNetAddr(aFamily, aAddr, aPort, addr) &&
         mozilla::net::FindResetUDPAddr(addr);
}
