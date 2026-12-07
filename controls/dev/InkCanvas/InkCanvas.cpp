// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include "InkCanvas.h"
#include "InkCanvasAutomationPeer.h"
#include "InkPresenter.h"
#include "InkCommitScheduler.h"
#include "RuntimeProfiler.h"
#include "Microsoft.UI.Xaml.xamlroot.h"
#include "Microsoft.UI.Composition.h"
#include <pplawait.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Microsoft.UI.Composition.Experimental.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <future>
#include <optional>
#include <vector>

// There is a sal bug in this header file that causes a compile warning (which we fail on) due to a
// value type being identified with _In_opt_ (value types cannot be optional because there is no
// way to know the difference between null and zero).  Disable this warning for this header.
#pragma warning(push)
#pragma warning (disable : 6553)
#include <wil\resource.h>
#pragma warning(pop)

// IExpCompositorInterop2 (system-composition switcher splice) is declared in the InteractiveExperiences
// package's experimental interop header. That header (and the ABI IVisual it pulls in) is internal-only
// and absent from public build flavors, so including it unconditionally breaks the public PR pipeline.
// Use the package header when it is present; otherwise declare the single interface we call locally.
// The local declaration is binary-compatible with the package header (same IID and vtable slot), and
// the runtime InteractiveExperiences DLL still provides the implementation (resolved by IID via
// QueryInterface on the compositor). It takes the parent visual as IUnknown* so it does not depend on
// the internal ABI composition header; the caller passes the projected Visual's default (IVisual)
// interface pointer either way.
#if __has_include(<Microsoft.UI.Composition.Experimental.Interop.h>)
#include <Microsoft.UI.Composition.Experimental.Interop.h>
#else
struct IDCompositionDesktopDevice;
struct IDCompositionTarget;
namespace ABI::Microsoft::UI::Composition::Experimental
{
    MIDL_INTERFACE("033C5AC8-5D75-4B18-90AB-BE8EB8E1E633")
    IExpCompositorInterop2 : public ::IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE CreateDCompVisualUnderMUCVisual(
            _In_ ::IUnknown* parentMucVisual,
            _In_ ::IDCompositionDesktopDevice* externalDevice,
            _COM_Outptr_ ::IDCompositionTarget** ppTarget) = 0;
    };
}
#endif

// We use a weak pointer to track this so that it goes away when the last Ink control goes
// away, rather than living until the end of the thread.
thread_local std::weak_ptr<ThreadData> s_tlsThreadData;

//
// Thread Data
//
//
// This data is shared by every InkCanvas created on the same UI thread. The host and DComp
// device are per-thread singletons: the first InkCanvas allocates them, subsequent canvases
// reuse them, and they are released once the last InkCanvas on the thread is destroyed (the
// map holds a weak_ptr so lifetime tracks the controls, not the thread). Each InkCanvas still
// owns its own InkPresenter and its own ink root visual; only the underlying host/device (and,
// separately, the per-HWND composition target - see TargetData) are shared. Scoping to the
// thread avoids synchronization work that, for the common single-UI-thread app, would just be
// wasted, and the cost of the shared objects here isn't that great.
struct ThreadData
{
    winrt::com_ptr<IInkDesktopHost> m_inkHost;
    // m_inkHost's thread id, shared with every presenter on it (see InkPresenter::m_inkThreadId).
    std::shared_ptr<std::atomic<DWORD>> m_inkThreadId{ std::make_shared<std::atomic<DWORD>>(0) };
    // Private DirectComposition device (dcomp.dll) for the lifted path and the system splice fallback. Created on
    // first use by one of those paths; never created on the XAML-device path.
    // Created as IDCompositionDesktopDevice: DCompositionCreateDevice3 does not hand out IDCompositionDevice2 by IID
    // (E_NOINTERFACE), but the desktop device derives from it.
    winrt::com_ptr<IDCompositionDesktopDevice> m_compositionDevice;
    wil::unique_hmodule m_hmodDComp;
    // Compositor engine for this thread's compositor, probed once on first attach. Cached per thread
    // (not per process) because each UI thread has its own compositor.
    std::optional<bool> m_isSystemCompositor;
    // One commit scheduler per host device, shared by every canvas on the thread: a device batch spans all of
    // them, so commits for one canvas must respect dry requests pending for another.
    std::shared_ptr<InkCommitScheduler> m_privateDeviceCommitScheduler;
    std::shared_ptr<InkCommitScheduler> m_xamlDeviceCommitScheduler;

    // The last InkCanvas on the thread is going away (UI thread). Flush and stop the schedulers; a DirectInk
    // presenter that still holds a handler then commits directly.
    ~ThreadData()
    {
        if (m_privateDeviceCommitScheduler)
        {
            m_privateDeviceCommitScheduler->Close();
        }
        if (m_xamlDeviceCommitScheduler)
        {
            m_xamlDeviceCommitScheduler->Close();
        }
    }
};

//
//  InkCanvas
//

