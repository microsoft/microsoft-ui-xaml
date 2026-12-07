// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "pch.h"
#include "common.h"
#include "InkStrokesCollectedEventArgs.g.h"
#include "InkStrokesErasedEventArgs.g.h"
#include "InkStrokeContainer.g.h"
#include "InkInputProcessingConfiguration.g.h"
#include "InkInputConfiguration.g.h"
#include "InkStrokeInput.g.h"
#include "InkUnprocessedInput.g.h"
#include "InkSynchronizer.g.h"
#include "CoreWetStrokeUpdateSource.g.h"
#include "InkPresenterRuler.g.h"
#include "InkPresenterProtractor.g.h"
#include "InkPresenter.g.h"
#include <windows.ui.input.inking.h>
#include <inkpresenterdesktop.h>
#include <dcomp.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.Inking.Core.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <atomic>
#include "InkCommitScheduler.h"
#include <functional>
#include <mutex>
#include <optional>
#include <vector>

// The OS Windows.UI.Input.Inking types and the MUXC types are both folded into winrt::,
// and several names collide (InkPresenter, InkStrokesCollectedEventArgs,
// InkStrokesErasedEventArgs exist in both). Alias the two namespaces so every use is
// unambiguous: 'inking' for the OS types, 'muxc' for our projected types.
namespace inking = winrt::Windows::UI::Input::Inking;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;

// Marshals a work item onto the ink host thread through the owning InkPresenter proxy, passing the
// OS presenter to the lambda. No-op if the proxy has already been destroyed. The child proxies
// (InkStrokeContainer / InkInputProcessingConfiguration / InkInputConfiguration) call these instead
// of reaching into the proxy's work queue directly; the queue lives on the InkPresenter proxy, which
// is the sole owner of the thread-affine OS presenter and the ink host reference.
void RunOnInkHostThread(winrt::weak_ref<muxc::InkPresenter> const& presenter, std::function<void(inking::InkPresenter const&)> workItem);
// Synchronous marshal onto the ink host thread. A work-item failure is rethrown on the calling thread,
// so ink-thread errors reach the app rather than being reported as a default-constructed result.
// pumpMessages uses a COM-pumping wait (COWAIT_DISPATCH_CALLS) instead of a plain blocking wait -
// required for OLE-clipboard work that can call back into the UI-thread clipboard owner while this wait
// is in progress; a non-pumping wait would deadlock. Pass false for ordinary getters.
void RunOnInkHostThreadSync(winrt::weak_ref<muxc::InkPresenter> const& presenter, std::function<void(inking::InkPresenter const&)> workItem, bool pumpMessages);

// Snapshot of the InkStroke objects handed to InkPresenter.StrokesCollected. InkStroke is
// agile, so the strokes are copied on the ink thread and this args object is re-raised on
// the UI thread.
class InkStrokesCollectedEventArgs :
    public winrt::implementation::InkStrokesCollectedEventArgsT<InkStrokesCollectedEventArgs>
{
public:
    InkStrokesCollectedEventArgs(winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> const& strokes)
        : m_strokes(strokes) {}

    winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> Strokes() const noexcept { return m_strokes; }

private:
    winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> m_strokes{ nullptr };
};

// Snapshot of the InkStroke objects handed to InkPresenter.StrokesErased.
class InkStrokesErasedEventArgs :
    public winrt::implementation::InkStrokesErasedEventArgsT<InkStrokesErasedEventArgs>
{
public:
    InkStrokesErasedEventArgs(winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> const& strokes)
        : m_strokes(strokes) {}

    winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> Strokes() const noexcept { return m_strokes; }

private:
    winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> m_strokes{ nullptr };
};

