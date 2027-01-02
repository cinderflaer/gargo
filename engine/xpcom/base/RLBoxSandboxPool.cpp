/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/RLBoxSandboxPool.h"

#include "mozilla/AppShutdown.h"
#include "mozilla/DebugOnly.h"
#include "nsThreadUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif
#ifdef MOZ_USING_WASM_SANDBOXING
#  include "wasm2c_rt_mem.h"
#endif

using namespace mozilla;

NS_IMPL_ISUPPORTS(RLBoxSandboxPool, nsITimerCallback, nsINamed)

void RLBoxSandboxPool::StartTimer() {
  mMutex.AssertCurrentThreadOwns();
  MOZ_ASSERT(!mTimer, "timer already initialized");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_rlbx_is_shutting_down(
          AppShutdown::IsInOrBeyond(ShutdownPhase::AppShutdownConfirmed) ? 1u : 0u) != 0u) {
#else
  if (AppShutdown::IsInOrBeyond(ShutdownPhase::AppShutdownConfirmed)) {
#endif
    // If we're shutting down, setting the time might fail, and we don't need it
    // (since all the memory will be cleaned up soon anyway).
    mPool.Clear();
    return;
  }
  DebugOnly<nsresult> rv = NS_NewTimerWithCallback(
#ifdef MOZ_FIREBLOOD_GECKO
      getter_AddRefs(mTimer), this, fb_xpcom_rlbx_delay_ms(mDelaySeconds),
#else
      getter_AddRefs(mTimer), this, mDelaySeconds * 1000,
#endif
      nsITimer::TYPE_ONE_SHOT, GetMainThreadSerialEventTarget());
  MOZ_ASSERT(NS_SUCCEEDED(rv), "failed to create timer");
}

void RLBoxSandboxPool::CancelTimer() {
  mMutex.AssertCurrentThreadOwns();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_rlbx_has_timer(mTimer ? 1u : 0u) != 0u) {
#else
  if (mTimer) {
#endif
    mTimer->Cancel();
    mTimer = nullptr;
  }
}

NS_IMETHODIMP RLBoxSandboxPool::Notify(nsITimer* aTimer) {
  MutexAutoLock lock(mMutex);

  mPool.Clear();
  mTimer = nullptr;

  return NS_OK;
}

NS_IMETHODIMP RLBoxSandboxPool::GetName(nsACString& aName) {
  aName.AssignLiteral("RLBoxSandboxPool");
  return NS_OK;
}

void RLBoxSandboxPool::Push(UniquePtr<RLBoxSandboxDataBase> sbxData) {
  MutexAutoLock lock(mMutex);

  mPool.AppendElement(std::move(sbxData));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_rlbx_need_start_timer(mTimer ? 1u : 0u) != 0u) {
#else
  if (!mTimer) {
#endif
    StartTimer();
  }
}

UniquePtr<RLBoxSandboxPoolData> RLBoxSandboxPool::PopOrCreate(
    uint64_t aMinSize) {
  MutexAutoLock lock(mMutex);

  UniquePtr<RLBoxSandboxDataBase> sbxData;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_rlbx_pool_not_empty(mPool.IsEmpty() ? 1u : 0u) != 0u) {
    const int64_t lastIndex =
        fb_xpcom_rlbx_last_index(ReleaseAssertedCast<int64_t>(mPool.Length()));
    for (int64_t i = lastIndex; i >= 0; i--) {
      if (fb_xpcom_rlbx_size_fits(mPool[i]->mSize, aMinSize) != 0u) {
        sbxData = std::move(mPool[i]);
        mPool.RemoveElementAt(i);

        // If we reuse a sandbox from the pool, reset the timer to clear the
        // pool
        CancelTimer();
        if (fb_xpcom_rlbx_rearm_timer(mPool.IsEmpty() ? 1u : 0u) != 0u) {
          StartTimer();
        }
        break;
      }
    }
  }

  if (fb_xpcom_rlbx_need_create(sbxData ? 1u : 0u) != 0u) {
#else
  if (!mPool.IsEmpty()) {
    const int64_t lastIndex = ReleaseAssertedCast<int64_t>(mPool.Length()) - 1;
    for (int64_t i = lastIndex; i >= 0; i--) {
      if (mPool[i]->mSize >= aMinSize) {
        sbxData = std::move(mPool[i]);
        mPool.RemoveElementAt(i);

        // If we reuse a sandbox from the pool, reset the timer to clear the
        // pool
        CancelTimer();
        if (!mPool.IsEmpty()) {
          StartTimer();
        }
        break;
      }
    }
  }

  if (!sbxData) {
#endif
#ifdef MOZ_USING_WASM_SANDBOXING
    // RLBox's wasm sandboxes have a limited platform dependent capacity. We
    // track this capacity in this pool.
    const w2c_mem_capacity w2c_capacity = get_valid_wasm2c_memory_capacity(
        aMinSize, true /* 32-bit wasm memory*/);
    const uint64_t chosenCapacity = w2c_capacity.max_size;
#else
    // Note the noop sandboxes have no capacity limit. In this case we simply
    // specify a value of 4gb. This is not actually enforced by the noop
    // sandbox.
    const uint64_t chosenCapacity = static_cast<uint64_t>(1) << 32;
#endif
    sbxData = CreateSandboxData(chosenCapacity);
    NS_ENSURE_TRUE(sbxData, nullptr);
  }

  return std::make_unique<RLBoxSandboxPoolData>(std::move(sbxData), this);
}
