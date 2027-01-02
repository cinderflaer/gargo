/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5Highlighter.h"
#include "ErrorList.h"
#include "nsDebug.h"
#include "nsHtml5AttributeName.h"
#include "nsHtml5Tokenizer.h"
#include "nsHtml5ViewSourceUtils.h"
#include "nsString.h"
#include "nsThreadUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla;

nsHtml5Highlighter::nsHtml5Highlighter(nsAHtml5TreeOpSink* aOpSink)
    : mState(nsHtml5Tokenizer::DATA),
      mCStart(INT32_MAX),
      mPos(0),
      mLineNumber(1),
      mInlinesOpen(0),
      mInCharacters(false),
      mBuffer(nullptr),
      mOpSink(aOpSink),
      mCurrentRun(nullptr),
      mAmpersand(nullptr),
      mSlash(nullptr),
      mHandles(std::make_unique<nsIContent*[]>(
          NS_HTML5_HIGHLIGHTER_HANDLE_ARRAY_LENGTH)),
      mHandlesUsed(0),
      mSeenBase(false) {
  NS_ASSERTION(NS_IsMainThread(), "Wrong thread!");
}

nsHtml5Highlighter::~nsHtml5Highlighter() {
  NS_ASSERTION(NS_IsMainThread(), "Wrong thread!");
}

void nsHtml5Highlighter::SetOpSink(nsAHtml5TreeOpSink* aOpSink) {
  mOpSink = aOpSink;
}

void nsHtml5Highlighter::Rewind() {
  mState = 0;
  mCStart = INT32_MAX;
  mPos = 0;
  mLineNumber = 1;
  mInlinesOpen = 0;
  mInCharacters = false;
  mBuffer = nullptr;
  mOpQueue.Clear();
  mCurrentRun = nullptr;
  mAmpersand = nullptr;
  mSlash = nullptr;
  mSeenBase = false;

  // Pop until we have two elements on the stack: html and body.
#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_xpcom_hl_needs_rewind(static_cast<uint64_t>(mStack.Length())) != 0u) {
#else
  while (mStack.Length() > 2) {
#endif
    Pop();
  }
}

void nsHtml5Highlighter::Start(const nsAutoString& aTitle) {
  // Doctype
  opAppendDoctypeToDocument operation(nsGkAtoms::html, u""_ns, u""_ns);
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(operation));

  mOpQueue.AppendElement()->Init(mozilla::AsVariant(STANDARDS_MODE));

  // <html> uses NS_NewHTMLSharedElement creator
  nsIContent** root =
      CreateElement(nsGkAtoms::html, nullptr, nullptr, NS_NewHTMLSharedElement);
  opAppendToDocument appendOp(root);
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(appendOp));
  mStack.AppendElement(root);

  // <head> uses NS_NewHTMLSharedElement creator
  Push(nsGkAtoms::head, nullptr, NS_NewHTMLSharedElement);

  Push(nsGkAtoms::meta, nsHtml5ViewSourceUtils::NewMetaViewportAttributes(),
       NS_NewHTMLMetaElement);
  Pop();  // meta

  Push(nsGkAtoms::title, nullptr, NS_NewHTMLTitleElement);
  // XUL will add the "Source of: " prefix.
  uint32_t length = aTitle.Length();
#ifdef MOZ_FIREBLOOD_GECKO
  AppendCharacters(aTitle.BeginReading(), 0,
                   fb_xpcom_hl_clamp_title_len(length));
#else
  if (length > INT32_MAX) {
    length = INT32_MAX;
  }
  AppendCharacters(aTitle.BeginReading(), 0, (int32_t)length);
#endif
  Pop();  // title

  Push(nsGkAtoms::link, nsHtml5ViewSourceUtils::NewLinkAttributes(),
       NS_NewHTMLLinkElement);

  opUpdateStyleSheet updateOp(CurrentNode());
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(updateOp));

  Pop();  // link

  Pop();  // head

  Push(nsGkAtoms::body, nsHtml5ViewSourceUtils::NewBodyAttributes(),
       NS_NewHTMLBodyElement);

  // Don't call StartBodyContents here in order to be able to put it in a
  // speculation.
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(opStartLayout()));
}

void nsHtml5Highlighter::UpdateCharsetSource(nsCharsetSource aCharsetSource) {
  opUpdateCharsetSource operation(aCharsetSource);
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(operation));
}

