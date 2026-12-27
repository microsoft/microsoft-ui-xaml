// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "calendarviewitem.g.h"

namespace DirectUI
{

    PARTIAL_CLASS(CalendarViewItem)
    {

    public:
        // Handle the custom property changed event and call the OnPropertyChanged2 methods.
        _Check_return_ HRESULT OnPropertyChanged2(_In_ const PropertyChangedParams& args) override;

        // Called when a pointer makes a tap gesture on a ListViewBaseItem.
        IFACEMETHOD(OnTapped)(
            _In_ xaml_input::ITappedRoutedEventArgs* pArgs)
            override;

        // Handles when a key is pressed down on the CalendarView.
        IFACEMETHOD(OnKeyDown)(_In_ xaml_input::IKeyRoutedEventArgs* pArgs) override;
    
    protected:
        // Override OnCreateAutomationPeer()
        IFACEMETHOD(OnCreateAutomationPeer)(_Outptr_result_maybenull_ xaml_automation_peers::IAutomationPeer** returnValue);

#ifndef MUX_PRERELEASE
        // In Preview/Stable builds, Feature_ExperimentalApi metadata is stripped from the public WinMD.
        // Preserve the pre-existing Control runtime class name and interface map so C#/WinRT casts
        // (e.g. FocusManager.GetFocusedElement() / VisualTreeHelper.GetChild()) project as Control.
        _Check_return_ HRESULT GetRuntimeClassNameImpl(_Out_ HSTRING* pClassName) override;
        HRESULT QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject) override;
        INT GetImplementedIIDsCount() override;
        void CopyIIDsToArray(INT first, IID* pResult) override;
#endif

    public:
        _Check_return_ HRESULT GetDate(_Out_ wf::DateTime* pDate) override { return get_Date(pDate); }

#if DBG
        _Check_return_ HRESULT put_Date(wf::DateTime value) override;
#endif
    };
}
