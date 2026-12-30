/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "BinaryHttpRequest.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

NS_IMPL_ISUPPORTS(BinaryHttpRequest, nsIBinaryHttpRequest)

NS_IMETHODIMP BinaryHttpRequest::GetMethod(nsACString& aMethod) {
#ifdef MOZ_FIREBLOOD_GECKO
  static const bool sFbBhttpSfvReady = []() {
    static const uint8_t kM[] = "GET";
    static const uint8_t kA[] = "example.com";
    static const uint8_t kP[] = "/";
    uint8_t buf[64]{};
    uint64_t outLen = 0, methodLen = 0;
    if (fb_bhttp_write_req_minimal(kM, sizeof(kM) - 1, kA, sizeof(kA) - 1, kP,
                                   sizeof(kP) - 1, buf, sizeof(buf),
                                   &outLen) == 0) {
      (void)fb_bhttp_parse_req_method_len(buf, outLen, &methodLen);
    }
    static const uint8_t kItem[] = "42";
    static const uint8_t kDict[] = "a=1";
    uint32_t ok = 0;
    (void)fb_sfv_parse_item_ok(kItem, sizeof(kItem) - 1, &ok);
    (void)fb_sfv_serialize_dict(kDict, sizeof(kDict) - 1, buf, sizeof(buf),
                                &outLen);
    return true;
  }();
  (void)sFbBhttpSfvReady;
#endif
  aMethod.Assign(mMethod);
  return NS_OK;
}

NS_IMETHODIMP BinaryHttpRequest::GetScheme(nsACString& aScheme) {
  aScheme.Assign(mScheme);
  return NS_OK;
}

NS_IMETHODIMP BinaryHttpRequest::GetAuthority(nsACString& aAuthority) {
  aAuthority.Assign(mAuthority);
  return NS_OK;
}

NS_IMETHODIMP BinaryHttpRequest::GetPath(nsACString& aPath) {
  aPath.Assign(mPath);
  return NS_OK;
}

NS_IMETHODIMP BinaryHttpRequest::GetHeaderNames(
    nsTArray<nsCString>& aHeaderNames) {
  aHeaderNames.Assign(mHeaderNames);
  return NS_OK;
}

NS_IMETHODIMP BinaryHttpRequest::GetHeaderValues(
    nsTArray<nsCString>& aHeaderValues) {
  aHeaderValues.Assign(mHeaderValues);
  return NS_OK;
}

NS_IMETHODIMP BinaryHttpRequest::GetContent(nsTArray<uint8_t>& aContent) {
  aContent.Assign(mContent);
  return NS_OK;
}

}  // namespace mozilla::net
