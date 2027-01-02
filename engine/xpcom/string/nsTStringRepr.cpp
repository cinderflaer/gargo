/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsTStringRepr.h"

#include "double-conversion/string-to-double.h"
#include "mozilla/FloatingPoint.h"
#include "nsError.h"
#include "nsString.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include <type_traits>
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::detail {

template <typename T>
typename nsTStringRepr<T>::char_type nsTStringRepr<T>::First() const {
  MOZ_RELEASE_ASSERT(this->mLength > 0, "|First()| called on an empty string");
  return this->mData[0];
}

template <typename T>
typename nsTStringRepr<T>::char_type nsTStringRepr<T>::Last() const {
  MOZ_RELEASE_ASSERT(this->mLength > 0, "|Last()| called on an empty string");
  return this->mData[this->mLength - 1];
}

template <typename T>
bool nsTStringRepr<T>::Equals(const self_type& aStr) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_equals_u8(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aStr.mData),
          static_cast<uint64_t>(aStr.mLength));
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_equals_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint16_t*>(aStr.mData),
          static_cast<uint64_t>(aStr.mLength));
    }
    if (fbRc == 0 || fbRc == 1) {
      return fbRc == 1;
    }
  }
#endif
  return this->mLength == aStr.mLength &&
         char_traits::equals(this->mData, aStr.mData, this->mLength);
}

template <typename T>
bool nsTStringRepr<T>::Equals(const self_type& aStr,
                              comparator_type aComp) const {
  return this->mLength == aStr.mLength &&
         aComp(this->mData, aStr.mData, this->mLength, aStr.mLength) == 0;
}

template <typename T>
bool nsTStringRepr<T>::Equals(const substring_tuple_type& aTuple) const {
  return Equals(substring_type(aTuple));
}

template <typename T>
bool nsTStringRepr<T>::Equals(const substring_tuple_type& aTuple,
                              comparator_type aComp) const {
  return Equals(substring_type(aTuple), aComp);
}

template <typename T>
bool nsTStringRepr<T>::Equals(const char_type* aData) const {
  // unfortunately, some callers pass null :-(
  if (!aData) {
    MOZ_ASSERT_UNREACHABLE("null data pointer");
    return this->mLength == 0;
  }

  // XXX avoid length calculation?
  size_type length = char_traits::length(aData);
  return this->mLength == length &&
         char_traits::equals(this->mData, aData, this->mLength);
}

template <typename T>
bool nsTStringRepr<T>::Equals(const char_type* aData,
                              comparator_type aComp) const {
  // unfortunately, some callers pass null :-(
  if (!aData) {
    MOZ_ASSERT_UNREACHABLE("null data pointer");
    return this->mLength == 0;
  }

  // XXX avoid length calculation?
  size_type length = char_traits::length(aData);
  return this->mLength == length &&
         aComp(this->mData, aData, this->mLength, length) == 0;
}

template <typename T>
bool nsTStringRepr<T>::EqualsASCII(const char* aData, size_type aLen) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_equals_ascii_u8(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aData),
          static_cast<uint64_t>(aLen));
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_equals_ascii_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aData),
          static_cast<uint64_t>(aLen));
    }
    if (fbRc == 0 || fbRc == 1) {
      return fbRc == 1;
    }
  }
#endif
  return this->mLength == aLen &&
         char_traits::compareASCII(this->mData, aData, aLen) == 0;
}

template <typename T>
bool nsTStringRepr<T>::EqualsASCII(const char* aData) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (aData) {
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_equals_ascii_cstr(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aData),
          static_cast<uint64_t>(this->mLength) + 1);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_equals_ascii_cstr_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aData),
          static_cast<uint64_t>(this->mLength) + 1);
    }
    if (fbRc == 0 || fbRc == 1) {
      return fbRc == 1;
    }
  }
#endif
  return char_traits::compareASCIINullTerminated(this->mData, this->mLength,
                                                 aData) == 0;
}

template <typename T>
bool nsTStringRepr<T>::EqualsLatin1(const char* aData,
                                    const size_type aLength) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if constexpr (std::is_same_v<T, char16_t>) {
    const int32_t fbRc = fb_str_equals_latin1_u16(
        reinterpret_cast<const uint16_t*>(this->mData),
        static_cast<uint64_t>(this->mLength),
        reinterpret_cast<const uint8_t*>(aData),
        static_cast<uint64_t>(aLength));
    if (fbRc == 0 || fbRc == 1) {
      return fbRc == 1;
    }
  }
