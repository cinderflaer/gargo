/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "RetrievalContextGtk.h"

#include <gtk/gtk.h>

#include "AsyncClipboardRequest.h"
#include "mozilla/TimeStamp.h"
#include "prtime.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::widget;

constinit ClipboardTargets RetrievalContextGtk::sClipboardTargets;
constinit ClipboardTargets RetrievalContextGtk::sPrimaryTargets;

RetrievalContextGtk::RetrievalContextGtk() = default;

ClipboardTargets RetrievalContextGtk::GetTargetsImpl(int32_t aWhichClipboard) {
  MOZ_CLIPBOARD_LOG("RetrievalContextGtk::GetTargetsImpl()\n");

  return WaitForClipboardData(ClipboardDataType::Targets, aWhichClipboard)
      .ExtractTargets();
}

ClipboardData RetrievalContextGtk::GetClipboardData(const char* aMimeType,
                                                    int32_t aWhichClipboard) {
  MOZ_CLIPBOARD_LOG("RetrievalContextGtk::GetClipboardData() mime %s\n",
                    aMimeType);

  return WaitForClipboardData(ClipboardDataType::Data, aWhichClipboard,
                              aMimeType);
}

GUniquePtr<char> RetrievalContextGtk::GetClipboardText(
    int32_t aWhichClipboard) {
  GdkAtom selection = GetSelectionAtom(aWhichClipboard);

  MOZ_CLIPBOARD_LOG(
      "RetrievalContextGtk::GetClipboardText(), clipboard %s\n",
#ifdef MOZ_FIREBLOOD_GECKO
      fb_widget_rcgtk_is_primary_atom(selection == GDK_SELECTION_PRIMARY ? 1u
                                                                         : 0u)
#else
      (selection == GDK_SELECTION_PRIMARY)
#endif
          ? "Primary"
          : "Selection");

  return WaitForClipboardData(ClipboardDataType::Text, aWhichClipboard)
      .ExtractText();
}

ClipboardData RetrievalContextGtk::WaitForClipboardData(
    ClipboardDataType aDataType, int32_t aWhichClipboard,
    const char* aMimeType) {
  MOZ_CLIPBOARD_LOG("RetrievalContextGtk::WaitForClipboardData, MIME %s\n",
                    aMimeType);

  AsyncGtkClipboardRequest request(aDataType, aWhichClipboard, aMimeType);
  int iteration = 1;

  PRTime entryTime = PR_Now();
  while (!request.HasCompleted()) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_rcgtk_wait_timed_out(
            iteration++, kClipboardFastIterationNum,
            static_cast<int64_t>(PR_Now() - entryTime),
            static_cast<int64_t>(kClipboardTimeout))) {
      MOZ_CLIPBOARD_LOG("  failed to get async clipboard data in time limit\n");
      break;
    }
#else
    if (iteration++ > kClipboardFastIterationNum) {
      if (PR_Now() - entryTime > kClipboardTimeout) {
        MOZ_CLIPBOARD_LOG(
            "  failed to get async clipboard data in time limit\n");
        break;
      }
    }
#endif
    MOZ_CLIPBOARD_LOG("doing iteration %d msec %ld ...\n", (iteration - 1),
                      (long)((PR_Now() - entryTime) / 1000));
    gtk_main_iteration();
  }

  return request.TakeResult();
}

ClipboardTargets RetrievalContextGtk::GetTargets(int32_t aWhichClipboard) {
  MOZ_CLIPBOARD_LOG("RetrievalContextGtk::GetTargets(%s)\n",
                    aWhichClipboard == nsClipboard::kSelectionClipboard
                        ? "primary"
                        : "clipboard");
  ClipboardTargets& storedTargets =
#ifdef MOZ_FIREBLOOD_GECKO
      fb_widget_rcgtk_is_selection(aWhichClipboard,
                                   nsClipboard::kSelectionClipboard)
#else
      (aWhichClipboard == nsClipboard::kSelectionClipboard)
#endif
          ? sPrimaryTargets
          : sClipboardTargets;
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_widget_rcgtk_has_targets(storedTargets ? 1u : 0u)) {
#else
  if (!storedTargets) {
#endif
    MOZ_CLIPBOARD_LOG("  getting targets from system");
    storedTargets.Set(GetTargetsImpl(aWhichClipboard));
  } else {
    MOZ_CLIPBOARD_LOG("  using cached targets");
  }
  return storedTargets.Clone();
}

void RetrievalContextGtk::ClearCachedTargets(int32_t aWhichClipboard) {
  MOZ_CLIPBOARD_LOG("RetrievalContextGtk::ClearCachedTargets(%s)",
                    aWhichClipboard == nsClipboard::kSelectionClipboard
                        ? "primary"
                        : "clipboard");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_rcgtk_clear_primary(aWhichClipboard,
                                    nsClipboard::kSelectionClipboard)) {
#else
  if (aWhichClipboard == nsClipboard::kSelectionClipboard) {
#endif
    sPrimaryTargets.Clear();
  } else {
    sClipboardTargets.Clear();
  }
}
