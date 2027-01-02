/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/**
 * Based on original code from nsIStringStream.cpp
 */

#include "nsStringStream.h"

#include "XPCOMModule.h"
#include "ipc/IPCMessageUtils.h"
#include "mozilla/Maybe.h"
#include "mozilla/ReentrantMonitor.h"
#include "mozilla/StreamBufferSourceImpl.h"
#include "mozilla/ipc/InputStreamUtils.h"
#include "nsCRT.h"
#include "nsIClassInfoImpl.h"
#include "nsICloneableInputStream.h"
#include "nsIIPCSerializableInputStream.h"
#include "nsISeekableStream.h"
#include "nsISupportsPrimitives.h"
#include "nsReadableUtils.h"
#include "nsStreamUtils.h"
#include "prerror.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla::ipc;
using mozilla::fallible;
using mozilla::MakeRefPtr;
using mozilla::MallocSizeOf;
using mozilla::nsBorrowedSource;
using mozilla::nsCStringSource;
using mozilla::nsTArraySource;
using mozilla::nsVectorSource;
using mozilla::ReentrantMonitorAutoEnter;
using mozilla::Span;
using mozilla::StreamBufferSource;

//-----------------------------------------------------------------------------
// nsIStringInputStream implementation
//-----------------------------------------------------------------------------

class nsStringInputStream final : public nsIStringInputStream,
                                  public nsISeekableStream,
                                  public nsISupportsCString,
                                  public nsIIPCSerializableInputStream,
                                  public nsICloneableInputStream {
 public:
  NS_DECL_THREADSAFE_ISUPPORTS
  NS_DECL_NSIINPUTSTREAM
  NS_DECL_NSISTRINGINPUTSTREAM
  NS_DECL_NSISEEKABLESTREAM
  NS_DECL_NSITELLABLESTREAM
  NS_DECL_NSISUPPORTSPRIMITIVE
  NS_DECL_NSISUPPORTSCSTRING
  NS_DECL_NSIIPCSERIALIZABLEINPUTSTREAM
  NS_DECL_NSICLONEABLEINPUTSTREAM

  nsStringInputStream() = default;

  nsresult Init(nsCString&& aString);

  nsresult Init(nsTArray<uint8_t>&& aArray);

 private:
  ~nsStringInputStream() = default;

  size_t Length() const MOZ_REQUIRES(mMon) {
#ifdef MOZ_FIREBLOOD_GECKO
    return static_cast<size_t>(fb_xpcom_sins_len_or_zero(
        fb_xpcom_sins_has_source(mSource ? 1u : 0u),
        mSource ? static_cast<uint64_t>(mSource->Data().Length()) : 0u));
#else
    return mSource ? mSource->Data().Length() : 0;
#endif
  }

  size_t LengthRemaining() const MOZ_REQUIRES(mMon) {
#ifdef MOZ_FIREBLOOD_GECKO
    return static_cast<size_t>(fb_xpcom_strstream_remaining(Length(), mOffset));
#else
    return Length() - mOffset;
#endif
  }

  void Clear() MOZ_REQUIRES(mMon) { mSource = nullptr; }

  bool Closed() MOZ_REQUIRES(mMon) {
#ifdef MOZ_FIREBLOOD_GECKO
    return fb_xpcom_sins_is_closed(mSource ? 1u : 0u) != 0u;
#else
    return !mSource;
#endif
  }

  RefPtr<StreamBufferSource> mSource MOZ_GUARDED_BY(mMon);
#ifdef MOZ_FIREBLOOD_GECKO
  size_t mOffset MOZ_GUARDED_BY(mMon) =
      static_cast<size_t>(fb_xpcom_sins_init_offset());
#else
  size_t mOffset MOZ_GUARDED_BY(mMon) = 0;
#endif

  mutable mozilla::ReentrantMonitor mMon{"nsStringInputStream"};
};

nsresult nsStringInputStream::Init(nsCString&& aString) {
  nsCString string;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_init_assign_ok(string.Assign(std::move(aString), fallible)
                                       ? 1u
                                       : 0u) == 0u) {
#else
  if (!string.Assign(std::move(aString), fallible)) {
#endif
    return NS_ERROR_OUT_OF_MEMORY;
  }
  auto source = MakeRefPtr<nsCStringSource>(std::move(string));
  return SetDataSource(source);
}