#endif
  return (this->mLength == aLength) &&
         char_traits::equalsLatin1(this->mData, aData, aLength);
}

template <typename T>
bool nsTStringRepr<T>::LowerCaseEqualsASCII(const char* aData,
                                            size_type aLen) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_equals_ascii_ci(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aData),
          static_cast<uint64_t>(aLen));
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_equals_ascii_ci_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aData),
          static_cast<uint64_t>(aLen));
    }
    if (fbRc == 0 || fbRc == 1) {
      return fbRc == 1;
    }
  }
#endif
  return this->mLength == aLen &&
         char_traits::compareLowerCaseToASCII(this->mData, aData, aLen) == 0;
}

template <typename T>
bool nsTStringRepr<T>::LowerCaseEqualsASCII(const char* aData) const {
#ifdef MOZ_FIREBLOOD_GECKO
  if (aData) {
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_lower_equals_ascii_cstr(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aData),
          static_cast<uint64_t>(this->mLength) + 1);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_lower_equals_ascii_cstr_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aData),
          static_cast<uint64_t>(this->mLength) + 1);
    }
    if (fbRc == 0 || fbRc == 1) {
      return fbRc == 1;
    }
  }
#endif
  return char_traits::compareLowerCaseToASCIINullTerminated(
             this->mData, this->mLength, aData) == 0;
}

template <typename T>
int32_t nsTStringRepr<T>::Find(const string_view& aString,
                               index_type aOffset) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t fbPos = 0;
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_find_offset(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aString.data()),
          static_cast<uint64_t>(aString.size()), static_cast<uint64_t>(aOffset),
          &fbPos);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_find_offset_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint16_t*>(aString.data()),
          static_cast<uint64_t>(aString.size()), static_cast<uint64_t>(aOffset),
          &fbPos);
    }
    if (fbRc == 1) {
      return static_cast<int32_t>(fbPos);
    }
    if (fbRc == 0) {
      return kNotFound;
    }
  }
#endif
  auto idx = View().find(aString, aOffset);
  return idx == string_view::npos ? kNotFound : idx;
}

template <typename T>
int32_t nsTStringRepr<T>::LowerCaseFindASCII(const std::string_view& aString,
                                             index_type aOffset) const {
  if (aOffset > Length()) {
    return kNotFound;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t fbPos = 0;
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_lower_find_ascii(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aString.data()),
          static_cast<uint64_t>(aString.size()), static_cast<uint64_t>(aOffset),
          &fbPos);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_lower_find_ascii_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aString.data()),
          static_cast<uint64_t>(aString.size()), static_cast<uint64_t>(aOffset),
          &fbPos);
    }
    if (fbRc == 1) {
      return static_cast<int32_t>(fbPos);
    }
    if (fbRc == 0) {
      return kNotFound;
    }
  }
#endif
  auto begin = BeginReading();
  auto end = EndReading();
  auto it =
      std::search(begin + aOffset, end, aString.begin(), aString.end(),
                  [](char_type l, char r) {
                    MOZ_ASSERT(!(r & ~0x7F), "Unexpected non-ASCII character");
                    MOZ_ASSERT(char_traits::ASCIIToLower(r) == char_type(r),
                               "Search string must be ASCII lowercase");
                    return char_traits::ASCIIToLower(l) == char_type(r);
                  });
  return it == end ? kNotFound : std::distance(begin, it);
}

template <typename T>
int32_t nsTStringRepr<T>::RFind(const string_view& aString) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t fbPos = 0;
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_rfind(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aString.data()),
          static_cast<uint64_t>(aString.size()), &fbPos);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_rfind_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint16_t*>(aString.data()),
          static_cast<uint64_t>(aString.size()), &fbPos);
    }
    if (fbRc == 1) {
      return static_cast<int32_t>(fbPos);
    }
    if (fbRc == 0) {
      return kNotFound;
    }
  }
#endif
  auto idx = View().rfind(aString);
  return idx == string_view::npos ? kNotFound : idx;
}

template <typename T>
typename nsTStringRepr<T>::size_type nsTStringRepr<T>::CountChar(
    char_type aChar) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t fbCount = 0;
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_count_char(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength), static_cast<uint8_t>(aChar),
          &fbCount);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_count_char_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength), static_cast<uint16_t>(aChar),
          &fbCount);
    }
    if (fbRc == 0) {
      return static_cast<size_type>(fbCount);
    }
  }
