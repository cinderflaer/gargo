/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "Base64.h"

#include "mozilla/UniquePtrExtensions.h"
#include "nsIInputStream.h"
#include "nsString.h"
#include "nsTArray.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace {

// BEGIN base64 encode code copied and modified from NSPR
const unsigned char* const base =
  (unsigned char*)"ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                  "abcdefghijklmnopqrstuvwxyz"
                  "0123456789+/";

// The Base64 encoder assumes all characters are less than 256; for 16-bit
// strings, that means assuming that all characters are within range, and
// masking off high bits if necessary.
template <typename T>
uint8_t CharTo8Bit(T aChar) {
  return uint8_t(aChar);
}

template <typename SrcT, typename DestT>
static void Encode3to4(const SrcT* aSrc, DestT* aDest) {
  uint32_t b32 = (uint32_t)0;
  int i, j = 18;

  for (i = 0; i < 3; ++i) {
    b32 <<= 8;
    b32 |= CharTo8Bit(aSrc[i]);
  }

  for (i = 0; i < 4; ++i) {
    aDest[i] = base[(uint32_t)((b32 >> j) & 0x3F)];
    j -= 6;
  }
}

template <typename SrcT, typename DestT>
static void Encode2to4(const SrcT* aSrc, DestT* aDest) {
  uint8_t src0 = CharTo8Bit(aSrc[0]);
  uint8_t src1 = CharTo8Bit(aSrc[1]);
  aDest[0] = base[(uint32_t)((src0 >> 2) & 0x3F)];
  aDest[1] = base[(uint32_t)(((src0 & 0x03) << 4) | ((src1 >> 4) & 0x0F))];
  aDest[2] = base[(uint32_t)((src1 & 0x0F) << 2)];
  aDest[3] = DestT('=');
}

template <typename SrcT, typename DestT>
static void Encode1to4(const SrcT* aSrc, DestT* aDest) {
  uint8_t src0 = CharTo8Bit(aSrc[0]);
  aDest[0] = base[(uint32_t)((src0 >> 2) & 0x3F)];
  aDest[1] = base[(uint32_t)((src0 & 0x03) << 4)];
  aDest[2] = DestT('=');
  aDest[3] = DestT('=');
}

template <typename SrcT, typename DestT>
static void Encode(const SrcT* aSrc, uint32_t aSrcLen, DestT* aDest) {
  while (aSrcLen >= 3) {
    Encode3to4(aSrc, aDest);
    aSrc += 3;
    aDest += 4;
    aSrcLen -= 3;
  }

  switch (aSrcLen) {
    case 2:
      Encode2to4(aSrc, aDest);
      break;
    case 1:
      Encode1to4(aSrc, aDest);
      break;
    case 0:
      break;
    default:
      MOZ_ASSERT_UNREACHABLE("coding error");
  }
}

// END base64 encode code copied and modified from NSPR.

template <typename T>
struct EncodeInputStream_State {
  unsigned char c[3];
  uint8_t charsOnStack;
  typename T::char_type* buffer;
};

