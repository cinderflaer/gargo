/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "InputStreamLengthHelper.h"

#include "mozilla/dom/WorkerCommon.h"
#include "nsIAsyncInputStream.h"
#include "nsIInputStream.h"
#include "nsNetCID.h"
#include "nsServiceManagerUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

namespace {

class AvailableEvent final : public Runnable {
 public:
  AvailableEvent(nsIInputStream* stream,
                 const std::function<void(int64_t aLength)>& aCallback)
      : Runnable("mozilla::AvailableEvent"),
        mStream(stream),
        mCallback(aCallback),
#ifdef MOZ_FIREBLOOD_GECKO
        mSize(fb_xpcom_islh_init_size()) {
#else
        mSize(-1) {
#endif
    mCallbackTarget = GetCurrentSerialEventTarget();
    MOZ_ASSERT(NS_IsMainThread());
  }

  NS_IMETHOD
  Run() override {
    // ping
    if (!NS_IsMainThread()) {
      uint64_t size = 0;
#ifdef MOZ_FIREBLOOD_GECKO
      if (NS_WARN_IF(fb_xpcom_islh2_run_avail_fail(
                         static_cast<uint32_t>(mStream->Available(&size))) !=
                     0)) {
#else
      if (NS_WARN_IF(NS_FAILED(mStream->Available(&size)))) {
#endif
        mSize = -1;
      } else {
#ifdef MOZ_FIREBLOOD_GECKO
        mSize = fb_xpcom_stream_avail_to_i64(size);
#else
        mSize = (int64_t)size;
#endif
      }

      mStream = nullptr;

      nsCOMPtr<nsIRunnable> self(this);  // overly cute
      mCallbackTarget->Dispatch(self.forget(), NS_DISPATCH_NORMAL);
      mCallbackTarget = nullptr;
      return NS_OK;
    }

    // pong
    std::function<void(int64_t aLength)> callback;
    callback.swap(mCallback);
    callback(mSize);
    return NS_OK;
  }

 private:
  nsCOMPtr<nsIInputStream> mStream;
  std::function<void(int64_t aLength)> mCallback;
  nsCOMPtr<nsIEventTarget> mCallbackTarget;

  int64_t mSize;
};

}  // namespace

/* static */
bool InputStreamLengthHelper::GetSyncLength(nsIInputStream* aStream,
                                            int64_t* aLength) {
  MOZ_ASSERT(aStream);
  MOZ_ASSERT(aLength);

  *aLength = -1;

  // Sync length access.
  nsCOMPtr<nsIInputStreamLength> streamLength = do_QueryInterface(aStream);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_islh_has_len_qi(streamLength ? 1u : 0u) != 0u) {
    int64_t length = fb_xpcom_islh_err_size();
    nsresult rv = streamLength->Length(&length);

    // All good!
    if (fb_xpcom_islh_is_ok(NS_SUCCEEDED(rv) ? 1u : 0u) != 0u) {
#else
  if (streamLength) {
    int64_t length = -1;
    nsresult rv = streamLength->Length(&length);

    // All good!
    if (NS_SUCCEEDED(rv)) {
#endif
      *aLength = length;
      return true;
    }

    // Already closed stream or an error occurred.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_stream_is_closed_or_err(
            static_cast<uint32_t>(rv),
            static_cast<uint32_t>(NS_BASE_STREAM_CLOSED),
            static_cast<uint32_t>(NS_ERROR_NOT_AVAILABLE),
            static_cast<uint32_t>(NS_BASE_STREAM_WOULD_BLOCK))) {
      return true;
    }
#else
    if (rv == NS_BASE_STREAM_CLOSED ||
        NS_WARN_IF(rv == NS_ERROR_NOT_AVAILABLE) ||
        NS_WARN_IF(rv != NS_BASE_STREAM_WOULD_BLOCK)) {
      return true;
    }
#endif
  }

