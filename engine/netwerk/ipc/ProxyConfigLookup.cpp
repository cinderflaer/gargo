/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ProxyConfigLookup.h"

#include "mozilla/Components.h"
#include "nsContentUtils.h"
#include "nsICancelable.h"
#include "nsIChannel.h"
#include "nsIHttpChannelInternal.h"
#include "nsIProtocolProxyService.h"
#include "nsIProtocolProxyService2.h"
#include "nsNetUtil.h"
#include "nsThreadUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

// static
nsresult ProxyConfigLookup::Create(
    std::function<void(nsIProxyInfo*, nsresult)>&& aCallback, nsIURI* aURI,
    uint32_t aProxyResolveFlags, bool aIsTRRServiceChannel,
    nsICancelable** aLookupCancellable) {
  MOZ_ASSERT(NS_IsMainThread());

  RefPtr<ProxyConfigLookup> lookUp = new ProxyConfigLookup(
      std::move(aCallback), aURI, aProxyResolveFlags, aIsTRRServiceChannel);
  return lookUp->DoProxyResolve(aLookupCancellable);
}

ProxyConfigLookup::ProxyConfigLookup(
    std::function<void(nsIProxyInfo*, nsresult)>&& aCallback, nsIURI* aURI,
    uint32_t aProxyResolveFlags, bool aIsTRRServiceChannel)
    : mCallback(std::move(aCallback)),
      mURI(aURI),
      mProxyResolveFlags(aProxyResolveFlags),
      mIsTRRServiceChannel(aIsTRRServiceChannel) {}

ProxyConfigLookup::~ProxyConfigLookup() = default;

nsresult ProxyConfigLookup::DoProxyResolve(nsICancelable** aLookupCancellable) {
  nsresult rv;
  nsCOMPtr<nsIChannel> channel;
  rv = NS_NewChannel(getter_AddRefs(channel), mURI,
                     nsContentUtils::GetSystemPrincipal(),
                     nsILoadInfo::SEC_ALLOW_CROSS_ORIGIN_SEC_CONTEXT_IS_NULL,
                     nsIContentPolicy::TYPE_OTHER);
  if (NS_FAILED(rv)) {
    return rv;
  }

  // The real requester is a TRRServiceChannel, which can't be handed to the
  // proxy service because it doesn't live on the main thread. Propagate the
  // flag onto this stand-in channel so that proxy filters see DoH traffic for
  // what it is; IPPChannelFilter relies on it to keep DoH out of the IP
  // Protection tunnel.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_pcl_is_trr_channel(mIsTRRServiceChannel ? 1u : 0u) != 0) {
    nsCOMPtr<nsIHttpChannelInternal> internal = do_QueryInterface(channel);
    if (fb_net_pcl_has_http_internal(internal ? 1u : 0u) != 0) {
      (void)internal->SetIsTRRServiceChannel(true);
    }
  }
#else
  if (mIsTRRServiceChannel) {
    if (nsCOMPtr<nsIHttpChannelInternal> internal =
            do_QueryInterface(channel)) {
      (void)internal->SetIsTRRServiceChannel(true);
    }
  }
#endif

  nsCOMPtr<nsIProtocolProxyService> pps;
  pps = mozilla::components::ProtocolProxy::Service(&rv);
  if (NS_FAILED(rv)) {
    return rv;
  }

  // using the nsIProtocolProxyService2 allows a minor performance
  // optimization, but if an add-on has only provided the original interface
  // then it is ok to use that version.
  nsCOMPtr<nsICancelable> proxyRequest;
  nsCOMPtr<nsIProtocolProxyService2> pps2 = do_QueryInterface(pps);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_pcl_use_pps2(pps2 ? 1u : 0u) != 0) {
#else
  if (pps2) {
#endif
    rv = pps2->AsyncResolve2(channel, mProxyResolveFlags, this, nullptr,
                             getter_AddRefs(proxyRequest));
  } else {
    rv = pps->AsyncResolve(channel, mProxyResolveFlags, this, nullptr,
                           getter_AddRefs(proxyRequest));
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_pcl_has_out_cancel(aLookupCancellable ? 1u : 0u) != 0) {
#else
  if (aLookupCancellable) {
#endif
    proxyRequest.forget(aLookupCancellable);
  }

  return rv;
}

NS_IMETHODIMP ProxyConfigLookup::OnProxyAvailable(nsICancelable* aRequest,
                                                  nsIChannel* aChannel,
                                                  nsIProxyInfo* aProxyinfo,
                                                  nsresult aResult) {
  mCallback(aProxyinfo, aResult);
  return NS_OK;
}

NS_IMPL_ISUPPORTS(ProxyConfigLookup, nsIProtocolProxyCallback)

}  // namespace net
}  // namespace mozilla