// Mirror of Windows.UI.Input.Inking.InkStrokeContainer. Two modes:
//  - Attached: fronts the OS container of one or more InkPresenters (more than one when the app assigns the same
//    container to several presenters). The OS container is thread-affine to the ink thread, so each operation
//    marshals there through the first owner that is still alive.
//  - Stand-alone: created by the app (default constructor) or detached from its presenter by
//    InkPresenter.StrokeContainer = other. Fronts its own OS container, called directly on the calling thread.
// InkStroke and InkRecognitionResult are agile, so they cross between threads safely.
class InkStrokeContainer :
    public winrt::implementation::InkStrokeContainerT<InkStrokeContainer>
{
public:
    InkStrokeContainer();
    InkStrokeContainer(muxc::InkPresenter const& owner);

    void Clear();
    winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> GetStrokes();
    void AddStroke(inking::InkStroke const& stroke);
    void AddStrokes(winrt::Windows::Foundation::Collections::IIterable<inking::InkStroke> const& strokes);
    winrt::Windows::Foundation::IAsyncOperationWithProgress<uint32_t, uint32_t> SaveAsync(winrt::Windows::Storage::Streams::IOutputStream outputStream);
    winrt::Windows::Foundation::IAsyncOperationWithProgress<uint32_t, uint32_t> SaveAsync(winrt::Windows::Storage::Streams::IOutputStream outputStream, inking::InkPersistenceFormat inkPersistenceFormat);
    winrt::Windows::Foundation::IAsyncActionWithProgress<uint64_t> LoadAsync(winrt::Windows::Storage::Streams::IInputStream inputStream);
    winrt::Windows::Foundation::Collections::IVectorView<inking::InkRecognitionResult> GetRecognitionResults();
    void UpdateRecognitionResults(winrt::Windows::Foundation::Collections::IVectorView<inking::InkRecognitionResult> const& recognitionResults);
    inking::InkStroke GetStrokeById(uint32_t id);
    winrt::Windows::Foundation::Rect DeleteSelected();
    winrt::Windows::Foundation::Rect MoveSelected(winrt::Windows::Foundation::Point const& translation);
    winrt::Windows::Foundation::Rect SelectWithLine(winrt::Windows::Foundation::Point const& from, winrt::Windows::Foundation::Point const& to);
    winrt::Windows::Foundation::Rect SelectWithPolyLine(winrt::Windows::Foundation::Collections::IIterable<winrt::Windows::Foundation::Point> const& points);
    winrt::Windows::Foundation::Rect BoundingRect();
    void CopySelectedToClipboard();
    winrt::Windows::Foundation::Rect PasteFromClipboard(winrt::Windows::Foundation::Point const& position);
    bool CanPasteFromClipboard();

    // Internal (not on the winmd surface); used by InkPresenter's StrokeContainer setter.
    // The first owning presenter that is still alive and not shut down, or null (stand-alone, or every owner is gone).
    muxc::InkPresenter GetOwner() const;
    // True if no live presenter other than 'presenter' owns this container.
    bool IsSoleOwner(muxc::InkPresenter const& presenter) const;
    // The stand-alone OS container (not marshalable: use it on the thread that created it); null when attached.
    inking::InkStrokeContainer GetStandaloneContainer() const;
    // Attaches to 'presenter' (drops the stand-alone container) / adds a further sharing presenter.
    void AddOwner(muxc::InkPresenter const& presenter);
    // Detaches from 'presenter'. If 'standalone' is non-null the container switches to stand-alone mode on it.
    void RemoveOwner(muxc::InkPresenter const& presenter, inking::InkStrokeContainer const& standalone);

private:
    struct Target
    {
        muxc::InkPresenter owner{ nullptr };
        inking::InkStrokeContainer standalone{ nullptr };
    };
    Target GetTarget() const;

    // Runs 'fn' against the OS container and waits: on the owner's ink thread, or inline for stand-alone.
    void Invoke(std::function<void(inking::InkStrokeContainer const&)> const& fn, bool pumpMessages);
    // Fire-and-forget on the ink thread when attached; inline when stand-alone.
    void Post(std::function<void(inking::InkStrokeContainer const&)> fn);

    winrt::Windows::Foundation::IAsyncOperationWithProgress<uint32_t, uint32_t> SaveCoreAsync(
        winrt::Windows::Storage::Streams::IOutputStream outputStream,
        std::optional<inking::InkPersistenceFormat> format);
    // Clones of the stand-alone container's strokes; RO_E_CLOSED if there is none.
    winrt::Windows::Foundation::Collections::IVector<inking::InkStroke> CloneStandaloneStrokes() const;

    mutable std::mutex m_lock;
    std::vector<winrt::weak_ref<muxc::InkPresenter>> m_owners;
    inking::InkStrokeContainer m_standalone{ nullptr };
};

// Manipulable subset of Windows.UI.Input.Inking.InkInputProcessingConfiguration. The mode
// is cached on the UI thread and marshaled to the ink thread on set.
class InkInputProcessingConfiguration :
    public winrt::implementation::InkInputProcessingConfigurationT<InkInputProcessingConfiguration>
{
public:
    InkInputProcessingConfiguration(muxc::InkPresenter const& owner);

    muxc::InkInputProcessingMode Mode() const noexcept;
    void Mode(muxc::InkInputProcessingMode const& value);

    muxc::InkInputRightDragAction RightDragAction() const noexcept;
    void RightDragAction(muxc::InkInputRightDragAction const& value);

private:
    winrt::weak_ref<muxc::InkPresenter> m_owner{ nullptr };
    muxc::InkInputProcessingMode m_mode{ muxc::InkInputProcessingMode::Inking };
    muxc::InkInputRightDragAction m_rightDragAction{ muxc::InkInputRightDragAction::LeaveUnprocessed };
};

// Manipulable subset of Windows.UI.Input.Inking.InkInputConfiguration. The flags are cached
// on the UI thread and marshaled to the ink thread on set.
class InkInputConfiguration :
    public winrt::implementation::InkInputConfigurationT<InkInputConfiguration>
{
public:
    InkInputConfiguration(muxc::InkPresenter const& owner);

    bool IsPrimaryBarrelButtonInputEnabled() const noexcept;
    void IsPrimaryBarrelButtonInputEnabled(bool value);

    bool IsEraserInputEnabled() const noexcept;
    void IsEraserInputEnabled(bool value);

    bool IsPenHapticFeedbackEnabled() const noexcept;
    void IsPenHapticFeedbackEnabled(bool value);

private:
    winrt::weak_ref<muxc::InkPresenter> m_owner{ nullptr };
    bool m_isPrimaryBarrelButtonInputEnabled{ true };
    bool m_isEraserInputEnabled{ true };
    bool m_isPenHapticFeedbackEnabled{ true };
};

