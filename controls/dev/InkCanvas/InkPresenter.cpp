// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "InkCanvas.h"
#include "InkPresenter.h"
#include <future>

// ---------------------------------------------------------------------------
// Generic ink work item callback: lets us submit a lambda to the ink host thread.
// ---------------------------------------------------------------------------
namespace
{
    // The OS dry-ink container is null while custom drying is active (the app owns dry ink), so every
    // stroke-container operation has to check before dereferencing it.
    inking::InkStrokeContainer RequireStrokeContainer(inking::InkPresenter const& presenter)
    {
        auto container = presenter.StrokeContainer();
        if (!container)
        {
            throw winrt::hresult_illegal_method_call{
                L"InkPresenter.StrokeContainer is not available while custom drying is active." };
        }
        return container;
    }

    struct GenericInkCallback : winrt::implements<GenericInkCallback, IInkHostWorkItem>
    {
        // inkThreadId: the host's shared ink thread id, recorded by every work item before it runs (see
        // InkPresenter::m_inkThreadId).
        GenericInkCallback(std::shared_ptr<std::atomic<DWORD>> inkThreadId, std::function<void()> func)
            : m_inkThreadId(std::move(inkThreadId))
            , m_func(std::move(func))
        {
        }

        IFACEMETHODIMP Invoke() try
        {
            m_inkThreadId->store(::GetCurrentThreadId(), std::memory_order_relaxed);
            m_func();
            return S_OK;
        }
        catch (...)
        {
            // IInkHostWorkItem::Invoke must return an HRESULT and the ink host ignores it, so a
            // fire-and-forget failure would otherwise vanish. Trace it and report it to telemetry so
            // failed ink-thread work (SetSize, SetRootVisual, mode changes, ...) is diagnosable.
            const HRESULT hr = winrt::to_hresult();
            wchar_t message[128];
            swprintf_s(message, L"InkPresenter: ink-thread work item failed (hr=0x%08X).\n", static_cast<unsigned int>(hr));
            OutputDebugStringW(message);
            InkTelemetry::ReportError(
                InkTelemetry::ErrorCategory::InkThread,
                InkTelemetry::Operation::Unknown,
                true /* isRecoverable */,
                hr);
            return hr;
        }

    private:
        const std::shared_ptr<std::atomic<DWORD>> m_inkThreadId;
        std::function<void()> m_func;
    };

    // Completion of a synchronous work item, shared by the waiting caller and the queued work item so neither
    // side depends on the other's lifetime.
    struct SyncWorkItemCompletion
    {
        winrt::handle done{ ::CreateEventW(nullptr, /* bManualReset */ TRUE, /* bInitialState */ FALSE, nullptr) };
        std::exception_ptr error;
        // Whether the work item found an OS presenter to run against (false: never created, or shut down).
        bool ran{ false };
    };

    // Owned only by the queued work item. Signals the waiter when the item is released, so a caller is never
    // left waiting on an item the ink host drops without running it (host shutdown).
    struct SignalOnRelease
    {
        explicit SignalOnRelease(std::shared_ptr<SyncWorkItemCompletion> completion)
            : m_completion(std::move(completion))
        {
        }
        SignalOnRelease(SignalOnRelease const&) = delete;
        SignalOnRelease& operator=(SignalOnRelease const&) = delete;
        ~SignalOnRelease()
        {
            ::SetEvent(m_completion->done.get());
        }

    private:
        const std::shared_ptr<SyncWorkItemCompletion> m_completion;
    };
}

// ---------------------------------------------------------------------------
// Ink-thread marshaling helpers
//
// The child proxies (InkStrokeContainer / InkInputProcessingConfiguration / InkInputConfiguration)
// call these instead of reaching into the InkPresenter proxy's work queue directly. They forward to
// the queue on the owning InkPresenter proxy - the sole owner of the OS presenter and the ink host
// reference. Both no-op if the proxy has already been destroyed.
// ---------------------------------------------------------------------------

void RunOnInkHostThread(winrt::weak_ref<muxc::InkPresenter> const& presenter, std::function<void(inking::InkPresenter const&)> workItem)
{
    if (auto strong = presenter.get())
    {
        winrt::get_self<::InkPresenter>(strong)->QueueInkPresenterWorkItem(std::move(workItem));
    }
}

void RunOnInkHostThreadSync(winrt::weak_ref<muxc::InkPresenter> const& presenter, std::function<void(inking::InkPresenter const&)> workItem, bool pumpMessages)
{
    auto strong = presenter.get();
    if (!strong)
    {
        // A silent no-op would hand back an empty/default result (e.g. an empty GetStrokes or a
        // zero-byte save) that the caller cannot tell apart from real data.
        throw winrt::hresult_error(RO_E_CLOSED, L"The owning InkPresenter has been destroyed.");
    }
    winrt::get_self<::InkPresenter>(strong)->RunInkPresenterWorkItemSync(std::move(workItem), pumpMessages);
}

// ---------------------------------------------------------------------------
// InkStrokeContainer
// ---------------------------------------------------------------------------

namespace
{
    std::vector<inking::InkRecognitionResult> CopyRecognitionResults(
        winrt::Windows::Foundation::Collections::IVectorView<inking::InkRecognitionResult> const& results)
    {
        std::vector<inking::InkRecognitionResult> copy;
        if (results)
        {
            copy.resize(results.Size(), nullptr);
            results.GetMany(0, copy);
        }
        return copy;
    }

    // Agile copy of a container's contents: stroke clones (strokes belong to the container that holds them)
    // and recognition results. Taken on the container's thread, rebuilt on the thread that will own the copy.
    struct ContainerContents
    {
        std::vector<inking::InkStroke> strokes;
        std::vector<inking::InkRecognitionResult> results;
    };

    ContainerContents SnapshotContents(inking::InkStrokeContainer const& source)
    {
        ContainerContents contents;
        for (auto const& stroke : source.GetStrokes())
        {
            contents.strokes.push_back(stroke.Clone());
        }
        contents.results = CopyRecognitionResults(source.GetRecognitionResults());
        return contents;
    }

    inking::InkStrokeContainer BuildContainer(ContainerContents const& contents)
    {
        inking::InkStrokeContainer container;
        if (!contents.strokes.empty())
        {
            container.AddStrokes(winrt::single_threaded_vector<inking::InkStroke>(std::vector(contents.strokes)));
        }
        if (!contents.results.empty())
        {
            container.UpdateRecognitionResults(
                winrt::single_threaded_vector<inking::InkRecognitionResult>(std::vector(contents.results)).GetView());
        }
        return container;
    }

    [[noreturn]] void ThrowContainerClosed()
    {
        // A silent no-op would hand back an empty/default result (e.g. an empty GetStrokes or a zero-byte save)
        // that the caller cannot tell apart from real data.
        throw winrt::hresult_error(RO_E_CLOSED, L"The owning InkPresenter has been destroyed.");
    }
}

// Stand-alone container (UWP: new InkStrokeContainer()). The OS container does not support marshaling (an agile
// reference fails with CO_E_NOT_SUPPORTED), so it is held directly and used on the thread the app calls on, as in
// UWP; Save / Load only touch it on the calling thread and do their stream I/O on a separate container.
InkStrokeContainer::InkStrokeContainer()
{
    m_standalone = inking::InkStrokeContainer{};
}

InkStrokeContainer::InkStrokeContainer(muxc::InkPresenter const& owner)
{
    m_owners.emplace_back(owner);
}

namespace
{
    // An owner whose canvas was destroyed is still reachable through its weak reference while the app holds the
    // InkPresenter, but it no longer has an OS presenter, so it cannot serve container calls.
    muxc::InkPresenter LiveOwner(winrt::weak_ref<muxc::InkPresenter> const& weakOwner)
    {
        auto owner = weakOwner.get();
        if (owner && winrt::get_self<::InkPresenter>(owner)->IsShutdown())
        {
            owner = nullptr;
        }
        return owner;
    }
}

InkStrokeContainer::Target InkStrokeContainer::GetTarget() const
{
    Target target;
    std::scoped_lock lock(m_lock);
    for (auto const& weakOwner : m_owners)
    {
        if (auto owner = LiveOwner(weakOwner))
        {
            target.owner = owner;
            return target;
        }
    }
    if (m_standalone)
    {
        target.standalone = m_standalone;
    }
    return target;
}

muxc::InkPresenter InkStrokeContainer::GetOwner() const
{
    return GetTarget().owner;
}

bool InkStrokeContainer::IsSoleOwner(muxc::InkPresenter const& presenter) const
{
    std::scoped_lock lock(m_lock);
    for (auto const& weakOwner : m_owners)
    {
        auto owner = LiveOwner(weakOwner);
        if (owner && owner != presenter)
        {
            return false;
        }
    }
    return true;
}

inking::InkStrokeContainer InkStrokeContainer::GetStandaloneContainer() const
{
    std::scoped_lock lock(m_lock);
    return m_standalone;
}

void InkStrokeContainer::AddOwner(muxc::InkPresenter const& presenter)
{
    std::scoped_lock lock(m_lock);
    m_standalone = nullptr;
    m_owners.erase(
        std::remove_if(m_owners.begin(), m_owners.end(), [](auto const& weakOwner) { return !weakOwner.get(); }),
        m_owners.end());
    m_owners.emplace_back(presenter);
}

