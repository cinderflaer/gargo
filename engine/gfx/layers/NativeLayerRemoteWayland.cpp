/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/layers/NativeLayerRemoteWayland.h"

#include <utility>

#include "mozilla/gfx/Logging.h"
#include "mozilla/layers/LayersSurfaces.h"
#include "mozilla/layers/SurfacePoolWayland.h"
#include "mozilla/webrender/RenderLinuxTextureHost.h"
#include "mozilla/webrender/RenderThread.h"
#include "mozilla/widget/DMABufSurface.h"
#include "mozilla/widget/SHMBufSurface.h"
#include "mozilla/widget/WaylandBuffer.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace layers {

using gfx::IntPoint;
using gfx::IntRect;
using gfx::IntRegion;
using gfx::IntSize;
using gfx::Matrix4x4;

NativeLayerRemoteWayland::NativeLayerRemoteWayland(
    const IntSize& aSize, bool aIsOpaque,
    SurfacePoolHandleWayland* aSurfacePoolHandle,
    RefPtr<widget::DRMFormat> aDRMFormat)
    : mDRMFormat(std::move(aDRMFormat)), mIsOpaque(aIsOpaque) {
  // We need a surface handler for this type of layer.
  mSurfaceHandler.emplace(aSize, aSurfacePoolHandle);
}

NativeLayerRemoteWayland::NativeLayerRemoteWayland(bool aIsOpaque)
    : mIsOpaque(aIsOpaque) {}

NativeLayerRemoteWayland::NativeLayerRemoteWayland(gfx::DeviceColor aColor)
#ifdef MOZ_FIREBLOOD_GECKO
    : mColor(Some(aColor)),
      mIsOpaque(fb_gfx_nlrw_color_is_opaque(aColor.a) != 0) {}
#else
    : mColor(Some(aColor)), mIsOpaque(aColor.a >= 1.0f) {}
#endif

NativeLayerRemoteWayland::~NativeLayerRemoteWayland() {
  if (mSurfaceHandler) {
    mSurfaceHandler->DiscardBackbuffersLocked(nullptr, /* aForce */ true);
  }
  if (mCommandQueue) {
    mCommandQueue->AppendCommand(mozilla::layers::CommandLayerDestroyed(
        reinterpret_cast<uint64_t>(this)));
  }
}

void NativeLayerRemoteWayland::AttachExternalImage(
    wr::RenderTextureHost* aExternalImage) {
  MOZ_ASSERT(XRE_IsGPUProcess());
  MOZ_ASSERT(!mSurfaceHandler);

  RefPtr<BufferSurface> surface;
  if (auto* linuxHost = aExternalImage->AsRenderLinuxTextureHost()) {
    surface = linuxHost->GetSurface();
  }
  if (!surface) {
    gfxCriticalNoteOnce << "ExternalImage is not RenderLinuxTextureHost";
    return;
  }

  auto lastSurface = reinterpret_cast<uintptr_t>(surface.get());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_nlrw_same_surface_ptr(static_cast<uint64_t>(mLastExternalSurface),
                                   static_cast<uint64_t>(lastSurface))) {
#else
  if (mLastExternalSurface == lastSurface) {
#endif
    return;
  }
  mLastExternalSurface = lastSurface;

  // The parent process can only present DMABuf surfaces.
  if (auto* shmSurface = surface->GetAsSHMBufSurface()) {
    surface = shmSurface->UploadToDMABufSurface(
        wr::RenderThread::Get()->SingletonGL());
    if (!surface) {
      gfxCriticalNoteOnce << "SHM->DMABuf conversion failed.";
      mExternalImage = nullptr;
      mDirtyChangedSurface = true;
      return;
    }
    surface->DisableRecycle();
  }

  IntSize size = surface->GetSize(0);
  auto displayRect = IntRect(IntPoint{}, size);
#ifdef MOZ_FIREBLOOD_GECKO
  mDirtyLayerInfo |=
      fb_gfx_nlrw_rect_edges_changed(mDisplayRect.IsEqualEdges(displayRect) ? 1 : 0) != 0;
#else
  mDirtyLayerInfo |= !mDisplayRect.IsEqualEdges(displayRect);
#endif
  mDisplayRect = displayRect;
  mSize = size;
  mIsDRM = aExternalImage->IsFromDRMSource();
  mIsHDR = surface->IsHDRSurface();
  mExternalImage = widget::WaylandBuffer::Create(surface);
  mDirtyChangedSurface = true;
}

