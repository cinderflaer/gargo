/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsIconProtocolHandler.h"

#include "nsCOMPtr.h"
#include "nsCRT.h"
#include "nsContentUtils.h"
#include "nsIconChannel.h"
#include "nsIconURI.h"
#include "nsNetCID.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

///////////////////////////////////////////////////////////////////////////////

nsIconProtocolHandler::nsIconProtocolHandler() = default;

nsIconProtocolHandler::~nsIconProtocolHandler() = default;

NS_IMPL_ISUPPORTS(nsIconProtocolHandler, nsIProtocolHandler,
                  nsISupportsWeakReference)

///////////////////////////////////////////////////////////////////////////////
// nsIProtocolHandler methods:

NS_IMETHODIMP
nsIconProtocolHandler::GetScheme(nsACString& result) {
  result = "moz-icon";
  return NS_OK;
}

NS_IMETHODIMP
nsIconProtocolHandler::AllowPort(int32_t /*port*/, const char* /*scheme*/,
                                 bool* _retval) {
  // don't override anything.
  *_retval = false;
  return NS_OK;
}

NS_IMETHODIMP
nsIconProtocolHandler::NewChannel(nsIURI* aUrl, nsILoadInfo* aLoadInfo,
                                  nsIChannel** result) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_icph_is_image_type(
          nsContentUtils::IsImageType(aLoadInfo->GetExternalContentPolicyType())
              ? 1
              : 0)) {
    return NS_ERROR_CONTENT_BLOCKED;
  }

  nsIconChannel* channel = new nsIconChannel;
  if (!fb_gfx_icph_has_channel(channel ? 1 : 0)) {
    return NS_ERROR_OUT_OF_MEMORY;
  }
  NS_ADDREF(channel);

  nsresult rv = channel->Init(aUrl, aLoadInfo);
  if (fb_gfx_icph_init_failed(NS_FAILED(rv) ? 1 : 0)) {
    NS_RELEASE(channel);
    return rv;
  }
#else
  if (!nsContentUtils::IsImageType(aLoadInfo->GetExternalContentPolicyType())) {
    return NS_ERROR_CONTENT_BLOCKED;
  }

  nsIconChannel* channel = new nsIconChannel;
  if (!channel) {
    return NS_ERROR_OUT_OF_MEMORY;
  }
  NS_ADDREF(channel);

  nsresult rv = channel->Init(aUrl, aLoadInfo);
  if (NS_FAILED(rv)) {
    NS_RELEASE(channel);
    return rv;
  }
#endif

  *result = channel;
  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////
