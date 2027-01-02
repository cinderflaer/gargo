/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsNSSCertHelper.h"

#include "ScopedNSSTypes.h"
#include "mozilla/Assertions.h"
#include "mozilla/ClearOnShutdown.h"
#include "mozilla/ErrorResult.h"
#include "mozilla/Sprintf.h"
#include "mozilla/StaticPtr.h"
#include "mozilla/Utf8.h"
#include "mozilla/intl/Localization.h"
#include "mozilla/net/DNS.h"
#include "nsNSSCertificate.h"
#include "nsReadableUtils.h"
#include "nsThreadUtils.h"
#include "prerror.h"
#include "prnetdb.h"
#include "secder.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

static StaticRefPtr<intl::Localization> sPIPNSSLocalization;

nsresult GetPIPNSSString(const nsACString& aId,
                         const nsTArray<intl::FluentArg>& aArgs,
                         nsACString& aResult) {
  MOZ_ASSERT(NS_IsMainThread());
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_sec_nch_main_thread_ok(NS_IsMainThread() ? 1u : 0u)) {
    return NS_ERROR_NOT_SAME_THREAD;
  }
  const int32_t l10nAct = fb_sec_nch_l10n_action(
      sPIPNSSLocalization ? 1u : 0u,
      sPIPNSSLocalization
          ? 0u
          : (PastShutdownPhase(ShutdownPhase::XPCOMShutdownFinal) ? 1u : 0u));
  if (l10nAct == 1) {
    return NS_ERROR_NOT_AVAILABLE;
  }
  if (l10nAct == 2) {
    nsTArray<nsCString> resIds = {"security/pipnss/pipnss.ftl"_ns};
    sPIPNSSLocalization = intl::Localization::Create(resIds, true);
    ClearOnShutdown(&sPIPNSSLocalization);
  }
#else
  if (!NS_IsMainThread()) {
    return NS_ERROR_NOT_SAME_THREAD;
  }
  if (!sPIPNSSLocalization) {
    if (PastShutdownPhase(ShutdownPhase::XPCOMShutdownFinal)) {
      return NS_ERROR_NOT_AVAILABLE;
    }
    nsTArray<nsCString> resIds = {"security/pipnss/pipnss.ftl"_ns};
    sPIPNSSLocalization = intl::Localization::Create(resIds, true);
    ClearOnShutdown(&sPIPNSSLocalization);
  }
#endif
  RefPtr<intl::Localization> l10n = sPIPNSSLocalization.get();
  ErrorResult error;
  aResult.Truncate();
  l10n->FormatValueSync(aId, aArgs, aResult, error);
#ifdef MOZ_FIREBLOOD_GECKO
  const int32_t resState = fb_sec_nch_result_state(
      error.Failed() ? 1u : 0u, aResult.IsVoid() ? 1u : 0u);
  if (resState == 1) {
    return error.StealNSResult();
  }
  if (resState == 2) {
    return NS_ERROR_FAILURE;
  }
#else
  if (error.Failed()) {
    return error.StealNSResult();
  }
  if (aResult.IsVoid()) {
    return NS_ERROR_FAILURE;
  }
#endif
  return NS_OK;
}

nsresult GetPIPNSSString(const nsACString& aId,
                         const nsTArray<intl::FluentArg>& aArgs,
                         nsAString& aResult) {
  nsAutoCString result;
  nsresult rv = GetPIPNSSString(aId, aArgs, result);
  if (NS_FAILED(rv)) {
    return rv;
  }
  CopyUTF8toUTF16(result, aResult);
  return NS_OK;
}

nsresult GetPIPNSSString(const nsACString& aId, nsACString& aResult) {
  return GetPIPNSSString(aId, nsTArray<intl::FluentArg>(), aResult);
}

nsresult GetPIPNSSString(const nsACString& aId, nsAString& aResult) {
  return GetPIPNSSString(aId, nsTArray<intl::FluentArg>(), aResult);
}

void LossyUTF8ToUTF16(const char* str, uint32_t len,
                      /*out*/ nsAString& result) {
  auto span = Span(str, len);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_nch_use_utf8(IsUtf8(span) ? 1u : 0u)) {
#else
  if (IsUtf8(span)) {
#endif
    CopyUTF8toUTF16(span, result);
  } else {
    // Actually Latin1 despite ASCII in the legacy name
    CopyASCIItoUTF16(span, result);
  }
}
