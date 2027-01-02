/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "RenderSharedSurfaceTextureHost.h"

#include "mozilla/gfx/Logging.h"
#include "mozilla/layers/ImageDataSerializer.h"
#include "mozilla/layers/SourceSurfaceSharedData.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace wr {

RenderSharedSurfaceTextureHost::RenderSharedSurfaceTextureHost(
    gfx::SourceSurfaceSharedDataWrapper* aSurface)
    : mSurface(aSurface), mMap(), mLocked(false) {
  MOZ_COUNT_CTOR_INHERITED(RenderSharedSurfaceTextureHost, RenderTextureHost);
  MOZ_ASSERT(aSurface);
}

RenderSharedSurfaceTextureHost::~RenderSharedSurfaceTextureHost() {
  MOZ_COUNT_DTOR_INHERITED(RenderSharedSurfaceTextureHost, RenderTextureHost);
}

wr::WrExternalImage RenderSharedSurfaceTextureHost::Lock(uint8_t aChannelIndex,
                                                         gl::GLContext* aGL) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rsst_need_lock(mLocked ? 1 : 0)) {
    if (NS_WARN_IF(fb_gfx_rsst_map_failed(
            mSurface->Map(gfx::DataSourceSurface::MapType::READ, &mMap) ? 1 : 0))) {
      return InvalidToWrExternalImage();
    }
    mLocked = true;
  }

  const uint64_t byteLen =
      fb_gfx_rsst_byte_size(mMap.mStride, mSurface->GetSize().height);
  if (byteLen == 0) {
    return InvalidToWrExternalImage();
  }
  return RawDataToWrExternalImage(mMap.mData, static_cast<size_t>(byteLen));
#else
  if (!mLocked) {
    if (NS_WARN_IF(
            !mSurface->Map(gfx::DataSourceSurface::MapType::READ, &mMap))) {
      return InvalidToWrExternalImage();
    }
    mLocked = true;
  }

  return RawDataToWrExternalImage(mMap.mData,
                                  mMap.mStride * mSurface->GetSize().height);
#endif
}

void RenderSharedSurfaceTextureHost::Unlock() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rsst_is_locked(mLocked ? 1 : 0)) {
#else
  if (mLocked) {
#endif
    mSurface->Unmap();
    mLocked = false;
  }
}

size_t RenderSharedSurfaceTextureHost::Bytes() {
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<size_t>(fb_gfx_rsst_bytes_total(
      static_cast<uint64_t>(mSurface->Stride()),
      static_cast<uint64_t>(mSurface->GetSize().height)));
#else
  return mSurface->Stride() * mSurface->GetSize().height;
#endif
}

size_t RenderSharedSurfaceTextureHost::GetPlaneCount() const { return 1; }

gfx::SurfaceFormat RenderSharedSurfaceTextureHost::GetFormat() const {
  return mSurface->GetFormat();
}

gfx::ColorDepth RenderSharedSurfaceTextureHost::GetColorDepth() const {
  return gfx::ColorDepth::COLOR_8;
}

bool RenderSharedSurfaceTextureHost::MapPlane(RenderCompositor* aCompositor,
                                              uint8_t aChannelIndex,
                                              PlaneInfo& aPlaneInfo) {
  if (NS_WARN_IF(
          !mSurface->Map(gfx::DataSourceSurface::MapType::READ, &mMap))) {
    return false;
  }
  aPlaneInfo.mData = mMap.mData;
  aPlaneInfo.mStride = mMap.mStride;
  aPlaneInfo.mSize = mSurface->GetSize();
  return true;
}

void RenderSharedSurfaceTextureHost::UnmapPlanes() { mSurface->Unmap(); }

}  // namespace wr
}  // namespace mozilla