RefPtr<GpuFence> NativeLayerRemoteWayland::GetGpuFence() { return nullptr; }

IntSize NativeLayerRemoteWayland::GetSize() {
  if (mSurfaceHandler) {
    return mSurfaceHandler->Size();
  }
  return mSize;
}

void NativeLayerRemoteWayland::SetPosition(const IntPoint& aPosition) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_nlrw_pos_changed(mPosition.x, mPosition.y, aPosition.x,
                              aPosition.y)) {
#else
  if (mPosition != aPosition) {
#endif
    mDirtyLayerInfo = true;
    mPosition = aPosition;
  }
}

IntPoint NativeLayerRemoteWayland::GetPosition() { return mPosition; }

void NativeLayerRemoteWayland::SetTransform(const Matrix4x4& aTransform) {
  MOZ_ASSERT(aTransform.IsRectilinear());

  if (mTransform != aTransform) {
    mDirtyLayerInfo = true;
    mTransform = aTransform;
  }
}

Matrix4x4 NativeLayerRemoteWayland::GetTransform() { return mTransform; }

void NativeLayerRemoteWayland::SetSamplingFilter(
    gfx::SamplingFilter aSamplingFilter) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_nlrw_filter_changed(static_cast<int32_t>(mSamplingFilter),
                                 static_cast<int32_t>(aSamplingFilter))) {
#else
  if (mSamplingFilter != aSamplingFilter) {
#endif
    mDirtyLayerInfo = true;
    mSamplingFilter = aSamplingFilter;
  }
}

gfx::SamplingFilter NativeLayerRemoteWayland::SamplingFilter() {
  return mSamplingFilter;
}

IntRect NativeLayerRemoteWayland::GetRect() {
  return IntRect(mPosition, GetSize());
}

bool NativeLayerRemoteWayland::IsOpaque() { return mIsOpaque; }

void NativeLayerRemoteWayland::SetClipRect(
    const Maybe<gfx::IntRect>& aClipRect) {
  if (mClipRect != aClipRect) {
    mDirtyLayerInfo = true;
    mClipRect = aClipRect;
  }
}

Maybe<gfx::IntRect> NativeLayerRemoteWayland::ClipRect() { return mClipRect; }

void NativeLayerRemoteWayland::SetRoundedClipRect(
    const Maybe<gfx::RoundedRect>& aRoundedClipRect) {
  if (mRoundedClipRect != aRoundedClipRect) {
    mDirtyLayerInfo = true;
    mRoundedClipRect = aRoundedClipRect;
  }
}

Maybe<gfx::RoundedRect> NativeLayerRemoteWayland::RoundedClipRect() {
  return mRoundedClipRect;
}

gfx::IntRect NativeLayerRemoteWayland::CurrentSurfaceDisplayRect() {
  return mDisplayRect;
}

void NativeLayerRemoteWayland::SetSurfaceIsFlipped(bool aIsFlipped) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_nlrw_flip_changed(SurfaceIsFlipped() ? 1 : 0, aIsFlipped ? 1 : 0)) {
#else
  if (SurfaceIsFlipped() != aIsFlipped) {
#endif
    mDirtyLayerInfo = true;
    if (mSurfaceHandler) {
      mSurfaceHandler->SetSurfaceIsFlipped(aIsFlipped);
    } else {
      mSurfaceIsFlipped = aIsFlipped;
    }
  }
}

bool NativeLayerRemoteWayland::SurfaceIsFlipped() {
  if (mSurfaceHandler) {
    return mSurfaceHandler->SurfaceIsFlipped();
  }
  return mSurfaceIsFlipped;
}

RefPtr<gfx::DrawTarget> NativeLayerRemoteWayland::NextSurfaceAsDrawTarget(
    const IntRect& aDisplayRect, const IntRegion& aUpdateRegion,
    gfx::BackendType aBackendType) {
  MOZ_ASSERT(mSurfaceHandler);
  return mSurfaceHandler->NextSurfaceAsDrawTarget(
      nullptr, aDisplayRect, aUpdateRegion, aBackendType, mDRMFormat);
}

