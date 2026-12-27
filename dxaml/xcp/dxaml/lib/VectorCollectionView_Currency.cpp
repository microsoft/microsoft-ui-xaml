// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Currency of a shaped VectorCollectionView. An unshaped view keeps CollectionView's currency contract; a shaped
//      view differs only for the changes it makes itself:
//      - A recompute raises a non-cancelable CurrentChanging first, places the currency before the Reset (before
//        first and after last stay, else the current item is followed, else the first item), then CurrentChanged.
//      - A live restore (ItemRemoved + ItemInserted; WinRT has no Move) keeps currency on an item that only moved;
//        an item that left the view moves currency to the item now at its place (or the last).
//      - A source Replace at the current item's place moves currency to the new item.
//      - The first item into an empty view puts currency before it.
//      - A currency handler that fails does not stop the change; the failure is returned once it completes.

#include "precomp.h"
#include "VectorCollectionView_ShapingInternal.h"

using namespace DirectUI;

void VectorCollectionView::EnterCurrencyScope(_Inout_ CurrencyScope* pScope)
{
    pScope->pPrevious = m_pCurrencyScope;
    pScope->ppSlot = &m_pCurrencyScope;
    m_pCurrencyScope = pScope;
}

// Handlers of the currency changes an End raises (and a recompute they cause) are outside the scope.
void VectorCollectionView::LeaveCurrencyScope(_Inout_ CurrencyScope* pScope)
{
    if (pScope->ppSlot)
    {
        *pScope->ppSlot = pScope->pPrevious;
        pScope->ppSlot = nullptr;
    }
}

_Check_return_ HRESULT VectorCollectionView::BeginRefreshCurrency(_Inout_ CurrencyScope* pScope, bool isChangingRaisedFirst)
{
    IFC_RETURN(get_CurrentItemImpl(pScope->spItem.ReleaseAndGetAddressOf()));
    IFC_RETURN(get_CurrentPositionImpl(&pScope->position));
    IFC_RETURN(get_IsCurrentBeforeFirstImpl(&pScope->wasBeforeFirst));
    IFC_RETURN(get_IsCurrentAfterLastImpl(&pScope->wasAfterLast));
    EnterCurrencyScope(pScope);

    // Raised before recomputing so a handler sees the old currency (as in WPF). A recompute that may raise nothing
    // raises it with its Reset instead.
    if (isChangingRaisedFirst)
    {
        pScope->isChangingRaised = true;
        BusyScope busy(m_shapeBusyDepth);
        IFC_RETURN(ContainRaiseFailure(RaiseCurrentChanging()));
    }
    return S_OK;
}

// Silent: the Reset that follows announces it, CurrentChanged after it.
_Check_return_ HRESULT VectorCollectionView::PlaceCurrencyAfterRefresh(_Inout_ CurrencyScope* pScope)
{
    ctl::ComPtr<IInspectable> spItem;
    ctl::ComPtr<IInspectable> spNewItem;
    BOOLEAN isBeforeFirst = FALSE;
    BOOLEAN isAfterLast = FALSE;
    UINT size = 0;
    INT position = -1;

    // A second Reset in the same recompute follows the first's placement, not what a handler of it did.
    if (pScope->isPlaced)
    {
        spItem = pScope->spPlacedItem;
        isBeforeFirst = pScope->placedPosition < 0;
        isAfterLast = pScope->isPlacedAfterLast;
    }
    else
    {
        IFC_RETURN(get_CurrentItemImpl(spItem.ReleaseAndGetAddressOf()));
        IFC_RETURN(get_IsCurrentBeforeFirstImpl(&isBeforeFirst));
        IFC_RETURN(get_IsCurrentAfterLastImpl(&isAfterLast));
    }

    IFC_RETURN(get_Size(&size));
    if (isBeforeFirst || size == 0)
    {
        position = -1;
    }
    else if (isAfterLast)
    {
        position = static_cast<INT>(size);
    }
    else
    {
        UINT index = 0;
        BOOLEAN isFound = FALSE;
        IFC_RETURN(IndexOf(spItem.Get(), &index, &isFound));
        position = isFound ? static_cast<INT>(index) : 0;
        IFC_RETURN(GetAt(static_cast<UINT>(position), spNewItem.ReleaseAndGetAddressOf()));
    }

    SetCurrentNoRaise(spNewItem.Get(), position, size);
    pScope->isPlaced = true;
    pScope->placedPosition = position;
    pScope->isPlacedAfterLast = (position >= static_cast<INT>(size));
    pScope->spPlacedItem = spNewItem;
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::MoveCurrencyAndRaise(INT newIndex)
{
    ctl::ComPtr<IInspectable> spOldItem;
    ctl::ComPtr<IInspectable> spNewItem;
    INT oldPosition = -1;
    BOOLEAN wasBeforeFirst = FALSE;
    BOOLEAN wasAfterLast = FALSE;
    UINT size = 0;

    IFC_RETURN(get_CurrentItemImpl(spOldItem.ReleaseAndGetAddressOf()));
    IFC_RETURN(get_CurrentPositionImpl(&oldPosition));
    IFC_RETURN(get_IsCurrentBeforeFirstImpl(&wasBeforeFirst));
    IFC_RETURN(get_IsCurrentAfterLastImpl(&wasAfterLast));
    IFC_RETURN(get_Size(&size));

    const INT position = (newIndex < 0) ? -1 : std::min(newIndex, static_cast<INT>(size));
    if (position >= 0 && position < static_cast<INT>(size))
    {
        IFC_RETURN(GetAt(static_cast<UINT>(position), spNewItem.ReleaseAndGetAddressOf()));
    }
    SetCurrentNoRaise(spNewItem.Get(), position, size);

    const BOOLEAN isAfterLast = (position >= static_cast<INT>(size));
    const BOOLEAN isBeforeFirst = (position < 0);
    if (position != oldPosition)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CurrentPosition"))));
    }
    if (spNewItem.Get() != spOldItem.Get())
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CurrentItem"))));
    }
    if (isAfterLast != wasAfterLast)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"IsCurrentAfterLast"))));
    }
    if (isBeforeFirst != wasBeforeFirst)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"IsCurrentBeforeFirst"))));
    }
    IFC_RETURN(ContainRaiseFailure(RaiseCurrentChanged()));
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::EndRefreshCurrency(_Inout_ CurrencyScope* pScope)
{
    ctl::ComPtr<IInspectable> spNowItem;
    BOOLEAN isBeforeFirst = FALSE;
    BOOLEAN isAfterLast = FALSE;
    INT nowPosition = -1;

    LeaveCurrencyScope(pScope);

    // Nothing was announced (an unchanged output): nothing to place.
    if (!pScope->isChangingRaised)
    {
        return S_OK;
    }

    // No Reset reached the view.
    if (!pScope->isPlaced)
    {
        IFC_RETURN(PlaceCurrencyAfterRefresh(pScope));
    }

    if (pScope->pPrevious && pScope->pPrevious->isLive)
    {
        pScope->pPrevious->isResolved = true;
        pScope->pPrevious->isDetached = false;
    }

    IFC_RETURN(get_CurrentItemImpl(spNowItem.ReleaseAndGetAddressOf()));
    IFC_RETURN(get_CurrentPositionImpl(&nowPosition));
    IFC_RETURN(get_IsCurrentBeforeFirstImpl(&isBeforeFirst));
    if (isBeforeFirst && pScope->placedPosition >= 0)
    {
        // A Reset handler moved it before the first item (a synchronized Selector clearing its selection): placed
        // again so the Selector reselects the item. A handler's MoveCurrentTo an item is respected.
        IFC_RETURN(ContainRaiseFailure(RaiseCurrentChanging()));
        IFC_RETURN(MoveCurrencyAndRaise(pScope->placedPosition));
        return S_OK;
    }

    // A Reset handler's own MoveCurrentTo already raised CurrentChanged; this one is still raised (diffed against the
    // scope's start) so a listener sees the final currency last.
    IFC_RETURN(get_IsCurrentAfterLastImpl(&isAfterLast));
    if (nowPosition != pScope->position)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CurrentPosition"))));
    }
    if (spNowItem.Get() != pScope->spItem.Get())
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CurrentItem"))));
    }
    if (isAfterLast != pScope->wasAfterLast)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"IsCurrentAfterLast"))));
    }
    if (isBeforeFirst != pScope->wasBeforeFirst)
    {
        IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"IsCurrentBeforeFirst"))));
    }
    IFC_RETURN(ContainRaiseFailure(RaiseCurrentChanged()));
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::BeginLiveCurrency(_Inout_ CurrencyScope* pScope)
{
    pScope->isLive = true;
    IFC_RETURN(get_CurrentItemImpl(pScope->spItem.ReleaseAndGetAddressOf()));
    IFC_RETURN(get_CurrentPositionImpl(&pScope->position));
    IFC_RETURN(get_IsCurrentBeforeFirstImpl(&pScope->wasBeforeFirst));
    IFC_RETURN(get_IsCurrentAfterLastImpl(&pScope->wasAfterLast));
    EnterCurrencyScope(pScope);
    return S_OK;
}

// Currency stays on its item wherever it moved, overruling a handler that moved it meanwhile (a synchronized Selector
// clearing a removed item). An item that left the view moves currency to the item now at its place, or the last.
_Check_return_ HRESULT VectorCollectionView::EndLiveCurrency(_Inout_ CurrencyScope* pScope)
{
    ctl::ComPtr<IInspectable> spNowItem;
    INT nowPosition = -1;
    UINT size = 0;
    UINT index = 0;
    BOOLEAN isFound = FALSE;

    LeaveCurrencyScope(pScope);
    if (pScope->isResolved || pScope->wasBeforeFirst || pScope->wasAfterLast || !pScope->spItem)
    {
        return S_OK;
    }

    IFC_RETURN(get_Size(&size));
    IFC_RETURN(IndexOf(pScope->spItem.Get(), &index, &isFound));
    IFC_RETURN(get_CurrentItemImpl(spNowItem.ReleaseAndGetAddressOf()));
    IFC_RETURN(get_CurrentPositionImpl(&nowPosition));
    pScope->isDetached = false;

    if (isFound)
    {
        if (spNowItem.Get() != pScope->spItem.Get())
        {
            IFC_RETURN(ContainRaiseFailure(RaiseCurrentChanging()));
            IFC_RETURN(MoveCurrencyAndRaise(static_cast<INT>(index)));
        }
        else if (nowPosition != static_cast<INT>(index))
        {
            SetCurrentNoRaise(pScope->spItem.Get(), static_cast<INT>(index), size);
            IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CurrentPosition"))));
        }
        return S_OK;
    }

    INT target = (pScope->detachedPosition >= 0) ? pScope->detachedPosition : pScope->position;
    target = std::min(target, static_cast<INT>(size) - 1);
    IFC_RETURN(ContainRaiseFailure(RaiseCurrentChanging()));
    IFC_RETURN(MoveCurrencyAndRaise(target));
    return S_OK;
}

_Check_return_ HRESULT VectorCollectionView::AdjustCurrencyForChange(_In_ wfc::IVectorChangedEventArgs* pArgs, bool isRaised, _Inout_ bool* pIsRaisePending, _Out_ bool* pIsHandled)
{
    wfc::CollectionChange change = wfc::CollectionChange_Reset;
    UINT index = 0;
    auto pScope = m_pCurrencyScope;

    *pIsHandled = false;
    if (!IsShaped())
    {
        return S_OK;
    }

    IFC_RETURN(pArgs->get_CollectionChange(&change));
    if (change == wfc::CollectionChange_Reset)
    {
        if (!pScope || pScope->isLive)
        {
            // CollectionView follows the current item (a live restore that re-sorts with a Reset).
            if (pScope)
            {
                pScope->isDetached = false;
            }
            return S_OK;
        }

        if (!isRaised)
        {
            if (!pScope->isChangingRaised)
            {
                pScope->isChangingRaised = true;
                IFC_RETURN(ContainRaiseFailure(RaiseCurrentChanging()));
            }
            IFC_RETURN(PlaceCurrencyAfterRefresh(pScope));
        }
        *pIsHandled = true;
        return S_OK;
    }

    IFC_RETURN(pArgs->get_Index(&index));
    const INT changeIndex = static_cast<INT>(index);

    if (pScope && pScope->isLive)
    {
        ctl::ComPtr<IInspectable> spNowItem;
        INT nowPosition = -1;
        IFC_RETURN(get_CurrentItemImpl(spNowItem.ReleaseAndGetAddressOf()));
        IFC_RETURN(get_CurrentPositionImpl(&nowPosition));

        if (isRaised && pScope->isMoveRaisePending)
        {
            pScope->isMoveRaisePending = false;
            IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CurrentPosition"))));
            *pIsHandled = true;
            return S_OK;
        }

        if (pScope->isDetached)
        {
            // Moved meanwhile by a handler: CollectionView follows it again.
            if (spNowItem.Get() != pScope->spItem.Get())
            {
                pScope->isDetached = false;
                return S_OK;
            }

            if (!isRaised)
            {
                if (change == wfc::CollectionChange_ItemInserted)
                {
                    ctl::ComPtr<IInspectable> spInserted;
                    IFC_RETURN(GetAt(index, spInserted.ReleaseAndGetAddressOf()));
                    if (spInserted.Get() == pScope->spItem.Get())
                    {
                        // The current item only moved: currency moves with it; only CurrentPosition changes.
                        UINT size = 0;
                        IFC_RETURN(get_Size(&size));
                        SetCurrentNoRaise(spInserted.Get(), changeIndex, size);
                        pScope->isDetached = false;
                        pScope->isMoveRaisePending = (changeIndex != nowPosition);
                    }
                    else if (changeIndex <= pScope->detachedPosition)
                    {
                        ++pScope->detachedPosition;
                    }
                }
                else if (change == wfc::CollectionChange_ItemRemoved && changeIndex < pScope->detachedPosition)
                {
                    --pScope->detachedPosition;
                }
            }
            *pIsHandled = true;
            return S_OK;
        }

        // The current item leaves; it comes back if it only moved.
        if (change == wfc::CollectionChange_ItemRemoved && changeIndex == nowPosition && spNowItem.Get() == pScope->spItem.Get())
        {
            pScope->isDetached = true;
            pScope->detachedPosition = nowPosition;
            *pIsHandled = true;
            return S_OK;
        }
    }

    // The first item into an empty view puts currency before it, wherever it was (WPF: AdjustCurrencyForAdd); its
    // properties are raised after the change.
    if (change == wfc::CollectionChange_ItemInserted)
    {
        if (isRaised)
        {
            if (std::exchange(*pIsRaisePending, false))
            {
                IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"IsCurrentAfterLast"))));
                IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"IsCurrentBeforeFirst"))));
                IFC_RETURN(ContainRaiseFailure(RaisePropertyChanged(STR_LEN_PAIR(L"CurrentPosition"))));
                *pIsHandled = true;
            }
            return S_OK;
        }

        UINT size = 0;
        INT nowPosition = -1;
        IFC_RETURN(get_Size(&size));
        IFC_RETURN(get_CurrentPositionImpl(&nowPosition));
        if (size == 1 && nowPosition >= 0)
        {
            SetCurrentNoRaise(nullptr, -1, size);
            *pIsRaisePending = true;
            *pIsHandled = true;
        }
        return S_OK;
    }

    if (change == wfc::CollectionChange_ItemChanged)
    {
        INT nowPosition = -1;
        IFC_RETURN(get_CurrentPositionImpl(&nowPosition));
        if (isRaised)
        {
            // The replacement becomes current.
            IFC_RETURN(ContainRaiseFailure(RaiseCurrentChanging()));
            IFC_RETURN(MoveCurrencyAndRaise(changeIndex));
            *pIsHandled = true;
        }
        else if (changeIndex == nowPosition)
        {
            *pIsHandled = true;
        }
    }
    return S_OK;
}
