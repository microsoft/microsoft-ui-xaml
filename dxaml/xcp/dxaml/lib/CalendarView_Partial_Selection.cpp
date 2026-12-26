// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "CalendarView.g.h"
#include "CalendarViewDayItem.g.h"
#include "CalendarViewItem.g.h"
#include "CalendarViewGeneratorHost.h"
#include "CalendarPanel.g.h"
#include "TrackableDateCollection.h"
#include "CalendarViewSelectedDatesChangedEventArgs.g.h"
#include "AutomationPeer.g.h"
#include "CalendarViewAutomationPeer.g.h"
#include "DateComparer.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

#undef min
#undef max

_Check_return_ HRESULT CalendarView::GetContainerByDate(
    _In_ wf::DateTime datetime,
    _Outptr_result_maybenull_ CalendarViewDayItem** ppItem)
{
    HRESULT hr = S_OK;

    *ppItem = nullptr;

    auto pMonthpanel = m_tpMonthViewItemHost->GetPanel();
    if (pMonthpanel)
    {
        int index = -1;
        ctl::ComPtr<IDependencyObject> spChildAsI;

        IFC(m_tpMonthViewItemHost->CalculateOffsetFromMinDate(datetime, &index));

        if (index >= 0)
        {
            IFC(pMonthpanel->ContainerFromIndex(index, &spChildAsI));
            if (spChildAsI)
            {
                ctl::ComPtr<CalendarViewDayItem> spContainer;

                IFC(spChildAsI.As(&spContainer));
                IFC(spContainer.MoveTo(ppItem));
            }
        }
    }

Cleanup:
    return hr;
}

/*static*/ bool CalendarView::IsSingleRangeSelectionMode(_In_ xaml_controls::CalendarViewSelectionMode selectionMode)
{
#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    return selectionMode == xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_SingleRange;
#else
    return false;
#endif
}

