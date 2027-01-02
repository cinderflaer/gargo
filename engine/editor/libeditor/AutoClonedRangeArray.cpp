/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "AutoClonedRangeArray.h"

#include "EditAction.h"
#include "EditorDOMPoint.h"   // for EditorDOMPoint, EditorDOMRange, etc
#include "EditorForwards.h"   // for CollectChildrenOptions
#include "HTMLEditUtils.h"    // for HTMLEditUtils
#include "HTMLEditHelpers.h"  // for SplitNodeResult
#include "TextEditor.h"       // for TextEditor
#include "WSRunScanner.h"     // for WSRunScanner

#include "mozilla/CaretAssociationHint.h"     // for CaretAssociationHint
#include "mozilla/IntegerRange.h"             // for IntegerRange
#include "mozilla/OwningNonNull.h"            // for OwningNonNull
#include "mozilla/PresShell.h"                // for PresShell
#include "mozilla/StaticPrefs_editor.h"       // for StaticPrefs::editor_*
#include "mozilla/dom/CharacterDataBuffer.h"  // for CharacterDataBuffer
#include "mozilla/dom/Document.h"             // for dom::Document
#include "mozilla/dom/EditContext.h"          // for dom::EditContext
#include "mozilla/dom/HTMLBRElement.h"        // for dom HTMLBRElement
#include "mozilla/dom/Selection.h"            // for dom::Selection
#include "mozilla/dom/Text.h"                 // for dom::Text

#include "gfxFontUtils.h"      // for gfxFontUtils
#include "nsError.h"           // for NS_SUCCESS_* and NS_ERROR_*
#include "nsFrameSelection.h"  // for nsFrameSelection
#include "nsIContent.h"        // for nsIContent
#include "nsINode.h"           // for nsINode

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla {

using namespace dom;

using EmptyCheckOption = HTMLEditUtils::EmptyCheckOption;
using LeafNodeOption = HTMLEditUtils::LeafNodeOption;
using ReplaceOrVoidElementOption = HTMLEditUtils::ReplaceOrVoidElementOption;

/******************************************************************************
 * mozilla::AutoClonedRangeArray
 *****************************************************************************/

template AutoClonedRangeArray::AutoClonedRangeArray(
    const EditorDOMRange& aRange);
template AutoClonedRangeArray::AutoClonedRangeArray(
    const EditorRawDOMRange& aRange);
template AutoClonedRangeArray::AutoClonedRangeArray(
    const EditorDOMPoint& aRange);
template AutoClonedRangeArray::AutoClonedRangeArray(
    const EditorRawDOMPoint& aRange);

AutoClonedRangeArray::AutoClonedRangeArray(const AutoClonedRangeArray& aOther)
    : mAnchorFocusRange(aOther.mAnchorFocusRange),
      mDirection(aOther.mDirection) {
  mRanges.SetCapacity(aOther.mRanges.Length());
  for (const OwningNonNull<dom::Range>& range : aOther.mRanges) {
    RefPtr<dom::Range> clonedRange = range->CloneRange();
    mRanges.AppendElement(std::move(clonedRange));
  }
  mAnchorFocusRange = aOther.mAnchorFocusRange;
}

template <typename PointType>
AutoClonedRangeArray::AutoClonedRangeArray(
    const EditorDOMRangeBase<PointType>& aRange) {
  MOZ_ASSERT(aRange.IsPositionedAndValid());
  RefPtr<dom::Range> range = aRange.CreateRange(IgnoreErrors());
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_acra_ctor_bad_range(
                     range ? 1 : 0,
                     range ? (range->IsPositioned() ? 1 : 0) : 0) != 0)) {
#else
  if (NS_WARN_IF(!range) || NS_WARN_IF(!range->IsPositioned())) {
#endif
    return;
  }
  mRanges.AppendElement(*range);
  mAnchorFocusRange = std::move(range);
}

template <typename PT, typename CT>
AutoClonedRangeArray::AutoClonedRangeArray(
    const EditorDOMPointBase<PT, CT>& aPoint) {
  MOZ_ASSERT(aPoint.IsSetAndValid());
  RefPtr<dom::Range> range = aPoint.CreateCollapsedRange(IgnoreErrors());
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_acra_ctor_bad_pt(
                     range ? 1 : 0,
                     range ? (range->IsPositioned() ? 1 : 0) : 0) != 0)) {
#else
  if (NS_WARN_IF(!range) || NS_WARN_IF(!range->IsPositioned())) {
#endif
    return;
  }
  mRanges.AppendElement(*range);
  mAnchorFocusRange = std::move(range);
}

AutoClonedRangeArray::AutoClonedRangeArray(const dom::Range& aRange) {
  MOZ_ASSERT(aRange.IsPositioned());
  mRanges.AppendElement(aRange.CloneRange());
  mAnchorFocusRange = mRanges[0];
}

// static
bool AutoClonedRangeArray::IsEditableRange(const dom::AbstractRange& aRange,
                                           const Element& aEditingHost) {
  // TODO: Perhaps, we should check whether the start/end boundaries are
  //       first/last point of non-editable element.
  //       See https://github.com/w3c/editing/issues/283#issuecomment-788654850
  EditorRawDOMPoint atStart(aRange.StartRef());
#ifdef MOZ_FIREBLOOD_GECKO
  const bool startInContent = atStart.IsInContentNode();
  const bool startEditable =
      startInContent &&
      HTMLEditUtils::IsSimplyEditableNode(*atStart.ContainerAs<nsIContent>());
  if (!fb_widget_editor_range_start_ok(startInContent ? 1u : 0u,
                                       startEditable ? 1u : 0u)) {
    return false;
  }
#else
  if (!atStart.IsInContentNode() || !HTMLEditUtils::IsSimplyEditableNode(
                                        *atStart.ContainerAs<nsIContent>())) {
    return false;
  }
#endif

  if (aRange.GetStartContainer() != aRange.GetEndContainer()) {
    EditorRawDOMPoint atEnd(aRange.EndRef());
#ifdef MOZ_FIREBLOOD_GECKO
    const bool endInContent = atEnd.IsInContentNode();
    const bool endEditable =
        endInContent &&
        HTMLEditUtils::IsSimplyEditableNode(*atEnd.ContainerAs<nsIContent>());
    if (!fb_widget_editor_range_end_ok(endInContent ? 1u : 0u,
                                       endEditable ? 1u : 0u)) {
      return false;
    }

    // Now, both start and end points are editable, but if they are in
    // different editing host, we cannot edit the range.
    const bool sameContainer =
        atStart.ContainerAs<nsIContent>() == atEnd.ContainerAs<nsIContent>();
    const bool sameHost =
        sameContainer ||
        atStart.ContainerAs<nsIContent>()->GetEditingHost() ==
            atEnd.ContainerAs<nsIContent>()->GetEditingHost();
    if (!fb_widget_editor_range_same_host(sameContainer ? 1u : 0u,
                                          sameHost ? 1u : 0u)) {
      return false;
    }
#else
    if (!atEnd.IsInContentNode() || !HTMLEditUtils::IsSimplyEditableNode(
                                        *atEnd.ContainerAs<nsIContent>())) {
      return false;
    }

    // Now, both start and end points are editable, but if they are in
    // different editing host, we cannot edit the range.
    if (atStart.ContainerAs<nsIContent>() != atEnd.ContainerAs<nsIContent>() &&
        atStart.ContainerAs<nsIContent>()->GetEditingHost() !=
            atEnd.ContainerAs<nsIContent>()->GetEditingHost()) {
      return false;
    }
#endif
  }

  // HTMLEditor does not support modifying outside `<body>` element for now.
  nsINode* commonAncestor = aRange.GetClosestCommonInclusiveAncestor();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_is_ed_edit_ctx(
          aEditingHost.HasFlag(ELEMENT_HAS_EDIT_CONTEXT) ? 1 : 0) != 0) {
#else
  if (aEditingHost.HasFlag(ELEMENT_HAS_EDIT_CONTEXT)) {
#endif
    EditContext* editContext =
        nsGenericHTMLElement::FromNode(aEditingHost)->GetEditContext();
    MOZ_ASSERT(editContext);
    if (commonAncestor == &editContext->TextNode()) {
      return true;
    }
  }
#ifdef MOZ_FIREBLOOD_GECKO
  const bool isContent = commonAncestor && commonAncestor->IsContent();
  const bool isDesc =
      isContent && commonAncestor->IsInclusiveDescendantOf(&aEditingHost);
  return fb_widget_editor_range_ancestor_ok(
             commonAncestor ? 1u : 0u, isContent ? 1u : 0u, isDesc ? 1u : 0u) !=
         0u;
#else
  return commonAncestor && commonAncestor->IsContent() &&
         commonAncestor->IsInclusiveDescendantOf(&aEditingHost);
#endif
}

void AutoClonedRangeArray::EnsureOnlyEditableRanges(
    const Element& aEditingHost) {
  for (const size_t index : Reversed(IntegerRange(mRanges.Length()))) {
    const OwningNonNull<dom::Range>& range = mRanges[index];
    if (!AutoClonedRangeArray::IsEditableRange(range, aEditingHost)) {
      mRanges.RemoveElementAt(index);
      continue;
    }
    // Special handling for `inert` attribute. If anchor node is inert, the
    // range should be treated as not editable.
    nsIContent* anchorContent =
        mDirection == eDirNext
            ? nsIContent::FromNode(range->GetStartContainer())
            : nsIContent::FromNode(range->GetEndContainer());
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_editor_range_is_inert_anchor(
            anchorContent ? 1u : 0u,
            (anchorContent && HTMLEditUtils::ContentIsInert(*anchorContent))
                ? 1u
                : 0u)) {
      mRanges.RemoveElementAt(index);
      continue;
    }
#else
    if (anchorContent && HTMLEditUtils::ContentIsInert(*anchorContent)) {
      mRanges.RemoveElementAt(index);
      continue;
    }
#endif
    // Additionally, if focus node is inert, the range should be collapsed to
    // anchor node.
    nsIContent* focusContent =
        mDirection == eDirNext
            ? nsIContent::FromNode(range->GetEndContainer())
            : nsIContent::FromNode(range->GetStartContainer());
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_eoer_focus_inert(
            focusContent ? 1 : 0,
            focusContent && focusContent != anchorContent ? 1 : 0,
            focusContent && focusContent != anchorContent
                ? (HTMLEditUtils::ContentIsInert(*focusContent) ? 1 : 0)
                : 0) != 0) {
#else
    if (focusContent && focusContent != anchorContent &&
        HTMLEditUtils::ContentIsInert(*focusContent)) {
#endif
      range->Collapse(mDirection == eDirNext);
    }
  }
  mAnchorFocusRange = mRanges.IsEmpty() ? nullptr : mRanges.LastElement().get();
}

