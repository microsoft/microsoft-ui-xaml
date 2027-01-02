// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "CalendarDatePickerAutomationPeer.g.h"
#include "CalendarDatePicker.g.h"
#include "localizedResource.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

//CalendarDatePickerAutomationPeerFactory::CreateInstanceWithOwnerImpl
IMPLEMENT_CONTROL_AUTOMATIONPEERFACTORY_CREATEINSTANCE(CalendarDatePicker)

// Initializes a new instance of the CalendarDatePickerAutomationPeer class.
CalendarDatePickerAutomationPeer::CalendarDatePickerAutomationPeer()
{
}

// Deconstructor
CalendarDatePickerAutomationPeer::~CalendarDatePickerAutomationPeer()
{
}

IFACEMETHODIMP CalendarDatePickerAutomationPeer::GetPatternCore(_In_ xaml_automation_peers::PatternInterface patternInterface, _Outptr_ IInspectable** ppReturnValue)
{
    HRESULT hr = S_OK;
    IFCPTR(ppReturnValue);
    *ppReturnValue = NULL;

    if (patternInterface == xaml_automation_peers::PatternInterface_Invoke 
        || patternInterface == xaml_automation_peers::PatternInterface_Value)
    {
        *ppReturnValue = ctl::as_iinspectable(this);
        ctl::addref_interface(this);
    }
    else
    {
        IFC(CalendarDatePickerAutomationPeerGenerated::GetPatternCore(patternInterface, ppReturnValue));
    }

Cleanup:
    RRETURN(hr);
}

IFACEMETHODIMP CalendarDatePickerAutomationPeer::GetClassNameCore(_Out_ HSTRING* returnValue)
{
    RRETURN(wrl_wrappers::HStringReference(STR_LEN_PAIR(L"CalendarDatePicker")).CopyTo(returnValue));
}

IFACEMETHODIMP CalendarDatePickerAutomationPeer::GetAutomationControlTypeCore(_Out_ xaml_automation_peers::AutomationControlType* pReturnValue)
{
    *pReturnValue = xaml_automation_peers::AutomationControlType_Button;
    RRETURN(S_OK);
}

IFACEMETHODIMP CalendarDatePickerAutomationPeer::GetLocalizedControlTypeCore(_Out_ HSTRING* returnValue)
{
    IFC_RETURN(DXamlCore::GetCurrentNoCreate()->GetLocalizedResourceString(UIA_AP_CALENDARDATEPICKER, returnValue));
    
    return S_OK;
}

_Check_return_ HRESULT  CalendarDatePickerAutomationPeer::InvokeImpl()
{
    HRESULT hr = S_OK;
    xaml::IUIElement* pOwner = NULL;
    BOOLEAN bIsEnabled;

    IFC(IsEnabled(&bIsEnabled));
    if (!bIsEnabled)
    {
        IFC(static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED));
    }

    IFC(get_Owner(&pOwner));
    IFCPTR(pOwner);
    IFC((static_cast<CalendarDatePicker*>(pOwner))->put_IsCalendarOpen(TRUE));

Cleanup:
    ReleaseInterface(pOwner);
    RRETURN(hr);
}

_Check_return_ HRESULT CalendarDatePickerAutomationPeer::get_IsReadOnlyImpl(_Out_ BOOLEAN* value)
{
    IFCPTR_RETURN(value);
    *value = TRUE;

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    ctl::ComPtr<xaml::IUIElement> spOwner;
    IFC_RETURN(get_Owner(&spOwner));

    auto ownerItem = spOwner.AsOrNull<CalendarDatePicker>();
    if (ownerItem)
    {
        BOOLEAN isEditable = FALSE;
        IFC_RETURN(ownerItem->get_IsEditable(&isEditable));
        *value = !isEditable;
    }
#endif

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePickerAutomationPeer::get_ValueImpl(_Out_ HSTRING* value)
{
    ctl::ComPtr<xaml::IUIElement> spOwner;
    IFC_RETURN(get_Owner(&spOwner));
    
    auto ownerItem = spOwner.AsOrNull<CalendarDatePicker>();
    IFCPTR_RETURN(ownerItem);

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    BOOLEAN isEditable = FALSE;
    IFC_RETURN(ownerItem->get_IsEditable(&isEditable));
    if (isEditable)
    {
        IFC_RETURN(ownerItem->get_Text(value));
        return S_OK;
    }
#endif

    IFC_RETURN(ownerItem->GetCurrentFormattedDate(value));
    
    return S_OK;
}

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
// Override generated SetValue to permit empty HSTRING (nullptr in WinRT) so UIA clients
// can clear a selected date via IValueProvider::SetValue(L"").
IFACEMETHODIMP CalendarDatePickerAutomationPeer::SetValue(_In_opt_ HSTRING value)
{
    HRESULT hr = S_OK;
    if (EventEnabledApiFunctionCallStart())
    {
        XamlTelemetry::PublicApiCall(true, reinterpret_cast<uint64_t>(this), "CalendarDatePickerAutomationPeer_SetValue", 0);
    }
    IFC(CheckThread());
    IFC(DefaultStrictApiCheck(this));
    IFC(SetValueImpl(value));
Cleanup:
    if (EventEnabledApiFunctionCallStop())
    {
        XamlTelemetry::PublicApiCall(false, reinterpret_cast<uint64_t>(this), "CalendarDatePickerAutomationPeer_SetValue", hr);
    }
    RRETURN(hr);
}
#endif

_Check_return_ HRESULT CalendarDatePickerAutomationPeer::SetValueImpl(_In_opt_ HSTRING value)
{
#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    ctl::ComPtr<xaml::IUIElement> spOwner;
    IFC_RETURN(get_Owner(&spOwner));

    auto ownerItem = spOwner.AsOrNull<CalendarDatePicker>();
    IFCPTR_RETURN(ownerItem);

    BOOLEAN isEditable = FALSE;
    IFC_RETURN(ownerItem->get_IsEditable(&isEditable));
    if (!isEditable)
    {
        ARG_NOTNULL_RETURN(value, "value");
        return E_NOTIMPL;
    }

    BOOLEAN isEnabled = FALSE;
    IFC_RETURN(IsEnabled(&isEnabled));
    if (!isEnabled)
    {
        return static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED);
    }

    // Commit explicitly so UIA SetValue parses and updates Date even when value matches
    // an uncommitted draft already present in CalendarDatePicker.Text.
    IFC_RETURN(ownerItem->CommitTextFromAutomation(value));
    return S_OK;
#else
    return E_NOTIMPL;
#endif
}