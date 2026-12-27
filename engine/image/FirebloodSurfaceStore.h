/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef mozilla_image_FirebloodSurfaceStore_h
#define mozilla_image_FirebloodSurfaceStore_h

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstddef>
#include <cstdint>

#include "fireblood_gecko/fireblood_gecko.h"

namespace mozilla::image {

/**
 * RAII C++ adapter over libfireblood_gecko's 16-shard compressed RGBA8/BGRA8
 * surface cache. Inactive surfaces with pin_count == 0 are zstd-compressed and
 * their backing pages released back to the OS.
 */
class FirebloodSurfaceStore final {
 public:
  class PinnedView final {
   public:
    PinnedView() = default;
    PinnedView(uint64_t aHandle, const uint8_t* aData, size_t aLen)
        : mHandle(aHandle), mData(aData), mLen(aLen) {}
    ~PinnedView() { Reset(); }

    PinnedView(const PinnedView&) = delete;
    PinnedView& operator=(const PinnedView&) = delete;

    PinnedView(PinnedView&& aOther) noexcept
        : mHandle(aOther.mHandle), mData(aOther.mData), mLen(aOther.mLen) {
      aOther.mHandle = 0;
      aOther.mData = nullptr;
      aOther.mLen = 0;
    }

    PinnedView& operator=(PinnedView&& aOther) noexcept {
      if (this != &aOther) {
        Reset();
        mHandle = aOther.mHandle;
        mData = aOther.mData;
        mLen = aOther.mLen;
        aOther.mHandle = 0;
        aOther.mData = nullptr;
        aOther.mLen = 0;
      }
      return *this;
    }

    explicit operator bool() const { return mData != nullptr; }
    const uint8_t* Data() const { return mData; }
    size_t Length() const { return mLen; }

    void Reset();

   private:
    uint64_t mHandle = 0;
    const uint8_t* mData = nullptr;
    size_t mLen = 0;
  };

  static uint64_t Create(uint32_t aWidth, uint32_t aHeight, uint32_t aStride,
                         uint32_t aFormat, const uint8_t* aPixels,
                         size_t aLen);
  static uint64_t CreateNoEvict(uint64_t aPoolId, uint32_t aWidth,
                                uint32_t aHeight, uint32_t aStride,
                                uint32_t aFormat, const uint8_t* aPixels,
                                size_t aLen);
  static int32_t Compress(uint64_t aHandle, uint64_t* aOutCompressedBytes);
  static PinnedView Lock(uint64_t aHandle);
  static bool Destroy(uint64_t aHandle);
  static uint64_t EvictIdle(uint64_t aNowMs, uint64_t aIdleThresholdMs);
  static bool GetStats(FbSurfaceStats* aOut);
};

}  // namespace mozilla::image

#endif  // MOZ_FIREBLOOD_GECKO

#endif  // mozilla_image_FirebloodSurfaceStore_h