int32_t nsHtml5Highlighter::Transition(int32_t aState, bool aReconsume,
                                       int32_t aPos) {
  mPos = aPos;
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_xpcom_hl4_state_identity(mState) == mState);
#endif
  switch (mState) {
    case nsHtml5Tokenizer::SCRIPT_DATA:
    case nsHtml5Tokenizer::RAWTEXT:
    case nsHtml5Tokenizer::RCDATA:
    case nsHtml5Tokenizer::DATA:
      // We can transition on < and on &. Either way, we don't yet know the
      // role of the token, so open a span without class.
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_hl4_is_char_ref(
              aState, nsHtml5Tokenizer::CONSUME_CHARACTER_REFERENCE) != 0u) {
#else
      if (aState == nsHtml5Tokenizer::CONSUME_CHARACTER_REFERENCE) {
#endif
        StartSpan();
        // Start another span for highlighting the ampersand
        StartSpan();
        mAmpersand = CurrentNode();
      } else {
        EndCharactersAndStartMarkupRun();
      }
      break;
    case nsHtml5Tokenizer::TAG_OPEN:
      switch (aState) {
        case nsHtml5Tokenizer::TAG_NAME:
#ifdef MOZ_FIREBLOOD_GECKO
          MOZ_ASSERT(
              fb_xpcom_hl4_is_tag_name(aState, nsHtml5Tokenizer::TAG_NAME) !=
              0u);
#endif
          StartSpan(u"start-tag");
          break;
        case nsHtml5Tokenizer::DATA:
#ifdef MOZ_FIREBLOOD_GECKO
          MOZ_ASSERT(fb_xpcom_hl4_is_data_state(aState, nsHtml5Tokenizer::DATA) !=
                     0u);
#endif
          FinishTag();  // DATA
          break;
        case nsHtml5Tokenizer::PROCESSING_INSTRUCTION:
#ifdef MOZ_FIREBLOOD_GECKO
          MOZ_ASSERT(fb_xpcom_hl4_is_pi_state(
                         aState, nsHtml5Tokenizer::PROCESSING_INSTRUCTION) !=
                     0u);
#endif
          AddClass(u"pi");
          break;
      }
      break;
    case nsHtml5Tokenizer::TAG_NAME:
      switch (aState) {
        case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME:
#ifdef MOZ_FIREBLOOD_GECKO
          MOZ_ASSERT(fb_xpcom_hl4_is_before_attr(
                         aState, nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME) !=
                     0u);
#endif
          EndSpanOrA();  // nsHtml5Tokenizer::TAG_NAME
          break;
        case nsHtml5Tokenizer::SELF_CLOSING_START_TAG:
#ifdef MOZ_FIREBLOOD_GECKO
          MOZ_ASSERT(fb_xpcom_hl4_is_self_closing(
                         aState, nsHtml5Tokenizer::SELF_CLOSING_START_TAG) !=
                     0u);
#endif
          EndSpanOrA();  // nsHtml5Tokenizer::TAG_NAME
          StartSpan();   // for highlighting the slash
          mSlash = CurrentNode();
          break;
        default:
          FinishTag();
          break;
      }
      break;
    case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME:
      switch (aState) {
        case nsHtml5Tokenizer::ATTRIBUTE_NAME:
#ifdef MOZ_FIREBLOOD_GECKO
          MOZ_ASSERT(fb_xpcom_hl4_is_attr_name(
                         aState, nsHtml5Tokenizer::ATTRIBUTE_NAME) != 0u);
#endif
          StartSpan(u"attribute-name");
          break;
        case nsHtml5Tokenizer::SELF_CLOSING_START_TAG:
          StartSpan();  // for highlighting the slash
          mSlash = CurrentNode();
          break;
        default:
          FinishTag();
          break;
      }
      break;
    case nsHtml5Tokenizer::ATTRIBUTE_NAME:
      switch (aState) {
        case nsHtml5Tokenizer::AFTER_ATTRIBUTE_NAME:
        case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_VALUE:
          EndSpanOrA();  // nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME
          break;
        case nsHtml5Tokenizer::SELF_CLOSING_START_TAG:
          EndSpanOrA();  // nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME
          StartSpan();   // for highlighting the slash
          mSlash = CurrentNode();
          break;
        default:
          FinishTag();
          break;
      }
      break;
    case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_VALUE:
      switch (aState) {
        case nsHtml5Tokenizer::ATTRIBUTE_VALUE_DOUBLE_QUOTED:
        case nsHtml5Tokenizer::ATTRIBUTE_VALUE_SINGLE_QUOTED:
          FlushCurrent();
          StartA();
          break;
        case nsHtml5Tokenizer::ATTRIBUTE_VALUE_UNQUOTED:
          StartA();
          break;
        default:
          FinishTag();
          break;
      }
      break;
    case nsHtml5Tokenizer::ATTRIBUTE_VALUE_DOUBLE_QUOTED:
    case nsHtml5Tokenizer::ATTRIBUTE_VALUE_SINGLE_QUOTED:
      switch (aState) {
        case nsHtml5Tokenizer::AFTER_ATTRIBUTE_VALUE_QUOTED:
          EndSpanOrA();
          break;
        case nsHtml5Tokenizer::CONSUME_CHARACTER_REFERENCE:
          StartSpan();
          StartSpan();  // for ampersand itself
          mAmpersand = CurrentNode();
          break;
        default:
          MOZ_ASSERT_UNREACHABLE("Impossible transition.");
          break;
      }
      break;
    case nsHtml5Tokenizer::AFTER_ATTRIBUTE_VALUE_QUOTED:
      switch (aState) {
        case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME:
          break;
        case nsHtml5Tokenizer::SELF_CLOSING_START_TAG:
          StartSpan();  // for highlighting the slash
          mSlash = CurrentNode();
          break;
        default:
          FinishTag();
          break;
      }
      break;
    case nsHtml5Tokenizer::SELF_CLOSING_START_TAG:
      EndSpanOrA();  // end the slash highlight
      switch (aState) {
        case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME:
          break;
        default:
          FinishTag();
          break;
      }
      break;
    case nsHtml5Tokenizer::ATTRIBUTE_VALUE_UNQUOTED:
      switch (aState) {
        case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME:
          EndSpanOrA();
          break;
        case nsHtml5Tokenizer::CONSUME_CHARACTER_REFERENCE:
          StartSpan();
          StartSpan();  // for ampersand itself
          mAmpersand = CurrentNode();
          break;
        default:
          FinishTag();
          break;
      }
      break;
    case nsHtml5Tokenizer::AFTER_ATTRIBUTE_NAME:
      switch (aState) {
        case nsHtml5Tokenizer::SELF_CLOSING_START_TAG:
          StartSpan();  // for highlighting the slash
          mSlash = CurrentNode();
          break;
        case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_VALUE:
          break;
        case nsHtml5Tokenizer::ATTRIBUTE_NAME:
          StartSpan(u"attribute-name");
          break;
        default:
          FinishTag();
          break;
      }
      break;
    // most comment states are omitted, because they don't matter to
    // highlighting
    case nsHtml5Tokenizer::COMMENT_START:
    case nsHtml5Tokenizer::BOGUS_COMMENT:
      AddClass(u"comment");
      [[fallthrough]];
    case nsHtml5Tokenizer::COMMENT_END:
    case nsHtml5Tokenizer::COMMENT_END_BANG:
    case nsHtml5Tokenizer::COMMENT_START_DASH:
    case nsHtml5Tokenizer::BOGUS_COMMENT_HYPHEN:
    case nsHtml5Tokenizer::COMMENT_LESSTHAN_BANG_DASH_DASH:
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_hl4_is_comment_data(aState, nsHtml5Tokenizer::DATA) != 0u) {
#else
      if (aState == nsHtml5Tokenizer::DATA) {
#endif
        FinishTag();
      }
      break;
    // most cdata states are omitted, because they don't matter to
    // highlighting
    case nsHtml5Tokenizer::CDATA_RSQB_RSQB:
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_hl4_is_state_eq(aState, nsHtml5Tokenizer::DATA) != 0u) {
#else
      if (aState == nsHtml5Tokenizer::DATA) {
#endif
        AddClass(u"cdata");
        FinishTag();
      }
      break;
    case nsHtml5Tokenizer::CONSUME_CHARACTER_REFERENCE:
      EndSpanOrA();  // the span for the ampersand
      switch (aState) {
        case nsHtml5Tokenizer::CONSUME_NCR:
        case nsHtml5Tokenizer::CHARACTER_REFERENCE_HILO_LOOKUP:
          break;
        default:
          // not actually a character reference
          EndSpanOrA();
          break;
      }
      break;
    case nsHtml5Tokenizer::CHARACTER_REFERENCE_HILO_LOOKUP:
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_hl4_is_tail_state(
              aState, nsHtml5Tokenizer::CHARACTER_REFERENCE_TAIL) != 0u) {
#else
      if (aState == nsHtml5Tokenizer::CHARACTER_REFERENCE_TAIL) {
#endif
        break;
      }
      // not actually a character reference
      EndSpanOrA();
      break;
    case nsHtml5Tokenizer::CHARACTER_REFERENCE_TAIL:
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_hl4_is_not_reconsume(aReconsume ? 1u : 0u) != 0u) {
#else
      if (!aReconsume) {
#endif
        FlushCurrent();
      }
      EndSpanOrA();
      break;
    case nsHtml5Tokenizer::DECIMAL_NRC_LOOP:
    case nsHtml5Tokenizer::HEX_NCR_LOOP:
      switch (aState) {
        case nsHtml5Tokenizer::HANDLE_NCR_VALUE:
#ifdef MOZ_FIREBLOOD_GECKO
          MOZ_ASSERT(fb_xpcom_hl4_is_ncr_val(
                         aState, nsHtml5Tokenizer::HANDLE_NCR_VALUE) != 0u);
#endif
          AddClass(u"entity");
          FlushCurrent();
          break;
        case nsHtml5Tokenizer::HANDLE_NCR_VALUE_RECONSUME:
#ifdef MOZ_FIREBLOOD_GECKO
          MOZ_ASSERT(fb_xpcom_hl4_is_ncr_reconsume(
                         aState, nsHtml5Tokenizer::HANDLE_NCR_VALUE_RECONSUME) !=
                     0u);
#endif
          AddClass(u"entity");
          break;
      }
      EndSpanOrA();
      break;
    case nsHtml5Tokenizer::CLOSE_TAG_OPEN:
      switch (aState) {
        case nsHtml5Tokenizer::DATA:
          FinishTag();
          break;
        case nsHtml5Tokenizer::TAG_NAME:
          StartSpan(u"end-tag");
          break;
      }
      break;
    case nsHtml5Tokenizer::RAWTEXT_RCDATA_LESS_THAN_SIGN:
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_hl4_is_non_data_end(
              aState, nsHtml5Tokenizer::NON_DATA_END_TAG_NAME) != 0u) {
#else
      if (aState == nsHtml5Tokenizer::NON_DATA_END_TAG_NAME) {
#endif
        FlushCurrent();
        StartSpan();  // don't know if it is "end-tag" yet :-(
        break;
      }
      EndSpanOrA();
      StartCharacters();
      break;
    case nsHtml5Tokenizer::NON_DATA_END_TAG_NAME:
      switch (aState) {
        case nsHtml5Tokenizer::BEFORE_ATTRIBUTE_NAME:
          AddClass(u"end-tag");
          EndSpanOrA();
          break;
        case nsHtml5Tokenizer::SELF_CLOSING_START_TAG:
          AddClass(u"end-tag");
          EndSpanOrA();
          StartSpan();  // for highlighting the slash
          mSlash = CurrentNode();
          break;
        case nsHtml5Tokenizer::DATA:  // yes, as a result of emitting the token
          AddClass(u"end-tag");
          FinishTag();
          break;
        default:
          FinishTag();
          break;
      }
      break;
    case nsHtml5Tokenizer::SCRIPT_DATA_LESS_THAN_SIGN:
    case nsHtml5Tokenizer::SCRIPT_DATA_ESCAPED_LESS_THAN_SIGN:
      if (aState == nsHtml5Tokenizer::NON_DATA_END_TAG_NAME) {
        FlushCurrent();
        StartSpan();  // don't know if it is "end-tag" yet :-(
        break;
      }
      FinishTag();
      break;
    case nsHtml5Tokenizer::SCRIPT_DATA_ESCAPED_DASH_DASH:
    case nsHtml5Tokenizer::SCRIPT_DATA_ESCAPED:
    case nsHtml5Tokenizer::SCRIPT_DATA_ESCAPED_DASH:
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_hl4_is_escaped_lt(
              aState, nsHtml5Tokenizer::SCRIPT_DATA_ESCAPED_LESS_THAN_SIGN) !=
          0u) {
#else
      if (aState == nsHtml5Tokenizer::SCRIPT_DATA_ESCAPED_LESS_THAN_SIGN) {
#endif
        EndCharactersAndStartMarkupRun();
      }
      break;
    // Lots of double escape states omitted, because they don't highlight.
    // Likewise, only doctype states that can emit the doctype are of
    // interest. Otherwise, the transition out of bogus comment deals.
    case nsHtml5Tokenizer::BEFORE_DOCTYPE_NAME:
    case nsHtml5Tokenizer::DOCTYPE_NAME:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_NAME:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_PUBLIC_KEYWORD:
    case nsHtml5Tokenizer::BEFORE_DOCTYPE_PUBLIC_IDENTIFIER:
    case nsHtml5Tokenizer::DOCTYPE_PUBLIC_IDENTIFIER_DOUBLE_QUOTED:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_PUBLIC_IDENTIFIER:
    case nsHtml5Tokenizer::BETWEEN_DOCTYPE_PUBLIC_AND_SYSTEM_IDENTIFIERS:
    case nsHtml5Tokenizer::DOCTYPE_SYSTEM_IDENTIFIER_DOUBLE_QUOTED:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_SYSTEM_IDENTIFIER:
    case nsHtml5Tokenizer::BOGUS_DOCTYPE:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_SYSTEM_KEYWORD:
    case nsHtml5Tokenizer::BEFORE_DOCTYPE_SYSTEM_IDENTIFIER:
    case nsHtml5Tokenizer::DOCTYPE_SYSTEM_IDENTIFIER_SINGLE_QUOTED:
    case nsHtml5Tokenizer::DOCTYPE_PUBLIC_IDENTIFIER_SINGLE_QUOTED:
      if (aState == nsHtml5Tokenizer::DATA) {
        AddClass(u"doctype");
        FinishTag();
      }
      break;
    case nsHtml5Tokenizer::PROCESSING_INSTRUCTION_QUESTION_MARK:
      if (aState == nsHtml5Tokenizer::DATA) {
        FinishTag();
      }
      break;
    // most HTML processing instruction states are omitted, because they
    // don't matter to highlighting; downgrades to BOGUS_COMMENT are handled
    // by the comment states above
    case nsHtml5Tokenizer::PROCESSING_INSTRUCTION_DATA:
    case nsHtml5Tokenizer::PROCESSING_INSTRUCTION_QUESTIONABLE:
      if (aState == nsHtml5Tokenizer::DATA) {
        AddClass(u"pi");
        FinishTag();
      }
      break;
    default:
      break;
  }
  mState = aState;
  return aState;
}

