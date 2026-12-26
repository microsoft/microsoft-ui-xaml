// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "InkCanvas.g.h"
#include "IInkCanvasTestHooks.h"
#include "InkTelemetry.h"
#include "InkSharedVisualInterop.h"
#include <dcomp.h>
#include <CppWinrtContentExternalOutputLinkHelper.h>
#include <windows.ui.input.inking.h>
#include <inkpresenterdesktop.h>
#include <map>
#include <memory>

// Both the OS Windows.UI.Input.Inking types and the MUXC types are folded into winrt::,
// and the name InkPresenter collides. Alias the two namespaces so every use is
// unambiguous: 'inking' for the OS type, 'muxc' for our projected type.
namespace inking = winrt::Windows::UI::Input::Inking;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;

// Shared per-UI-thread data (the ink host + its dedicated thread, and the DComp device).
// Defined in InkCanvas.cpp; InkCanvas holds it and hands the ink host to the InkPresenter proxy.
struct ThreadData;
class InkCommitScheduler;

class InkCanvas :
#ifdef DBG
    public ReferenceTracker<InkCanvas, winrt::implementation::InkCanvasT, winrt::cloaked<IInkCanvasTestHooks>>
#else
    public ReferenceTracker<InkCanvas, winrt::implementation::InkCanvasT>
