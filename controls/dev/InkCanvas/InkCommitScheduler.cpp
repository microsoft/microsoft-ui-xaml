// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "InkCommitScheduler.h"
#include "InkTelemetry.h"
#include <winrt/Microsoft.UI.Composition.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <algorithm>
#include <utility>

namespace
{
    // Max wait restarts for newer dry requests.
    constexpr uint32_t c_maxRestarts = 3;

    // Commit anyway if frames stall this long.
    constexpr std::chrono::milliseconds c_frameTimeout{ 250 };

    // The handler DirectInk calls on the ink thread. It holds the scheduler strongly: DirectInk releases the
    // handler when the presenter is unbound or destroyed, and the scheduler does not reference the handler.
    struct CommitRequestHandler : winrt::implements<CommitRequestHandler, IInkCommitRequestHandler>
    {
        explicit CommitRequestHandler(std::shared_ptr<InkCommitScheduler> scheduler)
            : m_scheduler(std::move(scheduler))
        {
        }

        IFACEMETHODIMP OnCommitRequested() noexcept override
        {
            m_scheduler->RequestDryCommit();
            return S_OK;
        }

    private:
        const std::shared_ptr<InkCommitScheduler> m_scheduler;
    };
}

std::shared_ptr<InkCommitScheduler> InkCommitScheduler::Create(
    HostDevice hostDevice,
    winrt::com_ptr<IDCompositionDevice2> const& device,
    winrt::Microsoft::UI::Dispatching::DispatcherQueue const& uiDispatcher)
{
    // The constructor is private, so make_shared cannot reach it.
    return std::shared_ptr<InkCommitScheduler>(new InkCommitScheduler(hostDevice, device, uiDispatcher));
}

InkCommitScheduler::InkCommitScheduler(
    HostDevice hostDevice,
    winrt::com_ptr<IDCompositionDevice2> const& device,
    winrt::Microsoft::UI::Dispatching::DispatcherQueue const& uiDispatcher)
    : m_hostDevice(hostDevice)
    , m_device(device)
    , m_uiDispatcher(uiDispatcher)
{
}

InkCommitScheduler::~InkCommitScheduler() noexcept = default;

winrt::com_ptr<IInkCommitRequestHandler> InkCommitScheduler::CreateCommitRequestHandler()
{
    return winrt::make_self<CommitRequestHandler>(shared_from_this()).as<IInkCommitRequestHandler>();
}

// In practice the ink thread: DirectInk calls OnCommitRequested from CInkSync::EndDry. Thread-agnostic either way.
void InkCommitScheduler::RequestDryCommit() noexcept
{
    m_dryRequests.fetch_add(1);
    if (m_closed.load())
    {
        CommitDirectly();
        return;
    }
    // Always post, even from the UI thread: the app's dry content is not drawn until the caller returns.
    PostToUiThread();
}

// UI thread from InkCanvas attach/detach; ink thread from InkPresenter::BindRootVisual's work item.
void InkCommitScheduler::RequestStructuralCommit() noexcept
{
    m_structuralRequested.store(true);
    if (m_closed.load())
    {
        CommitDirectly();
        return;
    }

    if (m_uiDispatcher.HasThreadAccess())
    {
        ProcessRequests();
    }
    else
    {
        PostToUiThread();
    }
}

// Any thread. Each request posts its own work item; ProcessRequests is a no-op unless the scheduler is Idle with
// work pending, so the extra items cost nothing. Not coalescing means a request is never left behind an item the
// shutting-down dispatcher drops: every request is either queued or committed directly.
void InkCommitScheduler::PostToUiThread() noexcept
{
    // TryEnqueue returns false (it does not throw) once the dispatcher is shutting down.
    const bool queued = m_uiDispatcher.TryEnqueue([self = shared_from_this()]()
        {
            self->ProcessRequests();
        });
    if (!queued)
    {
        // The UI thread is shutting down. Nothing visual depends on this commit any more, but DirectInk polls the
        // device's batch id after a dry request and fakes later BeginDry calls until it lands. Commit so that
        // poll ends; it is cheap.
        CommitDirectly();
    }
}

