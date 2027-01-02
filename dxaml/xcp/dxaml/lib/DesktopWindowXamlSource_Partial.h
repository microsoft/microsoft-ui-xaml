// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "DesktopWindowXamlSource.g.h"
#include <fwd/Microsoft.UI.Xaml.hosting.h>
#include <Microsoft.UI.Content.h>
#include "XamlIsland_Partial.h"

namespace DirectUI
{
    class WindowsXamlManager;

    PARTIAL_CLASS(DesktopWindowXamlSource)
    {
        friend class DesktopWindowXamlSourceGenerated;

    public:
        DesktopWindowXamlSource();
        ~DesktopWindowXamlSource() override;

        // IClosable
        IFACEMETHOD(Close)() override;

    public:
        // Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop implementation
        IFACEMETHOD(get_SystemBackdrop)(_Outptr_result_maybenull_ ABI::Windows::UI::Composition::ICompositionBrush** systemBackdropBrush) override;
        IFACEMETHOD(put_SystemBackdrop)(_In_opt_ ABI::Windows::UI::Composition::ICompositionBrush* systemBackdropBrush) override;

        _Check_return_ HRESULT get_SystemBackdropImpl(_Outptr_result_maybenull_ xaml::Media::ISystemBackdrop** iSystemBackdrop);
        _Check_return_ HRESULT put_SystemBackdropImpl(_In_opt_ xaml::Media::ISystemBackdrop* iSystemBackdrop);

        _Check_return_ xaml_hosting::IXamlIslandRoot* GetXamlIslandRootNoRef();
        void PrepareToClose()
        {
            if (m_xamlIsland)
            {
                m_xamlIsland->PrepareToClose();
            }
        }
        _Check_return_ HRESULT UpdateContentIsland(bool initialize);

        // Captures the diagnostics identity used for the Remove signal. Call only while this object
        // (and a composing outer, if any) is alive.
        void EnsureDiagnosticsRootHandle();
        // Called by DesktopWindowImpl before Initialize(WindowId); a WinUI Window isn't a Win32 dialog host.
        void SetIsHostedByWindow() { m_isHostedByWindow = true; }

    private:
        _Check_return_ HRESULT InitializeImpl(_In_ mu::WindowId parentWnd);

        _Check_return_ HRESULT get_ContentImpl(_Outptr_ xaml::IUIElement** ppValue);
        _Check_return_ HRESULT put_ContentImpl(_In_opt_ xaml::IUIElement* pValue);

        _Check_return_ HRESULT get_SiteBridgeImpl(_Outptr_result_maybenull_ ixp::IDesktopChildSiteBridge** ppValue);

        _Check_return_ HRESULT NavigateFocusImpl(
            _In_ xaml_hosting::IXamlSourceFocusNavigationRequest* request,
            _Outptr_ xaml_hosting::IXamlSourceFocusNavigationResult** ppResult);

        _Check_return_ HRESULT get_HasFocusImpl(_Out_ boolean* pResult);

        _Check_return_ HRESULT get_ShouldConstrainPopupsToWorkAreaImpl(_Out_ boolean* pValue);
        _Check_return_ HRESULT put_ShouldConstrainPopupsToWorkAreaImpl(_In_ boolean value);

        _Check_return_ HRESULT GetGotFocusEventSourceNoRef(_Outptr_ GotFocusEventSourceType** ppEventSource) override;
        _Check_return_ HRESULT GetTakeFocusRequestedEventSourceNoRef(_Outptr_ TakeFocusRequestedEventSourceType** ppEventSource) override;

        _Check_return_ HRESULT AttachToWindow(_In_ HWND parentHwnd);
        _Check_return_ HRESULT CheckWindowingModelPolicy();

        static void FireFrameworkTelemetry();
        static void InstrumentUsage(_In_ bool fRemove);

    protected:

        _Check_return_ HRESULT Initialize() override;
        _Check_return_ HRESULT QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject) override;

    private:

        // Close() (app- or bridge-initiated) releases the island; later calls must not touch it.
        _Check_return_ HRESULT CheckNotClosed() const
        {
            return m_xamlIsland ? S_OK : RO_E_CLOSED;
        }

        HWND GetChildHwnd() const
        {
            return m_childHwnd;
        }

        _Check_return_ HRESULT get_FocusController(_Outptr_ xaml_hosting::IFocusController** ppValue) const;

        _Check_return_ HRESULT ConnectToHwndIslandSite(_In_ HWND parentHwnd);

        _Check_return_ HRESULT OnFocusControllerGotFocus(_In_ IInspectable* sender, _In_ IInspectable* args);
        _Check_return_ HRESULT OnFocusControllerLosingFocus(_In_ IInspectable* sender, _In_ IInspectable* args);

        _Check_return_ HRESULT ReleaseFocusController();
        _Check_return_ HRESULT InitializeFocusController();

        // Lets Win32 dialog navigation (IsDialogMessage) route keyboard input to the island and
        // Tab/Shift+Tab into and out of it. See microsoft-ui-xaml#9334.
        void InstallBridgeDialogSupport();
        void EnsureInputSiteDialogSupport();
        void RemoveInputSiteDialogSupport();
        void RemoveBridgeDialogSupport();
        LRESULT GetBridgeDialogCode(_In_opt_ const MSG* msg);
        _Check_return_ HRESULT OnBridgeEnteredByDialogNavigation(bool reverse, HWND dialog, HWND skipOrigin);
        bool IsXamlMovingFocus();
        bool HasFocusedXamlElement();
        static LRESULT CALLBACK BridgeWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    private:

        bool m_bClosed = false;
        bool m_initializedCalled = false;
        bool m_bridgeClosed {false};
        // Diagnostics identity, captured while the (possibly composed) object can still be queried.
        UINT64 m_diagnosticsRootHandle = 0; // InstanceHandle
        bool m_isHostedByWindow {false};
        bool m_addedBridgeTabStop {false};
        unsigned int m_navigateFocusDepth {0};
        ctl::ComPtr<xaml_hosting::IXamlIslandRoot> m_spXamlIslandRoot;
        ctl::ComPtr<ixp::IContentSiteBridge> m_contentBridge;
        ctl::ComPtr<ixp::IDesktopChildSiteBridge> m_contentBridgeDW;
        ctl::ComPtr<ixp::IDesktopSiteBridge> m_desktopBridge;

        HWND m_childHwnd = {};
        // The island's input HWND (a child of m_childHwnd) when hooked for dialog support.
        HWND m_inputSiteHwnd = {};

        ctl::ComPtr<DirectUI::XamlIsland> m_xamlIsland;

        ctl::ComPtr<xaml_hosting::IFocusController> m_spFocusController;
        ctl::ComPtr<TakeFocusRequestedEventSourceType> m_spLosingFocusEventSource;
        EventRegistrationToken m_losingFocusEventCookie = {};
        ctl::ComPtr<GotFocusEventSourceType> m_spGotFocusEventSource;
        EventRegistrationToken m_gotFocusEventCookie = {};
        EventRegistrationToken m_bridgeClosedToken {};
    };
}
