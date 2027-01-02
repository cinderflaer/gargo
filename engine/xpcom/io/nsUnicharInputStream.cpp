/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsUnicharInputStream.h"

#include <fcntl.h>

#include "nsCRT.h"
#include "nsConverterInputStream.h"
#include "nsIInputStream.h"
#include "nsStreamUtils.h"
#include "nsString.h"
#include "nsTArray.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif
#if defined(XP_WIN)
#  include <io.h>
#else
#  include <unistd.h>
#endif

#define STRING_BUFFER_SIZE 8192

class StringUnicharInputStream final : public nsIUnicharInputStream {
 public:
  explicit StringUnicharInputStream(const nsAString& aString)
      : mString(aString), mPos(0), mLen(aString.Length()) {}

  NS_DECL_ISUPPORTS
  NS_DECL_NSIUNICHARINPUTSTREAM

  nsString mString;
  uint32_t mPos;
  uint32_t mLen;

 private:
  ~StringUnicharInputStream() = default;
};

NS_IMETHODIMP
StringUnicharInputStream::Read(char16_t* aBuf, uint32_t aCount,
                               uint32_t* aReadCount) {
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t amount = fb_xpcom_unichar_read_amt(mLen, mPos, aCount);
  if (fb_xpcom_ucis_zero_early_ret(amount, mPos, mLen) != 0u) {
    *aReadCount = 0;
    return NS_OK;
  }
  nsAString::const_iterator iter;
  mString.BeginReading(iter);
  const char16_t* us = iter.get();
#else
  if (mPos >= mLen) {
    *aReadCount = 0;
    return NS_OK;
  }
  nsAString::const_iterator iter;
  mString.BeginReading(iter);
  const char16_t* us = iter.get();
  uint32_t amount = mLen - mPos;
  if (amount > aCount) {
    amount = aCount;
  }
#endif
  memcpy(aBuf, us + mPos, sizeof(char16_t) * amount);
#ifdef MOZ_FIREBLOOD_GECKO
  mPos = fb_xpcom_ucis_add_pos(mPos, amount);
#else
  mPos += amount;
#endif
  *aReadCount = amount;
  return NS_OK;
}

NS_IMETHODIMP
StringUnicharInputStream::ReadSegments(nsWriteUnicharSegmentFun aWriter,
                                       void* aClosure, uint32_t aCount,
                                       uint32_t* aReadCount) {
  uint32_t bytesWritten;
  uint32_t totalBytesWritten = 0;

  nsresult rv;
  aCount = XPCOM_MIN<uint32_t>(mString.Length() - mPos, aCount);

  nsAString::const_iterator iter;
  mString.BeginReading(iter);

#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_xpcom_ucis_has_count(aCount) != 0u) {
    rv = aWriter(this, aClosure, iter.get() + mPos, totalBytesWritten, aCount,
                 &bytesWritten);

    if (fb_xpcom_ucis_writer_failed(NS_FAILED(rv) ? 1u : 0u) != 0u) {
      // don't propagate errors to the caller
      break;
    }

    aCount = fb_xpcom_ucis_sub_count(aCount, bytesWritten);
    totalBytesWritten = fb_xpcom_ucis_add_written(totalBytesWritten, bytesWritten);
    mPos = fb_xpcom_ucis_add_pos(mPos, bytesWritten);
  }
#else
  while (aCount) {
    rv = aWriter(this, aClosure, iter.get() + mPos, totalBytesWritten, aCount,
                 &bytesWritten);

    if (NS_FAILED(rv)) {
      // don't propagate errors to the caller
      break;
    }

    aCount -= bytesWritten;
    totalBytesWritten += bytesWritten;
    mPos += bytesWritten;
  }
#endif

  *aReadCount = totalBytesWritten;

  return NS_OK;
}

NS_IMETHODIMP
StringUnicharInputStream::ReadString(uint32_t aCount, nsAString& aString,
                                     uint32_t* aReadCount) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ucis_is_eof(mPos, mLen) != 0u) {
    *aReadCount = 0;
    return NS_OK;
  }
  uint32_t amount = fb_xpcom_unichar_read_amt(mLen, mPos, aCount);
#else
  if (mPos >= mLen) {
    *aReadCount = 0;
    return NS_OK;
  }
  uint32_t amount = mLen - mPos;
  if (amount > aCount) {
    amount = aCount;
  }
#endif
  aString = Substring(mString, mPos, amount);
  mPos += amount;
  *aReadCount = amount;
  return NS_OK;
}

nsresult StringUnicharInputStream::Close() {
#ifdef MOZ_FIREBLOOD_GECKO
  mPos = fb_xpcom_ucis_close_pos(mLen);
#else
  mPos = mLen;
#endif
  return NS_OK;
}

NS_IMPL_ISUPPORTS(StringUnicharInputStream, nsIUnicharInputStream)

//----------------------------------------------------------------------

nsresult NS_NewUnicharInputStream(nsIInputStream* aStreamToWrap,
                                  nsIUnicharInputStream** aResult) {
  *aResult = nullptr;

  // Create converter input stream
  RefPtr it = mozilla::MakeRefPtr<nsConverterInputStream>();
#ifdef MOZ_FIREBLOOD_GECKO
  nsresult rv = it->Init(aStreamToWrap, "UTF-8", fb_xpcom_ucis_buf_size(),
                         nsIConverterInputStream::ERRORS_ARE_FATAL);
  if (fb_xpcom_ucis_init_failed(NS_FAILED(rv) ? 1u : 0u) != 0u) {
#else
  nsresult rv = it->Init(aStreamToWrap, "UTF-8", STRING_BUFFER_SIZE,
                         nsIConverterInputStream::ERRORS_ARE_FATAL);
  if (NS_FAILED(rv)) {
#endif
    return rv;
  }

  it.forget(aResult);
  return NS_OK;
}
