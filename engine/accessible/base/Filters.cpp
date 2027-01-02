/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "Filters.h"

#include "LocalAccessible-inl.h"
#include "States.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla::a11y;
using namespace mozilla::a11y::filters;

uint32_t filters::GetSelected(LocalAccessible* aAccessible) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_widget_a11y_filter_selected(aAccessible->State(), states::SELECTED,
                                        eMatch | eSkipSubtree, eSkip);
#else
  if (aAccessible->State() & states::SELECTED) return eMatch | eSkipSubtree;

  return eSkip;
#endif
}

uint32_t filters::GetSelectable(LocalAccessible* aAccessible) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_widget_a11y_filter_selectable(aAccessible->InteractiveState(),
                                          states::SELECTABLE,
                                          eMatch | eSkipSubtree, eSkip);
#else
  if (aAccessible->InteractiveState() & states::SELECTABLE) {
    return eMatch | eSkipSubtree;
  }

  return eSkip;
#endif
}