#endif
{
public:
    InkCanvas();
    virtual ~InkCanvas() noexcept;

    // Public API surface — mirrors Windows.UI.Xaml.Controls.InkCanvas: only the
    // InkPresenter is exposed and all ink configuration flows through it. Returns our
    // marshaling InkPresenter (see InkPresenter.h) rather than the sealed OS presenter,
    // which is only serviceable on the ink thread. Created lazily and cached so callers
    // observe a stable instance, just like WUXC.
    muxc::InkPresenter InkPresenter();
 
    void OnLoaded(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args);
    void OnUnloaded(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args);
    winrt::AutomationPeer OnCreateAutomationPeer();

private:
#ifdef DBG
    HRESULT STDMETHODCALLTYPE BypassXamlDevice() noexcept override;
    HRESULT STDMETHODCALLTYPE IsSharedVisualAttached(_Out_ BOOL* attached) noexcept override;
    bool m_bypassXamlDevice{ false };
#endif

    void EnsureInkPresenter();
    void UpdateInkPresenterSize();

    void AttachToVisualLink();
    void DetachFromVisualLink();
    bool TryAttach(void (InkCanvas::*attach)());
    void AttachToFallbackCompositor(bool isSystemCompositor);
    void OnXamlDeviceBindFailed(HRESULT hr, uint64_t attachGeneration);

    // Compositor fork: IsSystemCompositor() detects (via CompositionEngine::GetForSystemEngine) whether the
    // process runs on the system composition engine. A system-backed process roots the ink on XAML's own
    // composition device (AttachToSystemCompositorOnXamlDevice, the UWP model), falling back to splicing a
    // private-device ink visual through the public shared-visual API, then the external-output link. A lifted process bridges a
    // private-device ink visual into the XAML tree via ContentExternalOutputLink (AttachToLiftedCompositor).
    bool IsSystemCompositor();
    // The per-thread commit scheduler for the private dcomp.dll device, creating the device on first use.
    std::shared_ptr<InkCommitScheduler> EnsurePrivateDeviceCommitScheduler();
    // The per-thread commit scheduler for XAML's system composition device.
    std::shared_ptr<InkCommitScheduler> EnsureXamlDeviceCommitScheduler(winrt::com_ptr<IDCompositionDevice2> const& xamlDevice);

    InkTelemetry::CompositorEngine CompositorEngineForTelemetry() noexcept;
    void ReportUsageTelemetry(InkTelemetry::CompositorEngine engine) noexcept;
    void SubscribeToStrokeTelemetry() noexcept;
    void AttachToSystemCompositorOnXamlDevice();
    void AttachToSystemCompositorWithSharedVisual();
    void AttachToLiftedCompositor();
    // Shared by the private-device paths: creates the ink visual on the private DComp device and queues its bind
    // to the presenter. Used by AttachToSystemCompositorWithSharedVisual/AttachToLiftedCompositor, before their
    // compositor-specific rooting.
    void AttachPrivateInkVisualToPresenter();
    // Sizes the lifted PlacementVisual to the control's physical-pixel bounds (lifted path only).
    void PositionInkVisual();
    // Roots the ink visual under the given target and hands the composition device to the presenter.
    // Shared by both compositor paths.
    void SetInkRootVisual(IDCompositionTarget* target);

    std::shared_ptr<ThreadData> m_threadData;
 
    HWND m_hostHwnd = NULL;
    // The visual DirectInk hosts its ink under. On the XAML-device path it is a DComp visual created on XAML's
    // system device and parented under the system visual behind m_systemXamlContainer; on the private-device
    // paths it is a visual on the private device.
    winrt::com_ptr<IDCompositionVisual2> m_inkRootVisual;
    // Commits the device m_inkRootVisual lives on (shared per thread and device); null when not attached.
    std::shared_ptr<InkCommitScheduler> m_commitScheduler;

    // Lazily created marshaling presenter returned from InkPresenter(). This proxy is the sole
    // owner of the thread-affine OS InkPresenter (stored on it, created on the ink thread); the
    // InkCanvas never holds the OS presenter directly and reaches it only through this proxy.
    muxc::InkPresenter m_inkPresenterProxy{ nullptr };

    // ContentExternalOutputLink host for the lifted compositor path; null on the system path.
    ContentExternalLinkHelper::OutputLink m_systemVisualLink{ nullptr };

    // Both shared-visual roles and their handle are released on detach. Empty on the other paths.
    InkSharedVisualInterop::Bridge m_sharedVisualBridge;

    // XAML-device path: the MUC container set as the canvas's child visual. Its system-engine visual parents the
    // ink root. Null on the other paths.
    winrt::Microsoft::UI::Composition::ContainerVisual m_systemXamlContainer{ nullptr };

    winrt::FrameworkElement::Loaded_revoker m_loadedRevoker{};
    winrt::FrameworkElement::Unloaded_revoker m_unloadedRevoker{};
    winrt::XamlRoot::Changed_revoker m_xamlRootChangedRevoker{};
    winrt::FrameworkElement::SizeChanged_revoker m_sizeChangedRevoker;
    winrt::FrameworkElement::LayoutUpdated_revoker m_layoutUpdatedRevoker;

    // Last physical-pixel size pushed to the lifted PlacementVisual; lets PositionInkVisual skip
    // redundant work on the frequent LayoutUpdated event. Reset on (re)attach.
    float m_lastPlacementWidth = -1;
    float m_lastPlacementHeight = -1;

    // Set during DetachFromVisualLink so queued ink-thread lambdas short-circuit instead of
    // touching torn-down visual resources. Data ops (see QueueInkPresenterWorkItem) do NOT gate on
    // this. AttachToVisualLink clears it for the rapid Loaded/Unloaded re-attach case.
    std::atomic<bool> m_isDetached{ false };

    // UI thread. Bumped by every DetachFromVisualLink so a queued XAML-device bind that fails after its attach was
    // superseded does not tear down the current one.
    uint64_t m_attachGeneration{ 0 };

    InkTelemetry::CanvasState m_telemetryState;

    // Decided during the attach fork so the noexcept accessor never re-enters the compositor query.
    InkTelemetry::CompositorEngine m_telemetryEngine{ InkTelemetry::CompositorEngine::Unknown };

    winrt::InkPresenter::StrokesCollected_revoker m_strokesCollectedTelemetryRevoker{};
    winrt::InkPresenter::StrokesErased_revoker m_strokesErasedTelemetryRevoker{};

};
