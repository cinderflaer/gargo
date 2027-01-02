/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ReplacedHttpResponse.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

NS_IMPL_ISUPPORTS(ReplacedHttpResponse, nsIReplacedHttpResponse)

NS_IMETHODIMP
ReplacedHttpResponse::Init() { return NS_OK; }

NS_IMETHODIMP
ReplacedHttpResponse::GetResponseStatus(uint32_t* aResponseStatus) {
  *aResponseStatus = mResponseStatus;
  return NS_OK;
}

NS_IMETHODIMP
ReplacedHttpResponse::SetResponseStatus(uint32_t aValue) {
  mResponseStatus = aValue;
  return NS_OK;
}

NS_IMETHODIMP
ReplacedHttpResponse::GetResponseStatusText(nsACString& aResponseStatusText) {
  aResponseStatusText.Assign(mResponseStatusText);
  return NS_OK;
}

NS_IMETHODIMP
ReplacedHttpResponse::SetResponseStatusText(
    const nsACString& aResponseStatusText) {
  mResponseStatusText.Assign(aResponseStatusText);
  return NS_OK;
}

NS_IMETHODIMP
ReplacedHttpResponse::GetResponseBody(nsACString& aResponseBody) {
  aResponseBody.Assign(mResponseBody);
  return NS_OK;
}

NS_IMETHODIMP
ReplacedHttpResponse::SetResponseBody(const nsACString& aResponseBody) {
  mResponseBody.Assign(aResponseBody);
  return NS_OK;
}

NS_IMETHODIMP
ReplacedHttpResponse::SetResponseHeader(const nsACString& header,
                                        const nsACString& value, bool merge) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_rhr_in_visit(static_cast<uint32_t>(mInVisitHeaders)) != 0) {
    return NS_ERROR_FAILURE;
  }
#else
  if (mInVisitHeaders) {
    return NS_ERROR_FAILURE;
  }
#endif
  return mResponseHeaders.SetHeader(header, value, merge,
                                    nsHttpHeaderArray::eVarietyResponse);
}

NS_IMETHODIMP
ReplacedHttpResponse::VisitResponseHeaders(nsIHttpHeaderVisitor* visitor) {
#ifdef MOZ_FIREBLOOD_GECKO
  mInVisitHeaders =
      fb_http_rhr_visit_next(static_cast<uint32_t>(mInVisitHeaders), 1);
  nsresult rv = mResponseHeaders.VisitHeaders(visitor);
  mInVisitHeaders =
      fb_http_rhr_visit_next(static_cast<uint32_t>(mInVisitHeaders), -1);
#else
  ++mInVisitHeaders;
  nsresult rv = mResponseHeaders.VisitHeaders(visitor);
  --mInVisitHeaders;
#endif
  return rv;
}
}  // namespace mozilla::net
