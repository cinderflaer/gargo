/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsCRT.h"
#include "nsComponentManagerUtils.h"
#include "nsISupportsImpl.h"
#include "nsCheckSummedOutputStream.h"
#include "crc32c.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

////////////////////////////////////////////////////////////////////////////////
// nsCheckSummedOutputStream

NS_IMPL_ISUPPORTS_INHERITED(nsCheckSummedOutputStream, nsBufferedOutputStream,
                            nsISafeOutputStream)

NS_IMETHODIMP
nsCheckSummedOutputStream::Init(nsIOutputStream* stream, uint32_t bufferSize) {
  nsresult rv;
  mHash = do_CreateInstance(NS_CRYPTO_HASH_CONTRACTID, &rv);
  NS_ENSURE_SUCCESS(rv, rv);

  rv = mHash->Init(nsICryptoHash::MD5);
  NS_ENSURE_SUCCESS(rv, rv);

  return nsBufferedOutputStream::Init(stream, bufferSize);
}

NS_IMETHODIMP
nsCheckSummedOutputStream::Finish() {
  nsresult rv = mHash->Finish(false, mCheckSum);
  NS_ENSURE_SUCCESS(rv, rv);

  uint32_t written;
  rv = nsBufferedOutputStream::Write(
      reinterpret_cast<const char*>(mCheckSum.BeginReading()),
      mCheckSum.Length(), &written);
#ifdef MOZ_FIREBLOOD_GECKO
  NS_ASSERTION(fb_media_csum_match_len(
                   written, static_cast<uint32_t>(mCheckSum.Length())) != 0,
               "Error writing stream checksum");
#else
  NS_ASSERTION(written == mCheckSum.Length(), "Error writing stream checksum");
#endif
  NS_ENSURE_SUCCESS(rv, rv);

  return nsBufferedOutputStream::Finish();
}

NS_IMETHODIMP
nsCheckSummedOutputStream::Write(const char* buf, uint32_t count,
                                 uint32_t* result) {
  nsresult rv = mHash->Update(reinterpret_cast<const uint8_t*>(buf), count);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_csum_buf_ok(NS_SUCCEEDED(rv) ? 1 : 0) == 0) {
    return rv;
  }
#else
  NS_ENSURE_SUCCESS(rv, rv);
#endif

  return nsBufferedOutputStream::Write(buf, count, result);
}

////////////////////////////////////////////////////////////////////////////////
// nsCrc32CheckSumedOutputStream
NS_IMPL_ISUPPORTS_INHERITED(nsCrc32CheckSumedOutputStream,
                            nsBufferedOutputStream, nsISafeOutputStream)

NS_IMETHODIMP
nsCrc32CheckSumedOutputStream::Init(nsIOutputStream* stream,
                                    uint32_t bufferSize) {
#ifdef MOZ_FIREBLOOD_GECKO
  mCheckSum = fb_media_csum_init_crc();
#else
  mCheckSum = ~0;
#endif

  return nsBufferedOutputStream::Init(stream, bufferSize);
}

NS_IMETHODIMP
nsCrc32CheckSumedOutputStream::Finish() {
  uint32_t written;
  nsresult rv = nsBufferedOutputStream::Write(
      reinterpret_cast<const char*>(&mCheckSum), sizeof(mCheckSum), &written);
#ifdef MOZ_FIREBLOOD_GECKO
  NS_ASSERTION(fb_media_csum_match_crc_sz(
                   written, static_cast<uint32_t>(sizeof(mCheckSum))) != 0,
               "Error writing stream checksum");
#else
  NS_ASSERTION(written == sizeof(mCheckSum), "Error writing stream checksum");
#endif
  NS_ENSURE_SUCCESS(rv, rv);

  return nsBufferedOutputStream::Finish();
}

NS_IMETHODIMP
nsCrc32CheckSumedOutputStream::Write(const char* buf, uint32_t count,
                                     uint32_t* result) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_csum_has_count(count) != 0) {
    mCheckSum =
        ComputeCrc32c(mCheckSum, reinterpret_cast<const uint8_t*>(buf), count);
  }
#else
  mCheckSum =
      ComputeCrc32c(mCheckSum, reinterpret_cast<const uint8_t*>(buf), count);
#endif

  return nsBufferedOutputStream::Write(buf, count, result);
}

////////////////////////////////////////////////////////////////////////////////
