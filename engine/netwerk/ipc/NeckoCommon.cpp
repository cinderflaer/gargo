/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "NeckoCommon.h"

#include "nsIInputStream.h"
#include "nsIMultiPartChannel.h"
#include "nsIParentChannel.h"
#include "nsStringStream.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

nsresult ForwardStreamListenerFunctions(nsTArray<StreamListenerFunction> aCalls,
                                        nsIStreamListener* aParent) {
  nsresult rv = NS_OK;
  for (auto& variant : aCalls) {
    variant.match(
        [&](OnStartRequestParams& aParams) {
          rv = aParent->OnStartRequest(aParams.request);
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_net_ncom_failed(NS_FAILED(rv) ? 1u : 0u) != 0) {
#else
          if (NS_FAILED(rv)) {
#endif
            aParams.request->Cancel(rv);
          }
        },
        [&](OnDataAvailableParams& aParams) {
          // Don't deliver OnDataAvailable if we've
          // already failed.
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_net_ncom_skip_data(NS_FAILED(rv) ? 1u : 0u) != 0) {
#else
          if (NS_FAILED(rv)) {
#endif
            return;
          }
          nsCOMPtr<nsIInputStream> stringStream;
          rv = NS_NewCStringInputStream(getter_AddRefs(stringStream),
                                        std::move(aParams.data));
          if (NS_SUCCEEDED(rv)) {
            rv = aParent->OnDataAvailable(aParams.request, stringStream,
                                          aParams.offset, aParams.count);
          }
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_net_ncom_failed(NS_FAILED(rv) ? 1u : 0u) != 0) {
#else
          if (NS_FAILED(rv)) {
#endif
            aParams.request->Cancel(rv);
          }
        },
        [&](OnStopRequestParams& aParams) {
#ifdef MOZ_FIREBLOOD_GECKO
          const nsresult st = static_cast<nsresult>(fb_net_ncom_pick_status(
              NS_SUCCEEDED(rv) ? 1u : 0u, static_cast<uint32_t>(aParams.status),
              static_cast<uint32_t>(rv)));
          aParent->OnStopRequest(aParams.request, st);
#else
          if (NS_SUCCEEDED(rv)) {
            aParent->OnStopRequest(aParams.request, aParams.status);
          } else {
            aParent->OnStopRequest(aParams.request, rv);
          }
#endif
          rv = NS_OK;
        },
        [&](OnAfterLastPartParams& aParams) {
          nsCOMPtr<nsIMultiPartChannelListener> multiListener =
              do_QueryInterface(aParent);
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_net_ncom_has_multi(multiListener ? 1u : 0u) != 0) {
            const nsresult st = static_cast<nsresult>(fb_net_ncom_pick_status(
                NS_SUCCEEDED(rv) ? 1u : 0u,
                static_cast<uint32_t>(aParams.status),
                static_cast<uint32_t>(rv)));
            multiListener->OnAfterLastPart(st);
          }
#else
          if (multiListener) {
            if (NS_SUCCEEDED(rv)) {
              multiListener->OnAfterLastPart(aParams.status);
            } else {
              multiListener->OnAfterLastPart(rv);
            }
          }
#endif
        });
  }
  return rv;
}

}  // namespace mozilla::net