void InkStrokeContainer::RemoveOwner(muxc::InkPresenter const& presenter, inking::InkStrokeContainer const& standalone)
{
    std::scoped_lock lock(m_lock);
    m_owners.erase(
        std::remove_if(m_owners.begin(), m_owners.end(), [&presenter](auto const& weakOwner)
            {
                auto owner = weakOwner.get();
                return !owner || owner == presenter;
            }),
        m_owners.end());
    if (standalone)
    {
        m_standalone = standalone;
    }
}

void InkStrokeContainer::Invoke(std::function<void(inking::InkStrokeContainer const&)> const& fn, bool pumpMessages)
{
    auto target = GetTarget();
    if (target.owner)
    {
        RunOnInkHostThreadSync(winrt::weak_ref<muxc::InkPresenter>{ target.owner },
            [&fn](inking::InkPresenter const& presenter)
            {
                fn(RequireStrokeContainer(presenter));
            },
            pumpMessages);
        return;
    }
    if (!target.standalone)
    {
        ThrowContainerClosed();
    }
    fn(target.standalone);
}

void InkStrokeContainer::Post(std::function<void(inking::InkStrokeContainer const&)> fn)
{
    auto target = GetTarget();
    if (target.owner)
    {
        // Fire-and-forget: the ink queue is FIFO, so later synchronous calls observe this change.
        RunOnInkHostThread(winrt::weak_ref<muxc::InkPresenter>{ target.owner },
            [fn = std::move(fn)](inking::InkPresenter const& presenter)
            {
                fn(RequireStrokeContainer(presenter));
            });
        return;
    }
    if (!target.standalone)
    {
        ThrowContainerClosed();
    }
    fn(target.standalone);
}

void InkStrokeContainer::Clear()
{
    Post([](inking::InkStrokeContainer const& container) { container.Clear(); });
}

winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> InkStrokeContainer::GetStrokes()
{
    // InkStroke is agile, so the strokes enumerated on the ink thread can be handed back to the caller.
    std::vector<inking::InkStroke> snapshot;
    Invoke([&snapshot](inking::InkStrokeContainer const& container)
        {
            for (auto const& stroke : container.GetStrokes())
            {
                snapshot.push_back(stroke);
            }
        },
        /* pumpMessages */ false);

    return winrt::single_threaded_vector<inking::InkStroke>(std::move(snapshot)).GetView();
}

void InkStrokeContainer::AddStroke(inking::InkStroke const& stroke)
{
    // InkStroke is agile, so it can be captured into the ink-thread work item.
    Post([stroke](inking::InkStrokeContainer const& container) { container.AddStroke(stroke); });
}

void InkStrokeContainer::AddStrokes(winrt::Windows::Foundation::Collections::IIterable<inking::InkStroke> const& strokes)
{
    // The incoming IIterable may not be agile; copy into an agile vector the work item can capture.
    auto agileStrokes = winrt::single_threaded_vector<inking::InkStroke>();
    if (strokes)
    {
        for (auto const& stroke : strokes) { agileStrokes.Append(stroke); }
    }

    Post([agileStrokes](inking::InkStrokeContainer const& container) { container.AddStrokes(agileStrokes); });
}

namespace
{
    // Clones every stroke in the presenter's container on the ink thread (cheap, in-memory) so the
    // stream I/O can run elsewhere. InkStroke is agile.
    winrt::Windows::Foundation::Collections::IVector<inking::InkStroke> SnapshotStrokes(winrt::weak_ref<muxc::InkPresenter> const& owner)
    {
        auto clones = winrt::single_threaded_vector<inking::InkStroke>();
        RunOnInkHostThreadSync(owner,
            [&clones](inking::InkPresenter const& presenter)
            {
                for (auto const& stroke : RequireStrokeContainer(presenter).GetStrokes())
                {
                    clones.Append(stroke.Clone());
                }
            },
            /* pumpMessages */ false);
        return clones;
    }
}

// Save / Load keep the ink thread free: the stream I/O (which can block for as long as the target stream takes)
// runs on a background thread against a separate OS InkStrokeContainer, and only the in-memory stroke snapshot /
// swap touches the ink thread, so live inking never stalls behind a save. Progress and cancellation are
// forwarded to / from the OS operation, as UWP returns it directly.
winrt::Windows::Foundation::IAsyncOperationWithProgress<uint32_t, uint32_t> InkStrokeContainer::SaveAsync(winrt::Windows::Storage::Streams::IOutputStream outputStream)
{
    return SaveCoreAsync(std::move(outputStream), std::nullopt);
}

winrt::Windows::Foundation::IAsyncOperationWithProgress<uint32_t, uint32_t> InkStrokeContainer::SaveAsync(winrt::Windows::Storage::Streams::IOutputStream outputStream, inking::InkPersistenceFormat inkPersistenceFormat)
{
    return SaveCoreAsync(std::move(outputStream), inkPersistenceFormat);
}

winrt::Windows::Foundation::IAsyncOperationWithProgress<uint32_t, uint32_t> InkStrokeContainer::SaveCoreAsync(
    winrt::Windows::Storage::Streams::IOutputStream outputStream,
    std::optional<inking::InkPersistenceFormat> format)
{
    auto lifetime = get_strong();
    auto cancellation = co_await winrt::get_cancellation_token();
    cancellation.enable_propagation();
    auto progress = co_await winrt::get_progress_token();
    winrt::apartment_context caller;

    // A stand-alone OS container is not marshalable, so clone its strokes here, on the calling thread.
    winrt::Windows::Foundation::Collections::IVector<inking::InkStroke> clones{ nullptr };
    if (!GetTarget().owner)
    {
        clones = CloneStandaloneStrokes();
    }

    co_await winrt::resume_background();

    if (!clones)
    {
        // Resolve the owner again: the app may have reassigned InkPresenter.StrokeContainer since the call.
        if (auto owner = GetTarget().owner)
        {
            clones = SnapshotStrokes(winrt::weak_ref<muxc::InkPresenter>{ owner });
        }
        else
        {
            co_await caller;
            clones = CloneStandaloneStrokes();
            co_await winrt::resume_background();
        }
    }

    inking::InkStrokeContainer source;
    source.AddStrokes(clones);

    auto operation = format ? source.SaveAsync(outputStream, *format) : source.SaveAsync(outputStream);
    operation.Progress([progress](auto const&, uint32_t const& bytesWritten) mutable { progress(bytesWritten); });
    co_return co_await operation;
}

// Calling (owning) thread only.
winrt::Windows::Foundation::Collections::IVector<inking::InkStroke> InkStrokeContainer::CloneStandaloneStrokes() const
{
    auto standalone = GetStandaloneContainer();
    if (!standalone)
    {
        ThrowContainerClosed();
    }
    auto clones = winrt::single_threaded_vector<inking::InkStroke>();
    for (auto const& stroke : standalone.GetStrokes())
    {
        clones.Append(stroke.Clone());
    }
    return clones;
}

winrt::Windows::Foundation::IAsyncActionWithProgress<uint64_t> InkStrokeContainer::LoadAsync(winrt::Windows::Storage::Streams::IInputStream inputStream)
{
    auto lifetime = get_strong();
    auto cancellation = co_await winrt::get_cancellation_token();
    cancellation.enable_propagation();
    auto progress = co_await winrt::get_progress_token();

    {
        auto target = GetTarget();
        if (!target.owner && !target.standalone)
        {
            ThrowContainerClosed();
        }
    }
    winrt::apartment_context caller;

    co_await winrt::resume_background();

    // Parse into a separate container off the ink / calling thread. A failed load throws here and leaves the
    // existing strokes untouched, matching the OS container (it only clears after a successful parse).
    inking::InkStrokeContainer loader;
    auto operation = loader.LoadAsync(inputStream);
    operation.Progress([progress](auto const&, uint64_t const& bytesRead) mutable { progress(bytesRead); });
    co_await operation;

    // Strokes belong to the container that loaded them; clone so the destination owns its own.
    auto loaded = winrt::single_threaded_vector<inking::InkStroke>();
    for (auto const& stroke : loader.GetStrokes())
    {
        loaded.Append(stroke.Clone());
    }

    // OS LoadAsync replaces the contents. Resolve the destination now, not at the call: the app may have attached
    // this container to a presenter (or reassigned it) while the stream was being read.
    if (auto owner = GetTarget().owner)
    {
        RunOnInkHostThreadSync(winrt::weak_ref<muxc::InkPresenter>{ owner },
            [loaded](inking::InkPresenter const& presenter)
            {
                auto container = RequireStrokeContainer(presenter);
                container.Clear();
                container.AddStrokes(loaded);
            },
            /* pumpMessages */ false);
        co_return;
    }

    // Stand-alone: apply on the thread that owns it. Invoke resolves the target once more on that thread.
    co_await caller;
    Invoke([&loaded](inking::InkStrokeContainer const& container)
        {
            container.Clear();
            container.AddStrokes(loaded);
        },
        /* pumpMessages */ false);
}

// InkRecognitionResult is agile; copy into plain vectors so no ink-thread collection crosses threads.
winrt::Windows::Foundation::Collections::IVectorView<inking::InkRecognitionResult> InkStrokeContainer::GetRecognitionResults()
{
    std::vector<inking::InkRecognitionResult> results;
    Invoke([&results](inking::InkStrokeContainer const& container)
        {
            results = CopyRecognitionResults(container.GetRecognitionResults());
        },
        /* pumpMessages */ false);
    return winrt::single_threaded_vector<inking::InkRecognitionResult>(std::move(results)).GetView();
}

