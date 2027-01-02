/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsPersistentProperties.h"

#include "mozilla/ArenaAllocatorExtensions.h"
#include "nsArrayEnumerator.h"
#include "nsCOMArray.h"
#include "nsID.h"
#include "nsIProperties.h"
#include "nsPrintfCString.h"
#include "nsUnicharInputStream.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using mozilla::ArenaStrdup;

//
// parser stuff
//
enum EParserState {
  eParserState_AwaitingKey,
  eParserState_Key,
  eParserState_AwaitingValue,
  eParserState_Value,
  eParserState_Comment
};

enum EParserSpecial {
  eParserSpecial_None,     // not parsing a special character
  eParserSpecial_Escaped,  // awaiting a special character
  eParserSpecial_Unicode   // parsing a \Uxxx value
};

class MOZ_STACK_CLASS nsPropertiesParser {
 public:
  explicit nsPropertiesParser(nsIPersistentProperties* aProps)
      : mUnicodeValuesRead(0),
        mUnicodeValue(u'\0'),
        mHaveMultiLine(false),
        mMultiLineCanSkipN(false),
        mState(eParserState_AwaitingKey),
        mSpecialState(eParserSpecial_None),
        mProps(aProps) {}

  void FinishValueState(nsAString& aOldValue) {
    static const char trimThese[] = " \t";
    mKey.Trim(trimThese, false, true);
    mProps->SetStringProperty(NS_ConvertUTF16toUTF8(mKey), mValue, aOldValue);
    mSpecialState = eParserSpecial_None;
    WaitForKey();
  }

  EParserState GetState() { return mState; }

  static nsresult SegmentWriter(nsIUnicharInputStream* aStream, void* aClosure,
                                const char16_t* aFromSegment,
                                uint32_t aToOffset, uint32_t aCount,
                                uint32_t* aWriteCount);

  nsresult ParseBuffer(const char16_t* aBuffer, uint32_t aBufferLength);

 private:
  bool ParseValueCharacter(
      char16_t aChar,                // character that is just being parsed
      const char16_t* aCur,          // pointer to character aChar in the buffer
      const char16_t*& aTokenStart,  // string copying is done in blocks as big
                                     // as possible, aTokenStart points to the
                                     // beginning of this block
      nsAString& aOldValue);  // when duplicate property is found, new value
                              // is stored into hashtable and the old one is
                              // placed in this variable

  void WaitForKey() {
#ifdef MOZ_FIREBLOOD_GECKO
    mState = static_cast<EParserState>(fb_xpcom_props_state_await_key());
#else
    mState = eParserState_AwaitingKey;
#endif
  }

  void EnterKeyState() {
    mKey.Truncate();
#ifdef MOZ_FIREBLOOD_GECKO
    mState = static_cast<EParserState>(fb_xpcom_props_state_key());
#else
    mState = eParserState_Key;
#endif
  }

  void WaitForValue() {
#ifdef MOZ_FIREBLOOD_GECKO
    mState = static_cast<EParserState>(fb_xpcom_props_state_await_val());
#else
    mState = eParserState_AwaitingValue;
#endif
  }

  void EnterValueState() {
    mValue.Truncate();
#ifdef MOZ_FIREBLOOD_GECKO
    mState = static_cast<EParserState>(fb_xpcom_props_state_val());
    mSpecialState = static_cast<EParserSpecial>(fb_xpcom_props_spec_none());
#else
    mState = eParserState_Value;
    mSpecialState = eParserSpecial_None;
#endif
  }

  void EnterCommentState() {
#ifdef MOZ_FIREBLOOD_GECKO
    mState = static_cast<EParserState>(fb_xpcom_props_state_comment());
#else
    mState = eParserState_Comment;
#endif
  }

  nsAutoString mKey;
  nsAutoString mValue;

  uint32_t mUnicodeValuesRead;  // should be 4!
  char16_t mUnicodeValue;       // currently parsed unicode value
  bool mHaveMultiLine;          // is TRUE when last processed characters form
                                // any of following sequences:
                                //  - "\\\r"
                                //  - "\\\n"
                                //  - "\\\r\n"
                                //  - any sequence above followed by any
                                //    combination of ' ' and '\t'
  bool mMultiLineCanSkipN;      // TRUE if "\\\r" was detected
  EParserState mState;
  // if we see a '\' then we enter this special state
  EParserSpecial mSpecialState;
  nsCOMPtr<nsIPersistentProperties> mProps;
};

