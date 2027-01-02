/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5Speculation.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

nsHtml5Speculation::nsHtml5Speculation(nsHtml5OwningUTF16Buffer* aBuffer,
                                       int32_t aStart, int32_t aStartLineNumber,
                                       int32_t aStartColumnNumber,
                                       nsAHtml5TreeBuilderState* aSnapshot)
    : mBuffer(aBuffer),
      mStart(aStart),
      mStartLineNumber(aStartLineNumber),
      mStartColumnNumber(aStartColumnNumber),
      mSnapshot(aSnapshot) {
  MOZ_COUNT_CTOR(nsHtml5Speculation);
}

nsHtml5Speculation::~nsHtml5Speculation() {
  MOZ_COUNT_DTOR(nsHtml5Speculation);
}

[[nodiscard]] bool nsHtml5Speculation::MoveOpsFrom(
    nsTArray<nsHtml5TreeOperation>& aOpQueue) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_sp5_move_ok(
             mOpQueue.AppendElements(std::move(aOpQueue), mozilla::fallible_t())
                 ? 1u
                 : 0u) != 0u;
#else
  return !!mOpQueue.AppendElements(std::move(aOpQueue), mozilla::fallible_t());
#endif
}

[[nodiscard]] bool nsHtml5Speculation::FlushToSink(nsAHtml5TreeOpSink* aSink) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_sp5_flush_ok(aSink->MoveOpsFrom(mOpQueue) ? 1u : 0u) != 0u;
#else
  return aSink->MoveOpsFrom(mOpQueue);
#endif
}
