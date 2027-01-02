/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsPrintObject.h"

#include "mozilla/PresShell.h"
#include "mozilla/dom/BrowsingContext.h"
#include "mozilla/dom/Document.h"
#include "mozilla/dom/Element.h"
#include "nsComponentManagerUtils.h"
#include "nsContentUtils.h"  // for nsAutoScriptBlocker
#include "nsDocShell.h"
#include "nsGkAtoms.h"
#include "nsIBaseWindow.h"
#include "nsIDocumentViewer.h"
#include "nsIInterfaceRequestorUtils.h"
#include "nsPIDOMWindow.h"
#include "nsPresContext.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using mozilla::dom::BrowsingContext;
using mozilla::dom::Document;
using mozilla::dom::Element;
using mozilla::dom::Selection;

//---------------------------------------------------
//-- nsPrintObject Class Impl
//---------------------------------------------------
nsPrintObject::nsPrintObject(nsIDocShell& aDocShell, Document& aDoc,
                             nsPrintObject* aParent)
    : mDocShell(&aDocShell), mDocument(&aDoc), mParent(aParent) {
  MOZ_COUNT_CTOR(nsPrintObject);
  MOZ_ASSERT(aDoc.IsStaticDocument());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_npo_is_root(aParent ? 1 : 0)) {
#else
  if (!aParent) {
#endif
    // We are a root nsPrintObject.
    // Ensure the document has no presentation.
    DestroyPresentation();
  } else {
    // We are a nested nsPrintObject.
    nsCOMPtr<nsPIDOMWindowOuter> window = aDoc.GetWindow();
    mContent = window->GetFrameElementInternal();
  }
}

nsPrintObject::~nsPrintObject() {
  MOZ_COUNT_DTOR(nsPrintObject);

  DestroyPresentation();
  mDocShell = nullptr;
  mTreeOwner = nullptr;  // mTreeOwner must be released after mDocShell;
}

//------------------------------------------------------------------
// Resets PO by destroying the presentation
void nsPrintObject::DestroyPresentation() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_npo_has_document(mDocument ? 1 : 0)) {
    RefPtr<PresShell> ps = mDocument->GetPresShell();
    if (fb_gfx_npo_has_presshell(ps ? 1 : 0)) {
      MOZ_DIAGNOSTIC_ASSERT(!mPresShell || ps == mPresShell);
      mPresShell = nullptr;
      nsAutoScriptBlocker scriptBlocker;
      ps->EndObservingDocument();
      ps->Destroy();
    }
  }
#else
  if (mDocument) {
    if (RefPtr<PresShell> ps = mDocument->GetPresShell()) {
      MOZ_DIAGNOSTIC_ASSERT(!mPresShell || ps == mPresShell);
      mPresShell = nullptr;
      nsAutoScriptBlocker scriptBlocker;
      ps->EndObservingDocument();
      ps->Destroy();
    }
  }
#endif
  mPresShell = nullptr;
  mPresContext = nullptr;
}

void nsPrintObject::EnablePrinting(bool aEnable) {
#ifdef MOZ_FIREBLOOD_GECKO
  mPrintingIsEnabled = fb_gfx_npo_enable_flag(aEnable ? 1 : 0) != 0;
#else
  mPrintingIsEnabled = aEnable;
#endif

  for (const UniquePtr<nsPrintObject>& kid : mKids) {
    kid->EnablePrinting(aEnable);
  }
}

bool nsPrintObject::HasSelection() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_npo_has_selection(
             mDocument ? 1 : 0,
             (mDocument && mDocument->GetProperty(nsGkAtoms::printselectionranges))
                 ? 1
                 : 0) != 0;
#else
  return mDocument && mDocument->GetProperty(nsGkAtoms::printselectionranges);
#endif
}

void nsPrintObject::EnablePrintingSelectionOnly() {
  mPrintingIsEnabled = HasSelection();

  for (const UniquePtr<nsPrintObject>& kid : mKids) {
    kid->EnablePrintingSelectionOnly();
  }
}