[[nodiscard]] bool nsHtml5Highlighter::End() {
  switch (mState) {
    case nsHtml5Tokenizer::COMMENT_END:
    case nsHtml5Tokenizer::COMMENT_END_BANG:
    case nsHtml5Tokenizer::COMMENT_START_DASH:
    case nsHtml5Tokenizer::BOGUS_COMMENT:
    case nsHtml5Tokenizer::BOGUS_COMMENT_HYPHEN:
      AddClass(u"comment");
      break;
    case nsHtml5Tokenizer::CDATA_RSQB_RSQB:
      AddClass(u"cdata");
      break;
    case nsHtml5Tokenizer::PROCESSING_INSTRUCTION_OPEN:
    case nsHtml5Tokenizer::PROCESSING_INSTRUCTION_TARGET:
    case nsHtml5Tokenizer::AFTER_PROCESSING_INSTRUCTION_TARGET:
    case nsHtml5Tokenizer::PROCESSING_INSTRUCTION_DATA:
    case nsHtml5Tokenizer::PROCESSING_INSTRUCTION_QUESTIONABLE:
      AddClass(u"pi");
      break;
    case nsHtml5Tokenizer::DECIMAL_NRC_LOOP:
    case nsHtml5Tokenizer::HEX_NCR_LOOP:
      // XXX need tokenizer help here
      break;
    case nsHtml5Tokenizer::BEFORE_DOCTYPE_NAME:
    case nsHtml5Tokenizer::DOCTYPE_NAME:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_NAME:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_PUBLIC_KEYWORD:
    case nsHtml5Tokenizer::BEFORE_DOCTYPE_PUBLIC_IDENTIFIER:
    case nsHtml5Tokenizer::DOCTYPE_PUBLIC_IDENTIFIER_DOUBLE_QUOTED:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_PUBLIC_IDENTIFIER:
    case nsHtml5Tokenizer::BETWEEN_DOCTYPE_PUBLIC_AND_SYSTEM_IDENTIFIERS:
    case nsHtml5Tokenizer::DOCTYPE_SYSTEM_IDENTIFIER_DOUBLE_QUOTED:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_SYSTEM_IDENTIFIER:
    case nsHtml5Tokenizer::BOGUS_DOCTYPE:
    case nsHtml5Tokenizer::AFTER_DOCTYPE_SYSTEM_KEYWORD:
    case nsHtml5Tokenizer::BEFORE_DOCTYPE_SYSTEM_IDENTIFIER:
    case nsHtml5Tokenizer::DOCTYPE_SYSTEM_IDENTIFIER_SINGLE_QUOTED:
    case nsHtml5Tokenizer::DOCTYPE_PUBLIC_IDENTIFIER_SINGLE_QUOTED:
      AddClass(u"doctype");
      break;
    default:
      break;
  }
  nsHtml5TreeOperation* treeOp = mOpQueue.AppendElement();
#ifdef MOZ_FIREBLOOD_GECKO
  NS_ASSERTION(fb_xpcom_hl3_has_tree_op(treeOp ? 1u : 0u) != 0u,
               "Tree op allocation failed.");
#else
  NS_ASSERTION(treeOp, "Tree op allocation failed.");
#endif
  treeOp->Init(mozilla::AsVariant(opStreamEnded()));
  return FlushOps().isOk();
}