bool AutoClonedRangeArray::AdjustRangesNotInReplacedNorVoidElements(
    RangeInReplacedOrVoidElement aRangeInReplacedOrVoidElement,
    const dom::Element& aEditingHost) {
  bool adjusted = false;
  for (const size_t index : Reversed(IntegerRange(mRanges.Length()))) {
    const OwningNonNull<dom::Range>& range = mRanges[index];
    // If the range is in a replaced element or a void element, we should adjust
    // the range boundaries outside of the element.
    if (Element* const replacedOrVoidElementAtStart =
            HTMLEditUtils::GetInclusiveAncestorReplacedOrVoidElement(
                *range->StartRef().GetContainer()->AsContent(),
                ReplaceOrVoidElementOption::LookForReplacedOrVoidElement)) {
      adjusted = true;
#ifdef MOZ_FIREBLOOD_GECKO
      if (MOZ_UNLIKELY(fb_widget_acra_arn_not_in_host(
                           replacedOrVoidElementAtStart->IsInclusiveDescendantOf(
                               &aEditingHost)
                               ? 1
                               : 0) != 0)) {
#else
      if (MOZ_UNLIKELY(!replacedOrVoidElementAtStart->IsInclusiveDescendantOf(
              &aEditingHost))) {
#endif
        mRanges.RemoveElementAt(index);
        continue;
      }
      nsIContent* const commonAncestorContent =
          nsIContent::FromNode(range->GetClosestCommonInclusiveAncestor());
      if (commonAncestorContent &&
          commonAncestorContent->IsInclusiveDescendantOf(
              replacedOrVoidElementAtStart)) {
        // If the range is completely in a replaced element or a void element,
        // let's treat that it's collapsed before the element or just delete the
        // range.
        if (aRangeInReplacedOrVoidElement ==
                RangeInReplacedOrVoidElement::Delete ||
            NS_WARN_IF(NS_FAILED(range->CollapseTo(
                RawRangeBoundary::FromChild(*replacedOrVoidElementAtStart)))) ||
            MOZ_UNLIKELY(
                !AutoClonedRangeArray::IsEditableRange(range, aEditingHost))) {
          mRanges.RemoveElementAt(index);
          continue;
        }
        adjusted = true;
      } else {
        // If the range does not end in the replaced element or the void
        // element, let's treat that the range starts after the element.
        if (NS_WARN_IF(NS_FAILED(range->SetStartAndEnd(
                RawRangeBoundary::After(*replacedOrVoidElementAtStart),
                range->EndRef()))) ||
            MOZ_UNLIKELY(
                !AutoClonedRangeArray::IsEditableRange(range, aEditingHost))) {
          mRanges.RemoveElementAt(index);
          continue;
        }
      }
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_arn_end_check(
            range->Collapsed() ? 1 : 0,
            range->GetStartContainer() == range->GetEndContainer() ? 1 : 0) !=
        0) {
#else
    if (!range->Collapsed() &&
        range->GetStartContainer() != range->GetEndContainer()) {
#endif
      if (Element* const replacedOrVoidElementAtEnd =
              HTMLEditUtils::GetInclusiveAncestorReplacedOrVoidElement(
                  *range->EndRef().GetContainer()->AsContent(),
                  ReplaceOrVoidElementOption::LookForReplacedOrVoidElement)) {
        MOZ_ASSERT(
            replacedOrVoidElementAtEnd->IsInclusiveDescendantOf(&aEditingHost));
        adjusted = true;
        // If the range ends in a replaced element or a void element, let's
        // treat that the range ends before the element.
        if (NS_WARN_IF(NS_FAILED(range->SetStartAndEnd(
                range->StartRef(),
                RawRangeBoundary::FromChild(*replacedOrVoidElementAtEnd)))) ||
            MOZ_UNLIKELY(
                !AutoClonedRangeArray::IsEditableRange(range, aEditingHost))) {
          mRanges.RemoveElementAt(index);
          continue;
        }
      }
    }
  }
  return adjusted;
}

void AutoClonedRangeArray::EnsureRangesInTextNode(const Text& aTextNode) {
  auto GetOffsetInTextNode = [&aTextNode](const nsINode* aNode,
                                          uint32_t aOffset) -> uint32_t {
    MOZ_DIAGNOSTIC_ASSERT(aNode);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_ertn_same_node(aNode == &aTextNode ? 1 : 0) != 0) {
#else
    if (aNode == &aTextNode) {
#endif
      return aOffset;
    }
    const nsIContent* anonymousDivElement = aTextNode.GetParent();
    MOZ_DIAGNOSTIC_ASSERT(anonymousDivElement);
    MOZ_DIAGNOSTIC_ASSERT(anonymousDivElement->IsHTMLElement(nsGkAtoms::div));
    MOZ_DIAGNOSTIC_ASSERT(anonymousDivElement->GetFirstChild() == &aTextNode);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_ertn_is_start(aNode == anonymousDivElement ? 1 : 0,
                                     aOffset) != 0) {
#else
    if (aNode == anonymousDivElement && aOffset == 0u) {
#endif
      return 0u;  // Point before the text node so that use start of the text.
    }
    MOZ_DIAGNOSTIC_ASSERT(aNode->IsInclusiveDescendantOf(anonymousDivElement));
    // Point after the text node so that use end of the text.
    return aTextNode.TextDataLength();
  };
  for (const OwningNonNull<dom::Range>& range : mRanges) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (MOZ_LIKELY(fb_widget_acra_ertn_both_same(
                       range->GetStartContainer() == &aTextNode ? 1 : 0,
                       range->GetEndContainer() == &aTextNode ? 1 : 0) != 0)) {
#else
    if (MOZ_LIKELY(range->GetStartContainer() == &aTextNode &&
                   range->GetEndContainer() == &aTextNode)) {
#endif
      continue;
    }
    range->SetStartAndEnd(
        const_cast<Text*>(&aTextNode),
        GetOffsetInTextNode(range->GetStartContainer(), range->StartOffset()),
        const_cast<Text*>(&aTextNode),
        GetOffsetInTextNode(range->GetEndContainer(), range->EndOffset()));
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (MOZ_UNLIKELY(fb_widget_acra_ertn_multi_range(mRanges.Length()) != 0)) {
#else
  if (MOZ_UNLIKELY(mRanges.Length() >= 2)) {
#endif
    // For avoiding to handle same things in same range, we should drop and
    // merge unnecessary ranges.  Note that the ranges never overlap
    // because selection ranges are not allowed it so that we need to check only
    // end offset vs start offset of next one.
    for (const size_t i : Reversed(IntegerRange(mRanges.Length() - 1u))) {
      MOZ_ASSERT(mRanges[i]->EndOffset() < mRanges[i + 1]->StartOffset());
      // XXX Should we delete collapsed range unless the index is 0?  Without
      //     Selection API, such situation cannot happen so that `TextEditor`
      //     may behave unexpectedly.
#ifdef MOZ_FIREBLOOD_GECKO
      if (MOZ_UNLIKELY(fb_widget_acra_ertn_overlap(
                           mRanges[i]->EndOffset(),
                           mRanges[i + 1]->StartOffset()) != 0)) {
#else
      if (MOZ_UNLIKELY(mRanges[i]->EndOffset() >=
                       mRanges[i + 1]->StartOffset())) {
#endif
        const uint32_t newEndOffset = mRanges[i + 1]->EndOffset();
        mRanges.RemoveElementAt(i + 1);
        if (MOZ_UNLIKELY(NS_WARN_IF(newEndOffset > mRanges[i]->EndOffset()))) {
          // So, this case shouldn't happen.
          mRanges[i]->SetStartAndEnd(
              const_cast<Text*>(&aTextNode), mRanges[i]->StartOffset(),
              const_cast<Text*>(&aTextNode), newEndOffset);
        }
      }
    }
  }
}

Result<bool, nsresult>
AutoClonedRangeArray::ShrinkRangesIfStartFromOrEndAfterAtomicContent(
    const HTMLEditor& /*aHTMLEditor*/,
    nsIEditor::EDirection aDirectionAndAmount,
    IfSelectingOnlyOneAtomicContent aIfSelectingOnlyOneAtomicContent) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_sri_collapsed(IsCollapsed() ? 1 : 0) != 0) {
#else
  if (IsCollapsed()) {
#endif
    return false;
  }

  switch (aDirectionAndAmount) {
    case nsIEditor::eNext:
    case nsIEditor::eNextWord:
    case nsIEditor::ePrevious:
    case nsIEditor::ePreviousWord:
      break;
    default:
      return false;
  }

  bool changed = false;
  for (const OwningNonNull<dom::Range>& range : mRanges) {
    MOZ_ASSERT(!range->IsInAnySelection(),
               "Changing range in selection may cause running script");
    Result<bool, nsresult> result =
        WSRunScanner::ShrinkRangeIfStartsFromOrEndsAfterAtomicContent(
            {// We need to treat non-editable node in the range as an atomic
             // content.
             WSRunScanner::Option::OnlyEditableNodes,
             // The range may contain an atomic content with empty inline
             // containers and/or comment nodes which should be treated as
             // invisible to delete content.  Therefore, we shouldn't shrink to
             // the only visible atomic content in such case so that we need to
             // stop scanning if the start boundary is followed by an empty
             // container or a comment.
             WSRunScanner::Option::StopAtAnyEmptyInlineContainers,
             WSRunScanner::Option::StopAtComment},
            range);
    if (result.isErr()) {
      NS_WARNING(
          "WSRunScanner::ShrinkRangeIfStartsFromOrEndsAfterAtomicContent() "
          "failed");
      return Err(result.inspectErr());
    }
    changed |= result.inspect();
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_sri_one_atomic(
          mRanges.Length(),
          aIfSelectingOnlyOneAtomicContent ==
                  IfSelectingOnlyOneAtomicContent::Collapse
              ? 1
              : 0) != 0) {
#else
  if (mRanges.Length() == 1 && aIfSelectingOnlyOneAtomicContent ==
                                   IfSelectingOnlyOneAtomicContent::Collapse) {
#endif
    MOZ_ASSERT(mRanges[0].get() == mAnchorFocusRange.get());
    if (mAnchorFocusRange->GetStartContainer() ==
            mAnchorFocusRange->GetEndContainer() &&
        mAnchorFocusRange->GetChildAtStartOffset() &&
        mAnchorFocusRange->StartRef().GetNextSiblingOfChildAtOffset() ==
            mAnchorFocusRange->GetChildAtEndOffset()) {
      mAnchorFocusRange->Collapse(aDirectionAndAmount == nsIEditor::eNext ||
                                  aDirectionAndAmount == nsIEditor::eNextWord);
      changed = true;
    }
  }

  return changed;
}

// static
void AutoClonedRangeArray::
    UpdatePointsToSelectAllChildrenIfCollapsedInEmptyBlockElement(
        EditorDOMPoint& aStartPoint, EditorDOMPoint& aEndPoint,
        const Element& aEditingHost) {
  // FYI: This was moved from
  // https://searchfox.org/mozilla-central/rev/3419858c997f422e3e70020a46baae7f0ec6dacc/editor/libeditor/HTMLEditSubActionHandler.cpp#6743

  // MOOSE major hack:
  // The GetPointAtFirstContentOfLineOrParentBlockIfFirstContentOfBlock() and
  // GetPointAfterFollowingLineBreakOrAtFollowingBlock() don't really do the
  // right thing for collapsed ranges inside block elements that contain nothing
  // but a solo <br>.  It's easier/ to put a workaround here than to revamp
  // them.  :-(
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_upt_not_eq(aStartPoint == aEndPoint ? 1 : 0) != 0) {
#else
  if (aStartPoint != aEndPoint) {
#endif
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_upt_not_content(aStartPoint.IsInContentNode() ? 1 : 0) !=
      0) {
#else
  if (!aStartPoint.IsInContentNode()) {
#endif
    return;
  }

  // XXX Perhaps, this should be more careful.  This may not select only one
  //     node because this just check whether the block is empty or not,
  //     and may not select in non-editable block.  However, for inline
  //     editing host case, it's right to look for block element without
  //     editable state check.  Now, this method is used for preparation for
  //     other things.  So, cannot write test for this method behavior.
  //     So, perhaps, we should get rid of this method and each caller should
  //     handle its job better.
  Element* const maybeNonEditableBlockElement =
      HTMLEditUtils::GetInclusiveAncestorElement(
          *aStartPoint.ContainerAs<nsIContent>(),
          HTMLEditUtils::ClosestBlockElement,
          BlockInlineCheck::UseComputedDisplayStyle);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_upt_no_block(maybeNonEditableBlockElement ? 1 : 0) != 0) {
#else
  if (!maybeNonEditableBlockElement) {
#endif
    return;
  }

  // Make sure we don't go higher than our root element in the content tree
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_upt_higher_than_host(
          aEditingHost.IsInclusiveDescendantOf(maybeNonEditableBlockElement)
              ? 1
              : 0) != 0) {
#else
  if (aEditingHost.IsInclusiveDescendantOf(maybeNonEditableBlockElement)) {
#endif
    return;
  }

  if (HTMLEditUtils::IsEmptyNode(
          *maybeNonEditableBlockElement,
          {EmptyCheckOption::TreatNonEditableContentAsInvisible})) {
    aStartPoint.Set(maybeNonEditableBlockElement, 0u);
    aEndPoint.SetToEndOf(maybeNonEditableBlockElement);
  }
}

/**
 * Get the point before the line containing aPointInLine.
 *
 * @return              If the line starts after a `<br>` element, returns next
 *                      sibling of the `<br>` element.
 *                      If the line is first line of a block, returns point of
 *                      the block.
 * NOTE: The result may be point of editing host.  I.e., the container may be
 *       outside of editing host.
 */
MOZ_NEVER_INLINE_DEBUG static EditorDOMPoint
GetPointAtFirstContentOfLineOrParentHTMLBlockIfFirstContentOfBlock(
    const EditorDOMPoint& aPointInLine, EditSubAction aEditSubAction,
    BlockInlineCheck aBlockInlineCheck, const Element& aAncestorLimiter) {
  // FYI: This was moved from
  // https://searchfox.org/mozilla-central/rev/3419858c997f422e3e70020a46baae7f0ec6dacc/editor/libeditor/HTMLEditSubActionHandler.cpp#6447

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_acra_gpfc_not_set(aPointInLine.IsSet() ? 1 : 0) !=
                 0)) {
#else
  if (NS_WARN_IF(!aPointInLine.IsSet())) {
#endif
    return EditorDOMPoint();
  }

  EditorDOMPoint point(aPointInLine);
  // Start scanning from the container node if aPoint is in a text node.
  // XXX Perhaps, IsInDataNode() must be expected.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_gpfc_is_text(point.IsInTextNode() ? 1 : 0) != 0) {
    if (fb_widget_acra_gpfc_no_parent(
            point.GetContainer()->GetParentNode() ? 1 : 0) != 0) {
#else
  if (point.IsInTextNode()) {
    if (!point.GetContainer()->GetParentNode()) {
#endif
      // Okay, can't promote any further
      // XXX Why don't we return start of the text node?
      return point;
    }
    // If there is a preformatted linefeed in the text node, let's return
    // the point after it.
    EditorDOMPoint atLastPreformattedNewLine =
        HTMLEditUtils::GetPreviousPreformattedNewLineInTextNode<EditorDOMPoint>(
            point);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_gpfc_has_nl(atLastPreformattedNewLine.IsSet() ? 1 : 0) !=
        0) {
#else
    if (atLastPreformattedNewLine.IsSet()) {
#endif
      return atLastPreformattedNewLine.NextPoint();
    }
    point.Set(point.GetContainer());
  }

  // Look back through any further inline nodes that aren't across a <br>
  // from us, and that are enclosed in the same block.
  // I.e., looking for start of current hard line.
  for (nsIContent* previousEditableContent =
           HTMLEditUtils::GetPreviousLeafContentOrPreviousBlockElement(
               point,
               {LeafNodeOption::IgnoreNonEditableNode,
                LeafNodeOption::TreatChildBlockAsLeafNode},
               aBlockInlineCheck, &aAncestorLimiter);
       previousEditableContent && previousEditableContent->GetParentNode() &&
       (!previousEditableContent->IsHTMLElement(nsGkAtoms::br) ||
        // FIXME: We're scanning backward so that it does not make sense to
        // check the following thing continuously.
        HTMLEditUtils::IsBRElementFollowedByBlockBoundary(
            static_cast<HTMLBRElement&>(*previousEditableContent))) &&
       !HTMLEditUtils::IsBlockElement(*previousEditableContent,
                                      aBlockInlineCheck);
       previousEditableContent =
           HTMLEditUtils::GetPreviousLeafContentOrPreviousBlockElement(
               point,
               {LeafNodeOption::IgnoreNonEditableNode,
                LeafNodeOption::TreatChildBlockAsLeafNode},
               aBlockInlineCheck, &aAncestorLimiter)) {
    EditorDOMPoint atLastPreformattedNewLine =
        HTMLEditUtils::GetPreviousPreformattedNewLineInTextNode<EditorDOMPoint>(
            EditorRawDOMPoint::AtEndOf(*previousEditableContent));
    if (atLastPreformattedNewLine.IsSet()) {
      return atLastPreformattedNewLine.NextPoint();
    }
    point.Set(previousEditableContent);
  }

  // Finding the real start for this point unless current line starts after
  // <br> element.  Look up the tree for as long as we are the first node in
  // the container (typically, start of nearest block ancestor), and as long
  // as we haven't hit the body node.
  for (nsIContent* nearContent =
           HTMLEditUtils::GetPreviousLeafContentOrPreviousBlockElement(
               point,
               {LeafNodeOption::IgnoreNonEditableNode,
                LeafNodeOption::TreatChildBlockAsLeafNode},
               aBlockInlineCheck, &aAncestorLimiter);
       !nearContent && !point.IsContainerHTMLElement(nsGkAtoms::body) &&
       point.GetContainerParent();
       nearContent =
           HTMLEditUtils::GetPreviousLeafContentOrPreviousBlockElement(
               point,
               {LeafNodeOption::IgnoreNonEditableNode,
                LeafNodeOption::TreatChildBlockAsLeafNode},
               aBlockInlineCheck, &aAncestorLimiter)) {
    // Don't keep looking up if we have found a blockquote element to act on
    // when we handle outdent.
    // XXX Sounds like this is hacky.  If possible, it should be check in
    //     outdent handler for consistency between edit sub-actions.
    //     We should check Chromium's behavior of outdent when Selection
    //     starts from `<blockquote>` and starts from first child of
    //     `<blockquote>`.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_gpfc_outdent_bq(
            aEditSubAction == EditSubAction::eOutdent ? 1 : 0,
            point.IsContainerHTMLElement(nsGkAtoms::blockquote) ? 1 : 0) != 0) {
#else
    if (aEditSubAction == EditSubAction::eOutdent &&
        point.IsContainerHTMLElement(nsGkAtoms::blockquote)) {
#endif
      break;
    }

    // Don't walk past the editable section. Note that we need to check
    // before walking up to a parent because we need to return the parent
    // object, so the parent itself might not be in the editable area, but
    // it's OK if we're not performing a block-level action.
    bool blockLevelAction =
        aEditSubAction == EditSubAction::eIndent ||
        aEditSubAction == EditSubAction::eOutdent ||
        aEditSubAction == EditSubAction::eSetOrClearAlignment ||
        aEditSubAction == EditSubAction::eCreateOrRemoveBlock ||
        aEditSubAction == EditSubAction::eFormatBlockForHTMLCommand;
    // XXX So, does this check whether the container is removable or not? It
    //     seems that here can be rewritten as obviously what here tries to
    //     check.
    if (!point.GetContainerParent()->IsInclusiveDescendantOf(
            &aAncestorLimiter) &&
        (blockLevelAction ||
         !point.GetContainer()->IsInclusiveDescendantOf(&aAncestorLimiter))) {
      break;
    }

    // If we're formatting a block, we should reformat first ancestor format
    // block.
    if (aEditSubAction == EditSubAction::eFormatBlockForHTMLCommand &&
        point.IsContainerElement() &&
        HTMLEditUtils::IsFormatElementForFormatBlockCommand(
            *point.ContainerAs<Element>())) {
      point.Set(point.GetContainer());
      break;
    }

    point.Set(point.GetContainer());
  }
  return point;
}

/**
 * Get the point after the following line break or the block which breaks the
 * line containing aPointInLine.
 *
 * @return              If the line ends with a visible `<br>` element, returns
 *                      the point after the `<br>` element.
 *                      If the line ends with a preformatted linefeed, returns
 *                      the point after the linefeed unless it's an invisible
 *                      line break immediately before a block boundary.
 *                      If the line ends with a block boundary, returns the
 *                      point of the block.
 */
MOZ_NEVER_INLINE_DEBUG static EditorDOMPoint
GetPointAfterFollowingLineBreakOrAtFollowingHTMLBlock(
    const EditorDOMPoint& aPointInLine, EditSubAction aEditSubAction,
    BlockInlineCheck aBlockInlineCheck, const Element& aAncestorLimiter) {
  // FYI: This was moved from
  // https://searchfox.org/mozilla-central/rev/3419858c997f422e3e70020a46baae7f0ec6dacc/editor/libeditor/HTMLEditSubActionHandler.cpp#6541

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_acra_gpaf_not_set(aPointInLine.IsSet() ? 1 : 0) !=
                 0)) {
#else
  if (NS_WARN_IF(!aPointInLine.IsSet())) {
#endif
    return EditorDOMPoint();
  }

  EditorDOMPoint point(aPointInLine);
  // Start scanning from the container node if aPoint is in a text node.
  // XXX Perhaps, IsInDataNode() must be expected.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_gpaf_is_text(point.IsInTextNode() ? 1 : 0) != 0) {
    if (NS_WARN_IF(fb_widget_acra_gpaf_no_parent(
                       point.GetContainer()->GetParentNode() ? 1 : 0) != 0)) {
#else
  if (point.IsInTextNode()) {
    if (NS_WARN_IF(!point.GetContainer()->GetParentNode())) {
#endif
      // Okay, can't promote any further
      // XXX Why don't we return end of the text node?
      return point;
    }
    EditorDOMPoint atNextPreformattedNewLine =
        HTMLEditUtils::GetInclusiveNextPreformattedNewLineInTextNode<
            EditorDOMPoint>(point);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_gpaf_has_nl(atNextPreformattedNewLine.IsSet() ? 1 : 0) !=
        0) {
#else
    if (atNextPreformattedNewLine.IsSet()) {
#endif
      // If the linefeed is last character of the text node, it may be
      // invisible if it's immediately before a block boundary.  In such
      // case, we should return the block boundary.
      Element* maybeNonEditableBlockElement = nullptr;
      if (HTMLEditUtils::IsPreformattedLineBreakFollowedByBlockBoundary(
              atNextPreformattedNewLine,
              HTMLEditUtils::SkipWhiteSpaceStyleCheck::Yes, nullptr,
              &maybeNonEditableBlockElement) &&
          maybeNonEditableBlockElement) {
        // If the block is a parent of the editing host, let's return end
        // of editing host.
        if (maybeNonEditableBlockElement == &aAncestorLimiter ||
            !maybeNonEditableBlockElement->IsInclusiveDescendantOf(
                &aAncestorLimiter)) {
          return EditorDOMPoint::AtEndOf(aAncestorLimiter);
        }
        // If it's invisible because of parent block boundary, return end
        // of the block.  Otherwise, i.e., it's followed by a child block,
        // returns the point of the child block.
        if (atNextPreformattedNewLine.ContainerAs<Text>()
                ->IsInclusiveDescendantOf(maybeNonEditableBlockElement)) {
          return EditorDOMPoint::AtEndOf(*maybeNonEditableBlockElement);
        }
        return EditorDOMPoint(maybeNonEditableBlockElement);
      }
      // Otherwise, return the point after the preformatted linefeed.
      return atNextPreformattedNewLine.NextPoint();
    }
    // want to be after the text node
    point.SetAfter(point.GetContainer());
    NS_WARNING_ASSERTION(point.IsSet(), "Failed to set to after the text node");
  }

  // Look ahead through any further inline nodes that aren't across a <br> from
  // us, and that are enclosed in the same block.
  // XXX Currently, we stop block-extending when finding visible <br> element.
  //     This might be different from "block-extend" of execCommand spec.
  //     However, the spec is really unclear.
  // XXX Probably, scanning only editable nodes is wrong for
  //     EditSubAction::eCreateOrRemoveBlock and
  //     EditSubAction::eFormatBlockForHTMLCommand because it might be better to
  //     wrap existing inline elements even if it's non-editable.  For example,
  //     following examples with insertParagraph causes different result:
  //     * <div contenteditable>foo[]<b contenteditable="false">bar</b></div>
  //     * <div contenteditable>foo[]<b>bar</b></div>
  //     * <div contenteditable>foo[]<b contenteditable="false">bar</b>baz</div>
  //     Only in the first case, after the caret position isn't wrapped with
  //     new <div> element.
  for (nsIContent* nextEditableContent =
           HTMLEditUtils::GetNextLeafContentOrNextBlockElement(
               point,
               {LeafNodeOption::IgnoreNonEditableNode,
                LeafNodeOption::TreatChildBlockAsLeafNode},
               aBlockInlineCheck, &aAncestorLimiter);
       nextEditableContent &&
       !HTMLEditUtils::IsBlockElement(*nextEditableContent,
                                      aBlockInlineCheck) &&
       nextEditableContent->GetParent();
       nextEditableContent =
           HTMLEditUtils::GetNextLeafContentOrNextBlockElement(
               point,
               {LeafNodeOption::IgnoreNonEditableNode,
                LeafNodeOption::TreatChildBlockAsLeafNode},
               aBlockInlineCheck, &aAncestorLimiter)) {
    EditorDOMPoint atFirstPreformattedNewLine =
        HTMLEditUtils::GetInclusiveNextPreformattedNewLineInTextNode<
            EditorDOMPoint>(EditorRawDOMPoint(nextEditableContent, 0));
    if (atFirstPreformattedNewLine.IsSet()) {
      // If the linefeed is last character of the text node, it may be
      // invisible if it's immediately before a block boundary.  In such
      // case, we should return the block boundary.
      Element* maybeNonEditableBlockElement = nullptr;
      if (HTMLEditUtils::IsPreformattedLineBreakFollowedByBlockBoundary(
              atFirstPreformattedNewLine,
              HTMLEditUtils::SkipWhiteSpaceStyleCheck::Yes, nullptr,
              &maybeNonEditableBlockElement) &&
          maybeNonEditableBlockElement) {
        // If the block is a parent of the editing host, let's return end
        // of editing host.
        if (maybeNonEditableBlockElement == &aAncestorLimiter ||
            !maybeNonEditableBlockElement->IsInclusiveDescendantOf(
                &aAncestorLimiter)) {
          return EditorDOMPoint::AtEndOf(aAncestorLimiter);
        }
        // If it's invisible because of parent block boundary, return end
        // of the block.  Otherwise, i.e., it's followed by a child block,
        // returns the point of the child block.
        if (atFirstPreformattedNewLine.ContainerAs<Text>()
                ->IsInclusiveDescendantOf(maybeNonEditableBlockElement)) {
          return EditorDOMPoint::AtEndOf(*maybeNonEditableBlockElement);
        }
        return EditorDOMPoint(maybeNonEditableBlockElement);
      }
      // Otherwise, return the point after the preformatted linefeed.
      return atFirstPreformattedNewLine.NextPoint();
    }
    point.SetAfter(nextEditableContent);
    if (NS_WARN_IF(!point.IsSet())) {
      break;
    }
    if (HTMLBRElement* const nextBRElement =
            HTMLBRElement::FromNode(*nextEditableContent)) {
      if (!HTMLEditUtils::IsBRElementFollowedByBlockBoundary(*nextBRElement)) {
        break;
      }
    }
  }

  // Finding the real end for this point unless current line ends with a <br>
  // element.  Look up the tree for as long as we are the last node in the
  // container (typically, block node), and as long as we haven't hit the body
  // node.
  for (nsIContent* nearContent =
           HTMLEditUtils::GetNextLeafContentOrNextBlockElement(
               point,
               {LeafNodeOption::IgnoreNonEditableNode,
                LeafNodeOption::TreatChildBlockAsLeafNode},
               aBlockInlineCheck, &aAncestorLimiter);
       !nearContent && !point.IsContainerHTMLElement(nsGkAtoms::body) &&
       point.GetContainerParent();
       nearContent = HTMLEditUtils::GetNextLeafContentOrNextBlockElement(
           point,
           {LeafNodeOption::IgnoreNonEditableNode,
            LeafNodeOption::TreatChildBlockAsLeafNode},
           aBlockInlineCheck, &aAncestorLimiter)) {
    // Don't walk past the editable section. Note that we need to check before
    // walking up to a parent because we need to return the parent object, so
    // the parent itself might not be in the editable area, but it's OK.
    // XXX Maybe returning parent of editing host is really error prone since
    //     everybody need to check whether the end point is in editing host
    //     when they touch there.
    if (!point.GetContainer()->IsInclusiveDescendantOf(&aAncestorLimiter) &&
        !point.GetContainerParent()->IsInclusiveDescendantOf(
            &aAncestorLimiter)) {
      break;
    }

    // If we're formatting a block, we should reformat first ancestor format
    // block.
    if (aEditSubAction == EditSubAction::eFormatBlockForHTMLCommand &&
        point.IsContainerElement() &&
        HTMLEditUtils::IsFormatElementForFormatBlockCommand(
            *point.ContainerAs<Element>())) {
      point.SetAfter(point.GetContainer());
      break;
    }

    point.SetAfter(point.GetContainer());
    if (NS_WARN_IF(!point.IsSet())) {
      break;
    }
  }
  return point;
}

void AutoClonedRangeArray::ExtendRangesToWrapLines(
    EditSubAction aEditSubAction, BlockInlineCheck aBlockInlineCheck,
    const Element& aAncestorLimiter) {
  // FYI: This is originated in
  // https://searchfox.org/mozilla-central/rev/1739f1301d658c9bff544a0a095ab11fca2e549d/editor/libeditor/HTMLEditSubActionHandler.cpp#6712

  bool removeSomeRanges = false;
  for (const OwningNonNull<dom::Range>& range : mRanges) {
    // Remove non-positioned ranges.
#ifdef MOZ_FIREBLOOD_GECKO
    if (MOZ_UNLIKELY(
            fb_widget_acra_ertw_not_pos(range->IsPositioned() ? 1 : 0) != 0)) {
#else
    if (MOZ_UNLIKELY(!range->IsPositioned())) {
#endif
      removeSomeRanges = true;
      continue;
    }
    // If the range is native anonymous subtrees, we must meet a bug of
    // `Selection` so that we need to hack here.
#ifdef MOZ_FIREBLOOD_GECKO
    if (MOZ_UNLIKELY(fb_widget_acra_ertw_in_nas(
                         range->GetStartContainer()->IsInNativeAnonymousSubtree()
                             ? 1
                             : 0,
                         range->GetEndContainer()->IsInNativeAnonymousSubtree()
                             ? 1
                             : 0) != 0)) {
#else
    if (MOZ_UNLIKELY(range->GetStartContainer()->IsInNativeAnonymousSubtree() ||
                     range->GetEndContainer()->IsInNativeAnonymousSubtree())) {
#endif
      EditorRawDOMRange rawRange(range);
      if (!rawRange.EnsureNotInNativeAnonymousSubtree()) {
        range->Reset();
        removeSomeRanges = true;
        continue;
      }
      if (NS_FAILED(
              range->SetStartAndEnd(rawRange.StartRef().ToRawRangeBoundary(),
                                    rawRange.EndRef().ToRawRangeBoundary())) ||
          MOZ_UNLIKELY(!range->IsPositioned())) {
        range->Reset();
        removeSomeRanges = true;
        continue;
      }
    }
    // Finally, extend the range.
    if (NS_FAILED(ExtendRangeToWrapStartAndEndLinesContainingBoundaries(
            range, aEditSubAction, aBlockInlineCheck, aAncestorLimiter))) {
      // If we failed to extend the range, we should use the original range
      // as-is unless the range is broken at setting the range.
      if (NS_WARN_IF(!range->IsPositioned())) {
        removeSomeRanges = true;
      }
    }
  }
  if (removeSomeRanges) {
    for (const size_t i : Reversed(IntegerRange(mRanges.Length()))) {
      if (!mRanges[i]->IsPositioned()) {
        mRanges.RemoveElementAt(i);
      }
    }
    if (!mAnchorFocusRange || !mAnchorFocusRange->IsPositioned()) {
      if (mRanges.IsEmpty()) {
        mAnchorFocusRange = nullptr;
      } else {
        mAnchorFocusRange = mRanges.LastElement();
      }
    }
  }
}

// static
nsresult
AutoClonedRangeArray::ExtendRangeToWrapStartAndEndLinesContainingBoundaries(
    dom::Range& aRange, EditSubAction aEditSubAction,
    BlockInlineCheck aBlockInlineCheck, const Element& aEditingHost) {
  MOZ_DIAGNOSTIC_ASSERT(
      !EditorRawDOMPoint(aRange.StartRef()).IsInNativeAnonymousSubtree());
  MOZ_DIAGNOSTIC_ASSERT(
      !EditorRawDOMPoint(aRange.EndRef()).IsInNativeAnonymousSubtree());

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_acra_erws_not_pos(aRange.IsPositioned() ? 1 : 0) !=
                 0)) {
#else
  if (NS_WARN_IF(!aRange.IsPositioned())) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  EditorDOMPoint startPoint(aRange.StartRef()), endPoint(aRange.EndRef());

  // If we're joining blocks, we call this for selecting a line to move.
  // Therefore, we don't want to select the ancestor blocks in this case
  // even if they are empty.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_erws_not_merge(
          aEditSubAction == EditSubAction::eMergeBlockContents ? 1 : 0) != 0) {
#else
  if (aEditSubAction != EditSubAction::eMergeBlockContents) {
#endif
    AutoClonedRangeArray::
        UpdatePointsToSelectAllChildrenIfCollapsedInEmptyBlockElement(
            startPoint, endPoint, aEditingHost);
  }

  // Make a new adjusted range to represent the appropriate block content.
  // This is tricky.  The basic idea is to push out the range endpoints to
  // truly enclose the blocks that we will affect.

  // Make sure that the new range ends up to be in the editable section.
  // XXX Looks like that this check wastes the time.  Perhaps, we should
  //     implement a method which checks both two DOM points in the editor
  //     root.

  startPoint =
      GetPointAtFirstContentOfLineOrParentHTMLBlockIfFirstContentOfBlock(
          startPoint, aEditSubAction, aBlockInlineCheck, aEditingHost);
  // XXX GetPointAtFirstContentOfLineOrParentBlockIfFirstContentOfBlock() may
  //     return point of editing host.  Perhaps, we should change it and stop
  //     checking it here since this check may be expensive.
  // XXX If the container is an element in the editing host but it points end of
  //     the container, this returns nullptr.  Is it intentional?
  if (!startPoint.GetChildOrContainerIfDataNode() ||
      !startPoint.GetChildOrContainerIfDataNode()->IsInclusiveDescendantOf(
          &aEditingHost)) {
    return NS_ERROR_FAILURE;
  }
  endPoint = GetPointAfterFollowingLineBreakOrAtFollowingHTMLBlock(
      endPoint, aEditSubAction, aBlockInlineCheck, aEditingHost);
  const EditorDOMPoint lastRawPoint =
      endPoint.IsStartOfContainer() ? endPoint : endPoint.PreviousPoint();
  // XXX GetPointAfterFollowingLineBreakOrAtFollowingBlock() may return point of
  //     editing host.  Perhaps, we should change it and stop checking it here
  //     since this check may be expensive.
  // XXX If the container is an element in the editing host but it points end of
  //     the container, this returns nullptr.  Is it intentional?
  if (!lastRawPoint.GetChildOrContainerIfDataNode() ||
      !lastRawPoint.GetChildOrContainerIfDataNode()->IsInclusiveDescendantOf(
          &aEditingHost)) {
    return NS_ERROR_FAILURE;
  }

  nsresult rv = aRange.SetStartAndEnd(startPoint.ToRawRangeBoundary(),
                                      endPoint.ToRawRangeBoundary());
  if (NS_FAILED(rv)) {
    return NS_ERROR_FAILURE;
  }
  return NS_OK;
}

Result<EditorDOMPoint, nsresult> AutoClonedRangeArray::
    SplitTextAtEndBoundariesAndInlineAncestorsAtBothBoundaries(
        HTMLEditor& aHTMLEditor, BlockInlineCheck aBlockInlineCheck,
        const Element& aEditingHost,
        const nsIContent* aAncestorLimiter /* = nullptr */) {
  // FYI: The following code is originated in
  // https://searchfox.org/mozilla-central/rev/c8e15e17bc6fd28f558c395c948a6251b38774ff/editor/libeditor/HTMLEditSubActionHandler.cpp#6971

  // Split text nodes. This is necessary, since given ranges may end in text
  // nodes in case where part of a pre-formatted elements needs to be moved.
  EditorDOMPoint pointToPutCaret;
  IgnoredErrorResult ignoredError;
  for (const OwningNonNull<dom::Range>& range : mRanges) {
    EditorDOMPoint atEnd(range->EndRef());
#ifdef MOZ_FIREBLOOD_GECKO
    if (NS_WARN_IF(!atEnd.IsSet()) ||
        fb_widget_acra_steb_skip(
            atEnd.IsSet() ? 1 : 0, atEnd.IsInTextNode() ? 1 : 0,
            atEnd.GetContainer() == aAncestorLimiter ? 1 : 0) != 0) {
#else
    if (NS_WARN_IF(!atEnd.IsSet()) || !atEnd.IsInTextNode() ||
        atEnd.GetContainer() == aAncestorLimiter) {
#endif
      continue;
    }

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_steb_mid_text(atEnd.IsStartOfContainer() ? 1 : 0,
                                     atEnd.IsEndOfContainer() ? 1 : 0) != 0) {
#else
    if (!atEnd.IsStartOfContainer() && !atEnd.IsEndOfContainer()) {
#endif
      // Split the text node.
      Result<SplitNodeResult, nsresult> splitAtEndResult =
          aHTMLEditor.SplitNodeWithTransaction(atEnd);
      if (MOZ_UNLIKELY(splitAtEndResult.isErr())) {
        NS_WARNING("HTMLEditor::SplitNodeWithTransaction() failed");
        return splitAtEndResult.propagateErr();
      }
      SplitNodeResult unwrappedSplitAtEndResult = splitAtEndResult.unwrap();
      unwrappedSplitAtEndResult.MoveCaretPointTo(
          pointToPutCaret, {SuggestCaret::OnlyIfHasSuggestion});

      // Correct the range.
      // The new end parent becomes the parent node of the text.
      MOZ_ASSERT(!range->IsInAnySelection());
      range->SetEnd(unwrappedSplitAtEndResult.AtNextContent<EditorRawDOMPoint>()
                        .ToRawRangeBoundary(),
                    ignoredError);
      NS_WARNING_ASSERTION(!ignoredError.Failed(),
                           "Range::SetEnd() failed, but ignored");
      ignoredError.SuppressException();
    }
  }

  // FYI: The following code is originated in
  // https://searchfox.org/mozilla-central/rev/c8e15e17bc6fd28f558c395c948a6251b38774ff/editor/libeditor/HTMLEditSubActionHandler.cpp#7023
  AutoTArray<OwningNonNull<RangeItem>, 8> rangeItemArray;
  rangeItemArray.AppendElements(mRanges.Length());

  // First register ranges for special editor gravity
  Maybe<size_t> anchorFocusRangeIndex;
  for (const size_t index : IntegerRange(rangeItemArray.Length())) {
    rangeItemArray[index] = new RangeItem();
    rangeItemArray[index]->StoreRange(*mRanges[index]);
    aHTMLEditor.RangeUpdaterRef().RegisterRangeItem(*rangeItemArray[index]);
    if (mRanges[index] == mAnchorFocusRange) {
      anchorFocusRangeIndex = Some(index);
    }
  }
  // TODO: We should keep the array, and just update the ranges.
  mRanges.Clear();
  mAnchorFocusRange = nullptr;
  // Now bust up inlines.
  nsresult rv = NS_OK;
  for (const OwningNonNull<RangeItem>& item : Reversed(rangeItemArray)) {
    // MOZ_KnownLive because 'rangeItemArray' is guaranteed to keep it alive.
    Result<EditorDOMPoint, nsresult> splitParentsResult =
        aHTMLEditor.SplitInlineAncestorsAtRangeBoundaries(
            MOZ_KnownLive(*item), aBlockInlineCheck, aEditingHost,
            aAncestorLimiter);
    if (MOZ_UNLIKELY(splitParentsResult.isErr())) {
      NS_WARNING("HTMLEditor::SplitInlineAncestorsAtRangeBoundaries() failed");
      rv = splitParentsResult.unwrapErr();
      break;
    }
    if (splitParentsResult.inspect().IsSet()) {
      pointToPutCaret = splitParentsResult.unwrap();
    }
  }
  // Then unregister the ranges
  for (const size_t index : IntegerRange(rangeItemArray.Length())) {
    aHTMLEditor.RangeUpdaterRef().DropRangeItem(rangeItemArray[index]);
    RefPtr<dom::Range> range = rangeItemArray[index]->GetRange();
    if (range && range->IsPositioned()) {
      if (anchorFocusRangeIndex.isSome() && index == *anchorFocusRangeIndex) {
        mAnchorFocusRange = range;
      }
      mRanges.AppendElement(std::move(range));
    }
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_steb_no_anchor(mAnchorFocusRange ? 1 : 0,
                                    mRanges.IsEmpty() ? 1 : 0) != 0) {
#else
  if (!mAnchorFocusRange && !mRanges.IsEmpty()) {
#endif
    mAnchorFocusRange = mRanges.LastElement();
  }

  // XXX Why do we ignore the other errors here??
  if (NS_WARN_IF(rv == NS_ERROR_EDITOR_DESTROYED)) {
    return Err(NS_ERROR_EDITOR_DESTROYED);
  }
  return pointToPutCaret;
}

nsresult AutoClonedRangeArray::CollectEditTargetNodes(
    const HTMLEditor& aHTMLEditor,
    nsTArray<OwningNonNull<nsIContent>>& aOutArrayOfContents,
    EditSubAction aEditSubAction,
    CollectNonEditableNodes aCollectNonEditableNodes) const {
  MOZ_ASSERT(aHTMLEditor.IsEditActionDataAvailable());

  // FYI: This was moved from
  // https://searchfox.org/mozilla-central/rev/4bce7d85ba4796dd03c5dcc7cfe8eee0e4c07b3b/editor/libeditor/HTMLEditSubActionHandler.cpp#7060

  // Gather up a list of all the nodes
  for (const OwningNonNull<dom::Range>& range : mRanges) {
    DOMSubtreeIterator iter;
    nsresult rv = iter.Init(*range);
    if (NS_FAILED(rv)) {
      NS_WARNING("DOMSubtreeIterator::Init() failed");
      return rv;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_cetn_empty_out(aOutArrayOfContents.IsEmpty() ? 1 : 0) !=
        0) {
#else
    if (aOutArrayOfContents.IsEmpty()) {
#endif
      iter.AppendAllNodesToArray(aOutArrayOfContents);
    } else {
      AutoTArray<OwningNonNull<nsIContent>, 24> arrayOfTopChildren;
      iter.AppendNodesToArray(
          +[](nsINode& aNode, void* aArray) -> bool {
            MOZ_ASSERT(aArray);
            return !static_cast<nsTArray<OwningNonNull<nsIContent>>*>(aArray)
                        ->Contains(&aNode);
          },
          arrayOfTopChildren, &aOutArrayOfContents);
      aOutArrayOfContents.AppendElements(std::move(arrayOfTopChildren));
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_cetn_no_non_ed(
            aCollectNonEditableNodes == CollectNonEditableNodes::No ? 1 : 0) !=
        0) {
#else
    if (aCollectNonEditableNodes == CollectNonEditableNodes::No) {
#endif
      for (const size_t i :
           Reversed(IntegerRange(aOutArrayOfContents.Length()))) {
        if (!EditorUtils::IsEditableContent(aOutArrayOfContents[i],
                                            EditorUtils::EditorType::HTML)) {
          aOutArrayOfContents.RemoveElementAt(i);
        }
      }
    }
  }

  switch (aEditSubAction) {
    case EditSubAction::eCreateOrRemoveBlock:
    case EditSubAction::eFormatBlockForHTMLCommand: {
      // Certain operations should not act on li's and td's, but rather inside
      // them.  Alter the list as needed.
      CollectChildrenOptions options = {
          CollectChildrenOption::CollectListChildren,
          CollectChildrenOption::CollectTableChildren};
      if (aCollectNonEditableNodes == CollectNonEditableNodes::No) {
        options += CollectChildrenOption::IgnoreNonEditableChildren;
      }
      if (aEditSubAction == EditSubAction::eCreateOrRemoveBlock) {
        for (const size_t index :
             Reversed(IntegerRange(aOutArrayOfContents.Length()))) {
          const OwningNonNull<nsIContent> content = aOutArrayOfContents[index];
          if (HTMLEditUtils::IsListItemElement(*content)) {
            aOutArrayOfContents.RemoveElementAt(index);
            HTMLEditUtils::CollectChildren(*content, aOutArrayOfContents, index,
                                           options);
          }
        }
      } else {
        // <dd> and <dt> are format blocks.  Therefore, we should not handle
        // their children directly.  They should be replaced with new format
        // block.
        MOZ_ASSERT(
            HTMLEditUtils::IsFormatTagForFormatBlockCommand(*nsGkAtoms::dt));
        MOZ_ASSERT(
            HTMLEditUtils::IsFormatTagForFormatBlockCommand(*nsGkAtoms::dd));
        for (const size_t index :
             Reversed(IntegerRange(aOutArrayOfContents.Length()))) {
          const OwningNonNull<nsIContent> content = aOutArrayOfContents[index];
          MOZ_ASSERT_IF(HTMLEditUtils::IsListItemElement(*content),
                        content->IsAnyOfHTMLElements(
                            nsGkAtoms::dd, nsGkAtoms::dt, nsGkAtoms::li));
          if (content->IsHTMLElement(nsGkAtoms::li)) {
            aOutArrayOfContents.RemoveElementAt(index);
            HTMLEditUtils::CollectChildren(*content, aOutArrayOfContents, index,
                                           options);
          }
        }
      }
      // Empty text node shouldn't be selected if unnecessary
      for (const size_t index :
           Reversed(IntegerRange(aOutArrayOfContents.Length()))) {
        if (const Text* text = aOutArrayOfContents[index]->GetAsText()) {
          // Don't select empty text except to empty block
          if (!HTMLEditUtils::IsVisibleTextNode(
                  *text, HTMLEditUtils::TreatInvisibleLineBreakAs::Visible)) {
            aOutArrayOfContents.RemoveElementAt(index);
          }
        }
      }
      break;
    }
    case EditSubAction::eCreateOrChangeList: {
      // XXX aCollectNonEditableNodes is ignored here.  Maybe a bug.
      CollectChildrenOptions options = {
          CollectChildrenOption::CollectTableChildren};
      for (const size_t index :
           Reversed(IntegerRange(aOutArrayOfContents.Length()))) {
        // Scan for table elements.  If we find table elements other than
        // table, replace it with a list of any editable non-table content
        // because if a selection range starts from end in a table-cell and
        // ends at or starts from outside the `<table>`, we need to make
        // lists in each selected table-cells.
        const OwningNonNull<nsIContent> content = aOutArrayOfContents[index];
        if (HTMLEditUtils::IsAnyTableElementExceptTableElementAndColumElement(
                content)) {
          aOutArrayOfContents.RemoveElementAt(index);
          HTMLEditUtils::CollectChildren(content, aOutArrayOfContents, index,
                                         options);
        }
      }
      // If there is only one node in the array, and it is a `<div>`,
      // `<blockquote>` or a list element, then look inside of it until we
      // find inner list or content.
      if (aOutArrayOfContents.Length() != 1) {
        break;
      }
      Element* const deepestDivBlockquoteOrListElement =
          HTMLEditUtils::GetInclusiveDeepestFirstChildWhichHasOneChild(
              aOutArrayOfContents[0], {LeafNodeOption::IgnoreNonEditableNode},
              BlockInlineCheck::Auto, nsGkAtoms::div, nsGkAtoms::blockquote,
              nsGkAtoms::ul, nsGkAtoms::ol, nsGkAtoms::dl);
      if (!deepestDivBlockquoteOrListElement) {
        break;
      }
      if (deepestDivBlockquoteOrListElement->IsAnyOfHTMLElements(
              nsGkAtoms::div, nsGkAtoms::blockquote)) {
        aOutArrayOfContents.Clear();
        // XXX Before we're called, non-editable nodes are ignored.  However,
        //     we may append non-editable nodes here.
        HTMLEditUtils::CollectChildren(*deepestDivBlockquoteOrListElement,
                                       aOutArrayOfContents, 0, {});
        break;
      }
      aOutArrayOfContents.ReplaceElementAt(
          0, OwningNonNull<nsIContent>(*deepestDivBlockquoteOrListElement));
      break;
    }
    case EditSubAction::eOutdent:
    case EditSubAction::eIndent:
    case EditSubAction::eSetPositionToAbsolute: {
      // Indent/outdent already do something special for list items, but we
      // still need to make sure we don't act on table elements
      CollectChildrenOptions options = {
          CollectChildrenOption::CollectListChildren,
          CollectChildrenOption::CollectTableChildren};
      if (aCollectNonEditableNodes == CollectNonEditableNodes::No) {
        options += CollectChildrenOption::IgnoreNonEditableChildren;
      }
      for (const size_t index :
           Reversed(IntegerRange(aOutArrayOfContents.Length()))) {
        const OwningNonNull<nsIContent> content = aOutArrayOfContents[index];
        if (HTMLEditUtils::IsAnyTableElementExceptTableElementAndColumElement(
                content)) {
          aOutArrayOfContents.RemoveElementAt(index);
          HTMLEditUtils::CollectChildren(*content, aOutArrayOfContents, index,
                                         options);
        }
      }
      break;
    }
    default:
      break;
  }

  // Outdent should look inside of divs.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_cetn_outdent_no_css(
          aEditSubAction == EditSubAction::eOutdent ? 1 : 0,
          aHTMLEditor.IsCSSEnabled() ? 1 : 0) != 0) {
#else
  if (aEditSubAction == EditSubAction::eOutdent &&
      !aHTMLEditor.IsCSSEnabled()) {
#endif
    CollectChildrenOptions options = {};
    if (aCollectNonEditableNodes == CollectNonEditableNodes::No) {
      options += CollectChildrenOption::IgnoreNonEditableChildren;
    }
    for (const size_t index :
         Reversed(IntegerRange(aOutArrayOfContents.Length()))) {
      OwningNonNull<nsIContent> content = aOutArrayOfContents[index];
      if (content->IsHTMLElement(nsGkAtoms::div)) {
        aOutArrayOfContents.RemoveElementAt(index);
        HTMLEditUtils::CollectChildren(*content, aOutArrayOfContents, index,
                                       options);
      }
    }
  }

  return NS_OK;
}

Element* AutoClonedRangeArray::GetClosestAncestorAnyListElementOfRange() const {
  for (const OwningNonNull<dom::Range>& range : mRanges) {
    nsINode* commonAncestorNode = range->GetClosestCommonInclusiveAncestor();
    if (MOZ_UNLIKELY(!commonAncestorNode)) {
      continue;
    }
    for (Element* const element :
         commonAncestorNode->InclusiveAncestorsOfType<Element>()) {
      if (HTMLEditUtils::IsListElement(*element)) {
        return element;
      }
    }
  }
  return nullptr;
}

void AutoClonedRangeArray::RemoveCollapsedRanges(
    PreservePrimaryRangeIfAllRangesCollapsed aPreservePrimaryRange) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_rcr_empty(mRanges.IsEmpty() ? 1 : 0) != 0) {
#else
  if (mRanges.IsEmpty()) {
#endif
    MOZ_ASSERT(!mAnchorFocusRange);
    return;
  }
  MOZ_ASSERT(mAnchorFocusRange);
  for (const auto index : Reversed(IntegerRange(mRanges.Length()))) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_rcr_collapsed(mRanges[index]->Collapsed() ? 1 : 0) !=
        0) {
#else
    if (mRanges[index]->Collapsed()) {
#endif
      mRanges.RemoveElementAt(index);
    }
  }
  if (mAnchorFocusRange->Collapsed()) {
    MOZ_ASSERT(!mRanges.Contains(mAnchorFocusRange.get()));
    if (mRanges.IsEmpty()) {
      if (aPreservePrimaryRange ==
          PreservePrimaryRangeIfAllRangesCollapsed::Yes) {
        RemoveAllRanges();
      } else {
        mRanges.AppendElement(*mAnchorFocusRange);
      }
    } else {
      mAnchorFocusRange = mRanges.LastElement();
    }
  } else {
    MOZ_ASSERT(mRanges.Contains(mAnchorFocusRange.get()));
  }
}

void AutoClonedRangeArray::ExtendRangeToContainSurroundingInvisibleWhiteSpaces(
    nsIEditor::EStripWrappers aStripWrappers) {
  const auto PointAfterLineBoundary =
      [](const WSScanResult& aPreviousThing) -> EditorRawDOMPoint {
    if (aPreviousThing.ReachedCurrentBlockBoundary()) {
      return EditorRawDOMPoint(aPreviousThing.ElementPtr(), 0u);
    }
    return aPreviousThing.PointAfterReachedContent<EditorRawDOMPoint>();
  };
  const auto PointeAtLineBoundary =
      [](const WSScanResult& aNextThing) -> EditorRawDOMPoint {
    if (aNextThing.ReachedCurrentBlockBoundary()) {
      return EditorRawDOMPoint::AtEndOf(*aNextThing.ElementPtr());
    }
    return aNextThing.PointAtReachedContent<EditorRawDOMPoint>();
  };
  for (const OwningNonNull<dom::Range>& range : mRanges) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (MOZ_UNLIKELY(
            fb_widget_acra_ercs_collapsed(range->Collapsed() ? 1 : 0) != 0)) {
#else
    if (MOZ_UNLIKELY(range->Collapsed())) {
#endif
      // Don't extend the collapsed range to do nothing for the range.
      continue;
    }
    const WSScanResult previousThing =
        WSRunScanner::ScanPreviousVisibleNodeOrBlockBoundary(
            {WSRunScanner::Option::OnlyEditableNodes},
            EditorRawDOMPoint(range->StartRef()));
    if (previousThing.ReachedLineBoundary()) {
      const EditorRawDOMPoint mostDistantNewStart =
          [&]() MOZ_NEVER_INLINE_DEBUG {
            if (aStripWrappers == nsIEditor::eStrip) {
              nsINode* const commonAncestor =
                  range->GetClosestCommonInclusiveAncestor();
              MOZ_ASSERT(commonAncestor);
              Element* const commonContainer =
                  commonAncestor->GetAsElementOrParentElement();
              if (NS_WARN_IF(!commonContainer)) {
                return EditorRawDOMPoint();
              }
              return EditorRawDOMPoint(commonContainer, 0u);
            }
            Element* const container =
                range->StartRef().GetContainer()->GetAsElementOrParentElement();
            if (NS_WARN_IF(!container)) {
              return EditorRawDOMPoint();
            }
            return EditorRawDOMPoint(container, 0u);
          }();
      const EditorRawDOMPoint afterLineBoundary =
          PointAfterLineBoundary(previousThing);
      const auto& newStart =
          [&]() MOZ_NEVER_INLINE_DEBUG -> const EditorRawDOMPoint& {
        // If the container wraps the line boundary, we can extend the range
        // to the line boundary.
        if (MOZ_UNLIKELY(!mostDistantNewStart.IsSet()) ||
            mostDistantNewStart.IsBefore(afterLineBoundary)) {
          return afterLineBoundary;
        }
        // If the container does not wrap the line boundary, we can delete
        // first content of the container.
        return mostDistantNewStart;
      }();
      const auto betterNewStart = [&]() MOZ_NEVER_INLINE_DEBUG {
        if (MOZ_UNLIKELY(!newStart.IsSet())) {
          return EditorRawDOMPoint();
        }
        MOZ_ASSERT_IF(mostDistantNewStart.IsSet(),
                      mostDistantNewStart.IsStartOfContainer());
        auto* const firstText = Text::FromNodeOrNull(
            newStart == mostDistantNewStart
                ? mostDistantNewStart.GetContainer()->GetFirstChild()
                : newStart.GetChild());
        if (!firstText) {
          return newStart;
        }
        return EditorRawDOMPoint(firstText, 0u);
      }();
      if (MOZ_LIKELY(!NS_WARN_IF(!betterNewStart.IsSet())) &&
          betterNewStart != range->StartRef()) {
        IgnoredErrorResult ignoredError;
        range->SetStart(betterNewStart.ToRawRangeBoundary(), ignoredError);
        NS_WARNING_ASSERTION(!ignoredError.Failed(),
                             "Range::SetStart() failed, but ignored");
      }
    }
    const WSScanResult nextThing =
        WSRunScanner::ScanInclusiveNextVisibleNodeOrBlockBoundary(
            {WSRunScanner::Option::OnlyEditableNodes},
            EditorRawDOMPoint(range->EndRef()));
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_ercs_not_lb(nextThing.ReachedLineBoundary() ? 1 : 0) !=
        0) {
#else
    if (!nextThing.ReachedLineBoundary()) {
#endif
      continue;
    }
    const EditorRawDOMPoint mostDistantNewEnd = [&]() MOZ_NEVER_INLINE_DEBUG {
      if (aStripWrappers == nsIEditor::eStrip) {
        nsINode* const commonAncestor =
            range->GetClosestCommonInclusiveAncestor();
        MOZ_ASSERT(commonAncestor);
        Element* const commonContainer =
            commonAncestor->GetAsElementOrParentElement();
        if (NS_WARN_IF(!commonContainer)) {
          return EditorRawDOMPoint();
        }
        return EditorRawDOMPoint::AtEndOf(*commonContainer);
      }
      Element* const container =
          range->EndRef().GetContainer()->GetAsElementOrParentElement();
      if (NS_WARN_IF(!container)) {
        return EditorRawDOMPoint();
      }
      return EditorRawDOMPoint::AtEndOf(*container);
    }();
    if (MOZ_UNLIKELY(!mostDistantNewEnd.IsSet())) {
      continue;
    }
    const EditorRawDOMPoint atLineBoundary = PointeAtLineBoundary(nextThing);
    const auto& newEnd =
        [&]() MOZ_NEVER_INLINE_DEBUG -> const EditorRawDOMPoint& {
      // If the container wraps the line boundary, we can use the boundary
      // point.
      if (atLineBoundary.IsBefore(mostDistantNewEnd)) {
        return atLineBoundary;
      }
      // If the container does not wrap the line boundary, we can delete last
      // content of the container.
      return mostDistantNewEnd;
    }();
    if (MOZ_UNLIKELY(!newEnd.IsSet())) {
      continue;
    }
    const auto betterNewEnd = [&]() MOZ_NEVER_INLINE_DEBUG {
      MOZ_ASSERT_IF(mostDistantNewEnd.IsSet(),
                    mostDistantNewEnd.IsEndOfContainer());
      auto* const lastText = Text::FromNodeOrNull(
          newEnd == mostDistantNewEnd
              ? mostDistantNewEnd.GetContainer()->GetLastChild()
              : (!newEnd.IsStartOfContainer()
                     ? newEnd.GetPreviousSiblingOfChild()
                     : nullptr));
      if (!lastText) {
        return newEnd;
      }
      return EditorRawDOMPoint::AtEndOf(*lastText);
    }();
    if (NS_WARN_IF(!betterNewEnd.IsSet()) || betterNewEnd == range->EndRef()) {
      continue;
    }
    IgnoredErrorResult ignoredError;
    range->SetEnd(betterNewEnd.ToRawRangeBoundary(), ignoredError);
    NS_WARNING_ASSERTION(!ignoredError.Failed(),
                         "Range::SetEnd() failed, but ignored");
  }
}

/******************************************************************************
 * mozilla::AutoClonedSelectionRangeArray
 *****************************************************************************/

template AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const EditorDOMRange& aRange,
    const LimitersAndCaretData& aLimitersAndCaretData);
template AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const EditorRawDOMRange& aRange,
    const LimitersAndCaretData& aLimitersAndCaretData);
template AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const EditorDOMPoint& aRange,
    const LimitersAndCaretData& aLimitersAndCaretData);
template AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const EditorRawDOMPoint& aRange,
    const LimitersAndCaretData& aLimitersAndCaretData);

AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const dom::Selection& aSelection) {
  Initialize(aSelection);
}

AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const AutoClonedSelectionRangeArray& aOther)
    : AutoClonedRangeArray(aOther),
      mLimitersAndCaretData(aOther.mLimitersAndCaretData) {}