_Check_return_ HRESULT CalendarView::IsDateBlackout(_In_ wf::DateTime date, _Out_ bool* pIsBlackout)
{
    *pIsBlackout = false;

    ctl::ComPtr<CalendarViewDayItem> spChild;
    IFC_RETURN(GetContainerByDate(date, &spChild));
    if (spChild)
    {
        BOOLEAN isBlackout = FALSE;
        IFC_RETURN(spChild->get_IsBlackout(&isBlackout));
        *pIsBlackout = !!isBlackout;
    }
    else if (m_knownBlackoutDates)
    {
        *pIsBlackout = (m_knownBlackoutDates->find(date) != m_knownBlackoutDates->end());
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarView::SelectDateRange(_In_ wf::DateTime startDate, _In_ wf::DateTime endDate)
{
    if (m_dateComparer->LessThan(endDate, startDate)) { std::swap(startDate, endDate); }
    int startIndex = -1, endIndex = -1;
    IFC_RETURN(m_tpMonthViewItemHost->CalculateOffsetFromMinDate(startDate, &startIndex));
    IFC_RETURN(m_tpMonthViewItemHost->CalculateOffsetFromMinDate(endDate, &endIndex));
    if (startIndex > endIndex) { std::swap(startIndex, endIndex); }

    unsigned hostSize = 0;
    IFC_RETURN(m_tpMonthViewItemHost->get_Size(&hostSize));
    std::vector<wf::DateTime> datesToSelect;
    if (hostSize > 0 && endIndex >= 0)
    {
        const int clampedStart = std::max(0, startIndex);
        const int clampedEnd = std::min(static_cast<int>(hostSize) - 1, endIndex);
        if (clampedStart <= clampedEnd)
        {
            datesToSelect.reserve(static_cast<size_t>(clampedEnd - clampedStart + 1));
            for (int index = clampedStart; index <= clampedEnd; ++index)
            {
                wf::DateTime currentDate{}; bool isBlackout = false;
                IFC_RETURN(m_tpMonthViewItemHost->GetDateAt(static_cast<UINT>(index), &currentDate));
                IFC_RETURN(IsDateBlackout(currentDate, &isBlackout));
                if (!isBlackout) { datesToSelect.push_back(currentDate); }
            }
        }
    }

    m_isSelectedDatesChangingInternally = true;
    auto resetInternalFlag = wil::scope_exit([this]() { m_isSelectedDatesChangingInternally = false; });
    IFC_RETURN(m_tpSelectedDates->Clear());
    for (const auto& currentDate : datesToSelect) { IFC_RETURN(m_tpSelectedDates->Append(currentDate)); }
    IFC_RETURN(RaiseSelectionChangedEventIfChanged());
    return S_OK;
}

_Check_return_ HRESULT CalendarView::OnDayItemPointerEntered(_In_ CalendarViewDayItem* pItem)
{
    xaml_controls::CalendarViewSelectionMode selectionMode = xaml_controls::CalendarViewSelectionMode_None;
    IFC_RETURN(get_SelectionMode(&selectionMode));
    if (IsSingleRangeSelectionMode(selectionMode) && m_hasRangeSelectionStart && !m_isShiftRangeSelection)
    {
        wf::DateTime date{};
        IFC_RETURN(pItem->get_Date(&date));
        IFC_RETURN(UpdateRangeHoverPreview(date));
    }
    return S_OK;
}

_Check_return_ HRESULT CalendarView::IsInRangePreview(_In_ wf::DateTime date, _Out_ bool* pIsInRangePreview)
{
    *pIsInRangePreview = false;
    if (!m_hasRangeSelectionStart || !m_hasRangeHoverEnd) { return S_OK; }

    wf::DateTime rangeStart = m_rangeSelectionStart, rangeEnd = m_rangeHoverEnd;
    if (m_dateComparer->LessThan(rangeEnd, rangeStart)) { std::swap(rangeStart, rangeEnd); }
    if (!m_dateComparer->LessThan(date, rangeStart) && !m_dateComparer->LessThan(rangeEnd, date))
    {
        bool isBlackout = false;
        IFC_RETURN(IsDateBlackout(date, &isBlackout));
        *pIsInRangePreview = !isBlackout;
    }
    return S_OK;
}

_Check_return_ HRESULT CalendarView::UpdateRangeHoverPreview(_In_ wf::DateTime hoverEndDate)
{
    if (m_hasRangeHoverEnd && m_dateComparer->AreEquivalent(m_rangeHoverEnd, hoverEndDate)) { return S_OK; }
    m_rangeHoverEnd = hoverEndDate;
    m_hasRangeHoverEnd = true;

    wf::DateTime rangeStart = m_rangeSelectionStart, rangeEnd = m_rangeHoverEnd;
    if (m_dateComparer->LessThan(rangeEnd, rangeStart)) { std::swap(rangeStart, rangeEnd); }
    if (auto pMonthPanel = m_tpMonthViewItemHost->GetPanel())
    {
        IFC_RETURN(ForeachChildInPanel(pMonthPanel, [this, rangeStart, rangeEnd](_In_ CalendarViewBaseItem* pItem) -> HRESULT
        {
            auto pDayItem = static_cast<CalendarViewDayItem*>(pItem);
            wf::DateTime itemDate{}; BOOLEAN isBlackout = FALSE;
            IFC_RETURN(pDayItem->get_Date(&itemDate));
            IFC_RETURN(pDayItem->get_IsBlackout(&isBlackout));
            const bool inPreview = !isBlackout && !m_dateComparer->LessThan(itemDate, rangeStart) && !m_dateComparer->LessThan(rangeEnd, itemDate);
            return pDayItem->SetIsRangePreview(inPreview);
        }));
    }
    return S_OK;
}

_Check_return_ HRESULT CalendarView::ClearRangeHoverPreview()
{
    if (!m_hasRangeHoverEnd) { return S_OK; }
    m_hasRangeHoverEnd = false;
    m_rangeHoverEnd.UniversalTime = 0;
    if (auto pMonthPanel = m_tpMonthViewItemHost->GetPanel())
    {
        IFC_RETURN(ForeachChildInPanel(pMonthPanel, [](_In_ CalendarViewBaseItem* pItem) -> HRESULT { return pItem->SetIsRangePreview(false); }));
    }
    return S_OK;
}

_Check_return_ HRESULT CalendarView::OnSelectDayItem(_In_ CalendarViewDayItem* pItem)
{
    HRESULT hr = S_OK;

    xaml_controls::CalendarViewSelectionMode selectionMode = xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_None;

    ASSERT(m_tpMonthViewItemHost->GetPanel());
    IFC(get_SelectionMode(&selectionMode));

    if (selectionMode != xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_None)
    {
        BOOLEAN isBlackout = FALSE;

        IFC(pItem->get_IsBlackout(&isBlackout));
        if (!isBlackout)    // can't select a blackout item.
        {
            unsigned size = 0;
            wf::DateTime date;
            unsigned index = 0;
            boolean found = false;

            IFC(m_tpSelectedDates->get_Size(&size));
            IFC(pItem->get_Date(&date));

            if (IsSingleRangeSelectionMode(selectionMode))
            {
                wsy::VirtualKeyModifiers modifiers = wsy::VirtualKeyModifiers_None;
                IFC(GetKeyboardModifiers(&modifiers));
                const bool isShiftPressed = (modifiers & wsy::VirtualKeyModifiers_Shift) != 0;

                if (m_hasRangeSelectionStart && !m_isShiftRangeSelection)
                {
                    const wf::DateTime anchorDate = m_rangeSelectionStart;
                    IFC(ClearRangeHoverPreview());
                    m_hasRangeSelectionStart = false;
                    IFC(SelectDateRange(anchorDate, date));
                }
                else if (isShiftPressed && (m_hasRangeSelectionStart || size > 0))
                {
                    wf::DateTime anchorDate = m_rangeSelectionStart;
                    if (!m_hasRangeSelectionStart)
                    {
                        IFC(m_tpSelectedDates->GetAt(0, &anchorDate));
                    }
                    IFC(ClearRangeHoverPreview());
                    m_hasRangeSelectionStart = false;
                    m_isShiftRangeSelection = false;
                    IFC(SelectDateRange(anchorDate, date));
                }
                else
                {
                    IFC(ClearRangeHoverPreview());
                    m_rangeSelectionStart = date;
                    m_hasRangeSelectionStart = true;
                    m_isShiftRangeSelection = false;

                    m_isSelectedDatesChangingInternally = true;
                    IFC(m_tpSelectedDates->Clear());
                    IFC(m_tpSelectedDates->Append(date));
                    IFC(RaiseSelectionChangedEventIfChanged());
                }
            }
            else
            {
                m_isSelectedDatesChangingInternally = true;

                ASSERT(size <= 1 || selectionMode == xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_Multiple);

                IFC(m_tpSelectedDates->IndexOf(date, &index, &found));
                if (found)
                {
                    // when user deselect an item, we remove all equivalent dates from selectedDates.
                    // so the item will be unselected.
                    // (the opposite case is when developer removes a date from selectedDates,
                    // we only remove that date from selectedDates, so the corresponding item
                    // will be still selected until all equivalent dates are removed from selectedDates)

                    IFC(m_tpSelectedDates.Cast<TrackableDateCollection>()->RemoveAll(date, &index));
                }
                else
                {
                    if (selectionMode == xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_Single && size == 1)
                    {
                        // there was one selected date, remove it.
                        IFC(m_tpSelectedDates->Clear());
                    }

                    IFC(m_tpSelectedDates->Append(date));
                }

                IFC(RaiseSelectionChangedEventIfChanged());
            }
        }
    }

Cleanup:
    m_isSelectedDatesChangingInternally = false;
    return hr;
}

void CalendarView::ClearKnownBlackoutDate(_In_ wf::DateTime date)
{
    if (m_knownBlackoutDates)
    {
        m_knownBlackoutDates->erase(date);
    }
}

_Check_return_ HRESULT CalendarView::OnAddToSelectionDayItem(_In_ CalendarViewDayItem* pItem)
{
    xaml_controls::CalendarViewSelectionMode selectionMode = xaml_controls::CalendarViewSelectionMode_None;
    IFC_RETURN(get_SelectionMode(&selectionMode));
    if (!IsSingleRangeSelectionMode(selectionMode)) { return OnSelectDayItem(pItem); }

    BOOLEAN isBlackout = FALSE;
    IFC_RETURN(pItem->get_IsBlackout(&isBlackout));
    if (isBlackout) { return S_OK; }

    m_hasRangeSelectionStart = false;
    m_isShiftRangeSelection = false;
    IFC_RETURN(ClearRangeHoverPreview());

    wf::DateTime targetDate{};
    IFC_RETURN(pItem->get_Date(&targetDate));
    unsigned size = 0;
    IFC_RETURN(m_tpSelectedDates->get_Size(&size));
    wf::DateTime minDate = targetDate, maxDate = targetDate;
    for (unsigned i = 0; i < size; ++i)
    {
        wf::DateTime current{};
        IFC_RETURN(m_tpSelectedDates->GetAt(i, &current));
        if (m_dateComparer->LessThan(current, minDate)) { minDate = current; }
        if (m_dateComparer->LessThan(maxDate, current)) { maxDate = current; }
    }
    return SelectDateRange(minDate, maxDate);
}

_Check_return_ HRESULT CalendarView::OnDeselectDayItem(_In_ CalendarViewDayItem* pItem)
{
    xaml_controls::CalendarViewSelectionMode selectionMode = xaml_controls::CalendarViewSelectionMode_None;
    IFC_RETURN(get_SelectionMode(&selectionMode));
    if (selectionMode != xaml_controls::CalendarViewSelectionMode_None)
    {
        wf::DateTime date{}; unsigned index = 0; boolean found = false;
        IFC_RETURN(pItem->get_Date(&date));
        IFC_RETURN(m_tpSelectedDates->IndexOf(date, &index, &found));
        if (found)
        {
            if (IsSingleRangeSelectionMode(selectionMode))
            {
                m_hasRangeSelectionStart = false;
                m_isShiftRangeSelection = false;
                IFC_RETURN(ClearRangeHoverPreview());
            }
            m_isSelectedDatesChangingInternally = true;
            auto resetInternalFlag = wil::scope_exit([this]() { m_isSelectedDatesChangingInternally = false; });
            IFC_RETURN(m_tpSelectedDates.Cast<TrackableDateCollection>()->RemoveAll(date, &index));
            IFC_RETURN(RaiseSelectionChangedEventIfChanged());
        }
    }
    return S_OK;
}

// when we select a monthitem or yearitem, we changed to the corresponding view.
_Check_return_ HRESULT CalendarView::OnSelectMonthYearItem(
    _In_ CalendarViewItem* pItem,
    _In_ xaml::FocusState focusState)
{
    HRESULT hr = S_OK;
    wf::DateTime date = {};

    xaml_controls::CalendarViewDisplayMode displayMode = xaml_controls::CalendarViewDisplayMode_Month;

    IFC(get_DisplayMode(&displayMode));
    IFC(pItem->GetDate(&date));

    // after display mode changed, we'll focus a new item, we want that item to be focused by the specified state.
    m_focusItemAfterDisplayModeChanged = true;
    m_focusStateAfterDisplayModeChanged = focusState;

    if (displayMode == xaml_controls::CalendarViewDisplayMode_Year && m_tpMonthViewItemHost->GetPanel())
    {
        // when we switch back to MonthView, we try to keep the same day and use the selected month and year (and era)
        IFC(CopyDate(
            displayMode,
            date,
            m_lastDisplayedDate));
        IFC(put_DisplayMode(xaml_controls::CalendarViewDisplayMode_Month));
    }
    else if (displayMode == xaml_controls::CalendarViewDisplayMode_Decade && m_tpYearViewItemHost->GetPanel())
    {
        // when we switch back to YearView, we try to keep the same day and same month and use the selected year (and era)
        IFC(CopyDate(
            displayMode,
            date,
            m_lastDisplayedDate));
        IFC(put_DisplayMode(xaml_controls::CalendarViewDisplayMode_Year));
    }
    else
    {
        ASSERT(FALSE);  // corresponding panel part is missing.
    }

Cleanup:
    return hr;
}

_Check_return_ HRESULT CalendarView::OnSelectionModeChanged()
{
    HRESULT hr = S_OK;

    xaml_controls::CalendarViewSelectionMode selectionMode = xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_None;

    IFC(get_SelectionMode(&selectionMode));

    // when selection mode is changed, e.g. from Multiple -> Single or from Single -> None
    // we need to deselect some or all items and raise SelectedDates changed event
    m_hasRangeSelectionStart = false;
    m_isShiftRangeSelection = false;
    IFC(ClearRangeHoverPreview());

    m_isSelectedDatesChangingInternally = true;

    if (selectionMode == xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_None)
    {
        IFC(m_tpSelectedDates->Clear());
    }
    else if (selectionMode == xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_Single)
    {
        unsigned size = 0;

        // remove all but keep the first selected item.
        IFC(m_tpSelectedDates->get_Size(&size));

        while (size > 1)
        {
            IFC(m_tpSelectedDates->RemoveAt(size - 1));
            size--;
        }
    }
    else if (IsSingleRangeSelectionMode(selectionMode))
    {
        unsigned size = 0;
        IFC(m_tpSelectedDates->get_Size(&size));
        if (size > 1)
        {
            std::vector<int> offsets;
            offsets.reserve(size);
            bool allInRange = true;
            for (unsigned i = 0; i < size; ++i)
            {
                wf::DateTime d{};
                int offset = -1;
                IFC(m_tpSelectedDates->GetAt(i, &d));
                IFC(m_tpMonthViewItemHost->CalculateOffsetFromMinDate(d, &offset));
                if (offset < 0) { allInRange = false; break; }
                offsets.push_back(offset);
            }
            if (!allInRange)
            {
                while (size > 1) { IFC(m_tpSelectedDates->RemoveAt(--size)); }
            }
            else
            {
                auto sortedOffsets = offsets;
                std::sort(sortedOffsets.begin(), sortedOffsets.end());
                int runEnd = sortedOffsets.front();
                for (size_t i = 1; i < sortedOffsets.size(); ++i)
                {
                    if (sortedOffsets[i] <= runEnd + 1) { runEnd = std::max(runEnd, sortedOffsets[i]); continue; }
                    bool gapAllBlackout = true;
                    for (int gap = runEnd + 1; gap < sortedOffsets[i]; ++gap)
                    {
                        wf::DateTime gapDate{}; bool isBlackout = false;
                        IFC(m_tpMonthViewItemHost->GetDateAt(static_cast<UINT>(gap), &gapDate));
                        IFC(IsDateBlackout(gapDate, &isBlackout));
                        if (!isBlackout) { gapAllBlackout = false; break; }
                    }
                    if (!gapAllBlackout) { break; }
                    runEnd = sortedOffsets[i];
                }
                for (int i = static_cast<int>(size) - 1; i >= 0; --i)
                {
                    if (offsets[static_cast<size_t>(i)] > runEnd) { IFC(m_tpSelectedDates->RemoveAt(static_cast<UINT>(i))); }
                }
            }
        }
    }

    IFC(RaiseSelectionChangedEventIfChanged());

Cleanup:
    m_isSelectedDatesChangingInternally = false;
    return hr;
}

_Check_return_ HRESULT CalendarView::RaiseSelectionChangedEventIfChanged()
{
    auto lessThanComparer = m_dateComparer->GetLessThanComparer();
    TrackableDateCollection::DateSetType addedDates(lessThanComparer);
    TrackableDateCollection::DateSetType removedDates(lessThanComparer);

    auto pSelectedDates = m_tpSelectedDates.Cast<TrackableDateCollection>();

    // grab all the net changes since last time SelectedDates changed.
    // TrackableDateCollection reconciles the original baseline against the final vector,
    // so addedDates and removedDates are already exact, disjoint, and duplicate-aware.
    pSelectedDates->FetchAndResetChange(addedDates, removedDates);

    for (auto it = addedDates.begin(); it != addedDates.end(); ++it)
    {
        ctl::ComPtr<CalendarViewDayItem> spChild;

        IFC_RETURN(GetContainerByDate(*it, &spChild));
        if (spChild)
        {
#ifdef DBG
            BOOLEAN isBlackout = FALSE;

            IFC_RETURN(spChild->get_IsBlackout(&isBlackout));
            // we already handle blackout in CollectionChanging, so here the date must not be blackout.
            ASSERT(!isBlackout);

#endif
            IFC_RETURN(spChild->SetIsSelected(true));
        }
        // else this item is not realized yet, we'll update the selection state when this item is prepared.
    }

    for (auto it = removedDates.begin(); it != removedDates.end(); ++it)
    {
        ctl::ComPtr<CalendarViewDayItem> spChild;

        IFC_RETURN(GetContainerByDate(*it, &spChild));
        if (spChild)
        {
            IFC_RETURN(spChild->SetIsSelected(false));
        }
    }

    // developer could change SelectedDates in SelectedDatesChanged event
    // it is the good time allow they do so now.
    m_isSelectedDatesChangingInternally = false;

    // now raise selectedDatesChanged event if there are any actual changes
    if (!addedDates.empty() || !removedDates.empty())
    {
        ctl::ComPtr<CalendarViewSelectedDatesChangedEventArgs> spEventArgs;
        const auto ensureEventArgs = [&]() -> HRESULT
        {
            if (!spEventArgs)
            {
                ctl::ComPtr<ValueTypeCollection<wf::DateTime>> spAddedDates;
                ctl::ComPtr<ValueTypeCollection<wf::DateTime>> spRemovedDates;

                IFC_RETURN(ctl::make(&spAddedDates));
                IFC_RETURN(ctl::make(&spRemovedDates));

                for (auto it = addedDates.begin(); it != addedDates.end(); ++it)
                {
                    IFC_RETURN(spAddedDates->Append(*it));
                }

                for (auto it = removedDates.begin(); it != removedDates.end(); ++it)
                {
                    IFC_RETURN(spRemovedDates->Append(*it));
                }

                IFC_RETURN(ctl::make(&spEventArgs));
                IFC_RETURN(spEventArgs->put_AddedDates(spAddedDates.Cast<wfc::IVectorView<wf::DateTime>>()));
                IFC_RETURN(spEventArgs->put_RemovedDates(spRemovedDates.Cast<wfc::IVectorView<wf::DateTime>>()));
            }
            return S_OK;
        };

        if (ShouldRaiseEvent(KnownEventIndex::CalendarView_SelectedDatesChanged))
        {
            SelectedDatesChangedEventSourceType* pEventSource = nullptr;
            IFC_RETURN(ensureEventArgs());
            IFC_RETURN(GetSelectedDatesChangedEventSourceNoRef(&pEventSource));
            IFC_RETURN(pEventSource->Raise(this, spEventArgs.Get()));
        }

        BOOLEAN bAutomationListener = FALSE;
        IFC_RETURN(AutomationPeer::ListenerExistsHelper(xaml_automation_peers::AutomationEvents_SelectionPatternOnInvalidated, &bAutomationListener));
        if (!bAutomationListener)
        {
            IFC_RETURN(AutomationPeer::ListenerExistsHelper(xaml_automation_peers::AutomationEvents_SelectionItemPatternOnElementSelected, &bAutomationListener));
        }
        if (!bAutomationListener)
        {
            IFC_RETURN(AutomationPeer::ListenerExistsHelper(xaml_automation_peers::AutomationEvents_SelectionItemPatternOnElementAddedToSelection, &bAutomationListener));
        }
        if (!bAutomationListener)
        {
            IFC_RETURN(AutomationPeer::ListenerExistsHelper(xaml_automation_peers::AutomationEvents_SelectionItemPatternOnElementRemovedFromSelection, &bAutomationListener));
        }
        if (bAutomationListener)
        {
            IFC_RETURN(ensureEventArgs());
            ctl::ComPtr<xaml_automation_peers::IAutomationPeer> spAutomationPeer;
            IFC_RETURN(GetOrCreateAutomationPeer(&spAutomationPeer));
            if (spAutomationPeer)
            {
                IFC_RETURN(spAutomationPeer.Cast<CalendarViewAutomationPeer>()->RaiseSelectionEvents(spEventArgs.Get()));
            }
        }
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarView::OnDayItemBlackoutChanged(_In_ CalendarViewDayItem* pItem, _In_ bool isBlackOut)
{
    HRESULT hr = S_OK;

    if (m_isPreparingDayItemContainer)
    {
        return S_OK;
    }

    wf::DateTime date{};
    IFC(pItem->get_Date(&date));

    if (m_knownBlackoutDates)
    {
        if (isBlackOut)
        {
            m_knownBlackoutDates->emplace(date);
        }
        else
        {
            m_knownBlackoutDates->erase(date);
        }
    }

    if (isBlackOut)
    {
        unsigned index = 0;
        boolean found = false;

        IFC(pItem->SetIsRangePreview(false));

        if (m_hasRangeSelectionStart && m_dateComparer->AreEquivalent(date, m_rangeSelectionStart))
        {
            m_hasRangeSelectionStart = false;
            m_isShiftRangeSelection = false;
            IFC(ClearRangeHoverPreview());
        }

        IFC(m_tpSelectedDates->IndexOf(date, &index, &found));

        if (found)
        {
            // this item is selected, remove the selection and raise event.
            m_isSelectedDatesChangingInternally = true;

            IFC(m_tpSelectedDates.Cast<TrackableDateCollection>()->RemoveAll(date, &index));

            IFC(RaiseSelectionChangedEventIfChanged());
        }
    }
    else if (m_hasRangeSelectionStart && m_hasRangeHoverEnd)
    {
        bool isInRangePreview = false;

        IFC(IsInRangePreview(date, &isInRangePreview));
        IFC(pItem->SetIsRangePreview(isInRangePreview));
    }

Cleanup:
    m_isSelectedDatesChangingInternally = false;
    return hr;
}

_Check_return_ HRESULT CalendarView::IsSelected(_In_ wf::DateTime date, _Out_ bool *pIsSelected)
{
    HRESULT hr = S_OK;
    unsigned index = 0;
    boolean found = false;

    IFC(m_tpSelectedDates->IndexOf(date, &index, &found));

    *pIsSelected = !!found;

Cleanup:
    return hr;
}

_Check_return_ HRESULT CalendarView::OnSelectedDatesChanged(
    _In_ wfc::IObservableVector<wf::DateTime>* pSender,
    _In_ wfc::IVectorChangedEventArgs* e)
{
    // only raise event for the changes from external.
    if (!m_isSelectedDatesChangingInternally)
    {
        m_hasRangeSelectionStart = false;
        m_isShiftRangeSelection = false;
        IFC_RETURN(ClearRangeHoverPreview());
        IFC_RETURN(RaiseSelectionChangedEventIfChanged());
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarView::OnSelectedDatesChanging(
    _In_ TrackableDateCollection_CollectionChanging action,
    _In_ wf::DateTime addingDate)
{
    switch (action)
    {
    case DirectUI::TrackableDateCollection_CollectionChanging::ItemInserting:
    {
        // when inserting an item, we should verify the new adding date is not blackout.
        // also we need to verify this adding operation doesn't break the limition of Selection mode.
        IFC_RETURN(ValidateSelectingDateIsNotBlackout(addingDate));

        unsigned size = 0;
        xaml_controls::CalendarViewSelectionMode selectionMode = xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_None;

        IFC_RETURN(get_SelectionMode(&selectionMode));
        IFC_RETURN(m_tpSelectedDates->get_Size(&size));

        // if we already have 1 item selected in Single mode, or the selection mode is None, we can't select any more dates.
        if ((selectionMode == xaml_controls::CalendarViewSelectionMode_Single && size > 0)
            || (selectionMode == xaml_controls::CalendarViewSelectionMode_None))
        {
            IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_FAIL, ERROR_CALENDAR_CANNOT_SELECT_MORE_DATES));
        }
    }
        break;
    case DirectUI::TrackableDateCollection_CollectionChanging::ItemChanging:
        // when item is changing, we don't change the total number of selected dates, so we
        // don't need to verify Selection mode. Here we only need to check if
        // the new addingDate is blackout or not.
        IFC_RETURN(ValidateSelectingDateIsNotBlackout(addingDate));
        break;
    default:
        break;
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarView::ValidateSelectingDateIsNotBlackout(_In_ wf::DateTime date)
{
    ctl::ComPtr<CalendarViewDayItem> spChild;

    IFC_RETURN(GetContainerByDate(date, &spChild));
    if (spChild)
    {
        BOOLEAN isBlackout = FALSE;

        IFC_RETURN(spChild->get_IsBlackout(&isBlackout));
        if (isBlackout)
        {
            IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_FAIL, ERROR_CALENDAR_CANNOT_SELECT_BLACKOUT_DATE));
        }
    }

    return S_OK;
}