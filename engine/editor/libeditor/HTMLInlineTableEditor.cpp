/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "HTMLEditor.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "EditorEventListener.h"
#include "HTMLEditUtils.h"

#include "mozilla/PresShell.h"
#include "mozilla/dom/Element.h"

#include "nsCOMPtr.h"
#include "nsDebug.h"
#include "nsError.h"
#include "nsGenericHTMLElement.h"
#include "nsIContent.h"
#include "nsLiteralString.h"
#include "nsReadableUtils.h"
#include "nsString.h"
#include "nscore.h"

namespace mozilla {

NS_IMETHODIMP HTMLEditor::SetInlineTableEditingEnabled(bool aIsEnabled) {
  EnableInlineTableEditor(aIsEnabled);
  return NS_OK;
}

NS_IMETHODIMP HTMLEditor::GetInlineTableEditingEnabled(bool* aIsEnabled) {
  *aIsEnabled = IsInlineTableEditorEnabled();
  return NS_OK;
}

NS_IMETHODIMP HTMLEditor::GetIsInlineTableEditingActive(bool* aIsActive) {
  MOZ_ASSERT(aIsActive);
  *aIsActive = !!mInlineEditedCell;
  return NS_OK;
}

nsresult HTMLEditor::ShowInlineTableEditingUIInternal(Element& aCellElement) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_not_cell(
          HTMLEditUtils::IsTableCellElement(aCellElement) ? 1 : 0) != 0)) {
#else
  if (NS_WARN_IF(!HTMLEditUtils::IsTableCellElement(aCellElement))) {
#endif
    return NS_OK;
  }

  const RefPtr<Element> editingHost = ComputeEditingHost();
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_bad_host(
          editingHost ? 1 : 0,
          (editingHost && aCellElement.IsInclusiveDescendantOf(editingHost))
              ? 1
              : 0) != 0)) {
#else
  if (NS_WARN_IF(!editingHost) ||
      NS_WARN_IF(!aCellElement.IsInclusiveDescendantOf(editingHost))) {
#endif
    return NS_ERROR_FAILURE;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_has_edited_cell(mInlineEditedCell ? 1 : 0) !=
                 0)) {
#else
  if (NS_WARN_IF(mInlineEditedCell)) {
#endif
    return NS_ERROR_FAILURE;
  }

  mInlineEditedCell = &aCellElement;

  // the resizers and the shadow will be anonymous children of the body
  RefPtr<Element> rootElement = GetRoot();
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_no_root(rootElement ? 1 : 0) != 0)) {
#else
  if (NS_WARN_IF(!rootElement)) {
#endif
    return NS_ERROR_FAILURE;
  }

  do {
    // The buttons of inline table editor will be children of the <body>
    // element.  Creating the anonymous elements may cause calling
    // HideInlineTableEditingUIInternal() via a mutation event listener.
    // So, we should store new button to a local variable, then, check:
    //   - whether creating a button is already set to the member or not
    //   - whether already created buttons are changed to another set
    // If creating the buttons are canceled, we hit the latter check.
    // If buttons for another table are created during this, we hit the latter
    // check too.
    // If buttons are just created again for same element, we hit the former
    // check.

    // <a> won't create a UA shadow, so, CreateAnonymousElement()
    // won't run script actually. (That asserts in these method calls.)
    ManualNACPtr addColumnBeforeButton = CreateAnonymousElement(
        nsGkAtoms::a, *rootElement, u"mozTableAddColumnBefore"_ns, false);
#ifdef MOZ_FIREBLOOD_GECKO
    if (NS_WARN_IF(fb_widget_hite_btn_create_fail(
            addColumnBeforeButton ? 1 : 0) != 0)) [[unlikely]] {
#else
    if (NS_WARN_IF(!addColumnBeforeButton)) [[unlikely]] {
#endif
      NS_WARNING(
          "HTMLEditor::CreateAnonymousElement(nsGkAtoms::a, "
          "mozTableAddColumnBefore) failed");
      break;  // Hide unnecessary buttons created above.
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (NS_WARN_IF(fb_widget_hite_btn_race(
            mAddColumnBeforeButton ? 1 : 0,
            reinterpret_cast<uintptr_t>(mInlineEditedCell.get()),
            reinterpret_cast<uintptr_t>(&aCellElement)) != 0)) {
#else
    if (NS_WARN_IF(mAddColumnBeforeButton) ||
        NS_WARN_IF(mInlineEditedCell != &aCellElement)) {
#endif
      return NS_ERROR_FAILURE;  // Don't hide another set of buttons.
    }
    mAddColumnBeforeButton = std::move(addColumnBeforeButton);

    ManualNACPtr removeColumnButton = CreateAnonymousElement(
        nsGkAtoms::a, *rootElement, u"mozTableRemoveColumn"_ns, false);
    if (!removeColumnButton) [[unlikely]] {
      NS_WARNING(
          "HTMLEditor::CreateAnonymousElement(nsGkAtoms::a, "
          "mozTableRemoveColumn) failed");
      break;
    }
    if (NS_WARN_IF(mRemoveColumnButton) ||
        NS_WARN_IF(mInlineEditedCell != &aCellElement)) {
      return NS_ERROR_FAILURE;
    }
    mRemoveColumnButton = std::move(removeColumnButton);

    ManualNACPtr addColumnAfterButton = CreateAnonymousElement(
        nsGkAtoms::a, *rootElement, u"mozTableAddColumnAfter"_ns, false);
    if (!addColumnAfterButton) [[unlikely]] {
      NS_WARNING(
          "HTMLEditor::CreateAnonymousElement(nsGkAtoms::a, "
          "mozTableAddColumnAfter) failed");
      break;
    }
    if (NS_WARN_IF(mAddColumnAfterButton) ||
        NS_WARN_IF(mInlineEditedCell != &aCellElement)) {
      return NS_ERROR_FAILURE;
    }
    mAddColumnAfterButton = std::move(addColumnAfterButton);

    ManualNACPtr addRowBeforeButton = CreateAnonymousElement(
        nsGkAtoms::a, *rootElement, u"mozTableAddRowBefore"_ns, false);
    if (!addRowBeforeButton) [[unlikely]] {
      NS_WARNING(
          "HTMLEditor::CreateAnonymousElement(nsGkAtoms::a, "
          "mozTableAddRowBefore) failed");
      break;
    }
    if (NS_WARN_IF(mAddRowBeforeButton) ||
        NS_WARN_IF(mInlineEditedCell != &aCellElement)) {
      return NS_ERROR_FAILURE;
    }
    mAddRowBeforeButton = std::move(addRowBeforeButton);

    ManualNACPtr removeRowButton = CreateAnonymousElement(
        nsGkAtoms::a, *rootElement, u"mozTableRemoveRow"_ns, false);
    if (!removeRowButton) [[unlikely]] {
      NS_WARNING(
          "HTMLEditor::CreateAnonymousElement(nsGkAtoms::a, "
          "mozTableRemoveRow) failed");
      break;
    }
    if (NS_WARN_IF(mRemoveRowButton) ||
        NS_WARN_IF(mInlineEditedCell != &aCellElement)) {
      return NS_ERROR_FAILURE;
    }
    mRemoveRowButton = std::move(removeRowButton);

    ManualNACPtr addRowAfterButton = CreateAnonymousElement(
        nsGkAtoms::a, *rootElement, u"mozTableAddRowAfter"_ns, false);
    if (!addRowAfterButton) [[unlikely]] {
      NS_WARNING(
          "HTMLEditor::CreateAnonymousElement(nsGkAtoms::a, "
          "mozTableAddRowAfter) failed");
      break;
    }
    if (NS_WARN_IF(mAddRowAfterButton) ||
        NS_WARN_IF(mInlineEditedCell != &aCellElement)) {
      return NS_ERROR_FAILURE;
    }
    mAddRowAfterButton = std::move(addRowAfterButton);

    AddPointerClickListener(mAddColumnBeforeButton);
    AddPointerClickListener(mRemoveColumnButton);
    AddPointerClickListener(mAddColumnAfterButton);
    AddPointerClickListener(mAddRowBeforeButton);
    AddPointerClickListener(mRemoveRowButton);
    AddPointerClickListener(mAddRowAfterButton);

    nsresult rv = RefreshInlineTableEditingUIInternal();
    NS_WARNING_ASSERTION(
        NS_SUCCEEDED(rv),
        "HTMLEditor::RefreshInlineTableEditingUIInternal() failed");
    return rv;
  } while (true);

  HideInlineTableEditingUIInternal();
  return NS_ERROR_FAILURE;
}

void HTMLEditor::HideInlineTableEditingUIInternal() {
  mInlineEditedCell = nullptr;

  RemovePointerClickListener(mAddColumnBeforeButton);
  RemovePointerClickListener(mRemoveColumnButton);
  RemovePointerClickListener(mAddColumnAfterButton);
  RemovePointerClickListener(mAddRowBeforeButton);
  RemovePointerClickListener(mRemoveRowButton);
  RemovePointerClickListener(mAddRowAfterButton);

  // get the presshell's document observer interface.
  RefPtr<PresShell> presShell = GetPresShell();
  // We allow the pres shell to be null; when it is, we presume there
  // are no document observers to notify, but we still want to
  // UnbindFromTree.

  // Calling DeleteRefToAnonymousNode() may cause showing the UI again.
  // Therefore, we should forget all anonymous contents first.
  // Otherwise, we could leak the old content because of overwritten by
  // ShowInlineTableEditingUIInternal().
  ManualNACPtr addColumnBeforeButton(std::move(mAddColumnBeforeButton));
  ManualNACPtr removeColumnButton(std::move(mRemoveColumnButton));
  ManualNACPtr addColumnAfterButton(std::move(mAddColumnAfterButton));
  ManualNACPtr addRowBeforeButton(std::move(mAddRowBeforeButton));
  ManualNACPtr removeRowButton(std::move(mRemoveRowButton));
  ManualNACPtr addRowAfterButton(std::move(mAddRowAfterButton));

  DeleteRefToAnonymousNode(std::move(addColumnBeforeButton), presShell);
  DeleteRefToAnonymousNode(std::move(removeColumnButton), presShell);
  DeleteRefToAnonymousNode(std::move(addColumnAfterButton), presShell);
  DeleteRefToAnonymousNode(std::move(addRowBeforeButton), presShell);
  DeleteRefToAnonymousNode(std::move(removeRowButton), presShell);
  DeleteRefToAnonymousNode(std::move(addRowAfterButton), presShell);
}

nsresult HTMLEditor::DoInlineTableEditingAction(const Element& aElement) {
  nsAutoString classList;
  aElement.GetAttr(nsGkAtoms::_class, classList);

  if (!StringBeginsWith(classList, u"mozTable"_ns)) {
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_cell_state_bad(
          mInlineEditedCell ? 1 : 0,
          (mInlineEditedCell && mInlineEditedCell->IsInComposedDoc()) ? 1 : 0,
          (mInlineEditedCell && mInlineEditedCell->GetParent()) ? 1 : 0,
          (mInlineEditedCell && mInlineEditedCell->GetParent() &&
           HTMLEditUtils::IsTableRowElement(*mInlineEditedCell->GetParent()))
              ? 1
              : 0) != 0)) {
#else
  if (NS_WARN_IF(!mInlineEditedCell) ||
      NS_WARN_IF(!mInlineEditedCell->IsInComposedDoc()) ||
      NS_WARN_IF(!mInlineEditedCell->GetParent()) ||
      NS_WARN_IF(
          !HTMLEditUtils::IsTableRowElement(*mInlineEditedCell->GetParent()))) {
#endif
    return NS_ERROR_NOT_AVAILABLE;
  }

  AutoEditActionDataSetter editActionData(*this, EditAction::eNotEditing);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_cant_handle(editActionData.CanHandle() ? 1 : 0) !=
                 0)) {
#else
  if (NS_WARN_IF(!editActionData.CanHandle())) {
#endif
    return NS_ERROR_NOT_INITIALIZED;
  }

  RefPtr<Element> tableElement =
      HTMLEditUtils::GetClosestAncestorTableElement(*mInlineEditedCell);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_hite_no_table(tableElement ? 1 : 0) != 0) {
#else
  if (!tableElement) {
#endif
    NS_WARNING("HTMLEditor::GetClosestAncestorTableElement() returned nullptr");
    return NS_ERROR_FAILURE;
  }
  int32_t rowCount, colCount;
  nsresult rv = GetTableSize(tableElement, &rowCount, &colCount);
  if (NS_FAILED(rv)) {
    NS_WARNING("HTMLEditor::GetTableSize() failed");
    return EditorBase::ToGenericNSResult(rv);
  }

  bool hideUI = false;
#ifdef MOZ_FIREBLOOD_GECKO
  bool hideResizersWithInlineTableUI =
      fb_widget_hite_same_resized_tbl(
          reinterpret_cast<uintptr_t>(mResizedObject.get()),
          reinterpret_cast<uintptr_t>(tableElement.get())) != 0;
#else
  bool hideResizersWithInlineTableUI = (mResizedObject == tableElement);
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  const uint8_t tableUIAction = fb_widget_table_ui_action_u16(
      reinterpret_cast<const uint16_t*>(classList.BeginReading()),
      classList.Length());
  if (tableUIAction == 1) {
#else
  if (classList.EqualsLiteral("mozTableAddColumnBefore")) {
#endif
    AutoEditActionDataSetter editActionData(*this,
                                            EditAction::eInsertTableColumn);
    nsresult rv = editActionData.CanHandleAndMaybeDispatchBeforeInputEvent();
    if (NS_FAILED(rv)) {
      NS_WARNING_ASSERTION(
          rv == NS_ERROR_EDITOR_ACTION_CANCELED,
          "CanHandleAndMaybeDispatchBeforeInputEvent(), failed");
      return EditorBase::ToGenericNSResult(rv);
    }

    DebugOnly<nsresult> rvIgnored =
        InsertTableColumnsWithTransaction(EditorDOMPoint(mInlineEditedCell), 1);
    NS_WARNING_ASSERTION(
        NS_SUCCEEDED(rvIgnored),
        "HTMLEditor::InsertTableColumnsWithTransaction("
        "EditorDOMPoint(mInlineEditedCell), 1) failed, but ignored");
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (tableUIAction == 2) {
#else
  } else if (classList.EqualsLiteral("mozTableAddColumnAfter")) {
#endif
    AutoEditActionDataSetter editActionData(*this,
                                            EditAction::eInsertTableColumn);
    nsresult rv = editActionData.CanHandleAndMaybeDispatchBeforeInputEvent();
    if (NS_FAILED(rv)) {
      NS_WARNING_ASSERTION(
          rv == NS_ERROR_EDITOR_ACTION_CANCELED,
          "CanHandleAndMaybeDispatchBeforeInputEvent(), failed");
      return EditorBase::ToGenericNSResult(rv);
    }
    Element* nextCellElement = nullptr;
    for (nsIContent* maybeNextCellElement = mInlineEditedCell->GetNextSibling();
         maybeNextCellElement;
         maybeNextCellElement = maybeNextCellElement->GetNextSibling()) {
      if (HTMLEditUtils::IsTableCellElement(*maybeNextCellElement)) {
        nextCellElement = maybeNextCellElement->AsElement();
        break;
      }
    }
    DebugOnly<nsresult> rvIgnored = InsertTableColumnsWithTransaction(
        nextCellElement
            ? EditorDOMPoint(nextCellElement)
            : EditorDOMPoint::AtEndOf(*mInlineEditedCell->GetParentElement()),
        1);
    NS_WARNING_ASSERTION(
        NS_SUCCEEDED(rvIgnored),
        "HTMLEditor::InsertTableColumnsWithTransaction("
        "EditorDOMPoint(nextCellElement), 1) failed, but ignored");
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (tableUIAction == 3) {
#else
  } else if (classList.EqualsLiteral("mozTableAddRowBefore")) {
#endif
    AutoEditActionDataSetter editActionData(*this,
                                            EditAction::eInsertTableRowElement);
    nsresult rv = editActionData.CanHandleAndMaybeDispatchBeforeInputEvent();
    if (NS_FAILED(rv)) {
      NS_WARNING_ASSERTION(
          rv == NS_ERROR_EDITOR_ACTION_CANCELED,
          "CanHandleAndMaybeDispatchBeforeInputEvent(), failed");
      return EditorBase::ToGenericNSResult(rv);
    }
    OwningNonNull<Element> targetCellElement(*mInlineEditedCell);
    DebugOnly<nsresult> rvIgnored = InsertTableRowsWithTransaction(
        targetCellElement, 1, InsertPosition::eBeforeSelectedCell);
    NS_WARNING_ASSERTION(
        NS_SUCCEEDED(rvIgnored),
        "HTMLEditor::InsertTableRowsWithTransaction(targetCellElement, 1, "
        "InsertPosition::eBeforeSelectedCell) failed, but ignored");
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (tableUIAction == 4) {
#else
  } else if (classList.EqualsLiteral("mozTableAddRowAfter")) {
#endif
    AutoEditActionDataSetter editActionData(*this,
                                            EditAction::eInsertTableRowElement);
    nsresult rv = editActionData.CanHandleAndMaybeDispatchBeforeInputEvent();
    if (NS_FAILED(rv)) {
      NS_WARNING_ASSERTION(
          rv == NS_ERROR_EDITOR_ACTION_CANCELED,
          "CanHandleAndMaybeDispatchBeforeInputEvent(), failed");
      return EditorBase::ToGenericNSResult(rv);
    }
    OwningNonNull<Element> targetCellElement(*mInlineEditedCell);
    DebugOnly<nsresult> rvIgnored = InsertTableRowsWithTransaction(
        targetCellElement, 1, InsertPosition::eAfterSelectedCell);
    NS_WARNING_ASSERTION(
        NS_SUCCEEDED(rvIgnored),
        "HTMLEditor::InsertTableRowsWithTransaction(targetCellElement, 1, "
        "InsertPosition::eAfterSelectedCell) failed, but ignored");
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (tableUIAction == 5) {
#else
  } else if (classList.EqualsLiteral("mozTableRemoveColumn")) {
#endif
    AutoEditActionDataSetter editActionData(*this,
                                            EditAction::eRemoveTableColumn);
    nsresult rv = editActionData.CanHandleAndMaybeDispatchBeforeInputEvent();
    if (NS_FAILED(rv)) {
      NS_WARNING_ASSERTION(
          rv == NS_ERROR_EDITOR_ACTION_CANCELED,
          "CanHandleAndMaybeDispatchBeforeInputEvent(), failed");
      return EditorBase::ToGenericNSResult(rv);
    }
    DebugOnly<nsresult> rvIgnored =
        DeleteSelectedTableColumnsWithTransaction(1);
    NS_WARNING_ASSERTION(
        NS_SUCCEEDED(rvIgnored),
        "HTMLEditor::DeleteSelectedTableColumnsWithTransaction(1) failed, but "
        "ignored");
#ifdef MOZ_FIREBLOOD_GECKO
    hideUI = fb_widget_hite_hide_ui_col(colCount) != 0;
#else
    hideUI = (colCount == 1);
#endif
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (tableUIAction == 6) {
#else
  } else if (classList.EqualsLiteral("mozTableRemoveRow")) {
#endif
    AutoEditActionDataSetter editActionData(*this,
                                            EditAction::eRemoveTableRowElement);
    nsresult rv = editActionData.CanHandleAndMaybeDispatchBeforeInputEvent();
    if (NS_FAILED(rv)) {
      NS_WARNING_ASSERTION(
          rv == NS_ERROR_EDITOR_ACTION_CANCELED,
          "CanHandleAndMaybeDispatchBeforeInputEvent(), failed");
      return EditorBase::ToGenericNSResult(rv);
    }
    DebugOnly<nsresult> rvIgnored = DeleteSelectedTableRowsWithTransaction(1);
    NS_WARNING_ASSERTION(NS_SUCCEEDED(rvIgnored),
                         "HTMLEditor::DeleteSelectedTableRowsWithTransaction(1)"
                         " failed, but ignored");
#ifdef MOZ_FIREBLOOD_GECKO
    hideUI = fb_widget_hite_hide_ui_row(rowCount) != 0;
#else
    hideUI = (rowCount == 1);
#endif
  } else {
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_is_destroyed(Destroyed() ? 1 : 0) != 0)) {
#else
  if (NS_WARN_IF(Destroyed())) {
#endif
    return NS_OK;
  }

  if (hideUI) {
    HideInlineTableEditingUIInternal();
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_hite_should_hide_resizers(
            hideUI ? 1 : 0, hideResizersWithInlineTableUI ? 1 : 0) != 0) {
#else
    if (hideResizersWithInlineTableUI) {
#endif
      DebugOnly<nsresult> rvIgnored = HideResizersInternal();
      NS_WARNING_ASSERTION(
          NS_SUCCEEDED(rvIgnored),
          "HTMLEditor::HideResizersInternal() failed, but ignored");
    }
  }

  return NS_OK;
}

void HTMLEditor::AddPointerClickListener(Element* aElement) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_no_elem_listener(aElement ? 1 : 0) != 0)) {
#else
  if (NS_WARN_IF(!aElement)) {
#endif
    return;
  }
  DebugOnly<nsresult> rvIgnored =
      aElement->AddEventListener(u"click"_ns, mEventListener, true);
  NS_WARNING_ASSERTION(
      NS_SUCCEEDED(rvIgnored),
      "EventTarget::AddEventListener(click) failed, but ignored");
}

void HTMLEditor::RemovePointerClickListener(Element* aElement) {
  if (NS_WARN_IF(!aElement)) {
    return;
  }
  aElement->RemoveEventListener(u"click"_ns, mEventListener, true);
}

nsresult HTMLEditor::RefreshInlineTableEditingUIInternal() {
  MOZ_ASSERT(IsEditActionDataAvailable());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_hite_no_cell_for_refresh(mInlineEditedCell ? 1 : 0) != 0) {
#else
  if (!mInlineEditedCell) {
#endif
    return NS_OK;
  }

  RefPtr<nsGenericHTMLElement> inlineEditingCellElement =
      nsGenericHTMLElement::FromNode(mInlineEditedCell);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_hite_no_generic_cell(
          inlineEditingCellElement ? 1 : 0) != 0)) {
#else
  if (NS_WARN_IF(!inlineEditingCellElement)) {
#endif
    return NS_ERROR_FAILURE;
  }

  int32_t cellX = 0, cellY = 0;
  DebugOnly<nsresult> rvIgnored =
      GetElementOrigin(*mInlineEditedCell, cellX, cellY);
  NS_WARNING_ASSERTION(NS_SUCCEEDED(rvIgnored),
                       "HTMLEditor::GetElementOrigin() failed, but ignored");

  int32_t cellWidth = inlineEditingCellElement->OffsetWidth();
  int32_t cellHeight = inlineEditingCellElement->OffsetHeight();

#ifdef MOZ_FIREBLOOD_GECKO
  int32_t centerOfCellX = fb_widget_hite_cell_center(cellX, cellWidth);
  int32_t centerOfCellY = fb_widget_hite_cell_center(cellY, cellHeight);
#else
  int32_t centerOfCellX = cellX + cellWidth / 2;
  int32_t centerOfCellY = cellY + cellHeight / 2;
#endif

  RefPtr<Element> tableElement =
      HTMLEditUtils::GetClosestAncestorTableElement(*mInlineEditedCell);
  if (!tableElement) {
    NS_WARNING("HTMLEditor::GetClosestAncestorTableElement() returned nullptr");
    return NS_ERROR_FAILURE;
  }
  int32_t rowCount = 0, colCount = 0;
  nsresult rv = GetTableSize(tableElement, &rowCount, &colCount);
  if (NS_FAILED(rv)) {
    NS_WARNING("HTMLEditor::GetTableSize() failed");
    return rv;
  }

  auto setInlineTableEditButtonPosition =
      [this](ManualNACPtr& aButtonElement, int32_t aNewX, int32_t aNewY)
          MOZ_CAN_RUN_SCRIPT_FOR_DEFINITION -> nsresult {
    RefPtr<nsStyledElement> buttonStyledElement =
        nsStyledElement::FromNodeOrNull(aButtonElement.get());
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_hite_no_styled_btn(buttonStyledElement ? 1 : 0) != 0) {
#else
    if (!buttonStyledElement) {
#endif
      return NS_OK;
    }
    nsresult rv = SetAnonymousElementPositionWithoutTransaction(
        *buttonStyledElement, aNewX, aNewY);
    if (NS_FAILED(rv)) {
      NS_WARNING(
          "HTMLEditor::SetAnonymousElementPositionWithoutTransaction() "
          "failed");
      return rv;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    return NS_WARN_IF(fb_widget_hite_btn_mismatch(
               reinterpret_cast<uintptr_t>(buttonStyledElement.get()),
               reinterpret_cast<uintptr_t>(aButtonElement.get())) != 0)
               ? NS_ERROR_FAILURE
               : NS_OK;
#else
    return NS_WARN_IF(buttonStyledElement != aButtonElement.get())
               ? NS_ERROR_FAILURE
               : NS_OK;
#endif
  };

  // clang-format off
  rv = setInlineTableEditButtonPosition(mAddColumnBeforeButton,
                                        centerOfCellX - 10, cellY - 7);
  if (NS_FAILED(rv)) {
    NS_WARNING("Failed to move button for add-column-before");
    return rv;
  }
  rv = setInlineTableEditButtonPosition(mRemoveColumnButton,
                                        centerOfCellX - 4, cellY - 7);
  if (NS_FAILED(rv)) {
    NS_WARNING("Failed to move button for remove-column");
    return rv;
  }
  rv = setInlineTableEditButtonPosition(mAddColumnAfterButton,
                                        centerOfCellX + 6, cellY - 7);
  if (NS_FAILED(rv)) {
    NS_WARNING("Failed to move button for add-column-after");
    return rv;
  }
  rv = setInlineTableEditButtonPosition(mAddRowBeforeButton,
                                        cellX - 7, centerOfCellY - 10);
  if (NS_FAILED(rv)) {
    NS_WARNING("Failed to move button for add-row-before");
    return rv;
  }
  rv = setInlineTableEditButtonPosition(mRemoveRowButton,
                                        cellX - 7, centerOfCellY - 4);
  if (NS_FAILED(rv)) {
    NS_WARNING("Failed to move button for remove-row");
    return rv;
  }
  rv = setInlineTableEditButtonPosition(mAddRowAfterButton,
                                        cellX - 7, centerOfCellY + 6);
  if (NS_FAILED(rv)) {
    NS_WARNING("Failed to move button for add-row-after");
    return rv;
  }
  // clang-format on

  return NS_WARN_IF(Destroyed()) ? NS_ERROR_EDITOR_DESTROYED : NS_OK;
}

}  // namespace mozilla
