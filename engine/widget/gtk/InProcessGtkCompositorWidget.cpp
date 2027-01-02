/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "InProcessGtkCompositorWidget.h"

#include "HeadlessCompositorWidget.h"
#include "HeadlessWidget.h"
#include "VsyncDispatcher.h"
#include "mozilla/widget/PlatformWidgetTypes.h"
#include "nsWindow.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla::widget {

/* static */
RefPtr<CompositorWidget> CompositorWidget::CreateLocal(
    const CompositorWidgetInitData& aInitData,
    const layers::CompositorOptions& aOptions, nsIWidget* aWidget) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_inprocgtk_is_headless(
          aInitData.type() ==
                  CompositorWidgetInitData::THeadlessCompositorWidgetInitData
              ? 1u
              : 0u)) {
#else
  if (aInitData.type() ==
      CompositorWidgetInitData::THeadlessCompositorWidgetInitData) {
#endif
    return new HeadlessCompositorWidget(
        aInitData.get_HeadlessCompositorWidgetInitData(), aOptions,
        static_cast<HeadlessWidget*>(aWidget));
  } else {
    return new InProcessGtkCompositorWidget(
        aInitData.get_GtkCompositorWidgetInitData(), aOptions,
        nsWindow::FromWidget(aWidget));
  }
}

InProcessGtkCompositorWidget::InProcessGtkCompositorWidget(
    const GtkCompositorWidgetInitData& aInitData,
    const layers::CompositorOptions& aOptions, nsWindow* aWindow)
    : GtkCompositorWidget(aInitData, aOptions, aWindow) {}

void InProcessGtkCompositorWidget::ObserveVsync(VsyncObserver* aObserver) {
#ifdef MOZ_FIREBLOOD_GECKO
  RefPtr<CompositorVsyncDispatcher> cvd =
      mWidget->GetCompositorVsyncDispatcher();
  if (fb_widget_inprocgtk_has_cvd(cvd ? 1u : 0u)) {
    cvd->SetCompositorVsyncObserver(aObserver);
  }
#else
  if (RefPtr<CompositorVsyncDispatcher> cvd =
          mWidget->GetCompositorVsyncDispatcher()) {
    cvd->SetCompositorVsyncObserver(aObserver);
  }
#endif
}

}  // namespace mozilla::widget
