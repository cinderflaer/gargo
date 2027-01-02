/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsIOUtil.h"

#include "nsIInputStream.h"
#include "nsIOutputStream.h"
#include "nsStreamUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ISUPPORTS(nsIOUtil, nsIIOUtil)

NS_IMETHODIMP
nsIOUtil::InputStreamIsBuffered(nsIInputStream* aStream, bool* aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_iou_has_in_stream(aStream ? 1u : 0u) == 0u)) {
    return NS_ERROR_INVALID_ARG;
  }
  *aResult = NS_InputStreamIsBuffered(aStream);
  return static_cast<nsresult>(fb_xpcom_iou_in_ok());
#else
  if (NS_WARN_IF(!aStream)) {
    return NS_ERROR_INVALID_ARG;
  }
  *aResult = NS_InputStreamIsBuffered(aStream);
  return NS_OK;
#endif
}

NS_IMETHODIMP
nsIOUtil::OutputStreamIsBuffered(nsIOutputStream* aStream, bool* aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_iou_has_out_stream(aStream ? 1u : 0u) == 0u)) {
    return NS_ERROR_INVALID_ARG;
  }
  *aResult = NS_OutputStreamIsBuffered(aStream);
  return static_cast<nsresult>(fb_xpcom_iou_out_ok());
#else
  if (NS_WARN_IF(!aStream)) {
    return NS_ERROR_INVALID_ARG;
  }
  *aResult = NS_OutputStreamIsBuffered(aStream);
  return NS_OK;
#endif
}