  nsCOMPtr<nsIAsyncInputStreamLength> asyncStreamLength =
      do_QueryInterface(aStream);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_islh_has_async_len_qi(asyncStreamLength ? 1u : 0u) != 0u) {
#else
  if (asyncStreamLength) {
#endif
    // GetAsyncLength should be used.
    return false;
  }

  // We cannot calculate the length of an async stream.
  nsCOMPtr<nsIAsyncInputStream> asyncStream = do_QueryInterface(aStream);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_islh_has_async_qi(asyncStream ? 1u : 0u) != 0u) {
#else
  if (asyncStream) {
#endif
    return false;
  }

  // For main-thread only, we want to avoid calling ::Available() for blocking
  // streams.
  if (NS_IsMainThread()) {
    bool nonBlocking = false;
#ifdef MOZ_FIREBLOOD_GECKO
    if (NS_WARN_IF(fb_xpcom_islh2_mt_nb_fail(static_cast<uint32_t>(
                       aStream->IsNonBlocking(&nonBlocking))) != 0)) {
#else
    if (NS_WARN_IF(NS_FAILED(aStream->IsNonBlocking(&nonBlocking)))) {
#endif
      // Let's return -1. There is nothing else we can do here.
      return true;
    }

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_islh_is_blocking(nonBlocking ? 1u : 0u) != 0u) {
#else
    if (!nonBlocking) {
#endif
      return false;
    }
  }

  // Fallback using available().
  uint64_t available = 0;
  nsresult rv = aStream->Available(&available);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_islh2_avail_fail(static_cast<uint32_t>(rv)) != 0)) {
#else
  if (NS_WARN_IF(NS_FAILED(rv))) {
#endif
    // Let's return -1. There is nothing else we can do here.
    return true;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  *aLength = fb_xpcom_stream_avail_to_i64(available);
#else
  *aLength = (int64_t)available;
#endif
  return true;
}

/* static */
void InputStreamLengthHelper::GetAsyncLength(
    nsIInputStream* aStream,
    const std::function<void(int64_t aLength)>& aCallback) {
  MOZ_ASSERT(aStream);
  MOZ_ASSERT(aCallback);

  // We don't want to allow this class to be used on workers because we are not
  // using the correct Runnable types.
  MOZ_DIAGNOSTIC_ASSERT(NS_IsMainThread() ||
                        !dom::IsCurrentThreadRunningWorker());

  RefPtr<InputStreamLengthHelper> helper =
      new InputStreamLengthHelper(aStream, aCallback);

  // Let's be sure that we don't call ::Available() on main-thread.
  if (NS_IsMainThread()) {
    nsCOMPtr<nsIInputStreamLength> streamLength = do_QueryInterface(aStream);
    nsCOMPtr<nsIAsyncInputStreamLength> asyncStreamLength =
        do_QueryInterface(aStream);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_islh_need_bg_avail(streamLength ? 1u : 0u,
                                    asyncStreamLength ? 1u : 0u) != 0u) {
#else
    if (!streamLength && !asyncStreamLength) {
#endif
      // We cannot calculate the length of an async stream. We must fix the
      // caller if this happens.
#ifdef DEBUG
      nsCOMPtr<nsIAsyncInputStream> asyncStream = do_QueryInterface(aStream);
      MOZ_DIAGNOSTIC_ASSERT(!asyncStream);
#endif

      bool nonBlocking = false;
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_islh_is_blocking_ok(
              NS_SUCCEEDED(aStream->IsNonBlocking(&nonBlocking)) ? 1u : 0u,
              nonBlocking ? 1u : 0u) != 0u) {
#else
      if (NS_SUCCEEDED(aStream->IsNonBlocking(&nonBlocking)) && !nonBlocking) {
#endif
        nsCOMPtr<nsIEventTarget> target =
            do_GetService(NS_STREAMTRANSPORTSERVICE_CONTRACTID);
        MOZ_ASSERT(target);

        RefPtr event = MakeRefPtr<AvailableEvent>(aStream, aCallback);
        target->Dispatch(event.forget(), NS_DISPATCH_NORMAL);
        return;
      }
    }
  }

  // Let's go async in order to have similar behaviors for sync and async
  // nsIInputStreamLength implementations.
  GetCurrentSerialEventTarget()->Dispatch(helper, NS_DISPATCH_NORMAL);
}

InputStreamLengthHelper::InputStreamLengthHelper(
    nsIInputStream* aStream,
    const std::function<void(int64_t aLength)>& aCallback)
    : Runnable("InputStreamLengthHelper"),
      mStream(aStream),
      mCallback(aCallback) {
  MOZ_ASSERT(aStream);
  MOZ_ASSERT(aCallback);
}

InputStreamLengthHelper::~InputStreamLengthHelper() = default;

NS_IMETHODIMP
InputStreamLengthHelper::Run() {
  // Sync length access.
  nsCOMPtr<nsIInputStreamLength> streamLength = do_QueryInterface(mStream);
  if (streamLength) {
    int64_t length = -1;
    nsresult rv = streamLength->Length(&length);

    // All good!
    if (NS_SUCCEEDED(rv)) {
      ExecCallback(length);
      return NS_OK;
    }

    // Already closed stream or an error occurred.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_stream_is_closed_or_err(
            static_cast<uint32_t>(rv),
            static_cast<uint32_t>(NS_BASE_STREAM_CLOSED),
            static_cast<uint32_t>(NS_ERROR_NOT_AVAILABLE),
            static_cast<uint32_t>(NS_BASE_STREAM_WOULD_BLOCK))) {
      ExecCallback(-1);
      return NS_OK;
    }
#else
    if (rv == NS_BASE_STREAM_CLOSED ||
        NS_WARN_IF(rv == NS_ERROR_NOT_AVAILABLE) ||
        NS_WARN_IF(rv != NS_BASE_STREAM_WOULD_BLOCK)) {
      ExecCallback(-1);
      return NS_OK;
    }
#endif
  }