InkCanvas::InkCanvas()
{
    __RP_Marker_ClassById(RuntimeProfiler::ProfId_InkCanvas);

    m_loadedRevoker = Loaded(winrt::auto_revoke, { this, &InkCanvas::OnLoaded });
    m_unloadedRevoker = Unloaded(winrt::auto_revoke, { this, &InkCanvas::OnUnloaded });

    // Ensure that we have allocated our thread data
    m_threadData = s_tlsThreadData.lock();
    if (!m_threadData)
    {
        // This is our first Ink Canvas on this thread so do a little bit of thread initialization.
        m_threadData = std::make_unique<ThreadData>();
        s_tlsThreadData = m_threadData;
    }

    // The presenter (proxy + OS presenter) is created lazily by EnsureInkPresenter() on first use
    // - either when the app touches InkPresenter() or when the control loads. We deliberately do
    // NOT create it in the constructor: EnsureInkPresenter() needs *this to build the proxy, and
    // taking a strong/weak self ref before construction finishes is unsafe.
}

// A throw escaping a destructor terminates the process. Both calls below can throw during app
// shutdown (SetElementChildVisual, ink host queueing), so each is contained independently.
InkCanvas::~InkCanvas() noexcept
{
    // Backstop for the Unloaded flush; summaryReported keeps it to one event.
    try
    {
        InkTelemetry::ReportCanvasSessionSummary(m_telemetryState, CompositorEngineForTelemetry());
    }
    catch (...)
    {
    }

    // Tear the OS presenter down on the ink thread (revoke OS events, unbind the visual and commit
    // handler, release the thread-affine objects) while this canvas still holds the shared ink host and
    // DComp device. The app may keep the InkPresenter proxy alive; it then reports RO_E_CLOSED.
    if (m_inkPresenterProxy)
    {
        try
        {
            winrt::get_self<::InkPresenter>(m_inkPresenterProxy)->Shutdown();
        }
        catch (...)
        {
        }
    }

    // Ensure that we have torn down our dcomp stuff
    try
    {
        DetachFromVisualLink();
    }
    catch (...)
    {
    }
}

void InkCanvas::OnLoaded(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    // Historically, there has been an issue with the firing of loaded/unloaded.  Although we are working
    // to fix this, we will implement the official workaround here to prevent any timing issues between these
    // changes;
    if (!IsLoaded())
    {
        return;
    }

    // Bracket the whole attach sequence so a throw from any step is still recorded as a failure.
    // attachFailureHr carries the real HRESULT (set in the attach catch below) so a degraded attach is
    // diagnosable from failure telemetry in production, not only from the debugger.
    HRESULT attachFailureHr = E_FAIL;
    InkTelemetry::BeginCanvasInitialization(m_telemetryState);
    auto initializationOutcome = wil::scope_exit([this, &attachFailureHr]()
        {
            InkTelemetry::ReportError(
                InkTelemetry::ErrorCategory::Initialization,
                InkTelemetry::Operation::AttachToCompositor,
                false /* isRecoverable */,
                attachFailureHr,
                &m_telemetryState);

            InkTelemetry::CompleteCanvasInitialization(
                m_telemetryState, InkTelemetry::Result::Failure, CompositorEngineForTelemetry(), attachFailureHr);
        });

    // Make sure the presenter (proxy + OS presenter) exists before we queue any ink-thread work
    // (SetRootVisual below runs against it). Safe here: we are past construction and on the UI thread.
    InkTelemetry::SetCanvasInitializationStage(m_telemetryState, InkTelemetry::InitializationStage::InkPresenter);
    EnsureInkPresenter();

    // Hook up this ink canvas with the DComp tree. Attaching can throw on an OS build that lacks the
    // system-composition splice interop, on a null XamlRoot, or on a transient composition/device
    // failure; contain it here and detach so the canvas renders no ink instead of throwing out of
    // Loaded and tearing down the app.
    InkTelemetry::SetCanvasInitializationStage(m_telemetryState, InkTelemetry::InitializationStage::VisualLink);
    try
    {
        AttachToVisualLink();
    }
    catch (winrt::hresult_error const& e)
    {
        // Record the real HRESULT for the failure telemetry (scope_exit above) so the degraded attach is
        // diagnosable in production; also surface it to the debugger in dev without paying the cost in release.
        attachFailureHr = e.code();
        if (IsDebuggerPresent())
        {
            wchar_t message[160];
            swprintf_s(
                message,
                L"InkCanvas: attach to the composition tree failed (hr=0x%08X); rendering no ink.\n",
                static_cast<unsigned int>(e.code()));
            OutputDebugStringW(message);
        }

        DetachFromVisualLink();
        return;
    }

    // The composition target maintains position/clipping for our visual, but the presenter
    // does not see size changes, so explicitly update the presenter size when the rasterization
    // scale, actual size or scale transform changes.

    // Previously we used get_weak() here, but we found the potential to hit a
    // C++/WinRT refcounting problem (cppwinrt #1431) where, for composed/aggregated
    // objects, the projected get_weak() can over-release the outer object. make_weak()
    // on the projected type routes the weak reference through the outer object and is safe.
    auto weakThis{ winrt::make_weak(static_cast<winrt::InkCanvas>(*this)) };
    m_xamlRootChangedRevoker = XamlRoot().Changed(winrt::auto_revoke,
        [weakThis](auto const& /*sender*/, auto const& /*args*/)
        {
            if (auto strongThis = weakThis.get())
            {
                // Our Rasterization Scale may have changed: re-size the lifted placement visual to the new
                // physical size (PositionInkVisual), then push the size to the presenter.
                auto self = winrt::get_self<InkCanvas>(strongThis);
                self->PositionInkVisual();
                self->UpdateInkPresenterSize();
            }
        });

    m_sizeChangedRevoker = SizeChanged(winrt::auto_revoke,
        [weakThis](auto const& sender, auto const& /*args*/)
        {
            if (auto strongThis = weakThis.get())
            {
                winrt::get_self<InkCanvas>(strongThis)->UpdateInkPresenterSize();
            }
        });

    // Bug 52084592: Need way to be notified of xaml scale factor changes above an element.
    //
    // There doesn't appear to be an event that we can listen to to know when the scale factor for the canvas has
    // changed.  This is required, because the Ink Canvas uses this scale factor to configure the Ink Presenter
    // size in physical pixels.  Note: this is the accumulated scale from the root, not just the scale on the Ink
    // canvas.
    //
    // When we know what event to be listening for, add it here.

    // Both compositor paths host the ink visual in the lifted XAML tree, which positions/clips/
    // scrolls it natively; the presenter still needs its size in physical pixels though.
    InkTelemetry::SetCanvasInitializationStage(m_telemetryState, InkTelemetry::InitializationStage::PresenterSize);
    UpdateInkPresenterSize();

    initializationOutcome.release();
    auto const engine = CompositorEngineForTelemetry();
    InkTelemetry::CompleteCanvasInitialization(m_telemetryState, InkTelemetry::Result::Success, engine);
    ReportUsageTelemetry(engine);
}

