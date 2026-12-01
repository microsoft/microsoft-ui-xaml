// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "InkCommitScheduler.h"
#include <winrt/Microsoft.UI.Composition.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <algorithm>

namespace
{
    // How many times a private-device dry commit restarts its wait for a newer dry request before it commits
    // anyway. Back-to-back strokes rarely need more than one restart; the cap bounds the delay under
    // continuous drying.
    constexpr uint32_t c_maxRestarts = 3;

    // Commits if the frame pipeline makes no progress for this long (no ticks while minimized, a lost
    // compositor commit completion). Not a pacing delay: with frames arriving, a request completes within
    // a few frames and the watchdog never fires.
    constexpr std::chrono::milliseconds c_watchdogInterval{ 250 };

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

    void TraceFailure(wchar_t const* what, HRESULT hr) noexcept
    {
        wchar_t message[160];
        swprintf_s(message, L"InkCommitScheduler: %s failed (hr=0x%08X).\n", what, static_cast<unsigned int>(hr));
        OutputDebugStringW(message);
    }
}

std::shared_ptr<InkCommitScheduler> InkCommitScheduler::Create(
    HostDevice hostDevice,
    winrt::com_ptr<IDCompositionDevice2> const& device,
    winrt::Microsoft::UI::Dispatching::DispatcherQueue const& uiDispatcher)
{
    return std::make_shared<InkCommitScheduler>(hostDevice, device, uiDispatcher);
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

// Can run on the ink thread when the handler holds the last reference. Close has already removed every
// UI-thread registration by then; posted work items hold a strong reference, so none is outstanding.
InkCommitScheduler::~InkCommitScheduler() = default;

winrt::com_ptr<IInkCommitRequestHandler> InkCommitScheduler::CreateCommitRequestHandler()
{
    return winrt::make_self<CommitRequestHandler>(shared_from_this()).as<IInkCommitRequestHandler>();
}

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

void InkCommitScheduler::RequestStructuralCommit() noexcept
{
    m_structuralRequested.store(true);
    if (m_closed.load())
    {
        CommitDirectly();
        return;
    }

    bool onUiThread = false;
    try
    {
        onUiThread = m_uiDispatcher.HasThreadAccess();
    }
    catch (...)
    {
    }

    if (onUiThread)
    {
        ProcessRequests();
    }
    else
    {
        PostToUiThread();
    }
}

// Any thread. Coalesces: one queued ProcessRequests picks up every request made before it runs.
void InkCommitScheduler::PostToUiThread() noexcept
{
    if (m_postQueued.exchange(true))
    {
        return;
    }

    bool queued = false;
    try
    {
        queued = m_uiDispatcher.TryEnqueue([self = shared_from_this()]()
            {
                self->m_postQueued.store(false);
                self->ProcessRequests();
            });
    }
    catch (...)
    {
    }

    if (!queued)
    {
        // The UI thread is shutting down: there is no XAML frame left to synchronize with.
        m_postQueued.store(false);
        CommitDirectly();
    }
}

// UI thread.
void InkCommitScheduler::ProcessRequests() noexcept
{
    if (m_closed.load())
    {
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
        Arm();
    }
    else if (structuralPending)
    {
        CommitNow();
    }
}

// UI thread. Starts waiting for XAML's next frame.
void InkCommitScheduler::Arm() noexcept
{
    m_phase = Phase::WaitingForXamlFrame;
    m_renderingWithoutRendered = false;
    HookFrameEvents();
    if (m_phase == Phase::WaitingForXamlFrame)
    {
        RestartWatchdog();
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
    catch (...)
    {
        TraceFailure(L"subscribing to XAML frame events", winrt::to_hresult());
        CommitNow();
        FinishWait();
    }
}

void InkCommitScheduler::UnhookFrameEvents() noexcept
{
    using winrt::Microsoft::UI::Xaml::Media::CompositionTarget;
    if (m_renderingToken)
    {
        try
        {
            CompositionTarget::Rendering(m_renderingToken);
        }
        catch (...)
        {
        }
        m_renderingToken = {};
    }
    if (m_renderedToken)
    {
        try
        {
            CompositionTarget::Rendered(m_renderedToken);
        }
        catch (...)
        {
        }
        m_renderedToken = {};
    }
}

// UI thread, start of every XAML tick (raised whether or not the tick submits a frame).
void InkCommitScheduler::OnRendering() noexcept
{
    if (m_phase != Phase::WaitingForXamlFrame)
    {
        return;
    }

    if (m_renderingWithoutRendered)
    {
        // The previous tick raised Rendering but never Rendered: XAML had nothing to submit, so no XAML frame
        // will carry the requests counted at that tick.
        OnXamlFrameDone(m_requestsAtRendering, false /* xamlCommitted */);
    }

    if (m_phase == Phase::WaitingForXamlFrame)
    {
        m_requestsAtRendering = m_dryRequests.load();
        m_renderingWithoutRendered = true;
    }
}

// UI thread. Rendered is raised only for a tick that submitted a frame, after XAML committed its device.
void InkCommitScheduler::OnRendered() noexcept
{
    if (m_phase != Phase::WaitingForXamlFrame || !m_renderingWithoutRendered)
    {
        // Subscribed mid-tick: the Rendering for this frame was not observed, so it is unknown which requests
        // it carried. The next tick decides.
        return;
    }
    m_renderingWithoutRendered = false;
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
            RestartWatchdog();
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
    RestartWatchdog();

    try
    {
        std::weak_ptr<InkCommitScheduler> weakThis = weak_from_this();
        auto commit = winrt::Microsoft::UI::Xaml::Media::CompositionTarget::GetCompositorForCurrentThread().RequestCommitAsync();
        // Completed may run on any thread; return to the UI thread before touching state.
        commit.Completed([weakThis, coveredRequests](auto const&, auto const&)
            {
                auto self = weakThis.lock();
                if (!self)
                {
                    return;
                }
                bool queued = false;
                try
                {
                    queued = self->m_uiDispatcher.TryEnqueue([self, coveredRequests]()
                        {
                            self->OnCompositorCommitCompleted(coveredRequests);
                        });
                }
                catch (...)
                {
                }
                if (!queued)
                {
                    self->CommitDirectly();
                }
            });
    }
    catch (...)
    {
        TraceFailure(L"Compositor.RequestCommitAsync", winrt::to_hresult());
        OnCompositorCommitCompleted(coveredRequests);
    }
}

// UI thread. PrivateDevice only.
void InkCommitScheduler::OnCompositorCommitCompleted(uint64_t coveredRequests) noexcept
{
    if (m_phase != Phase::WaitingForCompositorCommit)
    {
        // The watchdog or Close already committed.
        return;
    }

    if (m_dryRequests.load() > coveredRequests && m_restarts < c_maxRestarts)
    {
        // A newer stroke was dried after the frame we waited for began, so its dry content may not be on screen
        // yet, and committing now would also commit its wet-stroke removal. Wait for the next frame instead.
        ++m_restarts;
        Arm();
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
    const HRESULT hr = m_device->Commit();
    if (FAILED(hr))
    {
        TraceFailure(L"IDCompositionDevice2::Commit", hr);
    }
    // Even a failed commit is not retried: the device is lost or closed, and DirectInk recovers on re-bind.
    m_completedDryRequests = (std::max)(m_completedDryRequests, requests);
}

// UI thread. Ends the current wait and starts the next one if requests arrived during it.
void InkCommitScheduler::FinishWait() noexcept
{
    UnhookFrameEvents();
    StopWatchdog();
    m_phase = Phase::Idle;
    m_restarts = 0;

    if (m_dryRequests.load() > m_completedDryRequests || m_structuralRequested.load())
    {
        ProcessRequests();
    }
}

void InkCommitScheduler::RestartWatchdog() noexcept
{
    try
    {
        if (!m_watchdog)
        {
            m_watchdog = m_uiDispatcher.CreateTimer();
            m_watchdog.IsRepeating(false);
            m_watchdog.Interval(c_watchdogInterval);
            std::weak_ptr<InkCommitScheduler> weakThis = weak_from_this();
            m_watchdog.Tick([weakThis](auto const&, auto const&)
                {
                    if (auto self = weakThis.lock())
                    {
                        self->OnWatchdog();
                    }
                });
        }
        m_watchdog.Stop();
        m_watchdog.Start();
    }
    catch (...)
    {
        TraceFailure(L"starting the watchdog", winrt::to_hresult());
    }
}

void InkCommitScheduler::StopWatchdog() noexcept
{
    if (m_watchdog)
    {
        try
        {
            m_watchdog.Stop();
        }
        catch (...)
        {
        }
    }
}

// UI thread.
void InkCommitScheduler::OnWatchdog() noexcept
{
    if (m_phase == Phase::Idle)
    {
        return;
    }
    OutputDebugStringW(L"InkCommitScheduler: no frame progress; committing the ink host device.\n");
    CommitNow();
    FinishWait();
}

// Any thread. Only used once the UI thread can no longer run the state machine.
void InkCommitScheduler::CommitDirectly() noexcept
{
    const HRESULT hr = m_device->Commit();
    if (FAILED(hr))
    {
        TraceFailure(L"IDCompositionDevice2::Commit (direct)", hr);
    }
}

void InkCommitScheduler::Close() noexcept
{
    bool onUiThread = false;
    try
    {
        onUiThread = m_uiDispatcher.HasThreadAccess();
    }
    catch (...)
    {
    }

    if (!onUiThread)
    {
        bool queued = false;
        try
        {
            queued = m_uiDispatcher.TryEnqueue([self = shared_from_this()]() { self->Close(); });
        }
        catch (...)
        {
        }
        if (queued)
        {
            return;
        }
        // No UI thread to run on: its frame events are already gone with it.
    }

    if (m_closed.exchange(true))
    {
        return;
    }

    if (onUiThread)
    {
        UnhookFrameEvents();
        StopWatchdog();
        m_watchdog = nullptr;
    }

    const bool pending = m_phase != Phase::Idle
        || m_dryRequests.load() > m_completedDryRequests
        || m_structuralRequested.exchange(false);
    m_phase = Phase::Idle;
    if (pending)
    {
        CommitDirectly();
    }
}
