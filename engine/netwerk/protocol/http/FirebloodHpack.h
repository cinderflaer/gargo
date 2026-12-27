/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_net_FirebloodHpack_h
#define mozilla_net_FirebloodHpack_h

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstddef>
#include <cstdint>

#include "fireblood_gecko/fireblood_gecko.h"

namespace mozilla::net {

/**
 * RAII C++ adapter over libfireblood_gecko's RFC 7541 HTTP/2 HPACK codec
 * (61 static entries, bounded dynamic table, canonical Huffman decoder).
 */
class FirebloodHpack final {
 public:
  FirebloodHpack() = default;
  ~FirebloodHpack();

  FirebloodHpack(const FirebloodHpack&) = delete;
  FirebloodHpack& operator=(const FirebloodHpack&) = delete;

  bool Open(uint32_t aMaxTableBytes = 4096);
  int32_t Close();
  bool IsOpen() const { return mHandle != 0; }

  int32_t SetMaxSize(uint32_t aMaxTableBytes);
  int32_t DecodeBlock(const uint8_t* aBlock, size_t aBlockLen,
                      uint8_t* aOutText, size_t aOutTextCap,
                      uint64_t* aOutTextLen, FbHpackHeader* aOutHeaders,
                      size_t aMaxHeaders, uint64_t* aOutHeaderCount);
  int32_t EncodeHeader(const uint8_t* aName, size_t aNameLen,
                       const uint8_t* aVal, size_t aValLen, uint32_t aFlags,
                       uint8_t* aOutBuf, size_t aOutCap, uint64_t* aOutLen);
  bool GetStats(FbHpackStats* aOut) const;

 private:
  uint64_t mHandle = 0;
};

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO

#endif  // mozilla_net_FirebloodHpack_h