// UI thread.
void InkCommitScheduler::ProcessRequests() noexcept
{
    if (m_closed.load())
    {
        MUX_ASSERT(m_phase == Phase::Idle);
        CommitDirectly();
        return;
    }

    if (m_phase != Phase::Idle)
    {
        // The wait in progress picks these up: newer dry requests are checked before it commits (restart),
        // and a structural change is carried by whatever commit ends the wait.
        return;
    }

    const bool dryPending = m_dryRequests.load() > m_completedDryRequests;
    const bool structuralPending = m_structuralRequested.exchange(false);

    if (dryPending || (structuralPending && m_hostDevice == HostDevice::XamlDevice))
    {
        // XamlDevice structural changes are committed by XAML's own frame (or by an idle tick below), so they
        // go through the same frame watch as dry requests and never commit XAML's device ahead of XAML.
        WaitForXamlFrame();
    }
    else if (structuralPending)
    {
        CommitNow();
    }
}

// UI thread. Starts waiting for XAML's next frame.
void InkCommitScheduler::WaitForXamlFrame() noexcept
{
    m_phase = Phase::WaitingForRendering;
    HookFrameEvents();
    if (IsWaitingForXamlFrame())
    {
        ResetFrameObserver();
    }
}

// UI thread. Subscribing to Rendering also keeps XAML ticking until the wait is over, so a request is never
// left waiting for a frame nobody asked for. Both are unsubscribed as soon as the wait no longer needs them.
void InkCommitScheduler::HookFrameEvents() noexcept
{
    try
    {
        using winrt::Microsoft::UI::Xaml::Media::CompositionTarget;
        std::weak_ptr<InkCommitScheduler> weakThis = weak_from_this();
        if (!m_renderingToken)
        {
            m_renderingToken = CompositionTarget::Rendering([weakThis](auto const&, auto const&)
                {
                    if (auto self = weakThis.lock())
                    {
                        self->OnRendering();
                    }
                });
        }
        if (!m_renderedToken)
        {
            m_renderedToken = CompositionTarget::Rendered([weakThis](auto const&, auto const&)
                {
                    if (auto self = weakThis.lock())
                    {
                        self->OnRendered();
                    }
                });
        }
    }
    catch (winrt::hresult_error const&)
    {
        // CompositionTarget fails once XAML has shut down on this thread (CheckActivationAllowed). There will be no
        // XAML frame, so commit now rather than leave DirectInk waiting.
        CommitNow();
        FinishWait();
    }
}

void InkCommitScheduler::UnhookFrameEvents() noexcept
{
    using winrt::Microsoft::UI::Xaml::Media::CompositionTarget;
    const auto renderingToken = std::exchange(m_renderingToken, {});
    const auto renderedToken = std::exchange(m_renderedToken, {});
    try
    {
        if (renderingToken)
        {
            CompositionTarget::Rendering(renderingToken);
        }
        if (renderedToken)
        {
            CompositionTarget::Rendered(renderedToken);
        }
    }
    catch (winrt::hresult_error const&)
    {
        // Close can run after XAML has shut down on this thread, when the last canvas is released during app exit.
        // CompositionTarget then fails (CheckActivationAllowed) and the handlers are already gone with XAML.
    }
}

// UI thread, start of every XAML tick (raised whether or not the tick submits a frame).
void InkCommitScheduler::OnRendering() noexcept
{
    if (!IsWaitingForXamlFrame())
    {
        return;
    }

    if (m_phase == Phase::WaitingForRendered)
    {
        // The previous tick raised Rendering but never Rendered: XAML had nothing to submit, so no XAML frame
        // will carry the requests counted at that tick.
        OnXamlFrameDone(m_requestsAtRendering, false /* xamlCommitted */);
    }

    // OnXamlFrameDone may have ended the wait, moved on to WaitingForCompositorCommit, or kept waiting (in either
    // sub-state) for a request that arrived after that tick began.
    if (IsWaitingForXamlFrame())
    {
        m_requestsAtRendering = m_dryRequests.load();
        m_phase = Phase::WaitingForRendered;
    }
}

