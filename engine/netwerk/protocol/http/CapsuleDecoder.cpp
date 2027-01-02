/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "CapsuleDecoder.h"

#include "ErrorList.h"
#include "mozilla/net/NeqoHttp3Conn.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

CapsuleDecoder::CapsuleDecoder(const uint8_t* aData, size_t aLength) {
  NeqoDecoder::Init(aData, aLength, getter_AddRefs(mDecoder));
}

CapsuleDecoder::~CapsuleDecoder() = default;

template <>
Maybe<uint32_t> CapsuleDecoder::DecodeUint<uint32_t>() {
  uint32_t res = 0;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cdec_u32_ok(mDecoder->DecodeUint32(&res) ? 1u : 0u) != 0) {
#else
  if (mDecoder->DecodeUint32(&res)) {
#endif
    return Some(res);
  }
  return Nothing();
}

size_t CapsuleDecoder::BytesRemaining() { return mDecoder->Remaining(); }

size_t CapsuleDecoder::CurrentPos() { return mDecoder->Offset(); }

Maybe<uint64_t> CapsuleDecoder::DecodeVarint() {
  uint64_t v = 0;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cdec_varint_ok(mDecoder->DecodeVarint(&v) ? 1u : 0u) != 0) {
#else
  if (mDecoder->DecodeVarint(&v)) {
#endif
    return Some(v);
  }

  return Nothing();
}

// Decodes arbitrary data: returns a span over the next n bytes, if available.
Maybe<mozilla::Span<const uint8_t>> CapsuleDecoder::Decode(size_t n) {
  const uint8_t* buffer = nullptr;
  uint32_t length = 0;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_http_cdec_bytes_ok(mDecoder->Decode(n, &buffer, &length) ? 1u : 0u) !=
      0) {
#else
  if (mDecoder->Decode(n, &buffer, &length)) {
#endif
    return Some(mozilla::Span<const uint8_t>(buffer, length));
  }

  return Nothing();
}

mozilla::Span<const uint8_t> CapsuleDecoder::GetRemaining() {
  const uint8_t* buffer = nullptr;
  uint32_t length = 0;
  mDecoder->DecodeRemainder(&buffer, &length);
  return mozilla::Span<const uint8_t>(buffer, length);
}

}  // namespace mozilla::net
