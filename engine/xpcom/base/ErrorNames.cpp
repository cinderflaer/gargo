/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/ErrorNames.h"

#include "MainThreadUtils.h"
#include "nsString.h"
#include "prerror.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

// Get the GetErrorNameInternal method
#include "ErrorNamesInternal.h"

namespace mozilla {

const char* GetStaticErrorName(nsresult rv) { return GetErrorNameInternal(rv); }

void GetErrorName(nsresult rv, nsACString& name) {
  const char* errorName = GetErrorNameInternal(rv);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_enm_has_static_name(errorName ? 1u : 0u) != 0u) {
    name.AssignASCII(errorName);
    return;
  }

  uint32_t modId = fb_xpcom_enm_get_module(static_cast<uint32_t>(rv));
  bool isSecurityError =
      fb_xpcom_enm_is_security_mod(modId, NS_ERROR_MODULE_SECURITY) != 0u;

  MOZ_ASSERT(isSecurityError);

  if (fb_xpcom_enm_is_succeeded(static_cast<uint32_t>(rv)) != 0u) {
    name.AssignLiteral("NS_ERROR_GENERATE_SUCCESS(");
  } else {
    name.AssignLiteral("NS_ERROR_GENERATE_FAILURE(");
  }

  if (isSecurityError) {
    name.AppendLiteral("NS_ERROR_MODULE_SECURITY");
  } else {
    name.AppendInt(modId);
  }

  name.AppendLiteral(", ");

  const char* nsprName = nullptr;
  if (fb_xpcom_enm_lookup_nspr(isSecurityError ? 1u : 0u,
                               NS_IsMainThread() ? 1u : 0u) != 0u) {
    PRErrorCode nsprCode = fb_xpcom_enm_neg_code(
        static_cast<PRErrorCode>(fb_xpcom_enm_get_code(static_cast<uint32_t>(rv))));
    nsprName = PR_ErrorToName(nsprCode);
    MOZ_ASSERT(nsprName);
  }

  if (fb_xpcom_enm_has_nspr_name(nsprName ? 1u : 0u) != 0u) {
    name.AppendASCII(nsprName);
  } else {
    name.AppendInt(fb_xpcom_enm_get_code(static_cast<uint32_t>(rv)));
  }
#else
  if (errorName) {
    name.AssignASCII(errorName);
    return;
  }

  bool isSecurityError = NS_ERROR_GET_MODULE(rv) == NS_ERROR_MODULE_SECURITY;

  // NS_ERROR_MODULE_SECURITY is the only module that is "allowed" to
  // synthesize nsresult error codes that are not listed in ErrorList.h. (The
  // NS_ERROR_MODULE_SECURITY error codes are synthesized from NSPR error
  // codes.)
  MOZ_ASSERT(isSecurityError);

  if (NS_SUCCEEDED(rv)) {
    name.AssignLiteral("NS_ERROR_GENERATE_SUCCESS(");
  } else {
    name.AssignLiteral("NS_ERROR_GENERATE_FAILURE(");
  }

  if (isSecurityError) {
    name.AppendLiteral("NS_ERROR_MODULE_SECURITY");
  } else {
    // This should never happen given the assertion above, so we don't bother
    // trying to print a symbolic name for the module here.
    name.AppendInt(NS_ERROR_GET_MODULE(rv));
  }

  name.AppendLiteral(", ");

  const char* nsprName = nullptr;
  if (isSecurityError && NS_IsMainThread()) {
    // Invert the logic from NSSErrorsService::GetXPCOMFromNSSError
    PRErrorCode nsprCode = -1 * static_cast<PRErrorCode>(NS_ERROR_GET_CODE(rv));
    nsprName = PR_ErrorToName(nsprCode);

    // All NSPR error codes defined by NSPR or NSS should have a name mapping.
    MOZ_ASSERT(nsprName);
  }

  if (nsprName) {
    name.AppendASCII(nsprName);
  } else {
    name.AppendInt(NS_ERROR_GET_CODE(rv));
  }
#endif

  name.AppendLiteral(")");
}

}  // namespace mozilla

nsCString format_as(nsresult aErr) {
  nsAutoCString name;
  mozilla::GetErrorName(aErr, name);
  return name;
}

extern "C" {

// This is an extern "C" binding for the GetErrorName method which is used by
// the nsresult rust bindings in xpcom/rust/nserror.
void Gecko_GetErrorName(nsresult aRv, nsACString& aName) {
  mozilla::GetErrorName(aRv, aName);
}
}