// UI thread. Rendered is raised only for a tick that submitted a frame, after XAML committed its device.
void InkCommitScheduler::OnRendered() noexcept
{
    if (m_phase != Phase::WaitingForRendered)
    {
        // Subscribed mid-tick: the Rendering for this frame was not observed, so it is unknown which requests
        // it carried. The next tick decides.
        return;
    }
    m_phase = Phase::WaitingForRendering;
    OnXamlFrameDone(m_requestsAtRendering, true /* xamlCommitted */);
}

// UI thread. coveredRequests: dry requests made before the tick that just finished.
void InkCommitScheduler::OnXamlFrameDone(uint64_t coveredRequests, bool xamlCommitted) noexcept
{
    if (m_hostDevice == HostDevice::XamlDevice)
    {
        if (xamlCommitted)
        {
            // XAML's commit of its device carried the requests' edits together with the app's dry content.
            m_completedDryRequests = (std::max)(m_completedDryRequests, coveredRequests);
        }
        else
        {
            // No XAML frame to ride on. Commit the device between frames; XAML has nothing pending on it.
            CommitNow();
        }

        if (m_dryRequests.load() > m_completedDryRequests)
        {
            // A request arrived after that tick started; wait for the next frame.
            ResetFrameObserver();
        }
        else
        {
            FinishWait();
        }
        return;
    }

    // PrivateDevice: XAML has committed its frame to the lifted compositor, which still has to render and present
    // it. Wait for a lifted compositor commit to complete before committing the ink device. Stop forcing ticks.
    UnhookFrameEvents();
    m_phase = Phase::WaitingForCompositorCommit;
    // A completion that arrives after this wait has ended (frame timer, Close) must not act on a later wait.
    const uint64_t generation = ++m_waitGeneration;
    if (!ResetFrameObserver())
    {
        return;
    }

    // Completed may run on any thread; return to the UI thread before touching state.
    std::weak_ptr<InkCommitScheduler> weakThis = weak_from_this();
    try
    {
        auto commit = winrt::Microsoft::UI::Xaml::Media::CompositionTarget::GetCompositorForCurrentThread().RequestCommitAsync();
        commit.Completed([weakThis, generation, coveredRequests](auto const&, auto const&)
            {
                auto self = weakThis.lock();
                if (!self)
                {
                    return;
                }
                const bool queued = self->m_uiDispatcher.TryEnqueue([self, generation, coveredRequests]()
                    {
                        self->OnCompositorCommitCompleted(generation, coveredRequests);
                    });
                if (!queued)
                {
                    self->CommitDirectly();
                }
            });
    }
    catch (winrt::hresult_error const&)
    {
        // The compositor is closed (XAML is shutting down on this thread), or the operation was closed before its
        // handler could be set: nothing more will be presented, so do not wait for it.
        OnCompositorCommitCompleted(generation, coveredRequests);
    }
}

// UI thread. PrivateDevice only.
void InkCommitScheduler::OnCompositorCommitCompleted(uint64_t generation, uint64_t coveredRequests) noexcept
{
    if (m_phase != Phase::WaitingForCompositorCommit || generation != m_waitGeneration)
    {
        // The wait this completion belongs to already ended (the frame timer or Close committed), possibly followed by
        // a newer wait whose own RequestCommitAsync has not completed yet.
        return;
    }

    if (m_dryRequests.load() > coveredRequests && m_restarts < c_maxRestarts)
    {
        // A newer stroke was dried after the frame we waited for began, so its dry content may not be on screen
        // yet, and committing now would also commit its wet-stroke removal. Wait for the next frame instead.
        ++m_restarts;
        WaitForXamlFrame();
        return;
    }

    CommitNow();
    FinishWait();
}

