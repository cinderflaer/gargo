/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/dom/DateTimeInputTypes.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#include "js/Date.h"
#include "mozilla/AsyncEventDispatcher.h"
#include "mozilla/StaticPrefs_dom.h"
#include "mozilla/dom/HTMLInputElement.h"
#include "mozilla/dom/ShadowRoot.h"
#include "mozilla/intl/AppDateTimeFormat.h"
#include "nsDOMTokenList.h"
#include "prtime.h"

namespace mozilla::dom {

const double DateTimeInputTypeBase::kMinimumYear = 1;
const double DateTimeInputTypeBase::kMaximumYear = 275760;
const double DateTimeInputTypeBase::kMaximumMonthInMaximumYear = 9;
const double DateTimeInputTypeBase::kMaximumWeekInMaximumYear = 37;
const double DateTimeInputTypeBase::kMsPerDay = 24 * 60 * 60 * 1000;

static double PositiveFmod(double aValue, double aModulus) {
  double result = std::fmod(aValue, aModulus);
  if (result < 0) {
    result += aModulus;
  }
  return result;
}

bool DateTimeInputTypeBase::IsMutable() const {
  return !mInputElement->IsDisabledOrReadOnly();
}

bool DateTimeInputTypeBase::IsValueMissing() const {
  if (!mInputElement->IsRequired()) {
    return false;
  }

  if (!IsMutable()) {
    return false;
  }

  return IsValueEmpty();
}

bool DateTimeInputTypeBase::IsRangeOverflow() const {
  Decimal maximum = mInputElement->GetMaximum();
  if (maximum.isNaN()) {
    return false;
  }

  Decimal value = mInputElement->GetValueAsDecimal();
  if (value.isNaN()) {
    return false;
  }

  return value > maximum;
}

bool DateTimeInputTypeBase::IsRangeUnderflow() const {
  Decimal minimum = mInputElement->GetMinimum();
  if (minimum.isNaN()) {
    return false;
  }

  Decimal value = mInputElement->GetValueAsDecimal();
  if (value.isNaN()) {
    return false;
  }

  return value < minimum;
}

bool DateTimeInputTypeBase::HasStepMismatch() const {
  Decimal value = mInputElement->GetValueAsDecimal();
  return mInputElement->ValueIsStepMismatch(value);
}

bool DateTimeInputTypeBase::HasBadInput() const {
  ShadowRoot* shadow = mInputElement->GetShadowRoot();
  if (!shadow) {
    return false;
  }

  Element* editWrapperElement = shadow->GetElementById(u"edit-wrapper"_ns);
  if (!editWrapperElement) {
    return false;
  }

  bool allEmpty = true;
  // Empty field does not imply bad input, but incomplete field does.
  for (Element* wrapper = editWrapperElement->GetFirstElementChild(); wrapper;
       wrapper = wrapper->GetNextElementSibling()) {
    if (!wrapper->ClassList()->Contains(u"datetime-input-edit-wrapper"_ns)) {
      continue;
    }
    for (Element* child = wrapper->GetFirstElementChild(); child;
         child = child->GetNextElementSibling()) {
      if (!child->ClassList()->Contains(u"datetime-edit-field"_ns)) {
        continue;
      }
      nsAutoString value;
      child->GetAttr(nsGkAtoms::value, value);
      if (!value.IsEmpty()) {
        allEmpty = false;
        break;
      }
    }
    if (!allEmpty) {
      break;
    }
  }

  // If some fields are available but input element's value is empty implies it
  // has been sanitized.
  return !allEmpty && IsValueEmpty();
}

bool DateTimeInputTypeBase::FormatDateTime(
    const PRExplodedTime& aTime,
    const intl::DateTimeFormat::ComponentsBag& aComponents,
    nsAString& aFormatted) const {
  // AppDateTimeFormat is not thread-safe.
  MOZ_ASSERT(NS_IsMainThread(), "Should only be called from main thread");
  return NS_SUCCEEDED(intl::AppDateTimeFormat::FormatForDocument(
      aComponents, &aTime, mInputElement->OwnerDoc(), aFormatted));
}

bool DateTimeInputTypeBase::FormatDateTime(
    double aValue, const intl::DateTimeFormat::ComponentsBag& aComponents,
    nsAString& aFormatted) const {
  PRExplodedTime exploded;
  PRTime time = static_cast<PRTime>(aValue * PR_USEC_PER_MSEC);
  PR_ExplodeTime(
      time,
      [](auto) {
        // Set timezone = UTC so that AppDateTimeFormat::Format doesn't adjust
        // the output to the timezone.
        return PRTimeParameters{0, 0};
      },
      &exploded);
  return FormatDateTime(exploded, aComponents, aFormatted);
}

nsresult DateTimeInputTypeBase::GetRangeOverflowMessage(nsAString& aMessage) {
  nsAutoString maxStr;
  ConvertNumberToString(mInputElement->GetMaximum(), Localized::Yes, maxStr);

  return nsContentUtils::FormatMaybeLocalizedFluentString(
      FluentResourceFile::DOM_FORM_VALIDATION,
      "dom-form-validation-date-time-range-overflow"_ns,
      {{"maximum"_ns, maxStr}}, mInputElement->OwnerDoc(), aMessage);
}

nsresult DateTimeInputTypeBase::GetRangeUnderflowMessage(nsAString& aMessage) {
  nsAutoString minStr;
  ConvertNumberToString(mInputElement->GetMinimum(), Localized::Yes, minStr);

  return nsContentUtils::FormatMaybeLocalizedFluentString(
      FluentResourceFile::DOM_FORM_VALIDATION,
      "dom-form-validation-date-time-range-underflow"_ns,
      {{"minimum"_ns, minStr}}, mInputElement->OwnerDoc(), aMessage);
}

void DateTimeInputTypeBase::MinMaxStepAttrChanged() {
  if (Element* dateTimeBoxElement = mInputElement->GetDateTimeBoxElement()) {
    AsyncEventDispatcher::RunDOMEventWhenSafe(
        *dateTimeBoxElement, u"MozNotifyMinMaxStepAttrChanged"_ns,
        CanBubble::eNo, ChromeOnlyDispatch::eNo);
  }
}

bool DateTimeInputTypeBase::GetTimeFromMs(double aValue, uint16_t* aHours,
                                          uint16_t* aMinutes,
                                          uint16_t* aSeconds,
                                          uint16_t* aMilliseconds) const {
  MOZ_ASSERT(aValue >= 0 && aValue < kMsPerDay,
             "aValue must be milliseconds within a day!");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_datetime_get_time_from_ms(aValue, aHours, aMinutes, aSeconds,
                                       aMilliseconds) == 1) {
    return true;
  }
#endif

