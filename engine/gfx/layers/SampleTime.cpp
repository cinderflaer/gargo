/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "SampleTime.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace layers {

SampleTime::SampleTime() : mType(eNull) {}

/*static*/
SampleTime SampleTime::FromVsync(const TimeStamp& aTime) {
  MOZ_ASSERT(!aTime.IsNull());
  return SampleTime(eVsync, aTime);
}

/*static*/
SampleTime SampleTime::FromNow() { return SampleTime(eNow, TimeStamp::Now()); }

/*static*/
SampleTime SampleTime::FromTest(const TimeStamp& aTime) {
  MOZ_ASSERT(!aTime.IsNull());
  return SampleTime(eTest, aTime);
}

bool SampleTime::IsNull() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_sapt_is_null_type(static_cast<int32_t>(mType),
                                  static_cast<int32_t>(eNull)) != 0;
#else
  return mType == eNull;
#endif
}

SampleTime::TimeType SampleTime::Type() const { return mType; }

const TimeStamp& SampleTime::Time() const { return mTime; }

bool SampleTime::operator==(const SampleTime& aOther) const {
  return mTime == aOther.mTime;
}

bool SampleTime::operator!=(const SampleTime& aOther) const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_sapt_neq_from_eq((*this == aOther) ? 1 : 0) != 0;
#else
  return !(*this == aOther);
#endif
}

bool SampleTime::operator<(const SampleTime& aOther) const {
  return mTime < aOther.mTime;
}

bool SampleTime::operator<=(const SampleTime& aOther) const {
  return mTime <= aOther.mTime;
}

bool SampleTime::operator>(const SampleTime& aOther) const {
  return mTime > aOther.mTime;
}

bool SampleTime::operator>=(const SampleTime& aOther) const {
  return mTime >= aOther.mTime;
}

SampleTime SampleTime::operator+(const TimeDuration& aDuration) const {
  return SampleTime(mType, mTime + aDuration);
}

SampleTime SampleTime::operator-(const TimeDuration& aDuration) const {
  return SampleTime(mType, mTime - aDuration);
}

TimeDuration SampleTime::operator-(const SampleTime& aOther) const {
  return mTime - aOther.mTime;
}

SampleTime::SampleTime(TimeType aType, const TimeStamp& aTime)
    : mType(aType), mTime(aTime) {}

}  // namespace layers
}  // namespace mozilla