template <typename T>
nsresult EncodeInputStream_Encoder(nsIInputStream* aStream, void* aClosure,
                                   const char* aFromSegment, uint32_t aToOffset,
                                   uint32_t aCount, uint32_t* aWriteCount) {
  MOZ_ASSERT(aCount > 0, "Er, what?");

  EncodeInputStream_State<T>* state =
      static_cast<EncodeInputStream_State<T>*>(aClosure);

  // We consume the whole data always.
  *aWriteCount = aCount;

  // If we have any data left from last time, encode it now.
  uint32_t countRemaining = aCount;
  const unsigned char* src = (const unsigned char*)aFromSegment;
  if (state->charsOnStack) {
    MOZ_ASSERT(state->charsOnStack == 1 || state->charsOnStack == 2);

    // Not enough data to compose a triple.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_b64_is_valid_stack(state->charsOnStack, countRemaining) != 0u) {
#else
    if (state->charsOnStack == 1 && countRemaining == 1) {
#endif
      state->charsOnStack = 2;
      state->c[1] = src[0];
      return NS_OK;
    }

    uint32_t consumed = 0;
    unsigned char firstSet[4];
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_b64_is_stack1(state->charsOnStack) != 0u) {
#else
    if (state->charsOnStack == 1) {
#endif
      firstSet[0] = state->c[0];
      firstSet[1] = src[0];
      firstSet[2] = src[1];
      firstSet[3] = '\0';
      consumed = 2;
    } else /* state->charsOnStack == 2 */ {
      firstSet[0] = state->c[0];
      firstSet[1] = state->c[1];
      firstSet[2] = src[0];
      firstSet[3] = '\0';
      consumed = 1;
    }

    Encode(firstSet, 3, state->buffer);
    state->buffer += 4;
    countRemaining -= consumed;
    src += consumed;
    state->charsOnStack = 0;

    // Nothing is left.
    if (!countRemaining) {
      return NS_OK;
    }
  }

  // Encode as many full triplets as possible.
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t encodeLength = fb_xpcom_b64_encode_triplet_len(countRemaining);
  MOZ_ASSERT(encodeLength % 3 == 0, "Should have an exact number of triplets!");
  Encode(src, encodeLength, state->buffer);
  state->buffer += fb_xpcom_b64_triplet_out_len(encodeLength);
  src += encodeLength;
  countRemaining = fb_xpcom_b64_rem_after_enc(countRemaining, encodeLength);

  if (fb_xpcom_b64_has_leftover(countRemaining) != 0u) {
    // We should never have a full triplet left at this point.
    MOZ_ASSERT(countRemaining < 3, "We should have encoded more!");
    state->c[0] = src[0];
    state->c[1] = fb_xpcom_b64_is_two_left(countRemaining) != 0u ? src[1] : '\0';
    state->charsOnStack = countRemaining;
  }
#else
  uint32_t encodeLength = countRemaining - countRemaining % 3;
  MOZ_ASSERT(encodeLength % 3 == 0, "Should have an exact number of triplets!");
  Encode(src, encodeLength, state->buffer);
  state->buffer += (encodeLength / 3) * 4;
  src += encodeLength;
  countRemaining -= encodeLength;

  if (countRemaining) {
    // We should never have a full triplet left at this point.
    MOZ_ASSERT(countRemaining < 3, "We should have encoded more!");
    state->c[0] = src[0];
    state->c[1] = (countRemaining == 2) ? src[1] : '\0';
    state->charsOnStack = countRemaining;
  }
#endif

  return NS_OK;
}

mozilla::Result<uint32_t, nsresult> CalculateBase64EncodedLength(
    const size_t aBinaryLen, const uint32_t aPrefixLen = 0) {
#ifdef MOZ_FIREBLOOD_GECKO
  const int64_t res = fb_xpcom_b64_encoded_len(
      static_cast<uint64_t>(aBinaryLen), aPrefixLen);
  if (res < 0) {
    return mozilla::Err(NS_ERROR_FAILURE);
  }
  return static_cast<uint32_t>(res);
#else
  mozilla::CheckedUint32 res = aBinaryLen;
  // base 64 encoded length is 4/3rds the length of the input data, rounded up
  res += 2;
  res /= 3;
  res *= 4;
  res += aPrefixLen;
  if (!res.isValid()) {
    return mozilla::Err(NS_ERROR_FAILURE);
  }
  return res.value();
#endif
}

template <typename T>
nsresult EncodeInputStream(nsIInputStream* aInputStream, T& aDest,
                           uint32_t aCount, uint32_t aOffset) {
  nsresult rv;
  uint64_t count64 = aCount;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64_is_zero_count(aCount) != 0u) {
#else
  if (!aCount) {
#endif
    rv = aInputStream->Available(&count64);
#ifdef MOZ_FIREBLOOD_GECKO
    if (NS_WARN_IF(fb_xpcom_b64c_avail_fail(static_cast<uint32_t>(rv)) != 0)) {
      return rv;
    }
#else
    if (NS_WARN_IF(NS_FAILED(rv))) {
      return rv;
    }
#endif
    // if count64 is over 4GB, it will be failed at the below condition,
    // then will return NS_ERROR_OUT_OF_MEMORY
    aCount = (uint32_t)count64;
  }

  const auto base64LenOrErr = CalculateBase64EncodedLength(count64, aOffset);
  if (base64LenOrErr.isErr()) {
    // XXX For some reason, it was NS_ERROR_OUT_OF_MEMORY here instead of
    // NS_ERROR_FAILURE, so we keep that.
    return NS_ERROR_OUT_OF_MEMORY;
  }

  auto handleOrErr = aDest.BulkWrite(base64LenOrErr.inspect(), aOffset, false);
  if (handleOrErr.isErr()) {
    return handleOrErr.unwrapErr();
  }

  auto handle = handleOrErr.unwrap();

  EncodeInputStream_State<T> state{
      .c = {'\0', '\0', '\0'},
      .charsOnStack = 0,
      .buffer = handle.Elements() + aOffset,
  };

  while (aCount > 0) {
    uint32_t read = 0;

    rv = aInputStream->ReadSegments(&EncodeInputStream_Encoder<T>,
                                    (void*)&state, aCount, &read);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_b64c_rseg_fail(static_cast<uint32_t>(rv)) != 0) {
#else
    if (NS_FAILED(rv)) {
#endif
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_b64_is_would_block(
              static_cast<uint32_t>(rv),
              static_cast<uint32_t>(NS_BASE_STREAM_WOULD_BLOCK)) != 0u) {
        MOZ_CRASH("Not implemented for async streams!");
      }
      if (fb_xpcom_b64_is_not_impl(
              static_cast<uint32_t>(rv),
              static_cast<uint32_t>(NS_ERROR_NOT_IMPLEMENTED)) != 0u) {
        MOZ_CRASH("Requires a stream that implements ReadSegments!");
      }
#else
      if (rv == NS_BASE_STREAM_WOULD_BLOCK) {
        MOZ_CRASH("Not implemented for async streams!");
      }
      if (rv == NS_ERROR_NOT_IMPLEMENTED) {
        MOZ_CRASH("Requires a stream that implements ReadSegments!");
      }
#endif
      return rv;
    }

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_b64_is_read_eof(read) != 0u) {
      break;
    }

    aCount = fb_xpcom_b64_sub_count(aCount, read);
  }

  // Finish encoding if anything is left
  if (fb_xpcom_b64_has_stack_chars(state.charsOnStack) != 0u) {
#else
    if (!read) {
      break;
    }

    aCount -= read;
  }

  // Finish encoding if anything is left
  if (state.charsOnStack) {
#endif
    Encode(state.c, state.charsOnStack, state.buffer);
    state.buffer += 4;
  }

  // If we encountered EOF before reading aCount bytes, the resulting string
  // could be shorter than predicted, so determine the length from the state.
  size_t trueLength = state.buffer - handle.Elements();
  handle.Finish(trueLength, false);

  return NS_OK;
}