void InkStrokeContainer::UpdateRecognitionResults(winrt::Windows::Foundation::Collections::IVectorView<inking::InkRecognitionResult> const& recognitionResults)
{
    auto results = CopyRecognitionResults(recognitionResults);
    Invoke([&results](inking::InkStrokeContainer const& container)
        {
            container.UpdateRecognitionResults(winrt::single_threaded_vector<inking::InkRecognitionResult>(std::vector(results)).GetView());
        },
        /* pumpMessages */ false);
}

// Selection / query members. Each makes a single call on the OS container (on the ink thread when attached)
// and waits for the result; InkStroke and the value-type Rect/Point cross the boundary safely.
inking::InkStroke InkStrokeContainer::GetStrokeById(uint32_t id)
{
    inking::InkStroke result{ nullptr };
    Invoke([&result, id](inking::InkStrokeContainer const& container) { result = container.GetStrokeById(id); },
        /* pumpMessages */ false);
    return result;
}

winrt::Windows::Foundation::Rect InkStrokeContainer::DeleteSelected()
{
    winrt::Windows::Foundation::Rect result{};
    Invoke([&result](inking::InkStrokeContainer const& container) { result = container.DeleteSelected(); },
        /* pumpMessages */ false);
    return result;
}

winrt::Windows::Foundation::Rect InkStrokeContainer::MoveSelected(winrt::Windows::Foundation::Point const& translation)
{
    winrt::Windows::Foundation::Rect result{};
    Invoke([&result, translation](inking::InkStrokeContainer const& container) { result = container.MoveSelected(translation); },
        /* pumpMessages */ false);
    return result;
}

winrt::Windows::Foundation::Rect InkStrokeContainer::SelectWithLine(winrt::Windows::Foundation::Point const& from, winrt::Windows::Foundation::Point const& to)
{
    winrt::Windows::Foundation::Rect result{};
    Invoke([&result, from, to](inking::InkStrokeContainer const& container) { result = container.SelectWithLine(from, to); },
        /* pumpMessages */ false);
    return result;
}

winrt::Windows::Foundation::Rect InkStrokeContainer::SelectWithPolyLine(winrt::Windows::Foundation::Collections::IIterable<winrt::Windows::Foundation::Point> const& points)
{
    // The IIterable may not be agile; snapshot here and rebuild an agile vector where the container runs.
    std::vector<winrt::Windows::Foundation::Point> snapshot;
    if (points)
    {
        for (auto const& p : points) { snapshot.push_back(p); }
    }

    winrt::Windows::Foundation::Rect result{};
    Invoke([&result, &snapshot](inking::InkStrokeContainer const& container)
        {
            result = container.SelectWithPolyLine(winrt::single_threaded_vector<winrt::Windows::Foundation::Point>(std::vector(snapshot)));
        },
        /* pumpMessages */ false);
    return result;
}

winrt::Windows::Foundation::Rect InkStrokeContainer::BoundingRect()
{
    winrt::Windows::Foundation::Rect result{};
    Invoke([&result](inking::InkStrokeContainer const& container) { result = container.BoundingRect(); },
        /* pumpMessages */ false);
    return result;
}

// Clipboard members. When attached they run on the ink thread with a COM-pumping wait: the OLE clipboard can
// call back into the UI-thread clipboard owner while the caller waits. Failures surface as an HRESULT (e.g. an
// empty selection on copy, or an incompatible clipboard payload on paste).
void InkStrokeContainer::CopySelectedToClipboard()
{
    Invoke([](inking::InkStrokeContainer const& container) { container.CopySelectedToClipboard(); },
        /* pumpMessages */ true);
}

winrt::Windows::Foundation::Rect InkStrokeContainer::PasteFromClipboard(winrt::Windows::Foundation::Point const& position)
{
    winrt::Windows::Foundation::Rect result{};
    Invoke([&result, position](inking::InkStrokeContainer const& container) { result = container.PasteFromClipboard(position); },
        /* pumpMessages */ true);
    return result;
}

bool InkStrokeContainer::CanPasteFromClipboard()
{
    bool result = false;
    Invoke([&result](inking::InkStrokeContainer const& container) { result = container.CanPasteFromClipboard(); },
        /* pumpMessages */ true);
    return result;
}

// ---------------------------------------------------------------------------
// InkInputProcessingConfiguration
// ---------------------------------------------------------------------------

InkInputProcessingConfiguration::InkInputProcessingConfiguration(muxc::InkPresenter const& owner)
{
    m_owner = owner;
}

muxc::InkInputProcessingMode InkInputProcessingConfiguration::Mode() const noexcept
{
    return m_mode;
}

void InkInputProcessingConfiguration::Mode(muxc::InkInputProcessingMode const& value)
{
    m_mode = value;

    // Map the MUXC mirror enum to the OS enum (identical values) for the ink thread.
    auto osMode = static_cast<inking::InkInputProcessingMode>(static_cast<int32_t>(value));
    RunOnInkHostThread(m_owner,
        [osMode](inking::InkPresenter const& presenter)
        {
            presenter.InputProcessingConfiguration().Mode(osMode);
        });
}

muxc::InkInputRightDragAction InkInputProcessingConfiguration::RightDragAction() const noexcept
{
    return m_rightDragAction;
}

void InkInputProcessingConfiguration::RightDragAction(muxc::InkInputRightDragAction const& value)
{
    m_rightDragAction = value;

    // Map the MUXC mirror enum to the OS enum (identical values) for the ink thread.
    auto osAction = static_cast<inking::InkInputRightDragAction>(static_cast<int32_t>(value));
    RunOnInkHostThread(m_owner,
        [osAction](inking::InkPresenter const& presenter)
        {
            presenter.InputProcessingConfiguration().RightDragAction(osAction);
        });
}

// ---------------------------------------------------------------------------
// InkInputConfiguration
// ---------------------------------------------------------------------------

InkInputConfiguration::InkInputConfiguration(muxc::InkPresenter const& owner)
{
    m_owner = owner;
}

bool InkInputConfiguration::IsPrimaryBarrelButtonInputEnabled() const noexcept
{
    return m_isPrimaryBarrelButtonInputEnabled;
}

void InkInputConfiguration::IsPrimaryBarrelButtonInputEnabled(bool value)
{
    m_isPrimaryBarrelButtonInputEnabled = value;

    RunOnInkHostThread(m_owner,
        [value](inking::InkPresenter const& presenter)
        {
            presenter.InputConfiguration().IsPrimaryBarrelButtonInputEnabled(value);
        });
}

bool InkInputConfiguration::IsEraserInputEnabled() const noexcept
{
    return m_isEraserInputEnabled;
}

void InkInputConfiguration::IsEraserInputEnabled(bool value)
{
    m_isEraserInputEnabled = value;

    RunOnInkHostThread(m_owner,
        [value](inking::InkPresenter const& presenter)
        {
            presenter.InputConfiguration().IsEraserInputEnabled(value);
        });
}

namespace
{
    // ABI of Windows.UI.Input.Inking.IInkInputConfiguration2 (windows.ui.input.inking.h, SDK 10.0.26100).
    struct __declspec(uuid("6ac2272e-81b4-5cc4-a36d-d057c387dfda")) __declspec(novtable)
        IInkInputConfiguration2Abi : ::IInspectable
    {
        virtual HRESULT STDMETHODCALLTYPE get_IsPenHapticFeedbackEnabled(boolean* value) = 0;
        virtual HRESULT STDMETHODCALLTYPE put_IsPenHapticFeedbackEnabled(boolean value) = 0;
    };
}

bool InkInputConfiguration::IsPenHapticFeedbackEnabled() const noexcept
{
    return m_isPenHapticFeedbackEnabled;
}

void InkInputConfiguration::IsPenHapticFeedbackEnabled(bool value)
{
    m_isPenHapticFeedbackEnabled = value;

    RunOnInkHostThread(m_owner,
        [value](inking::InkPresenter const& presenter)
        {
            // IInkInputConfiguration2 (UniversalApiContract 13, Windows 11 24H2+); declared locally because the repo
            // builds against an older SDK projection. On older builds the QI fails and only the cached value is
            // observable, matching a device without haptic pens.
            if (auto configuration = presenter.InputConfiguration().try_as<IInkInputConfiguration2Abi>())
            {
                winrt::check_hresult(configuration->put_IsPenHapticFeedbackEnabled(value));
            }
        });
}

// ---------------------------------------------------------------------------
// InkPresenter
// ---------------------------------------------------------------------------

InkPresenter::InkPresenter(
    winrt::com_ptr<IInkDesktopHost> const& inkHost,
    std::shared_ptr<std::atomic<DWORD>> const& inkThreadId,
    winrt::Microsoft::UI::Dispatching::DispatcherQueue const& uiDispatcher)
    : m_inkHost(inkHost)
    , m_inkThreadId(inkThreadId)
    , m_uiDispatcher(uiDispatcher)
{
    // A default InkDrawingAttributes is agile, so it is safe to cache here on the UI
    // thread and later hand into the ink-thread work item without marshaling issues.
    m_defaultDrawingAttributes = winrt::InkDrawingAttributes();

    // Create the input event proxies eagerly (stable instances) so InitializeOsPresenter can wire
    // the OS events to them from the ink thread without a lazy-create race. They hold no owner ref
    // and are agile, so they are safe to touch from either thread.
    m_strokeInput = winrt::make<::InkStrokeInput>();
    m_unprocessedInput = winrt::make<::InkUnprocessedInput>();
}

