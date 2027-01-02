/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/* Iterator class for frame lists that respect CSS "order" during layout */

#include "CSSOrderAwareFrameIterator.h"

#include "nsIFrameInlines.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

static bool CanUse(const nsIFrame* aFrame) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_coafi_can_use(
             aFrame->IsFlexOrGridContainer() ? 1 : 0,
             (aFrame->GetContent() && aFrame->GetContent()->IsAnyOfXULElements(
                                          nsGkAtoms::treecols,
                                          nsGkAtoms::treecol))
                 ? 1
                 : 0) != 0;
#else
  return aFrame->IsFlexOrGridContainer() ||
         (aFrame->GetContent() && aFrame->GetContent()->IsAnyOfXULElements(
                                      nsGkAtoms::treecols, nsGkAtoms::treecol));
#endif
}

namespace mozilla {

template <>
bool CSSOrderAwareFrameIterator::CanUse(const nsIFrame* aFrame) {
  return ::CanUse(aFrame);
}

template <>
bool ReverseCSSOrderAwareFrameIterator::CanUse(const nsIFrame* aFrame) {
  return ::CanUse(aFrame);
}

template <>
int CSSOrderAwareFrameIterator::CSSOrderComparator(nsIFrame* const& a,
                                                   nsIFrame* const& b) {
  const auto o1 = a->StylePosition()->mOrder;
  const auto o2 = b->StylePosition()->mOrder;
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_coafi_cmp_i32(o1, o2, 0);
#else
  return (o1 > o2) - (o1 < o2);
#endif
}

template <>
int CSSOrderAwareFrameIterator::CSSBoxOrdinalGroupComparator(
    nsIFrame* const& a, nsIFrame* const& b) {
  const auto o1 = a->StyleXUL()->mBoxOrdinal;
  const auto o2 = b->StyleXUL()->mBoxOrdinal;
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_coafi_cmp_u32(o1, o2, 0);
#else
  return (o1 > o2) - (o1 < o2);
#endif
}

template <>
bool CSSOrderAwareFrameIterator::IsForward() const {
  return true;
}

template <>
nsFrameList::iterator CSSOrderAwareFrameIterator::begin(
    const nsFrameList& aList) {
  return aList.begin();
}

template <>
nsFrameList::iterator CSSOrderAwareFrameIterator::end(
    const nsFrameList& aList) {
  return aList.end();
}

template <>
int ReverseCSSOrderAwareFrameIterator::CSSOrderComparator(nsIFrame* const& a,
                                                          nsIFrame* const& b) {
  const auto o1 = a->StylePosition()->mOrder;
  const auto o2 = b->StylePosition()->mOrder;
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_coafi_cmp_i32(o1, o2, 1);
#else
  return (o2 > o1) - (o2 < o1);
#endif
}

template <>
int ReverseCSSOrderAwareFrameIterator::CSSBoxOrdinalGroupComparator(
    nsIFrame* const& a, nsIFrame* const& b) {
  const auto o1 = a->StyleXUL()->mBoxOrdinal;
  const auto o2 = b->StyleXUL()->mBoxOrdinal;
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_coafi_cmp_u32(o1, o2, 1);
#else
  return (o2 > o1) - (o2 < o1);
#endif
}

template <>
bool ReverseCSSOrderAwareFrameIterator::IsForward() const {
  return false;
}

template <>
nsFrameList::reverse_iterator ReverseCSSOrderAwareFrameIterator::begin(
    const nsFrameList& aList) {
  return aList.rbegin();
}

template <>
nsFrameList::reverse_iterator ReverseCSSOrderAwareFrameIterator::end(
    const nsFrameList& aList) {
  return aList.rend();
}

}  // namespace mozilla
