/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsStyleUtil.h"

#include "mozilla/ExpandedPrincipal.h"
#include "mozilla/dom/Document.h"
#include "mozilla/dom/PolicyContainer.h"
#include "mozilla/intl/oxilangtag_ffi_generated.h"
#include "nsContentUtils.h"
#include "nsIContent.h"
#include "nsIContentSecurityPolicy.h"
#include "nsLayoutUtils.h"
#include "nsStyleConsts.h"
#include "nsStyleStruct.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

static bool EqualsMaybeIgnoreCase(const nsAString& aA, const nsAString& aB,
                                  nsCaseTreatment aCaseTreatment) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_styu6_use_ignore_case(
             static_cast<int32_t>(aCaseTreatment),
             static_cast<int32_t>(eIgnoreCase)) != 0
             ? nsContentUtils::EqualsIgnoreASCIICase(aA, aB)
             : aA.Equals(aB);
#else
  return aCaseTreatment == eIgnoreCase
             ? nsContentUtils::EqualsIgnoreASCIICase(aA, aB)
             : aA.Equals(aB);
#endif
}

// Compare two language strings
bool nsStyleUtil::DashMatchCompare(const nsAString& aAttributeValue,
                                   const nsAString& aSelectorValue,
                                   nsCaseTreatment aCaseTreatment) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_dash_match_u16(
             reinterpret_cast<const uint16_t*>(aAttributeValue.BeginReading()),
             static_cast<uint64_t>(aAttributeValue.Length()),
             reinterpret_cast<const uint16_t*>(aSelectorValue.BeginReading()),
             static_cast<uint64_t>(aSelectorValue.Length()),
             aCaseTreatment == eIgnoreCase ? 1 : 0) == 1;
#endif
  uint32_t selectorLen = aSelectorValue.Length();
  uint32_t attributeLen = aAttributeValue.Length();
  if (selectorLen > attributeLen) {
    return false;
  }
  nsAString::const_iterator iter;
  if (selectorLen != attributeLen &&
      *aAttributeValue.BeginReading(iter).advance(selectorLen) !=
          char16_t('-')) {
    // to match, the aAttributeValue must have a dash after the end of
    // the aSelectorValue's text (unless the aSelectorValue and the
    // aAttributeValue have the same text)
    return false;
  }
  return EqualsMaybeIgnoreCase(aSelectorValue,
                               Substring(aAttributeValue, 0, selectorLen),
                               aCaseTreatment);
}

bool nsStyleUtil::LangTagCompare(const nsACString& aAttributeValue,
                                 const nsACString& aSelectorValue) {
  if (aAttributeValue.IsEmpty() || aSelectorValue.IsEmpty()) {
    return false;
  }

  class MOZ_RAII AutoLangTag final {
   public:
    AutoLangTag() = delete;
    AutoLangTag(const AutoLangTag& aOther) = delete;
    explicit AutoLangTag(const nsACString& aLangTag) {
      mLangTag = intl::ffi::lang_tag_new(&aLangTag);
    }

    ~AutoLangTag() {
      if (mLangTag) {
        intl::ffi::lang_tag_destroy(mLangTag);
      }
    }

    bool IsValid() const { return mLangTag; }
    operator intl::ffi::LangTag*() const { return mLangTag; }

    void Reset(const nsACString& aLangTag) {
      if (mLangTag) {
        intl::ffi::lang_tag_destroy(mLangTag);
      }
      mLangTag = intl::ffi::lang_tag_new(&aLangTag);
    }

   private:
    intl::ffi::LangTag* mLangTag = nullptr;
  };

  AutoLangTag langAttr(aAttributeValue);

  // Non-BCP47 extension: recognize '_' as an alternative subtag delimiter.
  nsAutoCString attrTemp;
  if (!langAttr.IsValid()) {
    if (aAttributeValue.Contains('_')) {
      attrTemp = aAttributeValue;
      attrTemp.ReplaceChar('_', '-');
      langAttr.Reset(attrTemp);
    }
  }

  if (!langAttr.IsValid()) {
    return false;
  }

  return intl::ffi::lang_tag_matches(langAttr, &aSelectorValue);
}

