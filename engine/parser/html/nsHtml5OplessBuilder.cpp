/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5OplessBuilder.h"

#include "mozilla/css/Loader.h"
#include "mozilla/dom/ScriptLoader.h"
#include "nsIDocShell.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#ifdef MOZ_FIREBLOOD_GECKO
nsHtml5OplessBuilder::nsHtml5OplessBuilder()
    : nsHtml5DocumentBuilder(fb_xpcom_opb_runs_to_comp() != 0u) {}
#else
nsHtml5OplessBuilder::nsHtml5OplessBuilder() : nsHtml5DocumentBuilder(true) {}
#endif

nsHtml5OplessBuilder::~nsHtml5OplessBuilder() = default;

void nsHtml5OplessBuilder::Start() {
  BeginFlush();
  BeginDocUpdate();
}

void nsHtml5OplessBuilder::Finish() {
  EndDocUpdate();
  EndFlush();
  DropParserAndPerfHint();
  mScriptLoader = nullptr;
  mDocument = nullptr;
  mNodeInfoManager = nullptr;
  mDocumentURI = nullptr;
  mDocShell = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_opb_can_recycle(static_cast<uint64_t>(mOwnedElements.Length()),
                               static_cast<uint64_t>(kRecyclableLength)) != 0u) {
    mOwnedElements.ClearAndRetainStorage();
  } else if (fb_xpcom_opb_should_clear(
                 static_cast<uint64_t>(mOwnedElements.Length()),
                 static_cast<uint64_t>(kRecyclableLength)) != 0u) {
    mOwnedElements.Clear();
  }
#else
  if (mOwnedElements.Length() <= kRecyclableLength) {
    mOwnedElements.ClearAndRetainStorage();
  } else {
    mOwnedElements.Clear();
  }
#endif
}

void nsHtml5OplessBuilder::SetParser(nsParserBase* aParser) {
  mParser = aParser;
}
