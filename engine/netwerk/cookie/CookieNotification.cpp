/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "CookieNotification.h"

#include "mozilla/dom/BrowsingContext.h"
#include "nsICookieNotification.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla::net {

NS_IMETHODIMP
CookieNotification::GetAction(nsICookieNotification::Action* aResult) {
  *aResult = mAction;
  return NS_OK;
}

NS_IMETHODIMP
CookieNotification::GetCookie(nsICookie** aResult) {
  NS_ENSURE_ARG_POINTER(aResult);

  *aResult = mCookie;
  NS_IF_ADDREF(*aResult);

  return NS_OK;
}

NS_IMETHODIMP CookieNotification::GetBaseDomain(nsACString& aBaseDomain) {
  aBaseDomain = mBaseDomain;

  return NS_OK;
}

NS_IMETHODIMP CookieNotification::GetIsThirdParty(bool* aResult) {
  NS_ENSURE_ARG_POINTER(aResult);

  *aResult = mIsThirdParty;
  return NS_OK;
}

NS_IMETHODIMP
CookieNotification::GetBatchDeletedCookies(nsIArray** aResult) {
  NS_ENSURE_ARG_POINTER(aResult);
#ifdef MOZ_FIREBLOOD_GECKO
  NS_ENSURE_TRUE(
      fb_cookie_notif_is_batch_deleted(
          static_cast<int32_t>(mAction),
          static_cast<int32_t>(nsICookieNotification::COOKIES_BATCH_DELETED)) !=
          0,
      NS_ERROR_NOT_AVAILABLE);
#else
  NS_ENSURE_TRUE(mAction == nsICookieNotification::COOKIES_BATCH_DELETED,
                 NS_ERROR_NOT_AVAILABLE);
#endif

  *aResult = mBatchDeletedCookies;
  NS_IF_ADDREF(*aResult);

  return NS_OK;
}

NS_IMETHODIMP
CookieNotification::GetBrowsingContextId(uint64_t* aResult) {
  *aResult = mBrowsingContextId;
  return NS_OK;
}

NS_IMETHODIMP
CookieNotification::GetBrowsingContext(dom::BrowsingContext** aResult) {
  *aResult = dom::BrowsingContext::Get(mBrowsingContextId).take();
  return NS_OK;
}

NS_IMETHODIMP
CookieNotification::GetOperationID(nsID& aOperationID) {
  if (!mOperationID) {
    return NS_ERROR_NOT_AVAILABLE;
  }
  aOperationID = *mOperationID;
  return NS_OK;
}

NS_IMPL_ISUPPORTS(CookieNotification, nsICookieNotification)

}  // namespace mozilla::net
