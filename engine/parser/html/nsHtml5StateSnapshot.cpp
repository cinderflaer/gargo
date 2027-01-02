/*
 * Copyright (c) 2009-2010 Mozilla Foundation
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

/*
 * THIS IS A GENERATED FILE. PLEASE DO NOT EDIT.
 * Please edit StateSnapshot.java instead and regenerate.
 */

#define nsHtml5StateSnapshot_cpp__

#include "nsHtml5AttributeName.h"
#include "nsHtml5ElementName.h"
#include "nsHtml5Tokenizer.h"
#include "nsHtml5TreeBuilder.h"
#include "nsHtml5StackNode.h"
#include "nsHtml5UTF16Buffer.h"
#include "nsHtml5Portability.h"

#include "nsHtml5StateSnapshot.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

nsHtml5StateSnapshot::nsHtml5StateSnapshot(
    jArray<nsHtml5StackNode*, int32_t> stack,
    jArray<nsHtml5StackNode*, int32_t> listOfActiveFormattingElements,
    jArray<int32_t, int32_t> templateModeStack, nsIContentHandle* formPointer,
    nsIContentHandle* headPointer, int32_t mode, int32_t originalMode,
    bool framesetOk, bool needToDropLF, bool quirks)
    : stack(stack),
      listOfActiveFormattingElements(listOfActiveFormattingElements),
      templateModeStack(templateModeStack),
      formPointer(formPointer),
      headPointer(headPointer),
      mode(mode),
      originalMode(originalMode),
      framesetOk(framesetOk),
      needToDropLF(needToDropLF),
      quirks(quirks) {
  MOZ_COUNT_CTOR(nsHtml5StateSnapshot);
}

jArray<nsHtml5StackNode*, int32_t> nsHtml5StateSnapshot::getStack() {
  return stack;
}

jArray<int32_t, int32_t> nsHtml5StateSnapshot::getTemplateModeStack() {
  return templateModeStack;
}

jArray<nsHtml5StackNode*, int32_t>
nsHtml5StateSnapshot::getListOfActiveFormattingElements() {
  return listOfActiveFormattingElements;
}

nsIContentHandle* nsHtml5StateSnapshot::getFormPointer() { return formPointer; }

nsIContentHandle* nsHtml5StateSnapshot::getHeadPointer() { return headPointer; }

int32_t nsHtml5StateSnapshot::getMode() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_ss5_get_mode(mode);
#else
  return mode;
#endif
}

int32_t nsHtml5StateSnapshot::getOriginalMode() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_ss5_get_orig_mode(originalMode);
#else
  return originalMode;
#endif
}

bool nsHtml5StateSnapshot::isFramesetOk() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_ss5_is_frameset_ok(framesetOk ? 1u : 0u) != 0u;
#else
  return framesetOk;
#endif
}

bool nsHtml5StateSnapshot::isNeedToDropLF() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_ss5_need_drop_lf(needToDropLF ? 1u : 0u) != 0u;
#else
  return needToDropLF;
#endif
}

bool nsHtml5StateSnapshot::isQuirks() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_ss5_is_quirks(quirks ? 1u : 0u) != 0u;
#else
  return quirks;
#endif
}

int32_t nsHtml5StateSnapshot::getListOfActiveFormattingElementsLength() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_ss5_len_clamp(listOfActiveFormattingElements.length);
#else
  return listOfActiveFormattingElements.length;
#endif
}

int32_t nsHtml5StateSnapshot::getStackLength() { return stack.length; }

int32_t nsHtml5StateSnapshot::getTemplateModeStackLength() {
  return templateModeStack.length;
}

nsHtml5StateSnapshot::~nsHtml5StateSnapshot() {
  MOZ_COUNT_DTOR(nsHtml5StateSnapshot);
  for (int32_t i = 0; i < stack.length; i++) {
    stack[i]->release(nullptr);
  }
  for (int32_t i = 0; i < listOfActiveFormattingElements.length; i++) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ss5_has_active_elem(listOfActiveFormattingElements[i] ? 1u : 0u) != 0u) {
#else
    if (listOfActiveFormattingElements[i]) {
#endif
      listOfActiveFormattingElements[i]->release(nullptr);
    }
  }
}

void nsHtml5StateSnapshot::initializeStatics() {}

void nsHtml5StateSnapshot::releaseStatics() {}