// The engine is decided once per process, so this is stable for the lifetime of the canvas. It only
// reads the value cached during the attach fork: this is noexcept and is reached from the failure
// path, where re-entering the compositor query could throw and terminate the process instead of
// surfacing the original initialization failure.
InkTelemetry::CompositorEngine InkCanvas::CompositorEngineForTelemetry() noexcept
{
    return m_telemetryEngine;
}

void InkCanvas::ReportUsageTelemetry(InkTelemetry::CompositorEngine engine) noexcept
{
    if (!m_inkPresenterProxy)
    {
        return;
    }

    // Reading the presenter and subscribing are cross-ABI calls that can fail. Telemetry must never
    // be the reason the canvas stops working, and this is noexcept, so contain everything here.
    try
    {
        InkTelemetry::ReportCanvasUsage(
            m_telemetryState,
            engine,
            static_cast<uint32_t>(m_inkPresenterProxy.InputDeviceTypes()),
            static_cast<uint32_t>(m_inkPresenterProxy.HighContrastAdjustment()));

        SubscribeToStrokeTelemetry();
    }
    catch (...)
    {
    }
}

// Counts only: the handlers never look at stroke geometry, and the totals are emitted once in the
// session summary rather than as an event per stroke.
void InkCanvas::SubscribeToStrokeTelemetry() noexcept
{
    if (m_strokesCollectedTelemetryRevoker || !m_inkPresenterProxy)
    {
        return;
    }

    // InkCanvas is unsealed, so route the weak reference through the outer object (cppwinrt #1431),
    // exactly as the other subscriptions in this file do.
    auto weakThis{ winrt::make_weak(static_cast<winrt::InkCanvas>(*this)) };

    m_strokesCollectedTelemetryRevoker = m_inkPresenterProxy.StrokesCollected(
        winrt::auto_revoke,
        [weakThis](auto const&, winrt::InkStrokesCollectedEventArgs const& args)
        {
            try
            {
                if (auto strongThis = weakThis.get())
                {
                    auto const strokes = args.Strokes();
                    InkTelemetry::RecordStrokesCollected(
                        winrt::get_self<InkCanvas>(strongThis)->m_telemetryState, strokes ? strokes.Size() : 0);
                }
            }
            catch (...)
            {
            }
        });

    m_strokesErasedTelemetryRevoker = m_inkPresenterProxy.StrokesErased(
        winrt::auto_revoke,
        [weakThis](auto const&, winrt::InkStrokesErasedEventArgs const& args)
        {
            try
            {
                if (auto strongThis = weakThis.get())
                {
                    auto const strokes = args.Strokes();
                    InkTelemetry::RecordStrokesErased(
                        winrt::get_self<InkCanvas>(strongThis)->m_telemetryState, strokes ? strokes.Size() : 0);
                }
            }
            catch (...)
            {
            }
        });
}

