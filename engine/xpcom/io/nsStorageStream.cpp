/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/*
 * The storage stream provides an internal buffer that can be filled by a
 * client using a single output stream.  One or more independent input streams
 * can be created to read the data out non-destructively.  The implementation
 * uses a segmented buffer internally to avoid realloc'ing of large buffers,
 * with the attendant performance loss and heap fragmentation.
 */

#include "nsStorageStream.h"

#include "mozilla/Likely.h"
#include "mozilla/Logging.h"
#include "mozilla/MathAlgorithms.h"
#include "mozilla/Mutex.h"
#include "mozilla/ipc/InputStreamUtils.h"
#include "nsAlgorithm.h"
#include "nsCOMPtr.h"
#include "nsICloneableInputStream.h"
#include "nsIIPCSerializableInputStream.h"
#include "nsIInputStream.h"
#include "nsISeekableStream.h"
#include "nsSegmentedBuffer.h"
#include "nsStreamUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using mozilla::MutexAutoLock;
using mozilla::ipc::InputStreamParams;
using mozilla::ipc::StringInputStreamParams;

//
// Log module for StorageStream logging...
//
// To enable logging (see prlog.h for full details):
//
//    set MOZ_LOG=StorageStreamLog:5
//    set MOZ_LOG_FILE=storage.log
//
// This enables LogLevel::Debug level information and places all output in
// the file storage.log.
//
static mozilla::LazyLogModule sStorageStreamLog("nsStorageStream");
#ifdef LOG
#  undef LOG
#endif
#define LOG(args) MOZ_LOG(sStorageStreamLog, mozilla::LogLevel::Debug, args)

nsStorageStream::nsStorageStream() {
  LOG(("Creating nsStorageStream [%p].\n", this));
}

nsStorageStream::~nsStorageStream() { delete mSegmentedBuffer; }

NS_IMPL_ISUPPORTS(nsStorageStream, nsIStorageStream, nsIOutputStream)

NS_IMETHODIMP
nsStorageStream::Init(uint32_t aSegmentSize, uint32_t aMaxSize) {
  MutexAutoLock lock(mMutex);
  mSegmentedBuffer = new nsSegmentedBuffer();
  mSegmentSize = aSegmentSize;
  mSegmentSizeLog2 = mozilla::FloorLog2(aSegmentSize);
  mMaxLogicalLength = aMaxSize;

  // Segment size must be a power of two
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_is_pow2_u32(mSegmentSize) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  if (mSegmentSize != ((uint32_t)1 << mSegmentSizeLog2)) {
    return NS_ERROR_INVALID_ARG;
  }
#endif

  return mSegmentedBuffer->Init(aSegmentSize);
}

NS_IMETHODIMP
nsStorageStream::GetOutputStream(int32_t aStartingOffset,
                                 nsIOutputStream** aOutputStream) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_stst_has_out_ptr(aOutputStream ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aOutputStream)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  MutexAutoLock lock(mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_stst_has_segbuf(mSegmentedBuffer ? 1u : 0u) == 0u)) {
    return NS_ERROR_NOT_INITIALIZED;
  }

  if (fb_xpcom_stst_write_in_progress(mWriteInProgress ? 1u : 0u) != 0u) {
    return NS_ERROR_NOT_AVAILABLE;
  }

  if (fb_xpcom_stst_has_borrows(mActiveSegmentBorrows) != 0u) {
    return NS_ERROR_NOT_AVAILABLE;
  }
#else
  if (NS_WARN_IF(!mSegmentedBuffer)) {
    return NS_ERROR_NOT_INITIALIZED;
  }

  if (mWriteInProgress) {
    return NS_ERROR_NOT_AVAILABLE;
  }

  if (mActiveSegmentBorrows > 0) {
    return NS_ERROR_NOT_AVAILABLE;
  }
