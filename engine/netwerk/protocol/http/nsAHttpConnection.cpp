/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsAHttpConnection.h"

#include "mozilla/Components.h"
#include "nsSocketTransportService2.h"
#include "nsThreadUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

NS_IMPL_ADDREF(nsAHttpConnection)
NS_IMETHODIMP_(MozExternalRefCountType)
nsAHttpConnection::Release() {
  nsrefcnt count;
  MOZ_ASSERT(0 != mRefCnt, "dup release");
  count = --mRefCnt;
  NS_LOG_RELEASE(this, count, "nsAHttpConnection");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_aconn_release_action(static_cast<uint32_t>(count))) {
#else
  if (0 == count) {
#endif
    mRefCnt = 1; /* stablize */
    // it is essential that the connection be destroyed on the socket thread.
    DeleteSelfOnSocketThread();
    return 0;
  }
  return count;
}

NS_IMPL_QUERY_INTERFACE0(nsAHttpConnection)

nsAHttpConnection::~nsAHttpConnection() = default;

class DeleteAHttpConnection : public Runnable {
 public:
  explicit DeleteAHttpConnection(nsAHttpConnection* aConn)
      : Runnable("net::DeleteAHttpConnection"), mConn(aConn) {}

  NS_IMETHOD Run() override {
    delete mConn;
    return NS_OK;
  }

 private:
  nsAHttpConnection* mConn;
};

void nsAHttpConnection::DeleteSelfOnSocketThread() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_aconn_delete_inline(OnSocketThread() ? 1u : 0u)) {
#else
  if (OnSocketThread()) {
#endif
    delete this;
    return;
  }

  nsCOMPtr<nsIEventTarget> sts =
      mozilla::components::SocketTransport::Service();
  nsCOMPtr<nsIRunnable> event = new DeleteAHttpConnection(this);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_aconn_dispatch_failed(
          NS_FAILED(sts->Dispatch(event.forget(), NS_DISPATCH_NORMAL)) ? 1u
                                                                       : 0u)) {
    NS_WARNING("DeleteAHttpConnection dispatch failed");
  }
#else
  (void)NS_WARN_IF(
      NS_FAILED(sts->Dispatch(event.forget(), NS_DISPATCH_NORMAL)));
#endif
}

}  // namespace mozilla::net
