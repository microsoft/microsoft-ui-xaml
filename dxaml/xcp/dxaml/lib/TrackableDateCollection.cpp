// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "TrackableDateCollection.h"
#include "CalendarView_Partial.h"
#include "DateComparer.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

TrackableDateCollection::TrackableDateCollection()
    : m_dateComparer(new DateComparer())
    , m_lessThanComparer(m_dateComparer->GetLessThanComparer())
    , m_areEquivalentComparer(m_dateComparer->GetAreEquivalentComparer())
    , m_baselineDates(m_lessThanComparer)
    , m_hasBaseline(false)
{
}

_Check_return_ HRESULT TrackableDateCollection::SetCalendarForComparison(_In_ wg::ICalendar* pCalendar)
{
    // There must be no pending changes while changing the comparison function.
    ASSERT(!m_hasBaseline);

    IFC_RETURN(m_dateComparer->SetCalendarForComparison(pCalendar));

    return S_OK;
}

void TrackableDateCollection::EnsureBaselineCaptured()
{
    if (!m_hasBaseline)
    {
        m_baselineDates.clear();
        for (const auto& date : m_vector)
        {
            m_baselineDates.emplace(date);
        }
        m_hasBaseline = true;
    }
}

void TrackableDateCollection::FetchAndResetChange(
    _In_ DateSetType& addedDates,
    _In_ DateSetType& removedDates)
{
    addedDates.clear();
    removedDates.clear();

    if (!m_hasBaseline)
    {
        return;
    }

    // Reconcile the original baseline selection against the final vector state so
    // duplicate dates and re-entrant VectorChanged mutations produce exact net changes.
    DateSetType finalDates(m_lessThanComparer);
    for (const auto& date : m_vector)
    {
        finalDates.emplace(date);
    }

    auto baseIt = m_baselineDates.begin();
    auto finalIt = finalDates.begin();
    while (baseIt != m_baselineDates.end() && finalIt != finalDates.end())
    {
        if (m_lessThanComparer(*baseIt, *finalIt))
        {
            removedDates.emplace(*baseIt);
            ++baseIt;
        }
        else if (m_lessThanComparer(*finalIt, *baseIt))
        {
            addedDates.emplace(*finalIt);
            ++finalIt;
        }
        else
        {
            ++baseIt;
            ++finalIt;
        }
    }

    for (; baseIt != m_baselineDates.end(); ++baseIt)
    {
        removedDates.emplace(*baseIt);
    }

    for (; finalIt != finalDates.end(); ++finalIt)
    {
        addedDates.emplace(*finalIt);
    }

    m_baselineDates.clear();
    m_hasBaseline = false;
}

IFACEMETHODIMP TrackableDateCollection::RemoveAt(UINT index)
{
    unsigned size = 0;
    IFC_RETURN(get_Size(&size));
    if (index >= size) { IFC_RETURN(E_BOUNDS); }
    IFC_RETURN(RaiseCollectionChanging(TrackableDateCollection_CollectionChanging::ItemRemoving, wf::DateTime()));
    return RunTrackedMutation([&]() { return ValueTypeObservableCollection<wf::DateTime>::RemoveAt(index); });
}

IFACEMETHODIMP TrackableDateCollection::Clear()
{
    IFC_RETURN(RaiseCollectionChanging(TrackableDateCollection_CollectionChanging::Resetting, wf::DateTime()));
    return RunTrackedMutation([&]() { return ValueTypeObservableCollection<wf::DateTime>::Clear(); });
}

IFACEMETHODIMP TrackableDateCollection::Append(_In_ wf::DateTime item)
{
    IFC_RETURN(RaiseCollectionChanging(TrackableDateCollection_CollectionChanging::ItemInserting, item));
    return RunTrackedMutation([&]() { return ValueTypeObservableCollection<wf::DateTime>::Append(item); });
}

IFACEMETHODIMP TrackableDateCollection::SetAt(UINT index, _In_ wf::DateTime item)
{
    unsigned size = 0;
    IFC_RETURN(get_Size(&size));
    if (index >= size) { IFC_RETURN(E_BOUNDS); }
    IFC_RETURN(RaiseCollectionChanging(TrackableDateCollection_CollectionChanging::ItemChanging, item));
    return RunTrackedMutation([&]() { return ValueTypeObservableCollection<wf::DateTime>::SetAt(index, item); });
}

IFACEMETHODIMP TrackableDateCollection::InsertAt(UINT index, _In_ wf::DateTime item)
{
    IFC_RETURN(RaiseCollectionChanging(TrackableDateCollection_CollectionChanging::ItemInserting, item));
    return RunTrackedMutation([&]() { return ValueTypeObservableCollection<wf::DateTime>::InsertAt(index, item); });
}

IFACEMETHODIMP TrackableDateCollection::IndexOf(_In_ wf::DateTime value, _Out_ UINT *index, _Out_ BOOLEAN *found)
{
    *index = 0;
    *found = FALSE;

    IFC_RETURN(CheckThread());

    for (unsigned i = 0; i < m_vector.size(); ++i)
    {
        if (m_areEquivalentComparer(m_vector[i], value))
        {
            *index = i;
            *found = TRUE;
            break;
        }
    }

    return S_OK;
}

_Check_return_ HRESULT TrackableDateCollection::CountOf(_In_ wf::DateTime value, _Out_ unsigned* pCount)
{
    unsigned count = 0;
    *pCount = 0;

    for (unsigned i = 0; i < m_vector.size(); ++i)
    {
        if (m_areEquivalentComparer(m_vector[i], value))
        {
            count++;
        }
    }

    *pCount = count;
    return S_OK;
}

_Check_return_ HRESULT TrackableDateCollection::RemoveAll(_In_ wf::DateTime value, _In_opt_ unsigned* pFromHint/* = nullptr*/)
{
    int from = static_cast<int>(pFromHint ? *pFromHint : 0);
    int i = static_cast<int>(m_vector.size()) - 1;

    for (; i >= from; --i)
    {
        if (m_areEquivalentComparer(m_vector[i], value))
        {
            IFC_RETURN(RemoveAt(i));
        }
    }

    return S_OK;    
}

_Check_return_ HRESULT TrackableDateCollection::RaiseCollectionChanging(_In_ TrackableDateCollection_CollectionChanging action, _In_ wf::DateTime addingDate)
{
    if (m_collectionChanging)
    {
        IFC_RETURN(m_collectionChanging(action, addingDate));
    }
    return S_OK;
}