void nsHtml5Highlighter::SetBuffer(nsHtml5UTF16Buffer* aBuffer) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_xpcom_hl3_no_old_buf(mBuffer ? 1u : 0u) != 0u,
             "Old buffer still here!");
#else
  MOZ_ASSERT(!mBuffer, "Old buffer still here!");
#endif
  mBuffer = aBuffer;
  mCStart = aBuffer->getStart();
}

void nsHtml5Highlighter::DropBuffer(int32_t aPos) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_xpcom_hl3_has_buf(mBuffer ? 1u : 0u) != 0u,
             "No buffer to drop!");
  MOZ_ASSERT(fb_xpcom_hl3_is_pos_valid(aPos) != 0u);
#else
  MOZ_ASSERT(mBuffer, "No buffer to drop!");
#endif
  mPos = aPos;
  FlushChars();
  mBuffer = nullptr;
}

void nsHtml5Highlighter::StartSpan() {
  FlushChars();
  Push(nsGkAtoms::span, nullptr, NS_NewHTMLSpanElement);
#ifdef MOZ_FIREBLOOD_GECKO
  mInlinesOpen = fb_xpcom_hl3_inc_inlines(mInlinesOpen);
#else
  ++mInlinesOpen;
#endif
}

void nsHtml5Highlighter::StartSpan(const char16_t* aClass) {
  StartSpan();
  AddClass(aClass);
}

