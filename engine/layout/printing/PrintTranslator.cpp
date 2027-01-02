/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "PrintTranslator.h"

#include "InlineTranslator.h"
#include "gfxContext.h"
#include "mozilla/ProfilerMarkers.h"
#include "mozilla/UniquePtr.h"
#include "mozilla/gfx/RecordedEvent.h"
#include "mozilla/gfx/RecordingTypes.h"
#include "nsDeviceContext.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla::gfx;

namespace mozilla {
namespace layout {

PrintTranslator::PrintTranslator(nsDeviceContext* aDeviceContext)
    : mDeviceContext(aDeviceContext) {
  UniquePtr<gfxContext> context =
      mDeviceContext->CreateReferenceRenderingContext();
  mBaseDT = context->GetDrawTarget();
}

bool PrintTranslator::TranslateRecording(PRFileDescStream& aRecording) {
  AUTO_PROFILER_MARKER_TEXT("PrintTranslator", LAYOUT_Printing, {},
                            "PrintTranslator::TranslateRecording"_ns);

  uint32_t magicInt;
  ReadElement(aRecording, magicInt);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ptr_magic_ok(magicInt, mozilla::gfx::kMagicInt)) {
#else
  if (magicInt != mozilla::gfx::kMagicInt) {
#endif
    return false;
  }

  uint16_t majorRevision;
  ReadElement(aRecording, majorRevision);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ptr_major_ok(static_cast<uint32_t>(majorRevision),
                           static_cast<uint32_t>(kMajorRevision))) {
#else
  if (majorRevision != kMajorRevision) {
#endif
    return false;
  }

  uint16_t minorRevision;
  ReadElement(aRecording, minorRevision);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ptr_minor_ok(static_cast<uint32_t>(minorRevision),
                           static_cast<uint32_t>(kMinorRevision))) {
#else
  if (minorRevision > kMinorRevision) {
#endif
    return false;
  }

  uint8_t eventType;
  ReadElement(aRecording, eventType);
#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_gfx_ptr_stream_good(aRecording.good() ? 1 : 0)) {
#else
  while (aRecording.good()) {
#endif
    bool success = RecordedEvent::DoWithEventFromStream(
        aRecording, static_cast<RecordedEvent::EventType>(eventType),
        [&](RecordedEvent* recordedEvent) -> bool {
          // Make sure that the whole event was read from the stream.
          if (!aRecording.good()) {
            return false;
          }

          return recordedEvent->PlayEvent(this);
        });

    if (!success) {
      return false;
    }

    ReadElement(aRecording, eventType);
  }

  return true;
}

already_AddRefed<DrawTarget> PrintTranslator::CreateDrawTarget(
    ReferencePtr aRefPtr, const gfx::IntSize& aSize,
    gfx::SurfaceFormat aFormat) {
  UniquePtr<gfxContext> context = mDeviceContext->CreateRenderingContext();
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_gfx_ptr_has_context(context != nullptr ? 1 : 0)) {
#else
  if (!context) {
#endif
    NS_WARNING("Failed to create rendering context for print.");
    return nullptr;
  }

  RefPtr<DrawTarget> drawTarget = context->GetDrawTarget();
  AddDrawTarget(aRefPtr, drawTarget);
  return drawTarget.forget();
}

}  // namespace layout
}  // namespace mozilla