template <typename PointType>
AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const EditorDOMRangeBase<PointType>& aRange,
    const LimitersAndCaretData& aLimitersAndCaretData)
    : mLimitersAndCaretData(aLimitersAndCaretData) {
  MOZ_ASSERT(aRange.IsPositionedAndValid());
  RefPtr<dom::Range> range = aRange.CreateRange(IgnoreErrors());
  if (NS_WARN_IF(!range) || NS_WARN_IF(!range->IsPositioned()) ||
      NS_WARN_IF(!RangeIsInLimiters(*range))) {
    return;
  }
  mRanges.AppendElement(*range);
  mAnchorFocusRange = std::move(range);
}

template <typename PT, typename CT>
AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const EditorDOMPointBase<PT, CT>& aPoint,
    const LimitersAndCaretData& aLimitersAndCaretData)
    : mLimitersAndCaretData(aLimitersAndCaretData) {
  MOZ_ASSERT(aPoint.IsSetAndValid());
  if (NS_WARN_IF(!NodeIsInLimiters(aPoint.GetContainer()))) {
    return;
  }
  RefPtr<dom::Range> range = aPoint.CreateCollapsedRange(IgnoreErrors());
  if (NS_WARN_IF(!range) || NS_WARN_IF(!range->IsPositioned())) {
    return;
  }
  mRanges.AppendElement(*range);
  mAnchorFocusRange = std::move(range);
  SetNewCaretAssociationHint(aPoint.ToRawRangeBoundary(),
                             aPoint.GetInterlinePosition());
}