void nsHtml5Highlighter::EndSpanOrA() {
  FlushChars();
  Pop();
#ifdef MOZ_FIREBLOOD_GECKO
  mInlinesOpen = fb_xpcom_hl3_dec_inlines(mInlinesOpen);
#else
  --mInlinesOpen;
#endif
}

void nsHtml5Highlighter::StartBodyContents() {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_xpcom_hl3_is_line_one(mLineNumber) != 0u);
#else
  MOZ_ASSERT(mLineNumber == 1);
#endif
  PushCurrentLineContainer();
  StartCharacters();
}

void nsHtml5Highlighter::StartCharacters() {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_xpcom_hl3_not_in_chars(mInCharacters ? 1u : 0u) != 0u,
             "Already in characters!");
#else
  MOZ_ASSERT(!mInCharacters, "Already in characters!");
#endif
  FlushChars();
  Push(nsGkAtoms::span, nullptr, NS_NewHTMLSpanElement);
  mCurrentRun = CurrentNode();
  mInCharacters = true;
}

void nsHtml5Highlighter::EndCharactersAndStartMarkupRun() {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_xpcom_hl3_in_chars(mInCharacters ? 1u : 0u) != 0u,
             "Not in characters!");
#else
  MOZ_ASSERT(mInCharacters, "Not in characters!");