// Mirror of Windows.UI.Input.Inking.InkStrokeInput. Holds the app's handlers; the owning
// InkPresenter proxy subscribes to the OS presenter's InkStrokeInput on the ink thread and calls
// the Raise* helpers (marshaled to the UI thread) to fire these events. Agile (default), so the
// InkPresenter can reach it from the ink thread to raise.
class InkStrokeInput :
    public winrt::implementation::InkStrokeInputT<InkStrokeInput>
{
public:
    using Handler = winrt::Windows::Foundation::TypedEventHandler<muxc::InkStrokeInput, winrt::Windows::UI::Core::PointerEventArgs>;

    winrt::event_token StrokeStarted(Handler const& h) { return m_strokeStarted.add(h); }
    void StrokeStarted(winrt::event_token const& t) noexcept { m_strokeStarted.remove(t); }
    winrt::event_token StrokeContinued(Handler const& h) { return m_strokeContinued.add(h); }
    void StrokeContinued(winrt::event_token const& t) noexcept { m_strokeContinued.remove(t); }
    winrt::event_token StrokeEnded(Handler const& h) { return m_strokeEnded.add(h); }
    void StrokeEnded(winrt::event_token const& t) noexcept { m_strokeEnded.remove(t); }
    winrt::event_token StrokeCanceled(Handler const& h) { return m_strokeCanceled.add(h); }
    void StrokeCanceled(winrt::event_token const& t) noexcept { m_strokeCanceled.remove(t); }

    // Internal (not on the winmd surface): raise helpers called by the InkPresenter proxy.
    void RaiseStrokeStarted(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_strokeStarted(*this, a); }
    void RaiseStrokeContinued(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_strokeContinued(*this, a); }
    void RaiseStrokeEnded(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_strokeEnded(*this, a); }
    void RaiseStrokeCanceled(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_strokeCanceled(*this, a); }

    // Back-pointer to the owning presenter mirror (UWP parity). Weak, so it never keeps the owner
    // alive; returns null once the owner is gone. Set by InkPresenter::Start (post-construction).
    muxc::InkPresenter InkPresenter() { return m_owner.get(); }
    void SetOwner(winrt::weak_ref<muxc::InkPresenter> const& owner) { m_owner = owner; }

private:
    winrt::weak_ref<muxc::InkPresenter> m_owner{ nullptr };
    winrt::event<Handler> m_strokeStarted;
    winrt::event<Handler> m_strokeContinued;
    winrt::event<Handler> m_strokeEnded;
    winrt::event<Handler> m_strokeCanceled;
};

// Mirror of Windows.UI.Input.Inking.InkUnprocessedInput. Same marshaling model as InkStrokeInput.
class InkUnprocessedInput :
    public winrt::implementation::InkUnprocessedInputT<InkUnprocessedInput>
{
public:
    using Handler = winrt::Windows::Foundation::TypedEventHandler<muxc::InkUnprocessedInput, winrt::Windows::UI::Core::PointerEventArgs>;

    winrt::event_token PointerEntered(Handler const& h) { return m_pointerEntered.add(h); }
    void PointerEntered(winrt::event_token const& t) noexcept { m_pointerEntered.remove(t); }
    winrt::event_token PointerHovered(Handler const& h) { return m_pointerHovered.add(h); }
    void PointerHovered(winrt::event_token const& t) noexcept { m_pointerHovered.remove(t); }
    winrt::event_token PointerExited(Handler const& h) { return m_pointerExited.add(h); }
    void PointerExited(winrt::event_token const& t) noexcept { m_pointerExited.remove(t); }
    winrt::event_token PointerPressed(Handler const& h) { return m_pointerPressed.add(h); }
    void PointerPressed(winrt::event_token const& t) noexcept { m_pointerPressed.remove(t); }
    winrt::event_token PointerMoved(Handler const& h) { return m_pointerMoved.add(h); }
    void PointerMoved(winrt::event_token const& t) noexcept { m_pointerMoved.remove(t); }
    winrt::event_token PointerReleased(Handler const& h) { return m_pointerReleased.add(h); }
    void PointerReleased(winrt::event_token const& t) noexcept { m_pointerReleased.remove(t); }
    winrt::event_token PointerLost(Handler const& h) { return m_pointerLost.add(h); }
    void PointerLost(winrt::event_token const& t) noexcept { m_pointerLost.remove(t); }

    // Internal (not on the winmd surface): raise helpers called by the InkPresenter proxy.
    void RaisePointerEntered(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_pointerEntered(*this, a); }
    void RaisePointerHovered(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_pointerHovered(*this, a); }
    void RaisePointerExited(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_pointerExited(*this, a); }
    void RaisePointerPressed(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_pointerPressed(*this, a); }
    void RaisePointerMoved(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_pointerMoved(*this, a); }
    void RaisePointerReleased(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_pointerReleased(*this, a); }
    void RaisePointerLost(winrt::Windows::UI::Core::PointerEventArgs const& a) { m_pointerLost(*this, a); }

    // Back-pointer to the owning presenter mirror (UWP parity). Weak, so it never keeps the owner
    // alive; returns null once the owner is gone. Set by InkPresenter::Start (post-construction).
    muxc::InkPresenter InkPresenter() { return m_owner.get(); }
    void SetOwner(winrt::weak_ref<muxc::InkPresenter> const& owner) { m_owner = owner; }

private:
    winrt::weak_ref<muxc::InkPresenter> m_owner{ nullptr };
    winrt::event<Handler> m_pointerEntered;
    winrt::event<Handler> m_pointerHovered;
    winrt::event<Handler> m_pointerExited;
    winrt::event<Handler> m_pointerPressed;
    winrt::event<Handler> m_pointerMoved;
    winrt::event<Handler> m_pointerReleased;
    winrt::event<Handler> m_pointerLost;
};