AutoClonedSelectionRangeArray::AutoClonedSelectionRangeArray(
    const dom::Range& aRange, const LimitersAndCaretData& aLimitersAndCaretData)
    : mLimitersAndCaretData(aLimitersAndCaretData) {
  MOZ_ASSERT(aRange.IsPositioned());
  if (NS_WARN_IF(!RangeIsInLimiters(aRange))) {
    return;
  }
  mRanges.AppendElement(aRange.CloneRange());
  mAnchorFocusRange = mRanges[0];
}

void AutoClonedSelectionRangeArray::SetNewCaretAssociationHint(
    const RawRangeBoundary& aRawRangeBoundary,
    InterlinePosition aInternlinePosition) {
  if (aInternlinePosition == Selection::InterlinePosition::Undefined) {
    mLimitersAndCaretData.mCaretAssociationHint = ComputeCaretAssociationHint(
        mLimitersAndCaretData.mCaretAssociationHint,
        mLimitersAndCaretData.mCaretBidiLevel, aRawRangeBoundary);
  } else {
    SetInterlinePosition(aInternlinePosition);
  }
}

bool AutoClonedSelectionRangeArray::SaveAndTrackRanges(
    HTMLEditor& aHTMLEditor) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_ss_already_saved(mSavedRanges.isSome() ? 1 : 0) != 0) {
#else
  if (mSavedRanges.isSome()) {
#endif
    return false;
  }
  mSavedRanges.emplace(*this);
  aHTMLEditor.RangeUpdaterRef().RegisterSelectionState(mSavedRanges.ref());
  mTrackingHTMLEditor = &aHTMLEditor;
  return true;
}