#endif
  FlushChars();
  Pop();
  mInCharacters = false;
  // Now start markup run
  StartSpan();
  mCurrentRun = CurrentNode();
}

void nsHtml5Highlighter::StartA() {
  FlushChars();
  Push(nsGkAtoms::a, nullptr, NS_NewHTMLAnchorElement);
  AddClass(u"attribute-value");
#ifdef MOZ_FIREBLOOD_GECKO
  mInlinesOpen = fb_xpcom_hl3_inc_inlines(mInlinesOpen);
#else
  ++mInlinesOpen;
#endif
}

void nsHtml5Highlighter::FinishTag() {
#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_xpcom_hl3_more_inlines(mInlinesOpen) != 0u) {
    EndSpanOrA();
  }
  FlushCurrent();  // >
  EndSpanOrA();    // DATA
  NS_ASSERTION(fb_xpcom_hl3_inlines_zero(mInlinesOpen) != 0u,
               "mInlinesOpen got out of sync!");
#else
  while (mInlinesOpen > 1) {
    EndSpanOrA();
  }
  FlushCurrent();  // >
  EndSpanOrA();    // DATA
  NS_ASSERTION(!mInlinesOpen, "mInlinesOpen got out of sync!");
#endif
  StartCharacters();
}

void nsHtml5Highlighter::FlushChars() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hl2_has_pending_chars(mCStart, mPos) != 0u) {
#else
  if (mCStart < mPos) {
#endif
    char16_t* buf = mBuffer->getBuffer();
    int32_t i = mCStart;
    while (i < mPos) {
      char16_t c = buf[i];
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_hl_is_line_break_u16(static_cast<uint16_t>(c)) != 0u) {
        if (fb_xpcom_hl2_is_cr_u16(static_cast<uint16_t>(c)) != 0u) {
          buf[i] = '\n';
        }
        i = fb_xpcom_hl2_next_char_idx(i);
        if (fb_xpcom_hl2_has_pending_chars(mCStart, i) != 0u) {
          int32_t len = fb_xpcom_hl2_char_run_len(i, mCStart);
          AppendCharacters(buf, mCStart, len);
          mCStart = i;
        }
        NewLine();
      } else {
        i = fb_xpcom_hl2_next_char_idx(i);
      }
#else
      switch (c) {
        case '\r':
          // The input this code sees has been normalized so that there are
          // CR breaks and LF breaks but no CRLF breaks. Overwrite CR with LF
          // to show consistent LF line breaks to layout. It is OK to mutate
          // the input data, because there are no reparses in the View Source
          // case, so we won't need the original data in the buffer anymore.
          buf[i] = '\n';
          [[fallthrough]];
        case '\n': {
          ++i;
          if (mCStart < i) {
            int32_t len = i - mCStart;
            AppendCharacters(buf, mCStart, len);
            mCStart = i;
          }
          NewLine();
          break;
        }
        default:
          ++i;
          break;
      }
#endif
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_hl3_has_pending_tail(mCStart, mPos) != 0u) {
      int32_t len = fb_xpcom_hl3_tail_len(mPos, mCStart);
      MOZ_ASSERT(fb_xpcom_hl3_end_class_id(1) == 1u);
      AppendCharacters(buf, mCStart, len);
      mCStart = mPos;
    }
#else
    if (mCStart < mPos) {
      int32_t len = mPos - mCStart;
      AppendCharacters(buf, mCStart, len);
      mCStart = mPos;
    }
#endif
  }
}

void nsHtml5Highlighter::PushCurrentLineContainer() {
  Push(nsGkAtoms::span, nullptr, NS_NewHTMLSpanElement);
  mOpQueue.AppendElement()->Init(
      mozilla::AsVariant(opAddLineNumberId(CurrentNode(), mLineNumber)));
}