// Mirror of Windows.UI.Input.Inking.InkSynchronizer, returned by InkPresenter.ActivateCustomDrying.
// Lets the app render committed ("dry") ink itself: BeginDry hands back the strokes the presenter just
// committed and suppresses the presenter's own dry rendering; EndDry releases the wet-ink layer once
// the app has drawn them. UWP returns the OS InkSynchronizer directly; this mirror exists only because
// that object is thread-affine to the ink thread, so it forwards BeginDry/EndDry through the owning
// InkPresenter proxy's work queue and holds no dry-transaction state of its own. The InkPresenter keeps
// this projected mirror, never the raw OS inking::InkSynchronizer.
class InkSynchronizer :
    public winrt::implementation::InkSynchronizerT<InkSynchronizer>
{
public:
    InkSynchronizer(winrt::weak_ref<muxc::InkPresenter> const& owner) : m_owner(owner) {}

    winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> BeginDry();
    void EndDry();

    // Internal (not on the winmd surface). Injects the OS InkSynchronizer (from the presenter's OS
    // ActivateCustomDrying) into this UI-thread-created proxy. Called on the ink thread, where the OS
    // synchronizer is valid.
    void Initialize(inking::InkSynchronizer const& osSynchronizer) noexcept { m_osSynchronizer = osSynchronizer; }

    // Internal. Hands the thread-affine OS synchronizer to the caller so it can be released on the ink
    // thread at presenter teardown; later BeginDry/EndDry calls then no-op.
    inking::InkSynchronizer DetachOsSynchronizer() noexcept { return std::exchange(m_osSynchronizer, nullptr); }

private:
    winrt::weak_ref<muxc::InkPresenter> m_owner{ nullptr };

    // The OS InkSynchronizer this mirror fronts (from OS ActivateCustomDrying). Thread-affine to the ink
    // thread; only ever touched inside ink-thread work items. Null until custom drying is activated.
    inking::InkSynchronizer m_osSynchronizer{ nullptr };
};