  uint32_t value = floor(aValue);

  *aMilliseconds = value % 1000;
  value /= 1000;

  *aSeconds = value % 60;
  value /= 60;

  *aMinutes = value % 60;
  value /= 60;

  *aHours = value;

  return true;
}

// input type=date

nsresult DateInputType::GetBadInputMessage(nsAString& aMessage) {
  return nsContentUtils::FormatMaybeLocalizedFluentString(
      FluentResourceFile::DOM_FORM_VALIDATION,
      "dom-form-validation-invalid-date"_ns, {}, mInputElement->OwnerDoc(),
      aMessage);
}

auto DateInputType::ConvertStringToNumber(const nsAString& aValue,
                                          Localized) const
    -> StringToNumberResult {
  uint32_t year, month, day;
  if (!ParseDate(aValue, &year, &month, &day)) {
    return {};
  }
  JS::ClippedTime time = JS::TimeClip(JS::MakeDate(year, month - 1, day));
  if (!time.isValid()) {
    return {};
  }
  return {Decimal::fromDouble(time.toDouble())};
}

bool DateInputType::ConvertNumberToString(Decimal aValue, Localized aLocalized,
                                          nsAString& aResultString) const {
  MOZ_ASSERT(aValue.isFinite(), "aValue must be a valid non-Infinite number.");

  aResultString.Truncate();

  // The specs (and our JS APIs) require |aValue| to be truncated.
  aValue = aValue.floor();

  double year = JS::YearFromTime(aValue.toDouble());
  double month = JS::MonthFromTime(aValue.toDouble());
  double day = JS::DayFromTime(aValue.toDouble());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_dtinput_ymd_nan(year, month, day)) {
#else
  if (std::isnan(year) || std::isnan(month) || std::isnan(day)) {
#endif
    return false;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_dti2_loc_yes_1(static_cast<uint32_t>(aLocalized), static_cast<uint32_t>(Localized::Yes)) != 0u) {
#else
  if (aLocalized == Localized::Yes) {
#endif
    intl::DateTimeFormat::ComponentsBag components;
    components.year = Some(intl::DateTimeFormat::Numeric::Numeric);
    components.month = Some(intl::DateTimeFormat::Month::TwoDigit);
    components.day = Some(intl::DateTimeFormat::Numeric::TwoDigit);
    if (FormatDateTime(aValue.toDouble(), components, aResultString)) {
      return true;
    }
  }
  aResultString.AppendPrintf("%04.0f-%02.0f-%02.0f", year, month + 1, day);
  return true;
}

// input type=time

nsresult TimeInputType::GetBadInputMessage(nsAString& aMessage) {
  return nsContentUtils::FormatMaybeLocalizedFluentString(
      FluentResourceFile::DOM_FORM_VALIDATION,
      "dom-form-validation-invalid-time"_ns, {}, mInputElement->OwnerDoc(),
      aMessage);
}

auto TimeInputType::ConvertStringToNumber(const nsAString& aValue,
                                          Localized) const
    -> StringToNumberResult {
  uint32_t milliseconds;
  if (!ParseTime(aValue, &milliseconds)) {
    return {};
  }
  return {Decimal(int32_t(milliseconds))};
}

bool TimeInputType::ConvertNumberToString(Decimal aValue, Localized aLocalized,
                                          nsAString& aResultString) const {
  MOZ_ASSERT(aValue.isFinite(), "aValue must be a valid non-Infinite number.");

  aResultString.Truncate();

  // Per spec, we need to truncate |aValue| and we should only represent
  // times inside a day [00:00, 24:00[, which means that we should do a
  // modulo on |aValue| using the number of milliseconds in a day (86400000).
#ifdef MOZ_FIREBLOOD_GECKO
  double value = PositiveFmod(fb_dom_dtinput_floor_ms(aValue.toDouble()),
                              kMsPerDay);
  if (!fb_dom_dtinput_val_finite(value)) {
#else
  double value = PositiveFmod(std::floor(aValue.toDouble()), kMsPerDay);
  // Technically value could be NaN here since Decimal has a wider range
  // than double.
  if (!std::isfinite(value)) {
#endif
    return false;
  }

  uint16_t milliseconds, seconds, minutes, hours;
  if (!GetTimeFromMs(value, &hours, &minutes, &seconds, &milliseconds)) {
    return false;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_dti2_loc_yes_2(static_cast<uint32_t>(aLocalized), static_cast<uint32_t>(Localized::Yes)) != 0u) {
#else
  if (aLocalized == Localized::Yes) {
#endif
    intl::DateTimeFormat::ComponentsBag components;
    components.hour = Some(intl::DateTimeFormat::Numeric::TwoDigit);
    components.minute = Some(intl::DateTimeFormat::Numeric::TwoDigit);
    components.second = seconds || milliseconds
                            ? Some(intl::DateTimeFormat::Numeric::TwoDigit)
                            : Nothing();
    components.fractionalSecondDigits = milliseconds ? Some(3) : Nothing();
    if (FormatDateTime(value, components, aResultString)) {
      return true;
    }
  }

  if (milliseconds != 0) {
    aResultString.AppendPrintf("%02d:%02d:%02d.%03d", hours, minutes, seconds,
                               milliseconds);
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_dom_w86_6_datetime_1(static_cast<int64_t>(seconds), static_cast<int64_t>(0)) != 0u) {
#else
  } else if (seconds != 0) {
#endif
    aResultString.AppendPrintf("%02d:%02d:%02d", hours, minutes, seconds);
  } else {
    aResultString.AppendPrintf("%02d:%02d", hours, minutes);
  }

  return true;
}

bool TimeInputType::HasReversedRange() const {
  mozilla::Decimal maximum = mInputElement->GetMaximum();
  if (maximum.isNaN()) {
    return false;
  }

  mozilla::Decimal minimum = mInputElement->GetMinimum();
  if (minimum.isNaN()) {
    return false;
  }

  return maximum < minimum;
}

bool TimeInputType::IsReversedRangeUnderflowAndOverflow() const {
  mozilla::Decimal maximum = mInputElement->GetMaximum();
  mozilla::Decimal minimum = mInputElement->GetMinimum();
  mozilla::Decimal value = mInputElement->GetValueAsDecimal();

  MOZ_ASSERT(HasReversedRange(), "Must have reserved range.");

  if (value.isNaN()) {
    return false;
  }

  // When an element has a reversed range, and the value is more than the
  // maximum and less than the minimum the element is simultaneously suffering
  // from an underflow and suffering from an overflow.
  return value > maximum && value < minimum;
}

bool TimeInputType::IsRangeOverflow() const {
  return HasReversedRange() ? IsReversedRangeUnderflowAndOverflow()
                            : DateTimeInputTypeBase::IsRangeOverflow();
}

bool TimeInputType::IsRangeUnderflow() const {
  return HasReversedRange() ? IsReversedRangeUnderflowAndOverflow()
                            : DateTimeInputTypeBase::IsRangeUnderflow();
}

nsresult TimeInputType::GetReversedRangeUnderflowAndOverflowMessage(
    nsAString& aMessage) {
  nsAutoString maxStr;
  ConvertNumberToString(mInputElement->GetMaximum(), Localized::Yes, maxStr);

  nsAutoString minStr;
  ConvertNumberToString(mInputElement->GetMinimum(), Localized::Yes, minStr);

  return nsContentUtils::FormatMaybeLocalizedFluentString(
      FluentResourceFile::DOM_FORM_VALIDATION,
      "dom-form-validation-time-reversed-range"_ns,
      {{"minimum"_ns, minStr}, {"maximum"_ns, maxStr}},
      mInputElement->OwnerDoc(), aMessage);
}

nsresult TimeInputType::GetRangeOverflowMessage(nsAString& aMessage) {
  return HasReversedRange()
             ? GetReversedRangeUnderflowAndOverflowMessage(aMessage)
             : DateTimeInputTypeBase::GetRangeOverflowMessage(aMessage);
}

nsresult TimeInputType::GetRangeUnderflowMessage(nsAString& aMessage) {
  return HasReversedRange()
             ? GetReversedRangeUnderflowAndOverflowMessage(aMessage)
             : DateTimeInputTypeBase::GetRangeUnderflowMessage(aMessage);
}

// input type=week

nsresult WeekInputType::GetBadInputMessage(nsAString& aMessage) {
  return nsContentUtils::FormatMaybeLocalizedFluentString(
      FluentResourceFile::DOM_FORM_VALIDATION,
      "dom-form-validation-invalid-week"_ns, {}, mInputElement->OwnerDoc(),
      aMessage);
}

auto WeekInputType::ConvertStringToNumber(const nsAString& aValue,
                                          Localized) const
    -> StringToNumberResult {
  uint32_t year, week;
  if (!ParseWeek(aValue, &year, &week)) {
    return {};
  }
  if (year < kMinimumYear || year > kMaximumYear) {
    return {};
  }
  // Maximum week is 275760-W37, the week of 275760-09-13.
  if (year == kMaximumYear && week > kMaximumWeekInMaximumYear) {
    return {};
  }
  double days = DaysSinceEpochFromWeek(year, week);
  return {Decimal::fromDouble(days * kMsPerDay)};
}

bool WeekInputType::ConvertNumberToString(Decimal aValue, Localized aLocalized,
                                          nsAString& aResultString) const {
  MOZ_ASSERT(aValue.isFinite(), "aValue must be a valid non-Infinite number.");

  aResultString.Truncate();

  aValue = aValue.floor();

  // Based on ISO 8601 date.
  double year = JS::YearFromTime(aValue.toDouble());
  double month = JS::MonthFromTime(aValue.toDouble());
  double day = JS::DayFromTime(aValue.toDouble());
  // Adding 1 since day starts from 0.
  double dayInYear = JS::DayWithinYear(aValue.toDouble(), year) + 1;

  // Return if aValue is outside the valid JS date-time range.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_dtinput_ymdd_nan(year, month, day, dayInYear)) {
#else
  if (std::isnan(year) || std::isnan(month) || std::isnan(day) ||
      std::isnan(dayInYear)) {
#endif
    return false;
  }

  // DayOfWeek requires the year to be non-negative.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_w80_3_datetime_1(static_cast<int64_t>(year), static_cast<int64_t>(0)) != 0u) {
#else
  if (year < 0) {
#endif
    return false;
  }

  // Adding 1 since month starts from 0.
  uint32_t isoWeekday = DayOfWeek(year, month + 1, day, true);
  // Target on Wednesday since ISO 8601 states that week 1 is the week
  // with the first Thursday of that year.
  uint32_t week = (dayInYear - isoWeekday + 10) / 7;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_w80_3_datetime_2(static_cast<int64_t>(week), static_cast<int64_t>(1)) != 0u) {
#else
  if (week < 1) {
#endif
    year--;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_dom_w80_3_datetime_3(static_cast<int64_t>(year), static_cast<int64_t>(1)) != 0u) {
#else
    if (year < 1) {
#endif
      return false;
    }
    week = MaximumWeekInYear(year);
  } else if (week > MaximumWeekInYear(year)) {
    year++;
    if (year > kMaximumYear ||
        (year == kMaximumYear && week > kMaximumWeekInMaximumYear)) {
      return false;
    }
    week = 1;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_dti2_loc_yes_3(static_cast<uint32_t>(aLocalized), static_cast<uint32_t>(Localized::Yes)) != 0u) {
#else
  if (aLocalized == Localized::Yes) {
#endif
    // TODO: This should probably show a date range, or match the week input UI
    // when it is implemented.
    intl::DateTimeFormat::ComponentsBag components;
    components.year = Some(intl::DateTimeFormat::Numeric::Numeric);
    components.month = Some(intl::DateTimeFormat::Month::TwoDigit);
    components.day = Some(intl::DateTimeFormat::Numeric::TwoDigit);
    if (FormatDateTime(aValue.toDouble(), components, aResultString)) {
      return true;
    }
  }
  aResultString.AppendPrintf("%04.0f-W%02d", year, week);
  return true;
}

// input type=month

nsresult MonthInputType::GetBadInputMessage(nsAString& aMessage) {
  return nsContentUtils::FormatMaybeLocalizedFluentString(
      FluentResourceFile::DOM_FORM_VALIDATION,
      "dom-form-validation-invalid-month"_ns, {}, mInputElement->OwnerDoc(),
      aMessage);
}

auto MonthInputType::ConvertStringToNumber(const nsAString& aValue,
                                           Localized) const
    -> StringToNumberResult {
  uint32_t year, month;
  if (!ParseMonth(aValue, &year, &month)) {
    return {};
  }

  if (year < kMinimumYear || year > kMaximumYear) {
    return {};
  }

  // Maximum valid month is 275760-09.
  if (year == kMaximumYear && month > kMaximumMonthInMaximumYear) {
    return {};
  }

  int32_t months = MonthsSinceJan1970(year, month);
  return {Decimal(int32_t(months))};
}

bool MonthInputType::ConvertNumberToString(Decimal aValue, Localized aLocalized,
                                           nsAString& aResultString) const {
  MOZ_ASSERT(aValue.isFinite(), "aValue must be a valid non-Infinite number.");

  aResultString.Truncate();

  aValue = aValue.floor();

  double month = NS_floorModulo(aValue, Decimal(12)).toDouble();
  month = (month < 0 ? month + 12 : month);

  double year = 1970 + (aValue.toDouble() - month) / 12;

  // Maximum valid month is 275760-09.
  if (year < kMinimumYear || year > kMaximumYear) {
    return false;
  }

  if (year == kMaximumYear && month > 8) {
    return false;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_dti2_loc_yes_4(static_cast<uint32_t>(aLocalized), static_cast<uint32_t>(Localized::Yes)) != 0u) {
#else
  if (aLocalized == Localized::Yes) {
#endif
    intl::DateTimeFormat::ComponentsBag components;
    components.year = Some(intl::DateTimeFormat::Numeric::Numeric);
    components.month = Some(intl::DateTimeFormat::Month::TwoDigit);
    PRExplodedTime time = {
        .tm_mday = 1,
        .tm_month = static_cast<PRInt32>(month),
        .tm_year = static_cast<PRInt16>(year),
    };
    if (FormatDateTime(time, components, aResultString)) {
      return true;
    }
  }
  aResultString.AppendPrintf("%04.0f-%02.0f", year, month + 1);
  return true;
}

// input type=datetime-local

nsresult DateTimeLocalInputType::GetBadInputMessage(nsAString& aMessage) {
  return nsContentUtils::FormatMaybeLocalizedFluentString(
      FluentResourceFile::DOM_FORM_VALIDATION,
      "dom-form-validation-invalid-date-time"_ns, {}, mInputElement->OwnerDoc(),
      aMessage);
}

auto DateTimeLocalInputType::ConvertStringToNumber(const nsAString& aValue,
                                                   Localized) const
    -> StringToNumberResult {
  uint32_t year, month, day, timeInMs;
  if (!ParseDateTimeLocal(aValue, &year, &month, &day, &timeInMs)) {
    return {};
  }
  JS::ClippedTime time =
      JS::TimeClip(JS::MakeDate(year, month - 1, day, timeInMs));
  if (!time.isValid()) {
    return {};
  }
  return {Decimal::fromDouble(time.toDouble())};
}

bool DateTimeLocalInputType::ConvertNumberToString(
    Decimal aValue, Localized aLocalized, nsAString& aResultString) const {
  MOZ_ASSERT(aValue.isFinite(), "aValue must be a valid non-Infinite number.");

  aResultString.Truncate();

#ifdef MOZ_FIREBLOOD_GECKO
  double value = fb_dom_dtinput_floor_time_val(aValue.toDouble());

  double timeValue = PositiveFmod(value, kMsPerDay);
  if (!fb_dom_dtinput_time_finite(timeValue)) {
#else
  double value = std::floor(aValue.toDouble());

  double timeValue = PositiveFmod(value, kMsPerDay);
  if (!std::isfinite(timeValue)) {
#endif
    return false;
  }

  uint16_t milliseconds, seconds, minutes, hours;
  if (!GetTimeFromMs(timeValue, &hours, &minutes, &seconds, &milliseconds)) {
    return false;
  }

  double year = JS::YearFromTime(value);
  double month = JS::MonthFromTime(value);
  double day = JS::DayFromTime(value);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_dtinput_ymd_nan(year, month, day)) {
#else
  if (std::isnan(year) || std::isnan(month) || std::isnan(day)) {
#endif
    return false;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_dom_dti2_loc_yes_5(static_cast<uint32_t>(aLocalized), static_cast<uint32_t>(Localized::Yes)) != 0u) {
#else
  if (aLocalized == Localized::Yes) {
#endif
    intl::DateTimeFormat::ComponentsBag components;
    components.year = Some(intl::DateTimeFormat::Numeric::Numeric);
    components.month = Some(intl::DateTimeFormat::Month::TwoDigit);
    components.day = Some(intl::DateTimeFormat::Numeric::TwoDigit);
    components.hour = Some(intl::DateTimeFormat::Numeric::TwoDigit);
    components.minute = Some(intl::DateTimeFormat::Numeric::TwoDigit);
    components.second = seconds || milliseconds
                            ? Some(intl::DateTimeFormat::Numeric::TwoDigit)
                            : Nothing();
    components.fractionalSecondDigits = milliseconds ? Some(3) : Nothing();
    if (FormatDateTime(value, components, aResultString)) {
      return true;
    }
  }
  if (milliseconds != 0) {
    aResultString.AppendPrintf("%04.0f-%02.0f-%02.0fT%02d:%02d:%02d.%03d", year,
                               month + 1, day, hours, minutes, seconds,
                               milliseconds);
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_dom_w86_6_datetime_2(static_cast<int64_t>(seconds), static_cast<int64_t>(0)) != 0u) {
#else
  } else if (seconds != 0) {
#endif
    aResultString.AppendPrintf("%04.0f-%02.0f-%02.0fT%02d:%02d:%02d", year,
                               month + 1, day, hours, minutes, seconds);
  } else {
    aResultString.AppendPrintf("%04.0f-%02.0f-%02.0fT%02d:%02d", year,
                               month + 1, day, hours, minutes);
  }

  return true;
}

}  // namespace mozilla::dom
