/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsEventShell.h"

#include "Logging.h"
#include "mozilla/dom/DOMStringList.h"
#include "nsAccessibilityService.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::a11y;

////////////////////////////////////////////////////////////////////////////////
// nsEventShell
////////////////////////////////////////////////////////////////////////////////

void nsEventShell::FireEvent(AccEvent* aEvent) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_widget_a11y_evshell_should_fire(
          aEvent ? 1 : 0,
          (aEvent && aEvent->mEventRule == AccEvent::eDoNotEmit) ? 1 : 0)) {
    return;
  }
#else
  if (!aEvent || aEvent->mEventRule == AccEvent::eDoNotEmit) return;
#endif

  LocalAccessible* accessible = aEvent->GetAccessible();
  NS_ENSURE_TRUE_VOID(accessible);

#ifdef A11Y_LOG
  if (logging::IsEnabled(logging::eEvents)) {
    logging::MsgBegin("EVENTS", "events fired");
    nsAutoString type;
    GetAccService()->GetStringEventType(aEvent->GetEventType(), type);
    logging::MsgEntry("type: %s", NS_ConvertUTF16toUTF8(type).get());
    if (aEvent->GetEventType() == nsIAccessibleEvent::EVENT_STATE_CHANGE) {
      AccStateChangeEvent* event = downcast_accEvent(aEvent);
      RefPtr<dom::DOMStringList> stringStates =
          GetAccService()->GetStringStates(event->GetState());
      nsAutoString state;
      stringStates->Item(0, state);
      logging::MsgEntry("state: %s = %s", NS_ConvertUTF16toUTF8(state).get(),
                        event->IsStateEnabled() ? "true" : "false");
    }
    logging::AccessibleInfo("target", aEvent->GetAccessible());
    logging::MsgEnd();
  }
#endif

  accessible->HandleAccEvent(aEvent);
  aEvent->mEventRule = AccEvent::eDoNotEmit;
}

void nsEventShell::FireEvent(uint32_t aEventType, LocalAccessible* aAccessible,
                             EIsFromUserInput aIsFromUserInput) {
  NS_ENSURE_TRUE_VOID(aAccessible);

  auto event = MakeRefPtr<AccEvent>(aEventType, aAccessible, aIsFromUserInput);

  FireEvent(event);
}
