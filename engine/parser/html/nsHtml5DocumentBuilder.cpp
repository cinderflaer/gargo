/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5DocumentBuilder.h"

#include "mozilla/dom/ScriptLoader.h"
#include "mozilla/dom/LinkStyle.h"
#include "nsNameSpaceManager.h"
#include "nsNetUtil.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using mozilla::dom::LinkStyle;

NS_IMPL_CYCLE_COLLECTION_INHERITED(nsHtml5DocumentBuilder, nsContentSink,
                                   mOwnedElements)

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(nsHtml5DocumentBuilder)
NS_INTERFACE_MAP_END_INHERITING(nsContentSink)

NS_IMPL_ADDREF_INHERITED(nsHtml5DocumentBuilder, nsContentSink)
NS_IMPL_RELEASE_INHERITED(nsHtml5DocumentBuilder, nsContentSink)

nsHtml5DocumentBuilder::nsHtml5DocumentBuilder(bool aRunsToCompletion)
    : mBroken(NS_OK), mFlushState(eHtml5FlushState::eNotFlushing) {
  mRunsToCompletion = aRunsToCompletion;
}

nsresult nsHtml5DocumentBuilder::Init(mozilla::dom::Document* aDoc,
                                      nsIURI* aURI, nsISupports* aContainer,
                                      nsIChannel* aChannel) {
  return nsContentSink::Init(aDoc, aURI, aContainer, aChannel);
}

nsHtml5DocumentBuilder::~nsHtml5DocumentBuilder() = default;

nsresult nsHtml5DocumentBuilder::MarkAsBroken(nsresult aReason) {
  mBroken = aReason;
  return aReason;
}

void nsHtml5DocumentBuilder::UpdateStyleSheet(nsIContent* aElement) {
  auto* linkStyle = LinkStyle::FromNode(*aElement);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hdb_has_link_style(linkStyle ? 1u : 0u) == 0u) {
#else
  if (!linkStyle) {
#endif
    MOZ_ASSERT(nsNameSpaceManager::GetInstance()->mSVGDisabled,
               "Node didn't QI to style, but SVG wasn't disabled.");
    return;
  }

  auto updateOrError = linkStyle->EnableUpdatesAndUpdateStyleSheet(
      mRunsToCompletion ? nullptr : this);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hdb_should_block_sheet(
          updateOrError.isOk() ? 1u : 0u,
          (updateOrError.isOk() && updateOrError.unwrap().ShouldBlock()) ? 1u : 0u,
          mRunsToCompletion ? 1u : 0u) != 0u) {
    mPendingSheetCount = fb_xpcom_hdb_inc_pending(mPendingSheetCount);
    if (fb_xpcom_hdb_has_script_loader(mScriptLoader ? 1u : 0u) != 0u) {
      mScriptLoader->AddParserBlockingScriptExecutionBlocker();
    }
  }
#else
  if (updateOrError.isOk() && updateOrError.unwrap().ShouldBlock() &&
      !mRunsToCompletion) {
    ++mPendingSheetCount;
    if (mScriptLoader) {
      mScriptLoader->AddParserBlockingScriptExecutionBlocker();
    }
  }
#endif
}

void nsHtml5DocumentBuilder::SetDocumentMode(nsHtml5DocumentMode m) {
  nsCompatibility mode = eCompatibility_NavQuirks;
  const char* errMsgId = nullptr;

  switch (m) {
    case STANDARDS_MODE:
      mode = eCompatibility_FullStandards;
      break;
    case ALMOST_STANDARDS_MODE:
      mode = eCompatibility_AlmostStandards;
      errMsgId = "html-parser-error-almost-standards-doctype-verbose";
      break;
    case QUIRKS_MODE:
      mode = eCompatibility_NavQuirks;
      errMsgId = "html-parser-error-quirky-doctype-verbose";
      break;
  }
  mDocument->SetCompatibilityMode(mode);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_hdb_should_warn_mode(errMsgId ? 1u : 0u,
                                    mDocument->IsLoadedAsData() ? 1u : 0u) != 0u) {
    nsCOMPtr<nsIURI> docURI = mDocument->GetDocumentURI();
    nsCOMPtr<nsIPrincipal> principal = mDocument->GetPrincipal();
    if (fb_xpcom_hdb_skip_null_principal(
            principal->GetIsNullPrincipal() ? 1u : 0u,
            docURI->SchemeIs("data") ? 1u : 0u,
            mozilla::net::SchemeIsHttpOrHttps(docURI) ? 1u : 0u) != 0u) {
#else
  if (errMsgId && !mDocument->IsLoadedAsData()) {
    nsCOMPtr<nsIURI> docURI = mDocument->GetDocumentURI();
    nsCOMPtr<nsIPrincipal> principal = mDocument->GetPrincipal();
    if (principal->GetIsNullPrincipal() && !docURI->SchemeIs("data") &&
        !mozilla::net::SchemeIsHttpOrHttps(docURI)) {
#endif
      // Don't normally warn for null principals. It may well be internal
      // documents for which the warning is not applicable.
      return;
    }

    nsContentUtils::ReportToConsole(
        nsIScriptError::warningFlag, "HTML_PARSER__DOCTYPE"_ns, mDocument,
        mozilla::dom::FluentResourceFile::DOM_HTML_PARSER,
        nsDependentCString(errMsgId));
  }
}
