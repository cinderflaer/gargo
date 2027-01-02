/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/net/AltDataOutputStreamParent.h"

#include "mozilla/PerfStats.h"
#include "nsIAsyncOutputStream.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

NS_IMPL_ISUPPORTS0(AltDataOutputStreamParent)

AltDataOutputStreamParent::AltDataOutputStreamParent(nsIOutputStream* aStream)
    : mOutputStream(aStream), mStatus(NS_OK), mIPCOpen(true) {
  MOZ_ASSERT(NS_IsMainThread(), "Main thread only");
  PerfStats::RecordMeasurementStart(PerfStats::Metric::JSBC_IO_Write);
}

AltDataOutputStreamParent::~AltDataOutputStreamParent() {
  MOZ_ASSERT(NS_IsMainThread(), "Main thread only");
}

mozilla::ipc::IPCResult AltDataOutputStreamParent::RecvWriteData(
    const nsCString& data) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_adosp_status_failed(NS_FAILED(mStatus) ? 1u : 0u) != 0) {
    if (fb_http_adosp_ipc_open(mIPCOpen ? 1u : 0u) != 0) {
      (void)SendError(mStatus);
    }
    return IPC_OK();
  }
  nsresult rv;
  uint32_t n;
  if (fb_http_adosp_has_stream(mOutputStream ? 1u : 0u) != 0) {
    rv = mOutputStream->Write(data.BeginReading(), data.Length(), &n);
    MOZ_ASSERT(n == data.Length() || NS_FAILED(rv));
    if (fb_http_adosp_should_send_err(NS_FAILED(rv) ? 1u : 0u,
                                      mIPCOpen ? 1u : 0u) != 0) {
      (void)SendError(rv);
    }
  }
#else
  if (NS_FAILED(mStatus)) {
    if (mIPCOpen) {
      (void)SendError(mStatus);
    }
    return IPC_OK();
  }
  nsresult rv;
  uint32_t n;
  if (mOutputStream) {
    rv = mOutputStream->Write(data.BeginReading(), data.Length(), &n);
    MOZ_ASSERT(n == data.Length() || NS_FAILED(rv));
    if (NS_FAILED(rv) && mIPCOpen) {
      (void)SendError(rv);
    }
  }
#endif
  return IPC_OK();
}

mozilla::ipc::IPCResult AltDataOutputStreamParent::RecvClose(
    const nsresult& aStatus) {
  PerfStats::RecordMeasurementEnd(PerfStats::Metric::JSBC_IO_Write);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_adosp_status_failed(NS_FAILED(mStatus) ? 1u : 0u) != 0) {
    if (fb_http_adosp_ipc_open(mIPCOpen ? 1u : 0u) != 0) {
      (void)SendError(mStatus);
    }
    return IPC_OK();
  }

  if (fb_http_adosp_has_stream(mOutputStream ? 1u : 0u) == 0) {
    return IPC_OK();
  }

  nsCOMPtr<nsIAsyncOutputStream> asyncOutputStream =
      do_QueryInterface(mOutputStream);
  MOZ_ASSERT(asyncOutputStream);

  nsresult rv = asyncOutputStream->CloseWithStatus(aStatus);
  if (fb_http_adosp_should_send_err(NS_FAILED(rv) ? 1u : 0u,
                                    mIPCOpen ? 1u : 0u) != 0) {
    (void)SendError(rv);
  }
#else
  if (NS_FAILED(mStatus)) {
    if (mIPCOpen) {
      (void)SendError(mStatus);
    }
    return IPC_OK();
  }

  if (!mOutputStream) {
    return IPC_OK();
  }

  nsCOMPtr<nsIAsyncOutputStream> asyncOutputStream =
      do_QueryInterface(mOutputStream);
  MOZ_ASSERT(asyncOutputStream);

  nsresult rv = asyncOutputStream->CloseWithStatus(aStatus);
  if (NS_FAILED(rv) && mIPCOpen) {
    (void)SendError(rv);
  }
#endif

  mOutputStream = nullptr;
  return IPC_OK();
}

void AltDataOutputStreamParent::ActorDestroy(ActorDestroyReason aWhy) {
  mIPCOpen = false;
}

mozilla::ipc::IPCResult AltDataOutputStreamParent::RecvDeleteSelf() {
  mIPCOpen = false;
  (void)SendDeleteSelf();
  return IPC_OK();
}

}  // namespace net
}  // namespace mozilla