Maybe<GLuint> NativeLayerRemoteWayland::NextSurfaceAsFramebuffer(
    const IntRect& aDisplayRect, const IntRegion& aUpdateRegion,
    bool aNeedsDepth) {
  MOZ_ASSERT(mSurfaceHandler);
  return mSurfaceHandler->NextSurfaceAsFramebuffer(
      nullptr, aDisplayRect, aUpdateRegion, aNeedsDepth, mDRMFormat);
}

RefPtr<widget::WaylandBuffer> NativeLayerRemoteWayland::FrontBuffer() {
  if (mSurfaceHandler) {
    return mSurfaceHandler->FrontBuffer();
  }
  return mExternalImage;
}

void NativeLayerRemoteWayland::NotifySurfaceReady() {
  MOZ_ASSERT(mSurfaceHandler);
  mSurfaceHandler->NotifySurfaceReady(nullptr);

  IntRect displayRect = mSurfaceHandler->DisplayRect();
  mDirtyLayerInfo |= !mDisplayRect.IsEqualEdges(displayRect);
  mDisplayRect = displayRect;
  mDirtyChangedSurface = true;
}

void NativeLayerRemoteWayland::DiscardBackbuffers() {
  MOZ_ASSERT(mSurfaceHandler);
  mSurfaceHandler->DiscardBackbuffersLocked(nullptr, /* aForce */ false);
}

void NativeLayerRemoteWayland::ExportFrontBufferSurface(
    Maybe<SurfaceTransferWaylandBuffer>& aDesc) {
  RefPtr<widget::WaylandBuffer> buffer = FrontBuffer();
  if (!buffer) {
    gfxCriticalNoteOnce << "Failed to get WaylandBuffer.";
    return;
  }
  BufferSurface* surface = buffer->GetSurface();
  if (!surface) {
    gfxCriticalNoteOnce << "Failed to get BufferSurface.";
    return;
  }

  SurfaceTransferWaylandBuffer surfaceDesc;
  if (auto* dmabuf = surface->GetAsDMABufSurface()) {
    SurfaceDescriptor dmabufDesc;
    if (!dmabuf->Serialize(dmabufDesc)) {
      gfxCriticalNoteOnce << "Failed to serialize DMABufSurface.";
      return;
    }
    surfaceDesc = std::move(dmabufDesc.get_SurfaceDescriptorDMABuf());
  } else if (auto* shmSurface = surface->GetAsSHMBufSurface()) {
    SurfaceDescriptorSHMSurface shmDesc;
    if (!shmSurface->Serialize(shmDesc)) {
      gfxCriticalNoteOnce << "Failed to serialize SHM BufferSurface.";
      return;
    }
    surfaceDesc = std::move(shmDesc);
  } else {
    gfxCriticalNoteOnce << "Failed to serialize BufferSurface.";
    return;
  }

  // Hold a global reference while the descriptor is in flight, so the
  // buffer isn't recycled before the parent process imports it. The
  // parent releases this reference once it has imported the surface.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_nlrw_should_add_global_ref(surface->GetGlobalRefCountFd() ? 1 : 0)) {
#else
  if (surface->GetGlobalRefCountFd()) {
#endif
    surface->GlobalRefAdd();
  }
  aDesc = Some(std::move(surfaceDesc));
}

void NativeLayerRemoteWayland::FlushDirtyLayerInfoToCommandQueue() {
  auto ID = reinterpret_cast<uint64_t>(this);

  if (mDirtyChangedSurface) {
    Maybe<SurfaceTransferWaylandBuffer> desc;
    ExportFrontBufferSurface(desc);
    mCommandQueue->AppendCommand(mozilla::layers::CommandChangedSurface(
        ID, mozilla::layers::SurfaceTransferWayland(std::move(desc)), IsDRM(),
        IsHDR(), GetSize()));
    mDirtyChangedSurface = false;
  }

  if (mDirtyLayerInfo) {
    mCommandQueue->AppendCommand(mozilla::layers::CommandLayerInfo(
        ID, GetPosition(), CurrentSurfaceDisplayRect(), ClipRect(),
        RoundedClipRect(), GetTransform(), SamplingFilter(),
        SurfaceIsFlipped()));
    mDirtyLayerInfo = false;
  }
}

}  // namespace layers
}  // namespace mozilla
