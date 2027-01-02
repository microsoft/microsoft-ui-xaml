// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "DesktopWindowXamlSource.g.h"
#include "WindowsXamlManager_Partial.h"
#include "Window_Partial.h"

#include <DependencyLocator.h>
#include <FrameworkTheming.h>

#include "FrameworkApplication_Partial.h"
#include "XAMLIslandRoot_Partial.h"
#include <windows.ui.composition.interop.h>
#include "IFocusController.h"
#include "DXamlServices.h"
#include "winpal.h"
#include "DiagnosticsInterop.h"
#include "focusmgr.h"
#include "KeyboardAcceleratorUtility.h"
#include "XamlTraceLogging.h"
#include "RuntimeProfiler.h"
#include "DCompTreeHost.h"
#include "SystemBackdrop.g.h"
#include <windowing.h>
#include <Windows.UI.Composition.h>
#include <WRLHelper.h>
#include <NavigateFocusResult.h>
#include "XamlTelemetry.h"
#include "XamlSourceFocusNavigationRequest.g.h"

using namespace DirectUI;

namespace DirectUI
{
    _Check_return_ IActivationFactory *CreateActivationFactory_XamlIsland();
}

_Check_return_ HRESULT DesktopWindowXamlSource::InitializeImpl(_In_ mu::WindowId parentWnd)
{
    PerfXamlEvent_RAII perfXamlEvent(reinterpret_cast<uint64_t>(this), "DWXS::Initialize", true);

    HWND parentHwnd;

    IFC_RETURN(Windowing_GetWindowFromWindowId(parentWnd, &parentHwnd));

    return AttachToWindow(parentHwnd);
}

_Check_return_ HRESULT DesktopWindowXamlSource::get_SiteBridgeImpl(_Outptr_result_maybenull_ ixp::IDesktopChildSiteBridge** ppValue)
{
    return m_contentBridgeDW.CopyTo(ppValue);
}

_Check_return_ HRESULT DesktopWindowXamlSource::AttachToWindow(_In_ HWND parentHwnd)
{
    IFC_RETURN(CheckThread());

    if (m_bClosed)
    {
        // Note 1:
        // The core could have been closed at this point
        // Do not use ErrorHelper::OriginateErrorUsingResourceID to be safe.
        //
        // Note 2:
        // NOTRACE here is important. The pattern is that OriginateError will return the reported
        // error as its own return code. This allows callers to call OriginateError() and propagate
        // the error as a single step. We need to NOTRACE here so that the captured error context
        // begins at the caller of OriginateError().
        //
        IFC_NOTRACE_RETURN(ErrorHelper::OriginateError(
            E_UNEXPECTED,
            wrl_wrappers::HStringReference(L"Cannot attach to a window when the DesktopWindowXamlSource instance has been closed").Get()));
    }

    const DWORD windowThreadId = ::GetWindowThreadProcessId(parentHwnd, nullptr /* lpProcessId*/ );
    if (::GetCurrentThreadId() != windowThreadId)
    {
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(
            E_UNEXPECTED,
            ERROR_DESKTOPWINDOWXAMLSOURCE_WINDOW_IS_ON_DIFFERENT_THREAD));
    }

    //Initialize island will configure the core window when starting the framework application on the current thread.
    IFC_RETURN(ConnectToHwndIslandSite(parentHwnd));

    return S_OK;
}

DesktopWindowXamlSource::DesktopWindowXamlSource()
{
}

DesktopWindowXamlSource::~DesktopWindowXamlSource()
{
    VERIFYHR(Close());
}

void DesktopWindowXamlSource::EnsureDiagnosticsRootHandle()
{
    if (m_diagnosticsRootHandle == 0)
    {
        m_diagnosticsRootHandle = Diagnostics::DiagnosticsInterop::GetRootHandle(ctl::iinspectable_cast(this));
    }
}

_Check_return_ HRESULT DesktopWindowXamlSource::QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject)
{
    return __super::QueryInterfaceImpl(iid, ppObject);
}

_Check_return_ HRESULT DesktopWindowXamlSource::CheckWindowingModelPolicy()
{
    AppPolicyWindowingModel policy = AppPolicyWindowingModel_None;
    LONG status = AppPolicyGetWindowingModel(GetCurrentThreadEffectiveToken(), &policy);
    if (status != ERROR_SUCCESS)
    {
        IFC_RETURN(E_FAIL);
    }

    if (policy != AppPolicyWindowingModel_ClassicDesktop)
    {
        // This thread was already initialized in the past
        // We don't support this as there are issues with Xaml statics
        //
        // Note 1:
        // The core could have been closed at this point
        // Do not use ErrorHelper::OriginateErrorUsingResourceID to be safe.
        //
        // Note 2:
        // NOTRACE here is important. The pattern is that OriginateError will return the reported
        // error as its own return code. This allows callers to call OriginateError() and propagate
        // the error as a single step. We need to NOTRACE here so that the captured error context
        // begins at the caller of OriginateError().
        //
        IFC_NOTRACE_RETURN(ErrorHelper::OriginateError(
            __HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED),
            wrl_wrappers::HStringReference(L"Cannot activate DesktopWindowXamlSource. This type cannot be used in a UWP app. See: https://go.microsoft.com/fwlink/?linkid=875495").Get()));
    }

    return S_OK;
}

#define FIREFRAMEWORKTELEMETRY_UNINITIALIZED    0x80000000