// Maps an encoded character to a value in the Base64 alphabet, per
// RFC 4648, Table 1. Invalid input characters map to UINT8_MAX.

static const uint8_t kBase64DecodeTable[] = {
    // clang-format off
  /* 0 */  255, 255, 255, 255, 255, 255, 255, 255,
  /* 8 */  255, 255, 255, 255, 255, 255, 255, 255,
  /* 16 */ 255, 255, 255, 255, 255, 255, 255, 255,
  /* 24 */ 255, 255, 255, 255, 255, 255, 255, 255,
  /* 32 */ 255, 255, 255, 255, 255, 255, 255, 255,
  /* 40 */ 255, 255, 255,
  62 /* + */,
  255, 255, 255,
  63 /* / */,

  /* 48 */ /* 0 - 9 */ 52, 53, 54, 55, 56, 57, 58, 59,
  /* 56 */ 60, 61, 255, 255, 255, 255, 255, 255,

  /* 64 */ 255, /* A - Z */ 0, 1, 2, 3, 4, 5, 6,
  /* 72 */ 7, 8, 9, 10, 11, 12, 13, 14,
  /* 80 */ 15, 16, 17, 18, 19, 20, 21, 22,
  /* 88 */ 23, 24, 25, 255, 255, 255, 255, 255,
  /* 96 */ 255, /* a - z */ 26, 27, 28, 29, 30, 31, 32,
  /* 104 */ 33, 34, 35, 36, 37, 38, 39, 40,
  /* 112 */ 41, 42, 43, 44, 45, 46, 47, 48,
  /* 120 */ 49, 50, 51, 255, 255, 255, 255, 255,
};
static_assert(std::size(kBase64DecodeTable) == 0x80);
// clang-format on

template <typename T>
[[nodiscard]] bool Base64CharToValue(T aChar, uint8_t* aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  *aValue = fb_xpcom_b64_decode_val(static_cast<uint8_t>(aChar));
  return *aValue != 255;
#else
  size_t index = static_cast<uint8_t>(aChar);
  if (index >= std::size(kBase64DecodeTable)) {
    *aValue = 255;
    return false;
  }
  *aValue = kBase64DecodeTable[index];
  return *aValue != 255;
#endif
}

static const char kBase64URLAlphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static_assert(std::size(kBase64URLAlphabet) == 0x41);

// Maps an encoded character to a value in the Base64 URL alphabet, per
// RFC 4648, Table 2. Invalid input characters map to UINT8_MAX.
static const uint8_t kBase64URLDecodeTable[] = {
    // clang-format off
  255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255, 255, 255, 255,
  255, 255, 255, 255, 255,
  62 /* - */,
  255, 255,
  52, 53, 54, 55, 56, 57, 58, 59, 60, 61, /* 0 - 9 */
  255, 255, 255, 255, 255, 255, 255,
  0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
  16, 17, 18, 19, 20, 21, 22, 23, 24, 25, /* A - Z */
  255, 255, 255, 255,
  63 /* _ */,
  255,
  26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41,
  42, 43, 44, 45, 46, 47, 48, 49, 50, 51, /* a - z */
  255, 255, 255, 255, 255,
};
static_assert(std::size(kBase64URLDecodeTable) == 0x80);
// clang-format on

