// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "XamlIsland.g.h"
#include <fwd/Microsoft.UI.Xaml.hosting.h>
#include <Microsoft.UI.Content.h>
#include <Microsoft.UI.Input.h>
#include "XAMLIslandRoot_Partial.h"

namespace DirectUI
{
    class WindowsXamlManager;

    PARTIAL_CLASS(XamlIsland)
    {
        friend class XamlIslandGenerated;

    public:
        XamlIsland();
        ~XamlIsland() override;

    public:
        _Check_return_ HRESULT Initialize() override;
        _Check_return_ HRESULT QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject) override;

        // IClosable
        IFACEMETHOD(Close)() override;

        _Check_return_ HRESULT get_ContentImpl(_Outptr_ xaml::IUIElement** ppValue);
        _Check_return_ HRESULT put_ContentImpl(_In_opt_ xaml::IUIElement* pValue);

        _Check_return_ HRESULT get_ContentIslandImpl(_Outptr_ ixp::IContentIsland **ppValue);

        _Check_return_ HRESULT get_ShouldConstrainPopupsToWorkAreaImpl(_Out_ boolean * pValue);
        _Check_return_ HRESULT put_ShouldConstrainPopupsToWorkAreaImpl(_In_opt_ boolean value);

        // Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop implementation
        IFACEMETHOD(get_SystemBackdrop)(_Outptr_result_maybenull_ ABI::Windows::UI::Composition::ICompositionBrush * *systemBackdropBrush) override;
        IFACEMETHOD(put_SystemBackdrop)(_In_opt_ ABI::Windows::UI::Composition::ICompositionBrush * systemBackdropBrush) override;

        _Check_return_ HRESULT get_SystemBackdropImpl(_Outptr_result_maybenull_ xaml::Media::ISystemBackdrop * *iSystemBackdrop);
        _Check_return_ HRESULT put_SystemBackdropImpl(_In_opt_ xaml::Media::ISystemBackdrop * iSystemBackdrop);

        _Check_return_ xaml_hosting::IXamlIslandRoot *GetXamlIslandRootNoRef();
        void PrepareToClose();

        // Captures the diagnostics identity used for the Remove signal. Call only while this object
        // (and a composing outer, if any) is alive.
        void EnsureDiagnosticsRootHandle();

        // Called in test scenarios when the ContentIsland is being disposed or recreated
        _Check_return_ HRESULT UpdateContentIsland(bool initialize);

    private:
        _Check_return_ HRESULT InitializeContentIsland();
        void ReleaseContentIslandResources();
        _Check_return_ HRESULT UpdateSystemBackdrop(bool connected);
        
        bool m_bClosed = false;
        bool m_isDestroying = false;
        // Diagnostics identity, captured while the (possibly composed) object can still be queried.
        UINT64 m_diagnosticsRootHandle = 0; // InstanceHandle

        ctl::ComPtr<WindowsXamlManager> m_spXamlCore;
        ctl::ComPtr<xaml_hosting::IXamlIslandRoot> m_spXamlIsland;
        XamlIslandRoot * m_xamlIslandRoot;
        CXamlIslandRoot * m_pXamlIslandCore{};
        ctl::ComPtr<ABI::Microsoft::UI::Input::IInputFocusController2> m_inputFocusController2;
        EventRegistrationToken m_focusNavigationRequestedToken = {};
        EventRegistrationToken m_islandConnectedToken = {};
        EventRegistrationToken m_islandDisconnectedToken = {};

        ctl::ComPtr<xaml::Media::ISystemBackdrop> m_systemBackdrop;
    };
}
