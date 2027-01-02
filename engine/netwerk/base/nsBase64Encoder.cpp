/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsBase64Encoder.h"

#include "mozilla/Base64.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ISUPPORTS(nsBase64Encoder, nsIOutputStream)

NS_IMETHODIMP
nsBase64Encoder::Close() { return NS_OK; }

NS_IMETHODIMP
nsBase64Encoder::Flush() { return NS_OK; }

NS_IMETHODIMP
nsBase64Encoder::StreamStatus() { return NS_OK; }

NS_IMETHODIMP
nsBase64Encoder::Write(const char* aBuf, uint32_t aCount, uint32_t* _retval) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_b64e_should_append(aCount)) {
    mData.Append(aBuf, aCount);
  }
#else
  mData.Append(aBuf, aCount);
#endif
  *_retval = aCount;
  return NS_OK;
}

NS_IMETHODIMP
nsBase64Encoder::WriteFrom(nsIInputStream* aStream, uint32_t aCount,
                           uint32_t* _retval) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsBase64Encoder::WriteSegments(nsReadSegmentFun aReader, void* aClosure,
                               uint32_t aCount, uint32_t* _retval) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsBase64Encoder::IsNonBlocking(bool* aNonBlocking) {
  *aNonBlocking = false;
  return NS_OK;
}

nsresult nsBase64Encoder::Finish(nsACString& result) {
  nsresult rv = mozilla::Base64Encode(mData, result);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_net_b64e_finish_truncate(NS_FAILED(rv) ? 1u : 0u)) {
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    return rv;
  }
#endif

  // Free unneeded memory and allow reusing the object
  mData.Truncate();
  return NS_OK;
}
