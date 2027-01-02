/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/uniffi/Call.h"
#include "mozilla/uniffi/ResultPromise.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::uniffi {

void ResultPromise::Init(const dom::GlobalObject& aGlobal,
                         ErrorResult& aError) {
  nsCOMPtr<nsIGlobalObject> xpcomGlobal =
      do_QueryInterface(aGlobal.GetAsSupports());
  RefPtr<dom::Promise> promise = dom::Promise::Create(xpcomGlobal, aError);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_rprm_error_failed(aError.Failed() ? 1 : 0) != 0) {
    return;
  }
#else
  if (aError.Failed()) {
    return;
  }
#endif
  mPromise =
      new nsMainThreadPtrHolder<dom::Promise>("uniffi::ResultPromise", promise);
}

void ResultPromise::Complete(UniquePtr<UniffiCallHandlerBase> aHandler) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_rprm_has_promise(mPromise != nullptr ? 1 : 0) != 0);
  if (fb_media_rprm_has_handler(aHandler != nullptr ? 1 : 0) == 0) {
    RejectWithUnexpectedError();
    return;
  }
#else
  MOZ_ASSERT(mPromise);
#endif
  NS_DispatchToMainThread(NS_NewRunnableFunction(
      "uniffi::ResultPromise::Complete",
      [promise = mPromise, handler = std::move(aHandler)]() {
        dom::AutoEntryScript aes(promise->GetGlobalObject(),
                                 "uniffi::ResultPromise::Complete");
        dom::RootedDictionary<dom::UniFFIScaffoldingCallResult> returnValue(
            aes.cx());

        ErrorResult error;
        handler->LiftCallResult(aes.cx(), returnValue, error);
        error.WouldReportJSException();
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_media_rprm_should_reject(error.Failed() ? 1 : 0) != 0) {
          promise->MaybeReject(std::move(error));
        } else {
          promise->MaybeResolve(returnValue);
        }
#else
        if (error.Failed()) {
          promise->MaybeReject(std::move(error));
        } else {
          promise->MaybeResolve(returnValue);
        }
#endif
      }));
}

void ResultPromise::RejectWithUnexpectedError() {
  MOZ_ASSERT(mPromise);
  NS_DispatchToMainThread(NS_NewRunnableFunction(
      "uniffi::ResultPromise::RejectWithUnexpectedError", [promise = mPromise] {
        promise->MaybeRejectWithUnknownError(
            "UniFFI Unexpected Internal Error");
      }));
}

}  // namespace mozilla::uniffi
