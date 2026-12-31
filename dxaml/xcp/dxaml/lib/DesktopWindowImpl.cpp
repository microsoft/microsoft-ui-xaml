// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"

#include "Window.g.h"
#include <DesktopWindowImpl.h>
#include "WindowActivatedEventArgs.g.h"
#include "WindowEventArgs.g.h"
#include "WindowSizeChangedEventArgs.g.h"
#include "WindowVisibilityChangedEventArgs.g.h"
#include "WRLHelper.h"
#include "JupiterControl.h"
#include "WindowChrome_Partial.h"
#include <namescope\inc\NameScopeRoot.h>
#include "ColorUtil.h"
#include "FrameworkTheming.h"
#include "WindowHelpers.h"
#include "DesktopUtility.h"
#include "XamlIslandRoot_Partial.h"
#include "XamlTelemetry.h"
#include <Theme.h>
#include <dwmapi.h>
#include <windowing.h>
#include "Microsoft.UI.Windowing.h"
#include <FrameworkUdk/Theming.h>
#include <Microsoft.UI.Interop.h>
#include <windowsx.h>
// Undefine windowsx.h window-state macros to prevent conflicts with Microsoft.UI.Windowing APIs.
#undef IsMinimized
#undef IsMaximized
#undef IsRestored
#include <Microsoft.UI.Dispatching.Interop.h>
#include <algorithm>
#include <unordered_map>

#pragma warning(disable:4267) //'var' : conversion from 'size_t' to 'type', possible loss of data

using namespace DirectUI;
using namespace DirectUISynonyms;

using TakeFocusRequestedHandler = wf::ITypedEventHandler<
    xaml_hosting::DesktopWindowXamlSource*,
    xaml_hosting::DesktopWindowXamlSourceTakeFocusRequestedEventArgs*>;

using AppWindowChangedHandler = wf::ITypedEventHandler<
    ixp::AppWindow*,
    ixp::AppWindowChangedEventArgs*>;

// ----------------------------------------------------------------------
//                          DesktopWindowImpl
// ----------------------------------------------------------------------

ULONG DesktopWindowImpl::s_uniqueShowDialogAsyncId = 0;

namespace
{
    struct ModalDisableState
    {
        wil::srwlock lock;
        std::unordered_map<HWND, uint32_t> counts;
    };

    ModalDisableState& GetModalDisableState()
    {
        static ModalDisableState s_state;
        return s_state;
    }

    bool HasModalDisableCount(HWND hwnd)
    {
        auto& state = GetModalDisableState();
        auto guard = state.lock.lock_shared();
        return state.counts.find(hwnd) != state.counts.end();
    }

    void IncrementModalDisableCount(HWND hwnd)
    {
        auto& state = GetModalDisableState();
        auto guard = state.lock.lock_exclusive();
        ++state.counts[hwnd];
    }

    // Returns the remaining modal disable count after decrementing.
    uint32_t DecrementModalDisableCount(HWND hwnd)
    {
        auto& state = GetModalDisableState();
        auto guard = state.lock.lock_exclusive();
        auto it = state.counts.find(hwnd);
        if (it == state.counts.end())
        {
            return 0;
        }
        if (it->second > 1)
        {
            return --(it->second);
        }
        state.counts.erase(it);
        return 0;
    }
}

extern HINSTANCE g_hInstance;

// win32 window class name for top-level WinUI desktop windows
static const wchar_t s_windowClassName[]    = L"WinUIDesktopWin32WindowClass";

// Default window title for top-level WinUI desktop windows
static const wchar_t s_defaultWindowTitle[] = L"WinUI Desktop";

// WM_SIZE reports dimensions in 16-bit values, so larger native requests cannot be represented reliably.
static constexpr int c_maxWindowSizeInPixels = 65535;

// Converts a client size in DIPs to a safely clamped outer size in physical pixels.
static int GetClampedWindowSizeInPixels(double clientSizeDips, double scale, int chromeSizePixels)
{
    ASSERT(scale > 0.0);

    const double maxClientSizePixels = static_cast<double>(c_maxWindowSizeInPixels) - chromeSizePixels;
    if (maxClientSizePixels <= 0.0 || clientSizeDips >= maxClientSizePixels / scale)
    {
        return c_maxWindowSizeInPixels;
    }

    const double outerSizePixels = std::round(clientSizeDips * scale) + chromeSizePixels;
    return static_cast<int>(std::clamp(outerSizePixels, 0.0, static_cast<double>(c_maxWindowSizeInPixels)));
}

static wrl::WeakRef AsWeakDispatcherQueue(_In_opt_ msy::IDispatcherQueue* dispatcherQueue)
{
    wrl::WeakRef weakDispatcherQueue;
    if (dispatcherQueue)
    {
        IFCFAILFAST(wrl::AsWeak(dispatcherQueue, &weakDispatcherQueue));
    }
    return weakDispatcherQueue;
}

// Note that win32 class registration, win32 window and DesktopWindowXamlSource
// creation, and DWXS::Initialize failures are non-recoverable errors.
//
// Additionally, DXamlCore must exist before Microsoft::UI::XAML::Window can be
// created, so DXamlCore::GetCurrent() returns a valid instance here. The Window
// can outlive that DXamlCore, though: an app can keep a reference to it after its
// thread's XAML has shut down, and m_dxamlCoreNoRef is not cleared when that
// happens. Code that can run after the core is deleted (off-thread getters, or
// teardown of a Window that outlives its thread's XAML) must not dereference it.
DesktopWindowImpl::DesktopWindowImpl(Window* parentWindow)
    : m_dxamlWindowInstance(parentWindow)
    , m_weakDispatcherQueue(AsWeakDispatcherQueue(DirectUI::DXamlCore::GetCurrent()->GetDispatcherQueueNoRef()))
{
    XamlTelemetry::CreateDesktopWindow(true, reinterpret_cast<uint64_t>(this));

    // The XAML dispatcher fails fast at startup if the thread has no DispatcherQueue.
    ASSERT(m_weakDispatcherQueue.Get() != nullptr);

    // Cache DXamlCore instance for this thread
    m_dxamlCoreNoRef = DirectUI::DXamlCore::GetCurrent();

    // Register the win32 window class
    RegisterDesktopWindowClass();

    // Create the win32 window associated with this WinUI Desktop DirectUI::Window
    CreateDesktopWindow();

    // In Island w/o corewindow, Configure the JupiterWindow with m_hwnd as HWND and then trigger the initial size change.
    CJupiterControl* pjc = m_dxamlCoreNoRef->GetControl();
    if (pjc)
    {
        // Kick the initial size
        IFCFAILFAST(pjc->OnJupiterWindowSizeChanged(*(pjc->GetJupiterWindow()), m_hwnd.get()));

        // We'll receive an initial WM_SIZE event on startup, which we'll respond to and raise Window.SizeChanged. This
        // is desired behavior. This initial SizeChanged notification is also where we cache the initial size of the
        // window to return if the app is minimized right away.
    }

    // Note: no need for RAII for the end event - ctors can't fail
    XamlTelemetry::CreateDesktopWindow(false, reinterpret_cast<uint64_t>(this));
}

void DesktopWindowImpl::OnCreate() noexcept
{
    // Register the HWND-to-Window mapping with DXamlCore
    m_dxamlCoreNoRef->m_handleToDesktopWindowMap[m_hwnd.get()] = m_dxamlWindowInstance;

    // Creating WindowChrome here
    IFCFAILFAST(ctl::make(m_hwnd.get(), &m_windowChrome));
    // applying the window chrome style
    IFCFAILFAST(m_windowChrome->ApplyStyling());
    // Create the DesktopWindowXamlSource instance hosted by this WinUI Desktop DirectUI::Window
    IFCFAILFAST(ctl::make<DirectUI::DesktopWindowXamlSource>(&m_desktopWindowXamlSource));
    m_desktopWindowXamlSource->SetIsHostedByWindow();

    ::ABI::Microsoft::UI::WindowId parentWindowId {};
    IFCFAILFAST(::ABI::Microsoft::UI::GetWindowIdFromWindow(m_hwnd.get(), &parentWindowId));

    IFCFAILFAST(m_desktopWindowXamlSource.Cast<DirectUI::DesktopWindowXamlSourceGenerated>()->Initialize(parentWindowId));

    wrl::ComPtr<ixp::IDesktopChildSiteBridge> bridge;
    IFCFAILFAST(m_desktopWindowXamlSource->get_SiteBridge(&bridge));

    wrl::ComPtr<ixp::IDesktopSiteBridge> desktopSiteBridge;
    IFCFAILFAST(bridge.As(&desktopSiteBridge));

    ::ABI::Microsoft::UI::WindowId bridgeWindowId {};
    IFCFAILFAST(desktopSiteBridge->get_WindowId(&bridgeWindowId));
    IFCFAILFAST(::ABI::Microsoft::UI::GetWindowFromWindowId(bridgeWindowId, &m_positioningBridgeWindowHandle));

    IFCFAILFAST(m_desktopWindowXamlSource->put_Content(m_windowChrome.Get()));

    // add a noref instance to it on window chrome
    m_windowChrome->SetDesktopWindow(this);

    // Register for DesktopWindowXamlSource's TakeFocusRequested event to support tab Focus cycling
    IFCFAILFAST(m_desktopWindowXamlSource->add_TakeFocusRequested(
                wrl::Callback<TakeFocusRequestedHandler>(this, &DesktopWindowImpl::OnDesktopWindowXamlSourceTakeFocusRequested).Get(),
                &m_takeFocusRequestedEventToken));

    // Turn off transparent islands by default. We'll turn them back on on a per-window/per-island basis as system
    // backdrop brushes are used (see put_SystemBackdrop).
    ctl::ComPtr<DirectUI::XamlIslandRoot> xamlIslandRoot;
    ctl::ComPtr<xaml_hosting::IXamlIslandRoot> ixamlIslandRoot = m_desktopWindowXamlSource->GetXamlIslandRootNoRef();
    IFCFAILFAST(ixamlIslandRoot.As(&xamlIslandRoot));
    CXamlIslandRoot* cXamlIslandRoot = static_cast<CXamlIslandRoot*>(xamlIslandRoot->GetHandle());
    cXamlIslandRoot->SetHasTransparentBackground(false);

    // Keep a reference to the IslandInputSite so that we can compare focus HWNDs on losing activation.
    m_islandInputSite = cXamlIslandRoot->GetIslandInputSite();

    // calling this api first time creates an appwindow object in ixp layer
    // we call it here so that the newly created appwindow object can subclass desktopwindow during init itself
    // instead of whenever user code calls appwindow api, providing subclassing consistency
    ctl::ComPtr<ixp::IAppWindow> appWindow;
    IFCFAILFAST(get_AppWindowImpl(&appWindow));

    // Watch for presenter changes so a Width/Height or Min/Max constraint set while a non-sizing presenter
    // (FullScreen/CompactOverlay) was active gets applied when we return to one that sizes. See
    // OnAppWindowChanged. The Windows 10 top-border workaround also needs the settled presenter state,
    // since style/size messages can arrive before AppWindow finishes changing its presenter.
    if (AreNewWindowingApisEnabled() || DesktopUtility::IsPriorToWindows11())
    {
        IFCFAILFAST(appWindow->add_Changed(
            wrl::Callback<AppWindowChangedHandler>(this, &DesktopWindowImpl::OnAppWindowChanged).Get(),
            &m_appWindowChangedToken));
        m_appWindowForChangedEvent = appWindow;
    }
}

DesktopWindowImpl::~DesktopWindowImpl()
{
    // If the Window instance has been programmatically deleted it may not have closed
    // its members.  Make sure to close if we have not done so.
    if (!m_bIsClosed)
    {
        // this code will run only in special case where CLoseImpl has not been called
        VERIFYHR(m_dxamlWindowInstance->SetTitleBar(nullptr));
        VERIFYHR(m_dxamlWindowInstance->put_Content(nullptr));
        Shutdown();
    }
}

// ----------------------------------------------------------------------
//                               IWindow
// ----------------------------------------------------------------------

_Check_return_ HRESULT DesktopWindowImpl::get_BoundsImpl(_Out_ wf::Rect* pValue)
{
    IFC_RETURN(CheckIsWindowClosed());

    WINDOWPLACEMENT placement;
    bool isMinimized = false;
    if (::GetWindowPlacement(m_hwnd.get(), &placement) != 0)
    {
        isMinimized = (placement.showCmd == SW_SHOWMINIMIZED);
    }

    // ::GetClientRect reports 0x0 if the window is minimized. If that's the case, then we'll return the previously
    // cached window bounds instead. That's the behavior on WPF as well as system Xaml.
    if (isMinimized)
    {
        pValue->Width = m_cachedWindowBounds.Width;
        pValue->Height = m_cachedWindowBounds.Height;
    }
    else
    {
        RECT clientRect = {};
        if (::GetClientRect(m_hwnd.get(), &clientRect) == 0)
        {
            HRESULT hr = HRESULT_FROM_WIN32(GetLastError());

            IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(hr, ERROR_WINDOW_DESKTOP_BOUNDS_FAILED));

            // GLE may return 0, even after win32 API fails
            if (SUCCEEDED(hr))
            {
                IFC_RETURN(E_FAIL);
            }

            IFC_RETURN(hr);
        }

        const double rasterizationScale = GetWindowScale();

        // Adjust dimensions for rasterization scale
        ASSERT(rasterizationScale);
        pValue->Width = static_cast<float>((clientRect.right - clientRect.left) / rasterizationScale);
        pValue->Height = static_cast<float>((clientRect.bottom - clientRect.top) / rasterizationScale);

        m_cachedWindowBounds.Width = pValue->Width;
        m_cachedWindowBounds.Height = pValue->Height;
    }

    return S_OK;
}

