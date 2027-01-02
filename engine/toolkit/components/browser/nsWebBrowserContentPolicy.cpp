/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsWebBrowserContentPolicy.h"
#include "nsIDocShell.h"
#include "nsCOMPtr.h"
#include "nsContentPolicyUtils.h"
#include "nsNetUtil.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

nsWebBrowserContentPolicy::nsWebBrowserContentPolicy() = default;

nsWebBrowserContentPolicy::~nsWebBrowserContentPolicy() = default;

NS_IMPL_ISUPPORTS(nsWebBrowserContentPolicy, nsIContentPolicy)

NS_IMETHODIMP
nsWebBrowserContentPolicy::ShouldLoad(nsIURI* aContentLocation,
                                      nsILoadInfo* aLoadInfo,
                                      int16_t* aShouldLoad) {
  MOZ_ASSERT(aShouldLoad, "Null out param");

  ExtContentPolicyType contentType = aLoadInfo->GetExternalContentPolicyType();

#ifdef MOZ_FIREBLOOD_GECKO
  *aShouldLoad = fb_media_wbcp_accept_val(nsIContentPolicy::ACCEPT);
#else
  *aShouldLoad = nsIContentPolicy::ACCEPT;
#endif

  nsCOMPtr<nsISupports> context = aLoadInfo->GetLoadingContext();
  nsIDocShell* shell = NS_CP_GetDocShellFromContext(context);
  /* We're going to dereference shell, so make sure it isn't null */
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_wbcp_has_shell(shell != nullptr ? 1 : 0) == 0) {
    return NS_OK;
  }
#else
  if (!shell) {
    return NS_OK;
  }
#endif

  nsresult rv;
  bool allowed = true;

#ifdef MOZ_FIREBLOOD_GECKO
  const int32_t policyClass = fb_media_wbcp_policy_class(
      static_cast<uint32_t>(contentType),
      static_cast<uint32_t>(ExtContentPolicy::TYPE_SUBDOCUMENT),
      static_cast<uint32_t>(ExtContentPolicy::TYPE_IMAGE),
      static_cast<uint32_t>(ExtContentPolicy::TYPE_IMAGESET));
  if (policyClass == 1) {
    rv = shell->GetAllowSubframes(&allowed);
  } else if (policyClass == 2) {
    rv = shell->GetAllowImages(&allowed);
  } else {
    return NS_OK;
  }

  if (fb_media_wbcp_should_reject(NS_SUCCEEDED(rv) ? 1 : 0, allowed ? 1 : 0) !=
      0) {
    NS_SetRequestBlockingReason(
        aLoadInfo, nsILoadInfo::BLOCKING_REASON_CONTENT_POLICY_WEB_BROWSER);
    *aShouldLoad = fb_media_wbcp_reject_val(nsIContentPolicy::REJECT_TYPE);
  }
#else
  switch (contentType) {
    case ExtContentPolicy::TYPE_SUBDOCUMENT:
      rv = shell->GetAllowSubframes(&allowed);
      break;
    case ExtContentPolicy::TYPE_IMAGE:
    case ExtContentPolicy::TYPE_IMAGESET:
      rv = shell->GetAllowImages(&allowed);
      break;
    default:
      return NS_OK;
  }

  if (NS_SUCCEEDED(rv) && !allowed) {
    NS_SetRequestBlockingReason(
        aLoadInfo, nsILoadInfo::BLOCKING_REASON_CONTENT_POLICY_WEB_BROWSER);
    *aShouldLoad = nsIContentPolicy::REJECT_TYPE;
  }
#endif
  return rv;
}

NS_IMETHODIMP
nsWebBrowserContentPolicy::ShouldProcess(nsIURI* aContentLocation,
                                         nsILoadInfo* aLoadInfo,
                                         int16_t* aShouldProcess) {
  MOZ_ASSERT(aShouldProcess, "Null out param");

#ifdef MOZ_FIREBLOOD_GECKO
  *aShouldProcess = fb_media_wbcp_accept_val(nsIContentPolicy::ACCEPT);
#else
  *aShouldProcess = nsIContentPolicy::ACCEPT;
#endif
  return NS_OK;
}
