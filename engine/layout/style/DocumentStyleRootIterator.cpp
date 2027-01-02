/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "DocumentStyleRootIterator.h"

#include "mozilla/dom/Document.h"
#include "mozilla/dom/Element.h"
#include "nsContentUtils.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

DocumentStyleRootIterator::DocumentStyleRootIterator(nsINode* aStyleRoot)
    : mPosition(0) {
  MOZ_COUNT_CTOR(DocumentStyleRootIterator);
  MOZ_ASSERT(aStyleRoot);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_dsri_is_element(aStyleRoot->IsElement() ? 1 : 0)) {
    mStyleRoots.AppendElement(aStyleRoot->AsElement());
    return;
  }

  dom::Document* doc = aStyleRoot->OwnerDoc();
  MOZ_ASSERT(doc == aStyleRoot);
  dom::Element* root = doc->GetRootElement();
  if (fb_gfx_dsri_has_root_elem(root ? 1 : 0)) {
    mStyleRoots.AppendElement(root);
  }
  nsContentUtils::AppendDocumentLevelNativeAnonymousContentTo(doc, mStyleRoots);
}

dom::Element* DocumentStyleRootIterator::GetNextStyleRoot() {
  for (;;) {
    if (fb_gfx_dsri_past_end(static_cast<uint64_t>(mPosition),
                             static_cast<uint64_t>(mStyleRoots.Length()))) {
      return nullptr;
    }

    nsIContent* next = mStyleRoots[mPosition];
    ++mPosition;

    if (fb_gfx_dsri_is_element(next->IsElement() ? 1 : 0)) {
      return next->AsElement();
    }
  }
#else
  if (aStyleRoot->IsElement()) {
    mStyleRoots.AppendElement(aStyleRoot->AsElement());
    return;
  }

  dom::Document* doc = aStyleRoot->OwnerDoc();
  MOZ_ASSERT(doc == aStyleRoot);
  if (dom::Element* root = doc->GetRootElement()) {
    mStyleRoots.AppendElement(root);
  }
  nsContentUtils::AppendDocumentLevelNativeAnonymousContentTo(doc, mStyleRoots);
}

dom::Element* DocumentStyleRootIterator::GetNextStyleRoot() {
  for (;;) {
    if (mPosition >= mStyleRoots.Length()) {
      return nullptr;
    }

    nsIContent* next = mStyleRoots[mPosition];
    ++mPosition;

    if (next->IsElement()) {
      return next->AsElement();
    }
  }
#endif
}

}  // namespace mozilla
