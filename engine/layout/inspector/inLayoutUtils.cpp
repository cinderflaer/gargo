/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "inLayoutUtils.h"

#include "mozilla/EventStateManager.h"
#include "mozilla/dom/Document.h"
#include "mozilla/dom/DocumentInlines.h"
#include "mozilla/dom/Element.h"
#include "nsIContent.h"
#include "nsPIDOMWindow.h"
#include "nsPresContext.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::dom;

///////////////////////////////////////////////////////////////////////////////

EventStateManager* inLayoutUtils::GetEventStateManagerFor(Element& aElement) {
  Document* doc = aElement.OwnerDoc();
  nsPresContext* presContext = doc->GetPresContext();
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_inlu_has_pres_context(presContext ? 1 : 0)) {
#else
  if (!presContext) {
#endif
    return nullptr;
  }

  return presContext->EventStateManager();
}

Document* inLayoutUtils::GetSubDocumentFor(nsINode* aNode) {
  nsCOMPtr<nsIContent> content = do_QueryInterface(aNode);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_inlu_has_content(content ? 1 : 0)) {
    nsCOMPtr<Document> doc = content->GetComposedDoc();
    if (fb_gfx_inlu_has_composed_doc(doc ? 1 : 0)) {
      return doc->GetSubDocumentFor(content);
    }
  }
#else
  if (content) {
    nsCOMPtr<Document> doc = content->GetComposedDoc();
    if (doc) {
      return doc->GetSubDocumentFor(content);
    }
  }
#endif

  return nullptr;
}

nsINode* inLayoutUtils::GetContainerFor(const Document& aDoc) {
  nsPIDOMWindowOuter* pwin = aDoc.GetWindow();
  if (!pwin) {
    return nullptr;
  }

  return pwin->GetFrameElementInternal();
}