// Mirror of Windows.UI.Input.Inking.Core.CoreWetStrokeUpdateSource, returned by
// CoreWetStrokeUpdateSource.Create(InkPresenter). The OS source only accepts handlers on the thread that
// owns the OS presenter (CCallbackHelper::add_WetStrokeUpdateHandler checks it; RPC_E_WRONG_THREAD
// otherwise), which is the ink thread here. So this mirror subscribes to the OS source once on the ink
// thread and re-raises each event synchronously, with the OS args, inside the OS callback, so app handlers
// can change NewInkPoints / Disposition as in UWP. App handlers attach on any thread (winrt::event is
// thread-safe).
class CoreWetStrokeUpdateSource :
    public winrt::implementation::CoreWetStrokeUpdateSourceT<CoreWetStrokeUpdateSource>
{
public:
    using Handler = winrt::Windows::Foundation::TypedEventHandler<muxc::CoreWetStrokeUpdateSource, inking::Core::CoreWetStrokeUpdateEventArgs>;

    CoreWetStrokeUpdateSource(winrt::weak_ref<muxc::InkPresenter> const& owner) : m_owner(owner) {}

    static muxc::CoreWetStrokeUpdateSource Create(muxc::InkPresenter const& inkPresenter);

    muxc::InkPresenter InkPresenter() { return m_owner.get(); }

    winrt::event_token WetStrokeStarting(Handler const& h) { return m_wetStrokeStarting.add(h); }
    void WetStrokeStarting(winrt::event_token const& t) noexcept { m_wetStrokeStarting.remove(t); }
    winrt::event_token WetStrokeContinuing(Handler const& h) { return m_wetStrokeContinuing.add(h); }
    void WetStrokeContinuing(winrt::event_token const& t) noexcept { m_wetStrokeContinuing.remove(t); }
    winrt::event_token WetStrokeStopping(Handler const& h) { return m_wetStrokeStopping.add(h); }
    void WetStrokeStopping(winrt::event_token const& t) noexcept { m_wetStrokeStopping.remove(t); }
    winrt::event_token WetStrokeCompleted(Handler const& h) { return m_wetStrokeCompleted.add(h); }
    void WetStrokeCompleted(winrt::event_token const& t) noexcept { m_wetStrokeCompleted.remove(t); }
    winrt::event_token WetStrokeCanceled(Handler const& h) { return m_wetStrokeCanceled.add(h); }
    void WetStrokeCanceled(winrt::event_token const& t) noexcept { m_wetStrokeCanceled.remove(t); }

    // Internal (not on the winmd surface). Subscribes to the OS source and forwards its events. Called once,
    // on the ink thread, where the OS source accepts handlers.
    void Attach(inking::Core::CoreWetStrokeUpdateSource const& osSource);

    // Internal. Revokes the OS handlers registered by Attach and returns the OS source so the caller can
    // release it on the ink thread at presenter teardown. Must be called on the ink thread.
    inking::Core::CoreWetStrokeUpdateSource Detach() noexcept;

private:
    winrt::weak_ref<muxc::InkPresenter> m_owner{ nullptr };

    // The OS source this mirror fronts. Only touched on the ink thread (Attach / Detach); kept so the OS
    // handlers stay registered until the presenter is shut down.
    inking::Core::CoreWetStrokeUpdateSource m_osSource{ nullptr };
    winrt::event_token m_osTokens[5]{};

    winrt::event<Handler> m_wetStrokeStarting;
    winrt::event<Handler> m_wetStrokeContinuing;
    winrt::event<Handler> m_wetStrokeStopping;
    winrt::event<Handler> m_wetStrokeCompleted;
    winrt::event<Handler> m_wetStrokeCanceled;
};

