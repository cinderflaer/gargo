/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// HttpLog.h should generally be included first
#include "SpeculativeTransaction.h"

#include "HTTPSRecordResolver.h"
#include "HttpLog.h"
#include "nsHttpConnectionMgr.h"
#include "nsHttpHandler.h"
#include "nsICachingChannel.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

SpeculativeTransaction::SpeculativeTransaction(
    nsHttpConnectionInfo* aConnInfo, nsIInterfaceRequestor* aCallbacks,
    uint32_t aCaps, std::function<void(nsresult)>&& aCallback,
    bool reportActivity)
    : NullHttpTransaction(aConnInfo, aCallbacks, aCaps, reportActivity),
      mCloseCallback(std::move(aCallback)) {}

SpeculativeTransaction::~SpeculativeTransaction() = default;

already_AddRefed<SpeculativeTransaction>
SpeculativeTransaction::CreateWithNewConnInfo(nsHttpConnectionInfo* aConnInfo) {
  RefPtr<SpeculativeTransaction> trans =
      new SpeculativeTransaction(aConnInfo, mCallbacks, mCaps);
  trans->mParallelSpeculativeConnectLimit = mParallelSpeculativeConnectLimit;
  trans->mIgnoreIdle = mIgnoreIdle;
  trans->mAllow1918 = mAllow1918;
  return trans.forget();
}

nsresult SpeculativeTransaction::FetchHTTPSRR() {
  LOG(("SpeculativeTransaction::FetchHTTPSRR [this=%p]", this));
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");

  mResolver = new HTTPSRecordResolver(this);
  nsCOMPtr<nsICancelable> dnsRequest;
  nsresult rv = mResolver->FetchHTTPSRRInternal(GetCurrentSerialEventTarget(),
                                                getter_AddRefs(dnsRequest));
  if (NS_FAILED(rv)) {
    mResolver->Close();
    mResolver = nullptr;
  }

  return rv;
}

nsresult SpeculativeTransaction::OnHTTPSRRAvailable(
    nsIDNSHTTPSSVCRecord* aHTTPSSVCRecord,
    nsISVCBRecord* aHighestPriorityRecord, const nsACString& aCname) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("SpeculativeTransaction::OnHTTPSRRAvailable [this=%p]", this));

  RefPtr<HTTPSRecordResolver> resolver = std::move(mResolver);

#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_http_spectx_has_rr(aHTTPSSVCRecord ? 1u : 0u,
                              aHighestPriorityRecord ? 1u : 0u)) {
#else
  if (!aHTTPSSVCRecord || !aHighestPriorityRecord) {
#endif
    gHttpHandler->ConnMgr()->DoSpeculativeConnection(this, false);
    return NS_OK;
  }

  RefPtr<nsHttpConnectionInfo> connInfo = ConnectionInfo();
  RefPtr<nsHttpConnectionInfo> newInfo =
      connInfo->CloneAndAdoptHTTPSSVCRecord(aHighestPriorityRecord);
  RefPtr<SpeculativeTransaction> newTrans = CreateWithNewConnInfo(newInfo);
  gHttpHandler->ConnMgr()->DoSpeculativeConnection(newTrans, false);
  return NS_OK;
}

nsresult SpeculativeTransaction::ReadSegments(nsAHttpSegmentReader* aReader,
                                              uint32_t aCount,
                                              uint32_t* aCountRead) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  mTriedToWrite = true;
  return NullHttpTransaction::ReadSegments(aReader, aCount, aCountRead);
}

void SpeculativeTransaction::Close(nsresult aReason) {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  LOG(("SpeculativeTransaction::Close %p aReason=%" PRIx32, this,
       static_cast<uint32_t>(aReason)));
  NullHttpTransaction::Close(aReason);
  if (mResolver) {
    mResolver->Close();
    mResolver = nullptr;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  aReason = static_cast<nsresult>(fb_http_spectx_norm_close_reason(
      static_cast<uint32_t>(aReason),
      static_cast<uint32_t>(NS_BASE_STREAM_CLOSED)));
  std::function<void(nsresult)> callback = std::move(mCloseCallback);
  if (callback) {
    callback(static_cast<nsresult>(fb_http_spectx_callback_reason(
        mTriedToWrite ? 1u : 0u, NS_FAILED(aReason) ? 1u : 0u,
        static_cast<uint32_t>(aReason),
        static_cast<uint32_t>(NS_ERROR_FAILURE))));
  }
#else
  if (aReason == NS_BASE_STREAM_CLOSED) {
    aReason = NS_OK;
  }
  std::function<void(nsresult)> callback = std::move(mCloseCallback);
  if (callback) {
    callback(mTriedToWrite || NS_FAILED(aReason) ? aReason : NS_ERROR_FAILURE);
  }
#endif
}

void SpeculativeTransaction::InvokeCallback() {
  MOZ_ASSERT(OnSocketThread(), "not on socket thread");
  std::function<void(nsresult)> callback = std::move(mCloseCallback);
  if (callback) {
    callback(NS_OK);
  }
}

}  // namespace net
}  // namespace mozilla