void InkCanvas::OnUnloaded(winrt::IInspectable const& sender, winrt::RoutedEventArgs const& args)
{
    // Historically, there has been an issue with the firing of loaded/unloaded.  Although we are working
    // to fix this, we will implement the official workaround here to prevent any timing issues between these
    // changes;
    if (this->IsLoaded())
    {
        return;
    }

    m_xamlRootChangedRevoker.revoke();
    m_sizeChangedRevoker.revoke();
    m_layoutUpdatedRevoker.revoke();

    // Flush the roll-up here rather than relying on ~InkCanvas: closing the window tears the process
    // down without destructing the tree, so the destructor is not a reliable emit point. The state's
    // summaryReported flag keeps this to one event if the destructor does run later.
    try
    {
        InkTelemetry::ReportCanvasSessionSummary(m_telemetryState, CompositorEngineForTelemetry());
    }
    catch (...)
    {
    }

    DetachFromVisualLink();
}

winrt::AutomationPeer InkCanvas::OnCreateAutomationPeer()
{
    return winrt::make<InkCanvasAutomationPeer>(*this);
}

muxc::InkPresenter InkCanvas::InkPresenter()
{
    EnsureInkPresenter();
    return m_inkPresenterProxy;
}

// Creates the marshaling proxy and kicks off creation of the OS presenter on the ink thread. The
// proxy owns the OS presenter and the ink-thread work queue; InkCanvas just hands it the shared ink
// host + this control's UI dispatcher. Idempotent and lazy: called from InkPresenter() (first app
// access) and from OnLoaded (before any ink-thread work is queued). Not called from the constructor
// because building the proxy needs *this, which is unsafe before construction completes.
void InkCanvas::EnsureInkPresenter()
{
    if (m_inkPresenterProxy)
    {
        return;
    }

    // Ensure the shared per-thread ink host (and its dedicated ink thread) exists; the proxy needs
    // it at construction to create and service the OS presenter.
    if (!m_threadData->m_inkHost)
    {
        winrt::check_hresult(CoCreateInstance(__uuidof(InkDesktopHost), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(m_threadData->m_inkHost.put())));
    }

    // Construct the proxy with the ink host and this control's UI-thread dispatcher (captured here,
    // on the UI thread), then start OS-presenter creation on the ink thread. Start() takes a self
    // weak-ref, which is only safe post-construction - hence it is not done in the proxy's ctor.
    m_inkPresenterProxy = winrt::make<::InkPresenter>(m_threadData->m_inkHost, m_threadData->m_inkThreadId, DispatcherQueue());
    winrt::get_self<::InkPresenter>(m_inkPresenterProxy)->Start();
}

void InkCanvas::UpdateInkPresenterSize()
{
    // Push the new size onto the OS presenter (on the ink thread) through the proxy.
    // The proxy's queue no-ops if the OS presenter has not been created yet.
    if (!m_inkPresenterProxy)
    {
        return;
    }

    // Local DIPs, not root coordinates: the ink visual sits under the canvas's placement visual, so
    // XAML already applies any RenderTransform. Transforming here would double-apply it, and for a
    // rotation the axis-aligned bounds would hand the presenter swapped extents.
    float width = static_cast<float>(ActualWidth());
    float height = static_cast<float>(ActualHeight());

    // On the lifted-compositor path the ink is hosted through a ContentExternalOutputLink whose
    // PlacementVisual is sized in physical (output) pixels (see PositionInkVisual). The OS presenter
    // must match that space or pen input is clipped on the right/bottom at rasterization scales above
    // 100%. Stroke geometry is still in DIPs: the OS ink host applies the window DPI itself, so the ink
    // root must NOT be scaled here as well (doing so double-scales rendering and shrinks input
    // coordinates by the scale). The system-compositor path authors in DIPs, so it stays unscaled.
    if (m_systemVisualLink)
    {
        if (auto xamlRoot = XamlRoot())
        {
            const float scale = static_cast<float>(xamlRoot.RasterizationScale());
            width *= scale;
            height *= scale;
        }
    }

    winrt::get_self<::InkPresenter>(m_inkPresenterProxy)->QueueInkPresenterWorkItem(
        [width, height](inking::InkPresenter const& presenter)
        {
            presenter.as<IInkPresenterDesktop>()->SetSize(width, height);
        });
}