#endif
  return std::count(BeginReading(), EndReading(), aChar);
}

template <typename T>
int32_t nsTStringRepr<T>::FindChar(char_type aChar, index_type aOffset) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t fbPos = 0;
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_find_char_offset(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength), static_cast<uint8_t>(aChar),
          static_cast<uint64_t>(aOffset), &fbPos);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_find_char_offset_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength), static_cast<uint16_t>(aChar),
          static_cast<uint64_t>(aOffset), &fbPos);
    }
    if (fbRc == 1) {
      return static_cast<int32_t>(fbPos);
    }
    if (fbRc == 0) {
      return kNotFound;
    }
  }
#endif
  auto idx = View().find(aChar, aOffset);
  return idx == string_view::npos ? kNotFound : idx;
}

template <typename T>
int32_t nsTStringRepr<T>::RFindChar(char_type aChar, int32_t aOffset) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t fbPos = 0;
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_rfind_char(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength), static_cast<uint8_t>(aChar),
          aOffset, &fbPos);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_rfind_char_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength), static_cast<uint16_t>(aChar),
          aOffset, &fbPos);
    }
    if (fbRc == 1) {
      return static_cast<int32_t>(fbPos);
    }
    if (fbRc == 0) {
      return kNotFound;
    }
  }
#endif
  auto idx = View().rfind(aChar, aOffset != -1 ? aOffset : string_view::npos);
  return idx == string_view::npos ? kNotFound : idx;
}

template <typename T>
int32_t nsTStringRepr<T>::FindCharInSet(const string_view& aSet,
                                        index_type aOffset) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t fbPos = 0;
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_find_char_in_set(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aSet.data()),
          static_cast<uint64_t>(aSet.size()), static_cast<uint64_t>(aOffset),
          &fbPos);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_find_char_in_set_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint16_t*>(aSet.data()),
          static_cast<uint64_t>(aSet.size()), static_cast<uint64_t>(aOffset),
          &fbPos);
    }
    if (fbRc == 1) {
      return static_cast<int32_t>(fbPos);
    }
    if (fbRc == 0) {
      return kNotFound;
    }
  }
#endif
  auto idx = View().find_first_of(aSet, aOffset);
  return idx == string_view::npos ? kNotFound : idx;
}

template <typename T>
int32_t nsTStringRepr<T>::RFindCharInSet(const string_view& aSet,
                                         int32_t aOffset) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    uint64_t fbPos = 0;
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_rfind_char_in_set(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aSet.data()),
          static_cast<uint64_t>(aSet.size()), aOffset, &fbPos);
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_rfind_char_in_set_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint16_t*>(aSet.data()),
          static_cast<uint64_t>(aSet.size()), aOffset, &fbPos);
    }
    if (fbRc == 1) {
      return static_cast<int32_t>(fbPos);
    }
    if (fbRc == 0) {
      return kNotFound;
    }
  }
#endif
  auto idx =
      View().find_last_of(aSet, aOffset != -1 ? aOffset : string_view::npos);
  return idx == string_view::npos ? kNotFound : idx;
}

template <typename T>
bool nsTStringRepr<T>::EqualsIgnoreCase(const std::string_view& aString) const {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    int32_t fbRc = -1;
    if constexpr (std::is_same_v<T, char>) {
      fbRc = fb_str_equals_ascii_ci(
          reinterpret_cast<const uint8_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aString.data()),
          static_cast<uint64_t>(aString.size()));
    } else if constexpr (std::is_same_v<T, char16_t>) {
      fbRc = fb_str_equals_ascii_ci_u16(
          reinterpret_cast<const uint16_t*>(this->mData),
          static_cast<uint64_t>(this->mLength),
          reinterpret_cast<const uint8_t*>(aString.data()),
          static_cast<uint64_t>(aString.size()));
    }
    if (fbRc == 0 || fbRc == 1) {
      return fbRc == 1;
    }
  }
#endif
  return std::equal(BeginReading(), EndReading(), aString.begin(),
                    aString.end(), [](char_type l, char r) {
                      return char_traits::ASCIIToLower(l) ==
                             char_traits::ASCIIToLower(char_type(r));
                    });
}

// We can't use the method `StringToDoubleConverter::ToDouble` due to linking
// issues on Windows as it's in mozglue. Instead, implement the selection logic
// using an overload set.
//
// StringToFloat is used instead of StringToDouble for floats due to differences
// in rounding behaviour.
static void StringToFP(
    const double_conversion::StringToDoubleConverter& aConverter,
    const char* aData, size_t aLength, int* aProcessed, float* aResult) {
  *aResult = aConverter.StringToFloat(aData, aLength, aProcessed);
}