void DesktopWindowXamlSource::FireFrameworkTelemetry()
{
    //  Getting a bitmask of the interesting loaded frameworks on this process

    struct
    {
        const wchar_t * pszLibraryName;
        DWORD fdwMask;
    } ScanList[] =
    {
        { L"system.windows.forms.dll",     0x1 },
        { L"system.windows.forms.ni.dll",  0x1 },
        { L"presentationframework.dll",    0x2 },
        { L"presentationframework.ni.dll", 0x2 },
    };

    //  Setting uninitialized bit to force sending event even on 'no frameworks' case
    static DWORD    fdwPreviouslyReportedMask = FIREFRAMEWORKTELEMETRY_UNINITIALIZED;
    DWORD           fdwLoadedFrameworkMask = (fdwPreviouslyReportedMask & (~FIREFRAMEWORKTELEMETRY_UNINITIALIZED));

    for (UINT ii = 0; ii < _countof(ScanList); ii++)
    {
        // Have we already reported this framework?
        if (0 == (fdwLoadedFrameworkMask & ScanList[ii].fdwMask))
        {
            // Nope.  Is this binary loaded in the process?
            if (NULL != GetModuleHandle(ScanList[ii].pszLibraryName))
            {
                fdwLoadedFrameworkMask |= ScanList[ii].fdwMask;
            }
        }
    }

    if (fdwPreviouslyReportedMask == fdwLoadedFrameworkMask)
    {
        //  Nothing new to report
        return;
    }

    //  Updating reported mask, filtering out MSB
    fdwPreviouslyReportedMask = fdwLoadedFrameworkMask;

    //  Fire event!
    TraceLoggingWrite(
        g_hTraceProvider,
        "DesktopWindowXamlSource-LoadedFrameworks",
        TraceLoggingDescription("Reporting loaded libraries upon DWXS activation."),
        TraceLoggingUInt32(((UINT32)fdwLoadedFrameworkMask), "LoadedFrameworkMask"),
        TraceLoggingBoolean(TRUE, "UTCReplace_AppSessionGuid"),
        TelemetryPrivacyDataTag(PDT_ProductAndServicePerformance),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES));
}

void DesktopWindowXamlSource::InstrumentUsage(_In_ bool fRemove)
{
    static LONG     cActive = 0;
    static LONG     cMax = 0;

    FireFrameworkTelemetry();

    if (fRemove)
    {
        ::InterlockedDecrement(&cActive);
    }
    else
    {
        LONG    cCurrent = ::InterlockedIncrement(&cActive);

        if (cCurrent > cMax)
        {
            cMax = cCurrent;

            //  Fire event that says we've established a new max.
            TraceLoggingWrite(
                g_hTraceProvider,
                "DesktopWindowXamlSource-NewMaxActive",
                TraceLoggingDescription("Set new max active DesktopWindowXamlSource counts."),
                TraceLoggingUInt32(((UINT32)cCurrent), "NewMaxValue"),
                TraceLoggingBoolean(TRUE, "UTCReplace_AppSessionGuid"),
                TelemetryPrivacyDataTag(PDT_ProductAndServicePerformance),
                TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES));
        }

        //  Count marker for DesktopWindowXamlSource
        __RP_Marker_ClassByName("DesktopWindowXamlSource")
    }
}

_Check_return_ HRESULT DesktopWindowXamlSource::Initialize()
{
    IFC_RETURN(WeakReferenceSourceNoThreadId::Initialize());

    IFC_RETURN(CheckThread());

    IFC_RETURN(ctl::make<DirectUI::XamlIsland>(&m_xamlIsland));
    m_spXamlIslandRoot = GetXamlIslandRootNoRef();
    m_spXamlIslandRoot.Cast<DirectUI::XamlIslandRoot>()->SetOwner(ctl::iinspectable_cast(this));

    // In a C# desktop app, the DesktopXamlIslandSource isn't exposed to the app. Peg this peer so it doesn't get released
    // when the GC does garbage collection. There's a m_owner WeakRef pointer on DirectUI::XamlIslandRoot that points to this
    // DesktopWindowXamlSource, which we need to preserve to keep VS live visual tree working.
    SetReferenceTrackerPeg();

    // This will make sure that it doesn't get cleared off thread in WeakReferenceSourceNoThreadId::OnFinalReleaseOffThread()
    // as it has thread-local variables and needs to be disposed off by the same thread
    AddToReferenceTrackingList();

    IFC_RETURN(InitializeFocusController());

    ctl::ComPtr<XamlIslandRoot> xamlIslandRoot = m_spXamlIslandRoot.Cast<XamlIslandRoot>();
    CFocusManager* focusManager = VisualTree::GetFocusManagerForElement(xamlIslandRoot->GetHandle());
    focusManager->SetCanTabOutOfPlugin(true);

    InstrumentUsage(false); // false -> adding
    m_initializedCalled = true;
    return S_OK;
}

wsy::VirtualKeyModifiers GetVirtualKeyModifiers()
{
    wsy::VirtualKeyModifiers result = {};
    byte keyboardState[256] = {};
    if (!::GetKeyboardState(keyboardState))
    {
        return result;
    }
    if (keyboardState[VK_SHIFT] & 0x80)
    {
        result |= wsy::VirtualKeyModifiers::VirtualKeyModifiers_Shift;
    }
    if (keyboardState[VK_CONTROL] & 0x80)
    {
        result |= wsy::VirtualKeyModifiers::VirtualKeyModifiers_Control;
    }
    if (keyboardState[VK_MENU] & 0x80)
    {
        result |= wsy::VirtualKeyModifiers::VirtualKeyModifiers_Menu;
    }
    return result;
}

// Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop implementation
IFACEMETHODIMP DesktopWindowXamlSource::get_SystemBackdrop(_Outptr_result_maybenull_ ABI::Windows::UI::Composition::ICompositionBrush** systemBackdropBrush)
{
    ARG_VALIDRETURNPOINTER(systemBackdropBrush);
    *systemBackdropBrush = nullptr;

    IFC_RETURN(CheckThread());

    if (m_xamlIsland)
    {
        IFC_RETURN(m_xamlIsland->get_SystemBackdrop(systemBackdropBrush));
    }

    return S_OK;
}

