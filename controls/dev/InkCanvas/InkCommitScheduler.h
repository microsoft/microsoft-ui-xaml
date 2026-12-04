// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <dcomp.h>
#include <inkpresenterdesktop.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <atomic>
#include <cstdint>
#include <memory>

// Decides when the composition device that hosts the ink root visual is committed.
//
// DirectInk hosts its wet / semi-dry / dry visuals under our ink root visual, but it never commits the
// device that root lives on (the "host" device): it only edits it and asks the host to commit, through
// IInkCommitRequestHandler::OnCommitRequested. Edits to the host device become visible on the next
// commit of that device, so who commits it - and when - decides whether the wet-to-dry handoff is seamless.
//
// The interesting edit is in custom drying. InkSynchronizer.EndDry runs CInkSync::EndDry on the ink thread
// while the UI thread is blocked in the synchronous EndDry hop. EndDry removes the semi-dry (wet) stroke
// from the host root and then calls OnCommitRequested. The app has already drawn the dry stroke into its
// own XAML content, but XAML has not presented it yet. The wet stroke has to stay on screen until that
// XAML frame is on screen too, or the stroke blinks out for a frame. DirectInk does not block on the
// commit: it polls the device's last-confirmed batch id from a DispatcherQueue timer on the ink thread
// (CCommitHelperBase::RequestCommitAndNotify), and while that sequence is in flight a later BeginDry is
// faked rather than waited on. So deferring the commit on the UI thread cannot deadlock the ink thread,
// but the commit must always happen eventually or later custom dries never reach the screen.
//
// Two host devices are supported:
//
// - XamlDevice (system composition engine). The ink root is a DComp visual created on XAML's own
//   device (the system compositor, which is also XAML's DComp device) and parented under the system
//   visual behind a MUC container - the UWP model (UWP hands DirectInk the InkCanvas comp node's DComp
//   visual and commits through XAML's main device). EndDry's edit therefore lands in
//   the same device batch as the app's dry content, and XAML's next frame commits both atomically. The
//   scheduler never commits ahead of XAML. It only watches frames: a Rendered after the request means
//   XAML has committed it. A tick that submits nothing (two Renderings without a Rendered) means XAML has
//   no frame to carry it, so the scheduler commits the device itself between frames.
//
// - PrivateDevice (lifted composition engine, and the system splice fallback). The ink root is on a
//   separate dcomp.dll device, presented alongside the lifted XAML compositor, so there is no shared
//   batch. Committing it on request removes the wet stroke before the lifted compositor has shown the
//   app's dry content. The scheduler instead defers each custom-dry commit until XAML has committed its
//   frame (Rendered, or an idle tick) and the lifted compositor has completed a commit after it
//   (Compositor.RequestCommitAsync), then commits. A device batch cannot be split per stroke, so if a newer
//   dry request arrives while waiting, the wait restarts for it (a bounded number of times) instead of
//   committing the newer stroke's removal early. Structural commits (attach, detach, re-bind) are made
//   immediately when nothing is pending and otherwise ride along with the pending dry commit.
//
// A watchdog timer commits if frames stop arriving (for example a minimized window), so DirectInk is
// never left waiting indefinitely.
//
// One scheduler exists per host device. The private device is shared by every InkCanvas on a UI thread,
// and so is XAML's device, so both schedulers live in the per-thread data and are shared by its canvases.
//
// Threading: Request* may be called on any thread (DirectInk calls OnCommitRequested on the ink thread).
// All state machine work, frame-event subscriptions, the watchdog and every commit made by the scheduler
// run on the UI thread that created it. If the UI dispatcher has shut down, a request commits directly.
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

    ~InkCommitScheduler();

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
        Idle,
        // Waiting for XAML's next frame (Rendered) or for a tick that submits none. WaitingForRendering: no tick
        // observed yet in this wait. WaitingForRendered: a tick's Rendering was observed (m_requestsAtRendering
        // holds the requests it covers) and its Rendered has not been raised yet.
        WaitingForRendering,
        WaitingForRendered,
        // PrivateDevice only: XAML has committed, waiting for the lifted compositor to complete a commit.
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
    // (Re)starts the watchdog timer that bounds the current frame wait. False if no timer could be armed; the wait
    // was then ended with an immediate commit.
    bool ResetFrameObserver() noexcept;
    void StopFrameObserver() noexcept;
    void OnWatchdog() noexcept;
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
    winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_watchdog{ nullptr };
};