void InkCanvas::AttachToVisualLink()
{
    // Verify that we are still attached to the same hwnd.  If the application moves an ink canvas from one
    // window to another, we will need to detach and reattach to a new visual link.
    HWND hostHwnd = NULL;
    auto xamlRoot = this->XamlRoot();
    if (!xamlRoot)
    {
        throw winrt::hresult_error(E_UNEXPECTED);
    }

    winrt::com_ptr<IXamlRootNative> xamlRootNative = xamlRoot.as<IXamlRootNative>();
    winrt::check_hresult(xamlRootNative->get_HostWindow(&hostHwnd));

    // Our target is good, we can continue to use it. Compare the XamlRoot too: a canvas re-parented to
    // another island in the same window keeps the HWND but needs a new link.
    if (hostHwnd == m_hostHwnd && m_hostXamlRoot.get() == xamlRoot)
    {
        return;
    }

    // Our current target is stale so detach from it
    if (m_hostHwnd)
    {
        DetachFromVisualLink();
    }

    m_hostHwnd = hostHwnd;
    m_hostXamlRoot = winrt::make_weak(xamlRoot);

    // Fork on the compositor engine (IsSystemCompositor detects it via GetForSystemEngine). Each path creates the
    // ink root on one device, hands DirectInk that same device, and commits it only through that device's
    // InkCommitScheduler:
    //   system: XAML's own composition device (AttachToSystemCompositorOnXamlDevice), as UWP does. Fallbacks
    //           (AttachToFallbackCompositor): the splice (private device under a MUC visual through
    //           IExpCompositorInterop2), used if the runtime does not expose the system twins of XAML's compositor
    //           and visuals, or later, from OnXamlDeviceBindFailed, if DirectInk rejects XAML's device; then the
    //           lifted path, which also works on a system-backed compositor.
    //   lifted: the private dcomp.dll device bridged in through ContentExternalOutputLink.
    const bool isSystemCompositor = IsSystemCompositor();

    // Cache it here, where a throw is still allowed to propagate, so the noexcept telemetry accessor
    // never has to ask again.
    m_telemetryEngine = isSystemCompositor
        ? InkTelemetry::CompositorEngine::System
        : InkTelemetry::CompositorEngine::Lifted;

    if (isSystemCompositor && TryAttach(&InkCanvas::AttachToSystemCompositorOnXamlDevice))
    {
        return;
    }
    AttachToFallbackCompositor(isSystemCompositor);
}

// Runs one attach path; on failure undoes the partial attach (restoring the host identity, which
// DetachFromVisualLink clears) so the caller can try the next path.
bool InkCanvas::TryAttach(void (InkCanvas::*attach)())
{
    const HWND hostHwnd = m_hostHwnd;
    const auto hostXamlRoot = m_hostXamlRoot;
    try
    {
        (this->*attach)();
        return true;
    }
    catch (winrt::hresult_error const& e)
    {
        InkTelemetry::ReportError(
            InkTelemetry::ErrorCategory::Initialization,
            InkTelemetry::Operation::AttachToCompositor,
            true /* isRecoverable */,
            e.code(),
            &m_telemetryState);

        DetachFromVisualLink();
        m_hostHwnd = hostHwnd;
        m_hostXamlRoot = hostXamlRoot;
        return false;
    }
}

// The attach paths after XAML's device: the splice on a system compositor, then the lifted path (which also
// works on a system-backed compositor, so ink still renders). Throws if the last one fails.
void InkCanvas::AttachToFallbackCompositor(bool isSystemCompositor)
{
    if (isSystemCompositor)
    {
        if (TryAttach(&InkCanvas::AttachToSystemCompositorSplice))
        {
            return;
        }
        m_telemetryEngine = InkTelemetry::CompositorEngine::Lifted;
    }

    AttachToLiftedCompositor();
}

// UI thread. DirectInk rejected XAML's device or the ink root in the queued bind of
// AttachToSystemCompositorOnXamlDevice. Falls back as a synchronous rejection would have.
void InkCanvas::OnXamlDeviceBindFailed(HRESULT hr, uint64_t attachGeneration)
{
    if (attachGeneration != m_attachGeneration)
    {
        // The canvas detached (Unloaded, moved to another window, destroyed) after that bind was queued; a later
        // attach, if any, queued its own bind.
        return;
    }

    InkTelemetry::ReportError(
        InkTelemetry::ErrorCategory::Initialization,
        InkTelemetry::Operation::AttachToCompositor,
        true /* isRecoverable */,
        hr,
        &m_telemetryState);

    const HWND hostHwnd = m_hostHwnd;
    const auto hostXamlRoot = m_hostXamlRoot;
    DetachFromVisualLink();
    m_hostHwnd = hostHwnd;
    m_hostXamlRoot = hostXamlRoot;
    try
    {
        AttachToFallbackCompositor(true /* isSystemCompositor */);
        // Re-apply the presenter size for the new path: the lifted path sizes it in physical pixels.
        UpdateInkPresenterSize();
    }
    catch (winrt::hresult_error const& e)
    {
        InkTelemetry::ReportError(
            InkTelemetry::ErrorCategory::Initialization,
            InkTelemetry::Operation::AttachToCompositor,
            false /* isRecoverable */,
            e.code(),
            &m_telemetryState);
        DetachFromVisualLink();
    }
}