// Manipulable subset of Windows.UI.Input.Inking.InkPresenter. The OS presenter can only be created
// and called on the IInkDesktopHost ink thread, so this proxy is the single owner of it: it holds
// the ink host reference (handed in at construction by the owning InkCanvas), creates the OS
// presenter on the ink thread, and dispatches every operation there through its own work queue.
// InkCanvas reaches the OS presenter only by calling this proxy; nothing here reaches back into
// InkCanvas. Getters return the value cached on the UI thread so they never block.
class InkPresenter :
    public winrt::implementation::InkPresenterT<InkPresenter>
{
public:
    InkPresenter(
        winrt::com_ptr<IInkDesktopHost> const& inkHost,
        std::shared_ptr<std::atomic<DWORD>> const& inkThreadId,
        winrt::Microsoft::UI::Dispatching::DispatcherQueue const& uiDispatcher);
    ~InkPresenter();

    winrt::CoreInputDeviceTypes InputDeviceTypes() const noexcept;
    void InputDeviceTypes(winrt::CoreInputDeviceTypes const& value);

    bool IsInputEnabled() const noexcept;
    void IsInputEnabled(bool value);

    void UpdateDefaultDrawingAttributes(winrt::InkDrawingAttributes const& drawingAttributes);
    winrt::InkDrawingAttributes CopyDefaultDrawingAttributes();

    void SetPredefinedConfiguration(inking::InkPresenterPredefinedConfiguration const& configuration);

    muxc::InkHighContrastAdjustment HighContrastAdjustment() const noexcept;
    void HighContrastAdjustment(muxc::InkHighContrastAdjustment const& value);

    muxc::InkStrokeContainer StrokeContainer();
    void StrokeContainer(muxc::InkStrokeContainer const& value);
    muxc::InkInputProcessingConfiguration InputProcessingConfiguration();
    muxc::InkInputConfiguration InputConfiguration();
    muxc::InkStrokeInput StrokeInput();
    muxc::InkUnprocessedInput UnprocessedInput();

    muxc::InkSynchronizer ActivateCustomDrying();

    winrt::event_token StrokesCollected(winrt::Windows::Foundation::TypedEventHandler<muxc::InkPresenter, muxc::InkStrokesCollectedEventArgs> const& handler);
    void StrokesCollected(winrt::event_token const& token);
    winrt::event_token StrokesErased(winrt::Windows::Foundation::TypedEventHandler<muxc::InkPresenter, muxc::InkStrokesErasedEventArgs> const& handler);
    void StrokesErased(winrt::event_token const& token);

    // Internal (not on the winmd surface). Kicks off creation of the OS presenter on the ink host
    // thread. Called once by the owning InkCanvas right after construction (never from the ctor,
    // which cannot safely take a self weak-ref). Idempotent-by-contract: called exactly once.
    void Start();

    // Internal (not on the winmd surface). Deterministic teardown, called by the owning InkCanvas when
    // it is destroyed. Queues one ink-thread work item that revokes every OS event registration, unbinds
    // the root visual and commit handler (SetRootVisual(nullptr, nullptr) / SetCommitRequestHandler(nullptr)),
    // and releases the OS presenter and its thread-affine children on the ink thread. Afterwards the
    // queued data operations no-op and the synchronous ones throw RO_E_CLOSED. Idempotent; UI thread.
    void Shutdown();

    // Internal. True once ActivateCustomDrying has succeeded (the app owns dry ink, so the OS
    // StrokeContainer is unavailable). Used by InkToolbar to pick its custom-dry fallbacks.
    bool IsCustomDryingActive() const noexcept { return m_customDrySynchronizer != nullptr; }
    bool IsShutdown() const noexcept { return m_isShutdown.load(); }
    // Ink-thread only: the presenter's OS stencils (null until created by EnsureRuler / EnsureProtractor, and
    // again after Shutdown).
    inking::InkPresenterRuler const& InkThreadRuler() const noexcept { return m_inkRuler; }
    inking::InkPresenterProtractor const& InkThreadProtractor() const noexcept { return m_inkProtractor; }

    // Internal. Binds the ink root visual on the ink thread: SetRootVisual(rootVisual, scheduler->Device()) and a
    // commit handler that routes DirectInk's commit requests to the scheduler, so the device DirectInk edits, the
    // device whose batch ids it polls and the device the scheduler commits are always the same. The root visual
    // must have been created on that device. Then requests a structural commit so the bound ink becomes visible.
    // The bind is always queued, never waited for. If onBindFailed is set, a failed bind posts its HRESULT to it on
    // the UI thread (the caller falls back to another host device); otherwise a failure is dropped. The ink queue
    // is FIFO, so a bind always lands after an unbind queued before it.
    void BindRootVisual(
        winrt::com_ptr<IDCompositionVisual2> const& rootVisual,
        std::shared_ptr<InkCommitScheduler> const& scheduler,
        std::function<void(HRESULT)> onBindFailed = nullptr);
    // Internal. Queues SetCommitRequestHandler(nullptr) / SetRootVisual(nullptr, nullptr) on the ink thread.
    void UnbindRootVisual();

    // Internal (not on the winmd surface). The ink-thread work queue. QueueInkPresenterWorkItem is
    // fire-and-forget; RunInkPresenterWorkItemSync blocks the caller for a result. Both dispatch to
    // the ink host thread and hand the work item this proxy's OS presenter (null-safe until it has
    // been created). Called by the child proxies (via RunOnInkHostThread) and by InkCanvas (for
    // SetRootVisual / SetSize).
    void QueueInkPresenterWorkItem(std::function<void(inking::InkPresenter const&)> workItem);
    // pumpMessages uses a COM-pumping wait (see the free RunOnInkHostThreadSync); pass false for ordinary getters.
    void RunInkPresenterWorkItemSync(std::function<void(inking::InkPresenter const&)> workItem, bool pumpMessages);

    // Internal (not on the winmd surface). Shows/hides the ruler / protractor stencils on the OS
    // presenter. The stencils are constructed against the OS presenter, which lives on the ink thread,
    // so creation and the member are kept on that thread; InkToolBar (same DLL) drives these via
    // winrt::get_self when its ruler toggle / stencil menu button changes.
    void SetRulerEnabled(bool enabled);
    void SetProtractorEnabled(bool enabled);

    // Internal (not on the winmd surface). Backs CoreWetStrokeUpdateSource.Create: returns this presenter's
    // wet-stroke update source, attaching it to the OS source on the ink thread on first use.
    muxc::CoreWetStrokeUpdateSource GetWetStrokeUpdateSource();

    // Internal (not on the winmd surface). Return the OS ruler / protractor for this presenter, creating
    // it on the ink thread if needed (null if the OS presenter does not exist). The returned objects are
    // agile (MarshalingBehavior(Agile)), so InkToolbar hands them to the app through
    // InkToolbarStencilButton.Ruler / Protractor, like UWP.
    inking::InkPresenterRuler EnsureRuler();
    inking::InkPresenterProtractor EnsureProtractor();

    // Internal. Which stencils already exist for this presenter (created by the toolbar or by the app constructing
    // InkPresenterRuler / InkPresenterProtractor) and whether each is visible, read on the ink thread without
    // creating any. All false when there is no OS presenter.
    struct StencilState { bool hasRuler{}; bool isRulerVisible{}; bool hasProtractor{}; bool isProtractorVisible{}; };
    StencilState GetStencilState();

    // Internal (not on the winmd surface). Fire our StrokesCollected/StrokesErased events on the UI
    // thread. Called from the stroke-forwarding lambdas after the (agile) strokes have been
    // snapshotted off the ink thread and marshaled back to the UI thread.
    void RaiseStrokesCollected(winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> const& strokes);
    void RaiseStrokesErased(winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> const& strokes);

private:
    // Runs on the ink thread (from Start's work item) once the OS presenter has been created. Takes
    // ownership of it, applies initial configuration, and wires its StrokesCollected/StrokesErased
    // events into our own event forwarding (snapshot on the ink thread -> marshal to the UI thread
    // via m_uiDispatcher -> raise our events).
    void InitializeOsPresenter(inking::InkPresenter const& osPresenter);

    // Thread-affine OS objects moved out of this proxy so they can be released on the ink thread.
    struct InkThreadObjects
    {
        inking::InkPresenter presenter{ nullptr };
        inking::InkPresenterRuler ruler{ nullptr };
        inking::InkPresenterProtractor protractor{ nullptr };
        // Agile mirrors whose OS objects are detached (and released) on the ink thread in Release.
        muxc::InkSynchronizer synchronizer{ nullptr };
        muxc::CoreWetStrokeUpdateSource wetStrokeUpdateSource{ nullptr };
        std::vector<std::function<void()>> eventRemovers;

        // Ink thread only. Revokes the OS event registrations, unbinds the visual, then drops the objects.
        void Release() noexcept;
    };
    InkThreadObjects TakeInkThreadObjects() noexcept;

    void OnHighContrastChanged();

    // The shared ink host (owns the ink thread), handed in by InkCanvas at construction. Used to
    // queue work items; the OS presenter is created and serviced on that thread.
    winrt::com_ptr<IInkDesktopHost> m_inkHost{ nullptr };

    // The ink host's thread id, shared by every presenter on that host (owned by InkCanvas's ThreadData) and
    // recorded by each work item before it runs. Every ink-thread call into a presenter (work items, OS events)
    // comes after the host's first work item, so RunInkPresenterWorkItemSync can always detect a same-thread call
    // and run inline instead of self-deadlocking, even for a presenter whose own Start has not run yet.
    std::shared_ptr<std::atomic<DWORD>> m_inkThreadId;

    // The OS presenter this proxy fronts. Thread-affine to the ink host thread; only ever touched
    // inside ink-thread work items dispatched through the queue above. NEVER touch it on the UI thread.
    inking::InkPresenter m_osPresenter{ nullptr };

    // The owning InkCanvas's UI-thread dispatcher, captured on the UI thread at construction. Used
    // to marshal StrokesCollected/StrokesErased from the ink thread back to the UI thread.
    winrt::Microsoft::UI::Dispatching::DispatcherQueue m_uiDispatcher{ nullptr };

    // UI-thread cache of the last configured values. Initialized to the same defaults
    // InitializeOsPresenter applies on the ink thread.
    winrt::CoreInputDeviceTypes m_inputDeviceTypes{ winrt::CoreInputDeviceTypes::Pen };
    bool m_isInputEnabled{ true };
    winrt::InkDrawingAttributes m_defaultDrawingAttributes{ nullptr };

    // UI-thread cache of the high-contrast adjustment, mirroring the OS presenter default
    // (UseSystemColorsWhenNecessary). Marshaled to the ink thread on set.
    muxc::InkHighContrastAdjustment m_highContrastAdjustment{ muxc::InkHighContrastAdjustment::UseSystemColorsWhenNecessary };

    // Lazily created, cached child objects (stable instances, like the OS presenter).
    muxc::InkStrokeContainer m_strokeContainer{ nullptr };
    muxc::InkInputProcessingConfiguration m_inputProcessingConfiguration{ nullptr };
    muxc::InkInputConfiguration m_inputConfiguration{ nullptr };
    muxc::InkStrokeInput m_strokeInput{ nullptr };
    muxc::InkUnprocessedInput m_unprocessedInput{ nullptr };

    // Custom drying: the synchronizer handed back by ActivateCustomDrying (UI-thread cached; repeated
    // calls return the same instance, UWP parity). It fronts the OS InkSynchronizer; this proxy keeps
    // only this projected wrapper, never the raw OS one.
    muxc::InkSynchronizer m_customDrySynchronizer{ nullptr };

    // The wet-stroke update source handed out by CoreWetStrokeUpdateSource.Create (one per presenter, like the
    // OS source it fronts). Create can run on the UI thread or the ink thread, so it is guarded by a lock.
    std::mutex m_wetStrokeUpdateSourceLock;
    muxc::CoreWetStrokeUpdateSource m_wetStrokeUpdateSource{ nullptr };

    // Ruler / protractor stencils bound to the OS presenter. Only assigned and used inside serialized
    // ink-thread work items: the OS stencils are bound to the ink thread (RPC_E_WRONG_THREAD elsewhere).
    inking::InkPresenterRuler m_inkRuler{ nullptr };
    inking::InkPresenterProtractor m_inkProtractor{ nullptr };

    // Removers for every handler InitializeOsPresenter registers on the OS presenter and its input
    // sources. Ink thread only; run by Shutdown (or the destructor backstop) on the ink thread.
    std::vector<std::function<void()>> m_osEventRemovers;

    // Set by Shutdown (UI thread); read by the synchronous work path to report RO_E_CLOSED.
    std::atomic<bool> m_isShutdown{ false };

    // Forwards system high-contrast changes to IInkPresenterDesktop::OnHighContrastChanged (UWP's
    // InkCanvas does the same), so ink recolors without waiting for the next presenter re-creation.
    winrt::Windows::UI::ViewManagement::AccessibilitySettings m_accessibilitySettings{ nullptr };
    winrt::event_token m_highContrastChangedToken{};

    winrt::event<winrt::Windows::Foundation::TypedEventHandler<muxc::InkPresenter, muxc::InkStrokesCollectedEventArgs>> m_strokesCollectedEvent;
    winrt::event<winrt::Windows::Foundation::TypedEventHandler<muxc::InkPresenter, muxc::InkStrokesErasedEventArgs>> m_strokesErasedEvent;
};

