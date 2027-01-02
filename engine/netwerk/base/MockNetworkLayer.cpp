/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "MockNetworkLayer.h"

#include "MockNetworkLayerController.h"
#include "nsSocketTransportService2.h"
#include "prio.h"
#include "prmem.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

static PRDescIdentity sMockNetworkLayerIdentity;
static PRIOMethods sMockNetworkLayeyMethods;
static PRIOMethods* sMockNetworkLayeyMethodsPtr = nullptr;

class MockNetworkSecret {
 public:
  MockNetworkSecret() = default;

  // The address the socket was asked to connect to.
  NetAddr mPeerAddr;
};

static PRStatus MockNetworkConnect(PRFileDesc* fd, const PRNetAddr* addr,
                                   PRIntervalTime to) {
  PRStatus status;
  mozilla::net::NetAddr netAddr(addr);
  MockNetworkSecret* secret = reinterpret_cast<MockNetworkSecret*>(fd->secret);
  nsAutoCString addrPort;
  netAddr.ToAddrPortString(addrPort);
  SOCKET_LOG(
      ("MockNetworkConnect %p connect to [%s]\n", secret, addrPort.get()));
  secret->mPeerAddr = netAddr;
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t connBlocked = FindBlockedTCPConnect(netAddr) ? 1u : 0u;
  const uint32_t connPaused =
      connBlocked ? 0u : (FindPausedTCPConnect(netAddr) ? 1u : 0u);
  mozilla::net::NetAddr redirected;
  const uint32_t connRedirect =
      (connBlocked || connPaused)
          ? 0u
          : (FindNetAddrOverride(netAddr, redirected) ? 1u : 0u);
  const int32_t connAction =
      fb_net_mnl_connect_action(connBlocked, connPaused, connRedirect);
  if (connAction == 1) {
    SOCKET_LOG(("MockNetworkConnect %p connect to [%s] blocked\n", secret,
                addrPort.get()));
    PR_SetError(PR_CONNECT_REFUSED_ERROR, 0);
    return PR_FAILURE;
  }
  if (connAction == 2) {
    SOCKET_LOG(("MockNetworkConnect %p connect to [%s] paused\n", secret,
                addrPort.get()));
    PR_SetError(PR_IN_PROGRESS_ERROR, 0);
    return PR_FAILURE;
  }
  if (connAction == 3) {
    redirected.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkConnect %p redirect to [%s]\n", secret, addrPort.get()));
    PRNetAddr prAddr;
    NetAddrToPRNetAddr(&redirected, &prAddr);
    status = fd->lower->methods->connect(fd->lower, &prAddr, to);
  } else {
    status = fd->lower->methods->connect(fd->lower, addr, to);
  }
#else
  if (FindBlockedTCPConnect(netAddr)) {
    SOCKET_LOG(("MockNetworkConnect %p connect to [%s] blocked\n", secret,
                addrPort.get()));
    PR_SetError(PR_CONNECT_REFUSED_ERROR, 0);
    return PR_FAILURE;
  }
  if (FindPausedTCPConnect(netAddr)) {
    SOCKET_LOG(("MockNetworkConnect %p connect to [%s] paused\n", secret,
                addrPort.get()));
    PR_SetError(PR_IN_PROGRESS_ERROR, 0);
    return PR_FAILURE;
  }
  mozilla::net::NetAddr redirected;
  if (FindNetAddrOverride(netAddr, redirected)) {
    redirected.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkConnect %p redirect to [%s]\n", secret, addrPort.get()));
    PRNetAddr prAddr;
    NetAddrToPRNetAddr(&redirected, &prAddr);
    status = fd->lower->methods->connect(fd->lower, &prAddr, to);
  } else {
    status = fd->lower->methods->connect(fd->lower, addr, to);
  }
#endif

  return status;
}

static PRInt32 MockNetworkSend(PRFileDesc* fd, const void* buf, PRInt32 amount,
                               PRIntn flags, PRIntervalTime timeout) {
  MOZ_RELEASE_ASSERT(fd->identity == sMockNetworkLayerIdentity);

  MockNetworkSecret* secret = reinterpret_cast<MockNetworkSecret*>(fd->secret);
  SOCKET_LOG(("MockNetworkSend %p\n", secret));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_mnl_send_blocked(
          FindPausedTCPWrite(secret->mPeerAddr) ? 1u : 0u)) {
#else
  if (FindPausedTCPWrite(secret->mPeerAddr)) {
#endif
    SOCKET_LOG(("MockNetworkSend %p write paused\n", secret));
    PR_SetError(PR_WOULD_BLOCK_ERROR, 0);
    return -1;
  }

  PRInt32 rv =
      (fd->lower->methods->send)(fd->lower, buf, amount, flags, timeout);
  return rv;
}

