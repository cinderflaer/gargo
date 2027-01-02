/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "CompositorWidget.h"

#include "GLConsts.h"
#include "VsyncDispatcher.h"
#include "mozilla/gfx/2D.h"
#include "nsIWidget.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla {
namespace widget {

CompositorWidget::CompositorWidget(const layers::CompositorOptions& aOptions)
    : mOptions(aOptions) {}

CompositorWidget::~CompositorWidget() = default;

already_AddRefed<gfx::DrawTarget> CompositorWidget::StartRemoteDrawing() {
  return nullptr;
}

void CompositorWidget::CleanupRemoteDrawing() { mLastBackBuffer = nullptr; }

already_AddRefed<gfx::DrawTarget> CompositorWidget::GetBackBufferDrawTarget(
    gfx::DrawTarget* aScreenTarget, const gfx::IntRect& aRect,
    bool* aOutIsCleared) {
  MOZ_ASSERT(aScreenTarget);
  gfx::SurfaceFormat format =
#ifdef MOZ_FIREBLOOD_GECKO
      fb_widget_comp_is_bgrx(
          aScreenTarget->GetFormat() == gfx::SurfaceFormat::B8G8R8X8 ? 1u : 0u)
          ? gfx::SurfaceFormat::B8G8R8X8
          : gfx::SurfaceFormat::B8G8R8A8;
#else
      aScreenTarget->GetFormat() == gfx::SurfaceFormat::B8G8R8X8
          ? gfx::SurfaceFormat::B8G8R8X8
          : gfx::SurfaceFormat::B8G8R8A8;
#endif
  gfx::IntSize size = aRect.Size();
  gfx::IntSize clientSize = Max(size, GetClientSize().ToUnknownSize());

  *aOutIsCleared = false;
  // Re-use back buffer if possible
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_comp_bb_needs_recreate(
          mLastBackBuffer ? 1u : 0u,
          (mLastBackBuffer &&
           mLastBackBuffer->GetBackendType() == aScreenTarget->GetBackendType())
              ? 1u
              : 0u,
          (mLastBackBuffer && mLastBackBuffer->GetFormat() == format) ? 1u : 0u,
          (mLastBackBuffer && mLastBackBuffer->GetSize() == clientSize) ? 1u
                                                                        : 0u)) {
#else
  if (!mLastBackBuffer ||
      mLastBackBuffer->GetBackendType() != aScreenTarget->GetBackendType() ||
      mLastBackBuffer->GetFormat() != format ||
      mLastBackBuffer->GetSize() != clientSize) {
#endif
    mLastBackBuffer =
        aScreenTarget->CreateSimilarDrawTarget(clientSize, format);
    *aOutIsCleared = true;
  }
  return do_AddRef(mLastBackBuffer);
}

already_AddRefed<gfx::SourceSurface> CompositorWidget::EndBackBufferDrawing() {
#ifdef MOZ_FIREBLOOD_GECKO
  RefPtr<gfx::SourceSurface> surface =
      fb_widget_comp_has_last_buf(mLastBackBuffer ? 1u : 0u)
          ? mLastBackBuffer->Snapshot()
          : nullptr;
#else
  RefPtr<gfx::SourceSurface> surface =
      mLastBackBuffer ? mLastBackBuffer->Snapshot() : nullptr;
#endif
  return surface.forget();
}

uint32_t CompositorWidget::GetGLFrameBufferFormat() { return LOCAL_GL_RGBA; }

RefPtr<VsyncObserver> CompositorWidget::GetVsyncObserver() const {
  // This should only used when the widget is in the GPU process, and should be
  // implemented by IPDL-enabled CompositorWidgets.
  // GPU process does not have a CompositorVsyncDispatcher.
  MOZ_ASSERT_UNREACHABLE("Must be implemented by derived class");
  return nullptr;
}

LayoutDeviceIntRegion CompositorWidget::GetTransparentRegion() {
  // By default, we check the transparency mode to determine if the widget is
  // transparent, and if so, designate the entire widget drawing area as
  // transparent. Widgets wanting more complex transparency region determination
  // should override this method.
  auto* widget = RealWidget();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_comp_is_transparent(
          widget ? 1u : 0u,
          (widget && widget->GetTransparencyMode() == TransparencyMode::Opaque)
              ? 1u
              : 0u,
          (widget && widget->WidgetPaintsBackground()) ? 1u : 0u)) {
    return LayoutDeviceIntRect(LayoutDeviceIntPoint(0, 0), GetClientSize());
  }
#else
  if (!widget || widget->GetTransparencyMode() != TransparencyMode::Opaque ||
      widget->WidgetPaintsBackground()) {
    return LayoutDeviceIntRect(LayoutDeviceIntPoint(0, 0), GetClientSize());
  }
#endif
  return LayoutDeviceIntRegion();
}

}  // namespace widget
}  // namespace mozilla
