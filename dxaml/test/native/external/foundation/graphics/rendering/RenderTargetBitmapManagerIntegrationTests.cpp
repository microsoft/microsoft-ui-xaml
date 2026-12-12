// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RenderTargetBitmapManagerIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <atomic>
#include <memory>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    namespace
    {
        using RenderTargetBitmap = ::Microsoft::UI::Xaml::Media::Imaging::RenderTargetBitmap;

        const std::chrono::milliseconds c_asyncTimeout(20000);

        struct Rgb
        {
            uint8_t r;
            uint8_t g;
            uint8_t b;
        };

        const Rgb c_red { 0xFF, 0x00, 0x00 };
        const Rgb c_blue { 0x00, 0x00, 0xFF };
        const Rgb c_green { 0x00, 0xC0, 0x00 };
        const Rgb c_purple { 0x80, 0x00, 0x80 };

        // Completion of one RenderAsync call; shared by value with its completion handler.
        struct RenderRequest
        {
            std::shared_ptr<Event> done = std::make_shared<Event>();
            std::atomic<int> status { -1 };
            // IAsyncInfo::ErrorCode of the completed action (S_OK when it completed successfully).
            std::atomic<int32_t> errorCode { E_PENDING };
        };

        // Completion of one GetPixelsAsync call; the bytes are copied before 'done' is set.
        struct PixelsRequest
        {
            std::shared_ptr<Event> done = std::make_shared<Event>();
            std::atomic<int> status { -1 };
            std::vector<uint8_t> bytes;
        };

        struct Capture
        {
            int renderStatus = -1;
            int pixelsStatus = -1;
            int pixelWidth = -1;
            int pixelHeight = -1;
            std::vector<uint8_t> bytes;
        };

        xaml_media::SolidColorBrush^ MakeBrush(const Rgb& color)
        {
            ::Windows::UI::Color c;
            c.A = 0xFF;
            c.R = color.r;
            c.G = color.g;
            c.B = color.b;
            return ref new xaml_media::SolidColorBrush(c);
        }

        xaml_controls::Border^ MakeBorder(double width, double height, const Rgb& color)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = width;
            border->Height = height;
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->Background = MakeBrush(color);
            return border;
        }

        // UI thread only. The handler holds the RTB by value, so the bitmap stays alive until the render completes.
        std::shared_ptr<RenderRequest> StartRender(RenderTargetBitmap^ rtb, xaml::UIElement^ target)
        {
            auto request = std::make_shared<RenderRequest>();
            auto action = rtb->RenderAsync(target);
            action->Completed = ref new wf::AsyncActionCompletedHandler([request, rtb](wf::IAsyncAction^ completed, wf::AsyncStatus status)
            {
                (void)rtb;
                try
                {
                    request->errorCode = completed->ErrorCode.Value;
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"RenderAsync ErrorCode could not be read: 0x%08x", e->HResult);
                }
                request->status = static_cast<int>(status);
                request->done->Set();
            });
            return request;
        }

        // UI thread only. Same lifetime rule as StartRender; failed or partial results leave 'bytes' empty.
        std::shared_ptr<PixelsRequest> StartGetPixels(RenderTargetBitmap^ rtb)
        {
            auto request = std::make_shared<PixelsRequest>();
            auto operation = rtb->GetPixelsAsync();
            operation->Completed = ref new wf::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                [request, rtb](wf::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ op, wf::AsyncStatus status)
            {
                (void)rtb;
                try
                {
                    if (status == wf::AsyncStatus::Completed)
                    {
                        auto buffer = op->GetResults();
                        if (buffer != nullptr && buffer->Length > 0)
                        {
                            auto data = ref new Platform::Array<byte>(buffer->Length);
                            ::Windows::Storage::Streams::DataReader::FromBuffer(buffer)->ReadBytes(data);
                            request->bytes.assign(data->begin(), data->end());
                        }
                    }
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"GetPixelsAsync result could not be read: 0x%08x", e->HResult);
                }
                request->status = static_cast<int>(status);
                request->done->Set();
            });
            return request;
        }

        int WaitForRender(const std::shared_ptr<RenderRequest>& request)
        {
            if (!request->done->WaitForNoThrow(c_asyncTimeout))
            {
                LOG_OUTPUT(L"RenderAsync did not complete within the timeout.");
                return -1;
            }
            return request->status;
        }

        bool IsUnsuccessfulCompletion(int status)
        {
            return status == static_cast<int>(wf::AsyncStatus::Error) || status == static_cast<int>(wf::AsyncStatus::Canceled);
        }

        // Reads the bitmap size and pixels after a render request has completed.
        Capture ReadCapture(RenderTargetBitmap^ rtb, int renderStatus)
        {
            Capture capture;
            capture.renderStatus = renderStatus;
            std::shared_ptr<PixelsRequest> pixels;
            RunOnUIThread([&]()
            {
                capture.pixelWidth = rtb->PixelWidth;
                capture.pixelHeight = rtb->PixelHeight;
                if (renderStatus == static_cast<int>(wf::AsyncStatus::Completed))
                {
                    pixels = StartGetPixels(rtb);
                }
            });

            if (pixels != nullptr)
            {
                if (pixels->done->WaitForNoThrow(c_asyncTimeout))
                {
                    capture.pixelsStatus = pixels->status;
                    capture.bytes = pixels->bytes;
                }
                else
                {
                    LOG_OUTPUT(L"GetPixelsAsync did not complete within the timeout.");
                }
            }
            return capture;
        }

        Capture RenderAndCapture(RenderTargetBitmap^ rtb, xaml::UIElement^ target)
        {
            std::shared_ptr<RenderRequest> request;
            RunOnUIThread([&]() { request = StartRender(rtb, target); });
            const int status = WaitForRender(request);
            TestServices::WindowHelper->WaitForIdle();
            return ReadCapture(rtb, status);
        }

        // Window scale is pinned to 1.0, so the capture is exactly the element's DIP size.
        void VerifySolidCapture(const Capture& capture, int expectedWidth, int expectedHeight, const Rgb& expected, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: render status %d, %dx%d, pixels status %d, %u bytes",
                what, capture.renderStatus, capture.pixelWidth, capture.pixelHeight, capture.pixelsStatus, static_cast<unsigned>(capture.bytes.size()));
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), capture.renderStatus);
            VERIFY_ARE_EQUAL(expectedWidth, capture.pixelWidth);
            VERIFY_ARE_EQUAL(expectedHeight, capture.pixelHeight);
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), capture.pixelsStatus);
            VERIFY_ARE_EQUAL(static_cast<size_t>(expectedWidth) * expectedHeight * 4, capture.bytes.size());

            const size_t index = (static_cast<size_t>(expectedHeight / 2) * expectedWidth + expectedWidth / 2) * 4;
            VERIFY_IS_TRUE(index + 3 < capture.bytes.size());
            // BGRA, premultiplied; every fill is opaque.
            VERIFY_ARE_EQUAL(expected.b, capture.bytes[index]);
            VERIFY_ARE_EQUAL(expected.g, capture.bytes[index + 1]);
            VERIFY_ARE_EQUAL(expected.r, capture.bytes[index + 2]);
            VERIFY_ARE_EQUAL(static_cast<uint8_t>(0xFF), capture.bytes[index + 3]);
        }

        void PinWindowScale()
        {
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);
        }

        // Releases the RTBs on the UI thread; renders still in flight keep their own reference until they complete.
        void ReleaseOnUIThreadNoThrow(std::vector<RenderTargetBitmap^>& bitmaps)
        {
            try
            {
                RunOnUIThread([&]()
                {
                    for (auto& rtb : bitmaps)
                    {
                        rtb = nullptr;
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the RenderTargetBitmaps failed.");
            }
        }
    }

    bool RenderTargetBitmapManagerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RenderTargetBitmapManagerIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RenderTargetBitmapManagerIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RenderTargetBitmapManagerIntegrationTests::VerifyRenderAsyncFailsForTargetsOutsideCapturableTree()
    {
        TestCleanupWrapper cleanup;
        PinWindowScale();

        std::vector<RenderTargetBitmap^> bitmaps(2);
        auto releaseBitmaps = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow(bitmaps); });

        xaml_controls::Border^ detached = nullptr;
        xaml_controls::Border^ redBorder = nullptr;
        xaml_controls::Border^ popupChild = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            redBorder = MakeBorder(70, 40, c_red);
            popupChild = MakeBorder(50, 30, c_blue);
            popup = ref new xaml_primitives::Popup();
            popup->Child = popupChild;
            root->Children->Append(popup);
            root->Children->Append(redBorder);
            detached = MakeBorder(60, 40, c_green);
            TestServices::WindowHelper->WindowContent = root;
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Render an element that was never in the tree, and the live Popup element itself.");
        std::shared_ptr<RenderRequest> detachedRequest;
        std::shared_ptr<RenderRequest> popupRequest;
        RunOnUIThread([&]()
        {
            bitmaps[0] = ref new RenderTargetBitmap();
            bitmaps[1] = ref new RenderTargetBitmap();
            try
            {
                detachedRequest = StartRender(bitmaps[0], detached);
                popupRequest = StartRender(bitmaps[1], popup);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"RenderAsync threw synchronously: 0x%08x", e->HResult);
            }
        });
        // The refusal must come from the asynchronous pickup, not from RenderAsync itself.
        VERIFY_IS_NOT_NULL(detachedRequest);
        VERIFY_IS_NOT_NULL(popupRequest);
        const int detachedStatus = WaitForRender(detachedRequest);
        const int popupStatus = WaitForRender(popupRequest);
        LOG_OUTPUT(L"Detached render status %d, Popup render status %d", detachedStatus, popupStatus);
        VERIFY_IS_TRUE(IsUnsuccessfulCompletion(detachedStatus));
        VERIFY_IS_TRUE(IsUnsuccessfulCompletion(popupStatus));

        const auto detachedCapture = ReadCapture(bitmaps[0], detachedStatus);
        const auto popupCapture = ReadCapture(bitmaps[1], popupStatus);
        VERIFY_ARE_EQUAL(0, detachedCapture.pixelWidth);
        VERIFY_ARE_EQUAL(0, detachedCapture.pixelHeight);
        VERIFY_ARE_EQUAL(0, popupCapture.pixelWidth);
        VERIFY_ARE_EQUAL(0, popupCapture.pixelHeight);

        LOG_OUTPUT(L"The same bitmaps render a Border in the tree and the open Popup's child.");
        VerifySolidCapture(RenderAndCapture(bitmaps[0], redBorder), 70, 40, c_red, L"Border after refused render");
        VerifySolidCapture(RenderAndCapture(bitmaps[1], popupChild), 50, 30, c_blue, L"Popup child after refused render");

        RunOnUIThread([&]() { popup->IsOpen = false; });
    }

    void RenderTargetBitmapManagerIntegrationTests::VerifyPendingRendersCancelledWhenTargetLeavesLiveTree()
    {
        TestCleanupWrapper cleanup;
        PinWindowScale();

        std::vector<RenderTargetBitmap^> bitmaps(3);
        auto releaseBitmaps = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow(bitmaps); });

        xaml_controls::StackPanel^ panel = nullptr;
        xaml_controls::Border^ removed = nullptr;
        xaml_controls::Border^ sibling = nullptr;
        RunOnUIThread([&]()
        {
            panel = ref new xaml_controls::StackPanel();
            removed = MakeBorder(80, 30, c_red);
            sibling = MakeBorder(30, 50, c_blue);
            panel->Children->Append(removed);
            panel->Children->Append(sibling);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Two renders of one Border and one of its sibling are requested, then the Border leaves the tree before the next frame.");
        std::shared_ptr<RenderRequest> firstRequest;
        std::shared_ptr<RenderRequest> secondRequest;
        std::shared_ptr<RenderRequest> siblingRequest;
        RunOnUIThread([&]()
        {
            for (auto& rtb : bitmaps)
            {
                rtb = ref new RenderTargetBitmap();
            }
            firstRequest = StartRender(bitmaps[0], removed);
            secondRequest = StartRender(bitmaps[1], removed);
            siblingRequest = StartRender(bitmaps[2], sibling);
            unsigned int index = 0;
            if (panel->Children->IndexOf(removed, &index))
            {
                panel->Children->RemoveAt(index);
            }
        });

        const int firstStatus = WaitForRender(firstRequest);
        const int secondStatus = WaitForRender(secondRequest);
        const int siblingStatus = WaitForRender(siblingRequest);
        LOG_OUTPUT(L"Removed-element renders: %d (0x%08x), %d (0x%08x); sibling render: %d (0x%08x)",
            firstStatus, firstRequest->errorCode.load(), secondStatus, secondRequest->errorCode.load(), siblingStatus, siblingRequest->errorCode.load());
        VERIFY_IS_TRUE(IsUnsuccessfulCompletion(firstStatus));
        VERIFY_IS_TRUE(IsUnsuccessfulCompletion(secondStatus));
        // Leaving the live tree cancels the element's pending renders as aborted operations, rather than leaving
        // them queued for the next pickup to refuse the no-longer-live element as an invalid render target.
        VERIFY_ARE_EQUAL(static_cast<int32_t>(E_ABORT), firstRequest->errorCode.load());
        VERIFY_ARE_EQUAL(static_cast<int32_t>(E_ABORT), secondRequest->errorCode.load());
        VERIFY_ARE_EQUAL(static_cast<int32_t>(S_OK), siblingRequest->errorCode.load());
        TestServices::WindowHelper->WaitForIdle();

        const auto firstCapture = ReadCapture(bitmaps[0], firstStatus);
        const auto secondCapture = ReadCapture(bitmaps[1], secondStatus);
        VERIFY_ARE_EQUAL(0, firstCapture.pixelWidth);
        VERIFY_ARE_EQUAL(0, firstCapture.pixelHeight);
        VERIFY_ARE_EQUAL(0, secondCapture.pixelWidth);
        VERIFY_ARE_EQUAL(0, secondCapture.pixelHeight);
        VerifySolidCapture(ReadCapture(bitmaps[2], siblingStatus), 30, 50, c_blue, L"Sibling rendered in the same frame");

        LOG_OUTPUT(L"After the Border is added back, the first bitmap renders it.");
        RunOnUIThread([&]() { panel->Children->Append(removed); });
        TestServices::WindowHelper->WaitForIdle();
        VerifySolidCapture(RenderAndCapture(bitmaps[0], removed), 80, 30, c_red, L"Border re-rendered after re-adding");
    }

    void RenderTargetBitmapManagerIntegrationTests::VerifyDeviceLostDropsBitmapContentAndRetriesPendingRender()
    {
        // WindowHelper::SimulateDeviceLost is a no-op without MockDComp (as in CompositorTreeDeviceLostTests).
        if (TestServices::Utilities->IsMockDCompDisabled)
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"MockDComp is disabled, so a device loss cannot be simulated.");
            return;
        }

        TestCleanupWrapper cleanup;
        PinWindowScale();

        std::vector<RenderTargetBitmap^> bitmaps(2);
        auto contentsLost = std::make_shared<std::atomic<int>>(0);
        wf::EventRegistrationToken contentsLostToken {};
        auto releaseAll = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (contentsLostToken.Value != 0)
                    {
                        xaml_media::CompositionTarget::SurfaceContentsLost::remove(contentsLostToken);
                        contentsLostToken.Value = 0;
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the SurfaceContentsLost handler failed.");
            }
            ReleaseOnUIThreadNoThrow(bitmaps);
        });

        xaml_controls::Border^ idleTarget = nullptr;
        xaml_controls::Border^ pendingTarget = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            idleTarget = MakeBorder(90, 40, c_red);
            pendingTarget = MakeBorder(40, 60, c_green);
            root->Children->Append(idleTarget);
            root->Children->Append(pendingTarget);
            TestServices::WindowHelper->WindowContent = root;
            contentsLostToken = xaml_media::CompositionTarget::SurfaceContentsLost::add(
                ref new wf::EventHandler<Platform::Object^>([contentsLost](Platform::Object^, Platform::Object^) { ++(*contentsLost); }));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Negative control: a device loss while no RenderTargetBitmap holds content.");
        TestServices::WindowHelper->SimulateDeviceLost();
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->SynchronouslyTickUIThread(2);
        const int lostWithoutContent = *contentsLost;

        RunOnUIThread([&]()
        {
            bitmaps[0] = ref new RenderTargetBitmap();
            bitmaps[1] = ref new RenderTargetBitmap();
        });

        // A render that has not completed still references its element, so the device loss only retries it; the app
        // is not asked to redraw anything.
        LOG_OUTPUT(L"A render is requested and the device is lost in the same UI task while no bitmap holds content.");
        std::shared_ptr<RenderRequest> pendingOnlyRequest;
        RunOnUIThread([&]()
        {
            pendingOnlyRequest = StartRender(bitmaps[1], pendingTarget);
            TestServices::WindowHelper->SimulateDeviceLost();
        });
        const int pendingOnlyStatus = WaitForRender(pendingOnlyRequest);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->SynchronouslyTickUIThread(2);
        const int lostWithPendingOnly = *contentsLost;
        VerifySolidCapture(ReadCapture(bitmaps[1], pendingOnlyStatus), 40, 60, c_green, L"Render pending during a device loss without idle content");

        VerifySolidCapture(RenderAndCapture(bitmaps[0], idleTarget), 90, 40, c_red, L"Bitmap before the device loss");
        TestServices::WindowHelper->WaitForIdle();
        const int lostBeforeSecondLoss = *contentsLost;

        // Completed bitmaps keep only their rendered texture, which the device loss discards.
        LOG_OUTPUT(L"The device is lost while the bitmaps only hold completed content and no render is pending.");
        TestServices::WindowHelper->SimulateDeviceLost();
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->SynchronouslyTickUIThread(2);
        const int lostAfterIdleOnlyLoss = *contentsLost;

        VerifySolidCapture(RenderAndCapture(bitmaps[0], idleTarget), 90, 40, c_red, L"Bitmap re-rendered after the idle-only loss");
        TestServices::WindowHelper->WaitForIdle();
        const int lostBeforeCombinedLoss = *contentsLost;

        LOG_OUTPUT(L"A render is requested and the device is lost in the same UI task while the first bitmap holds content.");
        std::shared_ptr<RenderRequest> pendingRequest;
        RunOnUIThread([&]()
        {
            pendingRequest = StartRender(bitmaps[1], pendingTarget);
            TestServices::WindowHelper->SimulateDeviceLost();
        });
        const int pendingStatus = WaitForRender(pendingRequest);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->SynchronouslyTickUIThread(2);
        const int lostAfterSecondLoss = *contentsLost;
        LOG_OUTPUT(L"SurfaceContentsLost count: %d after the first loss, %d after the pending-only loss, %d before and %d after the idle-only loss, %d before and %d after the combined loss",
            lostWithoutContent, lostWithPendingOnly, lostBeforeSecondLoss, lostAfterIdleOnlyLoss, lostBeforeCombinedLoss, lostAfterSecondLoss);

        VERIFY_ARE_EQUAL(0, lostWithoutContent);
        VERIFY_ARE_EQUAL(0, lostWithPendingOnly);
        VERIFY_ARE_EQUAL(0, lostBeforeSecondLoss);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(lostAfterIdleOnlyLoss - lostBeforeSecondLoss, 1);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(lostAfterSecondLoss - lostBeforeCombinedLoss, 1);
        VerifySolidCapture(ReadCapture(bitmaps[1], pendingStatus), 40, 60, c_green, L"Render pending during the device loss");

        LOG_OUTPUT(L"The app reacts to SurfaceContentsLost by rendering the dropped bitmap again.");
        VerifySolidCapture(RenderAndCapture(bitmaps[0], idleTarget), 90, 40, c_red, L"Dropped bitmap re-rendered");
    }

    void RenderTargetBitmapManagerIntegrationTests::VerifyReRequestWhileCaptureInFlightReportsLatestElement()
    {
        TestCleanupWrapper cleanup;
        PinWindowScale();

        // Shared with the Rendered handler and the queued UI work item.
        struct InFlightState
        {
            RenderTargetBitmap^ first;
            RenderTargetBitmap^ second;
            xaml::UIElement^ reRequestTarget;
            std::shared_ptr<RenderRequest> firstRequest;
            std::shared_ptr<RenderRequest> reRequest;
            wf::EventRegistrationToken renderedToken {};
            bool firstStillInFlight = false;
            bool reRequestFailed = false;
            std::shared_ptr<Event> armed = std::make_shared<Event>();
        };
        auto state = std::make_shared<InFlightState>();

        auto releaseAll = wil::scope_exit([state]()
        {
            try
            {
                RunOnUIThread([state]()
                {
                    if (state->renderedToken.Value != 0)
                    {
                        xaml_media::CompositionTarget::Rendered::remove(state->renderedToken);
                        state->renderedToken.Value = 0;
                    }
                    state->first = nullptr;
                    state->second = nullptr;
                    state->reRequestTarget = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the in-flight state failed.");
            }
        });

        xaml_controls::Border^ firstTarget = nullptr;
        xaml_controls::Border^ secondTarget = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            firstTarget = MakeBorder(60, 30, c_red);
            secondTarget = MakeBorder(30, 60, c_blue);
            auto reRequestTarget = MakeBorder(50, 50, c_purple);
            root->Children->Append(firstTarget);
            root->Children->Append(secondTarget);
            root->Children->Append(reRequestTarget);
            state->reRequestTarget = reRequestTarget;
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // The Rendered event of the frame that commits both captures queues a high-priority UI work item. It runs
        // after that frame has handed the captures to composition but before their completion can be delivered to the
        // UI thread, so the re-request must find the first capture still in flight (asserted below).
        LOG_OUTPUT(L"Two captures are requested; the second bitmap is re-requested for a third element while they are in flight.");
        RunOnUIThread([&]()
        {
            state->first = ref new RenderTargetBitmap();
            state->second = ref new RenderTargetBitmap();
            state->firstRequest = StartRender(state->first, firstTarget);
            // This first action of the second bitmap is superseded by the re-request and is never awaited.
            StartRender(state->second, secondTarget);

            std::weak_ptr<InFlightState> weakState = state;
            state->renderedToken = xaml_media::CompositionTarget::Rendered::add(
                ref new wf::EventHandler<xaml_media::RenderedEventArgs^>([weakState](Platform::Object^, xaml_media::RenderedEventArgs^)
            {
                auto s = weakState.lock();
                if (!s || s->renderedToken.Value == 0)
                {
                    return;
                }
                xaml_media::CompositionTarget::Rendered::remove(s->renderedToken);
                s->renderedToken.Value = 0;

                const bool queued = TestServices::WindowHelper->CurrentDispatcher->TryEnqueue(
                    ::Microsoft::UI::Dispatching::DispatcherQueuePriority::High,
                    ref new ::Microsoft::UI::Dispatching::DispatcherQueueHandler([weakState]()
                {
                    auto inner = weakState.lock();
                    if (!inner)
                    {
                        return;
                    }
                    try
                    {
                        inner->firstStillInFlight = !inner->firstRequest->done->HasFired();
                        inner->reRequest = StartRender(inner->second, inner->reRequestTarget);
                    }
                    catch (...)
                    {
                        inner->reRequestFailed = true;
                    }
                    inner->armed->Set();
                }));
                if (!queued)
                {
                    s->reRequestFailed = true;
                    s->armed->Set();
                }
            }));
        });

        const bool armed = state->armed->WaitForNoThrow(c_asyncTimeout);
        VERIFY_IS_TRUE(armed);
        VERIFY_IS_FALSE(state->reRequestFailed);
        VERIFY_IS_NOT_NULL(state->reRequest);
        LOG_OUTPUT(L"First capture still in flight at the re-request: %d", state->firstStillInFlight ? 1 : 0);
        VERIFY_IS_TRUE(state->firstStillInFlight, L"Precondition: the second bitmap is re-requested while the first capture of the same frame is still in flight (otherwise this is only a sequential re-render).");

        const int firstStatus = WaitForRender(state->firstRequest);
        const int reRequestStatus = WaitForRender(state->reRequest);
        TestServices::WindowHelper->WaitForIdle();

        VerifySolidCapture(ReadCapture(state->first, firstStatus), 60, 30, c_red, L"Capture in flight at the re-request");
        VerifySolidCapture(ReadCapture(state->second, reRequestStatus), 50, 50, c_purple, L"Re-requested capture");
    }

} } } } } }