IFACEMETHODIMP DesktopWindowXamlSource::put_SystemBackdrop(_In_opt_ ABI::Windows::UI::Composition::ICompositionBrush* systemBackdropBrush)
{
    IFC_RETURN(CheckThread());

    if (m_xamlIsland)
    {
        IFC_RETURN(m_xamlIsland->put_SystemBackdrop(systemBackdropBrush));
    }
    else if (systemBackdropBrush)
    {
        IFC_RETURN(ErrorHelper::OriginateError(
            E_UNEXPECTED,
            wrl_wrappers::HStringReference(L"Cannot set non-null SystemBackdrop when the DesktopWindowXamlSource instance has been closed").Get()));
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowXamlSource::get_SystemBackdropImpl(_Outptr_result_maybenull_ xaml::Media::ISystemBackdrop** iSystemBackdrop)
{
    *iSystemBackdrop = nullptr;

    if (m_xamlIsland)
    {
        IFC_RETURN(m_xamlIsland->get_SystemBackdropImpl(iSystemBackdrop));
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowXamlSource::put_SystemBackdropImpl(_In_opt_ xaml::Media::ISystemBackdrop* iSystemBackdrop)
{
    if (m_bClosed)
    {
        if (iSystemBackdrop == nullptr)
        {
            // Close disconnects the backdrop itself.
            return S_OK;
        }

        IFC_RETURN(ErrorHelper::OriginateError(
            E_UNEXPECTED,
            wrl_wrappers::HStringReference(L"Cannot set non-null SystemBackdrop when the DesktopWindowXamlSource instance has been closed").Get()));
    }

    IFC_RETURN(m_xamlIsland->put_SystemBackdropImpl(iSystemBackdrop));

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowXamlSource::get_ContentImpl(_Outptr_ xaml::IUIElement** ppValue)
{
    *ppValue = nullptr;

    if (m_xamlIsland)
    {
        IFC_RETURN(m_xamlIsland->get_ContentImpl(ppValue));
    }

    return S_OK;
}


_Check_return_ HRESULT DesktopWindowXamlSource::put_ContentImpl(_In_opt_ xaml::IUIElement* pValue)
{
    if (m_bClosed)
    {
        if (pValue == nullptr)
        {
            // After Close(), the underlying XamlIsland and its core CXamlIslandRoot have been
            // disposed (m_contentRoot is null), and Close() has already released the content via
            // the still-live m_spXamlIslandRoot peer. A later Content=null from an IClosable.Close
            // caller is therefore a benign, idempotent no-op -- treat as such.
            return S_OK;
        }

        // Setting non-null Content on a closed instance is invalid (there is no Re-Open API and
        // forwarding would AV inside CXamlIslandRoot::SetPublicRootVisual after the core element's
        // m_contentRoot has been nulled by Close -> m_xamlIsland->Close). Originate a clean stowed
        // exception (via a normal IFC_RETURN so the failure is traced) so the Watson signal names
        // the cause instead of presenting as an AV in VisualTree::SetPublicRootVisual.
        IFC_RETURN(ErrorHelper::OriginateError(
            E_UNEXPECTED,
            wrl_wrappers::HStringReference(L"Cannot set non-null Content when the DesktopWindowXamlSource instance has been closed").Get()));
    }

    if (m_childHwnd && pValue)
    {
        ctl::ComPtr<xaml::IFrameworkElement> contentAsFE;
        IFC_RETURN(ctl::do_query_interface(contentAsFE, pValue));

        auto contentCoreDO = contentAsFE.Cast<FrameworkElement>()->GetHandle();

        // https://task.ms/43100993: In a Xaml island, we have no access to a bridge or HWND to
        // enforce the LTR layout that Xaml needs to perform layout correctly.
        // Until Xaml correctly handles the RTL coordinate space, this will lead to issues with input and
        // output, as the underlying HWND will be in RTL, so we use a custom path here since we have
        // the bridge. Once RTL is properly handled, we can switch to using the XamlIsland method.
        if (contentCoreDO->IsPropertyDefault(contentCoreDO->GetPropertyByIndexInline(KnownPropertyIndex::FrameworkElement_FlowDirection)) &&
            (GetWindowLong(m_childHwnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL))
        {
            IFC_RETURN(contentAsFE->put_FlowDirection(xaml::FlowDirection_RightToLeft));
        }
    }

    IFC_RETURN(m_spXamlIslandRoot->put_Content(pValue));
    return S_OK;
}

_Check_return_ xaml_hosting::IXamlIslandRoot* DesktopWindowXamlSource::GetXamlIslandRootNoRef()
{
    return m_xamlIsland->GetXamlIslandRootNoRef();
}

IFACEMETHODIMP DesktopWindowXamlSource::Close()
{
    if (m_bClosed)
    {
        return S_OK;
    }

    IFC_RETURN(CheckThread());

    m_bClosed = true;

    // Runs before the other teardown steps so the bridge never keeps a pointer to a closed instance.
    RemoveBridgeDialogSupport();

    if (m_initializedCalled)
    {
        InstrumentUsage(true); // true -> removing
    }

    IFC_RETURN(ReleaseFocusController());

    if (m_contentBridgeDW)
    {
        ctl::ComPtr<mu::IClosableNotifier> closableNotifier;
        IFCFAILFAST(m_contentBridgeDW.As(&closableNotifier));
        IGNOREHR(closableNotifier->remove_FrameworkClosed(m_bridgeClosedToken));
    }

    if (m_spXamlIslandRoot)
    {
        // Release the user's element tree while the island core is still valid. XamlIsland::Close()
        // -> CXamlIslandRoot::Dispose() drops only the *core* public root visual; it does NOT clear
        // the DXaml-side ContentManager.m_Content (a strong TrackerPtr on the XamlIslandRoot peer,
        // which m_spXamlIslandRoot keeps alive for this DesktopWindowXamlSource's lifetime). Clear
        // it here, before the core is disposed below, so the tree is not pinned until this
        // DesktopWindowXamlSource is destroyed and the post-Close put_Content(nullptr) guard
        // remains a true no-op.
        m_xamlIsland->PrepareToClose();
        IFCFAILFAST(m_spXamlIslandRoot->put_Content(nullptr));
    }

    if (m_xamlIsland)
    {
        IFCFAILFAST(m_xamlIsland->Close());
        m_xamlIsland = nullptr;
    }

    // The island reports its own removal; match the Add for this source's distinct identity. Remove by
    // the handle captured at Add: this can run from the destructor, where a composed outer object is
    // already gone and can't be queried for its identity.
    if (auto interop = Diagnostics::GetDiagnosticsInterop(false))
    {
        interop->SignalRootRemoved(m_diagnosticsRootHandle);
    }

    // Dispose of the content bridge
    if (m_contentBridge && !m_bridgeClosed)
    {
        ctl::ComPtr<wf::IClosable> spClosable;
        IFCFAILFAST(m_contentBridge.As(&spClosable));

        m_contentBridge = nullptr;
        IFCFAILFAST(spClosable->Close());
    }
    m_desktopBridge = nullptr;
    m_contentBridgeDW = nullptr;

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowXamlSource::UpdateContentIsland(bool initialize)
{
    if (!initialize)
    {
        IFC_RETURN(ReleaseFocusController());
        // The island's input HWND goes away with the island; the rebuilt island gets a new one.
        RemoveInputSiteDialogSupport();
    }

    IFC_RETURN(m_xamlIsland->UpdateContentIsland(initialize));

    if (initialize)
    {
        IFC_RETURN(InitializeFocusController());

        if (m_desktopBridge)
        {
            auto pXamlIslandCore = static_cast<CXamlIslandRoot*>(m_spXamlIslandRoot.Cast<XamlIslandRoot>()->GetHandle());
            IFC_RETURN(m_desktopBridge->Connect(pXamlIslandCore->GetContentIsland()));
            EnsureInputSiteDialogSupport();
        }
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowXamlSource::InitializeFocusController()
{
    ctl::ComPtr<IInspectable> spInsp;
    IFC_RETURN(m_spXamlIslandRoot->get_FocusController(&spInsp));
    IFC_RETURN(spInsp.As(&m_spFocusController));
    IFC_RETURN(m_spFocusController->add_GotFocus(
        Microsoft::WRL::Callback<xaml_hosting::FocusNavigatedEventHandler>(
            this, &DesktopWindowXamlSource::OnFocusControllerGotFocus).Get(),
        &m_gotFocusEventCookie));
    IFC_RETURN(m_spFocusController->add_LosingFocus(
        Microsoft::WRL::Callback<xaml_hosting::FocusDepartingEventHandler>(
            this, &DesktopWindowXamlSource::OnFocusControllerLosingFocus).Get(),
        &m_losingFocusEventCookie));
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowXamlSource::ReleaseFocusController()
{
    if (m_spFocusController)
    {
        if (m_gotFocusEventCookie.value != 0)
        {
            IFC_RETURN(m_spFocusController->remove_GotFocus(m_gotFocusEventCookie));
            m_gotFocusEventCookie = {};
        }
        if (m_losingFocusEventCookie.value != 0)
        {
            IFC_RETURN(m_spFocusController->remove_LosingFocus(m_losingFocusEventCookie));
            m_losingFocusEventCookie = {};
        }
        m_spFocusController = nullptr;
    }
    return S_OK;
}

// Pre-generate a nullable MUC.LayoutDirection type, to be used for ContentSiteBridge.LayoutDirectionOverride
REFERENCE_ELEMENT_NAME_IMPL(ixp::ContentLayoutDirection, L"Microsoft.UI.Content.ContentLayoutDirection");

_Check_return_ HRESULT DesktopWindowXamlSource::ConnectToHwndIslandSite(_In_ HWND parentHwnd)
{
    // Create / access composition island
    DirectUI::XamlIslandRoot* xamlIslandRoot = m_spXamlIslandRoot.Cast<XamlIslandRoot>();

    // Get the XamlIslandRoot
    CXamlIslandRoot* pXamlIslandCore = static_cast<CXamlIslandRoot*>(xamlIslandRoot->GetHandle());

    ctl::ComPtr<ixp::IDesktopChildSiteBridgeStatics> bridgeStatics;
    IFC_RETURN(ActivationFactoryCache::GetActivationFactoryCache()->GetDesktopChildSiteBridgeStatics(&bridgeStatics));

    DCompTreeHost* dcompTreeHost = pXamlIslandCore->GetDCompTreeHost();
    WUComp::ICompositor* compositor = dcompTreeHost->GetCompositor();
    FAIL_FAST_ASSERT(compositor);

    // Create DesktopChildSiteBridgeFactory
    ABI::Microsoft::UI::WindowId parentWindowId;
    IFC_RETURN(Windowing_GetWindowIdFromWindow(parentHwnd, &parentWindowId));
    IFC_RETURN(bridgeStatics->Create(
        compositor,
        parentWindowId,
        m_contentBridgeDW.ReleaseAndGetAddressOf()));

    IFCFAILFAST(m_contentBridgeDW.As(&m_contentBridge));
    IFCFAILFAST(m_contentBridgeDW.As(&m_desktopBridge));

    wrl::ComPtr<ixp::IContentIsland> contentIsland = pXamlIslandCore->GetContentIsland();

    IFC_RETURN(m_desktopBridge->Connect(contentIsland.Get()));

    ABI::Microsoft::UI::WindowId windowId;
    IFC_RETURN(m_desktopBridge->get_WindowId(&windowId));
    RemoveBridgeDialogSupport(); // In case a previous bridge is being replaced.
    IFC_RETURN(Windowing_GetWindowFromWindowId(windowId, &m_childHwnd));

    InstallBridgeDialogSupport();

    // Show and resize the bridge to fill the main window.
    RECT rcClient;
    if (!::GetClientRect(parentHwnd, &rcClient))
    {
        IFCFAILFAST(HRESULT_FROM_WIN32(GetLastError()));
    }
    if (!::SetWindowPos(m_childHwnd, NULL, 0, 0, rcClient.right, rcClient.bottom,
        SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_NOZORDER | SWP_SHOWWINDOW))
    {
        IFCFAILFAST(HRESULT_FROM_WIN32(GetLastError()));
    }

    // Now that we've initialized the DesktopWindowXamlBridge, it's safe to tell the XamlIslandRoot to
    // do the initialization it needs which depends on it being property setup (eg setting up WindowInformation).
    pXamlIslandCore->OnPostDesktopWindowContentBridgeInitialized(m_contentBridgeDW.Get());

    // Note: This can only happen after we've told the XamlIslandRoot about the bridge.
    IFC_RETURN(pXamlIslandCore->ForceLTRLayoutDirection());

    if (auto interop = Diagnostics::GetDiagnosticsInterop(false))
    {
        EnsureDiagnosticsRootHandle();
        interop->SignalRootMutation(ctl::iinspectable_cast(this), VisualMutationType::Add);
    }

    pXamlIslandCore->InitializeNonClientPointerSource(parentWindowId);

    ctl::ComPtr<xaml::IUIElement> content;
    IFC_RETURN(get_Content(&content));

    if (m_childHwnd && content)
    {
        auto contentAsFE = content.AsOrNull<xaml::IFrameworkElement>();

        contentAsFE->put_FlowDirection(
            (GetWindowLong(m_childHwnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) ?
            xaml::FlowDirection_RightToLeft :
            xaml::FlowDirection_LeftToRight);
    }

    {
        ctl::ComPtr<mu::IClosableNotifier> closableNotifier;
        IFCFAILFAST(m_contentBridgeDW.As(&closableNotifier));

        // It's safe to capture "this" because we remove the event subscription from the dtor.
        auto frameworkClosedCallback = [this]() mutable -> HRESULT
        {
            this->m_bridgeClosed = true;
            IFCFAILFAST(this->Close());
            return S_OK;
        };

        IFCFAILFAST(closableNotifier->add_FrameworkClosed(
            WRLHelper::MakeAgileCallback<mu::IClosableNotifierHandler>(frameworkClosedCallback).Get(),
            &m_bridgeClosedToken));
    }

    return S_OK;
}

namespace
{
    constexpr wchar_t c_bridgeOwnerProp[] = L"Microsoft.UI.Xaml.DesktopWindowXamlSource.Owner";
    constexpr wchar_t c_bridgePrevWndProcProp[] = L"Microsoft.UI.Xaml.DesktopWindowXamlSource.PrevWndProc";
    // Set on a bridge while it passes dialog focus on to the next control (its island has nothing focusable).
    // The value is the bridge that started the skip, so a run of empty islands stops when it comes back around.
    constexpr wchar_t c_bridgeSkippingProp[] = L"Microsoft.UI.Xaml.DesktopWindowXamlSource.Skipping";

    bool IsKeyDown(int virtualKey)
    {
        return (::GetKeyState(virtualKey) & 0x8000) != 0;
    }

    // The bridge forwards Win32 focus to its island input HWND (a child), so "the island has focus"
    // means focus is on the bridge or one of its descendants.
    bool IsFocusWithin(HWND bridge)
    {
        const HWND focus = ::GetFocus();
        return focus && (focus == bridge || ::IsChild(bridge, focus));
    }

    // Returns the island that started an in-progress empty-island skip, if 'previous' (or the bridge it's
    // hosted in) is passing focus on as part of one.
    HWND GetSkipOrigin(HWND previous)
    {
        for (HWND window = previous; window; window = ::GetParent(window))
        {
            if (const HWND origin = static_cast<HWND>(::GetPropW(window, c_bridgeSkippingProp)))
            {
                return origin;
            }
            if (!(::GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD))
            {
                break;
            }
        }
        return nullptr;
    }

    // Routes 'hwnd' through 'wndProc' (BridgeWndProc). Returns false (and leaves the window untouched) on failure.
    bool HookDialogSupportWindow(HWND hwnd, void* owner, WNDPROC wndProc)
    {
        if (!hwnd || ::GetPropW(hwnd, c_bridgePrevWndProcProp))
        {
            return false;
        }

        // Store the properties before swapping the window procedure: BridgeWndProc can't forward to the
        // window's own procedure without them.
        const LONG_PTR currentWndProc = ::GetWindowLongPtrW(hwnd, GWLP_WNDPROC);
        if (!currentWndProc ||
            !::SetPropW(hwnd, c_bridgePrevWndProcProp, reinterpret_cast<HANDLE>(currentWndProc)))
        {
            return false;
        }
        if (!::SetPropW(hwnd, c_bridgeOwnerProp, static_cast<HANDLE>(owner)))
        {
            ::RemovePropW(hwnd, c_bridgePrevWndProcProp);
            return false;
        }

        const LONG_PTR replacedWndProc = ::SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(wndProc));
        if (replacedWndProc != currentWndProc)
        {
            // Failed (0), or the window procedure changed underneath us; undo.
            if (replacedWndProc)
            {
                ::SetWindowLongPtrW(hwnd, GWLP_WNDPROC, replacedWndProc);
            }
            ::RemovePropW(hwnd, c_bridgeOwnerProp);
            ::RemovePropW(hwnd, c_bridgePrevWndProcProp);
            return false;
        }
        return true;
    }

    void UnhookDialogSupportWindow(HWND hwnd, void* owner, WNDPROC wndProc)
    {
        // The HWND may have been destroyed and its handle reused, so only touch a window this owner hooked.
        if (!hwnd || !::IsWindow(hwnd) || ::GetPropW(hwnd, c_bridgeOwnerProp) != owner)
        {
            return;
        }

        ::RemovePropW(hwnd, c_bridgeOwnerProp);
        ::RemovePropW(hwnd, c_bridgeSkippingProp);

        // Only unhook if nobody has subclassed the window after us. Otherwise 'wndProc' intentionally
        // stays in the chain (it lives in this DLL) and just forwards to the previous window procedure.
        const auto prevWndProc = ::GetPropW(hwnd, c_bridgePrevWndProcProp);
        if (prevWndProc &&
            ::GetWindowLongPtrW(hwnd, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(wndProc))
        {
            ::SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(prevWndProc));
            ::RemovePropW(hwnd, c_bridgePrevWndProcProp);
        }
    }

    UINT GetMoveToNextDialogControlMessage()
    {
        static const UINT message = ::RegisterWindowMessageW(L"Microsoft.UI.Xaml.DesktopWindowXamlSource.MoveToNextDialogControl");
        return message;
    }

    void MoveToNextDialogControl(HWND bridge, HWND dialog, bool reverse)
    {
        if (!IsFocusWithin(bridge) || !::IsWindow(dialog) || !::IsChild(dialog, bridge))
        {
            ::RemovePropW(bridge, c_bridgeSkippingProp);
            return;
        }

        // The property stays set during the move, so if the next control is another empty island it continues
        // the same skip instead of starting a new one (see OnBridgeEnteredByDialogNavigation).
        if (::GetClassLongPtrW(dialog, GCW_ATOM) == reinterpret_cast<ULONG_PTR>(WC_DIALOG))
        {
            // Real dialogs also update the default push button.
            ::SendMessageW(dialog, WM_NEXTDLGCTL, reverse ? 1 : 0, FALSE);
        }
        else if (const HWND next = ::GetNextDlgTabItem(dialog, bridge, reverse))
        {
            // Match the dialog manager's focus change: an edit control gets its text selected.
            if (::SendMessageW(next, WM_GETDLGCODE, 0, 0) & DLGC_HASSETSEL)
            {
                ::SendMessageW(next, EM_SETSEL, 0, -1);
            }
            ::SetFocus(next);
        }
        ::RemovePropW(bridge, c_bridgeSkippingProp);
    }

    bool IsDialogNavigatingIntoBridge(HWND dialog, HWND bridge, HWND previous, bool reverse)
    {
        return ::IsChild(dialog, previous) && ::GetNextDlgTabItem(dialog, previous, reverse) == bridge;
    }

    // Returns the dialog-manager window whose Tab/Shift+Tab is moving focus to the bridge from 'previous', or null.
    // Checking the dialog's own tab order excludes focus returning from HWNDs hosted inside the island. The
    // window running IsDialogMessage may be any ancestor (e.g. a CFormView or child dialog), so check each one.
    HWND FindDialogNavigatingIntoBridge(HWND bridge, HWND previous, bool reverse)
    {
        if (!previous || !IsKeyDown(VK_TAB) || previous == bridge || ::IsChild(bridge, previous))
        {
            return nullptr;
        }

        auto getDialogParent = [](HWND window)
        {
            return (::GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD) ? ::GetParent(window) : nullptr;
        };

        HWND dialog = ::GetParent(bridge);
        while (dialog && !IsDialogNavigatingIntoBridge(dialog, bridge, previous, reverse))
        {
            dialog = getDialogParent(dialog);
        }

        // A dialog's tab order includes the controls inside its WS_EX_CONTROLPARENT children, so the
        // innermost match may just be part of an outer dialog's traversal. Use the outermost such dialog,
        // so skipping an empty island continues in the outer tab order instead of wrapping in the child.
        // Only real dialogs count: a frame window around a CFormView matches too, but doesn't run
        // IsDialogMessage itself.
        for (HWND scope = dialog; scope && (::GetWindowLongPtrW(scope, GWL_EXSTYLE) & WS_EX_CONTROLPARENT);)
        {
            scope = getDialogParent(scope);
            if (scope &&
                ::GetClassLongPtrW(scope, GCW_ATOM) == reinterpret_cast<ULONG_PTR>(WC_DIALOG) &&
                IsDialogNavigatingIntoBridge(scope, bridge, previous, reverse))
            {
                dialog = scope;
            }
        }
        return dialog;
    }
}

// Hosts that run IsDialogMessage (e.g. MFC CDialog) ask the focused child for WM_GETDLGCODE before
// dispatching keyboard input. The bridge HWND (and the island input HWND it forwards focus to) don't
// answer, so the dialog consumes WM_CHAR/arrow keys and treats the island as a non-tab-stop. Hook those
// windows so the island participates in dialog keyboard navigation. See microsoft-ui-xaml#9334.
// Known limitation: Enter/Escape still go to the dialog (default/cancel button); see microsoft-ui-xaml#13362.
// TODO(https://github.com/microsoft/microsoft-ui-xaml/issues/13361): Remove once DesktopChildSiteBridge (IXP)
// answers WM_GETDLGCODE itself.
void DesktopWindowXamlSource::InstallBridgeDialogSupport()
{
    // A WinUI Window has no Win32 dialog loop, so its island doesn't need this.
    if (m_isHostedByWindow || !m_childHwnd || !HookDialogSupportWindow(m_childHwnd, this, &BridgeWndProc))
    {
        return;
    }

    const LONG_PTR style = ::GetWindowLongPtrW(m_childHwnd, GWL_STYLE);
    m_addedBridgeTabStop = !(style & WS_TABSTOP);
    if (m_addedBridgeTabStop)
    {
        ::SetWindowLongPtrW(m_childHwnd, GWL_STYLE, style | WS_TABSTOP);
    }

    EnsureInputSiteDialogSupport();
}

// The island's input HWND exists once the island is connected, which may be after the bridge is hooked,
// so this is also called when the bridge gets focus or a new child.
void DesktopWindowXamlSource::EnsureInputSiteDialogSupport()
{
    if (m_bClosed || !m_spXamlIslandRoot || !m_childHwnd || !::GetPropW(m_childHwnd, c_bridgeOwnerProp))
    {
        return;
    }

    auto islandRoot = static_cast<CXamlIslandRoot*>(m_spXamlIslandRoot.Cast<XamlIslandRoot>()->GetHandle());
    const HWND inputHwnd = CInputServices::GetUnderlyingInputHwndFromIslandInputSite(islandRoot->GetIslandInputSite().Get());
    if (!inputHwnd || inputHwnd == m_inputSiteHwnd || !::IsChild(m_childHwnd, inputHwnd))
    {
        return;
    }

    if (m_inputSiteHwnd)
    {
        UnhookDialogSupportWindow(m_inputSiteHwnd, this, &BridgeWndProc);
        m_inputSiteHwnd = nullptr;
    }
    if (HookDialogSupportWindow(inputHwnd, this, &BridgeWndProc))
    {
        m_inputSiteHwnd = inputHwnd;
    }
}

void DesktopWindowXamlSource::RemoveInputSiteDialogSupport()
{
    UnhookDialogSupportWindow(m_inputSiteHwnd, this, &BridgeWndProc);
    m_inputSiteHwnd = nullptr;
}

void DesktopWindowXamlSource::RemoveBridgeDialogSupport()
{
    RemoveInputSiteDialogSupport();

    if (!m_childHwnd || !::IsWindow(m_childHwnd))
    {
        return;
    }

    if (m_addedBridgeTabStop && ::GetPropW(m_childHwnd, c_bridgeOwnerProp) == this)
    {
        ::SetWindowLongPtrW(m_childHwnd, GWL_STYLE, ::GetWindowLongPtrW(m_childHwnd, GWL_STYLE) & ~WS_TABSTOP);
    }
    m_addedBridgeTabStop = false;
    UnhookDialogSupportWindow(m_childHwnd, this, &BridgeWndProc);
}

LRESULT DesktopWindowXamlSource::GetBridgeDialogCode(_In_opt_ const MSG* msg)
{
    // Characters and arrow keys belong to the focused Xaml element. Enter and Escape are left to the
    // dialog (default/cancel buttons), matching a single-line native edit control (microsoft-ui-xaml#13362).
    LRESULT code = DLGC_WANTCHARS | DLGC_WANTARROWS;

    if (msg && msg->message == WM_KEYDOWN && msg->wParam == VK_TAB && !m_bClosed && m_spXamlIslandRoot)
    {
        // Keep Tab inside the island while Xaml would move focus to another element in that
        // direction; otherwise let the dialog move focus to the next native control. This is Xaml's
        // default Tab candidate, without the ProcessTabStop overrides (e.g. ListViewBase), which can
        // scroll or realize items.
        CFocusManager* focusManager = VisualTree::GetFocusManagerForElement(m_spXamlIslandRoot.Cast<XamlIslandRoot>()->GetHandle());
        bool didCycleFocusAtRootVisualScope = false;
        if (focusManager && focusManager->GetTabStopCandidateElement(IsKeyDown(VK_SHIFT), false /* queryOnly */, didCycleFocusAtRootVisualScope))
        {
            code |= DLGC_WANTTAB;
        }
    }

    return code;
}

bool DesktopWindowXamlSource::IsXamlMovingFocus()
{
    if (m_navigateFocusDepth > 0)
    {
        return true;
    }
    if (!m_bClosed && m_spXamlIslandRoot)
    {
        return static_cast<CXamlIslandRoot*>(m_spXamlIslandRoot.Cast<XamlIslandRoot>()->GetHandle())->IsSettingHostFocus();
    }
    return false;
}

bool DesktopWindowXamlSource::HasFocusedXamlElement()
{
    if (m_bClosed || !m_spXamlIslandRoot)
    {
        return false;
    }
    CFocusManager* focusManager = VisualTree::GetFocusManagerForElement(m_spXamlIslandRoot.Cast<XamlIslandRoot>()->GetHandle());
    return focusManager && focusManager->GetFocusedElementNoRef();
}

_Check_return_ HRESULT DesktopWindowXamlSource::OnBridgeEnteredByDialogNavigation(bool reverse, HWND dialog, HWND skipOrigin)
{
    if (m_bClosed)
    {
        return S_OK;
    }

    // Otherwise Xaml restores the element focused when the island was left, which is already at the
    // edge, so the next Tab would leave the island immediately. Called before the bridge processes
    // WM_SETFOCUS, so the navigation reason replaces the restore and only the target element gets focus.
    ctl::ComPtr<XamlSourceFocusNavigationRequest> request;
    IFC_RETURN(ctl::make<XamlSourceFocusNavigationRequest>(
        reverse ? xaml_hosting::XamlSourceFocusNavigationReason_Last : xaml_hosting::XamlSourceFocusNavigationReason_First,
        &request));
    ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationRequest> requestInterface;
    IFC_RETURN(request.As(&requestInterface));

    ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationResult> result;
    IFC_RETURN(NavigateFocusImpl(requestInterface.Get(), &result));

    boolean focusMoved = false;
    IFC_RETURN(result->get_WasFocusMoved(&focusMoved));
    if (!focusMoved && !m_bClosed && skipOrigin != m_childHwnd && ::IsWindow(m_childHwnd))
    {
        // Nothing in the island can take focus (or the content isn't loaded yet); move on to the dialog's
        // next control so the island isn't a dead tab stop. Posted so the current focus change completes first.
        // If focus came from another empty island, continue its skip; stop only once the skip gets back to
        // the island that started it, or empty islands would pass focus around forever.
        const HWND origin = skipOrigin ? skipOrigin : m_childHwnd;
        const UINT message = GetMoveToNextDialogControlMessage();
        if (message && ::SetPropW(m_childHwnd, c_bridgeSkippingProp, reinterpret_cast<HANDLE>(origin)))
        {
            if (!::PostMessageW(m_childHwnd, message, reverse ? 1 : 0, reinterpret_cast<LPARAM>(dialog)))
            {
                ::RemovePropW(m_childHwnd, c_bridgeSkippingProp);
            }
        }
    }

    return S_OK;
}

LRESULT CALLBACK DesktopWindowXamlSource::BridgeWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    const auto prevWndProc = reinterpret_cast<WNDPROC>(::GetPropW(hwnd, c_bridgePrevWndProcProp));
    if (!prevWndProc)
    {
        return ::DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    if (msg == WM_GETDLGCODE)
    {
        const LRESULT prevCode = ::CallWindowProcW(prevWndProc, hwnd, msg, wParam, lParam);
        if (auto owner = static_cast<DesktopWindowXamlSource*>(::GetPropW(hwnd, c_bridgeOwnerProp)))
        {
            return prevCode | owner->GetBridgeDialogCode(reinterpret_cast<const MSG*>(lParam));
        }
        return prevCode;
    }

    if (msg == WM_SETFOCUS)
    {
        auto owner = static_cast<DesktopWindowXamlSource*>(::GetPropW(hwnd, c_bridgeOwnerProp));
        // Dialog navigation targets the bridge (the dialog's child); the input HWND only gets focus from it.
        if (owner && hwnd == owner->m_childHwnd)
        {
            const bool reverse = IsKeyDown(VK_SHIFT);
            const HWND previous = reinterpret_cast<HWND>(wParam);
            // Skip when Xaml itself is acquiring focus (e.g. the app called NavigateFocus or Focus() while
            // handling Tab): the app already chose the element, and navigating again would replace it.
            const HWND dialog = owner->IsXamlMovingFocus() ? nullptr : FindDialogNavigatingIntoBridge(hwnd, previous, reverse);
            if (dialog)
            {
                // The owner property is only set while the instance is alive; keep it alive while Xaml
                // focus handlers (app code) run.
                ctl::ComPtr<DesktopWindowXamlSource> keepAlive(owner);
                IGNOREHR(keepAlive->OnBridgeEnteredByDialogNavigation(reverse, dialog, GetSkipOrigin(previous)));

                // A handler (e.g. TakeFocusRequested) may have moved focus away or destroyed the bridge, or
                // Xaml already moved focus on to the island's input HWND. The bridge has already seen
                // WM_KILLFOCUS then, so don't send it this stale WM_SETFOCUS.
                if (!::IsWindow(hwnd) || ::GetFocus() != hwnd)
                {
                    if (::IsWindow(hwnd))
                    {
                        keepAlive->EnsureInputSiteDialogSupport();
                    }
                    return 0;
                }
            }

            const LRESULT result = ::CallWindowProcW(prevWndProc, hwnd, msg, wParam, lParam);
            if (auto currentOwner = static_cast<DesktopWindowXamlSource*>(::GetPropW(hwnd, c_bridgeOwnerProp)))
            {
                currentOwner->EnsureInputSiteDialogSupport();
            }
            return result;
        }
    }
    else if (msg == WM_PARENTNOTIFY && LOWORD(wParam) == WM_CREATE)
    {
        const LRESULT result = ::CallWindowProcW(prevWndProc, hwnd, msg, wParam, lParam);
        auto owner = static_cast<DesktopWindowXamlSource*>(::GetPropW(hwnd, c_bridgeOwnerProp));
        if (owner && hwnd == owner->m_childHwnd)
        {
            owner->EnsureInputSiteDialogSupport();
        }
        return result;
    }
    else if (const UINT moveMessage = GetMoveToNextDialogControlMessage(); moveMessage && msg == moveMessage)
    {
        auto owner = static_cast<DesktopWindowXamlSource*>(::GetPropW(hwnd, c_bridgeOwnerProp));
        // Drop the skip if the island got something focused after it was posted (e.g. content loaded
        // and the app focused it): moving on now would take focus away from that element.
        if (owner && hwnd == owner->m_childHwnd && !owner->HasFocusedXamlElement())
        {
            MoveToNextDialogControl(hwnd, reinterpret_cast<HWND>(lParam), wParam != 0);
        }
        else
        {
            ::RemovePropW(hwnd, c_bridgeSkippingProp);
        }
        return 0;
    }

    if (msg == WM_NCDESTROY)
    {
        if (auto owner = static_cast<DesktopWindowXamlSource*>(::GetPropW(hwnd, c_bridgeOwnerProp)))
        {
            if (hwnd == owner->m_inputSiteHwnd)
            {
                owner->m_inputSiteHwnd = nullptr;
            }
        }
        if (::GetWindowLongPtrW(hwnd, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(&DesktopWindowXamlSource::BridgeWndProc))
        {
            ::SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(prevWndProc));
        }
        ::RemovePropW(hwnd, c_bridgeOwnerProp);
        ::RemovePropW(hwnd, c_bridgeSkippingProp);
        ::RemovePropW(hwnd, c_bridgePrevWndProcProp);
    }

    return ::CallWindowProcW(prevWndProc, hwnd, msg, wParam, lParam);
}

_Check_return_
HRESULT DesktopWindowXamlSource::NavigateFocusImpl(
        _In_ xaml_hosting::IXamlSourceFocusNavigationRequest* request,
        _Outptr_ xaml_hosting::IXamlSourceFocusNavigationResult** ppResult)
{
    IFC_RETURN(CheckThread());
    if (m_spFocusController)
    {
        // Focus handlers (e.g. TakeFocusRequested) can close this source, which releases the members
        // below, while NavigateFocus is still running; hold them (and this) for the whole call.
        ctl::ComPtr<DesktopWindowXamlSource> keepAlive(this);
        ctl::ComPtr<xaml_hosting::IFocusController> focusController = m_spFocusController;
        ctl::ComPtr<XamlIslandRoot> xamlIsland = m_spXamlIslandRoot.Cast<XamlIslandRoot>();
        xref_ptr<CFocusManager> focusManager(VisualTree::GetFocusManagerForElement(xamlIsland->GetHandle()));

        ++m_navigateFocusDepth;
        auto restoreDepth = wil::scope_exit([&] { --m_navigateFocusDepth; });
        IFC_RETURN(focusController->NavigateFocus(request, focusManager->GetFocusObserverNoRef(), ppResult));
    }
    else
    {
        // In this case, the DWXS is not attached to an active bridge, so we can't process a focus navigation.
        // Return a valid result object with "FocusMoved" set to "false".
        wrl::ComPtr<xaml_hosting::NavigateFocusResult> result = wrl::Make<xaml_hosting::NavigateFocusResult>(false /*focusMoved*/);
        *ppResult = result.Detach();
    }
    return S_OK;

}

_Check_return_
HRESULT DesktopWindowXamlSource::get_HasFocusImpl(_Out_ boolean* pValue)
{
    IFC_RETURN(CheckThread());
    if (m_spFocusController)
    {
        IFC_RETURN(m_spFocusController->get_HasFocus(pValue));
    }
    else
    {
        // In this case, the DWXS is not attached to an active bridge, so we can't have focus.
        *pValue = FALSE;
    }
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowXamlSource::get_ShouldConstrainPopupsToWorkAreaImpl(_Out_ boolean* pValue)
{
    *pValue = true;

    // As for an island that is closing: a closed source says the default, and setting it does nothing.
    if (m_xamlIsland)
    {
        IFC_RETURN(m_xamlIsland->get_ShouldConstrainPopupsToWorkAreaImpl(pValue));
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowXamlSource::put_ShouldConstrainPopupsToWorkAreaImpl(_In_ boolean value)
{
    if (m_xamlIsland)
    {
        IFC_RETURN(m_xamlIsland->put_ShouldConstrainPopupsToWorkAreaImpl(value));
    }

    return S_OK;
}

_Check_return_
HRESULT DesktopWindowXamlSource::GetGotFocusEventSourceNoRef(_Outptr_ GotFocusEventSourceType** ppEventSource)
{
    if (!m_spGotFocusEventSource)
    {
        IFC_RETURN(ctl::make(&m_spGotFocusEventSource));
        m_spGotFocusEventSource->Initialize(KnownEventIndex::DesktopWindowXamlSource_GotFocus, this, FALSE);
    }
    *ppEventSource = m_spGotFocusEventSource.Get();
    return S_OK;
}

_Check_return_
HRESULT DesktopWindowXamlSource::OnFocusControllerGotFocus(_In_ IInspectable*, _In_ IInspectable* args)
{
    if (m_spGotFocusEventSource)
    {
        ctl::ComPtr<DesktopWindowXamlSource> spThis(this);
        ctl::ComPtr<xaml_hosting::IDesktopWindowXamlSource> spThat;
        IFC_RETURN(spThis.As(&spThat));
        ctl::ComPtr<xaml_hosting::IDesktopWindowXamlSourceGotFocusEventArgs> spArgs;
        IFC_RETURN(ctl::ComPtr<IInspectable>(args).As(&spArgs));
        IFC_RETURN(m_spGotFocusEventSource->Raise(spThat.Get(), spArgs.Get()));
    }
    return S_OK;
}

_Check_return_
HRESULT DesktopWindowXamlSource::GetTakeFocusRequestedEventSourceNoRef(_Outptr_ TakeFocusRequestedEventSourceType** ppEventSource)
{
    if (!m_spLosingFocusEventSource)
    {
        IFC_RETURN(ctl::make(&m_spLosingFocusEventSource));
        m_spLosingFocusEventSource->Initialize(KnownEventIndex::DesktopWindowXamlSource_TakeFocusRequested, this, FALSE);
    }
    *ppEventSource = m_spLosingFocusEventSource.Get();
    return S_OK;
}

_Check_return_
HRESULT DesktopWindowXamlSource::OnFocusControllerLosingFocus(_In_ IInspectable*, _In_ IInspectable* args)
{
    if (m_spLosingFocusEventSource)
    {
        ctl::ComPtr<DesktopWindowXamlSource> spThis(this);
        ctl::ComPtr<xaml_hosting::IDesktopWindowXamlSource> spThat;
        IFC_RETURN(spThis.As(&spThat));
        ctl::ComPtr<xaml_hosting::IDesktopWindowXamlSourceTakeFocusRequestedEventArgs> spArgs;
        IFC_RETURN(ctl::ComPtr<IInspectable>(args).As(&spArgs));
        IFC_RETURN(m_spLosingFocusEventSource->Raise(spThat.Get(), spArgs.Get()));
    }
    return S_OK;
}