// Queue-only: submit the work item to the ink thread and return WITHOUT waiting for it to run. The
// fire-and-forget path for presenter mutations. The wrapper captures a strong ref to this proxy so
// the OS presenter stays alive until the item runs (e.g. a save-on-close after teardown), and reads
// m_osPresenter back on the ink thread (null until it has been created).
void InkPresenter::QueueInkPresenterWorkItem(std::function<void(inking::InkPresenter const&)> workItem)
{
    auto workItemWrapper = [workItem = std::move(workItem), strongThis = get_strong()]()
        {
            if (strongThis->m_osPresenter)
            {
                workItem(strongThis->m_osPresenter);
            }
        };

    winrt::check_hresult(m_inkHost->QueueWorkItem(winrt::make<GenericInkCallback>(m_inkThreadId, std::move(workItemWrapper)).get()));
}

void InkPresenter::BindRootVisual(
    winrt::com_ptr<IDCompositionVisual2> const& rootVisual,
    std::shared_ptr<InkCommitScheduler> const& scheduler,
    std::function<void(HRESULT)> onBindFailed)
{
    auto commitHandler = scheduler->CreateCommitRequestHandler();
    auto bind = [rootVisual, scheduler, commitHandler](inking::InkPresenter const& presenter)
        {
            auto desktopPresenter = presenter.as<IInkPresenterDesktop>();

            // DirectInk QIs the device for IDCompositionDesktopDevicePartner3 (it polls the device's batch ids to
            // learn when a requested commit has landed) and the visual for IDCompositionVisual2, and fails
            // otherwise. SetCommitRequestHandler must be called on this (the ink host) thread.
            winrt::check_hresult(desktopPresenter->SetRootVisual(rootVisual.get(), scheduler->Device()));
            const HRESULT hr = desktopPresenter->SetCommitRequestHandler(commitHandler.get());
            if (FAILED(hr))
            {
                desktopPresenter->SetRootVisual(nullptr, nullptr);
                winrt::throw_hresult(hr);
            }

            // DirectInk parents its visuals under the root and commits its own devices; the root's device still
            // has to be committed for them to show.
            scheduler->RequestStructuralCommit();
        };

    if (!onBindFailed)
    {
        QueueInkPresenterWorkItem(std::move(bind));
        return;
    }

    // Never wait for the bind here: the shared ink thread may be busy with another canvas's long work item
    // (SaveAsync, LoadAsync), and a UI thread blocked on it would freeze. Report a failure back on the UI thread.
    QueueInkPresenterWorkItem(
        [bind = std::move(bind), onBindFailed = std::move(onBindFailed), uiDispatcher = m_uiDispatcher](inking::InkPresenter const& presenter)
        {
            HRESULT hr = S_OK;
            try
            {
                bind(presenter);
            }
            catch (...)
            {
                hr = winrt::to_hresult();
            }
            if (FAILED(hr))
            {
                // A false return means the UI thread is shutting down, so there is nothing left to fall back for.
                static_cast<void>(uiDispatcher.TryEnqueue([onBindFailed, hr]() { onBindFailed(hr); }));
            }
        });
}

void InkPresenter::UnbindRootVisual()
{
    QueueInkPresenterWorkItem([](inking::InkPresenter const& presenter)
        {
            // Best effort, root first (as the bind rollback does): a failure clearing one must not leave the other bound.
            auto desktopPresenter = presenter.as<IInkPresenterDesktop>();
            static_cast<void>(desktopPresenter->SetRootVisual(nullptr, nullptr));
            static_cast<void>(desktopPresenter->SetCommitRequestHandler(nullptr));
        });
}

// Post the work item to the ink thread and block the calling thread until it runs. Used by the
// synchronous getters / Save / Load. If already on the ink thread, run inline to avoid a self
// deadlock. INVARIANT: a work item posted here must not synchronously call back to the UI thread
// (the wait is non-pumping); anything needing UI/app objects uses the async path (SaveAsync /
// LoadAsync resume_background() first, so the UI thread is never the one blocked).
//
// Throws instead of returning a default result when there is no OS presenter to run against: Start
// queues creation first and the ink queue is FIFO, so a null presenter here means creation failed
// (E_ILLEGAL_METHOD_CALL) or the presenter was shut down with its InkCanvas (RO_E_CLOSED).
void InkPresenter::RunInkPresenterWorkItemSync(std::function<void(inking::InkPresenter const&)> workItem, bool pumpMessages)
{
    auto throwIfNoPresenter = [this]()
        {
            if (m_isShutdown.load())
            {
                throw winrt::hresult_error(RO_E_CLOSED, L"The InkPresenter has been shut down with its InkCanvas.");
            }
            throw winrt::hresult_error(E_ILLEGAL_METHOD_CALL, L"The ink presenter could not be created.");
        };

    if (!m_inkHost)
    {
        throwIfNoPresenter();
    }

    if (::GetCurrentThreadId() == m_inkThreadId->load(std::memory_order_relaxed))
    {
        if (!m_osPresenter)
        {
            throwIfNoPresenter();
        }
        workItem(m_osPresenter);
        return;
    }

    // Shared with the work item, and signaled when it has run or been dropped unrun. The work item references
    // workItem (and the caller's locals it captures) only while running, and this function never returns before
    // completion is signaled, so those references stay valid.
    auto completion = std::make_shared<SyncWorkItemCompletion>();
    winrt::check_bool(static_cast<bool>(completion->done));

    // Built inline so the callback (owned by the ink host from here on) holds the only SignalOnRelease reference.
    winrt::check_hresult(m_inkHost->QueueWorkItem(winrt::make<GenericInkCallback>(
        m_inkThreadId,
        [&workItem, strongThis = get_strong(), completion, signal = std::make_shared<SignalOnRelease>(completion)]()
        {
            try
            {
                if (strongThis->m_osPresenter)
                {
                    completion->ran = true;
                    workItem(strongThis->m_osPresenter);
                }
            }
            catch (...)
            {
                // Captured here and rethrown on the calling thread below: the ink thread has no way
                // to raise it at the caller.
                completion->error = std::current_exception();
            }
            ::SetEvent(completion->done.get());
        }).get()));

    HANDLE handle = completion->done.get();
    bool waited = false;
    if (pumpMessages)
    {
        // Clipboard path: the OS runs the OLE clipboard on the ink thread, which can SendMessage back
        // to the UI thread (the clipboard owner) while we wait here. A non-pumping wait would deadlock,
        // so pump COM calls - this services the incoming cross-apartment OLE call and lets the
        // ink-thread work finish. COWAIT_DISPATCH_CALLS limits reentrancy to COM (it does not pump
        // arbitrary input / window messages).
        DWORD signaledIndex = 0;
        waited = SUCCEEDED(::CoWaitForMultipleHandles(COWAIT_DISPATCH_CALLS, INFINITE, 1, &handle, &signaledIndex));
    }
    if (!waited)
    {
        // Also the fallback if the pumping wait fails: the work item may still be running, so do not return early.
        ::WaitForSingleObject(handle, INFINITE);
    }

    std::exception_ptr workError = completion->error;
    if (workError)
    {
        std::rethrow_exception(workError);
    }

    if (!completion->ran)
    {
        throwIfNoPresenter();
    }
}

// Kicks off creation of the OS presenter on the ink host thread. Called once by InkCanvas right
// after construction (safe to take a self weak-ref now, unlike in the constructor).
void InkPresenter::Start()
{
    // Weak self-ref (typed as the projected type so get_self<::InkPresenter> resolves the impl) so
    // the OS-creation work does not keep this proxy alive on its own.
    winrt::weak_ref<muxc::InkPresenter> weakSelf{ *this };
    auto inkHost = m_inkHost;

    // Give the eagerly-created input mirrors their owner back-pointer now that a self weak-ref is
    // safe (never in the ctor). Powers InkStrokeInput/InkUnprocessedInput.InkPresenter (UWP parity).
    winrt::get_self<::InkStrokeInput>(m_strokeInput)->SetOwner(weakSelf);
    winrt::get_self<::InkUnprocessedInput>(m_unprocessedInput)->SetOwner(weakSelf);

    auto callback = winrt::make<GenericInkCallback>(m_inkThreadId, [weakSelf, inkHost]()
        {
            auto strong = weakSelf.get();
            if (!strong)
            {
                return;
            }
            auto self = winrt::get_self<::InkPresenter>(strong);

            // Create the OS presenter on the ink thread and hand it to the proxy.
            winrt::com_ptr inkPresenterDesktop = winrt::capture<IInkPresenterDesktop>(
                inkHost,
                &IInkDesktopHost::CreateInkPresenter);
            self->InitializeOsPresenter(inkPresenterDesktop.as<inking::InkPresenter>());
        });
    winrt::check_hresult(m_inkHost->QueueWorkItem(callback.get()));

    // UWP's InkCanvas forwards system high-contrast changes to the presenter; do the same so ink
    // recolors live. Best effort: a missing settings object must not fail canvas creation.
    try
    {
        m_accessibilitySettings = winrt::Windows::UI::ViewManagement::AccessibilitySettings();
        m_highContrastChangedToken = m_accessibilitySettings.HighContrastChanged(
            [weakSelf](auto const&, auto const&)
            {
                if (auto strong = weakSelf.get())
                {
                    winrt::get_self<::InkPresenter>(strong)->OnHighContrastChanged();
                }
            });
    }
    catch (...)
    {
        m_accessibilitySettings = nullptr;
    }
}

