/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsTObserverArray.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

void nsTObserverArray_base::AdjustIterators(index_type aModPos,
                                            diff_type aAdjustment) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_xpcom_toa_valid_adj(static_cast<int64_t>(aAdjustment)) != 0u,
             "invalid adjustment");
  Iterator_base* iter = mIterators;
  while (fb_xpcom_toa_has_iter(iter ? 1u : 0u) != 0u) {
    if (fb_xpcom_toa_should_adjust(static_cast<uint64_t>(iter->mPosition),
                                   static_cast<uint64_t>(aModPos)) != 0u) {
      iter->mPosition = static_cast<index_type>(fb_xpcom_toa_adjust_pos(
          static_cast<uint64_t>(iter->mPosition),
          static_cast<int64_t>(aAdjustment)));
    }
    iter = iter->mNext;
  }
}

void nsTObserverArray_base::ClearIterators() {
  Iterator_base* iter = mIterators;
  while (fb_xpcom_toa_clear_has_iter(iter ? 1u : 0u) != 0u) {
    iter->mPosition = static_cast<index_type>(fb_xpcom_toa_zero_pos());
    iter = iter->mNext;
  }
#else
  MOZ_ASSERT(aAdjustment == -1 || aAdjustment == 1, "invalid adjustment");
  Iterator_base* iter = mIterators;
  while (iter) {
    if (iter->mPosition > aModPos) {
      iter->mPosition += aAdjustment;
    }
    iter = iter->mNext;
  }
}

void nsTObserverArray_base::ClearIterators() {
  Iterator_base* iter = mIterators;
  while (iter) {
    iter->mPosition = 0;
    iter = iter->mNext;
  }
#endif
}
