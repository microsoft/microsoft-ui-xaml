// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <limits>
#include <memory>
#include <optional>
#include <vector>
#include "Window.g.h"
#include "ContentManager.h"
#include <WindowImpl.h>
#include <DesktopWindowXamlSource_partial.h>
#include "CWindowChrome.h"
#include "BaseWindow.h"
#include "WindowPlacement.h"
#include "DXamlAsyncBase.h"


namespace DirectUI
{
    class DesktopWindowImpl;

    extern __declspec(selectany) const WCHAR WindowShowDialogAsyncOperationName[] =
        L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.IReference`1<Boolean>> Microsoft.UI.Xaml.Window.ShowDialogAsync";

    class WindowShowDialogAsyncOperation :
        public DXamlAsyncBaseImpl<
            wf::IAsyncOperationCompletedHandler<wf::IReference<bool>*>,
            wf::IAsyncOperation<wf::IReference<bool>*>,
            Microsoft::WRL::AsyncCausalityOptions<WindowShowDialogAsyncOperationName>>
    {
        InspectableClass(wf::IAsyncOperation<wf::IReference<bool>*>::z_get_rc_name_impl(), BaseTrust);

    public:
        WindowShowDialogAsyncOperation() = default;

        IFACEMETHOD(put_Completed)(_In_ wf::IAsyncOperationCompletedHandler<wf::IReference<bool>*>* pCompletedHandler) override
        {
            return __super::PutOnComplete(pCompletedHandler);
        }

        IFACEMETHOD(get_Completed)(_Outptr_result_maybenull_ wf::IAsyncOperationCompletedHandler<wf::IReference<bool>*>** ppCompletedHandler) override
        {
            return __super::GetOnComplete(ppCompletedHandler);
        }

        IFACEMETHOD(Cancel)() override;

        _Check_return_ HRESULT StartOperation(_In_ xaml::IWindow* pWindow, _In_opt_ msy::IDispatcherQueue* pDispatcherQueue)
        {
            {
                auto guard = m_stateLock.lock_exclusive();
                m_spWindow = pWindow;
                m_spDispatcherQueue = pDispatcherQueue;
            }
            return DXamlAsyncBaseImpl::StartOperation();
        }

        _Check_return_ HRESULT SetResult(_In_opt_ wf::IReference<bool>* pResult)
        {
            m_spResult = pResult;
            return S_OK;
        }

        IFACEMETHOD(GetResults)(_Outptr_result_maybenull_ wf::IReference<bool>** ppResult) override
        {
            IFCPTR_RETURN(ppResult);
            *ppResult = nullptr;
            IFC_RETURN(CheckValidStateForResultsCall());
            return m_spResult.CopyTo(ppResult);
        }

        void Complete(_In_opt_ wf::IReference<bool>* pResult)
        {
            m_spResult = pResult;
            ReleaseWindow();
            CoreFireCompletionImpl();
        }

        void ReleaseWindow()
        {
            ctl::ComPtr<xaml::IWindow> spWindowToRelease;
            ctl::ComPtr<msy::IDispatcherQueue> spQueueToRelease;
            {
                auto guard = m_stateLock.lock_exclusive();
                spWindowToRelease = std::move(m_spWindow);
                spQueueToRelease = std::move(m_spDispatcherQueue);
            }
        }

    private:
        wil::srwlock m_stateLock;
        ctl::ComPtr<wf::IReference<bool>> m_spResult;
        ctl::ComPtr<xaml::IWindow> m_spWindow;
        ctl::ComPtr<msy::IDispatcherQueue> m_spDispatcherQueue;
    };

    class DesktopWindowImpl : public WindowImpl, public BaseWindow<DesktopWindowImpl>
    {

    public:
        DesktopWindowImpl(Window* parentWindow);
        ~DesktopWindowImpl() override;

        // ---------------------------------------------------------------
        // public Window API: IWindow, IWindow3, IWindow4
        // ---------------------------------------------------------------
        _Check_return_ HRESULT get_BoundsImpl(_Out_ wf::Rect* pValue) override;
        _Check_return_ HRESULT get_VisibleImpl(_Out_ BOOLEAN* pValue) override;
        _Check_return_ HRESULT get_ContentImpl(_Outptr_result_maybenull_ xaml::IUIElement** pValue) override;
        _Check_return_ HRESULT put_ContentImpl(_In_opt_ xaml::IUIElement* value) override;
        _Check_return_ HRESULT get_CoreWindowImpl(_Outptr_result_maybenull_ wuc::ICoreWindow** pValue) override;
        _Check_return_ HRESULT get_DispatcherImpl(_Outptr_result_maybenull_ wuc::ICoreDispatcher** pValue) override;
        _Check_return_ HRESULT get_DispatcherQueueImpl(_Outptr_result_maybenull_ msy::IDispatcherQueue** ppValue) override;
        _Check_return_ HRESULT get_TitleImpl(_Out_ HSTRING* pValue) override;
        _Check_return_ HRESULT put_TitleImpl(_In_opt_ HSTRING value) override;
        _Check_return_ HRESULT get_PlacementIdImpl(_Out_ HSTRING* value) override;
        _Check_return_ HRESULT put_PlacementIdImpl(_In_opt_ HSTRING value) override;
        IFACEMETHOD(add_Activated)(_In_ wf::ITypedEventHandler<IInspectable*, xaml::WindowActivatedEventArgs*>* pValue, _Out_ EventRegistrationToken* ptToken) override;
        IFACEMETHOD(remove_Activated)(EventRegistrationToken tToken) override;
        IFACEMETHOD(add_Closed)(_In_ wf::ITypedEventHandler<IInspectable*, xaml::WindowEventArgs*>* pValue, _Out_ EventRegistrationToken* ptToken) override;
        IFACEMETHOD(remove_Closed)(EventRegistrationToken tToken) override;
        IFACEMETHOD(add_SizeChanged)(_In_ wf::ITypedEventHandler<IInspectable*, xaml::WindowSizeChangedEventArgs*> * pValue, _Out_ EventRegistrationToken* ptToken) override;
        IFACEMETHOD(remove_SizeChanged)(EventRegistrationToken tToken) override;
        IFACEMETHOD(add_VisibilityChanged)(_In_ wf::ITypedEventHandler<IInspectable*, xaml::WindowVisibilityChangedEventArgs*>* pValue, _Out_ EventRegistrationToken* ptToken) override;
        IFACEMETHOD(remove_VisibilityChanged)(EventRegistrationToken tToken) override;
        _Check_return_ HRESULT ActivateImpl() override;
        _Check_return_ HRESULT CloseImpl() override;

        _Check_return_ HRESULT get_CompositorImpl(_Outptr_result_maybenull_ WUComp::ICompositor** compositor) override;
        _Check_return_ HRESULT get_WidthImpl(_Out_ DOUBLE* pValue) override;
        _Check_return_ HRESULT put_WidthImpl(DOUBLE value) override;
        _Check_return_ HRESULT get_HeightImpl(_Out_ DOUBLE* pValue) override;
        _Check_return_ HRESULT put_HeightImpl(DOUBLE value) override;

        _Check_return_ HRESULT get_ExtendsContentIntoTitleBarImpl(_Out_ BOOLEAN* pValue) final;
        _Check_return_ HRESULT put_ExtendsContentIntoTitleBarImpl(_In_ BOOLEAN value) final;
        _Check_return_ HRESULT SetTitleBarImpl(_In_ xaml::IUIElement* pTitleBar) final;
        _Check_return_ HRESULT get_AppWindowImpl(_Outptr_result_maybenull_ ixp::IAppWindow** ppValue) final;

        // Client-area size constraints (in DIPs), applied via OverlappedPresenter.
        _Check_return_ HRESULT get_MinWidthImpl(_Out_ DOUBLE* pValue) override;
        _Check_return_ HRESULT put_MinWidthImpl(_In_ DOUBLE value) override;
        _Check_return_ HRESULT get_MinHeightImpl(_Out_ DOUBLE* pValue) override;
        _Check_return_ HRESULT put_MinHeightImpl(_In_ DOUBLE value) override;
        _Check_return_ HRESULT get_MaxWidthImpl(_Out_ DOUBLE* pValue) override;
        _Check_return_ HRESULT put_MaxWidthImpl(_In_ DOUBLE value) override;
        _Check_return_ HRESULT get_MaxHeightImpl(_Out_ DOUBLE* pValue) override;
        _Check_return_ HRESULT put_MaxHeightImpl(_In_ DOUBLE value) override;

        // Experimental modal dialog and window ownership APIs.
        _Check_return_ HRESULT get_OwnerImpl(_Outptr_result_maybenull_ xaml::IWindow** ppValue) override;
        _Check_return_ HRESULT put_OwnerImpl(_In_opt_ xaml::IWindow* pValue) override;
        _Check_return_ HRESULT get_DialogResultImpl(_Outptr_result_maybenull_ wf::IReference<bool>** ppValue) override;
        _Check_return_ HRESULT put_DialogResultImpl(_In_opt_ wf::IReference<bool>* pValue) override;
        _Check_return_ HRESULT ShowDialogAsyncImpl(_Outptr_ wf::IAsyncOperation<wf::IReference<bool>*>** ppReturnValue) override;

        _Check_return_ HRESULT get_SystemBackdropImpl(_Outptr_result_maybenull_ xaml::Media::ISystemBackdrop** systemBackdrop) override;
        _Check_return_ HRESULT put_SystemBackdropImpl(_In_opt_ xaml::Media::ISystemBackdrop* systemBackdrop) override;

        _Check_return_ HRESULT SetXamlIslandRootBackground(_In_opt_ ABI::Windows::UI::Composition::ICompositionBrush* systemBackdropBrush, xaml::Media::ISystemBackdrop* systemBackdrop);

        // Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop implementation
        IFACEMETHOD(get_SystemBackdrop)(_Outptr_result_maybenull_ ABI::Windows::UI::Composition::ICompositionBrush** systemBackdropBrush) override;
        IFACEMETHOD(put_SystemBackdrop)(_In_opt_ ABI::Windows::UI::Composition::ICompositionBrush* systemBackdropBrush) override;

        // IWindowNative
        _Check_return_ IFACEMETHOD(get_WindowHandle)(_Out_ HWND* pValue) override;

        // -------------------------------------------------
        // IWindowPrivate
        // -------------------------------------------------
        _Check_return_ HRESULT get_TransparentBackgroundImpl(_Out_ BOOLEAN* pValue) override;
        _Check_return_ HRESULT put_TransparentBackgroundImpl(_In_ BOOLEAN value) override;
        _Check_return_ HRESULT ShowImpl() override;
        _Check_return_ HRESULT HideImpl() override;
        _Check_return_ HRESULT MoveWindowImpl(_In_ INT x, _In_ INT y, _In_ INT width, _In_ INT height) override;
        _Check_return_ HRESULT SetAtlasSizeHintImpl(UINT width, UINT height) override;
        _Check_return_ HRESULT ReleaseGraphicsDeviceOnSuspendImpl(BOOLEAN enable) override;
        _Check_return_ HRESULT SetAtlasRequestCallbackImpl(_In_opt_ xaml::IAtlasRequestCallback* callback) override;
        _Check_return_ HRESULT GetWindowContentBoundsForElementImpl(_In_ xaml::IDependencyObject* element, _Out_ wf::Rect* rect) override;

        // --------------------------------------------------
        // internal instance methods
        // --------------------------------------------------
        bool HasBounds() override;
        _Check_return_ HRESULT SetCoreWindow(_In_ wuc::ICoreWindow* pCoreWindow) override;
        _Check_return_ HRESULT GetVisibleBounds(_In_ bool ignoreIHM, _In_ bool inDesktopCoordinates, _Out_ wf::Rect* pValue) override;
        _Check_return_ HRESULT GetRootScrollViewer(_Outptr_result_maybenull_ xaml_controls::IScrollViewer** pRootScrollViewer) override;
        _Check_return_ HRESULT OnWindowSizeChanged() override;
        WindowType::Enum GetWindowType() override;
        _Check_return_ HRESULT GetLayoutBounds(_Out_  wf::Rect* pLayoutBounds) override;
        _Check_return_ HRESULT GetLayoutBounds(_Out_  XRECTF* pLayoutBoundsRect) override;
        DXamlCore* GetDXamlCore() override;
        void SetDXamlCore(_In_opt_ DXamlCore* pDXamlCore) override;
        _Check_return_ HRESULT EnsureInitializedForIslands() override;
        bool ShouldShrinkApplicationViewVisibleBounds() const override;

        ctl::ComPtr<xaml::IAtlasRequestCallback> GetAtlasRequestCallback() override;

        // --------------------------------------------------
        // DXamlTestHooks
        // --------------------------------------------------
        UINT32 GetWidthOverride() override;
        void SetWidthOverride(UINT32 width) override;
        UINT32 GetHeightOverride() override;
        void SetHeightOverride(UINT32 height) override;
        wf::Rect GetLayoutBoundsOverrides() override;
        void SetLayoutBoundsOverrides(const wf::Rect& rect) override;
        wf::Rect& GetVisibleBoundsOverrides() override;
        void SetVisibleBoundsOverrides(const wf::Rect& rect) override;
        void SetHasSizeOverrides(bool hasSizeOverrides) override;
        void SetShrinkApplicationViewVisibleBounds(bool enabled) override;

    public:
        LRESULT OnMessage(
            UINT const message,
            WPARAM const wparam,
            LPARAM const lparam) noexcept override final;
        void OnCreate() noexcept override final;
        HWND GetPositioningBridgeWindowHandle() const {return m_positioningBridgeWindowHandle;}
        void MakeWindowRTL();
        void HandleShowDialogCancelled(_In_ WindowShowDialogAsyncOperation* pAsyncOp);

    private:
        _Check_return_ HRESULT ApplyInitialWindowPlacement();
        void TryApplySavedWindowPlacement();
        bool HasOverlappedPresenter();
        void RefreshWindowPlacementEligibility();
        _Check_return_ HRESULT SaveWindowPlacement();

        LRESULT OnDpiChanged(WPARAM wParam, LPARAM lParam);
        _Check_return_ HRESULT OnSizeChanged(WPARAM wParam, LPARAM lParam);
        _Check_return_ HRESULT OnMoved(WPARAM wParam, LPARAM lParam);
        _Check_return_ HRESULT OnActivate(WPARAM wParam, LPARAM lParam);
        void OpenSystemMenu(const int cursorX, const int cursorY) const noexcept;
        _Check_return_ HRESULT OnNonClientRegionButtonUp(WPARAM wParam, const int cursorX, const int cursorY);
        _Check_return_ HRESULT OnClosed();
        bool TryEraseBackgroundForWindowTopBorder(HDC hdc, COLORREF backgroundColor);

        void OnSetFocus();
        void RegisterDesktopWindowClass();
        void CreateDesktopWindow();
        _Check_return_ HRESULT UpdateWindowWeakReference();
        _Check_return_ HRESULT ResolveWindowWeakReference(_Outptr_result_maybenull_ xaml::IWindow** window);
        _Check_return_ HRESULT RaiseWindowSizeChangedEvent();
        _Check_return_ HRESULT RaiseWindowActivatedEvent(_In_ const xaml::WindowActivationState state);
        _Check_return_ HRESULT RaiseWindowVisibilityChangedEvent(_In_ const BOOLEAN visible);

        // --------------------------------------------------
        // Window sizing support
        // --------------------------------------------------

        // "RestoredClientSize" is WinUI's name for what the window's client size is when in the normal state and its
        // AppWindow is using the default Overlapped presenter.
        _Check_return_ HRESULT GetRestoredClientSizeInDips(_Out_ wf::Size* pValue);
        _Check_return_ HRESULT ApplyRestoredClientSizeInDips(std::optional<double> width, std::optional<double> height);
        _Check_return_ HRESULT GetSavedRestoreChromeSizeInPixels(_Out_ SIZE* pChromeSize);
        
        // Applies the requested client size now, or defers it (pending) until we can honor it.
        _Check_return_ HRESULT ApplyOrDeferClientSizeInDips(std::optional<double> width, std::optional<double> height);

        // Reads the Win32 restore size (rcNormalPosition) while maximized/minimized. Sets the out flag
        // only in that case; otherwise the caller falls back to another source.
        _Check_return_ HRESULT TryGetWin32RestoredClientSizeInDips(_Out_ bool* pUseRestoredClientSize, _Out_ wf::Size* pValue);

        // Live chrome (outer minus client) in pixels
        _Check_return_ HRESULT MeasureLiveChromeInPixels(_Out_ SIZE* pChromeSize);
        float GetWindowScale();
        // Tracks the restored size (client + chrome, both DIPs) as a unit.
        void SetTrackedRestoredSize(wf::Size clientDips, wf::Size chromeDips);
        _Check_return_ HRESULT ValidateWidthHeightValue(DOUBLE value);

        // Only the Default/Overlapped presenters support Width/Height sizing.
        bool AppWindowPresenterSupportsSizing();
        // True when the live window represents its restored geometry (sizing presenter, not min/maxed).
        bool IsInOverlappedRestoredState();
        // True once the app has opted into preserving client height across title-bar toggles.
        bool HasExplicitClientHeight() const { return m_hasExplicitClientHeight; }

        // Tracks the live client size as the restored size, but only while in the restored state.
        void TrackLastRestoredClientSize();
        // Defers TrackLastRestoredClientSize onto the dispatcher queue, coalescing WM_SIZE bursts.
        void ScheduleTrackLastRestoredClientSize();
        // Applies a Width/Height remembered before first show or while in a non-sizing presenter.
        _Check_return_ HRESULT ApplyPendingClientSizeIfNeeded();
        // On AppWindow.Changed (presenter swap): applies a Width/Height remembered while in a non-sizing
        // presenter, and re-applies the Min/Max size constraints once we're back on an OverlappedPresenter.
        _Check_return_ HRESULT OnAppWindowChanged(_In_ ixp::IAppWindow* sender, _In_ ixp::IAppWindowChangedEventArgs* args);
        
        void ResizeWindowToDesktopWindowXamlSourceWindowDimensions(WPARAM wParam, LPARAM lParam);
        void RepositionWindowToDesktopWindowXamlSourceWindowDimensions(WPARAM wParam, LPARAM lParam);
        void Shutdown(bool destroyHwnd = true);
        static _Check_return_ Window* GetMUXWindowFromHwnd(_In_ DXamlCore *dxamlCore, _In_ const HWND& hwnd);
        _Check_return_ HRESULT CheckIsWindowClosed();
        _Check_return_ HRESULT OnDesktopWindowXamlSourceTakeFocusRequested(_In_ xaml::Hosting::IDesktopWindowXamlSource* desktopWindowXamlSource, _In_ xaml::Hosting::IDesktopWindowXamlSourceTakeFocusRequestedEventArgs* args);
        _Check_return_ HRESULT RestoreFocus(_Outptr_ xaml_hosting::IXamlSourceFocusNavigationResult** ppEventSource);
        void SetFocusToContentIsland();

        // Size constraint helpers.
        enum class SizeConstraint { All, MinWidth, MinHeight, MaxWidth, MaxHeight };
        static _Check_return_ HRESULT ValidateMinConstraint(double value);
        static _Check_return_ HRESULT ValidateMaxConstraint(double value);
        _Check_return_ HRESULT TryGetOverlappedPresenter(_Outptr_result_maybenull_ ixp::IOverlappedPresenter3** ppPresenter);
        _Check_return_ HRESULT ApplySizeConstraintsToPresenterIfOverlapped(SizeConstraint constraint = SizeConstraint::All);
        _Check_return_ HRESULT ClearOwnedConstraintsOnPresenterIfOverlapped();

        // Modal dialog helpers.
        bool IsClosing() const { return m_bIsClosing; }
        bool IsOwnedByExperimentalOwner(HWND ownerHwnd);
        void DetachFromClosingOwner(HWND closingOwnerHwnd);
        void CleanupModalState(
            bool restoreActivation,
            bool completeAsyncOp,
            _Outptr_opt_result_maybenull_ WindowShowDialogAsyncOperation** ppPendingAsyncOp = nullptr);
        void CompletePendingShowDialogAsyncOp(
            _In_opt_ WindowShowDialogAsyncOperation* pAsyncOp,
            const std::optional<bool>& dialogResult);
        void CloseOrDetachOwnedWindows();
        void ReleaseAllXamlPointerCaptures();

        // ------------------------------------
        //     Desktop-specific State
        // ------------------------------------
        bool m_bIsClosed = false;
        bool m_bIsClosing = false;
        Window* m_dxamlWindowInstance = nullptr;
        // Captured from the controlling owner when an event handler is registered.
        wil::critical_section m_weakWindowLock;
        ctl::WeakRefPtr m_weakWindow;
        DXamlCore* m_dxamlCoreNoRef = nullptr;
        // The thread's DispatcherQueue, captured in the constructor's initializer list (on the UI thread, while the
        // DXamlCore is alive) and never modified. Window.DispatcherQueue has no thread check, so get_DispatcherQueueImpl
        // resolves this from any thread, possibly after this window's DXamlCore has been deleted, which m_dxamlCoreNoRef
        // cannot detect. It's weak so the window doesn't extend the queue's lifetime: a DispatcherQueue keeps its event
        // handlers until it's destroyed, so a handler that captures the window would otherwise form a reference cycle.
        const wrl::WeakRef m_weakDispatcherQueue;
        bool m_bMinimizedOrHidden = false;
        bool m_bInitialWindowActivation = true;

        // Tracks initial placement progress, presenter eligibility, and saving during window destruction.
        // This is separate from native activation and normal/maximized window state.
        enum class PlacementState
        {
            NotStarted,
            ApplyingInitialPlacement,
            InitialPlacementAttempted,
            ReadyToSave,
            SavingDisabledForPresenter,
            SavingOnDestroy,
        };
        WindowPlacement m_windowPlacement;
        PlacementState m_placementState = PlacementState::NotStarted;

        // --------------------------------------------------
        // Window sizing support
        // --------------------------------------------------

        // True once the app has set Height at least once.
        bool m_hasExplicitClientHeight = false;

        // When the app has set Width/Height, but we haven't been able to honor them yet,
        // we store them here. After close, these fields also provide property-value round-tripping
        // without attempting to resize the destroyed native window.
        std::optional<double> m_pendingClientWidthDips;
        std::optional<double> m_pendingClientHeightDips;

        // The window's last known restored size in DIPs - the client-area size and its non-client
        // chrome (outer window rect minus client rect) the window has, or returns to, when it isn't
        // maximized, minimized, or in a non-sizing presenter. While open, client and chrome are
        // tracked together (see SetTrackedRestoredSize). After close, client preserves the final
        // resolved size; pending requests still take precedence and chrome is no longer used.
        struct TrackedRestoredSize
        {
            wf::Size client;
            wf::Size chrome;
            bool extendsContentIntoTitleBar = false;
        };
        std::optional<TrackedRestoredSize> m_trackedRestoredSize;

        // When true, we're applying a restored-size request through SetWindowPos and expect a synchronous WM_SIZE.
        // On the next WM_SIZE, clear this flag and track the size before raising Window.SizeChanged.
        bool m_trackRestoredSizeOnNextSize = false;

        // We've scheduled an update of the restored client size onto the dispatcher queue
        bool m_restoredSizeUpdateScheduled = false;

        // True while the user is interactively moving/resizing the window.
        bool m_inSizeMove = false;

        // Lifetime sentinel for deferred (DispatcherQueue) restored-size callbacks. Lazily allocated
        // the first time we enqueue such a callback (ScheduleTrackLastRestoredClientSize); stays null
        // for windows that never schedule one. Shutdown() clears it so a callback outliving the window
        // no-ops instead of touching freed memory.
        std::shared_ptr<bool> m_isWindowAlive;

        EventRegistrationToken m_takeFocusRequestedEventToken;
        EventRegistrationToken m_appWindowChangedToken{};
        GUID m_lastTakeFocusRequestCorrelationId;
        HWND m_lastFocusedWindowHandle = NULL;
        HWND m_positioningBridgeWindowHandle = NULL;
        wrl::ComPtr<InputSiteHelper::IIslandInputSite> m_islandInputSite = nullptr;
        ctl::ComPtr<ixp::IAppWindowStatics> m_appWindowStatics;

        // Client-area size constraints requested on Window, in DIPs.
        //
        // An empty optional means WinUI leaves the corresponding presenter size constraint alone.
        // A non-default value makes WinUI manage that size constraint. When the app sets a size constraint
        // to the default (0 for a minimum, +Infinity for a maximum), WinUI clears the presenter size constraint once,
        // then resets the optional.
        // If a presenter other than OverlappedPresenter is active, keep the default value until the size constraint can be cleared.
        //
        // While WinUI manages a size constraint, the app should not set the corresponding PreferredMinimum/Maximum
        // property directly on OverlappedPresenter because WinUI will overwrite it.
        // WinUI reapplies its saved value after a presenter,
        // DPI, or title-bar change, replacing any value set directly on the presenter.
        std::optional<double> m_minWidth;
        std::optional<double> m_minHeight;
        std::optional<double> m_maxWidth;
        std::optional<double> m_maxHeight;

        // The app can set a constraint while a non-overlapped presenter (FullScreen, CompactOverlay) is
        // active. With no OverlappedPresenter to push to, we keep the values stored and re-apply them from
        // the shared AppWindow.Changed handler when the presenter changes back to overlapped. We hold the
        // AppWindow so we can unsubscribe in Shutdown; m_appWindowChangedToken (declared above) is shared
        // with the Width/Height feature, which watches the same event.
        ctl::ComPtr<ixp::IAppWindow> m_appWindowForChangedEvent;

        // We use ::GetClientRect to report the window bounds, but that returns 0x0 if the window is minimized. In
        // that case we'll cache the most recently reported bounds and return that.
        wf::Rect m_cachedWindowBounds {0};

        // We also get a WM_SIZE message whenever the window is minimized or restored. In those cases, we don't want
        // to raise a Window.SizeChanged event to match behavior on WPF and system Xaml. So cache the size of the last
        // Window.SizeChanged that we reported, and only raise SizeChanged if we have a different size. Combined with
        // using cached window bounds when minimized, we won't see a different size when the window is minimized or
        // restored.
        wf::Size m_previousWindowSizeChangedSize {0};

        // ------------------------------------
        //           Event Sources
        // ------------------------------------
        CFTMEventSource<wf::ITypedEventHandler<IInspectable*, xaml::WindowSizeChangedEventArgs*>, xaml::IWindow, xaml::IWindowSizeChangedEventArgs> m_sizeChangedEventSource;
        CFTMEventSource<wf::ITypedEventHandler<IInspectable*, xaml::WindowActivatedEventArgs*>, xaml::IWindow, xaml::IWindowActivatedEventArgs> m_activatedEventSource;
        CFTMEventSource<wf::ITypedEventHandler<IInspectable*, xaml::WindowEventArgs*>, xaml::IWindow, xaml::IWindowEventArgs> m_closedEventSource;
        CFTMEventSource<wf::ITypedEventHandler<IInspectable*, xaml::WindowVisibilityChangedEventArgs*>, xaml::IWindow, xaml::IWindowVisibilityChangedEventArgs> m_visibilityChangedEventSource;

        // ------------------------------------
        //          Private Data
        // ------------------------------------
        ctl::WeakRefPtr m_weakOwnerWindow;
        std::optional<bool> m_dialogResult;
        bool m_isShowingAsDialog = false;
        HWND m_dialogPreviousActiveHwnd = nullptr;
        HWND m_transientModalOwnerHwnd = nullptr;
        std::vector<HWND> m_disabledThreadWindows;
        ctl::ComPtr<ixp::IOverlappedPresenter> m_modalPresenter;
        boolean m_previousPresenterIsModal = FALSE;
        bool m_appliedPresenterIsModal = false;
        wrl::ComPtr<WindowShowDialogAsyncOperation> m_showDialogAsyncOperation;
        static ULONG s_uniqueShowDialogAsyncId;

        ctl::ComPtr<xaml::IAtlasRequestCallback> m_atlasRequestCallback;
        ctl::ComPtr<DirectUI::WindowChrome> m_windowChrome;
        ctl::ComPtr<DirectUI::DesktopWindowXamlSource> m_desktopWindowXamlSource;
    };
}
