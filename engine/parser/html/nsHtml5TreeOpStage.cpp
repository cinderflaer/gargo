/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5TreeOpStage.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

bool nsHtml5TreeOpStage::MoveOpsFrom(nsTArray<nsHtml5TreeOperation>& aOpQueue) {
  mozilla::MutexAutoLock autoLock(mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_tos_move_from_ok(
             mOpQueue.AppendElements(std::move(aOpQueue), mozilla::fallible_t())
                 ? 1u
                 : 0u) != 0u;
#else
  return !!mOpQueue.AppendElements(std::move(aOpQueue), mozilla::fallible_t());
#endif
}

[[nodiscard]] bool nsHtml5TreeOpStage::MoveOpsAndSpeculativeLoadsTo(
    nsTArray<nsHtml5TreeOperation>& aOpQueue,
    nsTArray<nsHtml5SpeculativeLoad>& aSpeculativeLoadQueue) {
  mozilla::MutexAutoLock autoLock(mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_tos_move_both_ok(
          aOpQueue.AppendElements(std::move(mOpQueue), mozilla::fallible_t())
              ? 1u
              : 0u) == 0u) {
    return false;
  }
  aSpeculativeLoadQueue.AppendElements(std::move(mSpeculativeLoadQueue));
  return fb_xpcom_tos_true_ret() != 0u;
#else
  if (!aOpQueue.AppendElements(std::move(mOpQueue), mozilla::fallible_t())) {
    return false;
  };
  aSpeculativeLoadQueue.AppendElements(std::move(mSpeculativeLoadQueue));
  return true;
#endif
}

[[nodiscard]] bool nsHtml5TreeOpStage::MoveOpsTo(
    nsTArray<nsHtml5TreeOperation>& aOpQueue) {
  mozilla::MutexAutoLock autoLock(mMutex);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_tos_move_to_ok(
             aOpQueue.AppendElements(std::move(mOpQueue), mozilla::fallible_t())
                 ? 1u
                 : 0u) != 0u;
#else
  return !!aOpQueue.AppendElements(std::move(mOpQueue), mozilla::fallible_t());
#endif
}

void nsHtml5TreeOpStage::MoveSpeculativeLoadsFrom(
    nsTArray<nsHtml5SpeculativeLoad>& aSpeculativeLoadQueue) {
  mozilla::MutexAutoLock autoLock(mMutex);
  mSpeculativeLoadQueue.AppendElements(std::move(aSpeculativeLoadQueue));
}

void nsHtml5TreeOpStage::MoveSpeculativeLoadsTo(
    nsTArray<nsHtml5SpeculativeLoad>& aSpeculativeLoadQueue) {
  mozilla::MutexAutoLock autoLock(mMutex);
  aSpeculativeLoadQueue.AppendElements(std::move(mSpeculativeLoadQueue));
}

#ifdef DEBUG
void nsHtml5TreeOpStage::AssertEmpty() {
  mozilla::MutexAutoLock autoLock(mMutex);
  MOZ_ASSERT(mOpQueue.IsEmpty(), "The stage was supposed to be empty.");
}
#endif