nsresult nsStringInputStream::Init(nsTArray<uint8_t>&& aArray) {
  auto source = MakeRefPtr<nsTArraySource>(std::move(aArray));
  return SetDataSource(source);
}

// This class needs to support threadsafe refcounting since people often
// allocate a string stream, and then read it from a background thread.
NS_IMPL_ADDREF(nsStringInputStream)
NS_IMPL_RELEASE(nsStringInputStream)

NS_IMPL_CLASSINFO(nsStringInputStream, nullptr, nsIClassInfo::THREADSAFE,
                  NS_STRINGINPUTSTREAM_CID)
NS_IMPL_QUERY_INTERFACE_CI(nsStringInputStream, nsIStringInputStream,
                           nsIInputStream, nsISupportsCString,
                           nsISeekableStream, nsITellableStream,
                           nsIIPCSerializableInputStream,
                           nsICloneableInputStream)
NS_IMPL_CI_INTERFACE_GETTER(nsStringInputStream, nsIStringInputStream,
                            nsIInputStream, nsISupportsCString,
                            nsISeekableStream, nsITellableStream,
                            nsICloneableInputStream)

/////////
// nsISupportsCString implementation
/////////

NS_IMETHODIMP
nsStringInputStream::GetType(uint16_t* aType) {
#ifdef MOZ_FIREBLOOD_GECKO
  *aType = fb_xpcom_sins_type_cstring();
#else
  *aType = TYPE_CSTRING;
#endif
  return NS_OK;
}

NS_IMETHODIMP
nsStringInputStream::GetData(nsACString& data) {
  ReentrantMonitorAutoEnter lock(mMon);

  // The stream doesn't have any data when it is closed.  We could fake it
  // and return an empty string here, but it seems better to keep this return
  // value consistent with the behavior of the other 'getter' methods.
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sins_closed_rv(
                     Closed() ? 1u : 0u,
                     static_cast<uint32_t>(NS_BASE_STREAM_CLOSED)) != 0u)) {
#else
  if (NS_WARN_IF(Closed())) {
#endif
    return NS_BASE_STREAM_CLOSED;
  }

  return mSource->GetData(data);
}

NS_IMETHODIMP
nsStringInputStream::SetData(const nsACString& aData) {
  nsCString string;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sins_assign_ok(string.Assign(aData, fallible) ? 1u : 0u) == 0u) {
#else
  if (!string.Assign(aData, fallible)) {
#endif
    return NS_ERROR_OUT_OF_MEMORY;
  }
  auto source = MakeRefPtr<nsCStringSource>(std::move(string));
  return SetDataSource(source);
}

NS_IMETHODIMP
nsStringInputStream::ToString(char** aResult) {
  // NOTE: This method may result in data loss, so we do not implement it.
  return NS_ERROR_NOT_IMPLEMENTED;
}

/////////
// nsIStringInputStream implementation
/////////

NS_IMETHODIMP
nsStringInputStream::SetByteStringData(const nsACString& aData) {
  return nsStringInputStream::SetData(aData);  // Encoding handled by XPConnect
}

NS_IMETHODIMP
nsStringInputStream::SetUTF8Data(const nsACString& aData) {
  return nsStringInputStream::SetData(aData);  // Encoding handled by XPConnect
}

NS_IMETHODIMP
nsStringInputStream::CopyData(const char* aData, size_t aDataLen) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sins_valid_arg_rv(
                     fb_xpcom_sins_has_data(aData ? 1u : 0u),
                     static_cast<uint32_t>(NS_ERROR_INVALID_ARG)) != 0u)) {
    return NS_ERROR_INVALID_ARG;
  }

  mozilla::Vector<char> vector;
  if (NS_WARN_IF(fb_xpcom_sins_append_ok(
                     vector.append(aData, aDataLen) ? 1u : 0u) == 0u)) {
    return NS_ERROR_OUT_OF_MEMORY;
  }