InkPresenter::~InkPresenter()
{
    if (m_accessibilitySettings && m_highContrastChangedToken)
    {
        m_accessibilitySettings.HighContrastChanged(m_highContrastChangedToken);
    }

    // Backstop for a presenter that was never shut down (e.g. created through InkCanvas.InkPresenter
    // and released before the canvas): the OS objects are ink-thread affine, so release them there.
    auto objects = TakeInkThreadObjects();
    if (!objects.presenter && !objects.synchronizer && !objects.wetStrokeUpdateSource)
    {
        return;
    }

    if (!m_inkHost || ::GetCurrentThreadId() == m_inkThreadId->load(std::memory_order_relaxed))
    {
        objects.Release();
        return;
    }

    try
    {
        auto shared = std::make_shared<InkThreadObjects>(std::move(objects));
        winrt::check_hresult(m_inkHost->QueueWorkItem(
            winrt::make<GenericInkCallback>(m_inkThreadId, [shared]() { shared->Release(); }).get()));
    }
    catch (...)
    {
        // The ink host is gone; nothing better can be done than releasing here.
    }
}

InkPresenter::InkThreadObjects InkPresenter::TakeInkThreadObjects() noexcept
{
    InkThreadObjects objects;
    objects.presenter = std::exchange(m_osPresenter, nullptr);
    objects.ruler = std::exchange(m_inkRuler, nullptr);
    objects.protractor = std::exchange(m_inkProtractor, nullptr);
    objects.synchronizer = m_customDrySynchronizer;
    {
        std::scoped_lock lock(m_wetStrokeUpdateSourceLock);
        objects.wetStrokeUpdateSource = m_wetStrokeUpdateSource;
    }
    objects.eventRemovers = std::exchange(m_osEventRemovers, {});
    return objects;
}

void InkPresenter::InkThreadObjects::Release() noexcept
{
    for (auto& remover : eventRemovers)
    {
        try { remover(); } catch (...) {}
    }
    eventRemovers.clear();

    if (wetStrokeUpdateSource)
    {
        winrt::get_self<::CoreWetStrokeUpdateSource>(wetStrokeUpdateSource)->Detach();
    }
    if (synchronizer)
    {
        winrt::get_self<::InkSynchronizer>(synchronizer)->DetachOsSynchronizer();
    }

    if (presenter)
    {
        // Unbind so the OS drops its references to the shared DComp device / root visual and the
        // commit handler now, instead of whenever the OS presenter happens to be destroyed.
        if (auto desktop = presenter.try_as<IInkPresenterDesktop>())
        {
            desktop->SetCommitRequestHandler(nullptr);
            desktop->SetRootVisual(nullptr, nullptr);
        }
    }

    ruler = nullptr;
    protractor = nullptr;
    presenter = nullptr;
}

void InkPresenter::Shutdown()
{
    if (m_isShutdown.exchange(true))
    {
        return;
    }

    if (m_accessibilitySettings && m_highContrastChangedToken)
    {
        m_accessibilitySettings.HighContrastChanged(std::exchange(m_highContrastChangedToken, {}));
    }

    if (!m_inkHost)
    {
        return;
    }

    if (::GetCurrentThreadId() == m_inkThreadId->load(std::memory_order_relaxed))
    {
        TakeInkThreadObjects().Release();
        return;
    }

    // Wait (bounded) for the ink thread to finish so the OS presenter is fully unbound before the caller
    // releases the shared ink host and DComp device. The ink queue is FIFO, so this runs after any
    // pending creation or data work. COM calls are pumped in case the ink thread is mid-way through an
    // OLE call back into this thread (see the clipboard path in RunInkPresenterWorkItemSync).
    auto doneEvent = std::make_shared<winrt::handle>(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!*doneEvent)
    {
        return;
    }

    auto work = winrt::make<GenericInkCallback>(m_inkThreadId, [strongThis = get_strong(), doneEvent]()
        {
            strongThis->TakeInkThreadObjects().Release();
            ::SetEvent(doneEvent->get());
        });

    if (FAILED(m_inkHost->QueueWorkItem(work.get())))
    {
        return;
    }

    HANDLE handle = doneEvent->get();
    DWORD signaledIndex = 0;
    const HRESULT hr = ::CoWaitForMultipleHandles(COWAIT_DISPATCH_CALLS, 2000 /* ms */, 1, &handle, &signaledIndex);
    if (hr == RPC_S_CALLPENDING)
    {
        OutputDebugStringW(L"InkPresenter: ink-thread shutdown did not finish within 2s; continuing teardown.\n");
    }
}

void InkPresenter::OnHighContrastChanged()
{
    try
    {
        QueueInkPresenterWorkItem([](inking::InkPresenter const& presenter)
            {
                winrt::check_hresult(presenter.as<IInkPresenterDesktop>()->OnHighContrastChanged());
            });
    }
    catch (...)
    {
    }
}

winrt::CoreInputDeviceTypes InkPresenter::InputDeviceTypes() const noexcept
{
    return m_inputDeviceTypes;
}

void InkPresenter::InputDeviceTypes(winrt::CoreInputDeviceTypes const& value)
{
    m_inputDeviceTypes = value;

    QueueInkPresenterWorkItem(
        [value](inking::InkPresenter const& presenter)
        {
            presenter.InputDeviceTypes(value);
        });
}

bool InkPresenter::IsInputEnabled() const noexcept
{
    return m_isInputEnabled;
}

void InkPresenter::IsInputEnabled(bool value)
{
    m_isInputEnabled = value;

    QueueInkPresenterWorkItem(
        [value](inking::InkPresenter const& presenter)
        {
            presenter.IsInputEnabled(value);
        });
}

void InkPresenter::UpdateDefaultDrawingAttributes(winrt::InkDrawingAttributes const& drawingAttributes)
{
    m_defaultDrawingAttributes = drawingAttributes;

    // InkDrawingAttributes is agile (verified), so it can cross into the ink thread.
    QueueInkPresenterWorkItem(
        [drawingAttributes](inking::InkPresenter const& presenter)
        {
            presenter.UpdateDefaultDrawingAttributes(drawingAttributes);
        });
}

winrt::InkDrawingAttributes InkPresenter::CopyDefaultDrawingAttributes()
{
    // Parity with UWP: return an independent copy from the OS presenter (InkDrawingAttributes is agile,
    // so it crosses back to the UI thread) so the caller can mutate it without touching the stored
    // default.
    winrt::InkDrawingAttributes result{ nullptr };
    try
    {
        RunInkPresenterWorkItemSync(
            [&result](inking::InkPresenter const& presenter)
            {
                result = presenter.CopyDefaultDrawingAttributes();
            },
            /* pumpMessages */ false);
    }
    catch (winrt::hresult_error const& e)
    {
        // No OS presenter (creation failed or shut down): fall back to the UI-thread cache below.
        if (e.code() != E_ILLEGAL_METHOD_CALL && e.code() != RO_E_CLOSED)
        {
            throw;
        }
    }

    if (!result)
    {
        // Without an OS presenter, honor an UpdateDefaultDrawingAttributes
        // the app already made rather than handing back unrelated OS defaults. InkDrawingAttributes has
        // no Clone(), so copy the settable fields onto a fresh instance to keep the result independent.
        result = winrt::InkDrawingAttributes();
        if (auto const& cached = m_defaultDrawingAttributes)
        {
            result.Color(cached.Color());
            result.Size(cached.Size());
            result.PenTip(cached.PenTip());
            result.IgnorePressure(cached.IgnorePressure());
            result.FitToCurve(cached.FitToCurve());
            result.PenTipTransform(cached.PenTipTransform());
            result.DrawAsHighlighter(cached.DrawAsHighlighter());
        }
    }
    return result;
}

void InkPresenter::SetPredefinedConfiguration(inking::InkPresenterPredefinedConfiguration const& configuration)
{
    // Fire-and-forget: applies the OS-defined presenter configuration on the ink thread.
    QueueInkPresenterWorkItem(
        [configuration](inking::InkPresenter const& presenter)
        {
            presenter.SetPredefinedConfiguration(configuration);
        });
}

muxc::InkHighContrastAdjustment InkPresenter::HighContrastAdjustment() const noexcept
{
    return m_highContrastAdjustment;
}

void InkPresenter::HighContrastAdjustment(muxc::InkHighContrastAdjustment const& value)
{
    m_highContrastAdjustment = value;

    // Map the MUXC mirror enum to the OS enum (identical values) for the ink thread.
    auto osValue = static_cast<inking::InkHighContrastAdjustment>(static_cast<int32_t>(value));
    QueueInkPresenterWorkItem(
        [osValue](inking::InkPresenter const& presenter)
        {
            presenter.HighContrastAdjustment(osValue);
        });
}

muxc::InkStrokeContainer InkPresenter::StrokeContainer()
{
    if (!m_strokeContainer)
    {
        m_strokeContainer = winrt::make<InkStrokeContainer>(*this);
    }

    return m_strokeContainer;
}