#endif

  nsresult rv = Seek(aStartingOffset);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss4_seek1_fail(static_cast<uint32_t>(rv)) != 0) {
    return rv;
  }

  // Enlarge the last segment in the buffer so that it is the same size as
  // all the other segments in the buffer.  (It may have been realloc'ed
  // smaller in the Close() method.)
  if (fb_xpcom_ss4_has_last_seg(mLastSegmentNum) != 0)
    if (mSegmentedBuffer->ReallocLastSegment(mSegmentSize)) {
      // Need to re-Seek, since realloc changed segment base pointer
      rv = Seek(aStartingOffset);
      if (fb_xpcom_ss4_seek2_fail(static_cast<uint32_t>(rv)) != 0) {
        return rv;
      }
    }

  NS_ADDREF(this);
  *aOutputStream = static_cast<nsIOutputStream*>(this);
  mWriteInProgress = true;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageStream::Close() {
  MutexAutoLock lock(mMutex);
  if (NS_WARN_IF(fb_xpcom_ss4_close_no_buf(mSegmentedBuffer ? 1 : 0) != 0)) {
    return NS_ERROR_NOT_INITIALIZED;
  }
#else
  if (NS_FAILED(rv)) {
    return rv;
  }

  // Enlarge the last segment in the buffer so that it is the same size as
  // all the other segments in the buffer.  (It may have been realloc'ed
  // smaller in the Close() method.)
  if (mLastSegmentNum >= 0)
    if (mSegmentedBuffer->ReallocLastSegment(mSegmentSize)) {
      // Need to re-Seek, since realloc changed segment base pointer
      rv = Seek(aStartingOffset);
      if (NS_FAILED(rv)) {
        return rv;
      }
    }

  NS_ADDREF(this);
  *aOutputStream = static_cast<nsIOutputStream*>(this);
  mWriteInProgress = true;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageStream::Close() {
  MutexAutoLock lock(mMutex);
  if (NS_WARN_IF(!mSegmentedBuffer)) {
    return NS_ERROR_NOT_INITIALIZED;
  }
#endif

  mWriteInProgress = false;

  int32_t segmentOffset = SegOffset(mLogicalLength);

  // Shrink the final segment in the segmented buffer to the minimum size
  // needed to contain the data, so as to conserve memory.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_stst_can_shrink_last(segmentOffset, mActiveSegmentBorrows) !=
      0u) {
#else
  if (segmentOffset && !mActiveSegmentBorrows) {
#endif
    mSegmentedBuffer->ReallocLastSegment(segmentOffset);
  }

  mWriteCursor = nullptr;
  mSegmentEnd = nullptr;

  LOG(("nsStorageStream [%p] Close mWriteCursor=%p mSegmentEnd=%p\n", this,
       mWriteCursor, mSegmentEnd));

  return NS_OK;
}

NS_IMETHODIMP
nsStorageStream::Flush() { return NS_OK; }

NS_IMETHODIMP
nsStorageStream::StreamStatus() {
  MutexAutoLock lock(mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_stst_status_rv(
      mSegmentedBuffer ? 1u : 0u,
      static_cast<uint32_t>(NS_ERROR_NOT_INITIALIZED)));
#else
  if (!mSegmentedBuffer) {
    return NS_ERROR_NOT_INITIALIZED;
  }
  return NS_OK;
#endif
}

NS_IMETHODIMP
nsStorageStream::Write(const char* aBuffer, uint32_t aCount,
                       uint32_t* aNumWritten) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_ss4_wr_no_args(aNumWritten ? 1 : 0,
                                         aBuffer ? 1 : 0) != 0)) {
    return NS_ERROR_INVALID_ARG;
  }

  MutexAutoLock lock(mMutex);
  if (NS_WARN_IF(fb_xpcom_ss4_wr_no_buf(mSegmentedBuffer ? 1 : 0) != 0)) {
    return NS_ERROR_NOT_INITIALIZED;
  }