// Mirrors of Windows.UI.Input.Inking.InkPresenterRuler / InkPresenterProtractor (UWP: new InkPresenterRuler(
// inkCanvas.InkPresenter)). The OS constructor takes the OS presenter, which lives on the ink thread and is not
// exposed, so these front the presenter's OS stencil (created by InkPresenter::EnsureRuler / EnsureProtractor).
// The OS stencils are bound to the ink thread (calls from another thread fail with RPC_E_WRONG_THREAD), so every
// member runs synchronously there. The stencil is looked up on the presenter for each call rather than cached, so
// a mirror held by the app or the toolbar does not keep the OS stencil (and the OS presenter it references) alive
// past InkPresenter::Shutdown; RO_E_CLOSED once the presenter is gone.
template <typename Stencil>
class InkStencilMirror
{
protected:
    explicit InkStencilMirror(muxc::InkPresenter const& presenter) : m_presenter(presenter) {}

    template <typename F>
    auto OnInkThread(F&& fn) const
    {
        auto presenter = m_presenter.get();
        if (!presenter)
        {
            throw winrt::hresult_error(RO_E_CLOSED, L"The InkPresenter has been destroyed.");
        }
        auto impl = winrt::get_self<::InkPresenter>(presenter);
        auto invoke = [impl, &fn]()
        {
            Stencil const* os = nullptr;
            if constexpr (std::is_same_v<Stencil, inking::InkPresenterRuler>)
            {
                os = &impl->InkThreadRuler();
            }
            else
            {
                os = &impl->InkThreadProtractor();
            }
            if (!*os)
            {
                throw winrt::hresult_error(RO_E_CLOSED, L"The InkPresenter has been shut down.");
            }
            return fn(*os);
        };

        using Result = decltype(fn(std::declval<Stencil const&>()));
        if constexpr (std::is_void_v<Result>)
        {
            RunOnInkHostThreadSync(m_presenter, [&](inking::InkPresenter const&) { invoke(); }, /* pumpMessages */ false);
        }
        else
        {
            Result result{};
            RunOnInkHostThreadSync(m_presenter, [&](inking::InkPresenter const&) { result = invoke(); }, /* pumpMessages */ false);
            return result;
        }
    }

#define INK_STENCIL_PROPERTY(type, name) \
    type name() const { return OnInkThread([](auto const& os) { return os.name(); }); } \
    void name(type const& value) { OnInkThread([&value](auto const& os) { os.name(value); }); }

public:
    INK_STENCIL_PROPERTY(bool, IsVisible)
    INK_STENCIL_PROPERTY(winrt::Windows::UI::Color, BackgroundColor)
    INK_STENCIL_PROPERTY(winrt::Windows::UI::Color, ForegroundColor)
    INK_STENCIL_PROPERTY(winrt::Windows::Foundation::Numerics::float3x2, Transform)

protected:
    winrt::weak_ref<muxc::InkPresenter> m_presenter;
};

