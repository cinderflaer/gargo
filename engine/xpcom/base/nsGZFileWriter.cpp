/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsGZFileWriter.h"

#include "mozilla/ScopeExit.h"
#include "nsIFile.h"
#include "nsString.h"
#include "zlib.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#ifdef XP_WIN
#  include <io.h>
#  define _dup dup
#else
#  include <unistd.h>
#endif

nsGZFileWriter::nsGZFileWriter()
    : mInitialized(false), mFinished(false), mGZFile(nullptr) {
  mZStream.avail_out = sizeof(mBuffer);
  mZStream.next_out = mBuffer;
}

nsGZFileWriter::~nsGZFileWriter() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_gz_should_close(mInitialized ? 1u : 0u, mFinished ? 1u : 0u) != 0u) {
#else
  if (mInitialized && !mFinished) {
#endif
    Finish();
  }
}

nsresult nsGZFileWriter::Init(nsIFile* aFile) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(!fb_xpcom_gz_state_ok(mInitialized, mFinished, 0))) {
#else
  if (NS_WARN_IF(mInitialized) || NS_WARN_IF(mFinished)) {
#endif
    return NS_ERROR_FAILURE;
  }

  // Get a FILE out of our nsIFile.  Convert that into a file descriptor which
  // gzip can own.  Then close our FILE, leaving only gzip's fd open.

  FILE* file;
  nsresult rv = aFile->OpenANSIFileDesc("wb", &file);
  if (NS_WARN_IF(NS_FAILED(rv))) {
    return rv;
  }
  return InitANSIFileDesc(file);
}

nsresult nsGZFileWriter::InitANSIFileDesc(FILE* aFile) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(!fb_xpcom_gz_state_ok(mInitialized, mFinished, 0))) {
#else
  if (NS_WARN_IF(mInitialized) || NS_WARN_IF(mFinished)) {
#endif
    return NS_ERROR_FAILURE;
  }

  int err = deflateInit2(&mZStream, Z_DEFAULT_COMPRESSION, Z_DEFLATED,
                         MAX_WBITS + /* gzip encoding */ 16,
                         /* DEF_MEM_LEVEL */ 8, Z_DEFAULT_STRATEGY);
  if (err != Z_OK) {
    return NS_ERROR_FAILURE;
  }
  mGZFile = aFile;
  mInitialized = true;

  return NS_OK;
}

nsresult nsGZFileWriter::Write(const nsACString& aStr) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(!fb_xpcom_gz_state_ok(mInitialized, mFinished, 1))) {
#else
  if (NS_WARN_IF(!mInitialized) || NS_WARN_IF(mFinished)) {
#endif
    return NS_ERROR_FAILURE;
  }

  // gzwrite uses a return value of 0 to indicate failure.  Otherwise, it
  // returns the number of uncompressed bytes written.  To ensure we can
  // distinguish between success and failure, don't call gzwrite when we have 0
  // bytes to write.
  if (aStr.IsEmpty()) {
    return NS_OK;
  }

  mZStream.avail_in = aStr.Length();
  mZStream.next_in =
      reinterpret_cast<Bytef*>(const_cast<char*>(aStr.BeginReading()));

  auto cleanup = mozilla::MakeScopeExit([&] {
    mZStream.avail_in = 0;
    mZStream.next_in = nullptr;
  });
  auto onerror = mozilla::MakeScopeExit([&] {
    mFinished = true;
    fclose(mGZFile);
  });

  do {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_gz_out_full(mZStream.avail_out) != 0u) {
      if (fb_xpcom_gz_write_exact(fwrite(mBuffer, 1, sizeof(mBuffer), mGZFile),
                                  sizeof(mBuffer)) == 0u) {
#else
    if (mZStream.avail_out == 0) {
      if (fwrite(mBuffer, 1, sizeof(mBuffer), mGZFile) != sizeof(mBuffer)) {
#endif
        return NS_ERROR_FAILURE;
      }
      mZStream.avail_out = sizeof(mBuffer);
      mZStream.next_out = mBuffer;
    }
    int err = deflate(&mZStream, Z_NO_FLUSH);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_gz_is_stream_err(err, Z_STREAM_ERROR) != 0u) {
#else
    if (err == Z_STREAM_ERROR) {
#endif
      return NS_ERROR_FAILURE;
    }
  } while (mZStream.avail_in);

  onerror.release();
  return NS_OK;
}

nsresult nsGZFileWriter::Finish() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(!fb_xpcom_gz_state_ok(mInitialized, mFinished, 1))) {
#else
  if (NS_WARN_IF(!mInitialized) || NS_WARN_IF(mFinished)) {
#endif
    return NS_ERROR_FAILURE;
  }

  mZStream.avail_in = 0;
  mZStream.next_in = nullptr;

  auto cleanup = mozilla::MakeScopeExit([&] {
    mFinished = true;
    fclose(mGZFile);
  });

  int err;
  do {
    err = deflate(&mZStream, Z_FINISH);
    if (err == Z_STREAM_ERROR) {
      return NS_ERROR_FAILURE;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    size_t length =
        fb_xpcom_gz_bytes_pending(sizeof(mBuffer), mZStream.avail_out);
#else
    size_t length = sizeof(mBuffer) - mZStream.avail_out;
#endif
    if (fwrite(mBuffer, 1, length, mGZFile) != length) {
      return NS_ERROR_FAILURE;
    }
    mZStream.avail_out = sizeof(mBuffer);
    mZStream.next_out = mBuffer;
  } while (err != Z_STREAM_END);

  // Ignore errors from fclose; it's not like there's anything we can do about
  // it, at this point!
  return NS_OK;
}
