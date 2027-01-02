/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "CanvasRenderer.h"

#include "BuildConstants.h"
#include "PersistentBufferProvider.h"
#include "WebGLTypes.h"
#include "ipc/KnowsCompositor.h"
#include "mozilla/StaticPrefs_webgl.h"
#include "mozilla/gfx/gfxVars.h"
#include "nsICanvasRenderingContextInternal.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#ifdef MOZ_WIDGET_GTK
#  include "mozilla/widget/DMABufDevice.h"
#  include "mozilla/widget/DMABufSurface.h"
#endif

namespace mozilla {
namespace layers {

CanvasRendererData::CanvasRendererData() = default;
CanvasRendererData::~CanvasRendererData() = default;

// -

BorrowedSourceSurface::BorrowedSourceSurface(
    PersistentBufferProvider* const returnTo,
    const RefPtr<gfx::SourceSurface> surf)
    : mReturnTo(returnTo), mSurf(surf) {}

BorrowedSourceSurface::~BorrowedSourceSurface() {
  if (mReturnTo) {
    auto forgettable = mSurf;
    mReturnTo->ReturnSnapshot(forgettable.forget());
  }
}

// -

CanvasRenderer::CanvasRenderer() { MOZ_COUNT_CTOR(CanvasRenderer); }

CanvasRenderer::~CanvasRenderer() { MOZ_COUNT_DTOR(CanvasRenderer); }

void CanvasRenderer::Initialize(const CanvasRendererData& aData) {
  mData = aData;
}

bool CanvasRenderer::IsDataValid(const CanvasRendererData& aData) const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_crend_data_valid(
             mData.GetContext() == aData.GetContext() ? 1 : 0) != 0;
#else
  return mData.GetContext() == aData.GetContext();
#endif
}

std::shared_ptr<BorrowedSourceSurface> CanvasRenderer::BorrowSnapshot(
    const bool requireAlphaPremult) const {
  const auto context = mData.GetContext();
  if (!context) return nullptr;
  RefPtr<PersistentBufferProvider> provider = context->GetBufferProvider();

  RefPtr<gfx::SourceSurface> ss;

  if (provider) {
    ss = provider->BorrowSnapshot();
  }
  if (!ss) {
    provider = nullptr;
    ss = context->GetFrontBufferSnapshot(requireAlphaPremult);
  }
  if (!ss) return nullptr;

  return std::make_shared<BorrowedSourceSurface>(provider, ss);
}

void CanvasRenderer::FirePreTransactionCallback() const {
  const auto context = mData.GetContext();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_crend_do_callback(mData.mDoPaintCallbacks ? 1 : 0,
                               context ? 1 : 0) == 0) {
    return;
  }
#else
  if (!mData.mDoPaintCallbacks) return;
  if (!context) return;
#endif
  context->OnBeforePaintTransaction();
}

void CanvasRenderer::FireDidTransactionCallback() const {
  const auto context = mData.GetContext();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_crend_do_callback(mData.mDoPaintCallbacks ? 1 : 0,
                               context ? 1 : 0) == 0) {
    return;
  }
#else
  if (!mData.mDoPaintCallbacks) return;
  if (!context) return;
#endif
  context->OnDidPaintTransaction();
}

TextureType TexTypeForWebgl(KnowsCompositor* const knowsCompositor,
                            bool aIsWebglOop) {
  if (!knowsCompositor) return TextureType::Unknown;
  const auto layersBackend = knowsCompositor->GetCompositorBackendType();

  switch (layersBackend) {
    case LayersBackend::LAYERS_LAST:
      MOZ_CRASH("Unexpected LayersBackend::LAYERS_LAST");

    case LayersBackend::LAYERS_NONE:
      return TextureType::Unknown;

    case LayersBackend::LAYERS_WR:
      break;
  }

  if (kIsWindows) {
    if (knowsCompositor->SupportsD3D11()) {
      return TextureType::D3D11;
    }
  }
  if (kIsMacOS) {
    return TextureType::MacIOSurface;
  }

#ifdef MOZ_WIDGET_GTK
  if (kIsLinux) {
#  ifdef MOZ_FIREBLOOD_GECKO
    if (fb_gfx_crend_use_dmabuf(
            knowsCompositor->UsingSoftwareWebRender() ? 0 : 1,
            widget::DMABufDevice::IsDMABufWebGLEnabled() ? 1 : 0) != 0) {
      return TextureType::DMABUF;
    }
#  else
    if (!knowsCompositor->UsingSoftwareWebRender() &&
        widget::DMABufDevice::IsDMABufWebGLEnabled()) {
      return TextureType::DMABUF;
    }
#  endif
  }
#endif

  if (kIsAndroid) {
    if (gfx::gfxVars::UseAHardwareBufferSharedSurfaceWebglOop()) {
      return TextureType::AndroidHardwareBuffer;
    }
    // EGLimages cannot be shared cross-process, so only use if webgl is
    // out-of-process.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_gfx_crend_use_egl_img(
            aIsWebglOop ? 1 : 0,
            gfx::gfxVars::UseWebRenderANGLE() ? 0 : 1,
            StaticPrefs::webgl_enable_egl_image() ? 1 : 0) != 0) {
      return TextureType::EGLImage;
    }
#else
    if (aIsWebglOop && !gfx::gfxVars::UseWebRenderANGLE() &&
        StaticPrefs::webgl_enable_egl_image()) {
      return TextureType::EGLImage;
    }
#endif
  }

  return TextureType::Unknown;
}

}  // namespace layers
}  // namespace mozilla
