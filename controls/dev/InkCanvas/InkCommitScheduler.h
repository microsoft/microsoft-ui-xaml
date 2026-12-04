// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <dcomp.h>
#include <inkpresenterdesktop.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <atomic>
#include <cstdint>
#include <memory>

// Commits the composition device that hosts the ink root visual (the "host device").
//
// DirectInk edits the host device but never commits it; it asks us via IInkCommitRequestHandler::OnCommitRequested.
// This class decides when that commit happens, so a custom-dry wet-stroke removal becomes visible in the same frame
// as the app's dry ink (no blank or doubled frame):
// - XamlDevice (system compositor): the edit rides on XAML's next frame commit. Commit ourselves only on idle ticks.
// - PrivateDevice (lifted compositor, splice fallback): commit after XAML's frame and a lifted compositor commit.
// Structural changes (attach, detach, re-bind) are committed promptly. A frame timer bounds every wait.
//
// One instance per host device per UI thread, shared by that thread's canvases (owned by ThreadData).
// Threading: Request* and Close on any thread; all state, frame events, the timer and commits on the UI thread.
// If the UI dispatcher has shut down, requests commit directly.
class InkCommitScheduler : public std::enable_shared_from_this<InkCommitScheduler>
{
public:
    enum class HostDevice
    {
        // The system composition device XAML itself commits every frame (system engine).
        XamlDevice,
        // A separate dcomp.dll device owned by the ink controls (lifted engine, splice fallback).
        PrivateDevice,
    };

    // UI thread.
    static std::shared_ptr<InkCommitScheduler> Create(
        HostDevice hostDevice,
        winrt::com_ptr<IDCompositionDevice2> const& device,
        winrt::Microsoft::UI::Dispatching::DispatcherQueue const& uiDispatcher);

    ~InkCommitScheduler() noexcept;

    InkCommitScheduler(InkCommitScheduler const&) = delete;
    InkCommitScheduler& operator=(InkCommitScheduler const&) = delete;

    HostDevice GetHostDevice() const noexcept { return m_hostDevice; }

    // The device that hosts the ink root visual. IDCompositionDevice2 is the interface both host devices share: XAML's
    // system device and the DCompositionCreateDevice3 desktop device. It creates the IDCompositionVisual2 root DirectInk
    // requires and provides Commit; DirectInk QIs it for IDCompositionDesktopDevicePartner3 itself.
    // DirectInk is handed this same device in SetRootVisual, so the batch ids it polls belong to the device this
    // scheduler commits.
    IDCompositionDevice2* Device() const noexcept { return m_device.get(); }

    // A custom-dry commit request from DirectInk (OnCommitRequested). Any thread.
    void RequestDryCommit() noexcept;

    // A structural change to the ink root (attach, detach, re-bind) that should become visible. Any thread.
    void RequestStructuralCommit() noexcept;

    // Creates the handler handed to DirectInk's SetCommitRequestHandler for this device.
    winrt::com_ptr<IInkCommitRequestHandler> CreateCommitRequestHandler();

    // UI thread. Called when the last InkCanvas on the thread releases the scheduler's owner: commits anything
    // still pending and stops watching frames. Later requests commit directly.
    void Close() noexcept;

private:
    // Use Create: the scheduler must be owned by a shared_ptr (shared_from_this, weak frame-event handlers).
    InkCommitScheduler(
        HostDevice hostDevice,
        winrt::com_ptr<IDCompositionDevice2> const& device,
        winrt::Microsoft::UI::Dispatching::DispatcherQueue const& uiDispatcher);

    enum class Phase
    {
        // No wait in progress.
        Idle,
        // Waiting for the next XAML tick to start (Rendering).
        WaitingForRendering,
        // Tick started; waiting for its Rendered (frame committed) or the next Rendering (tick submitted nothing).
        WaitingForRendered,
        // PrivateDevice only: XAML committed; waiting for the lifted compositor's commit to complete.
        WaitingForCompositorCommit,
    };

    bool IsWaitingForXamlFrame() const noexcept
    {
        return m_phase == Phase::WaitingForRendering || m_phase == Phase::WaitingForRendered;
    }

    void PostToUiThread() noexcept;
    void ProcessRequests() noexcept;
    void WaitForXamlFrame() noexcept;
    void HookFrameEvents() noexcept;
    void UnhookFrameEvents() noexcept;
    void OnRendering() noexcept;
    void OnRendered() noexcept;
    void OnXamlFrameDone(uint64_t coveredRequests, bool xamlCommitted) noexcept;
    void OnCompositorCommitCompleted(uint64_t generation, uint64_t coveredRequests) noexcept;
    void CommitNow() noexcept;
    void FinishWait() noexcept;
    // (Re)starts the frame timer that bounds the current frame wait. False if no timer could be armed; the wait
    // was then ended with an immediate commit.
    bool ResetFrameObserver() noexcept;
    void StopFrameObserver() noexcept;
    void OnFrameTimer() noexcept;
    void CommitDirectly() noexcept;

    const HostDevice m_hostDevice;
    const winrt::com_ptr<IDCompositionDevice2> m_device;
    const winrt::Microsoft::UI::Dispatching::DispatcherQueue m_uiDispatcher;

    // Any thread.
    std::atomic<uint64_t> m_dryRequests{ 0 };
    std::atomic<bool> m_structuralRequested{ false };
    // Set once by Close and never cleared. Phase is Idle from then on.
    std::atomic<bool> m_closed{ false };

    // UI thread only.
    Phase m_phase{ Phase::Idle };
    // Dry requests known to be visible (committed by XAML's frame or by this scheduler).
    uint64_t m_completedDryRequests{ 0 };
    // WaitingForRendered: dry requests that had been made when that tick's Rendering was raised. EndDry edits the
    // device while the UI thread is blocked, so every request counted here was applied before that tick's commit.
    uint64_t m_requestsAtRendering{ 0 };
    uint32_t m_restarts{ 0 };
    // Identifies the current WaitingForCompositorCommit wait, so a stale RequestCommitAsync completion is ignored.
    uint64_t m_waitGeneration{ 0 };
    winrt::event_token m_renderingToken{};
    winrt::event_token m_renderedToken{};
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_frameTimer{ nullptr };
};
