/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ExecuteIfOnMainThreadEventTarget.h"

#include "mozilla/ClearOnShutdown.h"
#include "nsThreadUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

NS_IMPL_ISUPPORTS(ExecuteIfOnMainThreadEventTarget, nsIEventTarget,
                  nsISerialEventTarget)

NS_IMETHODIMP
ExecuteIfOnMainThreadEventTarget::Dispatch(
    already_AddRefed<nsIRunnable> aRunnable, DispatchFlags aFlags) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_eomt_run_inline(NS_IsMainThread() ? 1u : 0u)) {
#else
  if (NS_IsMainThread()) {
#endif
    nsCOMPtr<nsIRunnable> runnable(aRunnable);
    return runnable->Run();
  }
  return GetMainThreadSerialEventTarget()->Dispatch(std::move(aRunnable),
                                                    aFlags);
}

NS_IMETHODIMP
ExecuteIfOnMainThreadEventTarget::DispatchFromScript(nsIRunnable* aRunnable,
                                                     DispatchFlags aFlags) {
  return Dispatch(do_AddRef(aRunnable), aFlags);
}

NS_IMETHODIMP
ExecuteIfOnMainThreadEventTarget::DelayedDispatch(already_AddRefed<nsIRunnable>,
                                                  uint32_t) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
ExecuteIfOnMainThreadEventTarget::RegisterShutdownTask(nsITargetShutdownTask*) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
ExecuteIfOnMainThreadEventTarget::UnregisterShutdownTask(
    nsITargetShutdownTask*) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

nsIEventTarget::FeatureFlags ExecuteIfOnMainThreadEventTarget::GetFeatures() {
  return SUPPORTS_BASE;
}

NS_IMETHODIMP
ExecuteIfOnMainThreadEventTarget::IsOnCurrentThread(bool* aIsOnCurrentThread) {
#ifdef MOZ_FIREBLOOD_GECKO
  *aIsOnCurrentThread =
      fb_net_eomt_is_on_thread(NS_IsMainThread() ? 1u : 0u) != 0;
#else
  *aIsOnCurrentThread = NS_IsMainThread();
#endif
  return NS_OK;
}

NS_IMETHODIMP_(bool)
ExecuteIfOnMainThreadEventTarget::IsOnCurrentThreadInfallible() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_net_eomt_is_on_thread(NS_IsMainThread() ? 1u : 0u) != 0;
#else
  return NS_IsMainThread();
#endif
}

nsISerialEventTarget* ExecuteIfOnMainThreadEventTarget::Get() {
  static nsCOMPtr<nsISerialEventTarget> sTarget;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_eomt_needs_init(sTarget ? 1u : 0u)) {
#else
  if (!sTarget) {
#endif
    sTarget = new ExecuteIfOnMainThreadEventTarget();
    ClearOnShutdown(&sTarget);
  }

  return sTarget.get();
}

}  // namespace mozilla::net
