// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ExtendedSelector.h"
#include "SelectionNode.h"
#include "SelectionModel.h"

ExtendedSelector::ExtendedSelector()
{
    ITEMSVIEW_TRACE_VERBOSE(nullptr, TRACE_MSG_METH, METH_NAME, this);
}

ExtendedSelector::~ExtendedSelector()
{
    ITEMSVIEW_TRACE_VERBOSE(nullptr, TRACE_MSG_METH, METH_NAME, this);
}

void ExtendedSelector::OnInteractedAction(winrt::IndexPath const &index, bool ctrl, bool shift, winrt::ItemContainerInteractionTrigger const& interactionTrigger)
{
    ITEMSVIEW_TRACE_VERBOSE(nullptr, TRACE_MSG_METH_INT_INT, METH_NAME, this, ctrl, shift);

    auto selectionModel = GetSelectionModel();
    if (shift)
    {
        auto anchorIndex = selectionModel.AnchorIndex();
        if (anchorIndex)
        {
            selectionModel.ClearSelection();
            selectionModel.AnchorIndex(anchorIndex);
            selectionModel.SelectRangeFromAnchorTo(index);
        }
    }
    else if (ctrl)
    {
        if (IsSelected(index))
        {
            selectionModel.DeselectAt(index);
        }
        else
        {
            selectionModel.SelectAt(index);
        }
    }
    else
    {
        if (!IsSelected(index))
        {
            selectionModel.ClearSelection();
            selectionModel.SelectAt(index);
        }
        else if (interactionTrigger != winrt::ItemContainerInteractionTrigger::EnterKey)
        {
            // Enter invokes rather than selects, so it keeps the current selection for ItemInvoked handlers.
            if (selectionModel.SelectedIndices().Size() > 1)
            {
                // Deselect all other items with a single SelectionChanged notification so the clicked item
                // remains selected throughout and does not raise spurious UIA selection events.
                winrt::get_self<SelectionModel>(selectionModel)->ClearSelection(false, false);
                selectionModel.SelectAt(index);
            }
            else
            {
                // The clicked item is the only selected item: keep the selection and make it the anchor for Shift-based range selection.
                selectionModel.AnchorIndex(index);
            }
        }
    }
}

void ExtendedSelector::OnFocusedAction(winrt::IndexPath const &index, bool ctrl, bool shift)
{
    ITEMSVIEW_TRACE_VERBOSE(nullptr, TRACE_MSG_METH_INT_INT, METH_NAME, this, ctrl, shift);

    auto selectionModel = GetSelectionModel();

    if (shift && ctrl)
    {
        if (selectionModel.AnchorIndex())
        {
            selectionModel.SelectRangeFromAnchorTo(index);
        }
    }
    else if (shift)
    {
        auto anchorIndex = selectionModel.AnchorIndex();
        if (anchorIndex)
        {
            selectionModel.ClearSelection();
            selectionModel.AnchorIndex(anchorIndex);
            selectionModel.SelectRangeFromAnchorTo(index);
        }
    }
    else if (!ctrl)
    {
        selectionModel.ClearSelection();
        selectionModel.SelectAt(index);
    }
}