void AutoClonedSelectionRangeArray::ClearSavedRanges() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_cs_nothing(mSavedRanges.isNothing() ? 1 : 0) != 0) {
#else
  if (mSavedRanges.isNothing()) {
#endif
    return;
  }
  OwningNonNull<HTMLEditor> htmlEditor(std::move(mTrackingHTMLEditor));
  MOZ_ASSERT(!mTrackingHTMLEditor);
  htmlEditor->RangeUpdaterRef().DropSelectionState(mSavedRanges.ref());
  mSavedRanges.reset();
}

Result<nsIEditor::EDirection, nsresult>
AutoClonedSelectionRangeArray::ExtendAnchorFocusRangeFor(
    const EditorBase& aEditorBase, nsIEditor::EDirection aDirectionAndAmount) {
  MOZ_ASSERT(aEditorBase.IsEditActionDataAvailable());
  MOZ_ASSERT(mAnchorFocusRange);
  MOZ_ASSERT(mAnchorFocusRange->IsPositioned());
  MOZ_ASSERT(mAnchorFocusRange->StartRef().IsSet());
  MOZ_ASSERT(mAnchorFocusRange->EndRef().IsSet());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_eafr_no_frame_sel(
          EditorUtils::IsFrameSelectionRequiredToExtendSelection(
              aDirectionAndAmount, *this)
              ? 1
              : 0) != 0) {
#else
  if (!EditorUtils::IsFrameSelectionRequiredToExtendSelection(
          aDirectionAndAmount, *this)) {
#endif
    return aDirectionAndAmount;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_acra_eafr_empty_ranges(mRanges.IsEmpty() ? 1 : 0) !=
                 0)) {
#else
  if (NS_WARN_IF(mRanges.IsEmpty())) {
#endif
    return Err(NS_ERROR_FAILURE);
  }

  const RefPtr<PresShell> presShell = aEditorBase.GetPresShell();
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_widget_acra_eafr_no_presshell(presShell ? 1 : 0) != 0)) {
#else
  if (NS_WARN_IF(!presShell)) {
#endif
    return Err(NS_ERROR_FAILURE);
  }

  const RefPtr<Element> editingHost =
      aEditorBase.IsHTMLEditor()
          ? aEditorBase.AsHTMLEditor()->ComputeEditingHost()
          : nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_eafr_no_host(aEditorBase.IsHTMLEditor() ? 1 : 0,
                                  editingHost ? 1 : 0) != 0) {
#else
  if (aEditorBase.IsHTMLEditor() && NS_WARN_IF(!editingHost)) {
#endif
    return Err(NS_ERROR_FAILURE);
  }

  Result<RefPtr<dom::Range>, nsresult> result(NS_ERROR_UNEXPECTED);
  const OwningNonNull<dom::Range> anchorFocusRange = *mAnchorFocusRange;
  const LimitersAndCaretData limitersAndCaretData =
      [&]() -> LimitersAndCaretData {
    if (aEditorBase.IsHTMLEditor()) {
      nsIContent* const commonAncestorContent = nsIContent::FromNodeOrNull(
          anchorFocusRange->GetClosestCommonInclusiveAncestor());
      if (commonAncestorContent) {
        Element* const anyTableElement =
            HTMLEditUtils::GetInclusiveAncestorAnyTableElement(
                *commonAncestorContent, mLimitersAndCaretData.mAncestorLimiter);
        if (anyTableElement) {
          // We shouldn't extend anchorFocusRange with crossing new any table
          // element boundary.
          LimitersAndCaretData limitInTableElement = mLimitersAndCaretData;
          limitInTableElement.mAncestorLimiter = anyTableElement;
          return limitInTableElement;
        }
      }
    }
    return mLimitersAndCaretData;
  }();
  const nsDirection rangeDirection =
      mDirection == eDirNext ? eDirNext : eDirPrevious;
  nsIEditor::EDirection directionAndAmountResult = aDirectionAndAmount;
  switch (aDirectionAndAmount) {
    case nsIEditor::eNextWord:
      result =
          nsFrameSelection::CreateRangeExtendedToNextWordBoundary<dom::Range>(
              *presShell, limitersAndCaretData, anchorFocusRange,
              rangeDirection);
      if (NS_WARN_IF(aEditorBase.Destroyed())) {
        return Err(NS_ERROR_EDITOR_DESTROYED);
      }
      if (result.isErr()) [[unlikely]] {
        // Couldn't extend the range to outside the limiter. Don't warn this
        // since the user may press Backspace or Delete at start or end of the
        // editing host or a table cell/caption element.
        return result.propagateErr();
      }
      // DeleteSelectionWithTransaction() doesn't handle these actions
      // because it's inside batching, so don't confuse it:
      directionAndAmountResult = nsIEditor::eNone;
      break;
    case nsIEditor::ePreviousWord:
      result = nsFrameSelection::CreateRangeExtendedToPreviousWordBoundary<
          dom::Range>(*presShell, limitersAndCaretData, anchorFocusRange,
                      rangeDirection);
      if (NS_WARN_IF(aEditorBase.Destroyed())) {
        return Err(NS_ERROR_EDITOR_DESTROYED);
      }
      if (result.isErr()) [[unlikely]] {
        // Couldn't extend the range to outside the limiter. Don't warn this
        // since the user may press Backspace or Delete at start or end of the
        // editing host or a table cell/caption element.
        return result.propagateErr();
      }
      // DeleteSelectionWithTransaction() doesn't handle these actions
      // because it's inside batching, so don't confuse it:
      directionAndAmountResult = nsIEditor::eNone;
      break;
    case nsIEditor::eNext:
      result =
          nsFrameSelection::CreateRangeExtendedToNextGraphemeClusterBoundary<
              dom::Range>(*presShell, limitersAndCaretData, anchorFocusRange,
                          rangeDirection);
      if (NS_WARN_IF(aEditorBase.Destroyed())) {
        return Err(NS_ERROR_EDITOR_DESTROYED);
      }
      if (result.isErr()) [[unlikely]] {
        // Couldn't extend the range to outside the limiter. Don't warn this
        // since the user may press Backspace or Delete at start or end of the
        // editing host or a table cell/caption element.
        return result.propagateErr();
      }
      // Don't set directionAndAmount to eNone (see Bug 502259)
      break;
    case nsIEditor::ePrevious: {
      // Only extend the selection where the selection is after a UTF-16
      // surrogate pair or a variation selector.
      // For other cases we don't want to do that, in order
      // to make sure that pressing backspace will only delete the last
      // typed character.
      // XXX This is odd if the previous one is a sequence for a grapheme
      //     cluster.
      const auto atStartOfSelection = GetFirstRangeStartPoint<EditorDOMPoint>();
      if (MOZ_UNLIKELY(NS_WARN_IF(!atStartOfSelection.IsSet()))) {
        return Err(NS_ERROR_FAILURE);
      }

      // node might be anonymous DIV, so we find better text node
      const EditorDOMPoint insertionPoint =
          aEditorBase.IsTextEditor()
              ? aEditorBase.AsTextEditor()->FindBetterInsertionPoint(
                    atStartOfSelection)
              : atStartOfSelection.GetPointInTextNodeIfPointingAroundTextNode<
                    EditorDOMPoint>();
      if (MOZ_UNLIKELY(!insertionPoint.IsSet())) {
        NS_WARNING(
            "EditorBase::FindBetterInsertionPoint() failed, but ignored");
        return aDirectionAndAmount;
      }

      if (!insertionPoint.IsInTextNode()) {
        return aDirectionAndAmount;
      }

      const CharacterDataBuffer* data =
          &insertionPoint.ContainerAs<Text>()->DataBuffer();
      uint32_t offset = insertionPoint.Offset();
      if (!(offset > 1 &&
            data->IsLowSurrogateFollowingHighSurrogateAt(offset - 1)) &&
          !(offset > 0 &&
            gfxFontUtils::IsVarSelector(data->CharAt(offset - 1)))) {
        return aDirectionAndAmount;
      }
      // Different from the `eNext` case, we look for character boundary.
      // I'm not sure whether this inconsistency between "Delete" and
      // "Backspace" is intentional or not.
      result = nsFrameSelection::CreateRangeExtendedToPreviousCharacterBoundary<
          dom::Range>(*presShell, limitersAndCaretData, anchorFocusRange,
                      rangeDirection);
      if (NS_WARN_IF(aEditorBase.Destroyed())) {
        return Err(NS_ERROR_EDITOR_DESTROYED);
      }
      if (result.isErr()) [[unlikely]] {
        // Couldn't extend the range to outside the limiter. Don't warn this
        // since the user may press Backspace or Delete at start or end of the
        // editing host or a table cell/caption element.
        return result.propagateErr();
      }
      break;
    }
    case nsIEditor::eToBeginningOfLine:
      result = nsFrameSelection::CreateRangeExtendedToPreviousHardLineBreak<
          dom::Range>(*presShell, limitersAndCaretData, anchorFocusRange,
                      rangeDirection);
      if (NS_WARN_IF(aEditorBase.Destroyed())) {
        return Err(NS_ERROR_EDITOR_DESTROYED);
      }
      if (result.isErr()) [[unlikely]] {
        // Couldn't extend the range to outside the limiter. Don't warn this
        // since the user may press Backspace or Delete at start or end of the
        // editing host or a table cell/caption element.
        return result.propagateErr();
      }
      directionAndAmountResult = nsIEditor::eNone;
      break;
    case nsIEditor::eToEndOfLine:
      result =
          nsFrameSelection::CreateRangeExtendedToNextHardLineBreak<dom::Range>(
              *presShell, limitersAndCaretData, anchorFocusRange,
              rangeDirection);
      if (NS_WARN_IF(aEditorBase.Destroyed())) {
        return Err(NS_ERROR_EDITOR_DESTROYED);
      }
      if (result.isErr()) [[unlikely]] {
        // Couldn't extend the range to outside the limiter. Don't warn this
        // since the user may press Backspace or Delete at start or end of the
        // editing host or a table cell/caption element.
        return result.propagateErr();
      }
      directionAndAmountResult = nsIEditor::eNext;
      break;
    default:
      return aDirectionAndAmount;
  }

  if (result.isErr()) {
    return Err(result.inspectErr());
  }
  RefPtr<dom::Range> extendedRange(result.unwrap().forget());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_eafr_no_ext(
          extendedRange ? 1 : 0,
          extendedRange ? (extendedRange->IsPositioned() ? 1 : 0) : 0) != 0) {
#else
  if (!extendedRange || NS_WARN_IF(!extendedRange->IsPositioned())) {
#endif
    NS_WARNING("Failed to extend the range, but ignored");
    return directionAndAmountResult;
  }

  // If the new range isn't editable, keep using the original range.
  if (aEditorBase.IsHTMLEditor() &&
      !AutoClonedRangeArray::IsEditableRange(*extendedRange, *editingHost)) {
    return aDirectionAndAmount;
  }

  if (NS_WARN_IF(!mLimitersAndCaretData.RangeInLimiters(*extendedRange))) {
    NS_WARNING("A range was extended to outer of selection limiter");
    return Err(NS_ERROR_FAILURE);
  }

  // Swap focus/anchor range with the extended range.
  DebugOnly<bool> found = false;
  for (OwningNonNull<dom::Range>& range : mRanges) {
    if (range == mAnchorFocusRange) {
      range = *extendedRange;
      found = true;
      break;
    }
  }
  MOZ_ASSERT(found);
  mAnchorFocusRange.swap(extendedRange);
  return directionAndAmountResult;
}

