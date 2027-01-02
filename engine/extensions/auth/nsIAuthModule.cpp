/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsIAuthModule.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif
#if defined(USE_SSPI)
#  include "nsAuthSSPI.h"
#else
#  include "nsAuthSambaNTLM.h"
#endif
#include "nsCRT.h"
#include "nsAuthGSSAPI.h"
#include "nsAuthSASL.h"
#include "nsNTLMAuthModule.h"
#include "nsNSSComponent.h"

// static
already_AddRefed<nsIAuthModule> nsIAuthModule::CreateInstance(
    const char* aType) {
  nsCOMPtr<nsIAuthModule> auth;
#ifdef MOZ_FIREBLOOD_GECKO
  const int32_t fb_am = aType ? fb_mod_auth_module_kind(
                                    reinterpret_cast<const uint8_t*>(aType),
                                    static_cast<uint64_t>(::strlen(aType)))
                              : 0;
  if (fb_am == 1) {
#else
  if (!nsCRT::strcmp(aType, "kerb-gss")) {
#endif
    auth = new nsAuthGSSAPI(PACKAGE_TYPE_KERBEROS);
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_am == 2) {
#else
  } else if (!nsCRT::strcmp(aType, "negotiate-gss")) {
#endif
    auth = new nsAuthGSSAPI(PACKAGE_TYPE_NEGOTIATE);
#if defined(USE_SSPI)
#  ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_am == 3) {
#  else
  } else if (!nsCRT::strcmp(aType, "negotiate-sspi")) {
#  endif
    auth = new nsAuthSSPI();
#  ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_am == 4) {
#  else
  } else if (!nsCRT::strcmp(aType, "kerb-sspi")) {
#  endif
    auth = new nsAuthSSPI(PACKAGE_TYPE_KERBEROS);
#  ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_am == 5) {
#  else
  } else if (!nsCRT::strcmp(aType, "sys-ntlm")) {
#  endif
    auth = new nsAuthSSPI(PACKAGE_TYPE_NTLM);
#elif !defined(XP_MACOSX)
#  ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_am == 5) {
#  else
  } else if (!nsCRT::strcmp(aType, "sys-ntlm")) {
#  endif
    RefPtr<nsAuthSambaNTLM> sambaAuth = new nsAuthSambaNTLM();

    nsresult rv = sambaAuth->SpawnNTLMAuthHelper();
    if (NS_FAILED(rv)) {
      // Failure here probably means that cached credentials were not available
      return nullptr;
    }

    auth = std::move(sambaAuth);
#endif
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_am == 6) {
#else
  } else if (!nsCRT::strcmp(aType, "sasl-gssapi")) {
#endif
    auth = new nsAuthSASL();
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_am == 7 && XRE_IsParentProcess() &&
             EnsureNSSInitializedChromeOrContent()) {
#else
  } else if (!nsCRT::strcmp(aType, "ntlm") && XRE_IsParentProcess() &&
             EnsureNSSInitializedChromeOrContent()) {
#endif
    RefPtr<nsNTLMAuthModule> ntlmAuth = new nsNTLMAuthModule();

    nsresult rv = ntlmAuth->InitTest();
    if (NS_FAILED(rv)) {
      return nullptr;
    }

    auth = std::move(ntlmAuth);
  } else {
    return nullptr;
  }

  return auth.forget();
}

mozilla::LazyLogModule gNegotiateLog("negotiateauth");