// NOTE(emilio): It's important that nothing here ends up calling FlushChars(),
// since we're in the middle of a flush.
void nsHtml5Highlighter::NewLine() {
#ifdef MOZ_FIREBLOOD_GECKO
  mLineNumber = fb_xpcom_hl2_next_line_num(mLineNumber);
#else
  ++mLineNumber;
#endif
  AutoTArray<nsIContent**, 8> handleStack;
  const bool wasInCharacters = mInCharacters;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hl3_in_chars(mInCharacters ? 1u : 0u) != 0u) {
    Pop();
    mInCharacters = false;
  }
  while (fb_xpcom_hl3_has_open_inlines(mInlinesOpen) != 0u) {
    handleStack.AppendElement(CurrentNode());
    Pop();
    mInlinesOpen = fb_xpcom_hl3_dec_inlines(mInlinesOpen);
  }
  Pop();  // Pop the existing container.
  PushCurrentLineContainer();
  for (nsIContent** handle : Reversed(handleStack)) {
    nsIContent** dest = AllocateContentHandle();
    mOpQueue.AppendElement()->Init(mozilla::AsVariant(opShallowCloneInto(
        handle, dest, CurrentNode(), mozilla::dom::FROM_PARSER_NETWORK)));
    mStack.AppendElement(dest);
    mInlinesOpen = fb_xpcom_hl3_inc_inlines(mInlinesOpen);
  }
  if (fb_xpcom_hl3_was_in_chars(wasInCharacters ? 1u : 0u) != 0u) {
#else
  if (mInCharacters) {
    Pop();
    mInCharacters = false;
  }
  while (mInlinesOpen) {
    handleStack.AppendElement(CurrentNode());
    Pop();
    mInlinesOpen--;
  }
  Pop();  // Pop the existing container.
  PushCurrentLineContainer();
  for (nsIContent** handle : Reversed(handleStack)) {
    nsIContent** dest = AllocateContentHandle();
    mOpQueue.AppendElement()->Init(mozilla::AsVariant(opShallowCloneInto(
        handle, dest, CurrentNode(), mozilla::dom::FROM_PARSER_NETWORK)));
    mStack.AppendElement(dest);
    ++mInlinesOpen;
  }
  if (wasInCharacters) {
#endif
    Push(nsGkAtoms::span, nullptr, NS_NewHTMLSpanElement);
    mCurrentRun = CurrentNode();
    mInCharacters = true;
  }
}

void nsHtml5Highlighter::FlushCurrent() {
  mPos++;
  FlushChars();
}

bool nsHtml5Highlighter::ShouldFlushOps() {
  // Arbitrary threshold that doesn't have an exact justification.
  // The general idea is to flush much, much sooner than reaching
  // the maximum size of `nsTArray`.
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_hl_should_flush_ops(static_cast<uint64_t>(mOpQueue.Length())) != 0u;
#else
  return mOpQueue.Length() > 100000;
#endif
}

mozilla::Result<bool, nsresult> nsHtml5Highlighter::FlushOps() {
#ifdef MOZ_FIREBLOOD_GECKO
  bool hasOps = fb_xpcom_hl2_need_flush_ops(mOpQueue.IsEmpty() ? 1u : 0u) != 0u;
#else
  bool hasOps = !mOpQueue.IsEmpty();
#endif
  if (hasOps) {
    if (!mOpSink->MoveOpsFrom(mOpQueue)) {
      return Err(NS_ERROR_OUT_OF_MEMORY);
    }
  }
  return hasOps;
}

void nsHtml5Highlighter::MaybeLinkifyAttributeValue(nsHtml5AttributeName* aName,
                                                    nsHtml5String aValue) {
  if (!(nsHtml5AttributeName::ATTR_HREF == aName ||
        nsHtml5AttributeName::ATTR_SRC == aName ||
        nsHtml5AttributeName::ATTR_ACTION == aName ||
        nsHtml5AttributeName::ATTR_CITE == aName ||
        nsHtml5AttributeName::ATTR_BACKGROUND == aName ||
        nsHtml5AttributeName::ATTR_LONGDESC == aName ||
        nsHtml5AttributeName::ATTR_XLINK_HREF == aName ||
        nsHtml5AttributeName::ATTR_DEFINITIONURL == aName)) {
    return;
  }
  AddViewSourceHref(aValue);
}

void nsHtml5Highlighter::CompletedNamedCharacterReference() {
  AddClass(u"entity");
}

nsIContent** nsHtml5Highlighter::AllocateContentHandle() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hl_handle_buf_full(static_cast<uint32_t>(mHandlesUsed),
                                  NS_HTML5_HIGHLIGHTER_HANDLE_ARRAY_LENGTH) != 0u) {
#else
  if (mHandlesUsed == NS_HTML5_HIGHLIGHTER_HANDLE_ARRAY_LENGTH) {
#endif
    mOldHandles.AppendElement(std::move(mHandles));
    mHandles = std::make_unique<nsIContent*[]>(
        NS_HTML5_HIGHLIGHTER_HANDLE_ARRAY_LENGTH);
    mHandlesUsed = 0;
  }
#ifdef DEBUG
  mHandles[mHandlesUsed] = reinterpret_cast<nsIContent*>(uintptr_t(0xC0DEDBAD));
#endif
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t prevUsed = static_cast<uint32_t>(mHandlesUsed);
  mHandlesUsed = static_cast<decltype(mHandlesUsed)>(
      fb_xpcom_hl2_next_handle_idx(prevUsed));
  return &mHandles[prevUsed];
#else
  return &mHandles[mHandlesUsed++];
#endif
}

nsIContent** nsHtml5Highlighter::CreateElement(
    nsAtom* aName, nsHtml5HtmlAttributes* aAttributes,
    nsIContent** aIntendedParent,
    mozilla::dom::HTMLContentCreatorFunction aCreator) {
  MOZ_ASSERT(aName, "Got null name.");
  nsIContent** content = AllocateContentHandle();
  opCreateHTMLElement opeation(content, aName, aAttributes, aCreator,
                               aIntendedParent,
                               mozilla::dom::FROM_PARSER_NETWORK);
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(opeation));
  return content;
}

