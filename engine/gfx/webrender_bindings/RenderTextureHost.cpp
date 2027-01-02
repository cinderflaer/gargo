/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "RenderTextureHost.h"

#include "GLContext.h"
#include "RenderThread.h"
#include "mozilla/ProfilerMarkers.h"
#include "mozilla/layers/CompositorThread.h"
#include "mozilla/layers/TextureHost.h"
#include "mozilla/webrender/RenderThread.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace wr {

void ActivateBindAndTexParameteri(gl::GLContext* aGL, GLenum aActiveTexture,
                                  GLenum aBindTarget, GLuint aBindTexture) {
  aGL->fActiveTexture(aActiveTexture);
  aGL->fBindTexture(aBindTarget, aBindTexture);
  // Initialize the mip filters to linear by default.
  aGL->fTexParameteri(aBindTarget, LOCAL_GL_TEXTURE_MIN_FILTER,
                      LOCAL_GL_LINEAR);
  aGL->fTexParameteri(aBindTarget, LOCAL_GL_TEXTURE_MAG_FILTER,
                      LOCAL_GL_LINEAR);
}

void RenderTextureHostUsageInfo::OnVideoPresent(int aFrameId,
                                                uint32_t aDurationMs) {
  MOZ_RELEASE_ASSERT(RenderThread::IsInRenderThread());

  const auto maxPresentWaitDurationMs = 2;
  const auto maxSlowPresentCount = 5;

  mVideoPresentFrameId = aFrameId;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rtx_is_fast_wait(aDurationMs,
                              static_cast<uint32_t>(maxPresentWaitDurationMs))) {
#else
  if (aDurationMs < maxPresentWaitDurationMs) {
#endif
    mSlowPresentCount = 0;
    return;
  }

  mSlowPresentCount++;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rtx_is_slow_limit(static_cast<uint32_t>(mSlowPresentCount),
                               static_cast<uint32_t>(maxSlowPresentCount))) {
#else
  if (mSlowPresentCount <= maxSlowPresentCount) {
#endif
    return;
  }

  DisableVideoOverlay();

  gfxCriticalNoteOnce << "Video swapchain present is slow";

  nsPrintfCString marker("Video swapchain present is slow");
  PROFILER_MARKER_TEXT("DisableOverlay", GRAPHICS, {}, marker);
}

