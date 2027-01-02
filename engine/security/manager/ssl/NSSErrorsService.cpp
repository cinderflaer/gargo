/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "NSSErrorsService.h"

#include "mozilla/BinarySearch.h"
#include "mozilla/intl/Localization.h"
#include "mozpkix/pkixnss.h"
#include "nsNSSComponent.h"
#include "nsPrintfCString.h"
#include "nsServiceManagerUtils.h"
#include "secerr.h"
#include "sslerr.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace psm {

#include "NSSErrorsFluentIds.inc"

static bool HasFluentMessage(const nsACString& aId) {
  size_t index;
  return BinarySearchIf(
      kKnownErrorMessageIds, 0, std::size(kKnownErrorMessageIds),
      [&aId](const char* aEntry) {
        return Compare(aId, nsDependentCString(aEntry));
      },
      &index);
}

static_assert(mozilla::pkix::ERROR_BASE ==
                  nsINSSErrorsService::MOZILLA_PKIX_ERROR_BASE,
              "MOZILLA_PKIX_ERROR_BASE and "
              "nsINSSErrorsService::MOZILLA_PKIX_ERROR_BASE do not match.");
static_assert(mozilla::pkix::ERROR_LIMIT ==
                  nsINSSErrorsService::MOZILLA_PKIX_ERROR_LIMIT,
              "MOZILLA_PKIX_ERROR_LIMIT and "
              "nsINSSErrorsService::MOZILLA_PKIX_ERROR_LIMIT do not match.");

static bool IsPSMError(PRErrorCode error) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_sec_is_psm_error(error, mozilla::pkix::ERROR_BASE,
                             mozilla::pkix::ERROR_LIMIT) == 1;
#else
  return (error >= mozilla::pkix::ERROR_BASE &&
          error < mozilla::pkix::ERROR_LIMIT);
#endif
}

NS_IMPL_ISUPPORTS(NSSErrorsService, nsINSSErrorsService)

NSSErrorsService::~NSSErrorsService() = default;

#define EXPECTED_SEC_ERROR_BASE (-0x2000)
#define EXPECTED_SSL_ERROR_BASE (-0x3000)

#if SEC_ERROR_BASE != EXPECTED_SEC_ERROR_BASE || \
    SSL_ERROR_BASE != EXPECTED_SSL_ERROR_BASE
#  error \
      "Unexpected change of error code numbers in lib NSS, please adjust the mapping code"
/*
 * Please ensure the NSS error codes are mapped into the positive range 0x1000
 * to 0xf000 Search for NS_ERROR_MODULE_SECURITY to ensure there are no
 * conflicts. The current code also assumes that NSS library error codes are
 * negative.
 */
#endif

bool IsNSSErrorCode(PRErrorCode code) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_sec_nerrs_is_nss_code(IS_SEC_ERROR(code) ? 1u : 0u,
                                  IS_SSL_ERROR(code) ? 1u : 0u,
                                  IsPSMError(code) ? 1u : 0u) != 0;
#else
  return IS_SEC_ERROR(code) || IS_SSL_ERROR(code) || IsPSMError(code);
#endif
}

nsresult GetXPCOMFromNSSError(PRErrorCode code) {
  if (!code) {
    MOZ_CRASH("Function failed without calling PR_GetError");
  }

  // The error codes within each module must be a 16 bit value.
  // For simplicity we use the positive value of the NSS code.
  return (nsresult)NS_ERROR_GENERATE_FAILURE(NS_ERROR_MODULE_SECURITY,
                                             -1 * code);
}

NS_IMETHODIMP
NSSErrorsService::IsNSSErrorCode(int32_t aNSPRCode, bool* _retval) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_nerrs_out_arg_ok(_retval ? 1u : 0u) == 0) {
#else
  if (!_retval) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  *_retval = mozilla::psm::IsNSSErrorCode(aNSPRCode);
  return NS_OK;
}