#else
  if (NS_WARN_IF(!aData)) {
    return NS_ERROR_INVALID_ARG;
  }

  // NOTE: use a nsVectorSource here to support very large buffers and avoid
  // unnecessary null termination.
  mozilla::Vector<char> vector;
  if (NS_WARN_IF(!vector.append(aData, aDataLen))) {
    return NS_ERROR_OUT_OF_MEMORY;
  }
#endif
  auto source = MakeRefPtr<nsVectorSource>(std::move(vector));
  return SetDataSource(source);
}

NS_IMETHODIMP
nsStringInputStream::AdoptData(char* aData, size_t aDataLen) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sts3_adopt_has_data(aData ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aData)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  // NOTE: We use a nsVectorSource instead of nsCStringSource for adopted data,
  // to allow for larger data lengths.
  mozilla::Vector<char> vector;
  vector.replaceRawBuffer(aData, aDataLen);
  auto source = MakeRefPtr<nsVectorSource>(std::move(vector));
  return SetDataSource(source);
}

NS_IMETHODIMP
nsStringInputStream::ShareData(const char* aData, size_t aDataLen) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sts3_share_has_data(aData ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aData)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  auto source = MakeRefPtr<nsBorrowedSource>(Span{aData, aDataLen});
  return SetDataSource(source);
}

NS_IMETHODIMP
nsStringInputStream::SetDataSource(StreamBufferSource* aSource) {
  ReentrantMonitorAutoEnter lock(mMon);

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sts3_set_has_source(aSource ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aSource)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  mSource = aSource;
  mOffset = 0;
  return NS_OK;
}

NS_IMETHODIMP_(size_t)
nsStringInputStream::SizeOfIncludingThisIfUnshared(MallocSizeOf aMallocSizeOf) {
  ReentrantMonitorAutoEnter lock(mMon);

  size_t n = aMallocSizeOf(this);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_size_unshared_has_src(mSource ? 1u : 0u) != 0u) {
#else
  if (mSource) {
#endif
    n += mSource->SizeOfIncludingThisIfUnshared(aMallocSizeOf);
  }
  return n;
}

NS_IMETHODIMP_(size_t)
nsStringInputStream::SizeOfIncludingThisEvenIfShared(
    MallocSizeOf aMallocSizeOf) {
  ReentrantMonitorAutoEnter lock(mMon);

  size_t n = aMallocSizeOf(this);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_size_shared_has_src(mSource ? 1u : 0u) != 0u) {
#else
  if (mSource) {
#endif
    n += mSource->SizeOfIncludingThisEvenIfShared(aMallocSizeOf);
  }
  return n;
}

/////////
// nsIInputStream implementation
/////////

NS_IMETHODIMP
nsStringInputStream::Close() {
  ReentrantMonitorAutoEnter lock(mMon);

  Clear();
  return NS_OK;
}

NS_IMETHODIMP
nsStringInputStream::Available(uint64_t* aLength) {
  ReentrantMonitorAutoEnter lock(mMon);

  NS_ASSERTION(aLength, "null ptr");

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_avail_is_closed(Closed() ? 1u : 0u) != 0u) {
#else
  if (Closed()) {
#endif
    return NS_BASE_STREAM_CLOSED;
  }

  *aLength = LengthRemaining();
  return NS_OK;
}

NS_IMETHODIMP
nsStringInputStream::StreamStatus() {
  ReentrantMonitorAutoEnter lock(mMon);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_sts3_status_rv(
      Closed() ? 1u : 0u, static_cast<uint32_t>(NS_BASE_STREAM_CLOSED),
      static_cast<uint32_t>(NS_OK)));
#else
  return Closed() ? NS_BASE_STREAM_CLOSED : NS_OK;
#endif
}

NS_IMETHODIMP
nsStringInputStream::Read(char* aBuf, uint32_t aCount, uint32_t* aReadCount) {
  NS_ASSERTION(aBuf, "null ptr");
  return ReadSegments(NS_CopySegmentToBuffer, aBuf, aCount, aReadCount);
}

