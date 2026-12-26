// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TableView.h"
#include "TableViewRow.h"
#include "TableViewTestHooks.h"

#include <atomic>

namespace
{
    using RowCellRebuiltEvent = winrt::event<winrt::Windows::Foundation::EventHandler<winrt::IInspectable>>;

    // Leaked, as RepeaterTestHooks is: a handler left registered is never released during DLL unload.
    std::atomic<RowCellRebuiltEvent*> s_rowCellRebuilt{ nullptr };
    std::atomic<RowCellRebuiltEvent*> s_rowAutomationPropertyChanged{ nullptr };
    std::atomic<bool> s_isAutomationListenerForced{ false };
    std::atomic<bool> s_isHighContrastForced{ false };
    std::atomic<uint32_t> s_rowHierarchyRestamps{ 0 };
    std::atomic<uint32_t> s_rowItemExpansionLookups{ 0 };

    RowCellRebuiltEvent& EnsureEvent(std::atomic<RowCellRebuiltEvent*>& slot)
    {
        auto* existing = slot.load(std::memory_order_acquire);
        if (!existing)
        {
            auto* const created = new RowCellRebuiltEvent();
            if (slot.compare_exchange_strong(existing, created, std::memory_order_acq_rel))
            {
                existing = created;
            }
            else
            {
                delete created;
            }
        }
        return *existing;
    }

    RowCellRebuiltEvent& EnsureRowCellRebuilt()
    {
        auto* existing = s_rowCellRebuilt.load(std::memory_order_acquire);
        if (!existing)
        {
            auto* const created = new RowCellRebuiltEvent();
            if (s_rowCellRebuilt.compare_exchange_strong(existing, created, std::memory_order_acq_rel))
            {
                existing = created;
            }
            else
            {
                delete created;
            }
        }
        return *existing;
    }

    TableView* TableViewFrom(winrt::IInspectable const& tableView)
    {
        auto const table = tableView.try_as<winrt::TableView>();
        return table ? winrt::get_self<TableView>(table) : nullptr;
    }

    TableViewRow* TableViewRowFrom(winrt::IInspectable const& row)
    {
        auto const tableViewRow = row.try_as<winrt::TableViewRow>();
        return tableViewRow ? winrt::get_self<TableViewRow>(tableViewRow) : nullptr;
    }
}

bool TableViewTestHooks::BeginColumnReorderDrag(winrt::IInspectable const& tableView, winrt::IInspectable const& column)
{
    auto const table = TableViewFrom(tableView);
    return table && table->BeginColumnReorderDragForTesting(column.try_as<winrt::TableViewColumn>());
}

bool TableViewTestHooks::UpdateColumnReorderDrag(winrt::IInspectable const& tableView, double translationX)
{
    auto const table = TableViewFrom(tableView);
    return table && table->UpdateColumnReorderDragForTesting(translationX);
}

bool TableViewTestHooks::CompleteColumnReorderDrag(winrt::IInspectable const& tableView, double translationX)
{
    auto const table = TableViewFrom(tableView);
    return table && table->CompleteColumnReorderDragForTesting(translationX);
}

bool TableViewTestHooks::IsColumnReorderDragging(winrt::IInspectable const& tableView)
{
    auto const table = TableViewFrom(tableView);
    return table && table->IsColumnReorderDraggingForTesting();
}

winrt::event_token TableViewTestHooks::RowCellRebuilt(winrt::Windows::Foundation::EventHandler<winrt::IInspectable> const& handler)
{
    return EnsureRowCellRebuilt().add(handler);
}

void TableViewTestHooks::RowCellRebuilt(winrt::event_token const& token)
{
    if (auto* const rowCellRebuilt = s_rowCellRebuilt.load(std::memory_order_acquire))
    {
        rowCellRebuilt->remove(token);
    }
}

void TableViewTestHooks::NoteRowCellRebuild(winrt::IInspectable const& row)
{
    auto* const rowCellRebuilt = s_rowCellRebuilt.load(std::memory_order_acquire);
    if (!rowCellRebuilt || !*rowCellRebuilt)
    {
        return;
    }
    // Runs inside layout: a failing test handler must not take the row rebuild down with it.
    try
    {
        (*rowCellRebuilt)(row, nullptr);
    }
    catch (...)
    {
    }
}

void TableViewTestHooks::SetAutomationListenerForced(bool isForced)
{
    s_isAutomationListenerForced.store(isForced, std::memory_order_release);
}

winrt::event_token TableViewTestHooks::RowAutomationPropertyChanged(winrt::Windows::Foundation::EventHandler<winrt::IInspectable> const& handler)
{
    return EnsureEvent(s_rowAutomationPropertyChanged).add(handler);
}

void TableViewTestHooks::RowAutomationPropertyChanged(winrt::event_token const& token)
{
    if (auto* const changed = s_rowAutomationPropertyChanged.load(std::memory_order_acquire))
    {
        changed->remove(token);
    }
}