static PRInt32 MockNetworkWrite(PRFileDesc* fd, const void* buf,
                                PRInt32 amount) {
  return MockNetworkSend(fd, buf, amount, 0, PR_INTERVAL_NO_WAIT);
}

static PRInt32 MockNetworkRecv(PRFileDesc* fd, void* buf, PRInt32 amount,
                               PRIntn flags, PRIntervalTime timeout) {
  MOZ_RELEASE_ASSERT(fd->identity == sMockNetworkLayerIdentity);

  MockNetworkSecret* secret = reinterpret_cast<MockNetworkSecret*>(fd->secret);
  SOCKET_LOG(("MockNetworkRecv %p\n", secret));

  PRInt32 rv =
      (fd->lower->methods->recv)(fd->lower, buf, amount, flags, timeout);
  return rv;
}

static PRInt32 MockNetworkRead(PRFileDesc* fd, void* buf, PRInt32 amount) {
  return MockNetworkRecv(fd, buf, amount, 0, PR_INTERVAL_NO_WAIT);
}

static PRInt16 MockNetworkPoll(PRFileDesc* fd, PRInt16 in_flags,
                               PRInt16* out_flags) {
  MOZ_RELEASE_ASSERT(fd->identity == sMockNetworkLayerIdentity);

  // Don't report a socket with paused writes as writable, or the caller would
  // keep trying to write.
  MockNetworkSecret* secret = reinterpret_cast<MockNetworkSecret*>(fd->secret);
#ifdef MOZ_FIREBLOOD_GECKO
  in_flags = static_cast<PRInt16>(static_cast<uint16_t>(fb_net_mnl_poll_mask(
      static_cast<uint32_t>(static_cast<uint16_t>(in_flags)),
      static_cast<uint32_t>(PR_POLL_WRITE),
      FindPausedTCPWrite(secret->mPeerAddr) ? 1u : 0u)));
#else
  if (FindPausedTCPWrite(secret->mPeerAddr)) {
    in_flags &= ~PR_POLL_WRITE;
  }
#endif
  return fd->lower->methods->poll(fd->lower, in_flags, out_flags);
}

static PRStatus MockNetworkClose(PRFileDesc* fd) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_mnl_close_fd_ok(fd ? 1u : 0u)) {
    return PR_FAILURE;
  }
#else
  if (!fd) {
    return PR_FAILURE;
  }
#endif

  PRFileDesc* layer = PR_PopIOLayer(fd, PR_TOP_IO_LAYER);

  MOZ_RELEASE_ASSERT(layer && layer->identity == sMockNetworkLayerIdentity,
                     "MockNetwork Layer not on top of stack");

  MockNetworkSecret* secret =
      reinterpret_cast<MockNetworkSecret*>(layer->secret);
  SOCKET_LOG(("MockNetworkClose %p\n", secret));
  layer->secret = nullptr;
  layer->dtor(layer);
  delete secret;
  return fd->methods->close(fd);
}

static PRInt32 MockNetworkSendTo(PRFileDesc* fd, const void* buf,
                                 PRInt32 amount, PRIntn flags,
                                 const PRNetAddr* addr,
                                 PRIntervalTime timeout) {
  MOZ_RELEASE_ASSERT(fd->identity == sMockNetworkLayerIdentity);

  MockNetworkSecret* secret = reinterpret_cast<MockNetworkSecret*>(fd->secret);
  SOCKET_LOG(("MockNetworkSendTo %p", secret));
  mozilla::net::NetAddr netAddr(addr);
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t udpFailed = FindFailedUDPAddr(netAddr) ? 1u : 0u;
  const uint32_t udpReset =
      udpFailed ? 0u : (FindResetUDPAddr(netAddr) ? 1u : 0u);
  const uint32_t udpWouldBlock =
      (udpFailed || udpReset) ? 0u : (FindWouldBlockUDPAddr(netAddr) ? 1u : 0u);
  const uint32_t udpBlocked =
      (udpFailed || udpReset || udpWouldBlock)
          ? 0u
          : (FindBlockedUDPAddr(netAddr) ? 1u : 0u);
  const int32_t udpAction =
      fb_net_mnl_sendto_action(udpFailed, udpReset, udpWouldBlock, udpBlocked);
  if (udpAction == 1) {
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkSendTo %p addr [%s] failed", secret, addrPort.get()));
    PR_SetError(PR_CONNECT_REFUSED_ERROR, 0);
    return -1;
  }
  if (udpAction == 2) {
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkSendTo %p addr [%s] reset", secret, addrPort.get()));
    PR_SetError(PR_CONNECT_RESET_ERROR, 0);
    return -1;
  }
  if (udpAction == 3) {
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkSendTo %p addr [%s] would block", secret, addrPort.get()));
    PR_SetError(PR_WOULD_BLOCK_ERROR, 0);
    return -1;
  }
  if (udpAction == 4) {
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkSendTo %p addr [%s] is blocked", secret, addrPort.get()));
    return PR_SUCCESS;
  }
#else
  if (FindFailedUDPAddr(netAddr)) {
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkSendTo %p addr [%s] failed", secret, addrPort.get()));
    PR_SetError(PR_CONNECT_REFUSED_ERROR, 0);
    return -1;
  }
  if (FindResetUDPAddr(netAddr)) {
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkSendTo %p addr [%s] reset", secret, addrPort.get()));
    PR_SetError(PR_CONNECT_RESET_ERROR, 0);
    return -1;
  }
  if (FindWouldBlockUDPAddr(netAddr)) {
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkSendTo %p addr [%s] would block", secret, addrPort.get()));
    PR_SetError(PR_WOULD_BLOCK_ERROR, 0);
    return -1;
  }
  if (FindBlockedUDPAddr(netAddr)) {
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(
        ("MockNetworkSendTo %p addr [%s] is blocked", secret, addrPort.get()));
    return PR_SUCCESS;
  }
#endif
  return (fd->lower->methods->sendto)(fd->lower, buf, amount, flags, addr,
                                      timeout);
}