bool nsStyleUtil::ValueIncludes(const nsAString& aValueList,
                                const nsAString& aValue,
                                nsCaseTreatment aCaseTreatment) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_value_includes_u16(
             reinterpret_cast<const uint16_t*>(aValueList.BeginReading()),
             static_cast<uint64_t>(aValueList.Length()),
             reinterpret_cast<const uint16_t*>(aValue.BeginReading()),
             static_cast<uint64_t>(aValue.Length()),
             aCaseTreatment == eIgnoreCase ? 1 : 0) == 1;
#endif
  const char16_t *p = aValueList.BeginReading(),
                 *p_end = aValueList.EndReading();

  while (p < p_end) {
    // skip leading space
    while (p != p_end && nsContentUtils::IsHTMLWhitespace(*p)) {
      ++p;
    }

    const char16_t* val_start = p;

    // look for space or end
    while (p != p_end && !nsContentUtils::IsHTMLWhitespace(*p)) {
      ++p;
    }

    if (val_start < p && EqualsMaybeIgnoreCase(aValue, Substring(val_start, p),
                                               aCaseTreatment)) {
      return true;
    }

    ++p;  // we know the next character is not whitespace
  }
  return false;
}

void nsStyleUtil::AppendQuotedCSSString(const nsACString& aString,
                                        nsACString& aReturn, char aQuoteChar) {
  MOZ_ASSERT(aQuoteChar == '\'' || aQuoteChar == '"',
             "CSS strings must be quoted with ' or \"");
#ifdef MOZ_FIREBLOOD_GECKO
  const uint64_t srcLen = static_cast<uint64_t>(aString.Length());
  const auto* srcPtr = reinterpret_cast<const uint8_t*>(aString.BeginReading());
  const uint8_t q = static_cast<uint8_t>(aQuoteChar);
  const uint64_t need = fb_gfx_quote_css_string_len(srcPtr, srcLen, q);
  const uint32_t oldLen = aReturn.Length();
  aReturn.SetLength(oldLen + static_cast<uint32_t>(need));
  uint64_t written = 0;
  if (fb_gfx_quote_css_string(
          srcPtr, srcLen, q,
          reinterpret_cast<uint8_t*>(aReturn.BeginWriting() + oldLen), need,
          &written) == 0) {
    aReturn.Truncate(oldLen + static_cast<uint32_t>(written));
    return;
  }
  aReturn.Truncate(oldLen);
#endif

  aReturn.Append(aQuoteChar);

  const char* in = aString.BeginReading();
  const char* const end = aString.EndReading();
  for (; in != end; in++) {
    if (*in == '\\' || *in == aQuoteChar) {
      // Escape backslash and quote characters symbolically.
      // It's not technically necessary to escape the quote
      // character that isn't being used to delimit the string,
      // but we do it anyway because that makes testing simpler.
      aReturn.Append('\\');
    }
    aReturn.Append(*in);
  }
  aReturn.Append(aQuoteChar);
}

/* static */
void nsStyleUtil::AppendEscapedCSSIdent(const nsAString& aIdent,
                                        nsAString& aReturn) {
  // The relevant parts of the CSS grammar are:
  //   ident    ([-]?{nmstart}|[-][-]){nmchar}*
  //   nmstart  [_a-z]|{nonascii}|{escape}
  //   nmchar   [_a-z0-9-]|{nonascii}|{escape}
  //   nonascii [^\0-\177]
  //   escape   {unicode}|\\[^\n\r\f0-9a-f]
  //   unicode  \\[0-9a-f]{1,6}(\r\n|[ \n\r\t\f])?
  // from http://www.w3.org/TR/CSS21/syndata.html#tokenization but
  // modified for idents by
  // http://dev.w3.org/csswg/cssom/#serialize-an-identifier and
  // http://dev.w3.org/csswg/css-syntax/#would-start-an-identifier

  const char16_t* in = aIdent.BeginReading();
  const char16_t* const end = aIdent.EndReading();

  if (in == end) {
    return;
  }

  // A leading dash does not need to be escaped as long as it is not the
  // *only* character in the identifier.
  if (*in == '-') {
    if (in + 1 == end) {
      aReturn.Append(char16_t('\\'));
      aReturn.Append(char16_t('-'));
      return;
    }

    aReturn.Append(char16_t('-'));
    ++in;
  }

  // Escape a digit at the start (including after a dash),
  // numerically.  If we didn't escape it numerically, it would get
  // interpreted as a numeric escape for the wrong character.
  if (in != end && ('0' <= *in && *in <= '9')) {
    aReturn.AppendPrintf("\\%x ", *in);
    ++in;
  }

  for (; in != end; ++in) {
    char16_t ch = *in;
    if (ch == 0x00) {
      aReturn.Append(char16_t(0xFFFD));
    } else if (ch < 0x20 || 0x7F == ch) {
      // Escape U+0000 through U+001F and U+007F numerically.
      aReturn.AppendPrintf("\\%x ", *in);
    } else {
      // Escape ASCII non-identifier printables as a backslash plus
      // the character.
      if (ch < 0x7F && ch != '_' && ch != '-' && (ch < '0' || '9' < ch) &&
          (ch < 'A' || 'Z' < ch) && (ch < 'a' || 'z' < ch)) {
        aReturn.Append(char16_t('\\'));
      }
      aReturn.Append(ch);
    }
  }
}