bool TableViewTestHooks::AutomationListenerExists(winrt::AutomationEvents eventId)
{
    return s_isAutomationListenerForced.load(std::memory_order_acquire) || winrt::AutomationPeer::ListenerExists(eventId);
}

void TableViewTestHooks::SetHighContrastForced(bool isForced)
{
    s_isHighContrastForced.store(isForced, std::memory_order_release);
}

bool TableViewTestHooks::IsHighContrastForced()
{
    return s_isHighContrastForced.load(std::memory_order_acquire);
}

void TableViewTestHooks::NoteRowAutomationPropertyChanged(winrt::IInspectable const& row, wchar_t const* property)
{
    auto* const changed = s_rowAutomationPropertyChanged.load(std::memory_order_acquire);
    if (!changed || !*changed)
    {
        return;
    }
    try
    {
        (*changed)(row, winrt::box_value(winrt::hstring{ property }));
    }
    catch (...)
    {
    }
}

uint32_t TableViewTestHooks::GetRowHierarchyRestampCount()
{
    return s_rowHierarchyRestamps.load(std::memory_order_relaxed);
}

void TableViewTestHooks::NoteRowHierarchyRestamp()
{
    s_rowHierarchyRestamps.fetch_add(1, std::memory_order_relaxed);
}

uint32_t TableViewTestHooks::GetRowItemExpansionLookupCount()
{
    return s_rowItemExpansionLookups.load(std::memory_order_relaxed);
}

void TableViewTestHooks::NoteRowItemExpansionLookup()
{
    if (s_isAutomationListenerForced.load(std::memory_order_relaxed))
    {
        s_rowItemExpansionLookups.fetch_add(1, std::memory_order_relaxed);
    }
}

void TableViewTestHooks::ExpandRowSubtree(winrt::IInspectable const& tableView, winrt::IInspectable const& row)
{
    if (auto const table = TableViewFrom(tableView))
    {
        table->ExpandRowSubtree(row.as<winrt::UIElement>());
    }
}

bool TableViewTestHooks::IsTreeRow(winrt::IInspectable const& row)
{
    auto const tableViewRow = row.try_as<winrt::TableViewRow>();
    return tableViewRow && winrt::get_self<TableViewRow>(tableViewRow)->IsTreeRow();
}

bool TableViewTestHooks::PressTreeRowKey(winrt::IInspectable const& row, winrt::Windows::System::VirtualKey key, winrt::Windows::System::VirtualKeyModifiers modifiers)
{
    using winrt::Windows::System::VirtualKeyModifiers;
    auto const tableViewRow = row.try_as<winrt::TableViewRow>();
    if (!tableViewRow)
    {
        return false;
    }
    auto const rowImpl = winrt::get_self<TableViewRow>(tableViewRow);
    const bool isControlDown = (modifiers & VirtualKeyModifiers::Control) == VirtualKeyModifiers::Control;
    const bool isShiftDown = (modifiers & VirtualKeyModifiers::Shift) == VirtualKeyModifiers::Shift;
    const bool isMenuDown = (modifiers & VirtualKeyModifiers::Menu) == VirtualKeyModifiers::Menu;
    if (rowImpl->TryHandleTreeRowKey(key, isControlDown, isShiftDown, isMenuDown))
    {
        return true;
    }
    auto const owner = rowImpl->GetOwningTableView();
    return owner && !isControlDown && !isShiftDown && !isMenuDown &&
        winrt::get_self<TableView>(owner)->TryHandleTreeRowArrowKey(tableViewRow, key);
}

bool TableViewTestHooks::ClickRowExpander(winrt::IInspectable const& row, bool releaseInside)
{
    auto const tableViewRow = row.try_as<winrt::TableViewRow>();
    if (!tableViewRow)
    {
        return false;
    }
    constexpr uint32_t pointerId = 1;
    auto const rowImpl = winrt::get_self<TableViewRow>(tableViewRow);
    if (!rowImpl->BeginExpanderGutterPress(pointerId))
    {
        return false;
    }
    if (!releaseInside)
    {
        rowImpl->CancelExpanderGutterPress(pointerId);
    }
    return rowImpl->EndExpanderGutterPress(pointerId);
}

bool TableViewTestHooks::PressRowExpander(winrt::IInspectable const& row, uint32_t pointerId)
{
    auto const rowImpl = TableViewRowFrom(row);
    return rowImpl && rowImpl->BeginExpanderGutterPress(pointerId);
}

void TableViewTestHooks::ExitRowExpander(winrt::IInspectable const& row, uint32_t pointerId)
{
    if (auto const rowImpl = TableViewRowFrom(row))
    {
        rowImpl->CancelExpanderGutterPress(pointerId);
    }
}

bool TableViewTestHooks::ReleaseRowExpander(winrt::IInspectable const& row, uint32_t pointerId)
{
    auto const rowImpl = TableViewRowFrom(row);
    return rowImpl && rowImpl->EndExpanderGutterPress(pointerId);
}