std::shared_ptr<InkCommitScheduler> InkCanvas::EnsurePrivateDeviceCommitScheduler()
{
    auto& threadData = *m_threadData;
    if (!threadData.m_compositionDevice)
    {
        if (!threadData.m_hmodDComp)
        {
            threadData.m_hmodDComp.reset(::LoadLibraryExW(L"dcomp.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32));
            if (!threadData.m_hmodDComp)
            {
                winrt::throw_hresult(HRESULT_FROM_WIN32(GetLastError()));
            }
        }
        typedef HRESULT(__stdcall* DCompositionCreateDevice3fn)(IUnknown*, REFIID, void** dcompositionDevice);
        auto createDevice = reinterpret_cast<DCompositionCreateDevice3fn>(::GetProcAddress(threadData.m_hmodDComp.get(), "DCompositionCreateDevice3"));
        if (!createDevice)
        {
            winrt::throw_hresult(HRESULT_FROM_WIN32(GetLastError()));
        }
        // A DCompositionCreateDevice3 device is a desktop device, so it also provides the
        // IDCompositionDesktopDevicePartner3 batch ids DirectInk needs.
        winrt::check_hresult(createDevice(nullptr, IID_PPV_ARGS(threadData.m_compositionDevice.put())));
    }

    if (!threadData.m_privateDeviceCommitScheduler)
    {
        winrt::com_ptr<IDCompositionDevice2> privateDevice;
        privateDevice.copy_from(threadData.m_compositionDevice.get());
        threadData.m_privateDeviceCommitScheduler = InkCommitScheduler::Create(
            InkCommitScheduler::HostDevice::PrivateDevice, privateDevice, DispatcherQueue());
    }
    return threadData.m_privateDeviceCommitScheduler;
}

std::shared_ptr<InkCommitScheduler> InkCanvas::EnsureXamlDeviceCommitScheduler(winrt::com_ptr<IDCompositionDevice2> const& xamlDevice)
{
    auto& scheduler = m_threadData->m_xamlDeviceCommitScheduler;
    if (scheduler && scheduler->Device() != xamlDevice.get())
    {
        // XAML's compositor was replaced (for example after a device loss); the old scheduler's device is gone.
        scheduler->Close();
        scheduler = nullptr;
    }
    if (!scheduler)
    {
        scheduler = InkCommitScheduler::Create(InkCommitScheduler::HostDevice::XamlDevice, xamlDevice, DispatcherQueue());
    }
    return scheduler;
}

// Creates this canvas's ink visual on the private DComp device and queues its bind to the OS presenter on the ink
// thread with that device and its scheduler. The caller roots the visual under its compositor-specific target.
void InkCanvas::AttachPrivateInkVisualToPresenter()
{
    m_isDetached.store(false, std::memory_order_release);
    m_commitScheduler = EnsurePrivateDeviceCommitScheduler();
    winrt::check_hresult(m_threadData->m_compositionDevice->CreateVisual(m_inkRootVisual.put()));
    winrt::get_self<::InkPresenter>(m_inkPresenterProxy)->BindRootVisual(m_inkRootVisual, m_commitScheduler);
}

// Roots the ink visual under the given target. Shared by the private-device paths.
void InkCanvas::SetInkRootVisual(IDCompositionTarget* target)
{
    winrt::check_hresult(target->SetRoot(m_inkRootVisual.get()));
}

// System compositor path, the UWP model: the ink root lives on XAML's own composition device. On the system
// engine a MUC visual is backed by a system (Windows.UI.Composition) visual, and the system compositor is also
// the DirectComposition device XAML commits each frame (in dcomp.dll they are one object: UWP XAML obtains its
// compositor by QI'ing its DComp device, DCompTreeHost.cpp). So the ink root is a DComp visual created on the
// system compositor-as-device and inserted under the system visual behind a MUC container, and that same device
// is handed to DirectInk. A system ContainerVisual is not an IDCompositionVisual2, but a DComp visual is a system
// IVisual, so it can be a child of one (UWP's DCompVisual::InsertWinRTChildAtTop bridges the other direction).
// Every DirectInk edit of the root - including EndDry's removal of the wet stroke - then lands in the batch XAML
// commits with the app's own content, so the wet-to-dry handoff is atomic, as in UWP. Throws if the runtime does
// not expose the system objects (the caller falls back to the splice); DirectInk rejecting them is reported later,
// on the UI thread, through OnXamlDeviceBindFailed, which falls back the same way.
void InkCanvas::AttachToSystemCompositorOnXamlDevice()
{
    using winrt::Microsoft::UI::Composition::CompositionEngine;

    auto compositor = winrt::CompositionTarget::GetCompositorForCurrentThread();

    auto systemCompositor = CompositionEngine::GetForSystemEngine(compositor);
    if (!systemCompositor)
    {
        throw winrt::hresult_error(E_NOINTERFACE, L"No system compositor behind the XAML compositor.");
    }
    auto xamlDevice = systemCompositor.try_as<IDCompositionDevice2>();
    if (!xamlDevice)
    {
        throw winrt::hresult_error(E_NOINTERFACE, L"The system compositor is not an IDCompositionDevice2.");
    }

    auto container = compositor.CreateContainerVisual();
    auto systemContainer = CompositionEngine::GetForSystemEngine(container).try_as<winrt::Windows::UI::Composition::ContainerVisual>();
    if (!systemContainer)
    {
        throw winrt::hresult_error(E_NOINTERFACE, L"No system container visual behind the MUC container.");
    }

    m_isDetached.store(false, std::memory_order_release);
    winrt::check_hresult(xamlDevice->CreateVisual(m_inkRootVisual.put()));
    auto systemInkRoot = m_inkRootVisual.try_as<winrt::Windows::UI::Composition::Visual>();
    if (!systemInkRoot)
    {
        throw winrt::hresult_error(E_NOINTERFACE, L"The DComp ink root is not a system visual.");
    }
    systemContainer.Children().InsertAtTop(systemInkRoot);
    m_systemXamlContainer = container;
    m_commitScheduler = EnsureXamlDeviceCommitScheduler(xamlDevice);

    // Queue the bind; never block the UI thread on the shared ink thread. A rejected device or visual comes back
    // through OnXamlDeviceBindFailed, which falls back to the splice. Until the bind runs the ink root is an empty
    // visual. The bind's structural commit request and every later one are committed by XAML's frame, never ahead
    // of it.
    winrt::get_self<::InkPresenter>(m_inkPresenterProxy)->BindRootVisual(m_inkRootVisual, m_commitScheduler,
        [weakThis = winrt::make_weak(static_cast<winrt::InkCanvas>(*this)), attachGeneration = m_attachGeneration](HRESULT hr)
        {
            if (auto strongThis = weakThis.get())
            {
                winrt::get_self<InkCanvas>(strongThis)->OnXamlDeviceBindFailed(hr, attachGeneration);
            }
        });

    winrt::ElementCompositionPreview::SetElementChildVisual(*this, container);
}

// System compositor fallback: splices a private-device ink visual directly under a lifted MUC visual via
// IExpCompositorInterop2::CreateDCompVisualUnderMUCVisual, so XAML natively clips/scrolls/z-orders it. The
// private device is presented separately from XAML's, so it is committed through the deferring scheduler.
void InkCanvas::AttachToSystemCompositorSplice()
{
    // Create the ink visual and bind it to the presenter before the compositor-specific splice.
    AttachPrivateInkVisualToPresenter();

    auto compositor = winrt::CompositionTarget::GetCompositorForCurrentThread();

    winrt::com_ptr<ABI::Microsoft::UI::Composition::Experimental::IExpCompositorInterop2> interop;
    const HRESULT interopHr = winrt::get_unknown(compositor)->QueryInterface(IID_PPV_ARGS(interop.put()));
    if (FAILED(interopHr))
    {
        throw winrt::hresult_error(interopHr, L"The compositor does not expose IExpCompositorInterop2.");
    }

    auto mucRootVisual = compositor.CreateContainerVisual();
    auto desktopDevice = m_threadData->m_compositionDevice;

    // Get the MUC visual's IVisual interface pointer through the projection: up-cast to Visual (whose
    // default interface is IVisual) and take its ABI pointer. The projected ContainerVisual's own default
    // ABI interface is IContainerVisual, which is why we up-cast to Visual first. Doing it through the
    // projection avoids a compile-time dependency on the internal ABI composition header; the pointer is
    // forwarded unchanged to the interop (as ABI IVisual* with the package header, IUnknown* without it).
    auto parentVisual = mucRootVisual.as<winrt::Microsoft::UI::Composition::Visual>();
    auto parentAbi = winrt::get_abi(parentVisual);

    // m_systemDCompTarget roots the ink visual under the MUC visual and must outlive this call; it
    // is released in DetachFromVisualLink.
    winrt::check_hresult(interop->CreateDCompVisualUnderMUCVisual(
#if __has_include(<Microsoft.UI.Composition.Experimental.Interop.h>)
        reinterpret_cast<ABI::Microsoft::UI::Composition::IVisual*>(parentAbi),
#else
        reinterpret_cast<::IUnknown*>(parentAbi),
#endif
        desktopDevice.get(),
        m_systemDCompTarget.put()));
    SetInkRootVisual(m_systemDCompTarget.get());
    m_commitScheduler->RequestStructuralCommit();

    winrt::ElementCompositionPreview::SetElementChildVisual(*this, mucRootVisual);
}

// Lifted compositor path: ContentExternalOutputLink produces a lifted PlacementVisual (backed by a
// system proxy visual) parented into the XAML tree, so lifted XAML clips/scrolls/z-orders the ink. The ink
// root is on the private device, committed through the deferring scheduler.
void InkCanvas::AttachToLiftedCompositor()
{
    // Create the ink visual and bind it to the presenter before the compositor-specific bridge.
    AttachPrivateInkVisualToPresenter();

    // A new link means a fresh, unsized PlacementVisual, so drop the cached size to force PositionInkVisual to re-apply.
    m_lastPlacementWidth = -1;
    m_lastPlacementHeight = -1;

    // Keep the lifted PlacementVisual sized to the control as layout changes so it has a hit-test area.
    // make_weak on the projected type, as in OnLoaded: get_weak() can over-release a derived (composed) canvas.
    m_layoutUpdatedRevoker = LayoutUpdated(winrt::auto_revoke,
        [weakThis = winrt::make_weak(static_cast<winrt::InkCanvas>(*this))](auto const& /*sender*/, auto const& /*args*/)
        {
            if (auto strongThis = weakThis.get())
            {
                winrt::get_self<InkCanvas>(strongThis)->PositionInkVisual();
            }
        });

    auto compositor = winrt::CompositionTarget::GetCompositorForCurrentThread();

    m_systemVisualLink = ContentExternalLinkHelper::OutputLink::Create(compositor);
    m_systemVisualLink.IsAboveContent(true);

    winrt::com_ptr<IDCompositionTarget> target = m_systemVisualLink.DCompTarget();
    SetInkRootVisual(target.get());

    m_commitScheduler->RequestStructuralCommit();
    winrt::ElementCompositionPreview::SetElementChildVisual(*this, m_systemVisualLink.PlacementVisual());
    PositionInkVisual();
}

void InkCanvas::DetachFromVisualLink()
{
    m_isDetached.store(true, std::memory_order_release);
    // A bind failure reported after this belongs to a superseded attach.
    ++m_attachGeneration;

    // Unbind the visual from the presenter on the ink thread so the OS stops rendering into (and
    // holding) a visual that is about to leave the tree. Queued work is FIFO, so a later re-attach's
    // bind always wins; after Shutdown the queue no-ops.
    if (m_inkRootVisual && m_inkPresenterProxy)
    {
        try
        {
            winrt::get_self<::InkPresenter>(m_inkPresenterProxy)->UnbindRootVisual();
        }
        catch (winrt::hresult_error const&)
        {
            // QueueWorkItem fails once the ink host has shut down; there is no ink thread left to unbind on.
        }
    }

    // Only a canvas that attached has a child visual to clear. A canvas that was never loaded (e.g. on an unselected
    // tab) is destroyed during app shutdown, where SetElementChildVisual can throw.
    // Contained here so every caller (TryAttach's fallback chain, the destructor) still resets the members below.
    if (m_systemDCompTarget || m_systemVisualLink || m_systemXamlContainer || m_inkRootVisual)
    {
        try
        {
            winrt::ElementCompositionPreview::SetElementChildVisual(*this, nullptr);
        }
        catch (winrt::hresult_error const&)
        {
        }
    }

    auto scheduler = std::move(m_commitScheduler);
    m_systemDCompTarget = nullptr;
    m_systemVisualLink = nullptr;
    m_systemXamlContainer = nullptr;
    m_inkRootVisual = nullptr;
    m_hostHwnd = NULL;
    m_hostXamlRoot = nullptr;

    // Releasing the target / link removes the ink from the private device's tree; that becomes visible on the
    // device's next commit. (On the XAML-device path, XAML's frame commits the removed child visual.)
    if (scheduler)
    {
        scheduler->RequestStructuralCommit();
    }
}

// Compositor-engine detection: true when the process runs on the system composition engine.
// CompositionEngine::GetForSystemEngine returns a non-null system object only on a system-backed
// compositor, so it selects the system paths (AttachToSystemCompositorOnXamlDevice, then the splice) over the lifted
// ContentExternalOutputLink path (AttachToLiftedCompositor). Probed once per UI thread on first use
// (each thread has its own compositor), so every InkCanvas on the thread agrees.
bool InkCanvas::IsSystemCompositor()
{
    if (!m_threadData->m_isSystemCompositor)
    {
        m_threadData->m_isSystemCompositor = [] {
            // CompositionEngine is not activatable on every OS build; there GetForSystemEngine throws
            // CLASS_E_CLASSNOTAVAILABLE, and the lifted path still renders ink.
            try
            {
                auto compositor = winrt::CompositionTarget::GetCompositorForCurrentThread();
                // GetForSystemEngine takes any composition object (IInspectable); pass the compositor
                // directly rather than allocating a throwaway visual just to probe the engine.
                // CompositionEngine lives in the Microsoft.UI.Composition namespace (it was promoted out of
                // the Experimental namespace in the InteractiveExperiences transport), so reference it there.
                return winrt::Microsoft::UI::Composition::CompositionEngine::GetForSystemEngine(compositor) != nullptr;
            }
            catch (winrt::hresult_error const&)
            {
                return false;
            }
        }();
    }
    return *m_threadData->m_isSystemCompositor;
}

// Sizes the lifted PlacementVisual to the control's physical-pixel bounds so it has a hit-test area
// for pen input. Runs on the lifted path only; the system path leaves m_systemVisualLink null.
void InkCanvas::PositionInkVisual()
{
    if (!m_systemVisualLink)
    {
        return;
    }

    auto xamlRoot = XamlRoot();
    if (!xamlRoot)
    {
        return;
    }

    // Physical-pixel size of the control (layout size scaled by the accumulated rasterization scale).
    const float rootScale = static_cast<float>(xamlRoot.RasterizationScale());
    const float width = static_cast<float>(ActualWidth()) * rootScale;
    const float height = static_cast<float>(ActualHeight()) * rootScale;

    // LayoutUpdated fires on every layout pass in the tree; only touch the composition visual and the
    // ink thread when the physical size actually changed, so animations/resize don't post per-frame work.
    if (width == m_lastPlacementWidth && height == m_lastPlacementHeight)
    {
        return;
    }
    m_lastPlacementWidth = width;
    m_lastPlacementHeight = height;

    // ActualWidth/Height are never negative, so always size; a collapse to 0 clears the hit-test
    // area instead of leaving the previous non-zero size stale.
    m_systemVisualLink.PlacementVisual().Size({ width, height });

    UpdateInkPresenterSize();
}