void RenderTextureHostUsageInfo::OnCompositorEndFrame(int aFrameId,
                                                      uint32_t aDurationMs) {
  MOZ_RELEASE_ASSERT(RenderThread::IsInRenderThread());

  const auto maxCommitWaitDurationMs = 20;
  const auto maxSlowCommitCount = 5;

  // Check if video was presented in current frame.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rtx_frame_differs(mVideoPresentFrameId, aFrameId)) {
#else
  if (mVideoPresentFrameId != aFrameId) {
#endif
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rtx_is_fast_wait(aDurationMs,
                              static_cast<uint32_t>(maxCommitWaitDurationMs))) {
#else
  if (aDurationMs < maxCommitWaitDurationMs) {
#endif
    mSlowCommitCount = 0;
    return;
  }

  mSlowCommitCount++;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rtx_is_slow_limit(static_cast<uint32_t>(mSlowCommitCount),
                               static_cast<uint32_t>(maxSlowCommitCount))) {
#else
  if (mSlowCommitCount <= maxSlowCommitCount) {
#endif
    return;
  }

  gfxCriticalNoteOnce << "Video swapchain is slow";

  nsPrintfCString marker("Video swapchain is slow");
  PROFILER_MARKER_TEXT("DisableOverlay", GRAPHICS, {}, marker);
}

RenderTextureHost::RenderTextureHost() : mIsFromDRMSource(false) {
  MOZ_COUNT_CTOR(RenderTextureHost);
}

RenderTextureHost::~RenderTextureHost() {
  MOZ_RELEASE_ASSERT(RenderThread::IsInRenderThread());
  MOZ_COUNT_DTOR(RenderTextureHost);
  if (mDestroyedCallback) {
    mDestroyedCallback();
  }
}

wr::WrExternalImage RenderTextureHost::Lock(uint8_t aChannelIndex,
                                            gl::GLContext* aGL) {
  return InvalidToWrExternalImage();
}

wr::WrExternalImage RenderTextureHost::LockSWGL(uint8_t aChannelIndex,
                                                void* aContext,
                                                RenderCompositor* aCompositor) {
  return InvalidToWrExternalImage();
}

RefPtr<layers::TextureSource> RenderTextureHost::CreateTextureSource(
    layers::TextureSourceProvider* aProvider) {
  return nullptr;
}

RefPtr<RenderTextureHostUsageInfo> RenderTextureHost::GetOrMergeUsageInfo(
    const MutexAutoLock& aProofOfMapLock,
    RefPtr<RenderTextureHostUsageInfo> aUsageInfo) {
  MOZ_RELEASE_ASSERT(layers::CompositorThreadHolder::IsInCompositorThread());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_rtx_both_usage_present(mRenderTextureHostUsageInfo != nullptr ? 1 : 0,
                                    aUsageInfo != nullptr ? 1 : 0)) {
    if (fb_gfx_rtx_same_usage(
            static_cast<uint64_t>(reinterpret_cast<uintptr_t>(mRenderTextureHostUsageInfo.get())),
            static_cast<uint64_t>(reinterpret_cast<uintptr_t>(aUsageInfo.get())))) {
      return mRenderTextureHostUsageInfo;
    }

    // Merge 2 RenderTextureHostUsageInfos to one RenderTextureHostUsageInfo.

    const bool overlayDisabled =
        fb_gfx_rtx_or_bool(
            mRenderTextureHostUsageInfo->VideoOverlayDisabled() ? 1 : 0,
            aUsageInfo->VideoOverlayDisabled() ? 1 : 0) != 0;
#else
  if (mRenderTextureHostUsageInfo && aUsageInfo) {
    if (mRenderTextureHostUsageInfo == aUsageInfo) {
      return mRenderTextureHostUsageInfo;
    }

    // Merge 2 RenderTextureHostUsageInfos to one RenderTextureHostUsageInfo.

    const bool overlayDisabled =
        mRenderTextureHostUsageInfo->VideoOverlayDisabled() ||
        aUsageInfo->VideoOverlayDisabled();
#endif

    // If mRenderTextureHostUsageInfo and aUsageInfo are different objects, keep
    // the older one.
    RefPtr<RenderTextureHostUsageInfo> usageInfo = [&]() {
      if (aUsageInfo->mCreationTimeStamp <
          mRenderTextureHostUsageInfo->mCreationTimeStamp) {
        return aUsageInfo;
      }
      return mRenderTextureHostUsageInfo;
    }();

    // Merge info.
    if (overlayDisabled) {
      usageInfo->DisableVideoOverlay();
    }
    mRenderTextureHostUsageInfo = usageInfo;
  } else if (aUsageInfo && !mRenderTextureHostUsageInfo) {
    mRenderTextureHostUsageInfo = aUsageInfo;
  }

  if (!mRenderTextureHostUsageInfo) {
    MOZ_ASSERT(!aUsageInfo);
    mRenderTextureHostUsageInfo = new RenderTextureHostUsageInfo;
  }

  MOZ_ASSERT(mRenderTextureHostUsageInfo);
  MOZ_ASSERT_IF(aUsageInfo && aUsageInfo->VideoOverlayDisabled(),
                mRenderTextureHostUsageInfo->VideoOverlayDisabled());

  return mRenderTextureHostUsageInfo;
}

RefPtr<RenderTextureHostUsageInfo> RenderTextureHost::GetTextureHostUsageInfo(
    const MutexAutoLock& aProofOfMapLock) {
  MOZ_RELEASE_ASSERT(RenderThread::IsInRenderThread());

  return mRenderTextureHostUsageInfo;
}

}  // namespace wr
}  // namespace mozilla