// UWP parity: InkPresenter.StrokeContainer is settable. Assigning another presenter's container shares one
// OS container between them (both render and edit the same strokes); assigning a stand-alone container
// (new InkStrokeContainer()) moves its strokes into this presenter. The OS container is thread-affine, so
// sharing requires both presenters on the same ink thread; otherwise the strokes are copied in instead.
// The previous container keeps working: if no other presenter shares it, it becomes stand-alone holding a
// snapshot of the strokes it had.
void InkPresenter::StrokeContainer(muxc::InkStrokeContainer const& value)
{
    if (!value)
    {
        throw winrt::hresult_invalid_argument(L"StrokeContainer cannot be null.");
    }
    if (IsCustomDryingActive())
    {
        throw winrt::hresult_illegal_method_call(L"StrokeContainer cannot be set while custom drying is active.");
    }

    auto current = StrokeContainer();
    if (value == current)
    {
        return;
    }

    auto oldImpl = winrt::get_self<::InkStrokeContainer>(current);
    auto newImpl = winrt::get_self<::InkStrokeContainer>(value);

    // Snapshot the outgoing contents before the switch so the detached container keeps them. The detached
    // OS container is built on this (the app's) thread, where its stand-alone calls will normally run.
    std::optional<ContainerContents> detachedContents;
    if (oldImpl->IsSoleOwner(*this))
    {
        RunInkPresenterWorkItemSync(
            [&detachedContents](inking::InkPresenter const& presenter)
            {
                detachedContents = SnapshotContents(RequireStrokeContainer(presenter));
            },
            /* pumpMessages */ false);
    }

    winrt::weak_ref<muxc::InkPresenter> sharedOwner{ nullptr };
    std::optional<ContainerContents> incomingContents;
    if (auto otherOwner = newImpl->GetOwner())
    {
        auto otherImpl = winrt::get_self<::InkPresenter>(otherOwner);
        if (otherImpl->m_inkHost.get() != m_inkHost.get())
        {
            throw winrt::hresult_invalid_argument(
                L"A StrokeContainer can only be shared between InkPresenters on the same thread.");
        }
        if (otherImpl->IsCustomDryingActive())
        {
            throw winrt::hresult_illegal_method_call(L"The source InkPresenter has custom drying active.");
        }
        sharedOwner = otherOwner;
    }
    else if (auto standalone = newImpl->GetStandaloneContainer())
    {
        incomingContents = SnapshotContents(standalone);
    }
    else
    {
        throw winrt::hresult_error(RO_E_CLOSED, L"The StrokeContainer's InkPresenter has been destroyed.");
    }

    // On the ink thread: either adopt the other presenter's OS container (same thread, so it can be shared
    // directly) or build a new one there from the stand-alone container's contents.
    RunInkPresenterWorkItemSync(
        [&sharedOwner, &incomingContents](inking::InkPresenter const& presenter)
        {
            if (incomingContents)
            {
                presenter.StrokeContainer(BuildContainer(*incomingContents));
                return;
            }
            auto other = sharedOwner.get();
            inking::InkPresenter otherOs{ nullptr };
            if (other)
            {
                otherOs = winrt::get_self<::InkPresenter>(other)->m_osPresenter;
            }
            if (!otherOs)
            {
                throw winrt::hresult_error(RO_E_CLOSED, L"The StrokeContainer's InkPresenter has been destroyed.");
            }
            presenter.StrokeContainer(RequireStrokeContainer(otherOs));
        },
        /* pumpMessages */ false);

    newImpl->AddOwner(*this);
    oldImpl->RemoveOwner(*this, detachedContents ? BuildContainer(*detachedContents) : nullptr);
    m_strokeContainer = value;
}

muxc::InkInputProcessingConfiguration InkPresenter::InputProcessingConfiguration()
{
    if (!m_inputProcessingConfiguration)
    {
        m_inputProcessingConfiguration = winrt::make<InkInputProcessingConfiguration>(*this);
    }

    return m_inputProcessingConfiguration;
}

muxc::InkInputConfiguration InkPresenter::InputConfiguration()
{
    if (!m_inputConfiguration)
    {
        m_inputConfiguration = winrt::make<InkInputConfiguration>(*this);
    }

    return m_inputConfiguration;
}

muxc::InkStrokeInput InkPresenter::StrokeInput()
{
    return m_strokeInput;
}

muxc::InkUnprocessedInput InkPresenter::UnprocessedInput()
{
    return m_unprocessedInput;
}

muxc::InkSynchronizer InkPresenter::ActivateCustomDrying()
{
    // Idempotent (UWP parity): activate once; repeated calls return the same synchronizer.
    if (m_customDrySynchronizer)
    {
        return m_customDrySynchronizer;
    }

    // Created on the UI (calling) thread, where the app invokes it - a proxy created on the ink thread
    // crashes when called cross-apartment.
    auto customDrySynchronizer = winrt::make<InkSynchronizer>(winrt::weak_ref<muxc::InkPresenter>{ *this });

    // UWP parity: the OS rejects this with E_ILLEGAL_METHOD_CALL once ink input has activated (first
    // non-zero SetSize), and the app owns that ordering - activate before the first layout pass.
    try
    {
        RunInkPresenterWorkItemSync(
            [&](inking::InkPresenter const& osPresenter)
            {
                winrt::get_self<::InkSynchronizer>(customDrySynchronizer)->Initialize(osPresenter.ActivateCustomDrying());
            },
            /* pumpMessages */ false);
    }
    catch (winrt::hresult_error const& e)
    {
        // Recoverable API misuse (too late, or no presenter yet): activation never proceeded and the
        // caller can retry on a fresh canvas. That is a cancelled activation, not a hard failure.
        InkTelemetry::ReportError(
            InkTelemetry::ErrorCategory::ApiMisuse,
            InkTelemetry::Operation::ActivateCustomDrying,
            true /* isRecoverable */,
            e.code());
        InkTelemetry::ReportCustomDryingActivation(InkTelemetry::Result::Cancelled, e.code());
        throw;
    }

    m_customDrySynchronizer = customDrySynchronizer;

    // The OS presenter no longer has a container. If the app shared this presenter's container with
    // another presenter, stop routing that container's calls through this one.
    if (m_strokeContainer)
    {
        auto containerImpl = winrt::get_self<::InkStrokeContainer>(m_strokeContainer);
        if (!containerImpl->IsSoleOwner(*this))
        {
            containerImpl->RemoveOwner(*this, nullptr);
            m_strokeContainer = nullptr;
        }
    }

    InkTelemetry::ReportCustomDryingActivation(InkTelemetry::Result::Success);
    return m_customDrySynchronizer;
}

muxc::CoreWetStrokeUpdateSource InkPresenter::GetWetStrokeUpdateSource()
{
    {
        std::scoped_lock lock(m_wetStrokeUpdateSourceLock);
        if (m_wetStrokeUpdateSource)
        {
            return m_wetStrokeUpdateSource;
        }
    }

    // Create and attach on the ink thread, the only thread the OS source accepts handlers on. Create can be called
    // from any thread (an app can call it inside another wet-stroke callback, which runs on the ink thread), and all
    // first uses end up in this ink-thread work item, which runs one at a time. Checking the cache again inside it
    // makes every caller get the one source; none replaces another's.
    muxc::CoreWetStrokeUpdateSource result{ nullptr };
    try
    {
        RunInkPresenterWorkItemSync(
            [&](inking::InkPresenter const& osPresenter)
            {
                std::scoped_lock lock(m_wetStrokeUpdateSourceLock);
                if (!m_wetStrokeUpdateSource)
                {
                    auto source = winrt::make<::CoreWetStrokeUpdateSource>(winrt::weak_ref<muxc::InkPresenter>{ *this });
                    winrt::get_self<::CoreWetStrokeUpdateSource>(source)->Attach(inking::Core::CoreWetStrokeUpdateSource::Create(osPresenter));
                    m_wetStrokeUpdateSource = source;
                }
                result = m_wetStrokeUpdateSource;
            },
            /* pumpMessages */ false);
    }
    catch (winrt::hresult_error const& e)
    {
        InkTelemetry::ReportError(
            InkTelemetry::ErrorCategory::ApiMisuse,
            InkTelemetry::Operation::CreateWetStrokeUpdateSource,
            true /* isRecoverable */,
            e.code());
        throw;
    }
    return result;
}

// -- CoreWetStrokeUpdateSource mirror --------------------------------------------------------------

muxc::CoreWetStrokeUpdateSource CoreWetStrokeUpdateSource::Create(muxc::InkPresenter const& inkPresenter)
{
    if (!inkPresenter)
    {
        throw winrt::hresult_invalid_argument(L"inkPresenter");
    }
    return winrt::get_self<::InkPresenter>(inkPresenter)->GetWetStrokeUpdateSource();
}

void CoreWetStrokeUpdateSource::Attach(inking::Core::CoreWetStrokeUpdateSource const& osSource)
{
    m_osSource = osSource;

    // Runs on the ink thread inside the OS callback, so handlers see and change the live wet stroke.
    auto forward = [weakSelf = get_weak()](winrt::event<Handler> CoreWetStrokeUpdateSource::* wetStrokeEvent)
    {
        return [weakSelf, wetStrokeEvent](inking::Core::CoreWetStrokeUpdateSource const&, inking::Core::CoreWetStrokeUpdateEventArgs const& args)
        {
            if (auto self = weakSelf.get())
            {
                (self.get()->*wetStrokeEvent)(*self, args);
            }
        };
    };

    m_osTokens[0] = m_osSource.WetStrokeStarting(forward(&CoreWetStrokeUpdateSource::m_wetStrokeStarting));
    m_osTokens[1] = m_osSource.WetStrokeContinuing(forward(&CoreWetStrokeUpdateSource::m_wetStrokeContinuing));
    m_osTokens[2] = m_osSource.WetStrokeStopping(forward(&CoreWetStrokeUpdateSource::m_wetStrokeStopping));
    m_osTokens[3] = m_osSource.WetStrokeCompleted(forward(&CoreWetStrokeUpdateSource::m_wetStrokeCompleted));
    m_osTokens[4] = m_osSource.WetStrokeCanceled(forward(&CoreWetStrokeUpdateSource::m_wetStrokeCanceled));
}