NS_IMETHODIMP
NSSErrorsService::GetXPCOMFromNSSError(int32_t aNSPRCode,
                                       nsresult* aXPCOMErrorCode) {
  if (!aXPCOMErrorCode) {
    return NS_ERROR_INVALID_ARG;
  }

  if (!mozilla::psm::IsNSSErrorCode(aNSPRCode)) {
    return NS_ERROR_INVALID_ARG;
  }

  *aXPCOMErrorCode = mozilla::psm::GetXPCOMFromNSSError(aNSPRCode);

  return NS_OK;
}

NS_IMETHODIMP
NSSErrorsService::GetErrorClass(nsresult aXPCOMErrorCode,
                                uint32_t* aErrorClass) {
  NS_ENSURE_ARG(aErrorClass);

  if (NS_ERROR_GET_MODULE(aXPCOMErrorCode) != NS_ERROR_MODULE_SECURITY ||
      NS_ERROR_GET_SEVERITY(aXPCOMErrorCode) != NS_ERROR_SEVERITY_ERROR) {
    return NS_ERROR_FAILURE;
  }

  int32_t aNSPRCode = -1 * NS_ERROR_GET_CODE(aXPCOMErrorCode);

  if (!mozilla::psm::IsNSSErrorCode(aNSPRCode)) {
    return NS_ERROR_FAILURE;
  }

  // All overridable errors are certificate errors.
  if (mozilla::psm::ErrorIsOverridable(aNSPRCode)) {
    *aErrorClass = ERROR_CLASS_BAD_CERT;
    return NS_OK;
  }
  // Some non-overridable errors are certificate errors.
  switch (aNSPRCode) {
    case SEC_ERROR_BAD_DER:
    case SEC_ERROR_BAD_SIGNATURE:
    case SEC_ERROR_CERT_NOT_IN_NAME_SPACE:
    case SEC_ERROR_EXTENSION_VALUE_INVALID:
    case SEC_ERROR_INADEQUATE_CERT_TYPE:
    case SEC_ERROR_INADEQUATE_KEY_USAGE:
    case SEC_ERROR_INVALID_KEY:
    case SEC_ERROR_PATH_LEN_CONSTRAINT_INVALID:
    case SEC_ERROR_REVOKED_CERTIFICATE:
    case SEC_ERROR_UNKNOWN_CRITICAL_EXTENSION:
    case SEC_ERROR_UNSUPPORTED_EC_POINT_FORM:
    case SEC_ERROR_UNSUPPORTED_ELLIPTIC_CURVE:
    case SEC_ERROR_UNSUPPORTED_KEYALG:
    case SEC_ERROR_UNTRUSTED_CERT:
    case SEC_ERROR_UNTRUSTED_ISSUER:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_INVALID_INTEGER_ENCODING:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_ISSUER_NO_LONGER_TRUSTED:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_KEY_PINNING_FAILURE:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_SIGNATURE_ALGORITHM_MISMATCH:
      *aErrorClass = ERROR_CLASS_BAD_CERT;
      return NS_OK;
    default:
      break;
  }

  // Otherwise, this must be a TLS error.
  *aErrorClass = ERROR_CLASS_SSL_PROTOCOL;
  return NS_OK;
}

NS_IMETHODIMP
NSSErrorsService::IsErrorOverridable(nsresult aXPCOMErrorCode, bool* _retval) {
  if (!_retval) {
    return NS_ERROR_INVALID_ARG;
  }

  if (NS_ERROR_GET_MODULE(aXPCOMErrorCode) != NS_ERROR_MODULE_SECURITY ||
      NS_ERROR_GET_SEVERITY(aXPCOMErrorCode) != NS_ERROR_SEVERITY_ERROR) {
    return NS_ERROR_FAILURE;
  }

  int32_t aNSPRCode = -1 * NS_ERROR_GET_CODE(aXPCOMErrorCode);

  if (!mozilla::psm::IsNSSErrorCode(aNSPRCode)) {
    return NS_ERROR_FAILURE;
  }

  *_retval = ErrorIsOverridable(aNSPRCode);
  return NS_OK;
}

