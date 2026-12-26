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

    return S_OK;
}

_Check_return_ HRESULT CalendarView::SelectDateRange(_In_ wf::DateTime startDate, _In_ wf::DateTime endDate)
{
    if (m_dateComparer->LessThan(endDate, startDate))
    {
        std::swap(startDate, endDate);
    }

    int startIndex = -1;
    int endIndex = -1;
    IFC_RETURN(m_tpMonthViewItemHost->CalculateOffsetFromMinDate(startDate, &startIndex));
    IFC_RETURN(m_tpMonthViewItemHost->CalculateOffsetFromMinDate(endDate, &endIndex));

    if (startIndex > endIndex)
    {
        std::swap(startIndex, endIndex);
    }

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
                wf::DateTime currentDate{};
                bool isBlackout = false;

                IFC_RETURN(m_tpMonthViewItemHost->GetDateAt(static_cast<UINT>(index), &currentDate));
                IFC_RETURN(IsDateBlackout(currentDate, &isBlackout));
                if (!isBlackout)
                {
                    datesToSelect.push_back(currentDate);
                }
            }
        }
    }

    m_isSelectedDatesChangingInternally = true;
    auto resetInternalFlag = wil::scope_exit([this]()
    {
        m_isSelectedDatesChangingInternally = false;
    });

    IFC_RETURN(m_tpSelectedDates->Clear());
    for (const auto& currentDate : datesToSelect)
    {
        IFC_RETURN(m_tpSelectedDates->Append(currentDate));
    }

    IFC_RETURN(RaiseSelectionChangedEventIfChanged());

    return S_OK;
}

_Check_return_ HRESULT CalendarView::OnDayItemPointerEntered(_In_ CalendarViewDayItem* pItem)
{
    xaml_controls::CalendarViewSelectionMode selectionMode = xaml_controls::CalendarViewSelectionMode::CalendarViewSelectionMode_None;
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

    if (!m_hasRangeSelectionStart || !m_hasRangeHoverEnd)
    {
        return S_OK;
    }

    wf::DateTime rangeStart = m_rangeSelectionStart;
    wf::DateTime rangeEnd = m_rangeHoverEnd;
    if (m_dateComparer->LessThan(rangeEnd, rangeStart))
    {
        std::swap(rangeStart, rangeEnd);
    }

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
    if (m_hasRangeHoverEnd && m_dateComparer->AreEquivalent(m_rangeHoverEnd, hoverEndDate))
    {
        return S_OK;
    }

    m_rangeHoverEnd = hoverEndDate;
    m_hasRangeHoverEnd = true;

    wf::DateTime rangeStart = m_rangeSelectionStart;
    wf::DateTime rangeEnd = m_rangeHoverEnd;
    if (m_dateComparer->LessThan(rangeEnd, rangeStart))
    {
        std::swap(rangeStart, rangeEnd);
    }

    auto pMonthPanel = m_tpMonthViewItemHost->GetPanel();
    if (pMonthPanel)
    {
        IFC_RETURN(ForeachChildInPanel(
            pMonthPanel,
            [this, rangeStart, rangeEnd](_In_ CalendarViewBaseItem* pItem) -> HRESULT
            {
                auto pDayItem = static_cast<CalendarViewDayItem*>(pItem);
                wf::DateTime itemDate{};
                BOOLEAN isBlackout = FALSE;

                IFC_RETURN(pDayItem->get_Date(&itemDate));
                IFC_RETURN(pDayItem->get_IsBlackout(&isBlackout));

                const bool inPreview =
                    !isBlackout &&
                    !m_dateComparer->LessThan(itemDate, rangeStart) &&
                    !m_dateComparer->LessThan(rangeEnd, itemDate);

                IFC_RETURN(pDayItem->SetIsRangePreview(inPreview));
                return S_OK;
            }));
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarView::ClearRangeHoverPreview()
{
    if (!m_hasRangeHoverEnd)
    {
        return S_OK;
    }

    m_hasRangeHoverEnd = false;
    m_rangeHoverEnd.UniversalTime = 0;

    auto pMonthPanel = m_tpMonthViewItemHost->GetPanel();
    if (pMonthPanel)
    {
        IFC_RETURN(ForeachChildInPanel(
            pMonthPanel,
            [](_In_ CalendarViewBaseItem* pItem) -> HRESULT
            {
                IFC_RETURN(pItem->SetIsRangePreview(false));
                return S_OK;
            }));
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

    // grab all the changes since last time SelectedDates changed.
    pSelectedDates->FetchAndResetChange(addedDates, removedDates);

    for (auto it = addedDates.begin(); it != addedDates.end(); )
    {
        unsigned count = 0;
        wf::DateTime date = *it;

        IFC_RETURN(pSelectedDates->CountOf(date, &count));

        // given that we have this date in addedDates, it must exist in SelectedDates.
        ASSERT(count >= 1);

        if (count > 1)
        {
            // we had this date in SelectedDates before, adding this date will not affect the
            // selection state on this item, so actually we haven't added this date into SelectedDates.
            it = addedDates.erase(it);
        }
        else
        {
            // this date didn't exist in SelectedDates before,
            // which means we change the selection state on this item from Not Selected to Selected.
            ctl::ComPtr<CalendarViewDayItem> spChild;

            IFC_RETURN(GetContainerByDate(date, &spChild));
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
            ++it;
        }
    }

    // now handle removedDates

    // we'll check all dates in RemovedDates, to see if there is still an equivalent date
    // in SelectedDates, if yes, this date is still selected and *actually* not being removed,
    // if no we need update selection state and raise selectedDatesChanged event.

    if (!removedDates.empty())
    {
        // removedDates is sorted and unique, so let's search all SelectedDates from removedDates. time cost O(M x lg(N))
        unsigned size = 0;
        IFC_RETURN(pSelectedDates->get_Size(&size));

        for (unsigned i = 0; i < size; ++i)
        {
            wf::DateTime date{};
            std::pair<TrackableDateCollection::DateSetType::iterator, TrackableDateCollection::DateSetType::iterator> result;

            IFC_RETURN(pSelectedDates->GetAt(i, &date));

            // binary_search only tells us if the item exists or not, it doesn't tell us the position:(
            result = removedDates.equal_range(date);
            if (result.first != result.second)
            {
                // because removedDates is unique and sorted, so we should have only up to 1 record.
                ASSERT(std::distance(result.first, result.second) == 1);
                removedDates.erase(result.first);
            }
        }

        // now removedDates contains all the dates that we finally removed and we are going to
        // mark them as un-selected (if they are realized)

        for (auto it = removedDates.begin(); it != removedDates.end(); ++it)
        {
            ctl::ComPtr<CalendarViewDayItem> spChild;

            IFC_RETURN(GetContainerByDate(*it, &spChild));
            if (spChild)
            {
                IFC_RETURN(spChild->SetIsSelected(false));
            }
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

    if (isBlackOut)
    {
        wf::DateTime date;
        unsigned index = 0;
        boolean found = false;

        IFC(pItem->SetIsRangePreview(false));
        IFC(pItem->get_Date(&date));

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