/* static */
float nsStyleUtil::ColorComponentToFloat(uint8_t aAlpha) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_color_component_to_float(aAlpha);
#endif
  // Alpha values are expressed as decimals, so we should convert
  // back, using as few decimal places as possible for
  // round-tripping.
  // First try two decimal places:
  float rounded = NS_roundf(float(aAlpha) * 100.0f / 255.0f) / 100.0f;
  if (FloatToColorComponent(rounded) != aAlpha) {
    // Use three decimal places.
    rounded = NS_roundf(float(aAlpha) * 1000.0f / 255.0f) / 1000.0f;
  }
  return rounded;
}

/* static */
void nsStyleUtil::GetSerializedColorValue(nscolor aColor,
                                          nsAString& aSerializedColor) {
  MOZ_ASSERT(aSerializedColor.IsEmpty());

  const bool hasAlpha = NS_GET_A(aColor) != 255;
  if (hasAlpha) {
    aSerializedColor.AppendLiteral("rgba(");
  } else {
    aSerializedColor.AppendLiteral("rgb(");
  }
  aSerializedColor.AppendInt(NS_GET_R(aColor));
  aSerializedColor.AppendLiteral(", ");
  aSerializedColor.AppendInt(NS_GET_G(aColor));
  aSerializedColor.AppendLiteral(", ");
  aSerializedColor.AppendInt(NS_GET_B(aColor));
  if (hasAlpha) {
    aSerializedColor.AppendLiteral(", ");
    float alpha = nsStyleUtil::ColorComponentToFloat(NS_GET_A(aColor));
    nsStyleUtil::AppendCSSNumber(alpha, aSerializedColor);
  }
  aSerializedColor.AppendLiteral(")");
}

/* static */
bool nsStyleUtil::IsSignificantChild(nsIContent* aChild,
                                     bool aWhitespaceIsSignificant) {
  bool isText = aChild->IsText();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_styu2_non_text_significant(
          isText ? 1 : 0, aChild->IsComment() ? 1 : 0,
          aChild->IsProcessingInstruction() ? 1 : 0) != 0) {
    return true;
  }
  if (!isText) {
    return false;
  }
  const uint32_t textLen = aChild->TextLength();
  if (textLen == 0) {
    return false;
  }
  return fb_gfx_styu2_text_is_significant(
             textLen, aWhitespaceIsSignificant ? 1 : 0,
             aWhitespaceIsSignificant ? 0 : (aChild->TextIsOnlyWhitespace() ? 1 : 0)) != 0;
#else
  if (!isText && !aChild->IsComment() && !aChild->IsProcessingInstruction()) {
    return true;
  }

  return isText && aChild->TextLength() != 0 &&
         (aWhitespaceIsSignificant || !aChild->TextIsOnlyWhitespace());
#endif
}

/* static */
bool nsStyleUtil::ThreadSafeIsSignificantChild(const nsIContent* aChild,
                                               bool aWhitespaceIsSignificant) {
  bool isText = aChild->IsText();

  if (!isText && !aChild->IsComment() && !aChild->IsProcessingInstruction()) {
    return true;
  }

  return isText && aChild->TextLength() != 0 &&
         (aWhitespaceIsSignificant ||
          !aChild->ThreadSafeTextIsOnlyWhitespace());
}

