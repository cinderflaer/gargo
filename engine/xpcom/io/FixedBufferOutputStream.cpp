/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FixedBufferOutputStream.h"

#include "mozilla/RefPtr.h"
#include "mozilla/StreamBufferSinkImpl.h"
#include "nsStreamUtils.h"
#include "nsString.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

FixedBufferOutputStream::FixedBufferOutputStream(
    UniquePtr<StreamBufferSink>&& aSink)
    : mSink(std::move(aSink)),
      mMutex("FixedBufferOutputStream::mMutex"),
      mOffset(0),
      mWriting(false),
      mClosed(false) {}

// static
RefPtr<FixedBufferOutputStream> FixedBufferOutputStream::Create(
    size_t aLength) {
  MOZ_ASSERT(aLength);

  return MakeRefPtr<FixedBufferOutputStream>(
      std::make_unique<BufferSink>(aLength));
}

// static
RefPtr<FixedBufferOutputStream> FixedBufferOutputStream::Create(
    size_t aLength, const mozilla::fallible_t&) {
  MOZ_ASSERT(aLength);

  auto sink = BufferSink::Alloc(aLength);

  if (NS_WARN_IF(!sink)) {
    return nullptr;
  }

  return MakeRefPtr<FixedBufferOutputStream>(std::move(sink));
}

// static
RefPtr<FixedBufferOutputStream> FixedBufferOutputStream::Create(
    mozilla::Span<char> aBuffer) {
  return MakeRefPtr<FixedBufferOutputStream>(
      std::make_unique<nsBorrowedSink>(aBuffer));
}

// static
RefPtr<FixedBufferOutputStream> FixedBufferOutputStream::Create(
    UniquePtr<StreamBufferSink>&& aSink) {
  return MakeRefPtr<FixedBufferOutputStream>(std::move(aSink));
}

nsDependentCSubstring FixedBufferOutputStream::WrittenData() {
  MutexAutoLock autoLock(mMutex);

  return mSink->Slice(mOffset);
}

NS_IMPL_ISUPPORTS(FixedBufferOutputStream, nsIOutputStream)

NS_IMETHODIMP
FixedBufferOutputStream::Close() {
  MutexAutoLock autoLock(mMutex);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_fixedbuf_is_writing(mWriting ? 1u : 0u) != 0u) {
#else
  if (mWriting) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }

  mClosed = true;

  return NS_OK;
}

NS_IMETHODIMP
FixedBufferOutputStream::Flush() { return NS_OK; }

NS_IMETHODIMP
FixedBufferOutputStream::StreamStatus() {
  MutexAutoLock autoLock(mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_fixedbuf_status_rv(
      mClosed ? 1u : 0u, static_cast<uint32_t>(NS_BASE_STREAM_CLOSED)));
#else
  return mClosed ? NS_BASE_STREAM_CLOSED : NS_OK;
#endif
}

NS_IMETHODIMP
FixedBufferOutputStream::Write(const char* aBuf, uint32_t aCount,
                               uint32_t* _retval) {
  return WriteSegments(NS_CopyBufferToSegment, const_cast<char*>(aBuf), aCount,
                       _retval);
}

NS_IMETHODIMP
FixedBufferOutputStream::WriteFrom(nsIInputStream* aFromStream, uint32_t aCount,
                                   uint32_t* _retval) {
  return WriteSegments(NS_CopyStreamToSegment, aFromStream, aCount, _retval);
}

NS_IMETHODIMP
FixedBufferOutputStream::WriteSegments(nsReadSegmentFun aReader, void* aClosure,
                                       uint32_t aCount, uint32_t* _retval) {
  MOZ_ASSERT(_retval);

  MutexAutoLock autoLock(mMutex);

  if (mWriting) {
    return NS_ERROR_NOT_AVAILABLE;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_fixedbuf_is_closed(mClosed ? 1u : 0u) != 0u) {
#else
  if (mClosed) {
#endif
    return NS_BASE_STREAM_CLOSED;
  }

  size_t length = mSink->Data().Length();
  size_t offset = mOffset;

  MOZ_ASSERT(length >= offset, "Bad stream state!");

#ifdef MOZ_FIREBLOOD_GECKO
  aCount = fb_xpcom_fixedbuf_clamp_write(static_cast<uint64_t>(length),
                                         static_cast<uint64_t>(offset), aCount);
  if (fb_xpcom_fixedbuf_need_zero_ret(aCount, static_cast<uint64_t>(length),
                                      static_cast<uint64_t>(offset)) != 0u) {
    *_retval = 0;
    return NS_OK;
  }
#else
  size_t maxCount = length - offset;
  if (maxCount == 0) {
    *_retval = 0;
    return NS_OK;
  }

  if (aCount > maxCount) {
    aCount = maxCount;
  }
#endif

  mWriting = true;

  nsresult rv;

  {
    MutexAutoUnlock autoUnlock(mMutex);

    rv = aReader(this, aClosure, mSink->Data().Elements() + offset, 0, aCount,
                 _retval);
  }

  mWriting = false;

  if (NS_SUCCEEDED(rv)) {
    MOZ_ASSERT(*_retval <= aCount,
               "Reader should not read more than we asked it to read!");
#ifdef MOZ_FIREBLOOD_GECKO
    mOffset = static_cast<size_t>(
        fb_xpcom_fixedbuf_add_offset(static_cast<uint64_t>(mOffset), *_retval));
#else
    mOffset += *_retval;
#endif
  }

  // As defined in nsIOutputStream.idl, do not pass reader func errors.
  return NS_OK;
}

NS_IMETHODIMP
FixedBufferOutputStream::IsNonBlocking(bool* _retval) {
  *_retval = true;
  return NS_OK;
}

}  // namespace mozilla
