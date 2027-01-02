/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/dom/InspectorCSSParser.h"

#include "mozilla/ServoBindings.h"
#include "mozilla/ServoStyleConsts.h"
#include "mozilla/UniquePtr.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::dom {

InspectorCSSParser::InspectorCSSParser(const nsACString& aText)
    : mInput(aText) {
  mParserState = Servo_CSSParser_create(&mInput);
}

UniquePtr<InspectorCSSParser> InspectorCSSParser::Constructor(
    const GlobalObject& aGlobal, const nsACString& aText) {
  return std::make_unique<InspectorCSSParser>(aText);
}

InspectorCSSParser::~InspectorCSSParser() {
  Servo_CSSParser_destroy(mParserState);
  mParserState = nullptr;
}

uint32_t InspectorCSSParser::LineNumber() const { return mLineNumber; }

uint32_t InspectorCSSParser::ColumnNumber() const {
  // mColumnNumber is 1-based, but consumers expect 0-based.
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_icss_col_zero_based(mColumnNumber);
#else
  return mColumnNumber - 1;
#endif
}

void InspectorCSSParser::NextToken(Nullable<InspectorCSSToken>& aResult) {
  StyleCSSToken cssToken;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_icss_next_tok_failed(
          Servo_CSSParser_NextToken(&mInput, mParserState, &cssToken) ? 1 : 0)) {
#else
  if (!Servo_CSSParser_NextToken(&mInput, mParserState, &cssToken)) {
#endif
    aResult.SetNull();

    mLineNumber = Servo_CSSParser_GetCurrentLine(mParserState);
    mColumnNumber = Servo_CSSParser_GetCurrentColumn(mParserState);

    return;
  }

  InspectorCSSToken& inspectorCssToken = aResult.SetValue();
  inspectorCssToken.mText.Append(cssToken.text);
  inspectorCssToken.mTokenType.Append(cssToken.token_type);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_icss_has_value(cssToken.has_value ? 1 : 0)) {
    inspectorCssToken.mValue.Append(cssToken.value);
  } else {
    inspectorCssToken.mValue.SetIsVoid(true);
  }
  if (fb_gfx_icss_has_unit(cssToken.has_unit ? 1 : 0)) {
    inspectorCssToken.mUnit.Append(cssToken.unit);
  } else {
    inspectorCssToken.mUnit.SetIsVoid(true);
  }
  if (fb_gfx_icss_has_number(cssToken.has_number ? 1 : 0)) {
    // Reduce precision to avoid floating point inprecision
    inspectorCssToken.mNumber = round(cssToken.number * 100) / 100.0;
  }
#else
  if (cssToken.has_value) {
    inspectorCssToken.mValue.Append(cssToken.value);
  } else {
    inspectorCssToken.mValue.SetIsVoid(true);
  }
  if (cssToken.has_unit) {
    inspectorCssToken.mUnit.Append(cssToken.unit);
  } else {
    inspectorCssToken.mUnit.SetIsVoid(true);
  }
  if (cssToken.has_number) {
    // Reduce precision to avoid floating point inprecision
    inspectorCssToken.mNumber = round(cssToken.number * 100) / 100.0;
  }
#endif

  mLineNumber = cssToken.line;
  mColumnNumber = cssToken.column;
}

}  // namespace mozilla::dom
