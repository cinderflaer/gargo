/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "SharedSurfaceDMABUF.h"

#include "GLContextEGL.h"
#include "MozFramebuffer.h"
#include "gfxPlatform.h"
#include "mozilla/gfx/gfxVars.h"
#include "mozilla/layers/LayersSurfaces.h"  // for SurfaceDescriptor, etc
#include "mozilla/widget/DMABufDevice.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::gl {

/*static*/
UniquePtr<SharedSurface_DMABUF> SharedSurface_DMABUF::Create(
    const SharedSurfaceDesc& desc) {
  RefPtr<DMABufSurface> surface;
  UniquePtr<MozFramebuffer> fb;

  const auto flags = static_cast<DMABufSurfaceFlags>(
      DMABUF_SCANOUT | DMABUF_TEXTURE | DMABUF_USE_MODIFIERS | DMABUF_ALPHA);
  surface = DMABufSurfaceRGBA::CreateDMABufSurface(desc.gl, desc.size.width,
                                                   desc.size.height, flags);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ssd_has_surface_and_tex(surface ? 1 : 0,
                                      (surface && surface->CreateTextures(desc.gl)) ? 1 : 0)) {
#else
  if (!surface || !surface->CreateTextures(desc.gl)) {
#endif
    return nullptr;
  }
  surface->SetColorPrimaries(desc.colorSpace);
  surface->SetTransferFunction(desc.transferFunction);
  const auto tex = surface->GetTexture();
  fb = MozFramebuffer::CreateForBacking(desc.gl, desc.size, 0, false, false,
                                        LOCAL_GL_TEXTURE_2D, tex);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ssd_has_fb(fb ? 1 : 0)) return nullptr;
#else
  if (!fb) return nullptr;
#endif

  return AsUnique(new SharedSurface_DMABUF(desc, std::move(fb), surface));
}

SharedSurface_DMABUF::SharedSurface_DMABUF(const SharedSurfaceDesc& desc,
                                           UniquePtr<MozFramebuffer> fb,
                                           const RefPtr<DMABufSurface> surface)
    : SharedSurface(desc, std::move(fb)), mSurface(surface) {}

SharedSurface_DMABUF::~SharedSurface_DMABUF() {
  const auto& gl = mDesc.gl;
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ssd_has_gl_for_release(gl ? 1 : 0, (gl && gl->MakeCurrent()) ? 1 : 0)) {
#else
  if (!gl || !gl->MakeCurrent()) {
#endif
    return;
  }
  mSurface->ReleaseTextures();
}

void SharedSurface_DMABUF::ProducerReleaseImpl() { mSurface->FenceSet(); }

void SharedSurface_DMABUF::WaitForBufferOwnership() { mSurface->FenceWait(); }

Maybe<layers::SurfaceDescriptor> SharedSurface_DMABUF::ToSurfaceDescriptor() {
  layers::SurfaceDescriptor desc;
  if (!mSurface->Serialize(desc)) return {};
  return Some(desc);
}

/*static*/
UniquePtr<SurfaceFactory_DMABUF> SurfaceFactory_DMABUF::Create(GLContext& gl) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ssd_factory_enabled(
          widget::DMABufDevice::IsDMABufWebGLEnabled() ? 1 : 0)) {
#else
  if (!widget::DMABufDevice::IsDMABufWebGLEnabled()) {
#endif
    return nullptr;
  }

  auto dmabufFactory = std::make_unique<SurfaceFactory_DMABUF>(gl);
  if (dmabufFactory->CanCreateSurface(gl)) {
    return dmabufFactory;
  }

  LOGDMABUF(
      ("SurfaceFactory_DMABUF::Create() failed, fallback to SW buffers.\n"));
  widget::DMABufDevice::DisableDMABufWebGL();
  return nullptr;
}

bool SurfaceFactory_DMABUF::CanCreateSurface(GLContext& gl) {
  UniquePtr<SharedSurface> test =
      CreateShared(gfx::IntSize(1, 1), gfx::ColorSpace2::SRGB);
  if (!test) {
    LOGDMABUF((
        "SurfaceFactory_DMABUF::CanCreateSurface() failed to create surface."));
    return false;
  }
  auto desc = test->ToSurfaceDescriptor();
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ssd_has_desc(desc ? 1 : 0)) {
#else
  if (!desc) {
#endif
    LOGDMABUF(
        ("SurfaceFactory_DMABUF::CanCreateSurface() failed to serialize "
         "surface."));
    return false;
  }
  RefPtr<DMABufSurface> importedSurface =
      DMABufSurface::CreateDMABufSurface(*desc);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ssd_import_ready(
          importedSurface ? 1 : 0,
          (importedSurface && importedSurface->CreateTextures(&gl)) ? 1 : 0)) {
    if (!importedSurface) {
      LOGDMABUF((
          "SurfaceFactory_DMABUF::CanCreateSurface() failed to import surface."));
    } else {
      LOGDMABUF(
          ("SurfaceFactory_DMABUF::CanCreateSurface() failed to create texture "
           "over surface."));
    }
    return false;
  }
#else
  if (!importedSurface) {
    LOGDMABUF((
        "SurfaceFactory_DMABUF::CanCreateSurface() failed to import surface."));
    return false;
  }
  if (!importedSurface->CreateTextures(&gl)) {
    LOGDMABUF(
        ("SurfaceFactory_DMABUF::CanCreateSurface() failed to create texture "
         "over surface."));
    return false;
  }
#endif
  return true;
}

SurfaceFactory_DMABUF::SurfaceFactory_DMABUF(GLContext& gl)
    : SurfaceFactory({&gl, SharedSurfaceType::EGLSurfaceDMABUF,
                      layers::TextureType::DMABUF, true}) {}
}  // namespace mozilla::gl
