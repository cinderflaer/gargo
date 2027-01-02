/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "gfxPlatformWorker.h"

#include "mozilla/ThreadLocal.h"
#include "mozilla/dom/WorkerCommon.h"
#include "mozilla/dom/WorkerRef.h"
#include "mozilla/gfx/2D.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::dom;
using namespace mozilla::gfx;

MOZ_THREAD_LOCAL(gfxPlatformWorker*) gfxPlatformWorker::sInstance;

/* static */ gfxPlatformWorker* gfxPlatformWorker::Get() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_gpwk_tls_init_failed(sInstance.init() ? 1 : 0)) {
    return nullptr;
  }

  gfxPlatformWorker* instance = sInstance.get();
  if (fb_gfx_gpwk_has_instance(instance ? 1 : 0)) {
    return instance;
  }

  WorkerPrivate* workerPrivate = GetCurrentThreadWorkerPrivate();
  if (!fb_gfx_gpwk_has_worker_private(workerPrivate ? 1 : 0)) {
    return nullptr;
  }

  RefPtr<WeakWorkerRef> workerRef = WeakWorkerRef::Create(
      workerPrivate, []() { gfxPlatformWorker::Shutdown(); });
  if (!fb_gfx_gpwk_has_worker_ref(workerRef ? 1 : 0)) {
    return nullptr;
  }
#else
  if (!sInstance.init()) {
    return nullptr;
  }

  gfxPlatformWorker* instance = sInstance.get();
  if (instance) {
    return instance;
  }

  WorkerPrivate* workerPrivate = GetCurrentThreadWorkerPrivate();
  if (!workerPrivate) {
    return nullptr;
  }

  RefPtr<WeakWorkerRef> workerRef = WeakWorkerRef::Create(
      workerPrivate, []() { gfxPlatformWorker::Shutdown(); });
  if (!workerRef) {
    return nullptr;
  }
#endif

  instance = new gfxPlatformWorker(std::move(workerRef));
  sInstance.set(instance);
  return instance;
}

/* static */ void gfxPlatformWorker::Shutdown() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_gpwk_tls_init_failed(sInstance.init() ? 1 : 0)) {
    return;
  }

  gfxPlatformWorker* instance = sInstance.get();
  if (!fb_gfx_gpwk_has_instance(instance ? 1 : 0)) {
    return;
  }
#else
  if (!sInstance.init()) {
    return;
  }

  gfxPlatformWorker* instance = sInstance.get();
  if (!instance) {
    return;
  }
#endif

  sInstance.set(nullptr);
  delete instance;
}

gfxPlatformWorker::gfxPlatformWorker(RefPtr<WeakWorkerRef>&& aWorkerRef)
    : mWorkerRef(std::move(aWorkerRef)) {}

gfxPlatformWorker::~gfxPlatformWorker() = default;

RefPtr<mozilla::gfx::DrawTarget>
gfxPlatformWorker::ScreenReferenceDrawTarget() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_gpwk_need_ref_dt(mScreenReferenceDrawTarget ? 1 : 0)) {
#else
  if (!mScreenReferenceDrawTarget) {
#endif
    mScreenReferenceDrawTarget = Factory::CreateDrawTarget(
        BackendType::SKIA, IntSize(1, 1), SurfaceFormat::B8G8R8A8);
  }
  return mScreenReferenceDrawTarget;
}
