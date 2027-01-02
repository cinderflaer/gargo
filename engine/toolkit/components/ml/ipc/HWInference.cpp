/* -*- Mode: C++; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "HWInference.h"

#include "HWInferenceParent.h"
#include "HWInferenceProcess.h"
#include "mozilla/dom/HWInferenceBinding.h"
#include "mozilla/dom/Promise.h"
#include "mozilla/ipc/UtilityProcessManager.h"
#include "nsThreadUtils.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::dom {

using hwinference::DeviceDescriptor;
using hwinference::HWInferenceParent;
using hwinference::HWInferenceProcess;
using ListDevicesPromise = HWInferenceParent::ListDevicesPromise;

static HWInferenceDevice ToJSDevice(const DeviceDescriptor& aDescriptor) {
  HWInferenceDevice device;
  device.mId = aDescriptor.id();
  device.mDescription = aDescriptor.description();
  device.mKind = aDescriptor.kind();
  for (HWInferenceBackend backend : aDescriptor.backends()) {
#ifdef MOZ_FIREBLOOD_GECKO
    MOZ_RELEASE_ASSERT(
        fb_media_hwi_append_ok(
            device.mBackends.AppendElement(backend, fallible) ? 1 : 0) != 0);
#else
    MOZ_RELEASE_ASSERT(device.mBackends.AppendElement(backend, fallible));
#endif
  }
  return device;
}

/* static */
already_AddRefed<Promise> HWInference::ListDevices(const GlobalObject& aGlobal,
                                                   ErrorResult& aRv) {
  AssertIsOnMainThread();
  nsCOMPtr<nsIGlobalObject> global = do_QueryInterface(aGlobal.GetAsSupports());
  RefPtr<Promise> promise = Promise::Create(global, aRv);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_hwi_has_promise(promise != nullptr ? 1 : 0) == 0) {
    return nullptr;
  }
#else
  if (!promise) {
    return nullptr;
  }
#endif

  RefPtr<mozilla::ipc::UtilityProcessKeepAlive> keepAlive =
      HWInferenceProcess::Browser().Acquire();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_hwi_has_keepalive(keepAlive != nullptr ? 1 : 0) == 0) {
    promise->MaybeRejectWithOperationError(
        "HWInference.listDevices: failed to start the inference process");
    return promise.forget();
  }
#else
  if (!keepAlive) {
    promise->MaybeRejectWithOperationError(
        "HWInference.listDevices: failed to start the inference process");
    return promise.forget();
  }
#endif
  RefPtr<HWInferenceParent> process = HWInferenceProcess::Browser().Actor();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_hwi_has_actor(process != nullptr ? 1 : 0) == 0) {
    promise->MaybeRejectWithOperationError(
        "HWInference.listDevices: failed to acquire inference actor");
    return promise.forget();
  }
#endif
  // The keep-alive lives in the callbacks: the process may go as soon as the
  // reply is in.
  process->WhenReady()
      ->Then(
          GetMainThreadSerialEventTarget(), __func__,
          [process]() { return process->SendListDevices(); },
          []() {
            return ListDevicesPromise::CreateAndReject(
                mozilla::ipc::ResponseRejectReason::SendError, __func__);
          })
      ->Then(
          GetMainThreadSerialEventTarget(), __func__,
          [promise, keepAlive](const nsTArray<DeviceDescriptor>& aDevices) {
            nsTArray<HWInferenceDevice> devices;
#ifdef MOZ_FIREBLOOD_GECKO
            if (fb_media_hwi_has_devices(
                    static_cast<uint64_t>(aDevices.Length())) != 0) {
              for (const auto& descriptor : aDevices) {
                devices.AppendElement(ToJSDevice(descriptor));
              }
            }
#else
            for (const auto& descriptor : aDevices) {
              devices.AppendElement(ToJSDevice(descriptor));
            }
#endif
            promise->MaybeResolve(devices);
          },
          [promise, keepAlive](mozilla::ipc::ResponseRejectReason) {
            promise->MaybeRejectWithAbortError(
                "HWInference.listDevices: the inference process went away");
          });
  return promise.forget();
}

}  // namespace mozilla::dom