bool ErrorIsOverridable(PRErrorCode code) {
  switch (code) {
    // Overridable errors.
    case SEC_ERROR_CA_CERT_INVALID:
    case SEC_ERROR_CERT_SIGNATURE_ALGORITHM_DISABLED:
    case SEC_ERROR_EXPIRED_CERTIFICATE:
    case SEC_ERROR_EXPIRED_ISSUER_CERTIFICATE:
    case SEC_ERROR_INVALID_TIME:
    case SEC_ERROR_UNKNOWN_ISSUER:
    case SSL_ERROR_BAD_CERT_DOMAIN:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_CA_CERT_USED_AS_END_ENTITY:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_EMPTY_ISSUER_NAME:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_INADEQUATE_KEY_SIZE:
    case mozilla::pkix::
        MOZILLA_PKIX_ERROR_INSUFFICIENT_CERTIFICATE_TRANSPARENCY:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_MITM_DETECTED:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_NOT_YET_VALID_CERTIFICATE:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_NOT_YET_VALID_ISSUER_CERTIFICATE:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_SELF_SIGNED_CERT:
    case mozilla::pkix::MOZILLA_PKIX_ERROR_V1_CERT_USED_AS_CA:
      return true;
    // Non-overridable errors.
    default:
      return false;
  }
}

static const char* getOverrideErrorStringName(PRErrorCode aErrorCode) {
  switch (aErrorCode) {
    case SSL_ERROR_SSL_DISABLED:
      return "psmerr-ssl-disabled";
    case SSL_ERROR_SSL2_DISABLED:
      return "psmerr-ssl2-disabled";
    case SEC_ERROR_REUSED_ISSUER_AND_SERIAL:
      return "psmerr-hostreusedissuerandserial";
    case mozilla::pkix::MOZILLA_PKIX_ERROR_MITM_DETECTED:
      return "psmerr-mitm-detected";
    default:
      return nullptr;
  }
}

mozilla::Result<PRErrorCode, nsresult> NSResultToPRErrorCode(
    nsresult aXPCOMErrorCode) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_nerrs_xpcom_module_ok(
          NS_ERROR_GET_MODULE(aXPCOMErrorCode) == NS_ERROR_MODULE_SECURITY ? 1u
                                                                           : 0u,
          NS_ERROR_GET_SEVERITY(aXPCOMErrorCode) == NS_ERROR_SEVERITY_ERROR
              ? 1u
              : 0u) == 0) {
    return Err(NS_ERROR_FAILURE);
  }

  PRErrorCode nsprCode = fb_sec_nerrs_negate_err_code(
      static_cast<uint32_t>(NS_ERROR_GET_CODE(aXPCOMErrorCode)));
#else
  if (NS_ERROR_GET_MODULE(aXPCOMErrorCode) != NS_ERROR_MODULE_SECURITY ||
      NS_ERROR_GET_SEVERITY(aXPCOMErrorCode) != NS_ERROR_SEVERITY_ERROR) {
    return Err(NS_ERROR_FAILURE);
  }

  PRErrorCode nsprCode = -1 * NS_ERROR_GET_CODE(aXPCOMErrorCode);
#endif

  if (!mozilla::psm::IsNSSErrorCode(nsprCode)) {
    return Err(NS_ERROR_FAILURE);
  }

  return nsprCode;
}