bool Base64URLCharToValue(char aChar, uint8_t* aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  *aValue = fb_xpcom_b64url_decode_val(static_cast<uint8_t>(aChar));
  return *aValue != 255;
#else
  uint8_t index = static_cast<uint8_t>(aChar);
  if (index >= std::size(kBase64URLDecodeTable)) {
    *aValue = 255;
    return false;
  }
  *aValue = kBase64URLDecodeTable[index];
  return *aValue != 255;
#endif
}

}  // namespace

namespace mozilla {

nsresult Base64EncodeInputStream(nsIInputStream* aInputStream,
                                 nsACString& aDest, uint32_t aCount,
                                 uint32_t aOffset) {
  return EncodeInputStream<nsACString>(aInputStream, aDest, aCount, aOffset);
}

nsresult Base64EncodeInputStream(nsIInputStream* aInputStream, nsAString& aDest,
                                 uint32_t aCount, uint32_t aOffset) {
  return EncodeInputStream<nsAString>(aInputStream, aDest, aCount, aOffset);
}

nsresult Base64Encode(const char* aBinary, uint32_t aBinaryLen,
                      Span<char> aBase64) {
  if (aBinaryLen == 0) {
    aBase64[0] = '\0';
    return NS_OK;
  }

  const auto base64LenOrErr = CalculateBase64EncodedLength(aBinaryLen);
  if (base64LenOrErr.isErr()) {
    return base64LenOrErr.inspectErr();
  }
  const uint32_t base64Len = base64LenOrErr.inspect();
  // Add one byte for null termination.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64_fits_buf(base64Len, static_cast<uint64_t>(aBase64.Length())) == 0u) {
#else
  if (base64Len >= aBase64.Length()) {
#endif
    aBase64[0] = '\0';
    return NS_ERROR_OUT_OF_MEMORY;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t outLen = 0;
    if (fb_base64_encode(reinterpret_cast<const uint8_t*>(aBinary), aBinaryLen,
                         reinterpret_cast<uint8_t*>(aBase64.data()), base64Len,
                         0, &outLen) == FB_OK &&
        outLen == base64Len) {
      aBase64[base64Len] = '\0';
      return NS_OK;
    }
  }
#endif
  Encode(aBinary, aBinaryLen, aBase64.data());
  aBase64[base64Len] = '\0';
  return NS_OK;
}

nsresult Base64Encode(const char* aBinary, uint32_t aBinaryLen,
                      char** aBase64) {
  if (aBinaryLen == 0) {
    *aBase64 = (char*)moz_xmalloc(1);
    (*aBase64)[0] = '\0';
    return NS_OK;
  }

  const auto base64LenOrErr = CalculateBase64EncodedLength(aBinaryLen);
  if (base64LenOrErr.isErr()) {
    *aBase64 = nullptr;
    return base64LenOrErr.inspectErr();
  }
  const uint32_t base64Len = base64LenOrErr.inspect();

  // Add one byte for null termination.
  UniqueFreePtr<char[]> base64((char*)malloc(base64Len + 1));
  if (!base64) {
    *aBase64 = nullptr;
    return NS_ERROR_OUT_OF_MEMORY;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t outLen = 0;
    if (fb_base64_encode(reinterpret_cast<const uint8_t*>(aBinary), aBinaryLen,
                         reinterpret_cast<uint8_t*>(base64.get()), base64Len,
                         0, &outLen) == FB_OK &&
        outLen == base64Len) {
      base64[base64Len] = '\0';
      *aBase64 = base64.release();
      return NS_OK;
    }
  }
#endif
  Encode(aBinary, aBinaryLen, base64.get());
  base64[base64Len] = '\0';

  *aBase64 = base64.release();
  return NS_OK;
}

template <bool Append = false, typename T, typename U>
static nsresult Base64EncodeHelper(const T* const aBinary,
                                   const size_t aBinaryLen, U& aBase64) {
  if (aBinaryLen == 0) {
    if (!Append) {
      aBase64.Truncate();
    }
    return NS_OK;
  }

  const uint32_t prefixLen = Append ? aBase64.Length() : 0;
  const auto base64LenOrErr =
      CalculateBase64EncodedLength(aBinaryLen, prefixLen);
  if (base64LenOrErr.isErr()) {
    return base64LenOrErr.inspectErr();
  }
  const uint32_t base64Len = base64LenOrErr.inspect();

  auto handleOrErr = aBase64.BulkWrite(base64Len, prefixLen, false);
  if (handleOrErr.isErr()) {
    return handleOrErr.unwrapErr();
  }

  auto handle = handleOrErr.unwrap();

  Encode(aBinary, aBinaryLen, handle.Elements() + prefixLen);
  handle.Finish(base64Len, false);
  return NS_OK;
}

nsresult Base64EncodeAppend(const char* aBinary, uint32_t aBinaryLen,
                            nsAString& aBase64) {
  return Base64EncodeHelper<true>(aBinary, aBinaryLen, aBase64);
}

nsresult Base64EncodeAppend(const char* aBinary, uint32_t aBinaryLen,
                            nsACString& aBase64) {
  return Base64EncodeHelper<true>(aBinary, aBinaryLen, aBase64);
}

nsresult Base64EncodeAppend(const nsACString& aBinary, nsACString& aBase64) {
  return Base64EncodeHelper<true>(aBinary.BeginReading(), aBinary.Length(),
                                  aBase64);
}

nsresult Base64EncodeAppend(const nsACString& aBinary, nsAString& aBase64) {
  return Base64EncodeHelper<true>(aBinary.BeginReading(), aBinary.Length(),
                                  aBase64);
}

nsresult Base64Encode(const char* aBinary, uint32_t aBinaryLen,
                      nsACString& aBase64) {
  return Base64EncodeHelper(aBinary, aBinaryLen, aBase64);
}

nsresult Base64Encode(const char* aBinary, uint32_t aBinaryLen,
                      nsAString& aBase64) {
  return Base64EncodeHelper(aBinary, aBinaryLen, aBase64);
}

nsresult Base64Encode(const nsACString& aBinary, nsACString& aBase64) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!aBinary.IsEmpty() && aBinary.Length() <= 192) {
    uint8_t fbOut[256];
    uint64_t fbOutLen = 0;
    if (fb_webapi_btoa(reinterpret_cast<const uint8_t*>(aBinary.BeginReading()),
                       static_cast<uint64_t>(aBinary.Length()), fbOut,
                       sizeof(fbOut), &fbOutLen) == 1) {
      aBase64.Assign(reinterpret_cast<const char*>(fbOut),
                     static_cast<size_t>(fbOutLen));
      return NS_OK;
    }
  }