  // Async length access.
  nsCOMPtr<nsIAsyncInputStreamLength> asyncStreamLength =
      do_QueryInterface(mStream);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_islh2_has_async_len(asyncStreamLength ? 1 : 0) != 0) {
    nsresult rv =
        asyncStreamLength->AsyncLengthWait(this, GetCurrentSerialEventTarget());
    if (NS_WARN_IF(fb_xpcom_islh2_async_wait_fail(static_cast<uint32_t>(rv)) !=
                   0)) {
      ExecCallback(-1);
    }

    return NS_OK;
  }
#else
  if (asyncStreamLength) {
    nsresult rv =
        asyncStreamLength->AsyncLengthWait(this, GetCurrentSerialEventTarget());
    if (NS_WARN_IF(NS_FAILED(rv))) {
      ExecCallback(-1);
    }

    return NS_OK;
  }
#endif

  // Fallback using available().
  uint64_t available = 0;
  nsresult rv = mStream->Available(&available);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_islh_failed_rv(NS_FAILED(rv) ? 1u : 0u) != 0u)) {
#else
  if (NS_WARN_IF(NS_FAILED(rv))) {
#endif
    ExecCallback(-1);
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  ExecCallback(fb_xpcom_stream_avail_to_i64(available));
#else
  ExecCallback((int64_t)available);
#endif
  return NS_OK;
}

NS_IMETHODIMP
InputStreamLengthHelper::OnInputStreamLengthReady(
    nsIAsyncInputStreamLength* aStream, int64_t aLength) {
  ExecCallback(aLength);
  return NS_OK;
}

void InputStreamLengthHelper::ExecCallback(int64_t aLength) {
  MOZ_ASSERT(mCallback);

  std::function<void(int64_t aLength)> callback;
  callback.swap(mCallback);

  callback(aLength);
}

NS_IMPL_ISUPPORTS_INHERITED(InputStreamLengthHelper, Runnable,
                            nsIInputStreamLengthCallback)

}  // namespace mozilla
