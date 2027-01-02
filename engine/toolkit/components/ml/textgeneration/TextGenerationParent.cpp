/* -*- Mode: C++; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "TextGenerationParent.h"

#include "mozilla/StaticPrefs_browser.h"
#include "nsThreadUtils.h"

#include "mozilla/hwinference/HWInferenceProcess.h"
#include "mozilla/hwinference/HWInferenceLog.h"
#include "mozilla/hwinference/HWInferenceParent.h"
#include "mozilla/ipc/Endpoint.h"
#include "mozilla/ipc/UtilityProcessManager.h"
#include "mozilla/ml/MLProfilerMarkers.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::hwinference {

#define LOGD(fmt, ...) \
  MOZ_LOG_FMT(gHWInferenceLog, LogLevel::Debug, fmt, ##__VA_ARGS__)

TextGenerationParent::TextGenerationParent(
    RefPtr<ipc::UtilityProcessKeepAlive> aKeepAlive, bool aProcessReused)
    : mKeepAlive(std::move(aKeepAlive)), mProcessReused(aProcessReused) {}

TextGenerationParent::~TextGenerationParent() = default;

/* static */
already_AddRefed<TextGenerationParent> TextGenerationParent::Create(
    const ipc::FileDescriptor& aModel, const TextGenerationOptions& aOptions) {
  AssertIsOnMainThread();
  const bool processReused = HWInferenceProcess::Browser().IsUp();
  const TimeStamp spawnStart = TimeStamp::Now();
  RefPtr<ipc::UtilityProcessKeepAlive> keepAlive =
      HWInferenceProcess::Browser().Acquire();
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_tgp_has_keepalive(keepAlive != nullptr)) {
#else
  if (!keepAlive) {
#endif
    LOGD("{} - the browser HWInference process failed to launch", __func__);
    PROFILER_MARKER(ML_HWINFERENCE_PROCESS_TRACK, ML_SETUP,
                    MarkerTiming::IntervalUntilNowFrom(spawnStart),
                    MLFailedMarker, "process spawn"_ns, "launch refused"_ns);
    return nullptr;
  }
  RefPtr<HWInferenceParent> process = HWInferenceProcess::Browser().Actor();
  if (!processReused) {
    process->WhenReady()->Then(
        GetMainThreadSerialEventTarget(), __func__,
        [spawnStart]() {
          PROFILER_MARKER(ML_HWINFERENCE_PROCESS_TRACK, ML_SETUP,
                          MarkerTiming::IntervalUntilNowFrom(spawnStart),
                          MLProcessSpawnMarker,
                          (TimeStamp::Now() - spawnStart).ToMilliseconds());
        },
        [spawnStart]() {
          PROFILER_MARKER(ML_HWINFERENCE_PROCESS_TRACK, ML_SETUP,
                          MarkerTiming::IntervalUntilNowFrom(spawnStart),
                          MLFailedMarker, "process spawn"_ns,
                          "process never came up"_ns);
        });
  }

  ipc::Endpoint<PTextGenerationParent> parentEnd;
  ipc::Endpoint<PTextGenerationChild> childEnd;
  MOZ_ALWAYS_SUCCEEDS(PTextGeneration::CreateEndpoints(&parentEnd, &childEnd));
  RefPtr<TextGenerationParent> generator =
      new TextGenerationParent(std::move(keepAlive), processReused);
  MOZ_ALWAYS_TRUE(parentEnd.Bind(generator));
  process->StartTextGeneration(std::move(childEnd), aModel, aOptions);
  return generator.forget();
}

RefPtr<TextGenerationParent::ReadyPromise> TextGenerationParent::WhenReady() {
  if (mLoaded) {
    return ReadyPromise::CreateAndResolve(*mLoaded, __func__);
  }
  if (mLoadFailure) {
    return ReadyPromise::CreateAndReject(*mLoadFailure, __func__);
  }
  return mReadyPromise.Ensure(__func__);
}

