/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "SMILTimeValue.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "nsMathUtils.h"

namespace mozilla {

const SMILTime SMILTimeValue::kUnresolvedMillis =
    std::numeric_limits<SMILTime>::max();

//----------------------------------------------------------------------
// SMILTimeValue methods:

static inline int8_t Cmp(int64_t aA, int64_t aB) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_dom_smiltv_cmp_i64(aA, aB);
#else
  return aA == aB ? 0 : (aA > aB ? 1 : -1);
#endif
}

int8_t SMILTimeValue::CompareTo(const SMILTimeValue& aOther) const {
  int8_t result;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_stv4_state_definite(static_cast<uint32_t>(mState), static_cast<uint32_t>(State::Definite)) != 0u) {
#else
  if (mState == State::Definite) {
#endif
    result = (aOther.mState == State::Definite)
                 ? Cmp(mMilliseconds, aOther.mMilliseconds)
                 : -1;
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_dom_w78_35_smiltime_1(static_cast<uint32_t>(mState), static_cast<uint32_t>(State::Indefinite)) != 0u) {
#else
  } else if (mState == State::Indefinite) {
#endif
    if (aOther.mState == State::Definite)
      result = 1;
    else if (aOther.mState == State::Indefinite)
      result = 0;
    else
      result = -1;
  } else {
    result = (aOther.mState != State::Unresolved) ? 1 : 0;
  }

  return result;
}

void SMILTimeValue::SetMillis(double aMillis, Rounding aRounding) {
  mState = State::Definite;
  mMilliseconds = NS_round(aMillis);
  if (aRounding == Rounding::EnsureNonZero && !mMilliseconds && aMillis) {
    // Ensure we don't round small values to zero.
#ifdef MOZ_FIREBLOOD_GECKO
    mMilliseconds = fb_dom_smiltv_copysign_one(aMillis);
#else
    mMilliseconds = std::copysign(1.0, aMillis);
#endif
  }
}

}  // namespace mozilla
