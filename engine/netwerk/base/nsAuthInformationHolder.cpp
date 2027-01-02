/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsAuthInformationHolder.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

NS_IMPL_ISUPPORTS(nsAuthInformationHolder, nsIAuthInformation)

NS_IMETHODIMP
nsAuthInformationHolder::GetFlags(uint32_t* aFlags) {
  *aFlags = mFlags;
  return NS_OK;
}

NS_IMETHODIMP
nsAuthInformationHolder::GetRealm(nsAString& aRealm) {
  aRealm = mRealm;
  return NS_OK;
}

NS_IMETHODIMP
nsAuthInformationHolder::GetAuthenticationScheme(nsACString& aScheme) {
  aScheme = mAuthType;
  return NS_OK;
}

NS_IMETHODIMP
nsAuthInformationHolder::GetUsername(nsAString& aUserName) {
  aUserName = mUser;
  return NS_OK;
}

NS_IMETHODIMP
nsAuthInformationHolder::SetUsername(const nsAString& aUserName) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_auth_can_set_username(mFlags, ONLY_PASSWORD)) mUser = aUserName;
#else
  if (!(mFlags & ONLY_PASSWORD)) mUser = aUserName;
#endif
  return NS_OK;
}

NS_IMETHODIMP
nsAuthInformationHolder::GetPassword(nsAString& aPassword) {
  aPassword = mPassword;
  return NS_OK;
}

NS_IMETHODIMP
nsAuthInformationHolder::SetPassword(const nsAString& aPassword) {
  mPassword = aPassword;
  return NS_OK;
}

NS_IMETHODIMP
nsAuthInformationHolder::GetDomain(nsAString& aDomain) {
  aDomain = mDomain;
  return NS_OK;
}

NS_IMETHODIMP
nsAuthInformationHolder::SetDomain(const nsAString& aDomain) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_auth_can_set_domain(mFlags, NEED_DOMAIN)) mDomain = aDomain;
#else
  if (mFlags & NEED_DOMAIN) mDomain = aDomain;
#endif
  return NS_OK;
}
