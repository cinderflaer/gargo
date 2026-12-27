/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodSurfaceStore.h"

#ifdef MOZ_FIREBLOOD_GECKO

namespace mozilla::image {

void FirebloodSurfaceStore::PinnedView::Reset() {
  if (mHandle != 0) {
    fb_surf_unlock(mHandle);
    mHandle = 0;
    mData = nullptr;
    mLen = 0;
  }
}

/* static */
uint64_t FirebloodSurfaceStore::Create(uint32_t aWidth, uint32_t aHeight,
                                       uint32_t aStride, uint32_t aFormat,
                                       const uint8_t* aPixels, size_t aLen) {
  return fb_surf_create(aWidth, aHeight, aStride, aFormat, aPixels, aLen);
}

/* static */
uint64_t FirebloodSurfaceStore::CreateNoEvict(uint64_t aPoolId, uint32_t aWidth,
                                              uint32_t aHeight,
                                              uint32_t aStride,
                                              uint32_t aFormat,
                                              const uint8_t* aPixels,
                                              size_t aLen) {
  return fb_surf_create_no_evict(aPoolId, aWidth, aHeight, aStride, aFormat,
                                 aPixels, aLen);
}

/* static */
int32_t FirebloodSurfaceStore::Compress(uint64_t aHandle,
                                        uint64_t* aOutCompressedBytes) {
  return fb_surf_compress(aHandle, aOutCompressedBytes);
}

/* static */
FirebloodSurfaceStore::PinnedView FirebloodSurfaceStore::Lock(
    uint64_t aHandle) {
  if (aHandle == 0) {
    return PinnedView();
  }
  uint64_t len = 0;
  const uint8_t* data = fb_surf_lock_pixels(aHandle, &len);
  if (!data) {
    return PinnedView();
  }
  return PinnedView(aHandle, data, static_cast<size_t>(len));
}

/* static */
bool FirebloodSurfaceStore::Destroy(uint64_t aHandle) {
  return aHandle != 0 && fb_surf_destroy(aHandle) == FB_OK;
}

/* static */
uint64_t FirebloodSurfaceStore::EvictIdle(uint64_t aNowMs,
                                          uint64_t aIdleThresholdMs) {
  return fb_surf_evict_idle(aNowMs, aIdleThresholdMs);
}

/* static */
bool FirebloodSurfaceStore::GetStats(FbSurfaceStats* aOut) {
  return aOut != nullptr && fb_surf_stats(aOut) == FB_OK;
}

}  // namespace mozilla::image

#endif  // MOZ_FIREBLOOD_GECKO