ipc::IPCResult TextGenerationParent::RecvReady(const LoadResult& aResult) {
  LOGD("[{} - {}]", fmt::ptr(this), __func__);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_tgp_is_load_success(static_cast<uint32_t>(aResult.type()),
                                   static_cast<uint32_t>(LoadResult::TLoadSuccess))) {
#else
  if (aResult.type() == LoadResult::TLoadSuccess) {
#endif
    LOGD("[{} - {}] loaded on {}", fmt::ptr(this), __func__,
         aResult.get_LoadSuccess().device());
    mLoaded = Some(aResult.get_LoadSuccess());
    mReadyPromise.ResolveIfExists(*mLoaded, __func__);
  } else {
    mLoadFailure = Some(LoadFailure{LoadFailure::Cause::Backend,
                                    aResult.get_LoadError().message()});
    mReadyPromise.RejectIfExists(*mLoadFailure, __func__);
  }
  return IPC_OK();
}

ipc::IPCResult TextGenerationParent::RecvDelta(const nsCString& aText) {
  LOGD("[{} - {}]", fmt::ptr(this), __func__);
  // Keep the callable alive while it's being used.
  const DeltaHandler handler = mDeltaHandler;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_tgp_has_delta_handler(static_cast<bool>(handler))) {
#else
  if (handler) {
#endif
    handler(aText);
  }
  return IPC_OK();
}

static void DropKeepAlive(RefPtr<ipc::UtilityProcessKeepAlive>&& aKeepAlive,
                          TimeStamp aReleased, uint32_t aGraceMs) {
  WeakPtr<ipc::UtilityProcessKeepAlive> weak = aKeepAlive.get();
  aKeepAlive = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  const bool retired = fb_media_tgp_is_retired(weak.get() == nullptr) != 0;
#else
  const bool retired = !weak.get();
#endif
  LOGD("DropKeepAlive - keep-alive dropped, process {}",
       retired ? "retired" : "still in use");
  PROFILER_MARKER(ML_HWINFERENCE_PROCESS_TRACK, ML_SETUP,
                  MarkerTiming::IntervalUntilNowFrom(aReleased),
                  MLProcessReleaseMarker, aGraceMs, retired);
}

static void ReleaseAfterIdleGrace(
    RefPtr<ipc::UtilityProcessKeepAlive>&& aKeepAlive) {
  AssertIsOnMainThread();

  const TimeStamp released = TimeStamp::Now();
  const uint32_t graceMs =
      StaticPrefs::browser_ml_hwinference_browser_idle_shutdown_grace_ms();
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_tgp_should_delay_release(graceMs)) {
#else
  if (!graceMs) {
#endif
    DropKeepAlive(std::move(aKeepAlive), released, graceMs);
    return;
  }

  LOGD("{} - dropping the keep-alive in {}ms", __func__, graceMs);
  // The runnable owns the keep-alive until the grace expires or shutdown
  // discards pending main-thread work.
  NS_DelayedDispatchToCurrentThread(
      NS_NewRunnableFunction(
          "hwinference::TextGenerationParent::ReleaseAfterIdleGrace",
          [keepAlive = std::move(aKeepAlive), released, graceMs]() mutable {
            DropKeepAlive(std::move(keepAlive), released, graceMs);
          }),
      graceMs);
}

void TextGenerationParent::ActorDestroy(ActorDestroyReason aReason) {
  LOGD("[{} - {}]", fmt::ptr(this), __func__);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_tgp_need_actor_gone(mLoaded.isNothing(),
                                   mLoadFailure.isNothing())) {
#else
  if (mLoaded.isNothing() && mLoadFailure.isNothing()) {
#endif
    mLoadFailure = Some(LoadFailure{LoadFailure::Cause::ActorGone,
                                    "TextGenerator: actor destroyed"_ns});
    mReadyPromise.RejectIfExists(*mLoadFailure, __func__);
  }
  ReleaseAfterIdleGrace(std::move(mKeepAlive));
}

#undef LOGD

}  // namespace mozilla::hwinference
