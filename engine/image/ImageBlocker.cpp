/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ImageBlocker.h"

#include "mozilla/StaticPrefs_permissions.h"
#include "nsContentUtils.h"
#include "nsIPermissionManager.h"
#include "nsNetUtil.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::image;

NS_IMPL_ISUPPORTS(ImageBlocker, nsIContentPolicy)

NS_IMETHODIMP
ImageBlocker::ShouldLoad(nsIURI* aContentLocation, nsILoadInfo* aLoadInfo,
                         int16_t* aShouldLoad) {
  *aShouldLoad = nsIContentPolicy::ACCEPT;

#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_imbl_has_location(aContentLocation ? 1 : 0)) {
    // Bug 1720280: Ideally we should block the load, but to avoid a potential
    // null pointer deref, we return early in this case. Please note that
    // the ImageBlocker only applies about http/https loads anyway.
    return NS_OK;
  }

  if (!fb_gfx_imbl_is_image_type(
          nsContentUtils::IsImageType(aLoadInfo->GetExternalContentPolicyType())
              ? 1
              : 0)) {
    return NS_OK;
  }

  if (fb_gfx_imbl_should_block(
          ImageBlocker::ShouldBlock(aContentLocation) ? 1 : 0)) {
    NS_SetRequestBlockingReason(
        aLoadInfo, nsILoadInfo::BLOCKING_REASON_CONTENT_POLICY_CONTENT_BLOCKED);
    *aShouldLoad = nsIContentPolicy::REJECT_TYPE;
  }
#else
  if (!aContentLocation) {
    // Bug 1720280: Ideally we should block the load, but to avoid a potential
    // null pointer deref, we return early in this case. Please note that
    // the ImageBlocker only applies about http/https loads anyway.
    return NS_OK;
  }

  if (!nsContentUtils::IsImageType(aLoadInfo->GetExternalContentPolicyType())) {
    return NS_OK;
  }

  if (ImageBlocker::ShouldBlock(aContentLocation)) {
    NS_SetRequestBlockingReason(
        aLoadInfo, nsILoadInfo::BLOCKING_REASON_CONTENT_POLICY_CONTENT_BLOCKED);
    *aShouldLoad = nsIContentPolicy::REJECT_TYPE;
  }
#endif

  return NS_OK;
}

NS_IMETHODIMP
ImageBlocker::ShouldProcess(nsIURI* /*aContentLocation*/,
                            nsILoadInfo* /*aLoadInfo*/,
                            int16_t* aShouldProcess) {
  // We block images at load level already, so those should not end up here.
  *aShouldProcess = nsIContentPolicy::ACCEPT;
  return NS_OK;
}

/* static */
bool ImageBlocker::ShouldBlock(nsIURI* aContentLocation) {
  // Block loading images depending on the permissions.default.image pref.
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_imbl_pref_denies_image(
          static_cast<int32_t>(StaticPrefs::permissions_default_image()),
          static_cast<int32_t>(nsIPermissionManager::DENY_ACTION))) {
#else
  if (StaticPrefs::permissions_default_image() !=
      nsIPermissionManager::DENY_ACTION) {
#endif
    return false;
  }

  // we only want to check http, https
  // for chrome:// and resources and others, no need to check.
  return net::SchemeIsHttpOrHttps(aContentLocation);
}