// WinUI Deskstop Visible tracks minimized and restored window states.
_Check_return_ HRESULT DesktopWindowImpl::get_VisibleImpl(_Out_ BOOLEAN* pValue)
{
    IFC_RETURN(CheckIsWindowClosed());

    *pValue = !IsIconic(m_hwnd.get()) && IsWindowVisible(m_hwnd.get());

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_ContentImpl(_Outptr_result_maybenull_ xaml::IUIElement** ppValue)
{
    IFC_RETURN(CheckIsWindowClosed());

    ctl::ComPtr<IInspectable> content;
    IFC_RETURN(m_windowChrome->get_Content(content.ReleaseAndGetAddressOf()));
    IFC_RETURN(content.AsOrNull<xaml::IUIElement>().CopyTo(ppValue));
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_ContentImpl(_In_opt_ xaml::IUIElement* pContent)
{
    IFC_RETURN(CheckIsWindowClosed());

    IFC_RETURN(m_windowChrome->put_Content(static_cast<IInspectable*>(pContent)));

    // Parenting the Window's content to the WindowChrome causes it to get disconnected from the
    // Window's namescope. Although named objects that live on Entered properties will have their
    // names registered in the new namescope, those that don't (e.g. objects assigned to custom
    // properties) will not be and so we need to transfer the Window's namescope registration's
    // to the WindowChrome's namescope to prevent those objects' names from being orphaned.
    auto pCore = m_dxamlCoreNoRef->GetHandle();
    auto pHandle = m_dxamlWindowInstance->GetHandle();

    // pHandle may be null if dxaml window instance is being deleted.
    if (pHandle)
    {
        auto pWindowNameScopeOwner = pHandle->GetStandardNameScopeOwner();
        auto pWindowChromeNameScopeOwner = m_windowChrome->GetHandle()->GetStandardNameScopeOwner();

        if (pCore->GetNameScopeRoot().HasStandardNameScopeTable(pWindowNameScopeOwner))
        {
            pCore->GetNameScopeRoot().EnsureNameScope(pWindowChromeNameScopeOwner, nullptr);
            pCore->GetNameScopeRoot().MoveNameScopeTableEntries(pWindowNameScopeOwner, pWindowChromeNameScopeOwner, Jupiter::NameScoping::NameScopeType::StandardNameScope);
        }
    }

    return S_OK;
}

// Window::CoreWindow always returns NULL on WinUI Desktop
_Check_return_ HRESULT DesktopWindowImpl::get_CoreWindowImpl(_Outptr_result_maybenull_ wuc::ICoreWindow** ppValue)
{
    IFC_RETURN(CheckIsWindowClosed());

    *ppValue = nullptr;

    return S_OK;
}

//
// IMPORTANT: Don't use CoreDispatcher in XAML framework code.
//
// CoreDispatcher is exposed through our API for apps to use,
// but we need to avoid taking any internal dependencies on it,
// because it's not available in all environments we support.
//
// Instead, use DirectUI::IDispatcher. This is available through:
//     DXamlCore::GetXamlDispatcher()
//     DependencyObject::GetXamlDispatcher()
//
_Check_return_ HRESULT DesktopWindowImpl::get_DispatcherImpl(_Outptr_result_maybenull_ wuc::ICoreDispatcher** ppValue)
{
    // The CoreDispatcher is available in WinUI Desktop on the internal UWP Window
    // held by DXamlCore, but should never be used. Obtain DispatcherQueue from the
    // current thread and use that instead.  Dispatcher will return NULL on WinUI
    // Desktop to prevent misuse.
    *ppValue = nullptr;

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_DispatcherQueueImpl(_Outptr_result_maybenull_ msy::IDispatcherQueue** ppValue)
{
    if (nullptr == ppValue) { IFC_RETURN(E_INVALIDARG); }
    *ppValue = nullptr;

    // Don't walk m_dxamlCoreNoRef: this getter can run on any thread, after the core has been deleted. The core holds
    // the queue while it's alive, so this always resolves then; afterwards it resolves for as long as the queue lives.
    if (m_weakDispatcherQueue)
    {
        IFC_RETURN(m_weakDispatcherQueue.CopyTo(ppValue));
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_TitleImpl(_Out_ HSTRING* pValue)
{
    IFC_RETURN(CheckIsWindowClosed());

    *pValue = nullptr;

    const auto windowTextLength = ::GetWindowTextLengthW(m_hwnd.get());
    if (windowTextLength > 0)
    {
        std::wstring windowText(windowTextLength + 1, L'\0');
        const auto retrievedSize = GetWindowTextW(m_hwnd.get(), windowText.data(), windowText.capacity());

        if (retrievedSize != windowTextLength)
        {
            HRESULT hr = HRESULT_FROM_WIN32(GetLastError());

            IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(hr, ERROR_WINDOW_DESKTOP_TITLE_FAILED));

            // GLE may return 0, even after win32 API fails
            if (SUCCEEDED(hr))
            {
                IFC_RETURN(E_FAIL);
            }

            IFC_RETURN(hr);
        }

        IFC_RETURN(wrl_wrappers::HStringReference(windowText.data()).CopyTo(pValue));
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_TitleImpl(_In_opt_ HSTRING value)
{
    IFC_RETURN(CheckIsWindowClosed());

    if (!SetWindowText(m_hwnd.get(), xephemeral_string_ptr(value).GetBuffer()))
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());

        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(hr, ERROR_WINDOW_DESKTOP_TITLE_FAILED));

        // GLE may return 0, even after win32 API fails
        if (SUCCEEDED(hr))
        {
            IFC_RETURN(E_FAIL);
        }

        IFC_RETURN(hr);
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::UpdateWindowWeakReference()
{
    ctl::WeakRefPtr weakWindow;
    // Native composed owners without weak references retain their existing behavior without this lifetime guard.
    IFC_RETURN(ctl::AsWeakOrNull(m_dxamlWindowInstance, &weakWindow));

    auto lock = m_weakWindowLock.lock();
    m_weakWindow.Swap(weakWindow);
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::ResolveWindowWeakReference(_Outptr_result_maybenull_ xaml::IWindow** window)
{
    ctl::WeakRefPtr weakWindow;
    {
        auto lock = m_weakWindowLock.lock();
        weakWindow = m_weakWindow;
    }

    return weakWindow.CopyTo(window);
}

IFACEMETHODIMP DesktopWindowImpl::add_Activated(_In_ wf::ITypedEventHandler<IInspectable*, xaml::WindowActivatedEventArgs*>* pHandler, _Out_ EventRegistrationToken* pToken)
{
    IFC_RETURN(UpdateWindowWeakReference());
    IFC_RETURN(m_activatedEventSource.Add(pHandler, pToken));

    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::remove_Activated(EventRegistrationToken token)
{
    IFC_RETURN(m_activatedEventSource.Remove(token));

    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::add_Closed(_In_ wf::ITypedEventHandler<IInspectable*, xaml::WindowEventArgs*>* pHandler, _Out_ EventRegistrationToken* pToken)
{
    IFC_RETURN(UpdateWindowWeakReference());
    IFC_RETURN(m_closedEventSource.Add(pHandler, pToken));

    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::remove_Closed(EventRegistrationToken token)
{
    IFC_RETURN(m_closedEventSource.Remove(token));

    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::add_SizeChanged(_In_ wf::ITypedEventHandler<IInspectable*, xaml::WindowSizeChangedEventArgs*> * pHandler, _Out_ EventRegistrationToken* pToken)
{
    IFC_RETURN(UpdateWindowWeakReference());
    IFC_RETURN(m_sizeChangedEventSource.Add(pHandler, pToken));

    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::remove_SizeChanged(EventRegistrationToken token)
{
    IFC_RETURN(m_sizeChangedEventSource.Remove(token));

    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::add_VisibilityChanged(_In_ wf::ITypedEventHandler<IInspectable*, xaml::WindowVisibilityChangedEventArgs*>* pHandler, _Out_ EventRegistrationToken* pToken)
{
    IFC_RETURN(UpdateWindowWeakReference());
    IFC_RETURN(m_visibilityChangedEventSource.Add(pHandler, pToken));

    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::remove_VisibilityChanged(EventRegistrationToken token)
{
    IFC_RETURN(m_visibilityChangedEventSource.Remove(token));

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_PlacementIdImpl(_Out_ HSTRING* value)
{
    ASSERT(AreNewWindowingApisEnabled());

    IFC_RETURN(m_windowPlacement.GetId(value));

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_PlacementIdImpl(_In_opt_ HSTRING value)
{
    ASSERT(AreNewWindowingApisEnabled());

    IFC_RETURN(m_windowPlacement.SetId(value));

    return S_OK;
}

bool DesktopWindowImpl::HasOverlappedPresenter()
{
    // Check the live presenter: apps can switch presenters between activation and close.
    if (!m_appWindowForChangedEvent)
    {
        return false;
    }

    ctl::ComPtr<ixp::IAppWindowPresenter> presenter;
    ixp::AppWindowPresenterKind kind{};

    return SUCCEEDED(m_appWindowForChangedEvent->get_Presenter(&presenter)) &&
           presenter &&
           SUCCEEDED(presenter->get_Kind(&kind)) &&
           kind == ixp::AppWindowPresenterKind_Overlapped;
}

void DesktopWindowImpl::RefreshWindowPlacementEligibility()
{
    if ((m_placementState != PlacementState::ReadyToSave &&
         m_placementState != PlacementState::SavingDisabledForPresenter) ||
        !m_appWindowForChangedEvent)
    {
        return;
    }

    ctl::ComPtr<ixp::IAppWindowPresenter> presenter;
    ixp::AppWindowPresenterKind kind{};
    if (SUCCEEDED(m_appWindowForChangedEvent->get_Presenter(&presenter)) &&
        presenter && SUCCEEDED(presenter->get_Kind(&kind)))
    {
        m_placementState = kind == ixp::AppWindowPresenterKind_Overlapped ?
            PlacementState::ReadyToSave : PlacementState::SavingDisabledForPresenter;
    }
    // AppWindow clears Presenter before WM_DESTROY. Preserve the last known eligibility.
}

_Check_return_ HRESULT DesktopWindowImpl::ApplyInitialWindowPlacement()
{
    ASSERT(AreNewWindowingApisEnabled());

    // Initial placement precedence:
    // 1. Custom placement (phase 2).
    // 2. Cascade from a matching visible window (phase 2).
    // 3. Saved placement.
    TryApplySavedWindowPlacement();
    if (m_bIsClosed)
    {
        return S_OK;
    }

    // WinUI has finished trying to apply saved placement. Callbacks can now resize the window,
    // even if native activation has not finished.
    m_placementState = PlacementState::InitialPlacementAttempted;
    // 4. Requested Width/Height, including requests made by SizeChanged handlers while applying saved placement.
    IFC_RETURN(ApplyPendingClientSizeIfNeeded());

    // 5. Existing/OS defaults when no source supplied placement or size.
    return S_OK;
}

void DesktopWindowImpl::TryApplySavedWindowPlacement()
{
    // For now we only support applying saved window placement during Window.Activate()
    ASSERT(m_placementState == PlacementState::ApplyingInitialPlacement);

    if (!HasOverlappedPresenter())
    {
        return;
    }

    // Saved placement overrides Width/Height set before activation.
    // Clear the pending dimensions before applying saved placement: event handlers may set new values that we must keep.
    const auto width = m_pendingClientWidthDips;
    const auto height = m_pendingClientHeightDips;
    m_pendingClientWidthDips.reset();
    m_pendingClientHeightDips.reset();

    // Keep Width/Height requests from SizeChanged handlers pending while WinUI applies saved placement.
    // PlacementEx can apply saved placement in several steps. Applying a size request during an
    // intermediate SizeChanged would let a later SetWindowPlacement overwrite that request.
    //
    // Applying saved placement is best effort. If it is not applied, preserve pending Width/Height
    // requests so the caller can apply them.
    using PlacementResult = WindowPlacement::PlacementResult;
    PlacementResult result = PlacementResult::None;
    const HRESULT loadAndApplyResult = m_windowPlacement.TryLoadAndApply(m_hwnd.get(), &result);
    if (FAILED(loadAndApplyResult))
    {
        HRESULT diagnosticResult = loadAndApplyResult;
        PCWSTR message = L"WinUI could not restore the saved window placement.";
        if ((result & PlacementResult::HashCollision) != PlacementResult::None)
        {
            diagnosticResult = HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
            message = L"WinUI detected a window placement ID hash collision. The saved placement for another ID was not restored.";
        }
        ::RoOriginateError(
            diagnosticResult,
            wrl_wrappers::HStringReference(message).Get());
        // Applying saved placement is best effort. Clear the WinRT error details after notifying the debugger.
        ::RoClearError();
        TRACE_HR_NORETURN(loadAndApplyResult);
    }

    const bool loadedAndApplied = (result & PlacementResult::LoadedAndApplied) != PlacementResult::None;
    if (m_bIsClosed)
    {
        return;
    }

    if (!loadedAndApplied)
    {
        if (!m_pendingClientWidthDips)
        {
            m_pendingClientWidthDips = width;
        }
        if (!m_pendingClientHeightDips)
        {
            m_pendingClientHeightDips = height;
        }

        return;
    }

    // Saved placement can maximize the window without sending the resize notification that
    // updates our cached restored (unmaximized) size. Update the cache now so Width and Height
    // stay correct if the app switches to FullScreen or CompactOverlay.
    //
    // TODO (#12512): These values could be stale, if for example, during the TryLoadAndApply operation above,
    // the app ran code in a SizeChanged or WM_SIZE handler that switched to FullScreen mode.  This would make
    // the Width/Height getters return stale values.
    bool hasWin32RestoreSize = false;
    wf::Size restoredClientSize{};
    const HRESULT restoredClientSizeResult =
        TryGetWin32RestoredClientSizeInDips(&hasWin32RestoreSize, &restoredClientSize);
    if (SUCCEEDED(restoredClientSizeResult) && hasWin32RestoreSize)
    {
        SIZE chromePx{};
        const HRESULT chromeSizeResult = GetSavedRestoreChromeSizeInPixels(&chromePx);
        if (SUCCEEDED(chromeSizeResult))
        {
            // The window is maximized/minimized. Use Windows' saved normal bounds, not its live size.
            const float scale = GetWindowScale();
            SetTrackedRestoredSize(restoredClientSize,
                wf::Size{ static_cast<float>(chromePx.cx) / scale, static_cast<float>(chromePx.cy) / scale });

            return;
        }
    }

    // Measure the live client area and title bar/borders if the window is normal.
    // This helper deliberately ignores maximized/minimized windows.
    TrackLastRestoredClientSize();
}

_Check_return_ HRESULT DesktopWindowImpl::SaveWindowPlacement()
{
    ASSERT(AreNewWindowingApisEnabled());

    RefreshWindowPlacementEligibility();
    if (m_placementState == PlacementState::SavingOnDestroy ||
        m_placementState == PlacementState::ReadyToSave)
    {
        using PlacementResult = WindowPlacement::PlacementResult;
        PlacementResult result = PlacementResult::None;
        const HRESULT hr = m_windowPlacement.Save(m_hwnd.get(), &result);
        const bool collision = (result & PlacementResult::HashCollision) != PlacementResult::None;
        if (FAILED(hr) || collision)
        {
            HRESULT diagnosticResult = hr;
            PCWSTR message = L"WinUI could not save the window placement.";
            if (collision)
            {
                diagnosticResult = HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
                message = L"WinUI detected a window placement ID hash collision. The saved placement for another ID was replaced.";
            }
            ::RoOriginateError(
                diagnosticResult,
                wrl_wrappers::HStringReference(message).Get());
            // Saving is best effort. Clear the WinRT error details after notifying the debugger.
            ::RoClearError();
        }
        IFC_RETURN(hr);
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::ActivateImpl()
{
    IFC_RETURN(CheckIsWindowClosed());

    const bool applyInitialPlacement =
        AreNewWindowingApisEnabled() &&
        m_placementState == PlacementState::NotStarted;
    auto initialPlacementGuard = wil::scope_exit([&]()
    {
        if (applyInitialPlacement &&
            (m_placementState == PlacementState::ApplyingInitialPlacement ||
             m_placementState == PlacementState::InitialPlacementAttempted))
        {
            // Reset an incomplete attempt after an error or an early return, such as a callback closing
            // the window. If the window is still open, a later call can try initial placement again.
            m_placementState = PlacementState::NotStarted;
        }
    });

    if (applyInitialPlacement)
    {
        // Native activation also occurs through AppWindow.Show. Only Window.Activate opts into saving.
        // A nested Activate must not apply initial placement again or enable saving before this call finishes.
        m_placementState = PlacementState::ApplyingInitialPlacement;
        IFC_RETURN(ApplyInitialWindowPlacement());

        if (m_bIsClosed)
        {
            return S_OK;
        }
    }

    // Show the top-level win32 window
    auto nCmdShow = SW_SHOW;
    if (IsZoomed(m_hwnd.get()))
    {
        nCmdShow = SW_SHOWMAXIMIZED;
    }
    else if (IsIconic(m_hwnd.get()))
    {
        nCmdShow = SW_RESTORE;
    }

    ::ShowWindow(m_hwnd.get(), nCmdShow);
    if (AreNewWindowingApisEnabled() && m_bIsClosed)
    {
        return S_OK;
    }

    ::UpdateWindow(m_hwnd.get());

    // It is necessary to set the top-level win32 window as the active window after
    // attaching DesktopWindowXamlSource.
    ::SetActiveWindow(m_hwnd.get());

    if (applyInitialPlacement && !m_bIsClosed)
    {
        m_placementState = PlacementState::SavingDisabledForPresenter;
        RefreshWindowPlacementEligibility();
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::CloseImpl()
{
    // Keep the owner alive through direct Close without reviving an owner queued for final release.
    ctl::ComPtr<xaml::IWindow> spWindow;
    IFC_RETURN(ResolveWindowWeakReference(&spWindow));

    if (!m_bIsClosed && !m_bIsClosing)
    {
        auto guard = wil::scope_exit([&, this]()
        {
            // incase of any failure, closing and closed states
            // will reset so that closing operation can be attempted again
            m_bIsClosing = false;
            m_bIsClosed = false;
            if (AreNewWindowingApisEnabled() && m_isShowingAsDialog)
            {
                // Any close that does not complete (e.g. Window.Closing Cancel=true or Window.Closed Handled=true)
                // resets DialogResult to null so a subsequent OK click isn't ignored and X doesn't return stale true.
                m_dialogResult.reset();

                // If ShowDialogAsync was canceled while this close was active and the close was vetoed,
                // end modal state now so the owner and app are not left blocked.
                if (m_showDialogAsyncOperation)
                {
                    wf::AsyncStatus status = wf::AsyncStatus::Started;
                    if (SUCCEEDED(m_showDialogAsyncOperation->get_Status(&status)) &&
                        status == wf::AsyncStatus::Canceled)
                    {
                        CleanupModalState(/*restoreActivation*/ true, /*completeAsyncOp*/ true);
                    }
                }
            }
        });

        m_bIsClosing = true;

        // Create and populate the window closed event args
        ctl::ComPtr<WindowEventArgs> windowClosedEventArgs;
        IFC_RETURN(ctl::make(&windowClosedEventArgs));
        IFC_RETURN(windowClosedEventArgs->put_Handled(FALSE));
        // Raise the window closed event first so an owner veto (Handled = true) leaves all
        // owned windows untouched.
        IFC_RETURN(m_closedEventSource.Raise(m_dxamlWindowInstance, windowClosedEventArgs.Get()));

        if (m_bIsClosed || !m_desktopWindowXamlSource)
        {
            // A Closed handler triggered native DestroyWindow / WM_DESTROY teardown reentrantly.
            guard.release();
            return S_OK;
        }

        BOOLEAN handled = FALSE;
        IFC_RETURN(windowClosedEventArgs->get_Handled(&handled));
        if (handled)
        {
            // don't proceed to close if closing event has been handled
            // m_bIsClosing will get reset to false (and m_dialogResult reset if modal)
            return S_OK;
        }

        if (AreNewWindowingApisEnabled())
        {
            // Owner has committed to closing. Close experimentally owned windows (Window.Owner or
            // transient modal owner), detaching any owned window that vetoes its own close so
            // DestroyWindow(ownerHwnd) does not destroy or orphan it.
            CloseOrDetachOwnedWindows();
            if (m_bIsClosed || !m_desktopWindowXamlSource)
            {
                // Reentrant native destruction already completed teardown.
                guard.release();
                return S_OK;
            }
        }

        TrackedRestoredSize closedRestoredSize{};
        const auto pendingClientWidthDips = m_pendingClientWidthDips;
        const auto pendingClientHeightDips = m_pendingClientHeightDips;
        if (AreNewWindowingApisEnabled())
        {
            // Capture the resolved size after Closed handlers finish, before teardown changes it.
            // Pending requests stay separate and continue to take precedence in the getters.
            closedRestoredSize = m_trackedRestoredSize.value_or(TrackedRestoredSize{});
            IFC_RETURN(GetRestoredClientSizeInDips(&closedRestoredSize.client));
        }

        m_desktopWindowXamlSource->PrepareToClose();

        // set these to null before marking window as closed as they fail if called after m_bIsClosed is set
        // because they check if window is closed already
        IFC_RETURN(m_dxamlWindowInstance->SetTitleBar(nullptr));
        IFC_RETURN(m_dxamlWindowInstance->put_Content(nullptr));

        m_windowChrome->SetDesktopWindow(nullptr);

        if (AreNewWindowingApisEnabled())
        {
            // Publish only once closing succeeds; teardown can reenter sizing code.
            m_trackedRestoredSize = closedRestoredSize;
            m_pendingClientWidthDips = pendingClientWidthDips;
            m_pendingClientHeightDips = pendingClientHeightDips;
        }

        // Mark Desktop Window instance as 'closed'
        m_bIsClosed = true;
        guard.release(); // success, no need to reset closing and closed states

        if (!m_bMinimizedOrHidden)
        {
            // if this call fails, we don't want to reset shutdown status
            // better to crash
            VERIFYHR(RaiseWindowVisibilityChangedEvent(FALSE));
        }

        // A Window can handle its own events. Revoke those native GIT registrations before
        // unpegging it so the handlers cannot keep the closed Window's managed peer alive.
        m_sizeChangedEventSource.Clear();
        m_activatedEventSource.Clear();
        m_closedEventSource.Clear();
        m_visibilityChangedEventSource.Clear();

        wrl::ComPtr<WindowShowDialogAsyncOperation> pendingAsyncOp;
        std::optional<bool> finalDialogResult;
        if (AreNewWindowingApisEnabled() && m_isShowingAsDialog)
        {
            // Match WPF: closing a modal dialog without setting DialogResult coerces it to false.
            if (!m_dialogResult.has_value())
            {
                m_dialogResult = false;
            }
            finalDialogResult = m_dialogResult;

            // Re-enable disabled thread windows (when their modal disable count hits 0) before DestroyWindow
            // so Windows restores activation to the owner window rather than an unrelated background window,
            // but defer completing the ShowDialogAsync operation until AFTER Shutdown() has removed this
            // window from m_handleToDesktopWindowMap and destroyed its HWND.
            CleanupModalState(/*restoreActivation*/ true, /*completeAsyncOp*/ false, &pendingAsyncOp);
        }

        // Close win32 window, cleanup, and unregister from hwnd mapping from DXamlCore
        Shutdown();

        // Complete ShowDialogAsync AFTER Shutdown() so an inline Completed handler that closes the
        // owner cannot destroy this dialog's HWND while it is still registered in DXamlCore.
        CompletePendingShowDialogAsyncOp(pendingAsyncOp.Get(), finalDialogResult);
    }
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_CompositorImpl(_Outptr_result_maybenull_ WUComp::ICompositor** compositor)
{
    IFC_RETURN(CheckIsWindowClosed());

    IFCPTR_RETURN(compositor);
    *compositor = nullptr;

    *compositor = DXamlCore::GetCurrent()->GetHandle()->GetCompositor();
    AddRefInterface(*compositor);

    return S_OK;
}

float DesktopWindowImpl::GetWindowScale()
{
    return static_cast<float>(::GetDpiForWindow(m_hwnd.get())) / static_cast<float>(USER_DEFAULT_SCREEN_DPI);
}

_Check_return_ HRESULT DesktopWindowImpl::MeasureLiveChromeInPixels(_Out_ SIZE* pChromeSize)
{
    ASSERT(AreNewWindowingApisEnabled());

    IFCPTR_RETURN(pChromeSize);
    *pChromeSize = {};

    // The chrome size is outer window rect minus client rect... the size of the non-client area. We need this value for
    // cases where the client rect gets customized, for example when ExtendsContentIntoTitleBar is enabled.
    RECT outerRect{};
    RECT clientRect{};
    if (::GetWindowRect(m_hwnd.get(), &outerRect) == 0 || ::GetClientRect(m_hwnd.get(), &clientRect) == 0)
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(SUCCEEDED(hr) ? E_FAIL : hr, ERROR_WINDOW_DESKTOP_SIZE_OR_POSITION_FAILED));
    }

    pChromeSize->cx = (outerRect.right - outerRect.left) - (clientRect.right - clientRect.left);
    pChromeSize->cy = (outerRect.bottom - outerRect.top) - (clientRect.bottom - clientRect.top);
    return S_OK;
}

void DesktopWindowImpl::SetTrackedRestoredSize(wf::Size clientDips, wf::Size chromeDips)
{
    ASSERT(AreNewWindowingApisEnabled());

    // A resize can close the window reentrantly. Keep the final snapshot in that case.
    if (!m_bIsClosed)
    {
        m_trackedRestoredSize = TrackedRestoredSize{
            clientDips,
            chromeDips,
            m_windowChrome && m_windowChrome->IsChromeActive() };
    }
}

_Check_return_ HRESULT DesktopWindowImpl::GetRestoredClientSizeInDips(_Out_ wf::Size* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());

    if (m_bIsClosed)
    {
        IFCEXPECT_RETURN(m_trackedRestoredSize.has_value());
        *pValue = m_trackedRestoredSize->client;
        return S_OK;
    }

    // Maximized / minimized: report the Win32 restore size (what the window snaps back to).
    bool useRestoredClientSize = false;
    wf::Size restoredClientSize{};
    IFC_RETURN(TryGetWin32RestoredClientSizeInDips(&useRestoredClientSize, &restoredClientSize));
    if (useRestoredClientSize)
    {
        *pValue = restoredClientSize;
        return S_OK;
    }

    // In a non-sizing presenter (FullScreen/CompactOverlay) the OS doesn't expose the size the window
    // will restore to (it overwrites the Win32 restore rect with the live full-screen / PiP rect), so
    // we report the restored size we tracked from the last time the window was at its restored size.
    // This is independent of whether the app set Width/Height - the opt-in only governs whether the
    // runtime *resizes* the window, not what the getter reports. If nothing is tracked yet (e.g. the
    // window entered the presenter before it was ever shown in its restored state), fall back to the live size.
    if (!AppWindowPresenterSupportsSizing() && m_trackedRestoredSize)
    {
        *pValue = m_trackedRestoredSize->client;
        return S_OK;
    }

    wf::Rect bounds{};
    IFC_RETURN(get_BoundsImpl(&bounds));
    *pValue = wf::Size{ bounds.Width, bounds.Height };
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_WidthImpl(_Out_ DOUBLE* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());

    if (m_pendingClientWidthDips)
    {
        *pValue = *m_pendingClientWidthDips;
        return S_OK;
    }

    wf::Size size{};
    IFC_RETURN(GetRestoredClientSizeInDips(&size));
    *pValue = size.Width;
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_WidthImpl(DOUBLE value)
{
    ASSERT(AreNewWindowingApisEnabled());

    IFC_RETURN(ValidateWidthHeightValue(value));
    if (m_bIsClosed)
    {
        // Reuse the pending value as the post-close property value. The getter already gives it
        // precedence over the restored-size snapshot, and no native resize can be attempted.
        m_pendingClientWidthDips = value;
        return S_OK;
    }
    return ApplyOrDeferClientSizeInDips(value, std::nullopt);
}

_Check_return_ HRESULT DesktopWindowImpl::get_HeightImpl(_Out_ DOUBLE* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());

    if (m_pendingClientHeightDips)
    {
        *pValue = *m_pendingClientHeightDips;
        return S_OK;
    }

    wf::Size size{};
    IFC_RETURN(GetRestoredClientSizeInDips(&size));
    *pValue = size.Height;
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_HeightImpl(DOUBLE value)
{
    ASSERT(AreNewWindowingApisEnabled());

    IFC_RETURN(ValidateWidthHeightValue(value));
    if (m_bIsClosed)
    {
        // Reuse the pending value as the post-close property value. The getter already gives it
        // precedence over the restored-size snapshot, and no native resize can be attempted.
        m_pendingClientHeightDips = value;
        return S_OK;
    }
    return ApplyOrDeferClientSizeInDips(std::nullopt, value);
}

_Check_return_ HRESULT DesktopWindowImpl::ApplyOrDeferClientSizeInDips(std::optional<double> width, std::optional<double> height)
{
    ASSERT(AreNewWindowingApisEnabled());

    // Only setting Height opts into preserving client height across title-bar changes.
    if (height)
    {
        m_hasExplicitClientHeight = true;
    }

    // Before the first native activation, keep sizes pending unless Window.Activate has already
    // attempted initial placement. Also defer while WinUI applies saved placement, even if AppWindow.Show
    // already activated the window. FullScreen/CompactOverlay requests remain pending until
    // the presenter changes back to one that supports Width/Height.
    if (m_placementState == PlacementState::ApplyingInitialPlacement ||
        (m_bInitialWindowActivation && m_placementState != PlacementState::InitialPlacementAttempted) ||
        !AppWindowPresenterSupportsSizing())
    {
        if (width)
        {
            m_pendingClientWidthDips = width;
        }
        if (height)
        {
            m_pendingClientHeightDips = height;
        }
        return S_OK;
    }

    // Reset pending values for any dimension we're setting directly. Do this before resizing because
    // it's possible the app has a SizeChanged handler that needs to set pending width/height again.
    // (e.g. it goes FullScreen and then sets Window.Width)
    if (width)
    {
        m_pendingClientWidthDips.reset();
    }
    if (height)
    {
        m_pendingClientHeightDips.reset();
    }

    IFC_RETURN(ApplyRestoredClientSizeInDips(width, height));
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::ValidateWidthHeightValue(DOUBLE value)
{
    ASSERT(AreNewWindowingApisEnabled());

    if (DoubleUtil::IsNaN(value) || DoubleUtil::IsInfinity(value) || value < 0.0)
    {
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_INVALIDARG, ERROR_WINDOW_DESKTOP_WIDTH_HEIGHT_INVALID));
    }

    return S_OK;
}

// ----------------------------------------------------------------------
//                          IWindowPrivate
// ----------------------------------------------------------------------

_Check_return_ HRESULT DesktopWindowImpl::get_TransparentBackgroundImpl(_Out_ BOOLEAN* pValue)
{
    IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_NOTIMPL, ERROR_WINDOW_DESKTOP_NOT_IMPLEMENTED));

    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::put_TransparentBackgroundImpl(_In_ BOOLEAN value)
{
    IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_NOTIMPL, ERROR_WINDOW_DESKTOP_NOT_IMPLEMENTED));

    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::ShowImpl()
{
    if (ShowWindow(m_hwnd.get(), SW_RESTORE))
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());

        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(hr, ERROR_WINDOW_DESKTOP_SIZE_OR_POSITION_FAILED));

        // GLE may return 0, even after win32 API fails
        if (SUCCEEDED(hr))
        {
            IFC_RETURN(E_FAIL);
        }

        IFC_RETURN(hr);
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::HideImpl()
{
    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::MoveWindowImpl(_In_ INT x, _In_ INT y, _In_ INT width, _In_ INT height)
{
    // Moving the Window should not activate it
    if (SetWindowPos(m_hwnd.get(), nullptr, x, y, width, height, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER) == 0)
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());

        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(hr, ERROR_WINDOW_DESKTOP_SIZE_OR_POSITION_FAILED));

        // GLE may return 0, even after win32 API fails
        if (SUCCEEDED(hr))
        {
            IFC_RETURN(E_FAIL);
        }

        IFC_RETURN(hr);
    }

    return S_OK;
}

// Applies the requested client size in DIPs, preserving any unspecified dimension.
// Resizes a restored window immediately, or updates its Win32 restore rectangle while minimized/maximized.
_Check_return_ HRESULT DesktopWindowImpl::ApplyRestoredClientSizeInDips(std::optional<double> width, std::optional<double> height)
{
    ASSERT(AreNewWindowingApisEnabled());

    IFC_RETURN(CheckIsWindowClosed());
    IFCEXPECT_RETURN(width.has_value() || height.has_value());

    if (width)
    {
        IFC_RETURN(ValidateWidthHeightValue(*width));
    }
    if (height)
    {
        IFC_RETURN(ValidateWidthHeightValue(*height));
    }

    // Window.Width/Height describe the client area (in DIPs). There is no public Win32 API that
    // converts client<->window for a specific HWND while honoring its WM_NCCALCSIZE handler
    // (which is how ExtendsContentIntoTitleBar removes the top non-client area), and
    // AppWindow.ResizeClient gets this wrong for ExtendsContentIntoTitleBar windows (see
    // https://github.com/microsoft/microsoft-ui-xaml/issues/9529). So we compute the chrome
    // (outer-minus-client) ourselves:
    //   * Restored / live state: measure the live window directly (GetWindowRect - GetClientRect),
    //     which is exact because GetClientRect already reflects WM_NCCALCSIZE / ExtendsContentIntoTitleBar.
    //   * Maximized / minimized: the live rects don't represent the restored-state chrome, so we
    //     reuse a cached restored-state value or estimate it from window styles
    //     (GetSavedRestoreChromeSizeInPixels). The estimate is approximate.

    RECT windowRectScreen{};
    if (::GetWindowRect(m_hwnd.get(), &windowRectScreen) == 0)
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(SUCCEEDED(hr) ? E_FAIL : hr, ERROR_WINDOW_DESKTOP_SIZE_OR_POSITION_FAILED));
    }

    const float scale = GetWindowScale();

    WINDOWPLACEMENT placement = {};
    placement.length = sizeof(placement);

    bool updateRestoredBoundsOnly = false;
    if (::GetWindowPlacement(m_hwnd.get(), &placement) != 0)
    {
        updateRestoredBoundsOnly = (placement.showCmd == SW_SHOWMAXIMIZED ||
                                   placement.showCmd == SW_SHOWMINIMIZED);
    }

    if (updateRestoredBoundsOnly)
    {
        SIZE chromeSize{};
        IFC_RETURN(GetSavedRestoreChromeSizeInPixels(&chromeSize));

        // Tell Win32 the restored rect for this window using SetWindowPlacement.
        // It's awkward for a few reasons:
        //  - We need to set the rect, but we only care about the size.
        //  - We're only setting one axis (width or height) at a time, so we need to preserve the other axis.
        //  - It's possible we don't know the restored rect yet (e.g. app was launched maximized)
        //  - rcNormalPosition is in "workspace" coordinates, which are not the same as screen coordinates.
        // Solutions:
        //  - We first calculate what the restored rect currently is, then set only the axis we're updating.
        //  - If we don't have a restored rect, borrow the window's live rect. Expect app to set Width/Height together.
        //  - We reuse the origin as-is (workspace when we have a restored rect), and the extent is the same in both
        //    coord spaces, so no conversion is needed. Corner case: the "no restored rect" fallback borrows a screen
        //    origin, so restored position can be slightly off (top/left taskbar or 2nd monitor) - size is unaffected,
        //    and it only happens when launched maximized + never restored, so not worth converting.

        const RECT& restoredRectWs = placement.rcNormalPosition;
        const bool hasRestoredRect = !::IsRectEmpty(&restoredRectWs);
        placement.rcNormalPosition =
            hasRestoredRect
                ? restoredRectWs         // workspace coords (reused as-is)
                : windowRectScreen;      // screen coords - best-effort fallback, see corner case above

        if (width)
        {
            placement.rcNormalPosition.right = placement.rcNormalPosition.left +
                GetClampedWindowSizeInPixels(*width, scale, chromeSize.cx);
        }
        if (height)
        {
            placement.rcNormalPosition.bottom = placement.rcNormalPosition.top +
                GetClampedWindowSizeInPixels(*height, scale, chromeSize.cy);
        }

        if (::SetWindowPlacement(m_hwnd.get(), &placement) == 0)
        {
            HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
            IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(SUCCEEDED(hr) ? E_FAIL : hr, ERROR_WINDOW_DESKTOP_SIZE_OR_POSITION_FAILED));
        }

        // Keep the tracked restored size in sync with the rcNormalPosition we just wrote (same as the
        // live path below). Without this, switching straight from maximized/minimized into a non-sizing
        // presenter (FullScreen/CompactOverlay) - whose getter reads m_trackedRestoredSize - would
        // report the previously tracked size instead of the value just set.
        const int restoredOuterWidth = placement.rcNormalPosition.right - placement.rcNormalPosition.left;
        const int restoredOuterHeight = placement.rcNormalPosition.bottom - placement.rcNormalPosition.top;
        SetTrackedRestoredSize(
            wf::Size{ static_cast<float>((restoredOuterWidth - chromeSize.cx) / scale),
                      static_cast<float>((restoredOuterHeight - chromeSize.cy) / scale) },
            wf::Size{ static_cast<float>(chromeSize.cx) / scale,
                      static_cast<float>(chromeSize.cy) / scale });

        return S_OK;
    }

    // Restored / live state: measure the actual chrome from the live window (exact w.r.t.
    // WM_NCCALCSIZE / ExtendsContentIntoTitleBar - see MeasureLiveChromeInPixels).
    SIZE chromePx{};
    IFC_RETURN(MeasureLiveChromeInPixels(&chromePx));

    wf::Rect bounds{};
    IFC_RETURN(get_BoundsImpl(&bounds));
    const int windowWidth = GetClampedWindowSizeInPixels(width.value_or(bounds.Width), scale, chromePx.cx);
    const int windowHeight = GetClampedWindowSizeInPixels(height.value_or(bounds.Height), scale, chromePx.cy);

    // Track the realized size in WM_SIZE, before a SizeChanged handler can switch presenters.
    // Consume the flag there so a nested presenter resize cannot overwrite the restored size.
    const bool previousTrackOnNextSize = m_trackRestoredSizeOnNextSize;
    auto trackGuard = wil::scope_exit([this, previousTrackOnNextSize]()
    {
        m_trackRestoredSizeOnNextSize = previousTrackOnNextSize;
    });
    m_trackRestoredSizeOnNextSize = true;

    // SetWindowPos is in screen coordinates, matching GetWindowRect above.
    if (::SetWindowPos(m_hwnd.get(), nullptr, windowRectScreen.left, windowRectScreen.top, windowWidth, windowHeight, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER) == 0)
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(SUCCEEDED(hr) ? E_FAIL : hr, ERROR_WINDOW_DESKTOP_SIZE_OR_POSITION_FAILED));
    }

    // Remeasure both client and chrome if we're still restored, including when no WM_SIZE was sent.
    // Otherwise keep the snapshot from before the handler changed presenters or closed the window.
    TrackLastRestoredClientSize();

    return S_OK;
}

// Tries to get the normal client size in DIPs, but ONLY for a maximized/minimized window.
// Check pUseRestoredClientSize even on success; false means the caller must use another size source.
_Check_return_ HRESULT DesktopWindowImpl::TryGetWin32RestoredClientSizeInDips(_Out_ bool* pUseRestoredClientSize, _Out_ wf::Size* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());

    IFCPTR_RETURN(pUseRestoredClientSize);
    IFCPTR_RETURN(pValue);

    // The Win32 restore size: when the window is maximized or minimized, the client-area size (in
    // DIPs) it will snap back to when restored, derived from WINDOWPLACEMENT.rcNormalPosition. The
    // Width/Height getters report that instead of the live maximized/minimized size.
    // pUseRestoredClientSize is the "did this apply?" flag - we set it true (and fill pValue) only in
    // the maximized/minimized case; otherwise the caller falls back to another source.
    *pUseRestoredClientSize = false;
    *pValue = {};

    // This path only applies to a maximized or minimized window under a sizing-capable presenter.
    // For any other state (restored, or a non-sizing presenter like FullScreen/CompactOverlay) we
    // bail and let the caller use its own source: rcNormalPosition below is only meaningful as the
    // "restore to" rect for maximized/minimized, and the non-sizing presenters overwrite it anyway.
    WINDOWPLACEMENT placement = {};
    placement.length = sizeof(placement);
    if (::GetWindowPlacement(m_hwnd.get(), &placement) == 0 ||
        (placement.showCmd != SW_SHOWMAXIMIZED && placement.showCmd != SW_SHOWMINIMIZED) ||
        !AppWindowPresenterSupportsSizing())
    {
        return S_OK;
    }

    // rcNormalPosition is the window's restore rect (outer window rect). It is in *workspace*
    // coordinates while GetWindowRect (the empty-rect fallback below) is in *screen* coordinates.
    // That mismatch is harmless here because we only ever read this rect's extent (width/height) -
    // and a rect's extent is identical in both coordinate spaces, only the origin differs. We never
    // use restoredRect.left/top.
    RECT restoredRect = placement.rcNormalPosition;
    if (::IsRectEmpty(&restoredRect))
    {
        // The window has never had a restore rect (e.g. it was shown maximized and never restored),
        // so rcNormalPosition is empty. Fall back to the live window rect as a best-effort stand-in.
        if (::GetWindowRect(m_hwnd.get(), &restoredRect) == 0)
        {
            HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
            IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(SUCCEEDED(hr) ? E_FAIL : hr, ERROR_WINDOW_DESKTOP_SIZE_OR_POSITION_FAILED));
        }
    }

    // Convert the restore *window* rect to a *client* size: subtract the chrome (caption + borders),
    // then scale physical pixels down to DIPs. GetSavedRestoreChromeSizeInPixels returns the chrome for
    // the restored state (measured when possible, synthesized otherwise - it handles ECITB).
    const int outerWidth = restoredRect.right - restoredRect.left;
    const int outerHeight = restoredRect.bottom - restoredRect.top;

    SIZE chromeSize{};
    IFC_RETURN(GetSavedRestoreChromeSizeInPixels(&chromeSize));

    const float scale = GetWindowScale();

    pValue->Width = static_cast<float>((outerWidth - chromeSize.cx) / scale);
    pValue->Height = static_cast<float>((outerHeight - chromeSize.cy) / scale);
    *pUseRestoredClientSize = true;
    return S_OK;
}

// Gets outer width minus client width, and outer height minus client height, for the restored window, in pixels.
// Uses the cached value if available, or estimates it from window styles if needed.
_Check_return_ HRESULT DesktopWindowImpl::GetSavedRestoreChromeSizeInPixels(_Out_ SIZE* pChromeSize)
{
    ASSERT(AreNewWindowingApisEnabled());

    IFCPTR_RETURN(pChromeSize);

    // Preferred path: reuse the cached restored-state chrome. It is normally measured from the
    // live window in its restored state (see TrackLastRestoredClientSize). That measurement
    // (GetWindowRect - GetClientRect) already reflects WM_NCCALCSIZE, so it accounts for
    // ExtendsContentIntoTitleBar. Reuse it only while the title-bar setting still matches.
    // The cache can also hold an estimate if no matching measurement was available.
    // We special-case ExtendsContentIntoTitleBar because we already track it, but certainly the app
    // could call other Win32 APIs that will throw our estimates off.
    const bool extendsContentIntoTitleBar = m_windowChrome && m_windowChrome->IsChromeActive();
    if (m_trackedRestoredSize && m_trackedRestoredSize->extendsContentIntoTitleBar == extendsContentIntoTitleBar)
    {
        const float scale = GetWindowScale();
        pChromeSize->cx = static_cast<LONG>(std::round(m_trackedRestoredSize->chrome.Width * scale));
        pChromeSize->cy = static_cast<LONG>(std::round(m_trackedRestoredSize->chrome.Height * scale));
        return S_OK;
    }

    // Fallback: the window has never been restored, or its title-bar setting has changed.
    // We have no matching cached chrome to reuse and must synthesize it from the window styles.
    // AdjustWindowRectExForDpi takes no HWND and so can't run the window's WM_NCCALCSIZE handler;
    // ExtendsContentIntoTitleBar works *by* handling WM_NCCALCSIZE (it folds the top caption region
    // into the client area). When ExtendsContentIntoTitleBar is active, zero out the top expansion
    // returned by AdjustWindowRectExForDpi so the estimate does not count it as non-client height.
    // This synthesized branch is approximate.
    RECT chromeRect = { 0, 0, 0, 0 };
    const UINT dpi = ::GetDpiForWindow(m_hwnd.get());
    const DWORD style = static_cast<DWORD>(::GetWindowLongPtrW(m_hwnd.get(), GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(::GetWindowLongPtrW(m_hwnd.get(), GWL_EXSTYLE));
    if (::AdjustWindowRectExForDpi(&chromeRect, style, ::GetMenu(m_hwnd.get()) != nullptr, exStyle, dpi) == 0)
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(SUCCEEDED(hr) ? E_FAIL : hr, ERROR_WINDOW_DESKTOP_SIZE_OR_POSITION_FAILED));
    }

    if (m_windowChrome && m_windowChrome->IsChromeActive())
    {
        chromeRect.top = 0;
    }

    pChromeSize->cx = chromeRect.right - chromeRect.left;
    pChromeSize->cy = chromeRect.bottom - chromeRect.top;
    return S_OK;
}

bool DesktopWindowImpl::AppWindowPresenterSupportsSizing()
{
    ASSERT(AreNewWindowingApisEnabled());

    // Sizing is supported exactly when the window is on an OverlappedPresenter - the Default presenter
    // kind is backed by one so it QIs successfully, while FullScreen / CompactOverlay do not. This is the
    // same check the Min/Max feature uses to decide whether it has a presenter to push constraints to, so
    // we share TryGetOverlappedPresenter. Failures are logged (TRACE_HR_NORETURN) and fall through to a
    // null presenter -> "not sizing", which is the safe, conservative answer for callers (they use the
    // tracked restored size / cached chrome rather than trusting the live window rect).
    ctl::ComPtr<ixp::IOverlappedPresenter3> presenter;
    TRACE_HR_NORETURN(TryGetOverlappedPresenter(&presenter));

    return presenter != nullptr;
}

bool DesktopWindowImpl::IsInOverlappedRestoredState()
{
    ASSERT(AreNewWindowingApisEnabled());

    // A sizing-capable presenter (Default/Overlapped), neither maximized nor minimized. In any other
    // state the live window rect is the maximized / minimized / full-screen / compact rect, so it
    // does not represent the window's restored geometry.
    return AppWindowPresenterSupportsSizing() &&
           !::IsZoomed(m_hwnd.get()) &&
           !::IsIconic(m_hwnd.get());
}

_Check_return_ HRESULT DesktopWindowImpl::ApplyPendingClientSizeIfNeeded()
{
    ASSERT(AreNewWindowingApisEnabled());

    if (!m_pendingClientWidthDips && !m_pendingClientHeightDips)
    {
        return S_OK;
    }

    // A presenter change while WinUI applies saved placement must leave these requests pending.
    // FullScreen/CompactOverlay requests also stay pending until the presenter changes
    // back to one that supports Width/Height (OnAppWindowChanged).
    if (m_placementState == PlacementState::ApplyingInitialPlacement ||
        !AppWindowPresenterSupportsSizing())
    {
        return S_OK;
    }

    const std::optional<double> width = m_pendingClientWidthDips;
    const std::optional<double> height = m_pendingClientHeightDips;

    IFC_RETURN(ApplyRestoredClientSizeInDips(width, height));

    // A SizeChanged handler can close the window while applying the request.
    if (!m_bIsClosed)
    {
        m_pendingClientWidthDips.reset();
        m_pendingClientHeightDips.reset();
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::OnAppWindowChanged(_In_ ixp::IAppWindow* sender, _In_ ixp::IAppWindowChangedEventArgs* args)
{
    // Internal callback shared by window sizing, modal visibility tracking, and the Windows 10 top-border workaround.
    // Once the window is closed there's nothing to update, so quietly do nothing.
    if (m_bIsClosed)
    {
        return S_OK;
    }

    if (AreNewWindowingApisEnabled() && m_isShowingAsDialog && !m_bIsClosing)
    {
        boolean didVisibilityChange = false;
        if (SUCCEEDED(args->get_DidVisibilityChange(&didVisibilityChange)) && didVisibilityChange)
        {
            boolean isVisible = true;
            if (sender != nullptr && SUCCEEDED(sender->get_IsVisible(&isVisible)) && !isVisible)
            {
                ctl::ComPtr<xaml::IWindow> spWindow;
                IFC_RETURN(ResolveWindowWeakReference(&spWindow));
                if (!m_dialogResult.has_value())
                {
                    m_dialogResult = false;
                }
                CleanupModalState(/*restoreActivation*/ true, /*completeAsyncOp*/ true);
            }
        }
    }

    boolean didPresenterChange = false;
    IFC_RETURN(args->get_DidPresenterChange(&didPresenterChange));
    if (!didPresenterChange)
    {
        return S_OK;
    }

    // Size updates below can run handlers that close the Window and release the app's last reference.
    // Keep the Window alive until this callback returns.
    ctl::ComPtr<xaml::IWindow> spWindow;
    IFC_RETURN(ResolveWindowWeakReference(&spWindow));

    if (AreNewWindowingApisEnabled())
    {
        RefreshWindowPlacementEligibility();
    }

    if (DesktopUtility::IsPriorToWindows11() && m_windowChrome)
    {
        // Style/size messages can arrive while AppWindow still reports the old presenter.
        // Now that the window should be settled, we need to poke WindowChrome so it has a chance
        // to apply (or remove) the Windows 10 top-border workaround if needed.
        m_windowChrome->RefreshContainerSizeAndPosition();
    }
    if (!AreNewWindowingApisEnabled())
    {
        return S_OK;
    }

    // Width/Height: when the presenter changes to one that supports Width/Height again (Default/Overlapped),
    // apply any client size we remembered while a non-sizing presenter (FullScreen/CompactOverlay) was
    // active. ApplyPendingClientSizeIfNeeded is a no-op when nothing is pending or the new presenter still
    // doesn't support sizing. We skip this until the window has been shown once - the initial pending size
    // is applied by ActivateImpl to avoid resizing before the first show.
    if (!m_bInitialWindowActivation)
    {
        IFC_RETURN(ApplyPendingClientSizeIfNeeded());
    }

    // Min/Max size: re-apply the app's constraints now that we may be back on an OverlappedPresenter (they
    // may have been set while a different presenter was active). No-op if the app never set any.
    IFC_RETURN(ApplySizeConstraintsToPresenterIfOverlapped());

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::SetAtlasSizeHintImpl(UINT width, UINT height)
{
    IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_NOTIMPL, ERROR_WINDOW_DESKTOP_NOT_IMPLEMENTED));

    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::ReleaseGraphicsDeviceOnSuspendImpl(BOOLEAN enable)
{
    IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_NOTIMPL, ERROR_WINDOW_DESKTOP_NOT_IMPLEMENTED));

    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::SetAtlasRequestCallbackImpl(_In_opt_ xaml::IAtlasRequestCallback* callback)
{
    IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_NOTIMPL, ERROR_WINDOW_DESKTOP_NOT_IMPLEMENTED));

    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::GetWindowContentBoundsForElementImpl(
    _In_ xaml::IDependencyObject* element,
    _Out_ wf::Rect* rect)
{
    IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_NOTIMPL, ERROR_WINDOW_DESKTOP_NOT_IMPLEMENTED));

    return E_NOTIMPL;
}

// --------------------------------------------
//          Desktop Window Methods
// --------------------------------------------
_Check_return_ HRESULT DesktopWindowImpl::RaiseWindowActivatedEvent(_In_ const xaml::WindowActivationState state)
{
    // Create and populate the WindowActivated event args
    ctl::ComPtr<WindowActivatedEventArgs> windowActivatedEventArgs;
    IFC_RETURN(ctl::make(&windowActivatedEventArgs));
    IFC_RETURN(windowActivatedEventArgs->put_Handled(FALSE));
    IFC_RETURN(windowActivatedEventArgs->put_WindowActivationState(state));

    // Raise the WindowActivated event
    IFC_RETURN(m_activatedEventSource.Raise(m_dxamlWindowInstance, windowActivatedEventArgs.Get()));

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::RaiseWindowVisibilityChangedEvent(_In_ const BOOLEAN visible)
{
    // Create and populate the VisibilityChanged event args
    ctl::ComPtr<WindowVisibilityChangedEventArgs> windowVisibilityChangedEventArgs;
    IFC_RETURN(ctl::make(&windowVisibilityChangedEventArgs));

    IFC_RETURN(windowVisibilityChangedEventArgs->put_Visible(visible));
    IFC_RETURN(windowVisibilityChangedEventArgs->put_Handled(FALSE));

    // Raise the VisibilityChanged event
    IFC_RETURN(m_visibilityChangedEventSource.Raise(m_dxamlWindowInstance, windowVisibilityChangedEventArgs.Get()));

    return S_OK;
}


_Check_return_ HRESULT DesktopWindowImpl::OnDesktopWindowXamlSourceTakeFocusRequested(_In_ xaml::Hosting::IDesktopWindowXamlSource* desktopWindowXamlSource, _In_ xaml::Hosting::IDesktopWindowXamlSourceTakeFocusRequestedEventArgs* args)
{
    ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationRequest> ifocusNavigationRequest;
    IFC_RETURN(args->get_Request(&ifocusNavigationRequest));
    GUID correlationId;
    IFC_RETURN(ifocusNavigationRequest->get_CorrelationId(&correlationId));

    if (correlationId == m_lastTakeFocusRequestCorrelationId)
    {
        // If the correlationId is the same as the previous correlationId, do not cycle focus
        // from the last focusable element (forward: e.g. tab on the last element), or from
        // the first focusable element to thelast focusable element (reverse: e.g. shift-tab
        // on the first focusable element) when there is only a single focusable element.

        // WasFocusMoved may be false, but no action is required
        ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationResult> spResult;
        IFCFAILFAST(RestoreFocus(&spResult));

        return S_OK;
    }

    // Store this TakeFocusRequested correlation Id for comparison against the next
    // TakeFocusRequested event from DesktopWindowXamlSource.
    m_lastTakeFocusRequestCorrelationId = correlationId;

    xaml_hosting::XamlSourceFocusNavigationReason takeFocusReason = xaml_hosting::XamlSourceFocusNavigationReason_Programmatic;
    IFC_RETURN(ifocusNavigationRequest->get_Reason(&takeFocusReason));

    if (takeFocusReason == xaml_hosting::XamlSourceFocusNavigationReason_First
        || takeFocusReason == xaml_hosting::XamlSourceFocusNavigationReason_Last)
    {
        // The XamlSourceFocusNavigationReason sent by TakeFocusRequested will be 'First'
        // when tabbing past the last focusable element and 'Last' when shift-tabbing
        // from the first focusable element.
        ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationRequest> spRequest;
        wrl_wrappers::HStringReference xamlSourceClassName(RuntimeClass_Microsoft_UI_Xaml_Hosting_XamlSourceFocusNavigationRequest);
        ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationRequestFactory> spRequestFactory = NULL;
        IFC_RETURN(ctl::GetActivationFactory(xamlSourceClassName.Get(), &spRequestFactory));
        spRequestFactory->CreateInstanceWithHintRectAndCorrelationId(takeFocusReason, wf::Rect(), correlationId, &spRequest);

        ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationResult> spResultIgnored;
        IFC_RETURN(m_desktopWindowXamlSource->NavigateFocus(spRequest.Get(), &spResultIgnored));
    }

    // (For directional focus Left/Right/Up/Down, don't move or wrap when we get to the sides of the window. Just do
    // nothing, directional focus will stop if there are no more elements in that direction.)

    return S_OK;
}

LRESULT LResultFromHResult(HRESULT hr)
{
    VERIFYHR(hr);
    return 0;
}

// Handle the complete background erase, including the reserved top strip.
// Return false if this path does not apply or painting fails, so the caller
// can fall back to the existing background erase.
bool DesktopWindowImpl::TryEraseBackgroundForWindowTopBorder(HDC hdc, COLORREF backgroundColor)
{
    ASSERT(DesktopUtility::IsPriorToWindows11());

    // The one-pixel XAML offset can remain in borderless windows.
    // Only treat it as a border when the HWND still has a native frame.
    const bool shouldPaintTopRow = m_windowChrome && m_windowChrome->ShouldPaintTopRowOfClientArea();
    const RECT rc = WindowHelpers::GetClientWindowCoordinates(m_hwnd.get());

    const LONG topRowHeight = 1;
    if (!shouldPaintTopRow || (rc.top + topRowHeight) > rc.bottom)
    {
        return false;
    }

    // If there's no GDI redirection bitmap, there's no reason to draw with GDI.
    if ((::GetWindowLongPtrW(m_hwnd.get(), GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) != 0)
    {
        return false;
    }

    // We're going to draw two rectangles: one for the gap between the top of the client area and the WinUI
    // content, and one behind the WinUI content itself (to match behavior of WM_ERASEBKGND).
    // In practice, the topRowRect is 1px high because we leave a 1px gap between the top of the client area and the island.
    const RECT topRowRect = { rc.left, rc.top, rc.right, rc.top + topRowHeight };
    const RECT backgroundRect = { rc.left, topRowRect.bottom, rc.right, rc.bottom };

    if (backgroundRect.top < backgroundRect.bottom)
    {
        const auto oldColor = ::SetBkColor(hdc, backgroundColor);

        // ETO_OPAQUE with no text fills the rectangle using the DC's background
        // color. Preserve the existing erase below the strip, then restore the DC.
        ::ExtTextOut(hdc, 0, 0, ETO_OPAQUE, &backgroundRect, NULL, 0, NULL);
        if (oldColor != CLR_INVALID)
        {
            ::SetBkColor(hdc, oldColor);
        }
    }

    HIGHCONTRASTW highContrast = { sizeof(HIGHCONTRASTW) };
    const bool isHighContrast =
        ::SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(HIGHCONTRASTW), &highContrast, 0) &&
        (highContrast.dwFlags & HCF_HIGHCONTRASTON) != 0;

    // In standard themes, we want transparent black (RGB = 0, alpha = 0). DWM draws the window border behind the top of
    // the client area (y=0) when ExtendsContentIntoTitleBar is true (as it is now). Making our strip transparent lets
    // DWM's border pixels remain visible instead of covering them with our background. The visible border color
    // therefore comes from DWM, not from this brush. Filling with GDI black produces these all-zero pixels; BLACK_BRUSH
    // itself is not alpha-aware. This follows the documented DWM black-background technique:
    // https://learn.microsoft.com/windows/win32/dwm/customframe#extending-the-client-frame
    //
    // On Windows 10, High Contrast leaves this row visibly black if we paint with BLACK_BRUSH. Paint the COLOR_WINDOWFRAME
    // color directly instead.
    const HBRUSH borderBrush = isHighContrast
        ? ::GetSysColorBrush(COLOR_WINDOWFRAME)
        : static_cast<HBRUSH>(::GetStockObject(BLACK_BRUSH));
    if (!::FillRect(hdc, &topRowRect, borderBrush))
    {
        TRACE_HR_NORETURN(E_FAIL);
        return false;
    }

    return true;
}

LRESULT DesktopWindowImpl::OnMessage(
    UINT uMsg,
    WPARAM wParam,
    LPARAM lParam) noexcept
{
    // Keep the Window alive through callbacks without reviving an owner queued for final release.
    ctl::ComPtr<xaml::IWindow> spWindow;
    IFCFAILFAST(ResolveWindowWeakReference(&spWindow));

    // During WM_DESTROY, ResolveWindowWeakReference may be null if no event handlers were registered.
    // Hold a strong reference directly on m_dxamlWindowInstance so Shutdown(false) unpegging cannot
    // delete this DesktopWindowImpl before OnMessage finishes.
    ctl::ComPtr<xaml::IWindow> spDestroyWindowGuard;
    if (uMsg == WM_DESTROY && !spWindow && m_dxamlWindowInstance != nullptr)
    {
        spDestroyWindowGuard = m_dxamlWindowInstance;
    }

    wrl::ComPtr<WindowShowDialogAsyncOperation> pendingDestroyAsyncOp;
    std::optional<bool> pendingDestroyDialogResult;
    if (AreNewWindowingApisEnabled())
    {
        switch (uMsg)
        {
            case WM_ENTERSIZEMOVE:
                m_inSizeMove = true;
                break;
            case WM_EXITSIZEMOVE:
                m_inSizeMove = false;
                // This message means an end-user drag just finished, so the window is now at its final size.
                // Track it immediately.
                TrackLastRestoredClientSize();
                break;
            case WM_ENDSESSION:
                if (wParam)
                {
                    TRACE_HR_NORETURN(SaveWindowPlacement());
                }
                break;
            case WM_SHOWWINDOW:
                if (wParam == FALSE && lParam == 0 && m_isShowingAsDialog && !m_bIsClosing && !m_bIsClosed)
                {
                    if (!m_dialogResult.has_value())
                    {
                        m_dialogResult = false;
                    }
                    CleanupModalState(/*restoreActivation*/ true, /*completeAsyncOp*/ true);
                }
                break;
            case WM_DESTROY:
                TRACE_HR_NORETURN(SaveWindowPlacement());
                if (m_isShowingAsDialog)
                {
                    if (!m_dialogResult.has_value())
                    {
                        m_dialogResult = false;
                    }
                    pendingDestroyDialogResult = m_dialogResult;
                    CleanupModalState(/*restoreActivation*/ false, /*completeAsyncOp*/ false, &pendingDestroyAsyncOp);
                }
                if (!m_bIsClosed)
                {
                    // Unexpected native DestroyWindow (e.g. direct Win32 DestroyWindow on this or its owner HWND):
                    // finish unregistering from DXamlCore and tearing down XAML so no stale map entry blocks
                    // DispatcherShutdownMode::OnLastWindowClose.
                    m_bIsClosed = true;
                    m_bIsClosing = false;
                    m_sizeChangedEventSource.Clear();
                    m_activatedEventSource.Clear();
                    m_closedEventSource.Clear();
                    m_visibilityChangedEventSource.Clear();
                    if (m_desktopWindowXamlSource)
                    {
                        m_desktopWindowXamlSource->PrepareToClose();
                    }
                    Shutdown(/*destroyHwnd*/ false);
                }
                break;
        }
    }

    // When DispatcherShutdownMode is OnLastWindowClose, exit FrameworkApplication::ProcessMessage when the last WinUI
    // Desktop Window is destroyed.
    auto dxamlCore = DirectUI::DXamlCore::GetCurrent();
    if ((WM_DESTROY == uMsg)
        && dxamlCore->m_handleToDesktopWindowMap.empty()
        && dxamlCore->GetDispatcherShutdownMode() == xaml::DispatcherShutdownMode_OnLastWindowClose)
    {
        PostQuitMessage(0);
        CompletePendingShowDialogAsyncOp(pendingDestroyAsyncOp.Get(), pendingDestroyDialogResult);

        return 0;
    }

    if (WM_DESTROY == uMsg && pendingDestroyAsyncOp)
    {
        CompletePendingShowDialogAsyncOp(pendingDestroyAsyncOp.Get(), pendingDestroyDialogResult);
    }

    switch (uMsg)
    {
        case WM_DPICHANGED:
            return OnDpiChanged(wParam, lParam);
        case WM_CLOSE:
            return LResultFromHResult(OnClosed());
        case WM_MOVE:
            return LResultFromHResult(OnMoved(wParam, lParam));
        case WM_SIZE:
            return LResultFromHResult(OnSizeChanged(wParam, lParam));
        case WM_ACTIVATE:
            return LResultFromHResult(OnActivate(wParam, lParam));
        case WM_NCRBUTTONUP:
            return LResultFromHResult(OnNonClientRegionButtonUp(wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)));
        case WM_ERASEBKGND:
        {
            Theming::Theme appTheme = Theming::Theme::None;
            ctl::ComPtr<xaml::IUIElement> content;
            if(!m_bIsClosed && SUCCEEDED(get_ContentImpl(&content)) && content)
            {
                ctl::ComPtr<DirectUI::FrameworkElement> contentAsFE;
                VERIFYHR(content.As<DirectUI::FrameworkElement>(&contentAsFE));
                ASSERT(contentAsFE != nullptr);

                xaml::ElementTheme actualTheme;
                VERIFYHR(contentAsFE->get_ActualTheme(&actualTheme));
                if (actualTheme != xaml::ElementTheme_Default)
                {
                    appTheme = actualTheme == xaml::ElementTheme_Light ? Theming::Theme::Light : Theming::Theme::Dark;
                }
            }

            auto hdc = (HDC)wParam;
            auto color = ColorUtils::GetWUColor(dxamlCore->GetHandle()->GetFrameworkTheming()->GetHwndBackground(appTheme));
            if (DesktopUtility::IsPriorToWindows11())
            {
                if (TryEraseBackgroundForWindowTopBorder(hdc, RGB(color.R, color.G, color.B)))
                {
                    return 1;
                }
            }

            RECT rc = WindowHelpers::GetClientWindowCoordinates(m_hwnd.get());
            auto oldColor  = ::SetBkColor(hdc, RGB(color.R, color.G, color.B));
            ASSERT(oldColor != CLR_INVALID);
            ::ExtTextOut(hdc, 0, 0, ETO_OPAQUE, &rc, NULL, 0, NULL);
            // restore old color back
            ::SetBkColor(hdc, oldColor);
            return 1;
        }
        default:
        {
            LRESULT nonClientAreaResult = 0;
            if (m_windowChrome)
            {
                if (m_windowChrome->HandleMessage(uMsg, wParam, lParam, &nonClientAreaResult))
                {
                    return nonClientAreaResult;
                }
            }
        }
    }

    return BaseWindow::OnMessage(uMsg, wParam, lParam);
}

// This is a private method that is only called from a Microsoft::UI::XAML::Window
// instance.  DXamlCore will always outlive any Window instances.
/* static */ _Check_return_ Window* DesktopWindowImpl::GetMUXWindowFromHwnd(_In_ DXamlCore* dxamlCore, _In_ const HWND& topLevelDesktopWindowHwnd)
{
    const auto& iter = dxamlCore->m_handleToDesktopWindowMap.find(topLevelDesktopWindowHwnd);
    if (iter != dxamlCore->m_handleToDesktopWindowMap.end())
    {
        // WinUI Desktop Windows should always be registered.  A failed
        // Window lookup is a non-recoverable error.
        return dxamlCore->m_handleToDesktopWindowMap[topLevelDesktopWindowHwnd];
    }

    return nullptr;
}

_Check_return_ HRESULT DesktopWindowImpl::OnActivate(WPARAM wParam, LPARAM lParam)
{
    // https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-activate
    // higher bits mention if a window is minimized or not. non -zero value indicates that it is minimized.
    const bool isWindowMinimized = HIWORD(wParam) != 0;

    // Fire the Window Activated event for Xaml listeners
    // Don't raise xaml activation events if window is minimized
    if (!isWindowMinimized && WA_ACTIVE == LOWORD(wParam))
    {
        // WA_ACTIVE  : The window has been activated programmatically.
        IFC_RETURN(RaiseWindowActivatedEvent(xaml::WindowActivationState_CodeActivated));
    }
    else if (!isWindowMinimized && WA_CLICKACTIVE == LOWORD(wParam))
    {
        // WA_CLICKACTIVE : The window has been activated by pointer.
        IFC_RETURN(RaiseWindowActivatedEvent(xaml::WindowActivationState_PointerActivated));
    }
    else if (WA_INACTIVE == LOWORD(wParam))
    {
        if (!isWindowMinimized)
        {
            // Save the handle of the child window that currently has Focus.  The child
            // window will be given focus the next time this window is activated.
            // if triggered by window minimize, GetFocus returns null
            HWND hwndFocus = ::GetFocus();

            if (hwndFocus && IsChild(m_hwnd.get(), hwndFocus))
            {
                m_lastFocusedWindowHandle = hwndFocus;
            }
        }

        IFC_RETURN(RaiseWindowActivatedEvent(xaml::WindowActivationState_Deactivated));
    }
    //
    // If the window has been activated and is not minimized, set focus on the last child window
    // that had focus.  If that child window is the composition island, restore focus if window is not already closed.
    //
    if (!m_bIsClosed && !isWindowMinimized && (WA_INACTIVE != LOWORD(wParam)))
    {
        // Set the focus to the child window that last had focus when this window was deactivated.
        // also enters when on such deactivation cases where m_lastFocusedWindowHandle didn't get set like in case of window minimize
        if (m_lastFocusedWindowHandle == nullptr || (m_lastFocusedWindowHandle == CInputServices::GetUnderlyingInputHwndFromIslandInputSite(m_islandInputSite.Get())))
        {
            // If focus is being set back on the island, set window focus to it and restore focus position.
            SetFocusToContentIsland();

            // WasFocusMoved may be false, but no action is required
            ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationResult> spResult;
            IFCFAILFAST(RestoreFocus(&spResult));
        }
        else
        {
            ::SetFocus(m_lastFocusedWindowHandle);
        }
    }

    //
    // If this is the first time the window has been activated, fire Window.Visible.
    // a window can be activated to minimized state (ShowWindow SW_SHOWMINIMIZED), skip the below steps in that case
    if (!isWindowMinimized && m_bInitialWindowActivation)
    {
        // Force focus on the island.
        SetFocusToContentIsland();

        // Raise VisibilityChanged on initial Window Activation
        m_bInitialWindowActivation = false;
        IFC_RETURN(RaiseWindowVisibilityChangedEvent(TRUE));
    }

    return S_OK;
}

// Method Description:
// - Opens the window's system menu.
// - The system menu is the menu that opens when the user presses Alt+Space or
//   right clicks on the title bar.
// - Before updating the menu, we update the buttons like "Maximize" and
//   "Restore" so that they are grayed out depending on the window's state.
// Arguments:
// - cursorX: the cursor's X position in screen coordinates
// - cursorY: the cursor's Y position in screen coordinates
void DesktopWindowImpl::OpenSystemMenu(const int cursorX, const int cursorY) const noexcept
{
    const auto systemMenu = ::GetSystemMenu(m_hwnd.get(), FALSE);

    WINDOWPLACEMENT placement = {};
    if (!::GetWindowPlacement(m_hwnd.get(), &placement))
    {
        return;
    }
    const bool isMaximized = placement.showCmd == SW_SHOWMAXIMIZED;

    // Update the options based on window state.
    MENUITEMINFO mii = {};
    mii.cbSize = sizeof(MENUITEMINFO);
    mii.fMask = MIIM_STATE;
    mii.fType = MFT_STRING;
    static const auto setState = [&](UINT item, bool enabled) {
        mii.fState = enabled ? MF_ENABLED : MF_DISABLED;
        ::SetMenuItemInfo(systemMenu, item, FALSE, &mii);
    };
    setState(SC_RESTORE, isMaximized);
    setState(SC_MOVE, !isMaximized);
    setState(SC_SIZE, !isMaximized);
    setState(SC_MINIMIZE, true);
    setState(SC_MAXIMIZE, !isMaximized);
    setState(SC_CLOSE, true);
    ::SetMenuDefaultItem(systemMenu, UINT_MAX, FALSE);

    const auto ret = ::TrackPopupMenuEx(systemMenu, TPM_RETURNCMD, cursorX, cursorY, m_hwnd.get(), nullptr);
    if (ret != 0)
    {
        ::PostMessage(m_hwnd.get(), WM_SYSCOMMAND, ret, 0); //send selected menu item as command
    }
}

_Check_return_ HRESULT DesktopWindowImpl::OnNonClientRegionButtonUp(WPARAM wParam, const int x, const int y)
{
    if (wParam == HTCAPTION)
    {
        OpenSystemMenu(x, y);
    }

    return S_OK;
}

void DesktopWindowImpl::SetFocusToContentIsland()
{
    // null check because it can be called quite early when DWXS is not yet initialized
    if (m_desktopWindowXamlSource)
    {
        if (xaml_hosting::IXamlIslandRoot* island = m_desktopWindowXamlSource->GetXamlIslandRootNoRef())
        {
            boolean success = false;
            VERIFYHR(island->TrySetFocus(&success));
            ASSERT(success, L"Moving focus to content island failed");
        }
    }
}

LRESULT DesktopWindowImpl::OnDpiChanged(
    WPARAM wParam,
    LPARAM lParam)
{
    RECT* const rcWindow = (RECT*)lParam;

    // Min/max constraints live on the presenter as physical pixels. The presenter enforces the max as a
    // Win32 max track size (and the min as a min track size), so resizing with the stale old-DPI pixel
    // values still in place would clamp the window. Clear the constraints we own, let SetWindowPos resize
    // to the new DPI unhindered, then re-apply: now that the window sits at the new DPI, ApplySizeConstraints
    // measures the live chrome if restored, or uses cached restored-state chrome or an estimate otherwise.
    // We only bother when the app has set a constraint, so windows that don't use the feature pay nothing here.
    const bool hasSizeConstraints =
        AreNewWindowingApisEnabled() && (m_minWidth || m_minHeight || m_maxWidth || m_maxHeight);
    if (hasSizeConstraints)
    {
        VERIFYHR(ClearOwnedConstraintsOnPresenterIfOverlapped());
    }

    SetWindowPos(m_hwnd.get(),
                    nullptr,
                    rcWindow->left,
                    rcWindow->top,
                    rcWindow->right - rcWindow->left,
                    rcWindow->bottom - rcWindow->top,
                    SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);

    if (hasSizeConstraints)
    {
        VERIFYHR(ApplySizeConstraintsToPresenterIfOverlapped());
    }

    return 0;
}

_Check_return_ HRESULT DesktopWindowImpl::OnSizeChanged(
    WPARAM wParam,
    LPARAM lParam)
{
    const bool trackSynchronously = m_trackRestoredSizeOnNextSize;
    if (AreNewWindowingApisEnabled() && trackSynchronously)
    {
        m_trackRestoredSizeOnNextSize = false;
        // Call TrackLastRestoredClientSize directly only when we expect the size change came from our call to SetWindowPos.
        // Otherwise, it could be due to the AppWindow presenter changing, and in that case we don't want to consider the current
        // size as the restored size.
        TrackLastRestoredClientSize();
    }

    ResizeWindowToDesktopWindowXamlSourceWindowDimensions(wParam, lParam);
    IFC_RETURN(RaiseWindowSizeChangedEvent());

    switch (wParam)
    {
        case SIZE_RESTORED:
        case SIZE_MAXIMIZED:
        {
            if (m_bMinimizedOrHidden)
            {
                m_bMinimizedOrHidden = false;

                IFC_RETURN(RaiseWindowVisibilityChangedEvent(TRUE /* visible */));
            }
        }
        break;

        case SIZE_MINIMIZED:
        {
            if (!m_bMinimizedOrHidden)
            {
                m_bMinimizedOrHidden = true;

                IFC_RETURN(RaiseWindowVisibilityChangedEvent(FALSE /* visible */));
            }
        }
        break;
    }
    
    // NOTE: This is fragile. We need the window's "restored size" while the AppWindow is in a presenter
    // other than Overlapped (FullScreen/CompactOverlay) so the Width/Height getters return correct values.
    // BUT the AppWindow gives us no API to get (or set) that restored size, and when the presenter changes
    // it resizes the window *before* raising the Changed event. (The clean fix would be an AppWindow/IXP
    // API to read the true restored rect - that would let us delete most of this WM_SIZE shadow-tracking.)
    //
    // SO we track the size from WM_SIZE ourselves. For non-drag size changes we defer the write to a
    // DispatcherQueue callback (below) so we can re-check, once things settle, that the change wasn't just
    // the presenter mid-transition. A user drag is tracked synchronously at WM_EXITSIZEMOVE. Our own
    // Width/Height resize is tracked in its first WM_SIZE above, before we raise Window.SizeChanged.
    //
    // Note this staleness is limited to the getter. We never push tracked/stale sizes back onto the window.
    // We only re-apply a size on presenter-exit when the app set one through Width/Height while in the presenter
    // (using ApplyPendingClientSizeIfNeeded).
    // Only SIZE_RESTORED represents the window in its restored geometry - maximize/minimize (and the
    // owner-driven SIZE_MAXSHOW/SIZE_MAXHIDE) don't, and TrackLastRestoredClientSize would ignore them
    // anyway (it re-checks IsInOverlappedRestoredState), so there's no point scheduling a no-op there.
    if (AreNewWindowingApisEnabled() && !trackSynchronously && wParam == SIZE_RESTORED && m_hwnd && !m_inSizeMove)
    {
        ScheduleTrackLastRestoredClientSize();
    }

    return S_OK;
}

void DesktopWindowImpl::ScheduleTrackLastRestoredClientSize()
{
    ASSERT(AreNewWindowingApisEnabled());

    // Coalesce the burst of WM_SIZE messages a drag produces into a single deferred re-evaluation.
    if (m_restoredSizeUpdateScheduled || !m_dxamlCoreNoRef)
    {
        return;
    }

    msy::IDispatcherQueue* dispatcherQueue = m_dxamlCoreNoRef->GetDispatcherQueueNoRef();
    if (!dispatcherQueue)
    {
        return;
    }

    // Capture a lifetime sentinel (a shared flag) instead of relying on 'this' staying alive: the
    // queued callback runs on a later turn of the message loop, and the window could be closed and
    // this object destroyed before then (e.g. in a multi-window app). Shutdown() clears the flag, so
    // a callback that outlives the window simply does nothing instead of touching freed memory. The
    // sentinel is allocated lazily here (first enqueue) so windows that never schedule one pay nothing.
    if (!m_isWindowAlive)
    {
        m_isWindowAlive = std::make_shared<bool>(true);
    }
    std::shared_ptr<bool> alive = m_isWindowAlive;
    auto callback = WRLHelper::MakeAgileCallback<msy::IDispatcherQueueHandler>([this, alive]() -> HRESULT
    {
        if (*alive)
        {
            TrackLastRestoredClientSize();
        }
        return S_OK;
    });

    boolean enqueued = false;
    if (SUCCEEDED(dispatcherQueue->TryEnqueue(callback.Get(), &enqueued)) && enqueued)
    {
        m_restoredSizeUpdateScheduled = true;
    }
}

// Remembers the live client size and chrome in DIPs for Width/Height getters when the window is not restored.
// Updates the snapshot only while the window is open and restored with an Overlapped presenter; never resizes it.
void DesktopWindowImpl::TrackLastRestoredClientSize()
{
    ASSERT(AreNewWindowingApisEnabled());

    m_restoredSizeUpdateScheduled = false;

    // Only track the size when the live window actually represents its restored geometry.
    if (m_bIsClosed || !IsInOverlappedRestoredState())
    {
        return;
    }

    // Track the client size and its chrome together (the maximized/minimized restored path reuses
    // the chrome instead of synthesizing it from window styles). Best-effort: if either read fails we
    // leave the previously tracked size untouched.
    wf::Rect bounds{};
    SIZE chromePx{};
    if (SUCCEEDED(get_BoundsImpl(&bounds)) && SUCCEEDED(MeasureLiveChromeInPixels(&chromePx)))
    {
        const float scale = GetWindowScale();
        SetTrackedRestoredSize(
            wf::Size{ bounds.Width, bounds.Height },
            wf::Size{ static_cast<float>(chromePx.cx) / scale, static_cast<float>(chromePx.cy) / scale });
    }
}

_Check_return_ HRESULT DesktopWindowImpl::OnMoved(WPARAM wParam, LPARAM lParam)
{
    RepositionWindowToDesktopWindowXamlSourceWindowDimensions(wParam, lParam);
    return S_OK;
}


_Check_return_ HRESULT DesktopWindowImpl::OnClosed()
{
    IFC_RETURN(CloseImpl());

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::RestoreFocus(_Outptr_ xaml_hosting::IXamlSourceFocusNavigationResult** result)
{
    // Create a XamlSourceFocusNavigationRequest
    ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationRequest> spRequest;
    wrl_wrappers::HStringReference xamlSourceClassName(RuntimeClass_Microsoft_UI_Xaml_Hosting_XamlSourceFocusNavigationRequest);
    ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationRequestFactory> spRequestFactory;
    IFC_RETURN(ctl::GetActivationFactory(xamlSourceClassName.Get(), &spRequestFactory));
    spRequestFactory->CreateInstance(xaml_hosting::XamlSourceFocusNavigationReason_Restore, &spRequest);

    // Move focus to the composition island
    IFCFAILFAST(m_desktopWindowXamlSource->NavigateFocus(spRequest.Get(), result));

    return S_OK;
}

void DesktopWindowImpl::RegisterDesktopWindowClass()
{
    WNDCLASSEXW wndClassEx = {};

    // TODO: WINUI_DESKTOP: This could crash the app if two threads both get
    // inside of this if{} block in trying to register the class.  You could
    // either on failure recheck if the class is registered and failfast then,
    // or add a lock outside the if.
    //
    // Register the desktop window class if it has not already been registered
    if (GetClassInfoExW(g_hInstance, s_windowClassName, &wndClassEx) == 0)
    {
        wndClassEx.cbSize = sizeof(WNDCLASSEX);
        wndClassEx.style = CS_HREDRAW | CS_VREDRAW;
        wndClassEx.cbClsExtra = 0;
        wndClassEx.cbWndExtra = 0;
        wndClassEx.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wndClassEx.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wndClassEx.lpszClassName = s_windowClassName;

        IFCW32FAILFAST(_RegisterClass(&wndClassEx));
    }
}

void DesktopWindowImpl::CreateDesktopWindow()
{
    _CreateWindow(
        0,                                 // Extended Style
        s_windowClassName,                 // name of window class
        s_defaultWindowTitle,              // title-bar string
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,  // top-level window
        CW_USEDEFAULT,                     // default horizontal position
        SW_HIDE,                           // If the y parameter is some other value,
                                           // then the window manager calls ShowWindow with that value as the nCmdShow parameter
        CW_USEDEFAULT,                     // default width
        CW_USEDEFAULT,                     // default height
        (HWND)NULL,                        // no owner window
        (HMENU)NULL);                      // use class menu
}

_Check_return_ HRESULT DesktopWindowImpl::RaiseWindowSizeChangedEvent()
{
    if (m_bIsClosed) return S_OK;

    // Create and populate the window size changed event args
    ctl::ComPtr<WindowSizeChangedEventArgs> windowSizeChangedEventArgs;
    IFC_RETURN(ctl::make(&windowSizeChangedEventArgs));

    wf::Rect bounds = {};
    IFC_RETURN(get_BoundsImpl(&bounds));

    wf::Size size = {};
    size.Width = bounds.Width;
    size.Height = bounds.Height;

    // Only raise a SizeChanged event if we find the window size to be different from the last time we raised the
    // event. This handles the case of minimizing and restoring the window, where we also get WM_SIZE messages.
    // Since we report the cached size for a minimized window in get_BoundsImpl, we won't see a different size and
    // we won't raise SizeChanged when minimizing. We'll also ignore the WM_SIZE when restoring because the size
    // matches the previous size.
    if (m_previousWindowSizeChangedSize.Width != size.Width
        || m_previousWindowSizeChangedSize.Height != size.Height)
    {
        IFC_RETURN(windowSizeChangedEventArgs->put_Handled(FALSE));
        IFC_RETURN(windowSizeChangedEventArgs->put_Size(size));

        // Raise the window size changed event
        IFC_RETURN(m_sizeChangedEventSource.Raise(m_dxamlWindowInstance, windowSizeChangedEventArgs.Get()));

        m_previousWindowSizeChangedSize = size;
    }

    return S_OK;
}

// ResizeWindowToDesktopWindowXamlSourceWindowDimensions is only called from Desktop Window's OnSizeChanged
void DesktopWindowImpl::ResizeWindowToDesktopWindowXamlSourceWindowDimensions(WPARAM wParam, LPARAM lParam)
{
    // A reentrant message during teardown finds m_desktopWindow already null.
    if (m_bIsClosed) return;

    if (m_windowChrome)
    {
        m_windowChrome->ResizeContainer(wParam, lParam);
    }
}

// ResizeWindowToDesktopWindowXamlSourceWindowDimensions is only called from Desktop Window's OnMoved
void DesktopWindowImpl::RepositionWindowToDesktopWindowXamlSourceWindowDimensions(WPARAM wParam, LPARAM lParam)
{
    // A reentrant message during teardown finds m_desktopWindow already null.
    if (m_bIsClosed) return;

    if (m_windowChrome)
    {
        m_windowChrome->RefreshContainerSizeAndPosition();
    }
}


_Check_return_ HRESULT DesktopWindowImpl::get_WindowHandle(_Out_ HWND* pValue)
{
    *pValue = m_hwnd.get();

    return S_OK;
}

void DesktopWindowImpl::Shutdown(bool destroyHwnd)
{
    if (AreNewWindowingApisEnabled())
    {
        RefreshWindowPlacementEligibility();
    }

    // Disarm any deferred restored-size re-evaluation that may still be queued on the dispatcher: once
    // the window is torn down the callback must not touch this (soon to be destroyed) object. Feature
    // code, so contained by AreNewWindowingApisEnabled; the sentinel is also only allocated once a
    // callback has been scheduled, so it may still be null even when enabled.
    if (AreNewWindowingApisEnabled() && m_isWindowAlive)
    {
        *m_isWindowAlive = false;
    }

    if (m_desktopWindowXamlSource)
    {
        // Unregister from TakeFocusRequested event on DWXS
        IFCFAILFAST(m_desktopWindowXamlSource->remove_TakeFocusRequested(m_takeFocusRequestedEventToken));
        m_takeFocusRequestedEventToken.value = 0;

        m_islandInputSite = nullptr;
        m_positioningBridgeWindowHandle = NULL;
        IFCFAILFAST(m_desktopWindowXamlSource->put_Content(nullptr));
        // Explicitly close the private DesktopWindowXamlSource instance
        VERIFYHR(m_desktopWindowXamlSource->Close());
        m_desktopWindowXamlSource.Reset();
    }

    // Unsubscribe from AppWindow.Changed (shared by the Width/Height and Min/Max size features). We hold
    // the AppWindow strongly for exactly this, so we don't have to re-resolve it after the HWND is gone.
    if (m_appWindowChangedToken.value != 0 && m_appWindowForChangedEvent)
    {
        VERIFYHR(m_appWindowForChangedEvent->remove_Changed(m_appWindowChangedToken));
    }
    m_appWindowChangedToken.value = 0;

    if (m_windowChrome)
    {
        m_windowChrome->SetDesktopWindow(nullptr);
        m_windowChrome.Reset();
    }

    // Unregister the HWND-to-Window mapping from DXamlCore.
    auto iter = m_dxamlCoreNoRef->m_handleToDesktopWindowMap.find(m_hwnd.get());
    if (iter != m_dxamlCoreNoRef->m_handleToDesktopWindowMap.end())
    {
        m_dxamlCoreNoRef->m_handleToDesktopWindowMap.erase(iter);
    }
    else if (destroyHwnd)
    {
        // This is a fatal error.  The mapping must exist on DXamlCore for the
        // win32 Window associated with this Microsoft::UI::Xaml::Window instance.
        XAML_FAIL_FAST();
    }

    // AppWindow clears its presenter before forwarding WM_DESTROY to us.
    if (AreNewWindowingApisEnabled() &&
        m_placementState == PlacementState::ReadyToSave)
    {
        m_placementState = PlacementState::SavingOnDestroy;
    }

    if (destroyHwnd)
    {
        if (m_hwnd != nullptr)
        {
            // in case base class destructor doesn't get called
            ::DestroyWindow(m_hwnd.get());
            m_hwnd.release();
        }
    }
    else if (m_hwnd != nullptr)
    {
        // Called from unexpected WM_DESTROY: detach GWLP_USERDATA before unpegging and release
        // wil::unique_hwnd without calling DestroyWindow re-entrantly.
        ::SetWindowLongPtrW(m_hwnd.get(), GWLP_USERDATA, 0);
        m_hwnd.release();
    }
    m_appWindowForChangedEvent.Reset();

    // UnPeg the window, only if it's pegged before.
    m_dxamlWindowInstance->UnPeg();
}


// ----------------------------------------------------------------------
//                          instance methods
// ----------------------------------------------------------------------

_Check_return_ HRESULT DesktopWindowImpl::EnsureInitializedForIslands()
{
    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::GetLayoutBounds(_Out_  wf::Rect* pLayoutBounds)
{
    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::GetLayoutBounds(_Out_  XRECTF* pLayoutBounds)
{
    return E_NOTIMPL;
}

//-----------------------------------------------------------------------------
//
// HasBounds() checks whether it's currently valid to call get_Bounds().
//
// A XAML Window object can represent several OS-level window constructs
// (i.e. CoreWindow, HWND). It can also represent a state in which there is no
// backing window at all - e.g. when we've just started up and don't have
// a window yet, or when we're shutting down and have de-associated from a
// window.
//
// For these reasons, it's not always possible to obtain the size (bounds)
// of a Window object. If you want to handle these cases, you can call HasBounds()
// to check whether it's safe to call get_Bounds().
//
//-----------------------------------------------------------------------------
bool DesktopWindowImpl::HasBounds()
{
    return false;
}

_Check_return_ HRESULT DesktopWindowImpl::SetCoreWindow(_In_ wuc::ICoreWindow* pCoreWindow)
{
    return E_NOTIMPL;
}

// Gets the client area rect of the window in window coordinates.  This method uses
// ApplicationView.VisibleBounds to account for OS chrome occlusion and RootScrollViewer
// height to detect an open SIP when ignoreIHM is False.
_Check_return_ HRESULT DesktopWindowImpl::GetVisibleBounds(_In_ bool ignoreIHM, _In_ bool inDesktopCoordinates, _Out_ wf::Rect* pValue)
{
    return E_NOTIMPL;
}

_Check_return_ HRESULT DesktopWindowImpl::GetRootScrollViewer(_Outptr_result_maybenull_ IScrollViewer** rootScrollViewer)
{
    ctl::ComPtr<DirectUI::XamlIslandRoot> xamlIslandRoot;
    ctl::ComPtr<xaml_hosting::IXamlIslandRoot> IXamlIslandRoot = m_desktopWindowXamlSource->GetXamlIslandRootNoRef();
    IFC_RETURN(IXamlIslandRoot.As(&xamlIslandRoot));
    *rootScrollViewer = xamlIslandRoot->GetRootScrollViewer();
    AddRefInterface(*rootScrollViewer);
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::OnWindowSizeChanged()
{
    return E_NOTIMPL;
}

DXamlCore* DesktopWindowImpl::GetDXamlCore()
{
    return m_dxamlCoreNoRef;
}

void DesktopWindowImpl::SetDXamlCore(_In_opt_ DXamlCore* pDXamlCore)
{
}

WindowType::Enum DesktopWindowImpl::GetWindowType()
{
     return WindowType::None;
}

ctl::ComPtr<xaml::IAtlasRequestCallback> DesktopWindowImpl::GetAtlasRequestCallback()
{
    return m_atlasRequestCallback;
}

// -------------------------------------------------------
//              DXamlTestHooks
// -------------------------------------------------------
static wf::Rect emptyRect;

UINT32 DesktopWindowImpl::GetWidthOverride()
{
    return 0;
}

void DesktopWindowImpl::SetWidthOverride(UINT32 width)
{
}

UINT32 DesktopWindowImpl::GetHeightOverride()
{
    return 0;
}

void DesktopWindowImpl::SetHeightOverride(UINT32 height)
{
}

wf::Rect DesktopWindowImpl::GetLayoutBoundsOverrides()
{
    return wf::Rect();
}

void DesktopWindowImpl::SetLayoutBoundsOverrides(const wf::Rect& rect)
{
}

wf::Rect& DesktopWindowImpl::GetVisibleBoundsOverrides()
{
    return emptyRect;
}

void DesktopWindowImpl::SetVisibleBoundsOverrides(const wf::Rect& rect)
{
}

void DesktopWindowImpl::SetHasSizeOverrides(bool hasSizeOverrides)
{
}

void DesktopWindowImpl::SetShrinkApplicationViewVisibleBounds(bool enabled)
{
}

bool DesktopWindowImpl::ShouldShrinkApplicationViewVisibleBounds() const
{
    return false;
}

_Check_return_ HRESULT DesktopWindowImpl::CheckIsWindowClosed()
{
    if (m_bIsClosed)
    {
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_INVALID_OPERATION, ERROR_WINDOW_DESKTOP_ALREADY_CLOSED));

        return E_INVALID_OPERATION;
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_ExtendsContentIntoTitleBarImpl(_Out_ BOOLEAN* pValue)
{
    IFC_RETURN(CheckIsWindowClosed());
    *pValue = m_windowChrome->IsChromeActive();
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_ExtendsContentIntoTitleBarImpl(_In_ BOOLEAN value)
{
    IFC_RETURN(CheckIsWindowClosed());

    // Keep the Window alive if a resize handler closes it and releases the app's last reference.
    ctl::ComPtr<xaml::IWindow> spWindow;
    if (AreNewWindowingApisEnabled())
    {
        IFC_RETURN(ResolveWindowWeakReference(&spWindow));
    }

    // Toggling the title-bar chrome changes what counts as client area (ExtendsContentIntoTitleBar
    // folds the ~caption-height top region into the client area via WM_NCCALCSIZE). If the app has
    // set Window.Height, we keep the current client height stable across the toggle unless a size constraint
    // changes it during the refresh. To preserve the client height, the window
    // grows/shrinks by the caption instead - so that setting Height and toggling
    // ExtendsContentIntoTitleBar are order-independent. If the app never set
    // Height (even if it set Width), we leave the outer window size unchanged unless a size constraint forces a resize.
    //
    // We only do this on the live, restored window (IsInOverlappedRestoredState). Before first
    // activation, a pending size is applied on activation with the final chrome state. But in any
    // other state - maximized, minimized, or a non-default presenter (FullScreen/CompactOverlay) - a
    // bare ECITB toggle does NOT preserve the client size: nothing re-applies it, so on return to the
    // restored state the client area is off by about the folded caption height. Known limitation (see
    // the Width/Height note in Microsoft.UI.Xaml.cs). In a non-default presenter an app can work
    // around it by setting Width/Height there - that stashes a pending value which is re-applied with
    // the current chrome on return to Overlapped.
    const bool preserveClientHeight =
        AreNewWindowingApisEnabled() &&
        HasExplicitClientHeight() &&
        !m_bInitialWindowActivation &&
        IsInOverlappedRestoredState();

    wf::Rect boundsBeforeTitleBarChange{};
    if (preserveClientHeight)
    {
        IFC_RETURN(get_BoundsImpl(&boundsBeforeTitleBarChange));
    }

    IFC_RETURN(m_windowChrome->SetIsChromeActive(!!value));

    // Measure after the title-bar change so the comparison below detects height changes caused by
    // the size-constraint refresh or its handlers, not the caption entering or leaving the client area.
    wf::Rect boundsBeforeConstraints{};
    if (preserveClientHeight && !m_bIsClosed)
    {
        IFC_RETURN(get_BoundsImpl(&boundsBeforeConstraints));
    }

    // Save the changed frame size and update the constraints before restoring the client height.
    // For example, if Height equals MaxHeight, disabling the extended title bar must increase the outer
    // height to make room for the caption. The old maximum would block that increase.
    if (AreNewWindowingApisEnabled())
    {
        TrackLastRestoredClientSize();
        if (m_minWidth || m_minHeight || m_maxWidth || m_maxHeight)
        {
            IFC_RETURN(ApplySizeConstraintsToPresenterIfOverlapped());
        }
    }

    // If the height has changed, assume the app intended it and do not override it.
    // TODO (#12512): Coordinate nested title-bar and presenter changes with AppWindow in the reentrancy follow-up.
    if (preserveClientHeight && !m_bIsClosed && IsInOverlappedRestoredState())
    {
        wf::Rect boundsAfterConstraints{};
        IFC_RETURN(get_BoundsImpl(&boundsAfterConstraints));
        if (boundsAfterConstraints.Height == boundsBeforeConstraints.Height)
        {
            IFC_RETURN(ApplyRestoredClientSizeInDips(std::nullopt, boundsBeforeTitleBarChange.Height));
        }
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::SetTitleBarImpl(_In_ xaml::IUIElement* pTitleBar)
{
    IFC_RETURN(CheckIsWindowClosed());
    IFC_RETURN(m_windowChrome->SetTitleBar(pTitleBar));
    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::get_SystemBackdrop(_Outptr_result_maybenull_ ABI::Windows::UI::Composition::ICompositionBrush** systemBackdropBrush)
{
    *systemBackdropBrush = nullptr;

    if (m_desktopWindowXamlSource)
    {
        IFC_RETURN(m_desktopWindowXamlSource->get_SystemBackdrop(systemBackdropBrush));
    }

    return S_OK;
}

IFACEMETHODIMP DesktopWindowImpl::put_SystemBackdrop(_In_opt_ ABI::Windows::UI::Composition::ICompositionBrush* systemBackdropBrush)
{
    IFC_RETURN(m_desktopWindowXamlSource->put_SystemBackdrop(systemBackdropBrush));
    IFC_RETURN(SetXamlIslandRootBackground(systemBackdropBrush, nullptr));
    return S_OK;
}

void DesktopWindowImpl::MakeWindowRTL()
{
    WindowHelpers::EnableRTL(m_hwnd.get());
}

// Appwindow can be null if called from "non" top-level HWND case. One such valid case is being called from Xaml Island.
_Check_return_ HRESULT DesktopWindowImpl::get_AppWindowImpl(_Outptr_result_maybenull_ ixp::IAppWindow** ppValue)
{
    mu::WindowId windowId;
    IFC_RETURN(Windowing_GetWindowIdFromWindow(m_hwnd.get(), &windowId));

    if (!m_appWindowStatics)
    {
        IFC_RETURN(ctl::GetActivationFactory(
            wrl_wrappers::HStringReference(RuntimeClass_Microsoft_UI_Windowing_AppWindow).Get(),
            &m_appWindowStatics));
    }

    ctl::ComPtr<ixp::IAppWindow> appWindow;
    IFC_RETURN(m_appWindowStatics->GetFromWindowId(windowId, &appWindow));
    *ppValue = appWindow.Detach(); // ref pointer to app window object, single copy used every time

    return S_OK;
}

// ----------------------------------------------------------------------
//   Client-area size constraints: MinWidth/MinHeight/MaxWidth/MaxHeight
//
//   These are stored in DIPs and constrain the *client-area* size. They're applied
//   to the live window through the AppWindow OverlappedPresenter's
//   PreferredMinimum/MaximumWidth/Height, which operate on the *outer* window rect in
//   physical pixels. So we convert: client DIPs -> client physical px -> outer window
//   physical px (by adding the restored-state non-client chrome).
// ----------------------------------------------------------------------

_Check_return_ HRESULT DesktopWindowImpl::ValidateMinConstraint(double value)
{
    ASSERT(AreNewWindowingApisEnabled());

    // Min: finite and >= 0. Reject NaN, negative, +/-Infinity.
    if (DoubleUtil::IsNaN(value) || DoubleUtil::IsInfinity(value) || value < 0.0)
    {
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_INVALIDARG, ERROR_WINDOW_MIN_SIZE_INVALID));
    }
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::ValidateMaxConstraint(double value)
{
    ASSERT(AreNewWindowingApisEnabled());

    // Max: >= 0, or +Infinity (meaning "no maximum"). Reject NaN and anything negative - note that a
    // negative check also rejects -Infinity, while +Infinity passes straight through.
    if (DoubleUtil::IsNaN(value) || value < 0.0)
    {
        IFC_RETURN(ErrorHelper::OriginateErrorUsingResourceID(E_INVALIDARG, ERROR_WINDOW_MAX_SIZE_INVALID));
    }
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::TryGetOverlappedPresenter(_Outptr_result_maybenull_ ixp::IOverlappedPresenter3** ppPresenter)
{
    ASSERT(AreNewWindowingApisEnabled());

    *ppPresenter = nullptr;

    ctl::ComPtr<ixp::IAppWindow> appWindow;
    IFC_RETURN(get_AppWindowImpl(&appWindow));
    if (!appWindow)
    {
        return S_OK;
    }

    ctl::ComPtr<ixp::IAppWindowPresenter> presenter;
    IFC_RETURN(appWindow->get_Presenter(&presenter));
    if (!presenter)
    {
        return S_OK;
    }

    // Constraints only exist on the OverlappedPresenter. If the window is using a different
    // presenter (FullScreen, CompactOverlay, ...), the QI fails and we leave the values stored;
    // they'll be applied the next time we're asked while an OverlappedPresenter is active.
    ctl::ComPtr<ixp::IOverlappedPresenter3> overlapped;
    if (SUCCEEDED(presenter.As(&overlapped)))
    {
        *ppPresenter = overlapped.Detach();
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::ApplySizeConstraintsToPresenterIfOverlapped(SizeConstraint constraint)
{
    ASSERT(AreNewWindowingApisEnabled());

    if (m_bIsClosed)
    {
        return S_OK;
    }

    // Setting these presenter properties can raise events to the app synchronously. Keep the Window alive until this update returns.
    ctl::ComPtr<xaml::IWindow> spWindow;
    IFC_RETURN(ResolveWindowWeakReference(&spWindow));

    if (constraint == SizeConstraint::All)
    {
        // Clear the size constraints WinUI manages first so we don't put the window size into a strange state because
        // of the order in which we change them.
        IFC_RETURN(ClearOwnedConstraintsOnPresenterIfOverlapped());
        if (m_bIsClosed)
        {
            return S_OK;
        }
    }

    ctl::ComPtr<ixp::IOverlappedPresenter3> presenter;
    IFC_RETURN(TryGetOverlappedPresenter(&presenter));
    if (!presenter)
    {
        // No overlapped presenter right now; values remain stored.
        return S_OK;
    }

    const double scale = static_cast<double>(GetWindowScale());

    // We convert to physical pixels using the window's current DPI and push fixed pixel values to the
    // presenter. Those don't re-scale on their own, so we also re-apply from WM_DPICHANGED (see OnDpiChanged)
    // to keep them matching the requested DIPs after the window moves to a different-DPI monitor.

    // Non-client chrome (outer window minus client) in physical pixels for the *restored* window.
    // Use restored chrome to convert size constraints even when the window is minimized or maximized:
    //   * If restored right now: measure the live window directly (GetWindowRect - GetClientRect). It's exact
    //     at the current DPI - no rescale rounding, no cache staleness - and reflects WM_NCCALCSIZE /
    //     ExtendsContentIntoTitleBar because GetClientRect already accounts for them.
    //   * If maximized / minimized: the live rects aren't the restored frame, so fall back to cached
    //     restored-state chrome (ExtendsContentIntoTitleBar-aware), or synthesize it.
    SIZE chromePx{};
    if (IsInOverlappedRestoredState())
    {
        IFC_RETURN(MeasureLiveChromeInPixels(&chromePx));
    }
    else
    {
        IFC_RETURN(GetSavedRestoreChromeSizeInPixels(&chromePx));
    }
    const int chromeWidth = chromePx.cx;
    const int chromeHeight = chromePx.cy;

    // Turn a stored DIP constraint into the nullable Int32 the presenter wants: client DIPs -> client
    // physical px -> outer-window physical px (adding the restored-state non-client chrome). Setting null
    // clears the constraint on the presenter.
    auto transformToPixelsAndBox = [scale](double dips, int chrome, _Out_ ctl::ComPtr<wf::IReference<int>>& ref) -> HRESULT
    {
        ref = nullptr;

        // Work in double, then clamp to the presenter's Int32 range. The reapply paths (DPI change,
        // presenter/chrome changes) can't safely fail here, so a value too large to represent clamps to
        // INT_MAX rather than erroring - still an effectively unbounded size, just one the presenter can hold.
        double outerPx = dips * scale + static_cast<double>(chrome);
        const double maxPx = static_cast<double>(std::numeric_limits<int>::max());
        if (outerPx < 0.0)
        {
            outerPx = 0.0;
        }
        else if (outerPx > maxPx)
        {
            outerPx = maxPx;
        }

        ctl::ComPtr<IInspectable> boxed;
        IFC_RETURN(DirectUI::PropertyValue::CreateFromInt32(static_cast<int>(std::lround(outerPx)), &boxed));
        IFC_RETURN(boxed.As(&ref));
        return S_OK;
    };

    // TODO (#12512): Coordinate nested constraint assignments and presenter/title-bar changes with AppWindow.
    // This update uses one presenter and frame measurement; a handler can make either out of date.
    // Constraint-driven resizes also need to save the restored size before a handler switches presenters.
    const double infinity = std::numeric_limits<double>::infinity();

    if ((constraint == SizeConstraint::All || constraint == SizeConstraint::MinWidth) && m_minWidth.has_value() && !m_bIsClosed)
    {
        ctl::ComPtr<wf::IReference<int>> ref;
        if (*m_minWidth > 0.0)
        {
            IFC_RETURN(transformToPixelsAndBox(*m_minWidth, chromeWidth, ref));
        }
        IFC_RETURN(presenter->put_PreferredMinimumWidth(ref.Get()));
        if (!ref && m_minWidth == 0.0)
        {
            m_minWidth.reset(); // Stop managing this constraint from now on.
        }
    }
    if ((constraint == SizeConstraint::All || constraint == SizeConstraint::MinHeight) && m_minHeight.has_value() && !m_bIsClosed)
    {
        ctl::ComPtr<wf::IReference<int>> ref;
        if (*m_minHeight > 0.0)
        {
            IFC_RETURN(transformToPixelsAndBox(*m_minHeight, chromeHeight, ref));
        }
        IFC_RETURN(presenter->put_PreferredMinimumHeight(ref.Get()));
        if (!ref && m_minHeight == 0.0)
        {
            m_minHeight.reset(); // Stop managing this constraint from now on.
        }
    }
    if ((constraint == SizeConstraint::All || constraint == SizeConstraint::MaxWidth) && m_maxWidth.has_value() && !m_bIsClosed)
    {
        ctl::ComPtr<wf::IReference<int>> ref;
        if (!DoubleUtil::IsInfinity(*m_maxWidth))
        {
            IFC_RETURN(transformToPixelsAndBox(*m_maxWidth, chromeWidth, ref));
        }
        IFC_RETURN(presenter->put_PreferredMaximumWidth(ref.Get()));
        if (!ref && m_maxWidth == infinity)
        {
            m_maxWidth.reset(); // Stop managing this constraint from now on.
        }
    }
    if ((constraint == SizeConstraint::All || constraint == SizeConstraint::MaxHeight) && m_maxHeight.has_value() && !m_bIsClosed)
    {
        ctl::ComPtr<wf::IReference<int>> ref;
        if (!DoubleUtil::IsInfinity(*m_maxHeight))
        {
            IFC_RETURN(transformToPixelsAndBox(*m_maxHeight, chromeHeight, ref));
        }
        IFC_RETURN(presenter->put_PreferredMaximumHeight(ref.Get()));
        if (!ref && m_maxHeight == infinity)
        {
            m_maxHeight.reset(); // Stop managing this constraint from now on.
        }
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::ClearOwnedConstraintsOnPresenterIfOverlapped()
{
    ASSERT(AreNewWindowingApisEnabled());

    if (m_bIsClosed)
    {
        return S_OK;
    }

    ctl::ComPtr<ixp::IOverlappedPresenter3> presenter;
    IFC_RETURN(TryGetOverlappedPresenter(&presenter));
    if (!presenter)
    {
        // No overlapped presenter right now; nothing on it to clear.
        return S_OK;
    }

    // Push a null reference (no constraint) for each dimension we own. Used on WM_DPICHANGED just before
    // resizing the window, so the old-DPI pixel values don't clamp the resize. We only clear what we own,
    // to avoid disturbing a constraint the app set directly on the presenter for a dimension it didn't
    // route through Window.
    //
    // Stop updating presenter properties if the window closes during a native call.
    if (m_minWidth.has_value() && !m_bIsClosed)
    {
        IFC_RETURN(presenter->put_PreferredMinimumWidth(nullptr));
    }
    if (m_minHeight.has_value() && !m_bIsClosed)
    {
        IFC_RETURN(presenter->put_PreferredMinimumHeight(nullptr));
    }
    if (m_maxWidth.has_value() && !m_bIsClosed)
    {
        IFC_RETURN(presenter->put_PreferredMaximumWidth(nullptr));
    }
    if (m_maxHeight.has_value() && !m_bIsClosed)
    {
        IFC_RETURN(presenter->put_PreferredMaximumHeight(nullptr));
    }

    return S_OK;
}

// Window.MinWidth, MinHeight, MaxWidth, and MaxHeight getters and setters. All four follow the same rules:
//  - Validate each assignment, then do nothing if the value has not changed.
//  - Save a new value before setting its presenter limit. If the update fails, return the error but
//    keep the saved value. A later DPI, title-bar, or presenter change retries the update.
//  - If the Window has been closed, save valid assignments for getters to return, but do not update the presenter.

_Check_return_ HRESULT DesktopWindowImpl::get_MinWidthImpl(_Out_ DOUBLE* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());
    *pValue = m_minWidth.value_or(0.0);
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_MinWidthImpl(_In_ DOUBLE value)
{
    ASSERT(AreNewWindowingApisEnabled());
    IFC_RETURN(ValidateMinConstraint(value));
    if (value == m_minWidth.value_or(0.0))
    {
        return S_OK;
    }

    m_minWidth = value;
    if (!m_bIsClosed)
    {
        IFC_RETURN(ApplySizeConstraintsToPresenterIfOverlapped(SizeConstraint::MinWidth));
    }
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_MinHeightImpl(_Out_ DOUBLE* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());
    *pValue = m_minHeight.value_or(0.0);
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_MinHeightImpl(_In_ DOUBLE value)
{
    ASSERT(AreNewWindowingApisEnabled());
    IFC_RETURN(ValidateMinConstraint(value));
    if (value == m_minHeight.value_or(0.0))
    {
        return S_OK;
    }

    m_minHeight = value;
    if (!m_bIsClosed)
    {
        IFC_RETURN(ApplySizeConstraintsToPresenterIfOverlapped(SizeConstraint::MinHeight));
    }
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_MaxWidthImpl(_Out_ DOUBLE* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());
    *pValue = m_maxWidth.value_or(std::numeric_limits<double>::infinity());
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_MaxWidthImpl(_In_ DOUBLE value)
{
    ASSERT(AreNewWindowingApisEnabled());
    IFC_RETURN(ValidateMaxConstraint(value));
    if (value == m_maxWidth.value_or(std::numeric_limits<double>::infinity()))
    {
        return S_OK;
    }

    m_maxWidth = value;
    if (!m_bIsClosed)
    {
        IFC_RETURN(ApplySizeConstraintsToPresenterIfOverlapped(SizeConstraint::MaxWidth));
    }
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_MaxHeightImpl(_Out_ DOUBLE* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());
    *pValue = m_maxHeight.value_or(std::numeric_limits<double>::infinity());
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_MaxHeightImpl(_In_ DOUBLE value)
{
    ASSERT(AreNewWindowingApisEnabled());
    IFC_RETURN(ValidateMaxConstraint(value));
    if (value == m_maxHeight.value_or(std::numeric_limits<double>::infinity()))
    {
        return S_OK;
    }

    m_maxHeight = value;
    if (!m_bIsClosed)
    {
        IFC_RETURN(ApplySizeConstraintsToPresenterIfOverlapped(SizeConstraint::MaxHeight));
    }
    return S_OK;
}

static _Check_return_ HRESULT BoxOptionalBool(
    const std::optional<bool>& value,
    _Outptr_result_maybenull_ wf::IReference<bool>** ppValue)
{
    IFCPTR_RETURN(ppValue);
    *ppValue = nullptr;

    if (!value.has_value())
    {
        return S_OK;
    }

    ctl::ComPtr<IInspectable> spBoxed;
    ctl::ComPtr<wf::IReference<bool>> spReference;
    IFC_RETURN(DirectUI::PropertyValue::CreateFromBoolean(value.value(), &spBoxed));
    IFC_RETURN(spBoxed.As(&spReference));
    *ppValue = spReference.Detach();
    return S_OK;
}

static HWND GetTopLevelNonDesktopWindow(HWND hwnd)
{
    HWND desktopHwnd = ::GetDesktopWindow();
    while (hwnd != nullptr && hwnd != desktopHwnd)
    {
        const LONG_PTR style = ::GetWindowLongPtrW(hwnd, GWL_STYLE);
        if ((style & WS_CHILD) != 0)
        {
            hwnd = ::GetParent(hwnd);
        }
        else
        {
            break;
        }
    }

    if (hwnd == desktopHwnd || !::IsWindow(hwnd))
    {
        return nullptr;
    }

    return hwnd;
}

_Check_return_ HRESULT DesktopWindowImpl::get_OwnerImpl(_Outptr_result_maybenull_ xaml::IWindow** ppValue)
{
    ASSERT(AreNewWindowingApisEnabled());
    IFCPTR_RETURN(ppValue);
    *ppValue = nullptr;

    if (m_weakOwnerWindow)
    {
        ctl::ComPtr<xaml::IWindow> spOwner;
        IFC_RETURN(m_weakOwnerWindow.As(&spOwner));
        *ppValue = spOwner.Detach();
    }

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_OwnerImpl(_In_opt_ xaml::IWindow* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());
    IFC_RETURN(CheckIsWindowClosed());

    if (m_isShowingAsDialog)
    {
        return E_INVALID_OPERATION;
    }

    if (pValue == nullptr)
    {
        ::SetLastError(0);
        const LONG_PTR prevOwner = ::SetWindowLongPtrW(m_hwnd.get(), GWLP_HWNDPARENT, 0);
        const DWORD lastError = ::GetLastError();
        if (prevOwner == 0 && lastError != 0)
        {
            return HRESULT_FROM_WIN32(lastError);
        }
        m_weakOwnerWindow.Reset();
        return S_OK;
    }

    ctl::ComPtr<IWindowNative> spOwnerNative;
    if (FAILED(pValue->QueryInterface(IID_PPV_ARGS(&spOwnerNative))) || !spOwnerNative)
    {
        return E_INVALIDARG;
    }

    HWND ownerHwnd = nullptr;
    IFC_RETURN(spOwnerNative->get_WindowHandle(&ownerHwnd));
    if (ownerHwnd == nullptr || !::IsWindow(ownerHwnd))
    {
        return E_INVALID_OPERATION;
    }

    if (ownerHwnd == m_hwnd.get())
    {
        return E_INVALIDARG;
    }

    if (::GetWindowThreadProcessId(ownerHwnd, nullptr) != ::GetCurrentThreadId())
    {
        return E_INVALIDARG;
    }

    // Detect circular ownership chains (e.g. A -> B -> A) across both Win32 GW_OWNER
    // and tracked WinUI Window.Owner references.
    HWND currentHwnd = ownerHwnd;
    constexpr size_t c_maxOwnerChainDepth = 256;
    for (size_t depth = 0; currentHwnd != nullptr && depth < c_maxOwnerChainDepth; ++depth)
    {
        HWND nextOwnerHwnd = ::GetWindow(currentHwnd, GW_OWNER);
        if (nextOwnerHwnd == nullptr && m_dxamlCoreNoRef != nullptr)
        {
            if (Window* currentWindow = GetMUXWindowFromHwnd(m_dxamlCoreNoRef, currentHwnd))
            {
                ctl::ComPtr<xaml::IWindow> spNextOwner;
                if (SUCCEEDED(currentWindow->get_OwnerImpl(&spNextOwner)) && spNextOwner)
                {
                    ctl::ComPtr<IWindowNative> spNextNative;
                    if (SUCCEEDED(spNextOwner.As(&spNextNative)) && spNextNative)
                    {
                        VERIFYHR(spNextNative->get_WindowHandle(&nextOwnerHwnd));
                    }
                }
            }
        }

        if (nextOwnerHwnd == m_hwnd.get())
        {
            return E_INVALIDARG;
        }

        currentHwnd = nextOwnerHwnd;
    }

    ctl::WeakRefPtr weakOwner;
    IFC_RETURN(ctl::AsWeak(pValue, &weakOwner));

    ::SetLastError(0);
    const LONG_PTR prevOwner = ::SetWindowLongPtrW(m_hwnd.get(), GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(ownerHwnd));
    const DWORD lastError = ::GetLastError();
    if (prevOwner == 0 && lastError != 0)
    {
        return HRESULT_FROM_WIN32(lastError);
    }

    m_weakOwnerWindow = std::move(weakOwner);
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_DialogResultImpl(_Outptr_result_maybenull_ wf::IReference<bool>** ppValue)
{
    ASSERT(AreNewWindowingApisEnabled());
    // Intentionally does not call CheckIsWindowClosed(): callers inspect DialogResult after ShowDialogAsync() completes.
    IFC_RETURN(BoxOptionalBool(m_dialogResult, ppValue));
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_DialogResultImpl(_In_opt_ wf::IReference<bool>* pValue)
{
    ASSERT(AreNewWindowingApisEnabled());

    if (!m_isShowingAsDialog)
    {
        return E_INVALID_OPERATION;
    }

    std::optional<bool> newResult;
    if (pValue != nullptr)
    {
        boolean rawValue = FALSE;
        IFC_RETURN(pValue->get_Value(&rawValue));
        newResult = (rawValue != FALSE);
    }

    if (m_dialogResult != newResult)
    {
        m_dialogResult = newResult;
        if (!m_bIsClosing && !m_bIsClosed)
        {
            IFC_RETURN(CloseImpl());
        }
    }

    return S_OK;
}

IFACEMETHODIMP WindowShowDialogAsyncOperation::Cancel()
{
    HRESULT hr = __super::Cancel();

    ctl::ComPtr<xaml::IWindow> spWindow;
    ctl::ComPtr<msy::IDispatcherQueue> spDispatcherQueue;
    {
        auto guard = m_stateLock.lock_shared();
        spWindow = m_spWindow;
        spDispatcherQueue = m_spDispatcherQueue;
    }

    if (!spWindow)
    {
        return hr;
    }

    auto executeCancelOnUIThread = [](const ctl::ComPtr<xaml::IWindow>& window, const wrl::ComPtr<WindowShowDialogAsyncOperation>& asyncOp)
    {
        if (auto* pDirectWindow = static_cast<Window*>(window.Get()))
        {
            if (auto* pDesktopImpl = static_cast<DesktopWindowImpl*>(pDirectWindow->GetWindowImpl()))
            {
                pDesktopImpl->HandleShowDialogCancelled(asyncOp.Get());
            }
        }
    };

    boolean hasThreadAccess = FALSE;
    if (spDispatcherQueue)
    {
        ctl::ComPtr<msy::IDispatcherQueue2> spQueue2;
        if (SUCCEEDED(spDispatcherQueue.As(&spQueue2)) && spQueue2)
        {
            VERIFYHR(spQueue2->get_HasThreadAccess(&hasThreadAccess));
        }
    }

    wrl::ComPtr<WindowShowDialogAsyncOperation> spSelf(this);
    if (hasThreadAccess || !spDispatcherQueue)
    {
        executeCancelOnUIThread(spWindow, spSelf);
    }
    else
    {
        // Marshal cancel handling onto the UI thread so Window.Close() / CleanupModalState()
        // never fail CheckThread() or leave the dialog stuck modal.
        auto callback = WRLHelper::MakeAgileCallback<msy::IDispatcherQueueHandler>(
            [spWindow, spSelf, executeCancelOnUIThread]() -> HRESULT
            {
                executeCancelOnUIThread(spWindow, spSelf);
                return S_OK;
            });
        boolean enqueued = FALSE;
        IGNOREHR(spDispatcherQueue->TryEnqueue(callback.Get(), &enqueued));
    }

    return hr;
}

void DesktopWindowImpl::HandleShowDialogCancelled(_In_ WindowShowDialogAsyncOperation* pAsyncOp)
{
    if (m_showDialogAsyncOperation.Get() != pAsyncOp)
    {
        return;
    }

    // If CloseImpl is already in progress, return early so the active CloseImpl owns
    // Shutdown() and post-Shutdown() completion (or modal cleanup if that close is vetoed).
    if (m_bIsClosing)
    {
        return;
    }

    if (!m_bIsClosed)
    {
        IGNOREHR(CloseImpl());
    }

    // If Close() was vetoed (e.g. Window.Closed set Handled = true), still end modal state
    // and fire completion for the Canceled async operation so the owner and app are never
    // left blocked by a canceled ShowDialogAsync().
    if (m_showDialogAsyncOperation.Get() == pAsyncOp)
    {
        m_dialogResult.reset();
        CleanupModalState(/*restoreActivation*/ true, /*completeAsyncOp*/ true);
    }
}

void DesktopWindowImpl::DetachFromClosingOwner(HWND closingOwnerHwnd)
{
    if (closingOwnerHwnd == nullptr)
    {
        return;
    }

    if (m_weakOwnerWindow)
    {
        ctl::ComPtr<xaml::IWindow> spOwner;
        if (SUCCEEDED(m_weakOwnerWindow.As(&spOwner)) && spOwner)
        {
            ctl::ComPtr<IWindowNative> spOwnerNative;
            HWND trackedOwnerHwnd = nullptr;
            if (SUCCEEDED(spOwner.As(&spOwnerNative)) &&
                spOwnerNative &&
                SUCCEEDED(spOwnerNative->get_WindowHandle(&trackedOwnerHwnd)) &&
                trackedOwnerHwnd == closingOwnerHwnd)
            {
                m_weakOwnerWindow.Reset();
            }
        }
    }

    if (m_transientModalOwnerHwnd == closingOwnerHwnd)
    {
        m_transientModalOwnerHwnd = nullptr;
    }

    if (m_hwnd != nullptr && ::IsWindow(m_hwnd.get()) && ::GetWindow(m_hwnd.get(), GW_OWNER) == closingOwnerHwnd)
    {
        ::SetWindowLongPtrW(m_hwnd.get(), GWLP_HWNDPARENT, 0);
    }

    // If this window was shown modally on the closing owner and vetoed its own close, end
    // modal state so the owner and remaining thread windows are unblocked while this window
    // continues running as an unowned window.
    if (m_isShowingAsDialog)
    {
        if (!m_dialogResult.has_value())
        {
            m_dialogResult = false;
        }
        CleanupModalState(/*restoreActivation*/ false, /*completeAsyncOp*/ true);
    }
}

bool DesktopWindowImpl::IsOwnedByExperimentalOwner(HWND ownerHwnd)
{
    if (ownerHwnd == nullptr)
    {
        return false;
    }

    if (m_transientModalOwnerHwnd == ownerHwnd)
    {
        return true;
    }

    if (m_weakOwnerWindow)
    {
        ctl::ComPtr<xaml::IWindow> spOwner;
        if (SUCCEEDED(m_weakOwnerWindow.As(&spOwner)) && spOwner)
        {
            ctl::ComPtr<IWindowNative> spOwnerNative;
            HWND trackedOwnerHwnd = nullptr;
            if (SUCCEEDED(spOwner.As(&spOwnerNative)) &&
                spOwnerNative &&
                SUCCEEDED(spOwnerNative->get_WindowHandle(&trackedOwnerHwnd)) &&
                trackedOwnerHwnd == ownerHwnd)
            {
                return true;
            }
        }
    }

    return false;
}

void DesktopWindowImpl::CloseOrDetachOwnedWindows()
{
    if (m_dxamlCoreNoRef == nullptr || m_hwnd == nullptr)
    {
        return;
    }

    const HWND selfHwnd = m_hwnd.get();
    constexpr size_t c_maxPasses = 64;
    for (size_t pass = 0; pass < c_maxPasses; ++pass)
    {
        std::vector<std::pair<HWND, ctl::ComPtr<xaml::IWindow>>> ownedWindows;
        for (const auto& entry : m_dxamlCoreNoRef->m_handleToDesktopWindowMap)
        {
            const HWND candidateHwnd = entry.first;
            Window* candidateWindow = entry.second;
            if (candidateHwnd == nullptr || candidateHwnd == selfHwnd || candidateWindow == nullptr)
            {
                continue;
            }

            auto* candidateImpl = static_cast<DesktopWindowImpl*>(candidateWindow->GetWindowImpl());
            if (candidateImpl == nullptr)
            {
                continue;
            }

            // Scope strictly to experimental ownership (Window.Owner / transient modal owner)
            // so interop GW_OWNER windows (such as hide-on-close windows) are unaffected.
            if (!candidateImpl->IsOwnedByExperimentalOwner(selfHwnd))
            {
                continue;
            }

            // Skip already-closing owned windows (e.g. when a dialog's Closed handler calls
            // owner.Close()).
            if (candidateImpl->IsClosing())
            {
                continue;
            }

            ownedWindows.emplace_back(candidateHwnd, candidateWindow);
        }

        if (ownedWindows.empty())
        {
            return;
        }

        for (auto& owned : ownedWindows)
        {
            const HWND ownedHwnd = owned.first;
            IGNOREHR(owned.second->Close());

            // If the owned window is still registered in DXamlCore and not mid-close, it vetoed
            // its own close. Because the owner has already committed to closing, detach the owned
            // window from this owner so DestroyWindow(ownerHwnd) does not destroy or orphan it.
            auto mapIt = m_dxamlCoreNoRef->m_handleToDesktopWindowMap.find(ownedHwnd);
            if (mapIt != m_dxamlCoreNoRef->m_handleToDesktopWindowMap.end())
            {
                Window* stillOpenWindow = mapIt->second;
                auto* stillOpenImpl = stillOpenWindow
                    ? static_cast<DesktopWindowImpl*>(stillOpenWindow->GetWindowImpl())
                    : nullptr;
                if (stillOpenImpl != nullptr && !stillOpenImpl->IsClosing())
                {
                    stillOpenImpl->DetachFromClosingOwner(selfHwnd);
                }
            }
        }
    }
}

void DesktopWindowImpl::ReleaseAllXamlPointerCaptures()
{
    if (m_dxamlCoreNoRef != nullptr && m_dxamlCoreNoRef->GetHandle() != nullptr)
    {
        if (auto* inputServices = m_dxamlCoreNoRef->GetHandle()->GetInputServices())
        {
            // Snapshot captured elements before releasing so PointerCaptureLost handlers cannot
            // invalidate mapPointerState iteration, and dispatch each release on the element's own
            // ContentRoot (never on the dummy non-island ContentRoot).
            std::vector<xref_ptr<CDependencyObject>> capturedElements;
            auto& mapPointerState = inputServices->GetMapPointerState();
            for (const auto& entry : mapPointerState)
            {
                if (const auto& pointerState = entry.second)
                {
                    if (CDependencyObject* captureDO = pointerState->GetCaptureDO())
                    {
                        if (std::find_if(capturedElements.begin(), capturedElements.end(),
                            [captureDO](const xref_ptr<CDependencyObject>& existing) { return existing.get() == captureDO; }) == capturedElements.end())
                        {
                            capturedElements.emplace_back(captureDO);
                        }
                    }
                }
            }

            for (const auto& captureDO : capturedElements)
            {
                if (CContentRoot* contentRoot = VisualTree::GetContentRootForElement(captureDO.get()))
                {
                    IGNOREHR(contentRoot->GetInputManager().GetPointerInputProcessor().ReleaseAllPointerCaptures(captureDO.get()));
                }
            }
        }
    }

    if (::GetCapture() != nullptr)
    {
        ::ReleaseCapture();
    }
}

void DesktopWindowImpl::CompletePendingShowDialogAsyncOp(
    _In_opt_ WindowShowDialogAsyncOperation* pAsyncOp,
    const std::optional<bool>& dialogResult)
{
    if (pAsyncOp != nullptr)
    {
        ctl::ComPtr<wf::IReference<bool>> spResult;
        VERIFYHR(BoxOptionalBool(dialogResult, &spResult));
        pAsyncOp->Complete(spResult.Get());
    }
}

void DesktopWindowImpl::CleanupModalState(
    bool restoreActivation,
    bool completeAsyncOp,
    _Outptr_opt_result_maybenull_ WindowShowDialogAsyncOperation** ppPendingAsyncOp)
{
    if (ppPendingAsyncOp != nullptr)
    {
        *ppPendingAsyncOp = nullptr;
    }

    const bool wasActive = (m_hwnd != nullptr && ::GetActiveWindow() == m_hwnd.get());
    m_isShowingAsDialog = false;

    HWND ownerToActivate = nullptr;
    if (m_weakOwnerWindow)
    {
        ctl::ComPtr<xaml::IWindow> spOwner;
        if (SUCCEEDED(m_weakOwnerWindow.As(&spOwner)) && spOwner)
        {
            ctl::ComPtr<IWindowNative> spOwnerNative;
            if (SUCCEEDED(spOwner.As(&spOwnerNative)) && spOwnerNative)
            {
                HWND ownerHwnd = nullptr;
                if (SUCCEEDED(spOwnerNative->get_WindowHandle(&ownerHwnd)) &&
                    ownerHwnd != nullptr &&
                    ::IsWindow(ownerHwnd))
                {
                    ownerToActivate = ownerHwnd;
                }
            }
        }
    }

    if (ownerToActivate == nullptr &&
        m_dialogPreviousActiveHwnd != nullptr &&
        ::IsWindow(m_dialogPreviousActiveHwnd))
    {
        ownerToActivate = m_dialogPreviousActiveHwnd;
    }

    // Restore OverlappedPresenter.IsModal before updating modal disable refcounts.
    ctl::ComPtr<ixp::IOverlappedPresenter> modalPresenter = std::move(m_modalPresenter);
    const bool appliedPresenterIsModal = m_appliedPresenterIsModal;
    const boolean previousPresenterIsModal = m_previousPresenterIsModal;
    m_appliedPresenterIsModal = false;
    m_previousPresenterIsModal = FALSE;

    if (appliedPresenterIsModal && modalPresenter && m_hwnd != nullptr && ::IsWindow(m_hwnd.get()))
    {
        IGNOREHR(modalPresenter->put_IsModal(previousPresenterIsModal));
    }

    // Decrement per-HWND modal disable counts and re-enable a window only when its count
    // reaches 0 so shared owners and nested modal chains remain disabled until their last
    // modal dialog exits.
    auto windowsToRelease = std::move(m_disabledThreadWindows);
    m_disabledThreadWindows.clear();
    for (HWND hwnd : windowsToRelease)
    {
        if (hwnd == nullptr)
        {
            continue;
        }

        const uint32_t remaining = DecrementModalDisableCount(hwnd);
        if (remaining > 0)
        {
            // Guard against OverlappedPresenter.IsModal teardown re-enabling a shared owner
            // while another modal dialog still owns a disable count on it.
            if (::IsWindow(hwnd) && ::IsWindowEnabled(hwnd))
            {
                ::EnableWindow(hwnd, FALSE);
            }
        }
        else if (::IsWindow(hwnd))
        {
            ::EnableWindow(hwnd, TRUE);
        }
    }

    if (m_transientModalOwnerHwnd != nullptr)
    {
        if (m_hwnd != nullptr && ::IsWindow(m_hwnd.get()) && !m_weakOwnerWindow)
        {
            ::SetWindowLongPtrW(m_hwnd.get(), GWLP_HWNDPARENT, 0);
        }
        m_transientModalOwnerHwnd = nullptr;
    }

    m_dialogPreviousActiveHwnd = nullptr;

    if (restoreActivation &&
        wasActive &&
        ownerToActivate != nullptr &&
        ::IsWindow(ownerToActivate) &&
        ::IsWindowEnabled(ownerToActivate) &&
        ::IsWindowVisible(ownerToActivate))
    {
        ::SetActiveWindow(ownerToActivate);
    }

    wrl::ComPtr<WindowShowDialogAsyncOperation> asyncOp = std::move(m_showDialogAsyncOperation);
    if (asyncOp)
    {
        if (completeAsyncOp)
        {
            CompletePendingShowDialogAsyncOp(asyncOp.Get(), m_dialogResult);
        }
        else if (ppPendingAsyncOp != nullptr)
        {
            *ppPendingAsyncOp = asyncOp.Detach();
        }
        else
        {
            asyncOp->ReleaseWindow();
        }
    }
}

_Check_return_ HRESULT DesktopWindowImpl::ShowDialogAsyncImpl(_Outptr_ wf::IAsyncOperation<wf::IReference<bool>*>** ppReturnValue)
{
    ASSERT(AreNewWindowingApisEnabled());
    IFCPTR_RETURN(ppReturnValue);
    *ppReturnValue = nullptr;

    IFC_RETURN(CheckIsWindowClosed());

    if (m_bIsClosing || m_isShowingAsDialog || ::IsWindowVisible(m_hwnd.get()))
    {
        return E_INVALID_OPERATION;
    }

    // Hold a strong reference to the Window for the entire modal presentation, even when
    // no event handlers have registered a weak ref yet.
    ctl::ComPtr<xaml::IWindow> spWindow(m_dxamlWindowInstance);

    ctl::ComPtr<msy::IDispatcherQueue> spDispatcherQueue;
    IGNOREHR(get_DispatcherQueueImpl(&spDispatcherQueue));

    wrl::ComPtr<WindowShowDialogAsyncOperation> asyncOp;
    IFC_RETURN(wrl::MakeAndInitialize<WindowShowDialogAsyncOperation>(
        &asyncOp,
        ::InterlockedIncrement(&s_uniqueShowDialogAsyncId),
        nullptr));
    IFC_RETURN(asyncOp->StartOperation(spWindow.Get(), spDispatcherQueue.Get()));

    m_dialogResult.reset();

    // Enter modal state BEFORE any native calls (SetWindowLongPtrW, put_IsModal, EnableWindow,
    // pointer capture release, ActivateImpl) so reentrant callbacks cannot re-enter ShowDialogAsync.
    m_isShowingAsDialog = true;
    m_showDialogAsyncOperation = asyncOp;

    auto failureGuard = wil::scope_exit([this]()
    {
        if (m_isShowingAsDialog || !m_disabledThreadWindows.empty() || m_transientModalOwnerHwnd != nullptr || m_appliedPresenterIsModal || m_showDialogAsyncOperation)
        {
            CleanupModalState(/*restoreActivation*/ true, /*completeAsyncOp*/ false);
        }
    });

    HWND explicitOwnerHwnd = nullptr;
    if (m_weakOwnerWindow)
    {
        ctl::ComPtr<xaml::IWindow> spOwner;
        if (SUCCEEDED(m_weakOwnerWindow.As(&spOwner)) && spOwner)
        {
            ctl::ComPtr<IWindowNative> spOwnerNative;
            if (SUCCEEDED(spOwner.As(&spOwnerNative)) && spOwnerNative)
            {
                HWND candidateHwnd = nullptr;
                if (SUCCEEDED(spOwnerNative->get_WindowHandle(&candidateHwnd)) &&
                    candidateHwnd != nullptr &&
                    ::IsWindow(candidateHwnd) &&
                    candidateHwnd != m_hwnd.get())
                {
                    explicitOwnerHwnd = candidateHwnd;
                }
            }
        }
    }

    m_dialogPreviousActiveHwnd = ::GetActiveWindow();
    HWND effectiveOwnerHwnd = explicitOwnerHwnd;

    // If no explicit Owner was set, transiently use the current active top-level window on
    // this thread as the Win32 owner without mutating Window.Owner.
    if (effectiveOwnerHwnd == nullptr && m_dialogPreviousActiveHwnd != nullptr)
    {
        HWND candidateOwner = GetTopLevelNonDesktopWindow(m_dialogPreviousActiveHwnd);
        if (candidateOwner != nullptr &&
            candidateOwner != m_hwnd.get() &&
            ::GetWindowThreadProcessId(candidateOwner, nullptr) == ::GetCurrentThreadId())
        {
            ::SetLastError(0);
            const LONG_PTR prevOwner = ::SetWindowLongPtrW(m_hwnd.get(), GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(candidateOwner));
            const DWORD lastError = ::GetLastError();
            if (prevOwner != 0 || lastError == 0)
            {
                m_transientModalOwnerHwnd = candidateOwner;
                effectiveOwnerHwnd = candidateOwner;
            }
        }
    }

    struct EnumContext
    {
        HWND dialogHwnd;
        std::vector<HWND>* candidates;
    };

    m_disabledThreadWindows.clear();
    std::vector<HWND> disableCandidates;
    EnumContext enumContext{ m_hwnd.get(), &disableCandidates };
    ::EnumThreadWindows(
        ::GetCurrentThreadId(),
        [](HWND hwnd, LPARAM lParam) -> BOOL
        {
            auto* ctx = reinterpret_cast<EnumContext*>(lParam);
            if (hwnd != ctx->dialogHwnd &&
                ((::IsWindowVisible(hwnd) && ::IsWindowEnabled(hwnd)) ||
                 HasModalDisableCount(hwnd)))
            {
                ctx->candidates->push_back(hwnd);
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&enumContext));

    // Also include an explicit owner even if it is currently hidden or already disabled by
    // another modal dialog so its modal disable count reflects this dialog too.
    if (explicitOwnerHwnd != nullptr &&
        (::IsWindowEnabled(explicitOwnerHwnd) || HasModalDisableCount(explicitOwnerHwnd)) &&
        std::find(disableCandidates.begin(), disableCandidates.end(), explicitOwnerHwnd) == disableCandidates.end())
    {
        disableCandidates.push_back(explicitOwnerHwnd);
    }

    // Release XAML and Win32 pointer captures BEFORE disabling windows or setting IsModal so
    // WM_CANCELMODE does not race with XAML pointer-capture teardown, and so the first click
    // inside the modal dialog works when ShowDialogAsync() is invoked from a button click handler.
    ReleaseAllXamlPointerCaptures();

    if (!m_isShowingAsDialog || m_bIsClosed)
    {
        failureGuard.release();
        IFC_RETURN(asyncOp.CopyTo(ppReturnValue));
        return S_OK;
    }

    // Apply OverlappedPresenter.IsModal = true when an owner HWND is present and an OverlappedPresenter is active.
    if (effectiveOwnerHwnd != nullptr)
    {
        ctl::ComPtr<ixp::IAppWindow> appWindow;
        if (SUCCEEDED(get_AppWindowImpl(&appWindow)) && appWindow)
        {
            ctl::ComPtr<ixp::IAppWindowPresenter> presenter;
            if (SUCCEEDED(appWindow->get_Presenter(&presenter)) && presenter)
            {
                ctl::ComPtr<ixp::IOverlappedPresenter> overlappedPresenter;
                if (SUCCEEDED(presenter.As(&overlappedPresenter)) && overlappedPresenter)
                {
                    boolean currentIsModal = FALSE;
                    if (SUCCEEDED(overlappedPresenter->get_IsModal(&currentIsModal)))
                    {
                        m_modalPresenter = overlappedPresenter;
                        m_previousPresenterIsModal = currentIsModal;
                        if (!currentIsModal && SUCCEEDED(overlappedPresenter->put_IsModal(TRUE)))
                        {
                            m_appliedPresenterIsModal = true;
                        }
                    }
                }
            }
        }
    }

    // Increment per-HWND modal disable counts and disable each candidate window using the local
    // snapshot so a WM_ENABLE callback closing the dialog cannot invalidate iteration or leave
    // mismatched refcounts.
    for (HWND hwnd : disableCandidates)
    {
        if (!m_isShowingAsDialog || m_bIsClosed)
        {
            break;
        }
        if (::IsWindow(hwnd))
        {
            IncrementModalDisableCount(hwnd);
            m_disabledThreadWindows.push_back(hwnd);
            if (::IsWindowEnabled(hwnd))
            {
                ::EnableWindow(hwnd, FALSE);
            }
        }
    }

    if (m_isShowingAsDialog && !m_bIsClosed)
    {
        IFC_RETURN(ActivateImpl());
    }

    failureGuard.release();
    IFC_RETURN(asyncOp.CopyTo(ppReturnValue));
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::get_SystemBackdropImpl(_Outptr_result_maybenull_ xaml::Media::ISystemBackdrop** systemBackdrop)
{
    IFC_RETURN(m_desktopWindowXamlSource->get_SystemBackdropImpl(systemBackdrop));

    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::put_SystemBackdropImpl(_In_opt_ xaml::Media::ISystemBackdrop* systemBackdrop)
{
    IFC_RETURN(m_desktopWindowXamlSource->put_SystemBackdropImpl(systemBackdrop));
    IFC_RETURN(SetXamlIslandRootBackground(nullptr, systemBackdrop));
    return S_OK;
}

_Check_return_ HRESULT DesktopWindowImpl::SetXamlIslandRootBackground(_In_opt_ ABI::Windows::UI::Composition::ICompositionBrush* systemBackdropBrush, xaml::Media::ISystemBackdrop* systemBackdrop)
{
    ctl::ComPtr<DirectUI::XamlIslandRoot> xamlIslandRoot;
    ctl::ComPtr<xaml_hosting::IXamlIslandRoot> ixamlIslandRoot = m_desktopWindowXamlSource->GetXamlIslandRootNoRef();
    IFC_RETURN(ixamlIslandRoot.As(&xamlIslandRoot));
    CXamlIslandRoot* cXamlIslandRoot = static_cast<CXamlIslandRoot*>(xamlIslandRoot->GetHandle());

    if (systemBackdrop || systemBackdropBrush)
    {
        // Mark the top-level window as the point where HostBackdrop should be captured
        // in case the app uses DesktopAcrylic.
        IFC_RETURN(Theming_TryEnableHostBackdropBrush(m_hwnd.get()));

        // Remove solid color background - we need transparency for system backdrop to show through. Note that in-app
        // acrylic will now blend against a transparent background and look wrong.
        cXamlIslandRoot->SetHasTransparentBackground(true);
    }
    else
    {
        // Restore solid color background - we need an opaque background for in-app acrylic to blend against.
        cXamlIslandRoot->SetHasTransparentBackground(false);
    }

    return S_OK;
}