static PRInt32 PR_CALLBACK MockNetworkRecvFrom(PRFileDesc* fd, void* buf,
                                               PRInt32 amount, PRIntn flags,
                                               PRNetAddr* addr,
                                               PRIntervalTime timeout) {
  MOZ_RELEASE_ASSERT(fd->identity == sMockNetworkLayerIdentity);

  MockNetworkSecret* secret = reinterpret_cast<MockNetworkSecret*>(fd->secret);
  SOCKET_LOG(("MockNetworkRecvFrom %p\n", secret));
  // addr is only filled in by the lower layer, so receive first and then drop
  // the datagram if its sender is blocked.
  PRInt32 count = (fd->lower->methods->recvfrom)(fd->lower, buf, amount, flags,
                                                 addr, timeout);
  if (count < 0) {
    return count;
  }
  mozilla::net::NetAddr netAddr(addr);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_mnl_recvfrom_drop(static_cast<int32_t>(count),
                               FindBlockedUDPAddr(netAddr) ? 1u : 0u)) {
#else
  if (FindBlockedUDPAddr(netAddr)) {
#endif
    nsAutoCString addrPort;
    netAddr.ToAddrPortString(addrPort);
    SOCKET_LOG(("MockNetworkRecvFrom %p addr [%s] is blocked", secret,
                addrPort.get()));
    PR_SetError(PR_WOULD_BLOCK_ERROR, 0);
    return -1;
  }
  return count;
}

nsresult AttachMockNetworkLayer(PRFileDesc* fd) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_mnl_needs_init(sMockNetworkLayeyMethodsPtr ? 1u : 0u)) {
#else
  if (!sMockNetworkLayeyMethodsPtr) {
#endif
    sMockNetworkLayerIdentity = PR_GetUniqueIdentity("MockNetwork Layer");
    sMockNetworkLayeyMethods = *PR_GetDefaultIOMethods();
    sMockNetworkLayeyMethods.connect = MockNetworkConnect;
    sMockNetworkLayeyMethods.send = MockNetworkSend;
    sMockNetworkLayeyMethods.write = MockNetworkWrite;
    sMockNetworkLayeyMethods.recv = MockNetworkRecv;
    sMockNetworkLayeyMethods.read = MockNetworkRead;
    sMockNetworkLayeyMethods.poll = MockNetworkPoll;
    sMockNetworkLayeyMethods.close = MockNetworkClose;
    sMockNetworkLayeyMethods.sendto = MockNetworkSendTo;
    sMockNetworkLayeyMethods.recvfrom = MockNetworkRecvFrom;
    sMockNetworkLayeyMethodsPtr = &sMockNetworkLayeyMethods;
  }

  PRFileDesc* layer = PR_CreateIOLayerStub(sMockNetworkLayerIdentity,
                                           sMockNetworkLayeyMethodsPtr);

  if (!layer) {
    return NS_ERROR_FAILURE;
  }

  MockNetworkSecret* secret = new MockNetworkSecret();

  layer->secret = reinterpret_cast<PRFilePrivate*>(secret);

  PRStatus status = PR_PushIOLayer(fd, PR_NSPR_IO_LAYER, layer);

  if (status == PR_FAILURE) {
    delete secret;
    PR_Free(layer);  // PR_CreateIOLayerStub() uses PR_Malloc().
    return NS_ERROR_FAILURE;
  }
  return NS_OK;
}

}  // namespace mozilla::net