// For a replaced element whose concrete object size is no larger than the
// element's content-box, this method checks whether the given
// "object-position" coordinate might cause overflow in its dimension.
static bool ObjectPositionCoordMightCauseOverflow(
    const LengthPercentage& aCoord) {
  // Any nonzero length in "object-position" can push us to overflow
  // (particularly if our concrete object size is exactly the same size as the
  // replaced element's content-box).
  if (!aCoord.ConvertsToPercentage()) {
    return !aCoord.ConvertsToLength() || aCoord.ToLengthInCSSPixels() != 0.0f;
  }

  // Percentages are interpreted as a fraction of the extra space. So,
  // percentages in the 0-100% range are safe, but values outside of that
  // range could cause overflow.
  float percentage = aCoord.ToPercentage();
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_styu8_pct_out_of_unit(percentage) != 0;
#endif
  return percentage < 0.0f || percentage > 1.0f;
}

/* static */
bool nsStyleUtil::ObjectPropsMightCauseOverflow(
    const nsStylePosition* aStylePos) {
  auto objectFit = aStylePos->mObjectFit;

  // "object-fit: cover" & "object-fit: none" can give us a render rect that's
  // larger than our container element's content-box.
  if (objectFit == StyleObjectFit::Cover || objectFit == StyleObjectFit::None) {
    return true;
  }
  // (All other object-fit values produce a concrete object size that's no
  // larger than the constraint region.)

  // Check each of our "object-position" coords to see if it could cause
  // overflow in its dimension:
  const Position& objectPosistion = aStylePos->mObjectPosition;
  if (ObjectPositionCoordMightCauseOverflow(objectPosistion.horizontal) ||
      ObjectPositionCoordMightCauseOverflow(objectPosistion.vertical)) {
    return true;
  }

  return false;
}

/* static */
bool nsStyleUtil::CSPAllowsInlineStyle(
    dom::Element* aElement, dom::Document* aDocument,
    nsIPrincipal* aTriggeringPrincipal, uint32_t aLineNumber,
    uint32_t aColumnNumber, const nsAString& aStyleText, nsresult* aRv) {
  nsresult rv;

  if (aRv) {
    *aRv = NS_OK;
  }

  nsCOMPtr<nsIContentSecurityPolicy> csp;
  if (aTriggeringPrincipal && BasePrincipal::Cast(aTriggeringPrincipal)
                                  ->OverridesCSP(aDocument->NodePrincipal())) {
    nsCOMPtr<nsIExpandedPrincipal> ep = do_QueryInterface(aTriggeringPrincipal);
    if (ep) {
      // Bug 1548468: Move CSP off ExpandedPrincipal
      csp = ep->GetCsp();
    }
  } else {
    csp = PolicyContainer::GetCSP(aDocument->GetPolicyContainer());
  }

  if (!csp) {
    // No CSP --> the style is allowed
    return true;
  }

  // Hack to allow Devtools to edit inline styles
  if (csp->GetSkipAllowInlineStyleCheck()) {
    return true;
  }

  bool isStyleElement = false;
  // Query the nonce.
  nsAutoString nonce;
  if (aElement && aElement->NodeInfo()->NameAtom() == nsGkAtoms::style) {
    isStyleElement = true;
    nsString* cspNonce =
        static_cast<nsString*>(aElement->GetProperty(nsGkAtoms::nonce));
    if (cspNonce) {
      nonce = *cspNonce;
    }
  }

  bool allowInlineStyle = true;
  rv = csp->GetAllowsInline(
      isStyleElement ? nsIContentSecurityPolicy::STYLE_SRC_ELEM_DIRECTIVE
                     : nsIContentSecurityPolicy::STYLE_SRC_ATTR_DIRECTIVE,
      !isStyleElement /* aHasUnsafeHash */, nonce,
      false,              // aParserCreated only applies to scripts
      aElement, nullptr,  // nsICSPEventListener
      aStyleText, aLineNumber, aColumnNumber, &allowInlineStyle);
  NS_ENSURE_SUCCESS(rv, false);

  return allowInlineStyle;
}
