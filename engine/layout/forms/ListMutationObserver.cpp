/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ListMutationObserver.h"

#include "mozilla/dom/HTMLInputElement.h"
#include "nsIFrame.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
NS_IMPL_ISUPPORTS(ListMutationObserver, nsIMutationObserver)

ListMutationObserver::~ListMutationObserver() = default;

void ListMutationObserver::Attach(bool aRepaint) {
  nsAutoString id;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_lmo_has_list_attr(
          InputElement().GetAttr(nsGkAtoms::list, id) ? 1 : 0)) {
#else
  if (InputElement().GetAttr(nsGkAtoms::list, id)) {
#endif
    Unlink();
    RefPtr<nsAtom> idAtom = NS_AtomizeMainThread(id);
    ResetToID(InputElement(), idAtom);
    AddObserverIfNeeded();
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_lmo_should_repaint(aRepaint ? 1 : 0)) {
#else
  if (aRepaint) {
#endif
    mOwningElementFrame->InvalidateFrame();
  }
}

void ListMutationObserver::AddObserverIfNeeded() {
  if (auto* list = get()) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_gfx_lmo_is_datalist(1,
                               list->IsHTMLElement(nsGkAtoms::datalist) ? 1 : 0)) {
#else
    if (list->IsHTMLElement(nsGkAtoms::datalist)) {
#endif
      list->AddMutationObserver(this);
    }
  }
}

void ListMutationObserver::RemoveObserverIfNeeded(dom::Element* aList) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_lmo_is_datalist(
          aList ? 1 : 0,
          (aList && aList->IsHTMLElement(nsGkAtoms::datalist)) ? 1 : 0)) {
#else
  if (aList && aList->IsHTMLElement(nsGkAtoms::datalist)) {
#endif
    aList->RemoveMutationObserver(this);
  }
}

void ListMutationObserver::Detach() {
  RemoveObserverIfNeeded();
  Unlink();
}

dom::HTMLInputElement& ListMutationObserver::InputElement() const {
  MOZ_ASSERT(mOwningElementFrame->GetContent()->IsHTMLElement(nsGkAtoms::input),
             "bad cast");
  return *static_cast<dom::HTMLInputElement*>(
      mOwningElementFrame->GetContent());
}

void ListMutationObserver::AttributeChanged(dom::Element* aElement,
                                            int32_t aNameSpaceID,
                                            nsAtom* aAttribute, AttrModType,
                                            const nsAttrValue* aOldValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_lmo_attr_is_value_option(
          aAttribute == nsGkAtoms::value ? 1 : 0,
          aNameSpaceID == kNameSpaceID_None ? 1 : 0,
          (aElement && aElement->IsHTMLElement(nsGkAtoms::option)) ? 1 : 0)) {
#else
  if (aAttribute == nsGkAtoms::value && aNameSpaceID == kNameSpaceID_None &&
      aElement->IsHTMLElement(nsGkAtoms::option)) {
#endif
    mOwningElementFrame->InvalidateFrame();
  }
}

void ListMutationObserver::CharacterDataChanged(
    nsIContent* aContent, const CharacterDataChangeInfo& aInfo) {
  mOwningElementFrame->InvalidateFrame();
}

void ListMutationObserver::ContentAppended(nsIContent* aFirstNewContent,
                                           const ContentAppendInfo&) {
  mOwningElementFrame->InvalidateFrame();
}

void ListMutationObserver::ContentInserted(nsIContent* aChild,
                                           const ContentInsertInfo&) {
  mOwningElementFrame->InvalidateFrame();
}

void ListMutationObserver::ContentWillBeRemoved(nsIContent* aChild,
                                                const ContentRemoveInfo&) {
  mOwningElementFrame->InvalidateFrame();
}

void ListMutationObserver::ElementChanged(dom::Element* aFrom,
                                          dom::Element* aTo) {
  IDTracker::ElementChanged(aFrom, aTo);
  RemoveObserverIfNeeded(aFrom);
  AddObserverIfNeeded();
  mOwningElementFrame->InvalidateFrame();
}

}  // namespace mozilla