nsIContent** nsHtml5Highlighter::CurrentNode() {
  MOZ_ASSERT(!mStack.IsEmpty(), "Must have something on stack.");
  return mStack.LastElement();
}

void nsHtml5Highlighter::Push(
    nsAtom* aName, nsHtml5HtmlAttributes* aAttributes,
    mozilla::dom::HTMLContentCreatorFunction aCreator) {
  MOZ_ASSERT(!mStack.IsEmpty(), "Pushing without root.");
  nsIContent** elt = CreateElement(aName, aAttributes, CurrentNode(),
                                   aCreator);  // Don't inline below!
  opAppend operation(elt, CurrentNode(), mozilla::dom::FROM_PARSER_NETWORK);
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(operation));
  mStack.AppendElement(elt);
}

void nsHtml5Highlighter::Pop() {
  MOZ_ASSERT(mStack.Length() >= 2, "Popping when stack too short.");
  mStack.RemoveLastElement();
}

void nsHtml5Highlighter::AppendCharacters(const char16_t* aBuffer,
                                          int32_t aStart, int32_t aLength) {
  MOZ_ASSERT(aBuffer, "Null buffer");

  char16_t* bufferCopy = new char16_t[aLength];
#ifdef MOZ_FIREBLOOD_GECKO
  memcpy(bufferCopy, aBuffer + aStart,
         static_cast<size_t>(fb_xpcom_hl2_buf_copy_len(aLength)));
#else
  memcpy(bufferCopy, aBuffer + aStart, aLength * sizeof(char16_t));
#endif

  opAppendText operation(CurrentNode(), bufferCopy, aLength);
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddClass(const char16_t* aClass) {
  opAddClass operation(CurrentNode(), (char16_t*)aClass);
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddViewSourceHref(nsHtml5String aValue) {
  char16_t* bufferCopy = new char16_t[aValue.Length() + 1];
  aValue.CopyToBuffer(bufferCopy);
  bufferCopy[aValue.Length()] = 0;

  opAddViewSourceHref operation(CurrentNode(), bufferCopy, aValue.Length());
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddBase(nsHtml5String aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hl2_should_add_base(mSeenBase ? 1u : 0u) == 0u) {
#else
  if (mSeenBase) {
#endif
    return;
  }
  mSeenBase = true;
  char16_t* bufferCopy = new char16_t[aValue.Length() + 1];
  aValue.CopyToBuffer(bufferCopy);
  bufferCopy[aValue.Length()] = 0;

  opAddViewSourceBase operation(bufferCopy, aValue.Length());
  mOpQueue.AppendElement()->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddErrorToCurrentNode(const char* aMsgId) {
  nsHtml5TreeOperation* treeOp = mOpQueue.AppendElement();
  NS_ASSERTION(treeOp, "Tree op allocation failed.");
  opAddErrorType operation(CurrentNode(), (char*)aMsgId);
  treeOp->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddErrorToCurrentRun(const char* aMsgId) {
  MOZ_ASSERT(mCurrentRun, "Adding error to run without one!");
  nsHtml5TreeOperation* treeOp = mOpQueue.AppendElement();
  NS_ASSERTION(treeOp, "Tree op allocation failed.");
  opAddErrorType operation(mCurrentRun, (char*)aMsgId);
  treeOp->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddErrorToCurrentRun(const char* aMsgId,
                                              nsAtom* aName) {
  MOZ_ASSERT(mCurrentRun, "Adding error to run without one!");
  nsHtml5TreeOperation* treeOp = mOpQueue.AppendElement();
  NS_ASSERTION(treeOp, "Tree op allocation failed.");
  opAddErrorType operation(mCurrentRun, (char*)aMsgId, aName);
  treeOp->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddErrorToCurrentRun(const char* aMsgId, nsAtom* aName,
                                              nsAtom* aOther) {
  MOZ_ASSERT(mCurrentRun, "Adding error to run without one!");
  nsHtml5TreeOperation* treeOp = mOpQueue.AppendElement();
  NS_ASSERTION(treeOp, "Tree op allocation failed.");
  opAddErrorType operation(mCurrentRun, (char*)aMsgId, aName, aOther);
  treeOp->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddErrorToCurrentAmpersand(const char* aMsgId) {
  MOZ_ASSERT(mAmpersand, "Adding error to ampersand without one!");
  nsHtml5TreeOperation* treeOp = mOpQueue.AppendElement();
  NS_ASSERTION(treeOp, "Tree op allocation failed.");
  opAddErrorType operation(mAmpersand, (char*)aMsgId);
  treeOp->Init(mozilla::AsVariant(operation));
}

void nsHtml5Highlighter::AddErrorToCurrentSlash(const char* aMsgId) {
  MOZ_ASSERT(mSlash, "Adding error to slash without one!");
  nsHtml5TreeOperation* treeOp = mOpQueue.AppendElement();
  NS_ASSERTION(treeOp, "Tree op allocation failed.");
  opAddErrorType operation(mSlash, (char*)aMsgId);
  treeOp->Init(mozilla::AsVariant(operation));
}
