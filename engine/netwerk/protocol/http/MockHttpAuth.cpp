/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// HttpLog.h should generally be included first
#include "MockHttpAuth.h"

#include "HttpLog.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

NS_IMPL_ISUPPORTS(MockHttpAuth, nsIHttpAuthenticator)

NS_IMETHODIMP MockHttpAuth::ChallengeReceived(
    nsIHttpAuthenticableChannel* aChannel, const nsACString& aChallenge,
    bool aProxyAuth, nsISupports** aSessionState,
    nsISupports** aContinuationState, bool* aInvalidatesIdentity) {
  *aInvalidatesIdentity = false;
  return NS_OK;
}

NS_IMETHODIMP MockHttpAuth::GenerateCredentialsAsync(
    nsIHttpAuthenticableChannel* aChannel,
    nsIHttpAuthenticatorCallback* aCallback, const nsACString& aChallenge,
    bool aProxyAuth, const nsAString& aDomain, const nsAString& aUser,
    const nsAString& aPassword, nsISupports* aSessionState,
    nsISupports* aContinuationState, nsICancelable** aCancel) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP MockHttpAuth::GenerateCredentials(
    nsIHttpAuthenticableChannel* aChannel, const nsACString& aChallenge,
    bool aProxyAuth, const nsAString& aDomain, const nsAString& aUser,
    const nsAString& aPassword, nsISupports** aSessionState,
    nsISupports** aContinuationState, uint32_t* aFlags, nsACString& _retval) {
  _retval.Assign("moz_test_credentials");
  return NS_OK;
}

NS_IMETHODIMP MockHttpAuth::GetAuthFlags(uint32_t* aAuthFlags) {
#ifdef MOZ_FIREBLOOD_GECKO
  *aAuthFlags = fb_http_mha_merge_auth_flags(
      *aAuthFlags,
      static_cast<uint32_t>(nsIHttpAuthenticator::CONNECTION_BASED));
#else
  *aAuthFlags |= nsIHttpAuthenticator::CONNECTION_BASED;
#endif
  return NS_OK;
}

}  // namespace mozilla::net