inline bool IsWhiteSpace(char16_t aChar) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_props_is_ws_u16(aChar) != 0;
#else
  return (aChar == ' ') || (aChar == '\t') || (aChar == '\r') ||
         (aChar == '\n');
#endif
}

inline bool IsEOL(char16_t aChar) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_props_is_eol_u16(aChar) != 0;
#else
  return (aChar == '\r') || (aChar == '\n');
#endif
}

bool nsPropertiesParser::ParseValueCharacter(char16_t aChar,
                                             const char16_t* aCur,
                                             const char16_t*& aTokenStart,
                                             nsAString& aOldValue) {
  switch (mSpecialState) {
    // the normal state - look for special characters
    case eParserSpecial_None:
      switch (aChar) {
        case '\\':
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_xpcom_pp3_have_multiline(mHaveMultiLine ? 1u : 0u) != 0u) {
#else
          if (mHaveMultiLine) {
#endif
            // there is nothing to append to mValue yet
            mHaveMultiLine = false;
          } else {
            mValue += Substring(aTokenStart, aCur);
          }

          mSpecialState = eParserSpecial_Escaped;
          break;

        case '\n':
          // if we detected multiline and got only "\\\r" ignore next "\n" if
          // any
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_xpcom_pp3_ml_skip_n(mHaveMultiLine ? 1u : 0u,
                                     mMultiLineCanSkipN ? 1u : 0u) != 0u) {
#else
          if (mHaveMultiLine && mMultiLineCanSkipN) {
#endif
            // but don't allow another '\n' to be skipped
            mMultiLineCanSkipN = false;
            // Now there is nothing to append to the mValue since we are
            // skipping whitespaces at the beginning of the new line of the
            // multiline property. Set aTokenStart properly to ensure that
            // nothing is appended if we find regular line-end or the end of the
            // buffer.
            aTokenStart = aCur + 1;
            break;
          }
          [[fallthrough]];

        case '\r':
          // we're done! We have a key and value
          mValue += Substring(aTokenStart, aCur);
          FinishValueState(aOldValue);
          mHaveMultiLine = false;
          break;

        default:
          // there is nothing to do with normal characters,
          // but handle multilines correctly
          if (mHaveMultiLine) {
#ifdef MOZ_FIREBLOOD_GECKO
            if (fb_xpcom_props_is_space_or_tab_u16(aChar) != 0u) {
#else
            if (aChar == ' ' || aChar == '\t') {
#endif
              // don't allow another '\n' to be skipped
              mMultiLineCanSkipN = false;
              // Now there is nothing to append to the mValue since we are
              // skipping whitespaces at the beginning of the new line of the
              // multiline property. Set aTokenStart properly to ensure that
              // nothing is appended if we find regular line-end or the end of
              // the buffer.
              aTokenStart = aCur + 1;
              break;
            }
            mHaveMultiLine = false;
            aTokenStart = aCur;
          }
          break;  // from switch on (aChar)
      }
      break;  // from switch on (mSpecialState)

    // saw a \ character, so parse the character after that
    case eParserSpecial_Escaped:
      // probably want to start parsing at the next token
      // other characters, like 'u' might override this
      aTokenStart = aCur + 1;
      mSpecialState = eParserSpecial_None;

      switch (aChar) {
        // the easy characters - \t, \n, and so forth
#ifdef MOZ_FIREBLOOD_GECKO
        case 't':
        case 'n':
        case 'r':
        case '\\':
          mValue += static_cast<char16_t>(fb_xpcom_props_escape_char_out(aChar));
          break;
#else
        case 't':
          mValue += char16_t('\t');
          break;
        case 'n':
          mValue += char16_t('\n');
          break;
        case 'r':
          mValue += char16_t('\r');
          break;
        case '\\':
          mValue += char16_t('\\');
          break;
#endif

        // switch to unicode mode!
#ifdef MOZ_FIREBLOOD_GECKO
        case 'u':
        case 'U':
          if (fb_xpcom_props_is_unicode_esc(aChar) != 0) {
            mSpecialState = eParserSpecial_Unicode;
            mUnicodeValuesRead = 0;
            mUnicodeValue = 0;
          }
          break;
#else
        case 'u':
        case 'U':
          mSpecialState = eParserSpecial_Unicode;
          mUnicodeValuesRead = 0;
          mUnicodeValue = 0;
          break;
#endif

        // a \ immediately followed by a newline means we're going multiline
#ifdef MOZ_FIREBLOOD_GECKO
        case '\r':
        case '\n':
          if (fb_xpcom_props_is_multiline_char(aChar) != 0) {
            mHaveMultiLine = true;
            mMultiLineCanSkipN = (aChar == '\r');
            mSpecialState = eParserSpecial_None;
          }
          break;
#else
        case '\r':
        case '\n':
          mHaveMultiLine = true;
          mMultiLineCanSkipN = (aChar == '\r');
          mSpecialState = eParserSpecial_None;
          break;
#endif

        default:
          // don't recognize the character, so just append it
          mValue += aChar;
          break;
      }
      break;

    // we're in the middle of parsing a 4-character unicode value
    // like \u5f39
    case eParserSpecial_Unicode:
#ifdef MOZ_FIREBLOOD_GECKO
      if (int32_t digit = fb_xpcom_props_parse_hex_digit(aChar); digit >= 0) {
        mUnicodeValue = fb_xpcom_props_hex_step(mUnicodeValue, digit);
      } else {
        // non-hex character. Append what we have, and move on.
        mValue += mUnicodeValue;
        mSpecialState = eParserSpecial_None;

        // leave aTokenStart at this unknown character, so it gets appended
        aTokenStart = aCur;

        // ensure parsing this non-hex character again
        return false;
      }
#else
      if ('0' <= aChar && aChar <= '9') {
        mUnicodeValue = (mUnicodeValue << 4) | (aChar - '0');
      } else if ('a' <= aChar && aChar <= 'f') {
        mUnicodeValue = (mUnicodeValue << 4) | (aChar - 'a' + 0x0a);
      } else if ('A' <= aChar && aChar <= 'F') {
        mUnicodeValue = (mUnicodeValue << 4) | (aChar - 'A' + 0x0a);
      } else {
        // non-hex character. Append what we have, and move on.
        mValue += mUnicodeValue;
        mSpecialState = eParserSpecial_None;

        // leave aTokenStart at this unknown character, so it gets appended
        aTokenStart = aCur;

        // ensure parsing this non-hex character again
        return false;
      }
#endif

#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_pp3_unicode_done(++mUnicodeValuesRead) != 0u) {
#else
      if (++mUnicodeValuesRead >= 4) {
#endif
        aTokenStart = aCur + 1;
        mSpecialState = eParserSpecial_None;
        mValue += mUnicodeValue;
      }

      break;
  }

  return true;
}

nsresult nsPropertiesParser::SegmentWriter(nsIUnicharInputStream* aStream,
                                           void* aClosure,
                                           const char16_t* aFromSegment,
                                           uint32_t aToOffset, uint32_t aCount,
                                           uint32_t* aWriteCount) {
  nsPropertiesParser* parser = static_cast<nsPropertiesParser*>(aClosure);
  parser->ParseBuffer(aFromSegment, aCount);

  *aWriteCount = aCount;
  return NS_OK;
}

nsresult nsPropertiesParser::ParseBuffer(const char16_t* aBuffer,
                                         uint32_t aBufferLength) {
  const char16_t* cur = aBuffer;
  const char16_t* end = aBuffer + aBufferLength;

  // points to the start/end of the current key or value
  const char16_t* tokenStart = nullptr;

  // if we're in the middle of parsing a key or value, make sure
  // the current token points to the beginning of the current buffer
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pp3_is_token_state(static_cast<uint32_t>(mState),
                                  static_cast<uint32_t>(eParserState_Key),
                                  static_cast<uint32_t>(eParserState_Value)) !=
      0u) {
#else
  if (mState == eParserState_Key || mState == eParserState_Value) {
#endif
    tokenStart = aBuffer;
  }

  nsAutoString oldValue;

#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_xpcom_pp3_cur_not_end(cur != end ? 1u : 0u) != 0u) {
#else
  while (cur != end) {
#endif
    char16_t c = *cur;

    switch (mState) {
      case eParserState_AwaitingKey:
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_xpcom_props_is_comment_start(c) != 0) {
#else
        if (c == '#' || c == '!') {
#endif
          EnterCommentState();
        }

#ifdef MOZ_FIREBLOOD_GECKO
        else if (fb_xpcom_pp3_not_ws(IsWhiteSpace(c) ? 1u : 0u) != 0u) {
#else
        else if (!IsWhiteSpace(c)) {
#endif
          // not a comment, not whitespace, we must have found a key!
          EnterKeyState();
          tokenStart = cur;
        }
        break;

      case eParserState_Key:
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_xpcom_props_is_key_delim(c) != 0) {
#else
        if (c == '=' || c == ':') {
#endif
          mKey += Substring(tokenStart, cur);
          WaitForValue();
        }
        break;

      case eParserState_AwaitingValue:
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_xpcom_pp3_await_val_eol(IsEOL(c) ? 1u : 0u) != 0u) {
#else
        if (IsEOL(c)) {
#endif
          // no value at all! mimic the normal value-ending
          EnterValueState();
          FinishValueState(oldValue);
        }

        // ignore white space leading up to the value
#ifdef MOZ_FIREBLOOD_GECKO
        else if (fb_xpcom_pp3_await_val_not_ws(IsWhiteSpace(c) ? 1u : 0u) !=
                 0u) {
#else
        else if (!IsWhiteSpace(c)) {
#endif
          tokenStart = cur;
          EnterValueState();

          // make sure to handle this first character
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_xpcom_pp3_parse_ok(
                  ParseValueCharacter(c, cur, tokenStart, oldValue) ? 1u
                                                                    : 0u) !=
              0u) {
#else
          if (ParseValueCharacter(c, cur, tokenStart, oldValue)) {
#endif
            cur++;
          }
          // If the character isn't consumed, don't do cur++ and parse
          // the character again. This can happen f.e. for char 'X' in sequence
          // "\u00X". This character can be control character and must be
          // processed again.
          continue;
        }
        break;

      case eParserState_Value:
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_xpcom_pp3_val_parse_ok(
                ParseValueCharacter(c, cur, tokenStart, oldValue) ? 1u : 0u) !=
            0u) {
#else
        if (ParseValueCharacter(c, cur, tokenStart, oldValue)) {
#endif
          cur++;
        }
        // See few lines above for reason of doing this
        continue;

      case eParserState_Comment:
        // stay in this state till we hit EOL
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_xpcom_pp3_comment_eol(static_cast<uint16_t>(c)) != 0u) {
#else
        if (c == '\r' || c == '\n') {
#endif
          WaitForKey();
        }
        break;
    }

    // finally, advance to the next character
    cur++;
  }

  // if we're still parsing the value and are in eParserSpecial_None, then
  // append whatever we have..
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pp3_tail_val(mState == eParserState_Value ? 1u : 0u,
                            tokenStart ? 1u : 0u,
                            mSpecialState == eParserSpecial_None ? 1u : 0u) !=
      0u) {
#else
  if (mState == eParserState_Value && tokenStart &&
      mSpecialState == eParserSpecial_None) {
#endif
    mValue += Substring(tokenStart, cur);
  }
  // if we're still parsing the key, then append whatever we have..
#ifdef MOZ_FIREBLOOD_GECKO
  else if (fb_xpcom_pp3_tail_key(mState == eParserState_Key ? 1u : 0u,
                                 tokenStart ? 1u : 0u) != 0u) {
#else
  else if (mState == eParserState_Key && tokenStart) {
#endif
    mKey += Substring(tokenStart, cur);
  }

  return NS_OK;
}

size_t nsPersistentProperties::SizeOfIncludingThis(
    mozilla::MallocSizeOf aMallocSizeOf) {
  // The memory used by mTable is accounted for in mArena.
  size_t n = 0;
  n += mArena.SizeOfExcludingThis(aMallocSizeOf);
  n += mTable.ShallowSizeOfExcludingThis(aMallocSizeOf);
  return aMallocSizeOf(this) + n;
}

NS_IMPL_ISUPPORTS(nsPersistentProperties, nsIPersistentProperties,
                  nsIProperties)

NS_IMETHODIMP
nsPersistentProperties::Load(nsIInputStream* aIn) {
  nsresult rv = NS_NewUnicharInputStream(aIn, getter_AddRefs(mIn));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pp3_load_not_ok(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (rv != NS_OK) {
#endif
    NS_WARNING("Error creating UnicharInputStream");
    return NS_ERROR_FAILURE;
  }

  nsPropertiesParser parser(this);

  uint32_t nProcessed;
  // If this 4096 is changed to some other value, make sure to adjust
  // the bug121341.properties test file accordingly.
#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_xpcom_pp3_load_keep_going(
             static_cast<uint32_t>(
                 rv = mIn->ReadSegments(nsPropertiesParser::SegmentWriter,
                                        &parser, 4096, &nProcessed)),
             nProcessed) != 0u);
#else
  while (NS_SUCCEEDED(rv = mIn->ReadSegments(nsPropertiesParser::SegmentWriter,
                                             &parser, 4096, &nProcessed)) &&
         nProcessed != 0);
#endif
  mIn = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pp3_load_failed(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_FAILED(rv)) {
#endif
    return rv;
  }

  // We may have an unprocessed value at this point
  // if the last line did not have a proper line ending.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pp3_load_tail_val(static_cast<uint32_t>(parser.GetState()),
                                 static_cast<uint32_t>(eParserState_Value)) !=
      0u) {
#else
  if (parser.GetState() == eParserState_Value) {
#endif
    nsAutoString oldValue;
    parser.FinishValueState(oldValue);
  }

  return NS_OK;
}

NS_IMETHODIMP
nsPersistentProperties::SetStringProperty(const nsACString& aKey,
                                          const nsAString& aNewValue,
                                          nsAString& aOldValue) {
  const char* key = ArenaStrdup(aKey, mArena);
  const char16_t* value = ArenaStrdup(aNewValue, mArena);

  auto& entry = mTable.LookupOrInsert(key, nullptr);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pp3_has_entry(entry ? 1u : 0u) != 0u) {
#else
  if (entry) {
#endif
    aOldValue = entry;
    NS_WARNING(nsPrintfCString("the property %s already exists", key).get());
  } else {
    aOldValue.Truncate();
  }
  entry = value;

  return NS_OK;
}

NS_IMETHODIMP
nsPersistentProperties::Save(nsIOutputStream* aOut, const nsACString& aHeader) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsPersistentProperties::GetStringProperty(const nsACString& aKey,
                                          nsAString& aValue) {
  const nsCString& flatKey = PromiseFlatCString(aKey);

  auto entry = mTable.Lookup(flatKey.get());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_pp3_missing_entry(entry ? 1u : 0u) != 0u) {
#else
  if (!entry) {
#endif
    return NS_ERROR_FAILURE;
  }

  aValue = entry.Data();
  return NS_OK;
}

NS_IMETHODIMP
nsPersistentProperties::Enumerate(nsISimpleEnumerator** aResult) {
  nsCOMArray<nsIPropertyElement> props;

  // We know the necessary size; we can avoid growing it while adding elements
  props.SetCapacity(mTable.Count());

  // Step through hash entries populating a transient array
  for (auto& entry : mTable) {
    RefPtr element = mozilla::MakeRefPtr<nsPropertyElement>(
        nsDependentCString(entry.GetKey()), nsDependentString(entry.GetData()));

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_pp3_append_failed(props.AppendObject(element) ? 1u : 0u) !=
        0u) {
#else
    if (!props.AppendObject(element)) {
#endif
      return NS_ERROR_OUT_OF_MEMORY;
    }
  }

  return NS_NewArrayEnumerator(aResult, props, NS_GET_IID(nsIPropertyElement));
}

////////////////////////////////////////////////////////////////////////////////
// XXX Some day we'll unify the nsIPersistentProperties interface with
// nsIProperties, but until now...

NS_IMETHODIMP
nsPersistentProperties::Get(const char* aProp, const nsIID& aUUID,
                            void** aResult) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsPersistentProperties::Set(const char* aProp, nsISupports* value) {
  return NS_ERROR_NOT_IMPLEMENTED;
}
NS_IMETHODIMP
nsPersistentProperties::Undefine(const char* aProp) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
nsPersistentProperties::Has(const char* aProp, bool* aResult) {
  *aResult = mTable.Contains(aProp);
  return NS_OK;
}

NS_IMETHODIMP
nsPersistentProperties::GetKeys(nsTArray<nsCString>& aKeys) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

////////////////////////////////////////////////////////////////////////////////
// PropertyElement
////////////////////////////////////////////////////////////////////////////////

nsresult nsPropertyElement::Create(REFNSIID aIID, void** aResult) {
  RefPtr propElem = mozilla::MakeRefPtr<nsPropertyElement>();
  return propElem->QueryInterface(aIID, aResult);
}

NS_IMPL_ISUPPORTS(nsPropertyElement, nsIPropertyElement)

NS_IMETHODIMP
nsPropertyElement::GetKey(nsACString& aReturnKey) {
  aReturnKey = mKey;
  return NS_OK;
}

NS_IMETHODIMP
nsPropertyElement::GetValue(nsAString& aReturnValue) {
  aReturnValue = mValue;
  return NS_OK;
}

NS_IMETHODIMP
nsPropertyElement::SetKey(const nsACString& aKey) {
  mKey = aKey;
  return NS_OK;
}

NS_IMETHODIMP
nsPropertyElement::SetValue(const nsAString& aValue) {
  mValue = aValue;
  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////
