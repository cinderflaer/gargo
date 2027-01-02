/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ClipboardContentAnalysisChild.h"

#include "MainThreadUtils.h"
#include "mozilla/dom/ContentChild.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla {

StaticRefPtr<ClipboardContentAnalysisChild>
    ClipboardContentAnalysisChild::sSingleton;

/* static */ ClipboardContentAnalysisChild*
ClipboardContentAnalysisChild::GetOrCreate() {
  AssertIsOnMainThread();
  MOZ_ASSERT(XRE_IsContentProcess());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_clipca_need_create(sSingleton ? 1u : 0u)) {
#else
  if (!sSingleton) {
#endif
    Endpoint<PClipboardContentAnalysisParent> parentEndpoint;
    Endpoint<PClipboardContentAnalysisChild> childEndpoint;
    MOZ_ALWAYS_SUCCEEDS(PClipboardContentAnalysis::CreateEndpoints(
        &parentEndpoint, &childEndpoint));
    dom::ContentChild::GetSingleton()->SendCreateClipboardContentAnalysis(
        std::move(parentEndpoint));

    sSingleton = new ClipboardContentAnalysisChild();
    childEndpoint.Bind(sSingleton);
  }
  return sSingleton;
}

}  // namespace mozilla
