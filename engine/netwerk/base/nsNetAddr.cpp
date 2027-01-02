/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsNetAddr.h"

#include "mozilla/net/DNS.h"
#include "nsString.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla::net;

NS_IMPL_ISUPPORTS(nsNetAddr, nsINetAddr)

NS_IMETHODIMP nsNetAddr::GetFamily(uint16_t* aFamily) {
#ifdef MOZ_FIREBLOOD_GECKO
#  if defined(XP_UNIX)
  int32_t fbFam =
      fb_net_addr_map_family(mAddr.raw.family, AF_INET, AF_INET6, AF_LOCAL, 1u);
#  else
  int32_t fbFam =
      fb_net_addr_map_family(mAddr.raw.family, AF_INET, AF_INET6, 0u, 0u);
#  endif
  if (fbFam == 1) {
    *aFamily = nsINetAddr::FAMILY_INET;
  } else if (fbFam == 2) {
    *aFamily = nsINetAddr::FAMILY_INET6;
#  if defined(XP_UNIX)
  } else if (fbFam == 3) {
    *aFamily = nsINetAddr::FAMILY_LOCAL;
#  endif
  } else {
    return NS_ERROR_UNEXPECTED;
  }
#else
  switch (mAddr.raw.family) {
    case AF_INET:
      *aFamily = nsINetAddr::FAMILY_INET;
      break;
    case AF_INET6:
      *aFamily = nsINetAddr::FAMILY_INET6;
      break;
#if defined(XP_UNIX)
    case AF_LOCAL:
      *aFamily = nsINetAddr::FAMILY_LOCAL;
      break;
#endif
    default:
      return NS_ERROR_UNEXPECTED;
  }
#endif

  return NS_OK;
}

NS_IMETHODIMP nsNetAddr::GetAddress(nsACString& aAddress) {
  if (!mAddr.ToString(aAddress)) {
    return NS_ERROR_UNEXPECTED;
  }

  return NS_OK;
}

NS_IMETHODIMP nsNetAddr::GetPort(uint16_t* aPort) {
#ifdef MOZ_FIREBLOOD_GECKO
#  if defined(XP_UNIX)
  int32_t fbPk =
      fb_net_addr_port_kind(mAddr.raw.family, AF_INET, AF_INET6, AF_LOCAL, 1u);
#  else
  int32_t fbPk =
      fb_net_addr_port_kind(mAddr.raw.family, AF_INET, AF_INET6, 0u, 0u);
#  endif
  if (fbPk == 1) {
    *aPort = ntohs(mAddr.inet.port);
  } else if (fbPk == 2) {
    *aPort = ntohs(mAddr.inet6.port);
#  if defined(XP_UNIX)
  } else if (fbPk == 3) {
    return NS_ERROR_NOT_AVAILABLE;
#  endif
  } else {
    return NS_ERROR_UNEXPECTED;
  }
#else
  switch (mAddr.raw.family) {
    case AF_INET:
      *aPort = ntohs(mAddr.inet.port);
      break;
    case AF_INET6:
      *aPort = ntohs(mAddr.inet6.port);
      break;
#if defined(XP_UNIX)
    case AF_LOCAL:
      // There is no port number for local / connections.
      return NS_ERROR_NOT_AVAILABLE;
#endif
    default:
      return NS_ERROR_UNEXPECTED;
  }
#endif

  return NS_OK;
}

NS_IMETHODIMP nsNetAddr::GetFlow(uint32_t* aFlow) {
#ifdef MOZ_FIREBLOOD_GECKO
#  if defined(XP_UNIX)
  int32_t fbV6 = fb_net_addr_v6_only_status(mAddr.raw.family, AF_INET, AF_INET6,
                                            AF_LOCAL, 1u);
#  else
  int32_t fbV6 =
      fb_net_addr_v6_only_status(mAddr.raw.family, AF_INET, AF_INET6, 0u, 0u);
#  endif
  if (fbV6 == 1) {
    *aFlow = ntohl(mAddr.inet6.flowinfo);
  } else if (fbV6 == 2) {
    return NS_ERROR_NOT_AVAILABLE;
  } else {
    return NS_ERROR_UNEXPECTED;
  }
#else
  switch (mAddr.raw.family) {
    case AF_INET6:
      *aFlow = ntohl(mAddr.inet6.flowinfo);
      break;
    case AF_INET:
#if defined(XP_UNIX)
    case AF_LOCAL:
#endif
      // only for IPv6
      return NS_ERROR_NOT_AVAILABLE;
    default:
      return NS_ERROR_UNEXPECTED;
  }
#endif

  return NS_OK;
}

NS_IMETHODIMP nsNetAddr::GetScope(uint32_t* aScope) {
#ifdef MOZ_FIREBLOOD_GECKO
#  if defined(XP_UNIX)
  int32_t fbV6 = fb_net_addr_v6_only_status(mAddr.raw.family, AF_INET, AF_INET6,
                                            AF_LOCAL, 1u);
#  else
  int32_t fbV6 =
      fb_net_addr_v6_only_status(mAddr.raw.family, AF_INET, AF_INET6, 0u, 0u);
#  endif
  if (fbV6 == 1) {
    *aScope = ntohl(mAddr.inet6.scope_id);
  } else if (fbV6 == 2) {
    return NS_ERROR_NOT_AVAILABLE;
  } else {
    return NS_ERROR_UNEXPECTED;
  }
#else
  switch (mAddr.raw.family) {
    case AF_INET6:
      *aScope = ntohl(mAddr.inet6.scope_id);
      break;
    case AF_INET:
#if defined(XP_UNIX)
    case AF_LOCAL:
#endif
      // only for IPv6
      return NS_ERROR_NOT_AVAILABLE;
    default:
      return NS_ERROR_UNEXPECTED;
  }
#endif

  return NS_OK;
}

NS_IMETHODIMP nsNetAddr::GetIsV4Mapped(bool* aIsV4Mapped) {
#ifdef MOZ_FIREBLOOD_GECKO
#  if defined(XP_UNIX)
  int32_t fbV6 = fb_net_addr_v6_only_status(mAddr.raw.family, AF_INET, AF_INET6,
                                            AF_LOCAL, 1u);
#  else
  int32_t fbV6 =
      fb_net_addr_v6_only_status(mAddr.raw.family, AF_INET, AF_INET6, 0u, 0u);
#  endif
  if (fbV6 == 1 && fb_net_addr_is_inet6(mAddr.raw.family, AF_INET6)) {
    *aIsV4Mapped = IPv6ADDR_IS_V4MAPPED(&mAddr.inet6.ip);
  } else if (fbV6 == 2) {
    return NS_ERROR_NOT_AVAILABLE;
  } else {
    return NS_ERROR_UNEXPECTED;
  }
#else
  switch (mAddr.raw.family) {
    case AF_INET6:
      *aIsV4Mapped = IPv6ADDR_IS_V4MAPPED(&mAddr.inet6.ip);
      break;
    case AF_INET:
#if defined(XP_UNIX)
    case AF_LOCAL:
#endif
      // only for IPv6
      return NS_ERROR_NOT_AVAILABLE;
    default:
      return NS_ERROR_UNEXPECTED;
  }
#endif

  return NS_OK;
}

NS_IMETHODIMP nsNetAddr::GetNetAddr(NetAddr* aResult) {
  *aResult = mAddr;
  return NS_OK;
}