inking::Core::CoreWetStrokeUpdateSource CoreWetStrokeUpdateSource::Detach() noexcept
{
    if (m_osSource)
    {
        m_osSource.WetStrokeStarting(std::exchange(m_osTokens[0], {}));
        m_osSource.WetStrokeContinuing(std::exchange(m_osTokens[1], {}));
        m_osSource.WetStrokeStopping(std::exchange(m_osTokens[2], {}));
        m_osSource.WetStrokeCompleted(std::exchange(m_osTokens[3], {}));
        m_osSource.WetStrokeCanceled(std::exchange(m_osTokens[4], {}));
    }
    return std::exchange(m_osSource, nullptr);
}

// -- InkSynchronizer mirror -----------------------------------------------------------------------
// Owns the OS InkSynchronizer (adopted on the ink thread from the presenter's OS ActivateCustomDrying)
// and marshals its BeginDry/EndDry onto the ink thread through the owning InkPresenter proxy's work
// queue. UWP hands the app the OS object directly; this proxy exists only because that object is
// ink-thread affine, so it forwards both calls and keeps no dry-transaction state of its own.
// No-ops once the owning presenter has been shut down (an app's dry pass can race the canvas teardown).

winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> InkSynchronizer::BeginDry()
{
    std::vector<inking::InkStroke> strokes;
    try
    {
        RunOnInkHostThreadSync(m_owner,
            [strongThis = get_strong(), &strokes](inking::InkPresenter const&)
            {
                if (!strongThis->m_osSynchronizer)
                {
                    return;
                }
                auto dry = strongThis->m_osSynchronizer.BeginDry();
                if (dry && dry.Size())
                {
                    strokes.resize(dry.Size(), nullptr);
                    dry.GetMany(0, strokes);
                }
            },
            /* pumpMessages */ false);
    }
    catch (winrt::hresult_error const& e)
    {
        if (e.code() != RO_E_CLOSED)
        {
            throw;
        }
    }
    // Build the returned collection on the calling (UI) thread so the app is never handed an
    // ink-thread-affine object.
    return winrt::single_threaded_vector<inking::InkStroke>(std::move(strokes)).GetView();
}

void InkSynchronizer::EndDry()
{
    try
    {
        RunOnInkHostThreadSync(m_owner,
            [strongThis = get_strong()](inking::InkPresenter const&)
            {
                if (strongThis->m_osSynchronizer)
                {
                    strongThis->m_osSynchronizer.EndDry();
                }
            },
            /* pumpMessages */ false);
    }
    catch (winrt::hresult_error const& e)
    {
        if (e.code() != RO_E_CLOSED)
        {
            throw;
        }
    }
}

winrt::event_token InkPresenter::StrokesCollected(winrt::Windows::Foundation::TypedEventHandler<muxc::InkPresenter, muxc::InkStrokesCollectedEventArgs> const& handler)
{
    return m_strokesCollectedEvent.add(handler);
}

void InkPresenter::StrokesCollected(winrt::event_token const& token)
{
    m_strokesCollectedEvent.remove(token);
}

winrt::event_token InkPresenter::StrokesErased(winrt::Windows::Foundation::TypedEventHandler<muxc::InkPresenter, muxc::InkStrokesErasedEventArgs> const& handler)
{
    return m_strokesErasedEvent.add(handler);
}

void InkPresenter::StrokesErased(winrt::event_token const& token)
{
    m_strokesErasedEvent.remove(token);
}

// Runs on the ink thread as soon as an OS presenter is created: once from Start's work item, and again
// from ActivateCustomDrying when it swaps in a freshly-created presenter to activate custom drying. The
// proxy adopts the given OS presenter and (re)establishes everything about it from here on: initial
// configuration and the stroke-event forwarding path. Safe to run more than once - it always targets
// the passed-in presenter, and the previously-adopted one is released when m_osPresenter is reassigned.
void InkPresenter::InitializeOsPresenter(inking::InkPresenter const& osPresenter)
{
    m_osPresenter = osPresenter;

    // Initial input devices: pen only, matching the UWP InkCanvas default. A local constant (not a
    // cross-thread read of the UI-thread cache) so there is no race; any app override queued via
    // InputDeviceTypes() runs after this on the ink thread and wins.
    osPresenter.InputDeviceTypes(winrt::CoreInputDeviceTypes::Pen);

    // Weak ref to this proxy (as the projected type) for the UI-thread re-raise. A strong ref would
    // form a cycle (OS presenter -> handler -> proxy -> OS presenter). Typed as muxc::InkPresenter so
    // get_self<::InkPresenter> below resolves the implementation.
    winrt::weak_ref<muxc::InkPresenter> weakSelf{ *this };
    auto uiDispatcher = m_uiDispatcher;

    // Single UI-thread marshaling helper for every OS ink-thread event below: re-locks a strong
    // self on the UI thread and runs 'fn' with it (no-op if the dispatcher is gone or the proxy was
    // destroyed). Replaces the per-event weakSelf/TryEnqueue/get() boilerplate.
    auto marshalToUi = [weakSelf, uiDispatcher](auto&& fn)
    {
        if (!uiDispatcher)
        {
            return;
        }
        uiDispatcher.TryEnqueue([weakSelf, fn = std::forward<decltype(fn)>(fn)]() mutable
            {
                if (auto strong = weakSelf.get())
                {
                    fn(winrt::get_self<::InkPresenter>(strong));
                }
            });
    };

    // Subscribe to the OS presenter's stroke events on the ink thread. InkStroke is agile, so we
    // snapshot the strokes here, marshal to the UI thread, and re-raise our own events there.
    // Handlers are attached eagerly and are harmless when the app never subscribes to our events.
    auto strokesCollectedToken = osPresenter.StrokesCollected(
        [marshalToUi, weakSelf](inking::InkPresenter const&, inking::InkStrokesCollectedEventArgs const& args)
        {
            auto strokes = args.Strokes();
            std::vector<inking::InkStroke> snapshot(strokes.Size(), nullptr);
            strokes.GetMany(0, snapshot);

            marshalToUi([snapshot = std::move(snapshot)](::InkPresenter* self) mutable
                {
                    self->RaiseStrokesCollected(
                        winrt::single_threaded_vector<inking::InkStroke>(std::move(snapshot)).GetView());
                });
        });

    auto strokesErasedToken = osPresenter.StrokesErased(
        [marshalToUi](inking::InkPresenter const&, inking::InkStrokesErasedEventArgs const& args)
        {
            auto strokes = args.Strokes();
            std::vector<inking::InkStroke> snapshot(strokes.Size(), nullptr);
            strokes.GetMany(0, snapshot);

            marshalToUi([snapshot = std::move(snapshot)](::InkPresenter* self) mutable
                {
                    self->RaiseStrokesErased(
                        winrt::single_threaded_vector<inking::InkStroke>(std::move(snapshot)).GetView());
                });
        });

    // Subscribe to the OS presenter's raw pointer-input events (InkStrokeInput / InkUnprocessedInput)
    // and re-raise them on the UI thread through our mirror proxies. The OS PointerEventArgs is
    // passed through unchanged. NOTE: because delivery is marshaled to the UI thread, the
    // args.Handled round-trip back to the OS is best-effort (the OS has already proceeded).
    auto osStrokeInput = osPresenter.StrokeInput();
    auto marshalStroke = [marshalToUi](void (::InkStrokeInput::* raise)(winrt::Windows::UI::Core::PointerEventArgs const&))
    {
        return [marshalToUi, raise](inking::InkStrokeInput const&, winrt::Windows::UI::Core::PointerEventArgs const& args)
        {
            // PointerEventArgs is not agile; capture an agile reference so the UI-thread read
            // marshals through a proxy instead of touching the ink-thread object directly (which
            // would risk RPC_E_WRONG_THREAD or a recycled args).
            winrt::agile_ref<winrt::Windows::UI::Core::PointerEventArgs> agileArgs{ args };
            marshalToUi([agileArgs, raise](::InkPresenter* self)
                {
                    if (self->m_strokeInput)
                    {
                        (winrt::get_self<::InkStrokeInput>(self->m_strokeInput)->*raise)(agileArgs.get());
                    }
                });
        };
    };
    auto strokeStartedToken = osStrokeInput.StrokeStarted(marshalStroke(&::InkStrokeInput::RaiseStrokeStarted));
    auto strokeContinuedToken = osStrokeInput.StrokeContinued(marshalStroke(&::InkStrokeInput::RaiseStrokeContinued));
    auto strokeEndedToken = osStrokeInput.StrokeEnded(marshalStroke(&::InkStrokeInput::RaiseStrokeEnded));
    auto strokeCanceledToken = osStrokeInput.StrokeCanceled(marshalStroke(&::InkStrokeInput::RaiseStrokeCanceled));

    auto osUnprocessed = osPresenter.UnprocessedInput();
    auto marshalUnproc = [marshalToUi](void (::InkUnprocessedInput::* raise)(winrt::Windows::UI::Core::PointerEventArgs const&))
    {
        return [marshalToUi, raise](inking::InkUnprocessedInput const&, winrt::Windows::UI::Core::PointerEventArgs const& args)
        {
            // PointerEventArgs is not agile; capture an agile reference so the UI-thread read
            // marshals through a proxy instead of touching the ink-thread object directly (which
            // would risk RPC_E_WRONG_THREAD or a recycled args).
            winrt::agile_ref<winrt::Windows::UI::Core::PointerEventArgs> agileArgs{ args };
            marshalToUi([agileArgs, raise](::InkPresenter* self)
                {
                    if (self->m_unprocessedInput)
                    {
                        (winrt::get_self<::InkUnprocessedInput>(self->m_unprocessedInput)->*raise)(agileArgs.get());
                    }
                });
        };
    };
    auto pointerEnteredToken = osUnprocessed.PointerEntered(marshalUnproc(&::InkUnprocessedInput::RaisePointerEntered));
    auto pointerHoveredToken = osUnprocessed.PointerHovered(marshalUnproc(&::InkUnprocessedInput::RaisePointerHovered));
    auto pointerExitedToken = osUnprocessed.PointerExited(marshalUnproc(&::InkUnprocessedInput::RaisePointerExited));
    auto pointerPressedToken = osUnprocessed.PointerPressed(marshalUnproc(&::InkUnprocessedInput::RaisePointerPressed));
    auto pointerMovedToken = osUnprocessed.PointerMoved(marshalUnproc(&::InkUnprocessedInput::RaisePointerMoved));
    auto pointerReleasedToken = osUnprocessed.PointerReleased(marshalUnproc(&::InkUnprocessedInput::RaisePointerReleased));
    auto pointerLostToken = osUnprocessed.PointerLost(marshalUnproc(&::InkUnprocessedInput::RaisePointerLost));

    // Kept so Shutdown can revoke every registration on the ink thread before the OS objects go away;
    // otherwise the OS presenter keeps calling handlers for a canvas that no longer exists.
    m_osEventRemovers = {
        [osPresenter, strokesCollectedToken]() { osPresenter.StrokesCollected(strokesCollectedToken); },
        [osPresenter, strokesErasedToken]() { osPresenter.StrokesErased(strokesErasedToken); },
        [osStrokeInput, strokeStartedToken, strokeContinuedToken, strokeEndedToken, strokeCanceledToken]()
        {
            osStrokeInput.StrokeStarted(strokeStartedToken);
            osStrokeInput.StrokeContinued(strokeContinuedToken);
            osStrokeInput.StrokeEnded(strokeEndedToken);
            osStrokeInput.StrokeCanceled(strokeCanceledToken);
        },
        [osUnprocessed, pointerEnteredToken, pointerHoveredToken, pointerExitedToken, pointerPressedToken, pointerMovedToken, pointerReleasedToken, pointerLostToken]()
        {
            osUnprocessed.PointerEntered(pointerEnteredToken);
            osUnprocessed.PointerHovered(pointerHoveredToken);
            osUnprocessed.PointerExited(pointerExitedToken);
            osUnprocessed.PointerPressed(pointerPressedToken);
            osUnprocessed.PointerMoved(pointerMovedToken);
            osUnprocessed.PointerReleased(pointerReleasedToken);
            osUnprocessed.PointerLost(pointerLostToken);
        },
    };
}

