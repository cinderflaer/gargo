/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsAboutBlank.h"

#include "nsContentUtils.h"
#include "nsIChannel.h"
#include "nsNetUtil.h"
#include "nsStringStream.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ISUPPORTS(nsAboutBlank, nsIAboutModule)

NS_IMETHODIMP
nsAboutBlank::NewChannel(nsIURI* aURI, nsILoadInfo* aLoadInfo,
                         nsIChannel** result) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_abtbl_has_uri(aURI ? 1u : 0u)) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  NS_ENSURE_ARG_POINTER(aURI);
#endif

  nsCOMPtr<nsIInputStream> in;
  nsresult rv = NS_NewCStringInputStream(getter_AddRefs(in), ""_ns);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_abtbl_step_ok(NS_FAILED(rv) ? 1u : 0u)) return rv;
#else
  if (NS_FAILED(rv)) return rv;
#endif

  nsCOMPtr<nsIChannel> channel;
  rv = NS_NewInputStreamChannelInternal(getter_AddRefs(channel), aURI,
                                        in.forget(), "text/html"_ns, "utf-8"_ns,
                                        aLoadInfo);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_abtbl_step_ok(NS_FAILED(rv) ? 1u : 0u)) return rv;
#else
  if (NS_FAILED(rv)) return rv;
#endif

  channel.forget(result);
  return rv;
}

NS_IMETHODIMP
nsAboutBlank::GetURIFlags(nsIURI* aURI, uint32_t* result) {
  // NOTE: As `about:blank` is `NS_IsContentAccessibleAboutURI`, it can load in
  // content processes without any process-selection flags.
#ifdef MOZ_FIREBLOOD_GECKO
  *result = fb_net_abtbl_uri_flags(
      static_cast<uint32_t>(nsIAboutModule::URI_SAFE_FOR_UNTRUSTED_CONTENT),
      static_cast<uint32_t>(nsIAboutModule::MAKE_LINKABLE),
      static_cast<uint32_t>(nsIAboutModule::HIDE_FROM_ABOUTABOUT));
#else
  *result = nsIAboutModule::URI_SAFE_FOR_UNTRUSTED_CONTENT |
            nsIAboutModule::MAKE_LINKABLE |
            nsIAboutModule::HIDE_FROM_ABOUTABOUT;
#endif
  return NS_OK;
}

NS_IMETHODIMP
nsAboutBlank::GetChromeURI(nsIURI* aURI, nsIURI** chromeURI) {
  return NS_ERROR_ILLEGAL_VALUE;
}

nsresult nsAboutBlank::Create(REFNSIID aIID, void** aResult) {
  RefPtr<nsAboutBlank> about = new nsAboutBlank();
  return about->QueryInterface(aIID, aResult);
}

////////////////////////////////////////////////////////////////////////////////