static void StringToFP(
    const double_conversion::StringToDoubleConverter& aConverter,
    const char* aData, size_t aLength, int* aProcessed, double* aResult) {
  *aResult = aConverter.StringToDouble(aData, aLength, aProcessed);
}

static void StringToFP(
    const double_conversion::StringToDoubleConverter& aConverter,
    const char16_t* aData, size_t aLength, int* aProcessed, float* aResult) {
  *aResult = aConverter.StringToFloat(reinterpret_cast<const uc16*>(aData),
                                      aLength, aProcessed);
}

static void StringToFP(
    const double_conversion::StringToDoubleConverter& aConverter,
    const char16_t* aData, size_t aLength, int* aProcessed, double* aResult) {
  *aResult = aConverter.StringToDouble(reinterpret_cast<const uc16*>(aData),
                                       aLength, aProcessed);
}

template <typename FloatT, typename CharT>
static FloatT ParseFloatingPoint(const nsTStringRepr<CharT>& aString,
                                 bool aAllowTrailingChars,
                                 nsresult* aErrorCode) {
  // Performs conversion to double following the "rules for parsing
  // floating-point number values" from the HTML standard.
  // https://html.spec.whatwg.org/multipage/common-microsyntaxes.html#rules-for-parsing-floating-point-number-values
  //
  // This behaviour allows for leading spaces, and will not generate infinity or
  // NaN values except in error conditions.
#ifdef MOZ_FIREBLOOD_GECKO
  if (!aAllowTrailingChars) {
    if constexpr (std::is_same_v<FloatT, double> &&
                  std::is_same_v<CharT, char>) {
      if (aString.Data() && aString.Length() > 0 && aString.Length() <= 1024) {
        double fbVal = 0.0;
        if (fb_atof_parse_f64(reinterpret_cast<const uint8_t*>(aString.Data()),
                              aString.Length(), &fbVal) == 1) {
          *aErrorCode = std::isfinite(fbVal) ? NS_OK : NS_ERROR_ILLEGAL_VALUE;
          return fbVal;
        }
        double fbLexVal = 0.0;
        if (fb_mozilla_ml_parse_f64(
                reinterpret_cast<const uint8_t*>(aString.Data()),
                aString.Length(), &fbLexVal) == 1) {
          *aErrorCode =
              std::isfinite(fbLexVal) ? NS_OK : NS_ERROR_ILLEGAL_VALUE;
          return fbLexVal;
        }
      }
    }
  }
#endif
  int flags = double_conversion::StringToDoubleConverter::ALLOW_LEADING_SPACES;
  if (aAllowTrailingChars) {
    flags |= double_conversion::StringToDoubleConverter::ALLOW_TRAILING_JUNK;
  }
  double_conversion::StringToDoubleConverter converter(
      flags, mozilla::UnspecifiedNaN<double>(),
      mozilla::UnspecifiedNaN<double>(), nullptr, nullptr);

  FloatT result;
  int processed;
  StringToFP(converter, aString.Data(), aString.Length(), &processed, &result);

  *aErrorCode = std::isfinite(result) ? NS_OK : NS_ERROR_ILLEGAL_VALUE;
  return result;
}

template <typename T>
double nsTStringRepr<T>::ToDouble(nsresult* aErrorCode) const {
  return ParseFloatingPoint<double, T>(*this, /* aAllowTrailingChars */ false,
                                       aErrorCode);
}

template <typename T>
double nsTStringRepr<T>::ToDoubleAllowTrailingChars(
    nsresult* aErrorCode) const {
  return ParseFloatingPoint<double, T>(*this, /* aAllowTrailingChars */ true,
                                       aErrorCode);
}

template <typename T>
float nsTStringRepr<T>::ToFloat(nsresult* aErrorCode) const {
  return ParseFloatingPoint<float, T>(*this, /* aAllowTrailingChars */ false,
                                      aErrorCode);
}

template <typename T>
float nsTStringRepr<T>::ToFloatAllowTrailingChars(nsresult* aErrorCode) const {
  return ParseFloatingPoint<float, T>(*this, /* aAllowTrailingChars */ true,
                                      aErrorCode);
}

}  // namespace mozilla::detail

template class mozilla::detail::nsTStringRepr<char>;
template class mozilla::detail::nsTStringRepr<char16_t>;