void InkPresenter::RaiseStrokesCollected(winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> const& strokes)
{
    m_strokesCollectedEvent(*this, *winrt::make_self<InkStrokesCollectedEventArgs>(strokes));
}

void InkPresenter::RaiseStrokesErased(winrt::Windows::Foundation::Collections::IVectorView<inking::InkStroke> const& strokes)
{
    m_strokesErasedEvent(*this, *winrt::make_self<InkStrokesErasedEventArgs>(strokes));
}

// Shows/hides the ruler stencil. The InkPresenterRuler is constructed against the OS presenter, so it is
// created on first enable on the ink thread; m_inkRuler is only assigned inside these serialized
// ink-thread work items.
void InkPresenter::SetRulerEnabled(bool enabled)
{
    // Capture a strong ref to this proxy (rather than raw 'this') so the m_inkRuler member
    // stays alive for the duration of the async ink-thread work item.
    QueueInkPresenterWorkItem(
        [strongThis = get_strong(), enabled](inking::InkPresenter const& presenter)
        {
            if (enabled && !strongThis->m_inkRuler)
            {
                strongThis->m_inkRuler = inking::InkPresenterRuler(presenter);
            }
            if (strongThis->m_inkRuler)
            {
                strongThis->m_inkRuler.IsVisible(enabled);
            }
        });
}

// Shows/hides the protractor stencil. Mirrors SetRulerEnabled.
void InkPresenter::SetProtractorEnabled(bool enabled)
{
    QueueInkPresenterWorkItem(
        [strongThis = get_strong(), enabled](inking::InkPresenter const& presenter)
        {
            if (enabled && !strongThis->m_inkProtractor)
            {
                strongThis->m_inkProtractor = inking::InkPresenterProtractor(presenter);
            }
            if (strongThis->m_inkProtractor)
            {
                strongThis->m_inkProtractor.IsVisible(enabled);
            }
        });
}

inking::InkPresenterRuler InkPresenter::EnsureRuler()
{
    inking::InkPresenterRuler ruler{ nullptr };
    try
    {
        RunInkPresenterWorkItemSync(
            [&ruler, strongThis = get_strong()](inking::InkPresenter const& presenter)
            {
                if (!strongThis->m_inkRuler)
                {
                    strongThis->m_inkRuler = inking::InkPresenterRuler(presenter);
                }
                ruler = strongThis->m_inkRuler;
            },
            /* pumpMessages */ false);
    }
    catch (winrt::hresult_error const& e)
    {
        // Documented contract: null when there is no OS presenter.
        if (e.code() != E_ILLEGAL_METHOD_CALL && e.code() != RO_E_CLOSED)
        {
            throw;
        }
    }
    return ruler;
}

inking::InkPresenterProtractor InkPresenter::EnsureProtractor()
{
    inking::InkPresenterProtractor protractor{ nullptr };
    try
    {
        RunInkPresenterWorkItemSync(
            [&protractor, strongThis = get_strong()](inking::InkPresenter const& presenter)
            {
                if (!strongThis->m_inkProtractor)
                {
                    strongThis->m_inkProtractor = inking::InkPresenterProtractor(presenter);
                }
                protractor = strongThis->m_inkProtractor;
            },
            /* pumpMessages */ false);
    }
    catch (winrt::hresult_error const& e)
    {
        if (e.code() != E_ILLEGAL_METHOD_CALL && e.code() != RO_E_CLOSED)
        {
            throw;
        }
    }
    return protractor;
}

InkPresenter::StencilState InkPresenter::GetStencilState()
{
    StencilState state;
    try
    {
        // m_inkRuler / m_inkProtractor are only assigned on the ink thread, and the OS stencils are bound to it.
        RunInkPresenterWorkItemSync(
            [&state, strongThis = get_strong()](inking::InkPresenter const&)
            {
                if (auto const& ruler = strongThis->m_inkRuler)
                {
                    state.hasRuler = true;
                    state.isRulerVisible = ruler.IsVisible();
                }
                if (auto const& protractor = strongThis->m_inkProtractor)
                {
                    state.hasProtractor = true;
                    state.isProtractorVisible = protractor.IsVisible();
                }
            },
            /* pumpMessages */ false);
    }
    catch (winrt::hresult_error const& e)
    {
        if (e.code() != E_ILLEGAL_METHOD_CALL && e.code() != RO_E_CLOSED)
        {
            throw;
        }
    }
    return state;
}

// ---------------------------------------------------------------------------
// InkPresenterRuler / InkPresenterProtractor
// ---------------------------------------------------------------------------

namespace
{
    ::InkPresenter* RequirePresenter(muxc::InkPresenter const& inkPresenter)
    {
        if (!inkPresenter)
        {
            throw winrt::hresult_invalid_argument(L"inkPresenter cannot be null.");
        }
        return winrt::get_self<::InkPresenter>(inkPresenter);
    }
}

// Every mirror constructed for a presenter fronts the same OS stencil (one per presenter), so the toolbar's
// ruler and one the app creates stay in sync, as with UWP's single per-presenter stencil instance.
InkPresenterRuler::InkPresenterRuler(muxc::InkPresenter const& inkPresenter)
    : InkStencilMirror(inkPresenter)
{
    if (!RequirePresenter(inkPresenter)->EnsureRuler())
    {
        throw winrt::hresult_illegal_method_call(L"The InkPresenter is not active (its InkCanvas has not been loaded).");
    }
}

InkPresenterProtractor::InkPresenterProtractor(muxc::InkPresenter const& inkPresenter)
    : InkStencilMirror(inkPresenter)
{
    if (!RequirePresenter(inkPresenter)->EnsureProtractor())
    {
        throw winrt::hresult_illegal_method_call(L"The InkPresenter is not active (its InkCanvas has not been loaded).");
    }
}

namespace winrt::Microsoft::UI::Xaml::Controls
{
    // CoreWetStrokeUpdateSource has a static (Create); the others are app-constructible (UWP parity).
    CppWinRTActivatableClassWithBasicFactory(CoreWetStrokeUpdateSource)
    CppWinRTActivatableClassWithBasicFactory(InkStrokeContainer)
    CppWinRTActivatableClassWithBasicFactory(InkPresenterRuler)
    CppWinRTActivatableClassWithBasicFactory(InkPresenterProtractor)
}

#include "CoreWetStrokeUpdateSource.g.cpp"
#include "InkStrokeContainer.g.cpp"
#include "InkPresenterRuler.g.cpp"
#include "InkPresenterProtractor.g.cpp"
