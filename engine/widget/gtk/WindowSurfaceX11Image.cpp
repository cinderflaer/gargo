/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "WindowSurfaceX11Image.h"

#include <X11/Xutil.h>

#include <bit>

#include "X11UndefineNone.h"
#include "gfxPlatform.h"
#include "mozilla/gfx/2D.h"
#include "mozilla/gfx/Logging.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla::widget {

using namespace mozilla::gfx;

WindowSurfaceX11Image::WindowSurfaceX11Image(Display* aDisplay, Window aWindow,
                                             Visual* aVisual,
                                             unsigned int aDepth)
    : WindowSurfaceX11(aDisplay, aWindow, aVisual, aDepth) {}

WindowSurfaceX11Image::~WindowSurfaceX11Image() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_wsx11i_has_gc(mGC ? 1 : 0) != 0) {
#else
  if (mGC) {
#endif
    XFreeGC(mDisplay, mGC);
  }
}

already_AddRefed<gfx::DrawTarget> WindowSurfaceX11Image::Lock(
    const LayoutDeviceIntRegion& aRegion) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_wsx11i_format_unknown(
          mFormat == SurfaceFormat::UNKNOWN ? 1 : 0) != 0) {
#else
  if (mFormat == SurfaceFormat::UNKNOWN) {
#endif
    gfxCriticalNoteOnce << "Unsupported X11 visual, depth " << mDepth;
    return nullptr;
  }

  gfx::IntRect bounds = aRegion.GetBounds().ToUnknownRect();
  gfx::IntSize size(bounds.XMost(), bounds.YMost());

#ifdef MOZ_FIREBLOOD_GECKO
  const bool hasSurf = mImageSurface != nullptr;
  const gfx::IntSize surfSize =
      hasSurf ? mImageSurface->GetSize() : gfx::IntSize();
  if (fb_widget_wsx11i_needs_alloc(hasSurf ? 1 : 0, size.width, size.height,
                                   surfSize.width, surfSize.height) != 0) {
#else
  if (!mImageSurface || !(size <= mImageSurface->GetSize())) {
#endif
    mImageSurface =
        Factory::CreateDataSourceSurface(size, mFormat, /* aZero = */ true);
    if (!mImageSurface) {
      return nullptr;
    }
  }

  // Report BGRX / RGBX as BGRA / RGBA to the draw target. The alpha channel
  // will be discarded when we put the image.
  SurfaceFormat format = mImageSurface->GetFormat();
  if (format == SurfaceFormat::B8G8R8X8) {
    format = SurfaceFormat::B8G8R8A8;
  } else if (format == SurfaceFormat::R8G8B8X8) {
    format = SurfaceFormat::R8G8B8A8;
  }

  return gfxPlatform::CreateDrawTargetForData(mImageSurface->GetData(),
                                              mImageSurface->GetSize(),
                                              mImageSurface->Stride(), format);
}

void WindowSurfaceX11Image::Commit(
    const LayoutDeviceIntRegion& aInvalidRegion) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_wsx11i_commit_skip(mImageSurface ? 1 : 0,
                                   aInvalidRegion.IsEmpty() ? 1 : 0) != 0) {
#else
  if (!mImageSurface || aInvalidRegion.IsEmpty()) {
#endif
    return;
  }

  if (!mGC) {
    mGC = XCreateGC(mDisplay, mWindow, 0, nullptr);
    if (!mGC) {
      return;
    }
  }

  IntRect surfaceRect(IntPoint(), mImageSurface->GetSize());
  XImage* image = XCreateImage(
      mDisplay, mVisual, mDepth, ZPixmap, 0,
      reinterpret_cast<char*>(mImageSurface->GetData()), surfaceRect.width,
      surfaceRect.height, 32, mImageSurface->Stride());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_wsx11i_has_image(image ? 1 : 0) == 0) {
#else
  if (!image) {
#endif
    return;
  }
  // The 8888 formats have a fixed in-memory byte order, while the packed
  // _UINT16 / _UINT32 formats are stored in native endianness.
  const bool nativeByteOrder = mFormat == SurfaceFormat::R5G6B5_UINT16 ||
                               mFormat == SurfaceFormat::R10G10B10A2_UINT32 ||
                               mFormat == SurfaceFormat::R10G10B10X2_UINT32;
#ifdef MOZ_FIREBLOOD_GECKO
  image->byte_order =
      fb_widget_wsx11i_is_big_endian_order(
          nativeByteOrder ? 1 : 0,
          std::endian::native == std::endian::big ? 1 : 0) != 0
          ? MSBFirst
          : LSBFirst;
#else
  image->byte_order = nativeByteOrder && std::endian::native == std::endian::big
                          ? MSBFirst
                          : LSBFirst;
#endif
  for (auto iter = aInvalidRegion.RectIter(); !iter.Done(); iter.Next()) {
    IntRect r = iter.Get().ToUnknownRect().Intersect(surfaceRect);
    if (!r.IsEmpty()) {
      XPutImage(mDisplay, mWindow, mGC, image, r.x, r.y, r.x, r.y, r.width,
                r.height);
    }
  }
  // The pixel data is owned by mImageSurface.
  image->data = nullptr;
  XDestroyImage(image);
  XFlush(mDisplay);
}

}  // namespace mozilla::widget
