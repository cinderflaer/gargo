/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodHpack.h"

#ifdef MOZ_FIREBLOOD_GECKO

namespace mozilla::net {

FirebloodHpack::~FirebloodHpack() { (void)Close(); }

bool FirebloodHpack::Open(uint32_t aMaxTableBytes) {
  (void)Close();
  mHandle = fb_hpack_open(aMaxTableBytes);
  return mHandle != 0;
}

int32_t FirebloodHpack::Close() {
  if (mHandle == 0) {
    return FB_OK;
  }
  int32_t rc = fb_hpack_close(mHandle);
  if (rc == FB_OK) {
    mHandle = 0;
  }
  return rc;
}

int32_t FirebloodHpack::SetMaxSize(uint32_t aMaxTableBytes) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_hpack_set_max_size(mHandle, aMaxTableBytes);
}

int32_t FirebloodHpack::DecodeBlock(const uint8_t* aBlock, size_t aBlockLen,
                                    uint8_t* aOutText, size_t aOutTextCap,
                                    uint64_t* aOutTextLen,
                                    FbHpackHeader* aOutHeaders,
                                    size_t aMaxHeaders,
                                    uint64_t* aOutHeaderCount) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_hpack_decode_block(mHandle, aBlock, aBlockLen, aOutText,
                               aOutTextCap, aOutTextLen, aOutHeaders,
                               aMaxHeaders, aOutHeaderCount);
}

int32_t FirebloodHpack::EncodeHeader(const uint8_t* aName, size_t aNameLen,
                                     const uint8_t* aVal, size_t aValLen,
                                     uint32_t aFlags, uint8_t* aOutBuf,
                                     size_t aOutCap, uint64_t* aOutLen) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_hpack_encode_header(mHandle, aName, aNameLen, aVal, aValLen, aFlags,
                                aOutBuf, aOutCap, aOutLen);
}

bool FirebloodHpack::GetStats(FbHpackStats* aOut) const {
  return mHandle != 0 && aOut != nullptr &&
         fb_hpack_stats(mHandle, aOut) == FB_OK;
}

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO
