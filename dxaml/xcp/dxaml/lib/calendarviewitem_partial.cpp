// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "calendarviewitem.g.h"
#include "CalendarView.g.h"
#include "CalendarViewItemAutomationPeer.g.h"
#include "ElementSoundPlayerService_Partial.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

// Called when a pointer makes a tap gesture on a CalendarViewBaseItem.
IFACEMETHODIMP CalendarViewItem::OnTapped(
    _In_ ITappedRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    BOOLEAN isHandled = FALSE;

    IFC(CalendarViewItemGenerated::OnTapped(pArgs));

    IFC(pArgs->get_Handled(&isHandled));

    if (!isHandled)
    {
        ctl::ComPtr<CalendarView> spParentCalendarView(GetParentCalendarView());

        if (spParentCalendarView)
        {
            if (IsBlackout())
            {
                bool ignored = false;
                IFC(FocusSelfOrChild(xaml::FocusState::FocusState_Pointer, &ignored));
                IFC(pArgs->put_Handled(TRUE));
            }
            else
            {
                IFC(spParentCalendarView->OnSelectMonthYearItem(this, xaml::FocusState::FocusState_Pointer));
                IFC(pArgs->put_Handled(TRUE));

                ElementSoundPlayerService* soundPlayerService = DXamlCore::GetCurrent()->GetElementSoundPlayerServiceNoRef();
                IFC(soundPlayerService->RequestInteractionSoundForElement(xaml::ElementSoundKind_Invoke, this));
            }
        }
    }

Cleanup:
    return hr;
}


// Handles when a key is pressed down on the CalendarView.
IFACEMETHODIMP CalendarViewItem::OnKeyDown(
    _In_ xaml_input::IKeyRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    BOOLEAN isHandled = FALSE;

    IFC(CalendarViewItemGenerated::OnKeyDown(pArgs));

    IFC(pArgs->get_Handled(&isHandled));

    if (!isHandled)
    {
        ctl::ComPtr<CalendarView> spParentCalendarView(GetParentCalendarView());

        if (spParentCalendarView)
        {
            wsy::VirtualKey key = wsy::VirtualKey_None;
            IFC(pArgs->get_Key(&key));

            if (key == wsy::VirtualKey_Space || key == wsy::VirtualKey_Enter)
            {
                if (!IsBlackout())
                {
                    IFC(spParentCalendarView->OnSelectMonthYearItem(this, xaml::FocusState::FocusState_Keyboard));
                    ElementSoundPlayerService* soundPlayerService = DXamlCore::GetCurrent()->GetElementSoundPlayerServiceNoRef();
                    IFC(soundPlayerService->RequestInteractionSoundForElement(xaml::ElementSoundKind_Invoke, this));
                }
                IFC(pArgs->put_Handled(true));
                // note: though we are going to change the display mode and move the focus to the new item,
                // we still want to show a keyboard focus border before that happens (in case later we have an animation to change the display mode).
                IFC(SetIsKeyboardFocused(true));
            }
            else
            {
                // let CalendarView handle this event and tell calendarview the event comes from a MonthYearItem
                IFC(spParentCalendarView->SetKeyDownEventArgsFromCalendarItem(pArgs));
            }
        }
    }

Cleanup:
    return hr;
}

#if DBG
_Check_return_ HRESULT CalendarViewItem::put_Date(wf::DateTime value)
{
    HRESULT hr = S_OK;

    IFC(SetDateForDebug(value));
    IFC(CalendarViewItemGenerated::put_Date(value));

Cleanup:
    return hr;
}
#endif

_Check_return_ HRESULT CalendarViewItem::OnPropertyChanged2(
    _In_ const PropertyChangedParams& args)
{
    IFC_RETURN(CalendarViewItemGenerated::OnPropertyChanged2(args));

    if (args.m_pDP->GetIndex() == KnownPropertyIndex::CalendarViewItem_IsBlackout)
    {
        bool isBlackout = false;
        IFC_RETURN(args.m_pNewValue->GetBool(isBlackout));
        IFC_RETURN(SetIsBlackout(isBlackout));
    }

    return S_OK;
}

#ifndef MUX_PRERELEASE
_Check_return_ HRESULT CalendarViewItem::GetRuntimeClassNameImpl(_Out_ HSTRING* pClassName)
{
    return CalendarViewBaseItem::GetRuntimeClassNameImpl(pClassName);
}

HRESULT CalendarViewItem::QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject)
{
    if (InlineIsEqualGUID(iid, __uuidof(DirectUI::CalendarViewItem)))
    {
        *ppObject = static_cast<DirectUI::CalendarViewItem*>(this);
        AddRefOuter();
        return S_OK;
    }

    return CalendarViewBaseItem::QueryInterfaceImpl(iid, ppObject);
}

INT CalendarViewItem::GetImplementedIIDsCount()
{
    return CalendarViewBaseItem::GetImplementedIIDsCount();
}

void CalendarViewItem::CopyIIDsToArray(INT first, IID* pResult)
{
    CalendarViewBaseItem::CopyIIDsToArray(first, pResult);
}
#endif

IFACEMETHODIMP CalendarViewItem::OnCreateAutomationPeer(_Outptr_result_maybenull_ xaml_automation_peers::IAutomationPeer** ppAutomationPeer)
{
    IFCPTR_RETURN(ppAutomationPeer);
    *ppAutomationPeer = nullptr;

    ctl::ComPtr<CalendarViewItemAutomationPeer> spAutomationPeer;
    IFC_RETURN(ActivationAPI::ActivateAutomationInstance(KnownTypeIndex::CalendarViewItemAutomationPeer, GetHandle(), spAutomationPeer.GetAddressOf()));
    IFC_RETURN(spAutomationPeer->put_Owner(this));
    *ppAutomationPeer = spAutomationPeer.Detach();
    return S_OK;
}