class InkPresenterRuler :
    public winrt::implementation::InkPresenterRulerT<InkPresenterRuler>,
    public InkStencilMirror<inking::InkPresenterRuler>
{
public:
    InkPresenterRuler(muxc::InkPresenter const& inkPresenter);

    inking::InkPresenterStencilKind Kind() const { return inking::InkPresenterStencilKind::Ruler; }
    INK_STENCIL_PROPERTY(double, Length)
    INK_STENCIL_PROPERTY(double, Width)
    INK_STENCIL_PROPERTY(bool, AreTickMarksVisible)
    INK_STENCIL_PROPERTY(bool, IsCompassVisible)
};

class InkPresenterProtractor :
    public winrt::implementation::InkPresenterProtractorT<InkPresenterProtractor>,
    public InkStencilMirror<inking::InkPresenterProtractor>
{
public:
    InkPresenterProtractor(muxc::InkPresenter const& inkPresenter);

    inking::InkPresenterStencilKind Kind() const { return inking::InkPresenterStencilKind::Protractor; }
    INK_STENCIL_PROPERTY(bool, AreTickMarksVisible)
    INK_STENCIL_PROPERTY(bool, AreRaysVisible)
    INK_STENCIL_PROPERTY(bool, IsCenterMarkerVisible)
    INK_STENCIL_PROPERTY(bool, IsAngleReadoutVisible)
    INK_STENCIL_PROPERTY(bool, IsResizable)
    INK_STENCIL_PROPERTY(double, Radius)
    INK_STENCIL_PROPERTY(winrt::Windows::UI::Color, AccentColor)
};

#undef INK_STENCIL_PROPERTY