NS_IMETHODIMP
NSSErrorsService::GetErrorMessage(nsresult aXPCOMErrorCode,
                                  nsAString& aErrorMessage) {
  auto prErrorCode = NSResultToPRErrorCode(aXPCOMErrorCode);
#ifdef MOZ_FIREBLOOD_GECKO
  const int32_t fmtAct = fb_sec_nerrs_can_format_msg(
      prErrorCode.isOk() ? 1u : 0u, NS_IsMainThread() ? 1u : 0u);
  if (fmtAct == 1) {
    return prErrorCode.unwrapErr();
  }
  if (fmtAct == 2) {
    NS_WARNING(nsPrintfCString("Trying to GetErrorMessage for %" PRIx32
                               " off main thread",
                               static_cast<uint32_t>(aXPCOMErrorCode))
                   .get());
    return NS_ERROR_NOT_SAME_THREAD;
  }
#else
  if (!prErrorCode.isOk()) {
    return prErrorCode.unwrapErr();
  }

  if (!NS_IsMainThread()) {
    NS_WARNING(nsPrintfCString("Trying to GetErrorMessage for %" PRIx32
                               " off main thread",
                               static_cast<uint32_t>(aXPCOMErrorCode))
                   .get());
    return NS_ERROR_NOT_SAME_THREAD;
  }
#endif

  nsAutoCString l10nId;
  const char* overrideId = getOverrideErrorStringName(prErrorCode.unwrap());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_nerrs_is_valid_override(overrideId ? 1u : 0u) != 0) {
    l10nId.Assign(overrideId);
  } else {
    const char* errorName = PR_ErrorToName(prErrorCode.unwrap());
    if (fb_sec_nerrs_has_error_name(errorName ? 1u : 0u) == 0) {
      return NS_ERROR_FAILURE;
    }
    l10nId.Assign(errorName);
    ToLowerCase(l10nId);
    l10nId.ReplaceChar('_', '-');
  }

  if (fb_sec_nerrs_has_fluent_msg(HasFluentMessage(l10nId) ? 1u : 0u) == 0) {
    return NS_ERROR_FAILURE;
  }

  if (fb_sec_nerrs_should_init_l10n(mL10n ? 1u : 0u) != 0) {
    nsTArray<nsCString> resIds = {"toolkit/neterror/nsserrors.ftl"_ns};
    mL10n = intl::Localization::Create(resIds, true);
  }

  nsAutoCString msg;
  ErrorResult error;
  mL10n->FormatValueSync(l10nId, msg, error);
  if (fb_sec_nerrs_msg_valid(error.Failed() ? 1u : 0u,
                             msg.IsVoid() ? 1u : 0u) == 0) {
    if (error.Failed()) {
      return error.StealNSResult();
    }
    return NS_ERROR_FAILURE;
  }
#else
  if (overrideId) {
    l10nId.Assign(overrideId);
  } else {
    const char* errorName = PR_ErrorToName(prErrorCode.unwrap());
    if (!errorName) {
      return NS_ERROR_FAILURE;
    }
    l10nId.Assign(errorName);
    ToLowerCase(l10nId);
    l10nId.ReplaceChar('_', '-');
  }

  if (!HasFluentMessage(l10nId)) {
    return NS_ERROR_FAILURE;
  }

  if (!mL10n) {
    nsTArray<nsCString> resIds = {"toolkit/neterror/nsserrors.ftl"_ns};
    mL10n = intl::Localization::Create(resIds, true);
  }

  nsAutoCString msg;
  ErrorResult error;
  mL10n->FormatValueSync(l10nId, msg, error);
  if (error.Failed()) {
    return error.StealNSResult();
  }
  if (msg.IsVoid()) {
    return NS_ERROR_FAILURE;
  }
#endif

  CopyUTF8toUTF16(msg, aErrorMessage);
  return NS_OK;
}

NS_IMETHODIMP
NSSErrorsService::GetErrorName(nsresult aXPCOMErrorCode,
                               nsAString& aErrorName) {
  auto prErrorCode = NSResultToPRErrorCode(aXPCOMErrorCode);
  if (!prErrorCode.isOk()) {
    return prErrorCode.unwrapErr();
  }

  const char* idStr = PR_ErrorToName(prErrorCode.unwrap());
  if (!idStr) {
    return NS_ERROR_FAILURE;
  }

  aErrorName = NS_ConvertASCIItoUTF16(idStr);
  return NS_OK;
}

}  // namespace psm
}  // namespace mozilla