#endif
  return Base64EncodeHelper(aBinary.BeginReading(), aBinary.Length(), aBase64);
}

nsresult Base64Encode(const nsACString& aBinary, nsAString& aBase64) {
  return Base64EncodeHelper(aBinary.BeginReading(), aBinary.Length(), aBase64);
}

nsresult Base64Encode(const nsAString& aBinary, nsAString& aBase64) {
  return Base64EncodeHelper(aBinary.BeginReading(), aBinary.Length(), aBase64);
}

template <typename T, typename U, typename Decoder>
static bool Decode4to3(const T* aSrc, U* aDest, Decoder aToVal) {
  uint8_t w, x, y, z;
  if (!aToVal(aSrc[0], &w) || !aToVal(aSrc[1], &x) || !aToVal(aSrc[2], &y) ||
      !aToVal(aSrc[3], &z)) {
    return false;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  uint8_t out[3];
  fb_xpcom_b64_decode_4to3(w, x, y, z, out);
  aDest[0] = U(out[0]);
  aDest[1] = U(out[1]);
  aDest[2] = U(out[2]);
#else
  aDest[0] = U(uint8_t(w << 2 | x >> 4));
  aDest[1] = U(uint8_t(x << 4 | y >> 2));
  aDest[2] = U(uint8_t(y << 6 | z));
#endif
  return true;
}

template <typename T, typename U, typename Decoder>
static bool Decode3to2(const T* aSrc, U* aDest, Decoder aToVal) {
  uint8_t w, x, y;
  if (!aToVal(aSrc[0], &w) || !aToVal(aSrc[1], &x) || !aToVal(aSrc[2], &y)) {
    return false;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  uint8_t out[2];
  fb_xpcom_b64_decode_3to2(w, x, y, out);
  aDest[0] = U(out[0]);
  aDest[1] = U(out[1]);
#else
  aDest[0] = U(uint8_t(w << 2 | x >> 4));
  aDest[1] = U(uint8_t(x << 4 | y >> 2));
#endif
  return true;
}

template <typename T, typename U, typename Decoder>
static bool Decode2to1(const T* aSrc, U* aDest, Decoder aToVal) {
  uint8_t w, x;
  if (!aToVal(aSrc[0], &w) || !aToVal(aSrc[1], &x)) {
    return false;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  aDest[0] = U(fb_xpcom_b64_decode_2to1(w, x));
#else
  aDest[0] = U(uint8_t(w << 2 | x >> 4));
#endif
  return true;
}

template <typename SrcT, typename DestT>
static nsresult Base64DecodeHelper(const SrcT* aBase64, uint32_t aBase64Len,
                                   DestT* aBinary, uint32_t* aBinaryLen) {
  MOZ_ASSERT(aBinary);

  const SrcT* input = aBase64;
  uint32_t inputLength = aBase64Len;
  DestT* binary = aBinary;
  uint32_t binaryLength = 0;

  // Handle trailing '=' characters.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64b_is_mult4(inputLength) != 0) {
    if (fb_xpcom_b64b_is_eq_pad(
            static_cast<uint16_t>(aBase64[inputLength - 1])) != 0) {
#else
  if (inputLength && (inputLength % 4 == 0)) {
    if (aBase64[inputLength - 1] == SrcT('=')) {
#endif
      if (aBase64[inputLength - 2] == SrcT('=')) {
        inputLength -= 2;
      } else {
        inputLength -= 1;
      }
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_xpcom_b64b_ge_4(inputLength) != 0) {
#else
  while (inputLength >= 4) {
#endif
    if (!Decode4to3(input, binary, Base64CharToValue<SrcT>)) {
      return NS_ERROR_INVALID_ARG;
    }

    input += 4;
#ifdef MOZ_FIREBLOOD_GECKO
    inputLength = fb_xpcom_b64b_sub_4(inputLength);
#else
    inputLength -= 4;
#endif
    binary += 3;
#ifdef MOZ_FIREBLOOD_GECKO
    binaryLength = fb_xpcom_b64b_add_3(binaryLength);
#else
    binaryLength += 3;
#endif
  }

  switch (inputLength) {
    case 3:
      if (!Decode3to2(input, binary, Base64CharToValue<SrcT>)) {
        return NS_ERROR_INVALID_ARG;
      }
#ifdef MOZ_FIREBLOOD_GECKO
      binaryLength = fb_xpcom_b64b_add_2(binaryLength);
#else
      binaryLength += 2;
#endif
      break;
    case 2:
      if (!Decode2to1(input, binary, Base64CharToValue<SrcT>)) {
        return NS_ERROR_INVALID_ARG;
      }
#ifdef MOZ_FIREBLOOD_GECKO
      binaryLength = fb_xpcom_b64b_add_1(binaryLength);
#else
      binaryLength += 1;
#endif
      break;
    case 1:
      return NS_ERROR_INVALID_ARG;
    case 0:
      break;
    default:
      MOZ_CRASH("Too many characters leftover");
  }

  aBinary[binaryLength] = DestT('\0');
  *aBinaryLen = binaryLength;

  return NS_OK;
}

nsresult Base64Decode(const char* aBase64, uint32_t aBase64Len, char** aBinary,
                      uint32_t* aBinaryLen) {
  // Check for overflow.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64b_overflow_div3(aBase64Len) != 0) {
#else
  if (aBase64Len > UINT32_MAX / 3) {
#endif
    *aBinaryLen = 0;
    return NS_ERROR_FAILURE;
  }

  // Don't ask PR_Base64Decode to decode the empty string.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64b_is_zero_len(aBase64Len) != 0) {
#else
  if (aBase64Len == 0) {
#endif
    *aBinary = (char*)moz_xmalloc(1);
    (*aBinary)[0] = '\0';
    *aBinaryLen = 0;
    return NS_OK;
  }

  *aBinary = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  *aBinaryLen = fb_xpcom_b64b_decoded_cap(aBase64Len);
#else
  *aBinaryLen = (aBase64Len * 3) / 4;
#endif

  // Add one byte for null termination.
  UniqueFreePtr<char[]> binary((char*)malloc(*aBinaryLen + 1));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64b_is_alloc_null(binary ? 1 : 0) != 0) {
#else
  if (!binary) {
#endif
    *aBinaryLen = 0;
    return NS_ERROR_OUT_OF_MEMORY;
  }

  nsresult rv =
      Base64DecodeHelper(aBase64, aBase64Len, binary.get(), aBinaryLen);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64b_rv_failed(static_cast<uint32_t>(rv)) != 0) {
#else
  if (NS_FAILED(rv)) {
#endif
    return rv;
  }

  *aBinary = binary.release();
  return NS_OK;
}

template <typename T, typename U>
static nsresult Base64DecodeString(const T& aBase64, U& aBinary) {
  aBinary.Truncate();

  // Check for overflow.
  if (aBase64.Length() > UINT32_MAX / 3) {
    return NS_ERROR_FAILURE;
  }

  // Don't decode the empty string
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64b_is_empty(aBase64.IsEmpty() ? 1 : 0) != 0) {
#else
  if (aBase64.IsEmpty()) {
#endif
    return NS_OK;
  }

  uint32_t binaryLen = ((aBase64.Length() * 3) / 4);

  auto handleOrErr = aBinary.BulkWrite(binaryLen, 0, false);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64b_is_err(handleOrErr.isErr() ? 1 : 0) != 0) {
#else
  if (handleOrErr.isErr()) {
#endif
    // Must not touch the handle if failing here, but we
    // already truncated the string at the top, so it's
    // unchanged.
    return handleOrErr.unwrapErr();
  }

  auto handle = handleOrErr.unwrap();

  nsresult rv = Base64DecodeHelper(aBase64.BeginReading(), aBase64.Length(),
                                   handle.Elements(), &binaryLen);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64c_dec_fail(static_cast<uint32_t>(rv)) != 0) {
    // Retruncate to match old semantics of this method.
    handle.Finish(0, true);
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    // Retruncate to match old semantics of this method.
    handle.Finish(0, true);
    return rv;
  }
#endif

  handle.Finish(binaryLen, true);
  return NS_OK;
}

nsresult Base64Decode(const nsACString& aBase64, nsACString& aBinary) {
  return Base64DecodeString(aBase64, aBinary);
}

nsresult Base64Decode(const nsAString& aBase64, nsAString& aBinary) {
  return Base64DecodeString(aBase64, aBinary);
}

nsresult Base64Decode(const nsAString& aBase64, nsACString& aBinary) {
  return Base64DecodeString(aBase64, aBinary);
}

nsresult Base64URLDecode(const nsACString& aBase64,
                         Base64URLDecodePaddingPolicy aPaddingPolicy,
                         FallibleTArray<uint8_t>& aBinary) {
  // Don't decode empty strings.
  if (aBase64.IsEmpty()) {
    aBinary.Clear();
    return NS_OK;
  }

  // Check for overflow.
  uint32_t base64Len = aBase64.Length();
  if (base64Len > UINT32_MAX / 3) {
    return NS_ERROR_FAILURE;
  }
  const char* base64 = aBase64.BeginReading();

  // The decoded length may be 1-2 bytes over, depending on the final quantum.
  uint32_t binaryLen = (base64Len * 3) / 4;

  // Determine whether to check for and ignore trailing padding.
  bool maybePadded = false;
  switch (aPaddingPolicy) {
    case Base64URLDecodePaddingPolicy::Require:
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_b64b_not_mult4(base64Len) != 0) {
#else
      if (base64Len % 4) {
#endif
        // Padded input length must be a multiple of 4.
        return NS_ERROR_INVALID_ARG;
      }
      maybePadded = true;
      break;

    case Base64URLDecodePaddingPolicy::Ignore:
      // Check for padding only if the length is a multiple of 4.
      maybePadded = !(base64Len % 4);
      break;

    // If we're expecting unpadded input, no need for additional checks.
    // `=` isn't in the decode table, so padded strings will fail to decode.
    default:
      MOZ_FALLTHROUGH_ASSERT("Invalid decode padding policy");
    case Base64URLDecodePaddingPolicy::Reject:
      break;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_b64b_maybe_pad_eq(
          maybePadded ? 1 : 0,
          maybePadded ? static_cast<uint8_t>(base64[base64Len - 1]) : 0) !=
      0) {
#else
  if (maybePadded && base64[base64Len - 1] == '=') {
#endif
    if (base64[base64Len - 2] == '=') {
      base64Len -= 2;
    } else {
      base64Len -= 1;
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_b64c_cap_fail(
                     aBinary.SetCapacity(binaryLen, mozilla::fallible) ? 1
                                                                       : 0) !=
                 0)) {
    return NS_ERROR_OUT_OF_MEMORY;
  }
#else
  if (NS_WARN_IF(!aBinary.SetCapacity(binaryLen, mozilla::fallible))) {
    return NS_ERROR_OUT_OF_MEMORY;
  }
#endif
  aBinary.SetLengthAndRetainStorage(binaryLen);
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t outLen = 0;
    if (aPaddingPolicy == Base64URLDecodePaddingPolicy::Reject) {
      const int32_t drc = fb_denc_base64url_nopad_decode(
          reinterpret_cast<const uint8_t*>(aBase64.BeginReading()),
          aBase64.Length(), aBinary.Elements(), binaryLen, &outLen);
      if (drc == 1) {
        aBinary.TruncateLength(static_cast<size_t>(outLen));
        return NS_OK;
      }
      if (drc == 0) {
        return NS_ERROR_INVALID_ARG;
      }
    }
    uint32_t fbFlags = FB_B64_URL_SAFE;
    switch (aPaddingPolicy) {
      case Base64URLDecodePaddingPolicy::Require:
        fbFlags |= FB_B64_PAD_REQUIRE;
        break;
      case Base64URLDecodePaddingPolicy::Ignore:
        fbFlags |= FB_B64_PAD_IGNORE;
        break;
      default:
      case Base64URLDecodePaddingPolicy::Reject:
        fbFlags |= FB_B64_PAD_REJECT;
        break;
    }
    const int32_t rc = fb_base64_decode(
        reinterpret_cast<const uint8_t*>(aBase64.BeginReading()),
        aBase64.Length(), aBinary.Elements(), binaryLen, fbFlags, &outLen);
    if (rc != FB_OK) {
      return NS_ERROR_INVALID_ARG;
    }
    aBinary.TruncateLength(static_cast<size_t>(outLen));
    return NS_OK;
  }
#endif
  uint8_t* binary = aBinary.Elements();

  for (; base64Len >= 4; base64Len -= 4) {
    if (!Decode4to3(base64, binary, Base64URLCharToValue)) {
      return NS_ERROR_INVALID_ARG;
    }
    base64 += 4;
    binary += 3;
  }

  if (base64Len == 3) {
    if (!Decode3to2(base64, binary, Base64URLCharToValue)) {
      return NS_ERROR_INVALID_ARG;
    }
    binary += 2;
  } else if (base64Len == 2) {
    if (!Decode2to1(base64, binary, Base64URLCharToValue)) {
      return NS_ERROR_INVALID_ARG;
    }
    binary += 1;
  } else if (base64Len) {
    return NS_ERROR_INVALID_ARG;
  }

  // Set the length to the actual number of decoded bytes.
  aBinary.TruncateLength(binary - aBinary.Elements());
  return NS_OK;
}

nsresult Base64URLEncode(uint32_t aBinaryLen, const uint8_t* aBinary,
                         Base64URLEncodePaddingPolicy aPaddingPolicy,
                         nsACString& aBase64) {
  aBase64.Truncate();
  // Don't encode empty strings.
  if (aBinaryLen == 0) {
    return NS_OK;
  }

  // Allocate a buffer large enough to hold the encoded string with padding.
  const auto base64LenOrErr = CalculateBase64EncodedLength(aBinaryLen);
  if (base64LenOrErr.isErr()) {
    return base64LenOrErr.inspectErr();
  }
  const uint32_t base64Len = base64LenOrErr.inspect();

  auto handleOrErr = aBase64.BulkWrite(base64Len, 0, false);
  if (handleOrErr.isErr()) {
    return handleOrErr.unwrapErr();
  }

  auto handle = handleOrErr.unwrap();

#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t outLen = 0;
    if (aPaddingPolicy == Base64URLEncodePaddingPolicy::Omit &&
        fb_denc_base64url_nopad_encode(
            aBinary, aBinaryLen,
            reinterpret_cast<uint8_t*>(handle.Elements()), base64Len,
            &outLen) == 1) {
      handle.Finish(static_cast<size_t>(outLen), true);
      return NS_OK;
    }
    uint32_t fbFlags = FB_B64_URL_SAFE;
    if (aPaddingPolicy == Base64URLEncodePaddingPolicy::Omit) {
      fbFlags |= FB_B64_OMIT_PAD;
    }
    if (fb_base64_encode(aBinary, aBinaryLen,
                         reinterpret_cast<uint8_t*>(handle.Elements()),
                         base64Len, fbFlags, &outLen) == FB_OK) {
      handle.Finish(static_cast<size_t>(outLen), true);
      return NS_OK;
    }
  }
#endif
  char* base64 = handle.Elements();

  uint32_t index = 0;
  for (; index + 3 <= aBinaryLen; index += 3) {
    *base64++ = kBase64URLAlphabet[aBinary[index] >> 2];
    *base64++ = kBase64URLAlphabet[((aBinary[index] & 0x3) << 4) |
                                   (aBinary[index + 1] >> 4)];
    *base64++ = kBase64URLAlphabet[((aBinary[index + 1] & 0xf) << 2) |
                                   (aBinary[index + 2] >> 6)];
    *base64++ = kBase64URLAlphabet[aBinary[index + 2] & 0x3f];
  }

  uint32_t remaining = aBinaryLen - index;
  if (remaining == 1) {
    *base64++ = kBase64URLAlphabet[aBinary[index] >> 2];
    *base64++ = kBase64URLAlphabet[((aBinary[index] & 0x3) << 4)];
  } else if (remaining == 2) {
    *base64++ = kBase64URLAlphabet[aBinary[index] >> 2];
    *base64++ = kBase64URLAlphabet[((aBinary[index] & 0x3) << 4) |
                                   (aBinary[index + 1] >> 4)];
    *base64++ = kBase64URLAlphabet[((aBinary[index + 1] & 0xf) << 2)];
  }

  uint32_t length = base64 - handle.Elements();
  if (aPaddingPolicy == Base64URLEncodePaddingPolicy::Include) {
    if (length % 4 == 2) {
      *base64++ = '=';
      *base64++ = '=';
      length += 2;
    } else if (length % 4 == 3) {
      *base64++ = '=';
      length += 1;
    }
  } else {
    MOZ_ASSERT(aPaddingPolicy == Base64URLEncodePaddingPolicy::Omit,
               "Invalid encode padding policy");
  }

  handle.Finish(length, false);
  return NS_OK;
}

}  // namespace mozilla