void AutoClonedSelectionRangeArray::
    MaybeExtendAnchorFocusRangeToDeleteAdjacentWhiteSpace(
        const EditorBase& aEditorBase) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_meaf_skip_pref(
          StaticPrefs::
                  editor_word_select_delete_space_after_doubleclick_selection()
              ? 1
              : 0,
          aEditorBase.IsSelectionCreatedByDoubleclick() ? 1 : 0) != 0) {
#else
  if (!StaticPrefs::
          editor_word_select_delete_space_after_doubleclick_selection() ||
      !aEditorBase.IsSelectionCreatedByDoubleclick()) {
#endif
    return;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_acra_meaf_no_range(
          mAnchorFocusRange ? 1 : 0,
          mAnchorFocusRange ? (mAnchorFocusRange->IsPositioned() ? 1 : 0) : 0,
          mAnchorFocusRange ? (mAnchorFocusRange->Collapsed() ? 1 : 0) : 0) !=
      0) {
#else
  if (!mAnchorFocusRange || !mAnchorFocusRange->IsPositioned() ||
      mAnchorFocusRange->Collapsed()) {
#endif
    return;
  }
  MOZ_ASSERT(mRanges.Length() == 1);
  MOZ_ASSERT(mRanges[0].get() == mAnchorFocusRange.get());

  const auto PreviousCharPoint =
      [&](const EditorRawDOMPoint& aPoint) -> Maybe<EditorRawDOMPoint> {
    if (aEditorBase.IsTextEditor()) {
      if (!aPoint.IsInTextNode() || aPoint.IsStartOfContainer()) {
        return Nothing();
      }
      return Some(aPoint.PreviousPoint());
    }
    const WSScanResult previousThing =
        WSRunScanner::ScanPreviousVisibleNodeOrBlockBoundary(
            {WSRunScanner::Option::OnlyEditableNodes}, aPoint);
    if (!previousThing.InVisibleOrCollapsibleCharacters() &&
        !previousThing.ReachedPreformattedLineBreak()) {
      return Nothing();
    }
    return Some(previousThing.PointAtReachedContent<EditorRawDOMPoint>());
  };
  const auto InclusiveNextCharPoint =
      [&](const EditorRawDOMPoint& aPoint) -> Maybe<EditorRawDOMPoint> {
    if (aEditorBase.IsTextEditor()) {
      if (!aPoint.IsInTextNode() || aPoint.IsEndOfContainer() ||
          aPoint.IsCharNewLine()) {
        return Nothing();
      }
      return Some(aPoint);
    }
    const WSScanResult nextThing =
        WSRunScanner::ScanInclusiveNextVisibleNodeOrBlockBoundary(
            {WSRunScanner::Option::OnlyEditableNodes}, aPoint);
    if (!nextThing.InVisibleOrCollapsibleCharacters()) {
      return Nothing();
    }
    return Some(nextThing.PointAtReachedContent<EditorRawDOMPoint>());
  };
  const auto WhiteSpaceRange =
      [&](const Maybe<EditorRawDOMPoint>& aPoint) -> Maybe<EditorRawDOMRange> {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_acra_meaf_ws_skip(
            aPoint.isNothing() ? 1 : 0,
            aPoint.isSome() ? (aPoint->IsInTextNode() ? 1 : 0) : 0,
            aPoint.isSome() ? (aPoint->IsEndOfContainer() ? 1 : 0) : 0) != 0 ||
        (!aPoint->IsCharASCIISpaceOrNBSP() &&
         aPoint->Char() != HTMLEditUtils::kFormFeed)) {
#else
    if (aPoint.isNothing() || !aPoint->IsInTextNode() ||
        aPoint->IsEndOfContainer() ||
        (!aPoint->IsCharASCIISpaceOrNBSP() &&
         aPoint->Char() != HTMLEditUtils::kFormFeed)) {
#endif
      return Nothing();
    }
    if (aEditorBase.IsTextEditor() || !aPoint->IsCharCollapsibleASCIISpace()) {
      return Some(EditorRawDOMRange(*aPoint, aPoint->NextPoint()));
    }
    auto rangeOrError = WSRunScanner::GetRangeInTextNodesToForwardDeleteFrom(
        {WSRunScanner::Option::OnlyEditableNodes},
        aPoint->To<EditorDOMPoint>());
    if (rangeOrError.isErr()) {
      NS_WARNING(
          "WSRunScanner::GetRangeInTextNodesToForwardDeleteFrom() failed");
      return Nothing();
    }
    if (!rangeOrError.inspect().IsPositioned()) {
      return Nothing();
    }
    return Some(EditorRawDOMRange(rangeOrError.inspect()));
  };

  const EditorRawDOMPoint startPoint(mAnchorFocusRange->StartRef());
  const EditorRawDOMPoint endPoint(mAnchorFocusRange->EndRef());
  const Maybe<EditorRawDOMRange> firstWhiteSpace =
      WhiteSpaceRange(InclusiveNextCharPoint(startPoint));
  const Maybe<EditorRawDOMRange> lastWhiteSpace =
      WhiteSpaceRange(PreviousCharPoint(endPoint));
  // Collapsed characters at the start of the range do not select the visible
  // space preceding them.
  if ((firstWhiteSpace && firstWhiteSpace->StartRef().IsBefore(endPoint) &&
       !firstWhiteSpace->StartRef().IsBefore(startPoint)) ||
      (lastWhiteSpace && !lastWhiteSpace->StartRef().IsBefore(startPoint))) {
    return;
  }

  if (const Maybe<EditorRawDOMRange> precedingWhiteSpace =
          WhiteSpaceRange(PreviousCharPoint(startPoint))) {
    const EditorRawDOMPoint& newStart = precedingWhiteSpace->StartRef();
    if (!mLimitersAndCaretData.NodeIsInLimiters(newStart.GetContainer())) {
      return;
    }
    IgnoredErrorResult error;
    mAnchorFocusRange->SetStart(newStart.ToRawRangeBoundary(), error);
    NS_WARNING_ASSERTION(!error.Failed(), "Range::SetStart() failed");
    return;
  }

  if (const Maybe<EditorRawDOMRange> followingWhiteSpace =
          WhiteSpaceRange(InclusiveNextCharPoint(endPoint))) {
    const EditorRawDOMPoint& newEnd = followingWhiteSpace->EndRef();
    if (!mLimitersAndCaretData.NodeIsInLimiters(newEnd.GetContainer())) {
      return;
    }
    IgnoredErrorResult error;
    mAnchorFocusRange->SetEnd(newEnd.ToRawRangeBoundary(), error);
    NS_WARNING_ASSERTION(!error.Failed(), "Range::SetEnd() failed");
  }
}

}  // namespace mozilla