NS_IMETHODIMP
nsStringInputStream::ReadSegments(nsWriteSegmentFun aWriter, void* aClosure,
                                  uint32_t aCount, uint32_t* aResult) {
  ReentrantMonitorAutoEnter lock(mMon);

  NS_ASSERTION(aResult, "null ptr");
  NS_ASSERTION(Length() >= mOffset, "bad stream state");

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_read_is_closed(Closed() ? 1u : 0u) != 0u) {
#else
  if (Closed()) {
#endif
    return NS_BASE_STREAM_CLOSED;
  }

  // We may be at end-of-file
  size_t maxCount = LengthRemaining();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_is_zero_max(static_cast<uint64_t>(maxCount)) != 0u) {
#else
  if (maxCount == 0) {
#endif
    *aResult = 0;
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  aCount = fb_xpcom_strstream_clamp_read(aCount, maxCount);
#else
  if (aCount > maxCount) {
    aCount = maxCount;
  }
#endif

  RefPtr<StreamBufferSource> source = mSource;
  size_t offset = mOffset;

  nsresult rv = aWriter(this, aClosure, source->Data().Elements() + offset, 0,
                        aCount, aResult);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_read_post_closed(Closed() ? 1u : 0u) != 0u) {
#else
  if (Closed()) {
#endif
    NS_WARNING("nsStringInputStream was closed during ReadSegments");
    return NS_OK;
  }

  MOZ_RELEASE_ASSERT(mSource == source, "String was replaced!");
  MOZ_RELEASE_ASSERT(mOffset == offset, "Nested read operation!");

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_rv_succeeded(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_SUCCEEDED(rv)) {
#endif
    NS_ASSERTION(*aResult <= aCount,
                 "writer should not write more than we asked it to write");
    mOffset = offset + *aResult;
  }

  // errors returned from the writer end here!
  return NS_OK;
}

NS_IMETHODIMP
nsStringInputStream::IsNonBlocking(bool* aNonBlocking) {
  *aNonBlocking = true;
  return NS_OK;
}

/////////
// nsISeekableStream implementation
/////////

NS_IMETHODIMP
nsStringInputStream::Seek(int32_t aWhence, int64_t aOffset) {
  ReentrantMonitorAutoEnter lock(mMon);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_seek_is_closed(Closed() ? 1u : 0u) != 0u) {
#else
  if (Closed()) {
#endif
    return NS_BASE_STREAM_CLOSED;
  }

  // Compute new stream position.  The given offset may be a negative value.

#ifdef MOZ_FIREBLOOD_GECKO
  uint64_t newPos = 0;
  if (fb_xpcom_strstream_seek_pos(aWhence, aOffset, mOffset, Length(),
                                  &newPos) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
  mOffset = static_cast<size_t>(newPos);
  return NS_OK;
#else
  int64_t newPos = aOffset;
  switch (aWhence) {
    case NS_SEEK_SET:
      break;
    case NS_SEEK_CUR:
      newPos += (int64_t)mOffset;
      break;
    case NS_SEEK_END:
      newPos += (int64_t)Length();
      break;
    default:
      NS_ERROR("invalid aWhence");
      return NS_ERROR_INVALID_ARG;
  }

  if (NS_WARN_IF(newPos < 0) || NS_WARN_IF(newPos > (int64_t)Length())) {
    return NS_ERROR_INVALID_ARG;
  }

  mOffset = (size_t)newPos;
  return NS_OK;
#endif
}

NS_IMETHODIMP
nsStringInputStream::SetEOF() {
  ReentrantMonitorAutoEnter lock(mMon);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_eof_is_closed(Closed() ? 1u : 0u) != 0u) {
#else
  if (Closed()) {
#endif
    return NS_BASE_STREAM_CLOSED;
  }

  mOffset = Length();
  return NS_OK;
}

/////////
// nsITellableStream implementation
/////////

NS_IMETHODIMP
nsStringInputStream::Tell(int64_t* aOutWhere) {
  ReentrantMonitorAutoEnter lock(mMon);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_tell_is_closed(Closed() ? 1u : 0u) != 0u) {
#else
  if (Closed()) {
#endif
    return NS_BASE_STREAM_CLOSED;
  }

  *aOutWhere = (int64_t)mOffset;
  return NS_OK;
}

/////////
// nsIIPCSerializableInputStream implementation
/////////

void nsStringInputStream::SerializedComplexity(uint32_t aMaxSize,
                                               uint32_t* aSizeUsed,
                                               uint32_t* aPipes,
                                               uint32_t* aTransferables) {
  ReentrantMonitorAutoEnter lock(mMon);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_strstream_is_pipe_size(static_cast<uint64_t>(Length()),
                                      aMaxSize) != 0u) {
#else
  if (Length() >= aMaxSize) {
#endif
    *aPipes = 1;
  } else {
    *aSizeUsed = Length();
  }
}

void nsStringInputStream::Serialize(InputStreamParams& aParams,
                                    uint32_t aMaxSize, uint32_t* aSizeUsed) {
  ReentrantMonitorAutoEnter lock(mMon);

  MOZ_DIAGNOSTIC_ASSERT(!Closed(), "cannot send a closed stream!");
  MOZ_ASSERT(aSizeUsed);
  *aSizeUsed = 0;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_ser_ge_max(static_cast<uint64_t>(Length()), aMaxSize) !=
      0u) {
#else
  if (Length() >= aMaxSize) {
#endif
    // If the input stream is non-owning (i.e. it was initialized with
    // `ShareData`), create a new owning source so that it doesn't go away while
    // async copying.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_sts3_ser_not_owning(mSource->Owning() ? 1u : 0u) != 0u) {
#else
    if (!mSource->Owning()) {
#endif
      nsTArray<uint8_t> owned{AsBytes(mSource->Data())};
      mSource = MakeRefPtr<nsTArraySource>(std::move(owned));
    }

    InputStreamHelper::SerializeInputStreamAsPipe(this, aParams);
    return;
  }

  *aSizeUsed = Length();

  StringInputStreamParams params;
  mSource->GetData(params.data());
  aParams = params;
}

bool nsStringInputStream::Deserialize(const InputStreamParams& aParams) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_deser_type_mismatch(
          static_cast<uint32_t>(aParams.type()),
          static_cast<uint32_t>(InputStreamParams::TStringInputStreamParams)) !=
      0u) {
#else
  if (aParams.type() != InputStreamParams::TStringInputStreamParams) {
#endif
    NS_ERROR("Received unknown parameters from the other process!");
    return false;
  }

  const StringInputStreamParams& params = aParams.get_StringInputStreamParams();

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_deser_failed(
          static_cast<uint32_t>(SetData(params.data()))) != 0u) {
#else
  if (NS_FAILED(SetData(params.data()))) {
#endif
    NS_WARNING("SetData failed!");
    return false;
  }

  return true;
}

/////////
// nsICloneableInputStream implementation
/////////

NS_IMETHODIMP
nsStringInputStream::GetCloneable(bool* aCloneableOut) {
  *aCloneableOut = true;
  return NS_OK;
}

NS_IMETHODIMP
nsStringInputStream::Clone(nsIInputStream** aCloneOut) {
  ReentrantMonitorAutoEnter lock(mMon);

  RefPtr ref = MakeRefPtr<nsStringInputStream>();
  // Nothing else can access this yet, but suppress static analysis warnings
  ReentrantMonitorAutoEnter reflock(ref->mMon);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts3_clone_need_copy(
          mSource ? 1u : 0u, (mSource && mSource->Owning()) ? 1u : 0u) != 0u) {
#else
  if (mSource && !mSource->Owning()) {
#endif
    auto data = mSource->Data();
    nsresult rv = ref->CopyData(data.Elements(), data.Length());
#ifdef MOZ_FIREBLOOD_GECKO
    if (NS_WARN_IF(fb_xpcom_sts4_clone_cp_fail(static_cast<uint32_t>(rv)) !=
                   0)) {
      return rv;
    }
#else
    if (NS_WARN_IF(NS_FAILED(rv))) {
      return rv;
    }
#endif
  } else {
    ref->mSource = mSource;
  }

  // mOffset is overwritten by SetData().
  ref->mOffset = mOffset;

  ref.forget(aCloneOut);
  return NS_OK;
}

nsresult NS_NewByteInputStream(nsIInputStream** aStreamResult,
                               mozilla::Span<const char> aStringToRead,
                               nsAssignmentType aAssignment) {
  MOZ_ASSERT(aStreamResult, "null out ptr");

  RefPtr stream = MakeRefPtr<nsStringInputStream>();

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_strstream_valid_assign(static_cast<int32_t>(aAssignment)) == 0u) {
    NS_ERROR("invalid assignment type");
    return NS_ERROR_INVALID_ARG;
  }
#endif
  nsresult rv;
  switch (aAssignment) {
    case NS_ASSIGNMENT_COPY:
      rv = stream->CopyData(aStringToRead.Elements(), aStringToRead.Length());
      break;
    case NS_ASSIGNMENT_DEPEND:
      rv = stream->ShareData(aStringToRead.Elements(), aStringToRead.Length());
      break;
    case NS_ASSIGNMENT_ADOPT:
      rv = stream->AdoptData(const_cast<char*>(aStringToRead.Elements()),
                             aStringToRead.Length());
      break;
    default:
      NS_ERROR("invalid assignment type");
      rv = NS_ERROR_INVALID_ARG;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_sts4_new_mode_fail(static_cast<uint32_t>(rv)) != 0) {
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    return rv;
  }
#endif

  stream.forget(aStreamResult);
  return NS_OK;
}

