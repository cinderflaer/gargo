/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "AutoSelectionRestorer.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla {

AutoSelectionRestorer::AutoSelectionRestorer(EditorBase* aEditor) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_widget_editor_selrest_should_save(
          aEditor ? 1u : 0u,
          (aEditor && aEditor->ArePreservingSelection()) ? 1u : 0u)) {
    return;
  }
#else
  if (!aEditor) {
    return;
  }
  if (aEditor->ArePreservingSelection()) {
    // We already have initialized mParentData::mSavedSelection, so this must
    // be nested call.
    return;
  }
#endif
  MOZ_ASSERT(aEditor->IsEditActionDataAvailable());
  mEditor = aEditor;
  mEditor->PreserveSelectionAcrossActions();
}

AutoSelectionRestorer::~AutoSelectionRestorer() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_widget_editor_selrest_should_restore(
          mEditor ? 1u : 0u,
          (mEditor && mEditor->ArePreservingSelection()) ? 1u : 0u)) {
    return;
  }
#else
  if (!mEditor || !mEditor->ArePreservingSelection()) {
    return;
  }
#endif
  DebugOnly<nsresult> rvIgnored = mEditor->RestorePreservedSelection();
  NS_WARNING_ASSERTION(
      NS_SUCCEEDED(rvIgnored),
      "EditorBase::RestorePreservedSelection() failed, but ignored");
}

void AutoSelectionRestorer::Abort() {
  if (mEditor) {
    mEditor->StopPreservingSelection();
  }
}

}  // namespace mozilla