#else
  if (NS_WARN_IF(!aNumWritten) || NS_WARN_IF(!aBuffer)) {
    return NS_ERROR_INVALID_ARG;
  }

  MutexAutoLock lock(mMutex);
  if (NS_WARN_IF(!mSegmentedBuffer)) {
    return NS_ERROR_NOT_INITIALIZED;
  }
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_stst_is_full(mLogicalLength, mMaxLogicalLength) !=
                 0u)) {
#else
  if (NS_WARN_IF(mLogicalLength >= mMaxLogicalLength)) {
#endif
    return NS_ERROR_OUT_OF_MEMORY;
  }

  LOG(("nsStorageStream [%p] Write mWriteCursor=%p mSegmentEnd=%p aCount=%d\n",
       this, mWriteCursor, mSegmentEnd, aCount));

#ifdef MOZ_FIREBLOOD_GECKO
  aCount = fb_xpcom_storage_write_clamp(aCount, mMaxLogicalLength, mLogicalLength);
#else
  aCount = std::min(aCount, mMaxLogicalLength - mLogicalLength);
#endif
  uint32_t remaining = aCount;
  const char* readCursor = aBuffer;

  auto onExit = mozilla::MakeScopeExit([&] {
    mMutex.AssertCurrentThreadOwns();
#ifdef MOZ_FIREBLOOD_GECKO
    *aNumWritten = fb_xpcom_stst_bytes_written(aCount, remaining);
#else
    *aNumWritten = aCount - remaining;
#endif
    mLogicalLength += *aNumWritten;

    LOG(
        ("nsStorageStream [%p] Wrote mWriteCursor=%p mSegmentEnd=%p "
         "numWritten=%d\n",
         this, mWriteCursor, mSegmentEnd, *aNumWritten));
  });

  // If no segments have been created yet, create one even if we don't have
  // to write any data; this enables creating an input stream which reads from
  // the very end of the data for any amount of data in the stream (i.e.
  // this stream contains N bytes of data and newInputStream(N) is called),
  // even for N=0 (with the caveat that we require .write("", 0) be called to
  // initialize internal buffers).
#ifdef MOZ_FIREBLOOD_GECKO
  bool firstTime =
      fb_xpcom_stst_is_first_seg(mSegmentedBuffer->GetSegmentCount()) != 0u;
  while (remaining || MOZ_UNLIKELY(firstTime)) {
    firstTime = false;
    uint32_t availableInSegment = mSegmentEnd - mWriteCursor;
    if (fb_xpcom_stst_has_seg_space(availableInSegment) == 0u) {
#else
  bool firstTime = mSegmentedBuffer->GetSegmentCount() == 0;
  while (remaining || MOZ_UNLIKELY(firstTime)) {
    firstTime = false;
    uint32_t availableInSegment = mSegmentEnd - mWriteCursor;
    if (!availableInSegment) {
#endif
      mWriteCursor = mSegmentedBuffer->AppendNewSegment();
      if (!mWriteCursor) {
        mSegmentEnd = nullptr;
        return NS_ERROR_OUT_OF_MEMORY;
      }
      mLastSegmentNum++;
      mSegmentEnd = mWriteCursor + mSegmentSize;
      availableInSegment = mSegmentEnd - mWriteCursor;
      LOG(
          ("nsStorageStream [%p] Write (new seg) mWriteCursor=%p "
           "mSegmentEnd=%p\n",
           this, mWriteCursor, mSegmentEnd));
    }

    uint32_t count = XPCOM_MIN(availableInSegment, remaining);
    memcpy(mWriteCursor, readCursor, count);
    remaining -= count;
    readCursor += count;
    mWriteCursor += count;
    LOG(
        ("nsStorageStream [%p] Writing mWriteCursor=%p mSegmentEnd=%p "
         "count=%d\n",
         this, mWriteCursor, mSegmentEnd, count));
  }

  return NS_OK;
}

NS_IMETHODIMP
nsStorageStream::WriteFrom(nsIInputStream* aInStr, uint32_t aCount,
                           uint32_t* aResult) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsStorageStream::WriteSegments(nsReadSegmentFun aReader, void* aClosure,
                               uint32_t aCount, uint32_t* aResult) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsStorageStream::IsNonBlocking(bool* aNonBlocking) {
  *aNonBlocking = false;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageStream::GetLength(uint32_t* aLength) {
  MutexAutoLock lock(mMutex);
  *aLength = mLogicalLength;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageStream::SetLength(uint32_t aLength) {
  MutexAutoLock lock(mMutex);
  return SetLengthLocked(aLength);
}

// Truncate the buffer by deleting the end segments
nsresult nsStorageStream::SetLengthLocked(uint32_t aLength) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_has_segbuf(NS_WARN_IF(!mSegmentedBuffer) ? 0u : 1u) == 0u) {
#else
  if (NS_WARN_IF(!mSegmentedBuffer)) {
#endif
    return NS_ERROR_NOT_INITIALIZED;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_write_in_prog(mWriteInProgress ? 1u : 0u) != 0u) {
#else
  if (mWriteInProgress) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_has_borrows(mActiveSegmentBorrows) != 0u) {
#else
  if (mActiveSegmentBorrows) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_len_gt_logical(aLength, mLogicalLength) != 0u) {
#else
  if (aLength > mLogicalLength) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  int32_t segmentOffset = SegOffset(aLength);
#ifdef MOZ_FIREBLOOD_GECKO
  int32_t newLastSegmentNum =
      fb_xpcom_storage_seg_trim_last(static_cast<int32_t>(SegNum(aLength)),
                                     segmentOffset);
#else
  int32_t newLastSegmentNum = SegNum(aLength);
  if (segmentOffset == 0) {
    newLastSegmentNum--;
  }
#endif

  AutoTArray<mozilla::UniqueFreePtr<char>, 16> toFree;

#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_xpcom_ss3_seg_lt_last(newLastSegmentNum, mLastSegmentNum) != 0u) {
#else
  while (newLastSegmentNum < mLastSegmentNum) {
#endif
    toFree.AppendElement(mSegmentedBuffer->PopLastSegment());
    mLastSegmentNum--;
  }

  // If we removed a substantial number of segments, dispatch the `free(...)`
  // calls to a background thread to avoid potential calling thread jank.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_many_to_free(static_cast<uint64_t>(toFree.Length())) != 0u) {
#else
  if (toFree.Length() > 128) {
#endif
    NS_DispatchBackgroundTask(NS_NewRunnableFunction(
        "nsStorageStream::SetLengthLocked",
        [toFree = std::move(toFree)]() mutable { toFree.Clear(); }));
  }

  mLogicalLength = aLength;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageStream::GetWriteInProgress(bool* aWriteInProgress) {
  MutexAutoLock lock(mMutex);
  *aWriteInProgress = mWriteInProgress;
  return NS_OK;
}

nsresult nsStorageStream::Seek(int32_t aPosition) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_seek_has_segbuf(NS_WARN_IF(!mSegmentedBuffer) ? 0u : 1u) ==
      0u) {
#else
  if (NS_WARN_IF(!mSegmentedBuffer)) {
#endif
    return NS_ERROR_NOT_INITIALIZED;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  int64_t resolved = fb_xpcom_storage_seek_resolve(aPosition, mLogicalLength);
  if (resolved < 0) {
    return NS_ERROR_INVALID_ARG;
  }
  aPosition = static_cast<int32_t>(resolved);
#else
  // An argument of -1 means "seek to end of stream"
  if (aPosition == -1) {
    aPosition = mLogicalLength;
  }

  // Seeking beyond the buffer end is illegal
  if ((uint32_t)aPosition > mLogicalLength) {
    return NS_ERROR_INVALID_ARG;
  }
#endif

  // Seeking backwards in the write stream results in truncation
  SetLengthLocked(aPosition);

  // Special handling for seek to start-of-buffer
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_is_pos_zero(aPosition) != 0u) {
#else
  if (aPosition == 0) {
#endif
    mWriteCursor = nullptr;
    mSegmentEnd = nullptr;
    LOG(("nsStorageStream [%p] Seek mWriteCursor=%p mSegmentEnd=%p\n", this,
         mWriteCursor, mSegmentEnd));
    return NS_OK;
  }

  // Segment may have changed, so reset pointers
  mWriteCursor = mSegmentedBuffer->GetSegment(mLastSegmentNum);
  NS_ASSERTION(mWriteCursor, "null mWriteCursor");
  mSegmentEnd = mWriteCursor + mSegmentSize;

  // Adjust write cursor for current segment offset.  This test is necessary
  // because SegNum may reference the next-to-be-allocated segment, in which
  // case we need to be pointing at the end of the last segment.
  int32_t segmentOffset = SegOffset(aPosition);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_storage_write_seg_end(SegNum(aPosition), mLastSegmentNum,
                                     segmentOffset) != 0u) {
#else
  if (segmentOffset == 0 && (SegNum(aPosition) > (uint32_t)mLastSegmentNum)) {
#endif
    mWriteCursor = mSegmentEnd;
  } else {
    mWriteCursor += segmentOffset;
  }

  LOG(("nsStorageStream [%p] Seek mWriteCursor=%p mSegmentEnd=%p\n", this,
       mWriteCursor, mSegmentEnd));
  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////

// There can be many nsStorageInputStreams for a single nsStorageStream
class nsStorageInputStream final : public nsIInputStream,
                                   public nsISeekableStream,
                                   public nsIIPCSerializableInputStream,
                                   public nsICloneableInputStream {
 public:
  explicit nsStorageInputStream(nsStorageStream* aStorageStream)
      : mStorageStream(aStorageStream), mLogicalCursor(0), mStatus(NS_OK) {}

  NS_DECL_THREADSAFE_ISUPPORTS
  NS_DECL_NSIINPUTSTREAM
  NS_DECL_NSISEEKABLESTREAM
  NS_DECL_NSITELLABLESTREAM
  NS_DECL_NSIIPCSERIALIZABLEINPUTSTREAM
  NS_DECL_NSICLONEABLEINPUTSTREAM

 private:
  ~nsStorageInputStream() = default;

 protected:
  nsresult Seek(uint32_t aPosition) MOZ_REQUIRES(mStorageStream->mMutex);

  friend class nsStorageStream;

 private:
  const RefPtr<nsStorageStream> mStorageStream;
  // Logical offset into stream
  uint32_t mLogicalCursor MOZ_GUARDED_BY(mStorageStream->mMutex);
  nsresult mStatus MOZ_GUARDED_BY(mStorageStream->mMutex);
};

NS_IMPL_ISUPPORTS(nsStorageInputStream, nsIInputStream, nsISeekableStream,
                  nsITellableStream, nsIIPCSerializableInputStream,
                  nsICloneableInputStream)

NS_IMETHODIMP
nsStorageStream::NewInputStream(int32_t aStartingOffset,
                                nsIInputStream** aInputStream) {
  MutexAutoLock lock(mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_new_in_has_buf(NS_WARN_IF(!mSegmentedBuffer) ? 0u : 1u) ==
      0u) {
#else
  if (NS_WARN_IF(!mSegmentedBuffer)) {
#endif
    return NS_ERROR_NOT_INITIALIZED;
  }

  RefPtr inputStream = mozilla::MakeRefPtr<nsStorageInputStream>(this);

  inputStream->mStorageStream->mMutex.AssertCurrentThreadOwns();
  nsresult rv = inputStream->Seek(aStartingOffset);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_rv_failed(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_FAILED(rv)) {
#endif
    return rv;
  }

  inputStream.forget(aInputStream);
  return NS_OK;
}

NS_IMETHODIMP
nsStorageInputStream::Close() {
  MutexAutoLock lock(mStorageStream->mMutex);
  mStatus = NS_BASE_STREAM_CLOSED;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageInputStream::Available(uint64_t* aAvailable) {
  MutexAutoLock lock(mStorageStream->mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_avail_failed(static_cast<uint32_t>(mStatus)) != 0u) {
#else
  if (NS_FAILED(mStatus)) {
#endif
    return mStatus;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  *aAvailable = fb_xpcom_storage_avail(mStorageStream->mLogicalLength, mLogicalCursor);
#else
  *aAvailable = mStorageStream->mLogicalLength - mLogicalCursor;
#endif
  return NS_OK;
}

NS_IMETHODIMP
nsStorageInputStream::StreamStatus() {
  MutexAutoLock lock(mStorageStream->mMutex);
  return mStatus;
}

NS_IMETHODIMP
nsStorageInputStream::Read(char* aBuffer, uint32_t aCount, uint32_t* aNumRead) {
  return ReadSegments(NS_CopySegmentToBuffer, aBuffer, aCount, aNumRead);
}

NS_IMETHODIMP
nsStorageInputStream::ReadSegments(nsWriteSegmentFun aWriter, void* aClosure,
                                   uint32_t aCount, uint32_t* aNumRead) {
  *aNumRead = 0;
  {
    MutexAutoLock lock(mStorageStream->mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ss3_is_closed(static_cast<uint32_t>(mStatus),
                               static_cast<uint32_t>(NS_BASE_STREAM_CLOSED)) !=
        0u) {
#else
    if (mStatus == NS_BASE_STREAM_CLOSED) {
#endif
      return NS_OK;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ss3_read_failed(static_cast<uint32_t>(mStatus)) != 0u) {
#else
    if (NS_FAILED(mStatus)) {
#endif
      return mStatus;
    }
  }

  uint32_t count, remainingCapacity, bytesConsumed;
  nsresult rv;

  remainingCapacity = aCount;
  while (remainingCapacity) {
    const char* cur = nullptr;
    uint32_t curLen = 0;
    {
      MutexAutoLock lock(mStorageStream->mMutex);

#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_ss3_cursor_ge_len(mLogicalCursor,
                                     mStorageStream->mLogicalLength) != 0u) {
#else
      if (mLogicalCursor >= mStorageStream->mLogicalLength) {
#endif
        break;
      }

      uint32_t segmentNum = mStorageStream->SegNum(mLogicalCursor);
      uint32_t offset = mStorageStream->SegOffset(mLogicalCursor);

      cur = mStorageStream->mSegmentedBuffer->GetSegment(segmentNum) + offset;
#ifdef MOZ_FIREBLOOD_GECKO
      curLen = fb_xpcom_storage_chunk_len(mStorageStream->mSegmentSize, offset,
                                          mStorageStream->mLogicalLength,
                                          mLogicalCursor);
#else
      curLen = XPCOM_MIN(mStorageStream->mSegmentSize - offset,
                         mStorageStream->mLogicalLength - mLogicalCursor);
#endif

      mStorageStream->mActiveSegmentBorrows++;
    }
    auto dropBorrow = mozilla::MakeScopeExit([&] {
      MutexAutoLock lock(mStorageStream->mMutex);
      mStorageStream->mActiveSegmentBorrows--;
      remainingCapacity -= bytesConsumed;
      mLogicalCursor += bytesConsumed;
    });

    count = XPCOM_MIN(curLen, remainingCapacity);
    rv = aWriter(this, aClosure, cur, aCount - remainingCapacity, count,
                 &bytesConsumed);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ss4_rs_stop_read(static_cast<uint32_t>(rv), bytesConsumed) !=
        0) {
      bytesConsumed = 0;
      break;
    }
  }

  *aNumRead = aCount - remainingCapacity;

  bool isWriteInProgress = false;
  if (fb_xpcom_ss4_rs_wip_fail(static_cast<uint32_t>(
          mStorageStream->GetWriteInProgress(&isWriteInProgress))) != 0) {
    isWriteInProgress = false;
  }
#else
    if (NS_FAILED(rv) || (bytesConsumed == 0)) {
      bytesConsumed = 0;
      break;
    }
  }

  *aNumRead = aCount - remainingCapacity;

  bool isWriteInProgress = false;
  if (NS_FAILED(mStorageStream->GetWriteInProgress(&isWriteInProgress))) {
    isWriteInProgress = false;
  }
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_storage_read_would_block(*aNumRead,
                                        isWriteInProgress ? 1u : 0u) != 0u) {
#else
  if (*aNumRead == 0 && isWriteInProgress) {
#endif
    return NS_BASE_STREAM_WOULD_BLOCK;
  }

  return NS_OK;
}

NS_IMETHODIMP
nsStorageInputStream::IsNonBlocking(bool* aNonBlocking) {
  // TODO: This class should implement nsIAsyncInputStream so that callers
  // have some way of dealing with NS_BASE_STREAM_WOULD_BLOCK errors.

  *aNonBlocking = true;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageInputStream::Seek(int32_t aWhence, int64_t aOffset) {
  MutexAutoLock lock(mStorageStream->mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss4_isk_stat_fail(static_cast<uint32_t>(mStatus)) != 0) {
    return mStatus;
  }
#else
  if (NS_FAILED(mStatus)) {
    return mStatus;
  }
#endif

  int64_t pos = aOffset;

  switch (aWhence) {
    case NS_SEEK_SET:
      break;
    case NS_SEEK_CUR:
      pos += mLogicalCursor;
      break;
    case NS_SEEK_END:
      pos += mStorageStream->mLogicalLength;
      break;
    default:
      MOZ_ASSERT_UNREACHABLE("unexpected whence value");
      return NS_ERROR_UNEXPECTED;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_storage_seek_noop(pos, mLogicalCursor) != 0u) {
#else
  if (pos == int64_t(mLogicalCursor)) {
#endif
    return NS_OK;
  }

  return Seek(pos);
}

NS_IMETHODIMP
nsStorageInputStream::Tell(int64_t* aResult) {
  MutexAutoLock lock(mStorageStream->mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss4_itell_stat_fail(static_cast<uint32_t>(mStatus)) != 0) {
    return mStatus;
  }
#else
  if (NS_FAILED(mStatus)) {
    return mStatus;
  }
#endif

  *aResult = mLogicalCursor;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageInputStream::SetEOF() {
  MOZ_ASSERT_UNREACHABLE("nsStorageInputStream::SetEOF");
  return NS_ERROR_NOT_IMPLEMENTED;
}

nsresult nsStorageInputStream::Seek(uint32_t aPosition) {
  uint32_t length = mStorageStream->mLogicalLength;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_storage_seek_valid(aPosition, length) == 0u) {
#else
  if (aPosition > length) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_is_zero_len(length) != 0u) {
#else
  if (length == 0) {
#endif
    return NS_OK;
  }

  mLogicalCursor = aPosition;
  return NS_OK;
}

void nsStorageInputStream::SerializedComplexity(uint32_t aMaxSize,
                                                uint32_t* aSizeUsed,
                                                uint32_t* aPipes,
                                                uint32_t* aTransferables) {
  uint64_t remaining = 0;
  mozilla::DebugOnly<nsresult> rv = Available(&remaining);
  MOZ_ASSERT(NS_SUCCEEDED(rv));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss3_rem_ge_max(remaining, aMaxSize) != 0u) {
#else
  if (remaining >= aMaxSize) {
#endif
    *aPipes = 1;
  } else {
    *aSizeUsed = remaining;
  }
}

void nsStorageInputStream::Serialize(InputStreamParams& aParams,
                                     uint32_t aMaxSize, uint32_t* aSizeUsed) {
  MOZ_ASSERT(aSizeUsed);
  *aSizeUsed = 0;

  uint64_t remaining = 0;
  mozilla::DebugOnly<nsresult> rv = Available(&remaining);
  MOZ_ASSERT(NS_SUCCEEDED(rv));

  if (remaining >= aMaxSize) {
    mozilla::ipc::InputStreamHelper::SerializeInputStreamAsPipe(this, aParams);
    return;
  }

  *aSizeUsed = remaining;

  nsCString combined;
  int64_t offset;
  rv = Tell(&offset);
  MOZ_ASSERT(NS_SUCCEEDED(rv));

  auto handleOrErr = combined.BulkWrite(remaining, 0, false);
  MOZ_ASSERT(!handleOrErr.isErr());

  auto handle = handleOrErr.unwrap();

  uint32_t numRead = 0;

  rv = Read(handle.Elements(), remaining, &numRead);
  MOZ_ASSERT(NS_SUCCEEDED(rv));

  MOZ_ASSERT(numRead == remaining);
  handle.Finish(numRead, false);

  rv = Seek(NS_SEEK_SET, offset);
  MOZ_ASSERT(NS_SUCCEEDED(rv));

  StringInputStreamParams params;
  params.data() = std::move(combined);
  aParams = std::move(params);
}

bool nsStorageInputStream::Deserialize(const InputStreamParams& aParams) {
  MOZ_ASSERT_UNREACHABLE(
      "We should never attempt to deserialize a storage "
      "input stream.");
  return false;
}

NS_IMETHODIMP
nsStorageInputStream::GetCloneable(bool* aCloneableOut) {
  *aCloneableOut = true;
  return NS_OK;
}

NS_IMETHODIMP
nsStorageInputStream::Clone(nsIInputStream** aCloneOut) {
  RefPtr inputStream =
      mozilla::MakeRefPtr<nsStorageInputStream>(mStorageStream);

  MutexAutoLock lock(mStorageStream->mMutex);
  inputStream->mStorageStream->mMutex.AssertCurrentThreadOwns();
  MOZ_TRY(inputStream->Seek(mLogicalCursor));

  inputStream.forget(aCloneOut);
  return NS_OK;
}

nsresult NS_NewStorageStream(uint32_t aSegmentSize, uint32_t aMaxSize,
                             nsIStorageStream** aResult) {
  RefPtr storageStream = mozilla::MakeRefPtr<nsStorageStream>();
  nsresult rv = storageStream->Init(aSegmentSize, aMaxSize);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ss4_new_init_fail(static_cast<uint32_t>(rv)) != 0) {
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    return rv;
  }
#endif
  storageStream.forget(aResult);
  return NS_OK;
}

// Undefine LOG, so that other .cpp files (or their includes) won't complain
// about it already being defined, when we build in unified mode.
#undef LOG