nsresult NS_NewByteInputStream(nsIInputStream** aStreamResult,
                               nsTArray<uint8_t>&& aArray) {
  MOZ_ASSERT(aStreamResult, "null out ptr");

  RefPtr stream = MakeRefPtr<nsStringInputStream>();

  nsresult rv = stream->Init(std::move(aArray));
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sts3_new_arr_failed(static_cast<uint32_t>(rv)) !=
                 0u)) {
#else
  if (NS_WARN_IF(NS_FAILED(rv))) {
#endif
    return rv;
  }

  stream.forget(aStreamResult);
  return NS_OK;
}

extern nsresult NS_NewByteInputStream(nsIInputStream** aStreamResult,
                                      mozilla::StreamBufferSource* aSource) {
  MOZ_ASSERT(aStreamResult, "null out ptr");

  RefPtr stream = MakeRefPtr<nsStringInputStream>();

  nsresult rv = stream->SetDataSource(aSource);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sts4_new_src_fail(static_cast<uint32_t>(rv)) != 0)) {
    return rv;
  }
#else
  if (NS_WARN_IF(NS_FAILED(rv))) {
    return rv;
  }
#endif

  stream.forget(aStreamResult);
  return NS_OK;
}

nsresult NS_NewCStringInputStream(nsIInputStream** aStreamResult,
                                  const nsACString& aStringToRead) {
  MOZ_ASSERT(aStreamResult, "null out ptr");

  RefPtr stream = MakeRefPtr<nsStringInputStream>();

  nsresult rv = stream->SetData(aStringToRead);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sts3_new_cstr_failed(static_cast<uint32_t>(rv)) !=
                 0u)) {
#else
  if (NS_WARN_IF(NS_FAILED(rv))) {
#endif
    return rv;
  }

  stream.forget(aStreamResult);
  return NS_OK;
}

nsresult NS_NewCStringInputStream(nsIInputStream** aStreamResult,
                                  nsCString&& aStringToRead) {
  MOZ_ASSERT(aStreamResult, "null out ptr");

  RefPtr stream = MakeRefPtr<nsStringInputStream>();

  nsresult rv = stream->Init(std::move(aStringToRead));
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_sts4_new_init_fail(static_cast<uint32_t>(rv)) != 0)) {
    return rv;
  }
#else
  if (NS_WARN_IF(NS_FAILED(rv))) {
    return rv;
  }
#endif

  stream.forget(aStreamResult);
  return NS_OK;
}

// factory method for constructing a nsStringInputStream object
nsresult nsStringInputStreamConstructor(REFNSIID aIID, void** aResult) {
  *aResult = nullptr;

  RefPtr inst = MakeRefPtr<nsStringInputStream>();
  return inst->QueryInterface(aIID, aResult);
}
