/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/extensions/StreamFilterEvents.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace extensions {

NS_IMPL_CYCLE_COLLECTION_CLASS(StreamFilterDataEvent)

NS_IMPL_ADDREF_INHERITED(StreamFilterDataEvent, Event)
NS_IMPL_RELEASE_INHERITED(StreamFilterDataEvent, Event)

NS_IMPL_CYCLE_COLLECTION_TRAVERSE_BEGIN_INHERITED(StreamFilterDataEvent, Event)
NS_IMPL_CYCLE_COLLECTION_TRAVERSE_END

NS_IMPL_CYCLE_COLLECTION_TRACE_BEGIN_INHERITED(StreamFilterDataEvent, Event)
  NS_IMPL_CYCLE_COLLECTION_TRACE_JS_MEMBER_CALLBACK(mData)
NS_IMPL_CYCLE_COLLECTION_TRACE_END

NS_IMPL_CYCLE_COLLECTION_UNLINK_BEGIN_INHERITED(StreamFilterDataEvent, Event)
  tmp->mData = nullptr;
NS_IMPL_CYCLE_COLLECTION_UNLINK_END

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(StreamFilterDataEvent)
NS_INTERFACE_MAP_END_INHERITING(Event)

/* static */
already_AddRefed<StreamFilterDataEvent> StreamFilterDataEvent::Constructor(
    dom::EventTarget* aEventTarget, const nsAString& aType,
    const dom::StreamFilterDataEventInit& aParam) {
  RefPtr<StreamFilterDataEvent> event = new StreamFilterDataEvent(aEventTarget);

  bool trusted = event->Init(aEventTarget);
#ifdef MOZ_FIREBLOOD_GECKO
  event->InitEvent(
      aType, fb_media_sfe_is_bubbles(aParam.mBubbles ? 1 : 0) != 0,
      fb_media_sfe_is_cancelable(aParam.mCancelable ? 1 : 0) != 0);
  event->SetTrusted(fb_media_sfe_is_trusted(trusted ? 1 : 0) != 0);
  event->SetComposed(fb_media_sfe_is_composed(aParam.mComposed ? 1 : 0) != 0);
#else
  event->InitEvent(aType, aParam.mBubbles, aParam.mCancelable);
  event->SetTrusted(trusted);
  event->SetComposed(aParam.mComposed);
#endif

  event->SetData(aParam.mData);

  return event.forget();
}

JSObject* StreamFilterDataEvent::WrapObjectInternal(
    JSContext* aCx, JS::Handle<JSObject*> aGivenProto) {
  return dom::StreamFilterDataEvent_Binding::Wrap(aCx, this, aGivenProto);
}

}  // namespace extensions
}  // namespace mozilla