// UI thread.
void InkCommitScheduler::CommitNow() noexcept
{
    // Read before committing: every request made so far has already edited the device, so this commit covers it.
    const uint64_t requests = m_dryRequests.load();
    m_structuralRequested.store(false);
    CommitDevice();
    m_completedDryRequests = (std::max)(m_completedDryRequests, requests);
}

// UI thread. Ends the current wait and starts the next one if requests arrived during it.
void InkCommitScheduler::FinishWait() noexcept
{
    UnhookFrameEvents();
    StopFrameObserver();
    m_phase = Phase::Idle;
    m_restarts = 0;

    if (m_dryRequests.load() > m_completedDryRequests || m_structuralRequested.load())
    {
        ProcessRequests();
    }
}

bool InkCommitScheduler::ResetFrameObserver() noexcept
{
    try
    {
        if (!m_frameTimer)
        {
            m_frameTimer = m_uiDispatcher.CreateTimer();
            m_frameTimer.IsRepeating(false);
            m_frameTimer.Interval(c_frameTimeout);
            std::weak_ptr<InkCommitScheduler> weakThis = weak_from_this();
            m_frameTimer.Tick([weakThis](auto const&, auto const&)
                {
                    if (auto self = weakThis.lock())
                    {
                        self->OnFrameTimer();
                    }
                });
        }
        m_frameTimer.Stop();
        m_frameTimer.Start();
        return true;
    }
    catch (winrt::hresult_error const&)
    {
        // The dispatcher is shutting down (RO_E_CLOSED), so no frame will end this wait and no timer can bound it.
        // Commit now rather than leave DirectInk waiting.
        m_frameTimer = nullptr;
        CommitNow();
        FinishWait();
        return false;
    }
}

void InkCommitScheduler::StopFrameObserver() noexcept
{
    if (m_frameTimer)
    {
        try
        {
            m_frameTimer.Stop();
        }
        catch (winrt::hresult_error const&)
        {
            // The dispatcher is shutting down and will run no more ticks; a stray one is a no-op once Idle anyway.
        }
    }
}

// UI thread.
void InkCommitScheduler::OnFrameTimer() noexcept
{
    if (m_phase == Phase::Idle)
    {
        return;
    }
    CommitNow();
    FinishWait();
}

// Any thread. Only used once the UI thread can no longer run the state machine.
void InkCommitScheduler::CommitDirectly() noexcept
{
    CommitDevice();
}

// Any thread. A failed commit is not retried: the device is lost or closed. A lost XAML device re-attaches the
// canvas on a new scheduler (EnsureXamlDeviceCommitScheduler); the failure is reported so it is not silent.
void InkCommitScheduler::CommitDevice() noexcept
{
    const HRESULT hr = m_device->Commit();
    if (FAILED(hr) && !m_commitFailureReported.exchange(true))
    {
        InkTelemetry::ReportError(
            InkTelemetry::ErrorCategory::Composition,
            InkTelemetry::Operation::CommitInk,
            true /* isRecoverable */,
            hr);
    }
}

void InkCommitScheduler::Close() noexcept
{
    if (!m_uiDispatcher.HasThreadAccess())
    {
        if (m_uiDispatcher.TryEnqueue([self = shared_from_this()]() { self->Close(); }))
        {
            return;
        }
        // No UI thread to run on, so the UI-only state machine can't be read here. Its frame events are already
        // gone with the thread; flush with only the atomics. An extra commit is harmless.
        if (!m_closed.exchange(true))
        {
            m_structuralRequested.store(false);
            CommitDirectly();
        }
        return;
    }

    if (m_closed.exchange(true))
    {
        return;
    }

    UnhookFrameEvents();
    StopFrameObserver();
    m_frameTimer = nullptr;

    const bool pending = m_phase != Phase::Idle
        || m_dryRequests.load() > m_completedDryRequests
        || m_structuralRequested.exchange(false);
    m_phase = Phase::Idle;
    if (pending)
    {
        CommitDirectly();
    }
}
