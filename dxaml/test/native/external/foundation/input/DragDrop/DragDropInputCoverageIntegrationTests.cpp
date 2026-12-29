// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "DragDropInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>

#include "../InputCoverageTestHelpers.h"

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DragDrop {

    namespace
    {
        // Delay before a deferral taken in a DragLeave handler is completed.
        const int64_t c_deferralDelayTicks = 150 * 10000;

        const double c_borderLeft = 80.0;
        const double c_borderWidth = 40.0;

        void RestoreForegroundWindowIfAvailable()
        {
            try
            {
                if (TestServices::Utilities->IsDesktop)
                {
                    // A drag and drop operation can leave another window in the foreground.
                    TestServices::WindowHelper->RestoreForegroundWindow();
                }
            }
            catch (...)
            {
                LOG_OUTPUT(L"Ignoring exception raised in RestoreForegroundWindow.");
            }
        }

        void DragDropTestCleanup()
        {
            RestoreForegroundWindowIfAvailable();
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        }

        // Events of a drag that crosses a Border taking a DragLeave deferral; shared with the handlers by value and only
        // accessed on the UI thread.
        struct DragLeaveDeferralState
        {
            int sequence = 0;
            int borderDragEnterCount = 0;
            int borderDragLeaveCount = 0;
            int leaveSequence = -1;
            int completeSequence = -1;
            // Canvas DragOver and Drop events raised for points right of the Border, after the Border's DragLeave.
            int canvasEventsWhileDeferred = 0;
            int canvasEventsAfterCompletion = 0;
            int canvasDropCount = 0;
            bool isDropCompletedAfterDrop = false;
            ::Windows::ApplicationModel::DataTransfer::DataPackageOperation dropResult = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::None;
            bool handlerFailed = false;
            xaml::DragOperationDeferral^ deferral = nullptr;
            Microsoft::UI::Dispatching::DispatcherQueueTimer^ timer = nullptr;
            wf::EventRegistrationToken timerToken{};
            std::shared_ptr<Event> borderDragEnterEvent = std::make_shared<Event>();
            std::shared_ptr<Event> borderDragLeaveEvent = std::make_shared<Event>();
            std::shared_ptr<Event> dragContinuedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> dropCompletedEvent = std::make_shared<Event>();
        };

        // Completes a pending deferral and stops the timer; UI thread only.
        void ReleaseDeferral(const std::shared_ptr<DragLeaveDeferralState>& state)
        {
            if (state->timer)
            {
                state->timer->Stop();
                state->timer->Tick -= state->timerToken;
                state->timer = nullptr;
            }
            if (state->deferral)
            {
                auto deferral = state->deferral;
                state->deferral = nullptr;
                deferral->Complete();
            }
        }

        // Events of a drag from the window content into a windowed popup; shared with the handlers by value and only
        // accessed on the UI thread.
        struct PopupDragState
        {
            int canvasDragEnterCount = 0;
            int canvasDragLeaveCount = 0;
            int targetDragEnterCount = 0;
            int targetDropCount = 0;
            bool isDropCompletedAfterDrop = false;
            ::Windows::ApplicationModel::DataTransfer::DataPackageOperation dropResult = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::None;
            std::shared_ptr<Event> canvasDragEnterEvent = std::make_shared<Event>();
            std::shared_ptr<Event> targetDragEnterEvent = std::make_shared<Event>();
            std::shared_ptr<Event> dropCompletedEvent = std::make_shared<Event>();
        };
    }

    bool DragDropInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DragDropInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DragDropInputCoverageIntegrationTests::TestCleanup()
    {
        RestoreForegroundWindowIfAvailable();
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DragDropInputCoverageIntegrationTests::DragLeaveDeferralHoldsFollowingDragEventsUntilCompleted()
    {
        TestCleanupWrapper cleanup([]() { DragDropTestCleanup(); });

        auto state = std::make_shared<DragLeaveDeferralState>();
        auto releaseDeferral = wil::scope_exit([state]()
        {
            try
            {
                RunOnUIThread([state]() { ReleaseDeferral(state); });
            }
            catch (...)
            {
            }
        });

        auto rectLoadedEvent = std::make_shared<Event>();
        auto borderLoadedEvent = std::make_shared<Event>();

        xaml_controls::Canvas^ canvas = nullptr;
        xaml_shapes::Rectangle^ rect = nullptr;
        xaml_controls::Border^ border = nullptr;

        auto rectLoadedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, Loaded);
        auto rectDragStartingRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, DragStarting);
        auto rectDropCompletedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, DropCompleted);
        auto borderLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Border, Loaded);
        auto borderDragEnterRegistration = CreateSafeEventRegistration(xaml_controls::Border, DragEnter);
        auto borderDragOverRegistration = CreateSafeEventRegistration(xaml_controls::Border, DragOver);
        auto borderDragLeaveRegistration = CreateSafeEventRegistration(xaml_controls::Border, DragLeave);
        auto canvasDragOverRegistration = CreateSafeEventRegistration(xaml_controls::Canvas, DragOver);
        auto canvasDropRegistration = CreateSafeEventRegistration(xaml_controls::Canvas, Drop);

        RunOnUIThread([&]()
        {
            auto mainGrid = ref new xaml_controls::Grid();

            canvas = ref new xaml_controls::Canvas();
            canvas->Width = 300;
            canvas->Height = 400;
            canvas->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            canvas->VerticalAlignment = xaml::VerticalAlignment::Top;
            canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            canvas->AllowDrop = true;
            mainGrid->Children->Append(canvas);

            rect = ref new xaml_shapes::Rectangle();
            rect->Width = 60;
            rect->Height = 60;
            rect->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            rect->CanDrag = true;
            canvas->Children->Append(rect);

            // A narrow drop target the drag crosses on its way to the Canvas.
            border = ref new xaml_controls::Border();
            border->Width = c_borderWidth;
            border->Height = 60;
            border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Navy);
            border->AllowDrop = true;
            xaml_controls::Canvas::SetLeft(border, c_borderLeft);
            xaml_controls::Canvas::SetTop(border, 0.0);
            canvas->Children->Append(border);

            rectLoadedRegistration.Attach(rect, [rectLoadedEvent]() { rectLoadedEvent->Set(); });
            borderLoadedRegistration.Attach(border, [borderLoadedEvent]() { borderLoadedEvent->Set(); });

            rectDragStartingRegistration.Attach(rect, ref new wf::TypedEventHandler<xaml::UIElement^, xaml::DragStartingEventArgs^>(
                [](xaml::UIElement^, xaml::DragStartingEventArgs^ args)
                {
                    LOG_OUTPUT(L"Rectangle DragStarting.");
                    args->Data->SetText(L"Drag leave deferral");
                    args->Data->RequestedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                }));

            rectDropCompletedRegistration.Attach(rect, ref new wf::TypedEventHandler<xaml::UIElement^, xaml::DropCompletedEventArgs^>(
                [state](xaml::UIElement^, xaml::DropCompletedEventArgs^ args)
                {
                    LOG_OUTPUT(L"Rectangle DropCompleted with result %d.", static_cast<int>(args->DropResult));
                    // A drag aborted right after it started (before reaching any target) also completes; only the drag
                    // that dropped on the Canvas is of interest.
                    if (state->canvasDropCount > 0)
                    {
                        state->isDropCompletedAfterDrop = true;
                        state->dropResult = args->DropResult;
                        state->dropCompletedEvent->Set();
                    }
                }));

            borderDragEnterRegistration.Attach(border, ref new xaml::DragEventHandler(
                [state](Platform::Object^, xaml::DragEventArgs^ args)
                {
                    ++state->borderDragEnterCount;
                    LOG_OUTPUT(L"Border DragEnter (sequence %d).", ++state->sequence);
                    args->AcceptedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                    state->borderDragEnterEvent->Set();
                }));

            borderDragOverRegistration.Attach(border, ref new xaml::DragEventHandler(
                [](Platform::Object^, xaml::DragEventArgs^ args)
                {
                    args->AcceptedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                }));

            borderDragLeaveRegistration.Attach(border, ref new xaml::DragEventHandler(
                [state](Platform::Object^, xaml::DragEventArgs^ args)
                {
                    try
                    {
                        ++state->borderDragLeaveCount;
                        state->leaveSequence = ++state->sequence;
                        LOG_OUTPUT(L"Border DragLeave (sequence %d).", state->leaveSequence);
                        if (state->borderDragLeaveCount != 1)
                        {
                            return;
                        }

                        LOG_OUTPUT(L"Taking a deferral in DragLeave, completed by a timer.");
                        state->deferral = args->GetDeferral();
                        state->timer = TestServices::WindowHelper->CurrentDispatcher->CreateTimer();
                        state->timer->Interval = wf::TimeSpan{ c_deferralDelayTicks };
                        state->timer->IsRepeating = false;
                        state->timerToken = state->timer->Tick += ref new wf::TypedEventHandler<Microsoft::UI::Dispatching::DispatcherQueueTimer^, Platform::Object^>(
                            [state](Microsoft::UI::Dispatching::DispatcherQueueTimer^, Platform::Object^)
                            {
                                try
                                {
                                    state->completeSequence = ++state->sequence;
                                    LOG_OUTPUT(L"Completing the DragLeave deferral (sequence %d).", state->completeSequence);
                                    ReleaseDeferral(state);
                                }
                                catch (...)
                                {
                                    state->handlerFailed = true;
                                }
                            });
                        state->borderDragLeaveEvent->Set();
                    }
                    catch (...)
                    {
                        state->handlerFailed = true;
                    }
                }));

            auto recordCanvasEvent = [state](xaml::UIElement^ canvasElement, xaml::DragEventArgs^ args, const wchar_t* name)
            {
                const auto position = args->GetPosition(canvasElement);
                if (state->leaveSequence < 0 || position.X <= c_borderLeft + c_borderWidth)
                {
                    return;
                }

                const int sequence = ++state->sequence;
                if (state->completeSequence < 0)
                {
                    ++state->canvasEventsWhileDeferred;
                }
                else
                {
                    ++state->canvasEventsAfterCompletion;
                    if (state->canvasDropCount == 0)
                    {
                        state->dragContinuedEvent->Set();
                    }
                }
                LOG_OUTPUT(L"Canvas %s at (%f, %f) (sequence %d).", name, position.X, position.Y, sequence);
            };

            canvasDragOverRegistration.Attach(canvas, ref new xaml::DragEventHandler(
                [state, recordCanvasEvent](Platform::Object^ sender, xaml::DragEventArgs^ args)
                {
                    try
                    {
                        args->AcceptedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                        recordCanvasEvent(safe_cast<xaml::UIElement^>(sender), args, L"DragOver");
                    }
                    catch (...)
                    {
                        state->handlerFailed = true;
                    }
                }));

            canvasDropRegistration.Attach(canvas, ref new xaml::DragEventHandler(
                [state, recordCanvasEvent](Platform::Object^ sender, xaml::DragEventArgs^ args)
                {
                    try
                    {
                        ++state->canvasDropCount;
                        args->AcceptedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                        recordCanvasEvent(safe_cast<xaml::UIElement^>(sender), args, L"Drop");
                    }
                    catch (...)
                    {
                        state->handlerFailed = true;
                    }
                }));

            TestServices::WindowHelper->WindowContent = mainGrid;
        });

        TestServices::WindowHelper->WaitForIdle();
        rectLoadedEvent->WaitForDefault();
        borderLoadedEvent->WaitForDefault();

        LOG_OUTPUT(L"Press the Rectangle and drag it onto the Border.");
        auto releaseMouse = ReleaseMouseOnExit(rect);
        TestServices::InputHelper->MouseButtonDown(rect, 0, 0, MouseButton::Left);
        // Windows can take a while to start the first drag on a machine, and drag events are raised as the mouse moves:
        // keep the mouse moving by one pixel on the Border until the drag has entered it.
        bool isBorderEntered = false;
        for (int attempt = 0; attempt < 250 && !isBorderEntered; ++attempt)
        {
            TestServices::InputHelper->MoveMouse(border, attempt % 2, 0);
            isBorderEntered = state->borderDragEnterEvent->WaitForNoThrow(std::chrono::milliseconds(20));
        }
        VERIFY_IS_TRUE(isBorderEntered);

        LOG_OUTPUT(L"Drag it onto the Canvas, and further while the DragLeave deferral is pending.");
        TestServices::InputHelper->MoveMouse(border, 50, 0);
        VERIFY_IS_TRUE(state->borderDragLeaveEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::InputHelper->MoveMouse(border, 80, 0);
        // Start the timer that completes the deferral only now, so that the mouse always moves while it is pending.
        RunOnUIThread([&]() { state->timer->Start(); });
        // Verified below, so that an event that came too early is reported first.
        const bool isDragContinued = state->dragContinuedEvent->WaitForNoThrow(std::chrono::milliseconds(5000));

        LOG_OUTPUT(L"Drop it on the Canvas.");
        TestServices::InputHelper->MouseButtonUp(border, 80, 0, MouseButton::Left);
        releaseMouse.release();
        VERIFY_IS_TRUE(state->dropCompletedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        RestoreForegroundWindowIfAvailable();
        TestServices::WindowHelper->WaitForIdle();

        DragLeaveDeferralState result;
        RunOnUIThread([&]()
        {
            result = *state;
        });
        LOG_OUTPUT(L"Border DragEnter=%d DragLeave=%d (sequence %d), deferral completed at sequence %d, Canvas events while deferred=%d after=%d, Canvas Drop=%d, DropCompleted after the drop=%d result=%d.",
            result.borderDragEnterCount, result.borderDragLeaveCount, result.leaveSequence, result.completeSequence,
            result.canvasEventsWhileDeferred, result.canvasEventsAfterCompletion, result.canvasDropCount, result.isDropCompletedAfterDrop, static_cast<int>(result.dropResult));

        VERIFY_IS_FALSE(result.handlerFailed);
        VERIFY_ARE_EQUAL(1, result.borderDragEnterCount);
        VERIFY_ARE_EQUAL(1, result.borderDragLeaveCount);
        VERIFY_IS_GREATER_THAN(result.completeSequence, result.leaveSequence);
        // Nothing reaches the newly entered Canvas while the DragLeave deferral is pending ...
        VERIFY_ARE_EQUAL(0, result.canvasEventsWhileDeferred);
        // ... and the drag continues on it once the deferral is completed.
        VERIFY_IS_TRUE(isDragContinued);
        VERIFY_ARE_EQUAL(1, result.canvasDropCount);
        VERIFY_IS_TRUE(result.isDropCompletedAfterDrop);
        VERIFY_ARE_EQUAL(::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy, result.dropResult);
    }

    void DragDropInputCoverageIntegrationTests::DragIntoWindowedPopupBeyondContentReachesItsDropTarget()
    {
        TestCleanupWrapper cleanup([]() { DragDropTestCleanup(); });

        // The XAML content is 400x400; the windowed popup extends beyond its right edge.
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

        auto state = std::make_shared<PopupDragState>();
        auto canvasLoadedEvent = std::make_shared<Event>();
        auto targetLoadedEvent = std::make_shared<Event>();

        xaml_controls::Canvas^ canvas = nullptr;
        xaml_shapes::Rectangle^ rect = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_shapes::Rectangle^ target = nullptr;

        auto canvasLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Canvas, Loaded);
        auto targetLoadedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, Loaded);
        auto rectDragStartingRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, DragStarting);
        auto rectDropCompletedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, DropCompleted);
        auto canvasDragEnterRegistration = CreateSafeEventRegistration(xaml_controls::Canvas, DragEnter);
        auto canvasDragLeaveRegistration = CreateSafeEventRegistration(xaml_controls::Canvas, DragLeave);
        auto targetDragEnterRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, DragEnter);
        auto targetDragOverRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, DragOver);
        auto targetDropRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, Drop);

        RunOnUIThread([&]()
        {
            canvas = ref new xaml_controls::Canvas();
            canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            canvas->AllowDrop = true;

            rect = ref new xaml_shapes::Rectangle();
            rect->Width = 60;
            rect->Height = 60;
            rect->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            rect->CanDrag = true;
            xaml_controls::Canvas::SetLeft(rect, 20.0);
            xaml_controls::Canvas::SetTop(rect, 20.0);
            canvas->Children->Append(rect);

            // A windowed popup whose transparent left part overlaps the right edge of the content and whose drop target
            // lies beyond it.
            auto popupContent = ref new xaml_controls::Grid();
            popupContent->Width = 250;
            popupContent->Height = 150;
            target = ref new xaml_shapes::Rectangle();
            target->Width = 100;
            target->Height = 60;
            target->HorizontalAlignment = xaml::HorizontalAlignment::Right;
            target->VerticalAlignment = xaml::VerticalAlignment::Center;
            target->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Goldenrod);
            target->AllowDrop = true;
            popupContent->Children->Append(target);

            popup = ref new xaml_primitives::Popup();
            popup->ShouldConstrainToRootBounds = false;
            popup->HorizontalOffset = 300;
            popup->VerticalOffset = 100;
            popup->Child = popupContent;
            canvas->Children->Append(popup);

            canvasLoadedRegistration.Attach(canvas, [canvasLoadedEvent]() { canvasLoadedEvent->Set(); });
            targetLoadedRegistration.Attach(target, [targetLoadedEvent]() { targetLoadedEvent->Set(); });

            rectDragStartingRegistration.Attach(rect, ref new wf::TypedEventHandler<xaml::UIElement^, xaml::DragStartingEventArgs^>(
                [](xaml::UIElement^, xaml::DragStartingEventArgs^ args)
                {
                    LOG_OUTPUT(L"Rectangle DragStarting.");
                    args->Data->SetText(L"Into a windowed popup");
                    args->Data->RequestedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                }));

            rectDropCompletedRegistration.Attach(rect, ref new wf::TypedEventHandler<xaml::UIElement^, xaml::DropCompletedEventArgs^>(
                [state](xaml::UIElement^, xaml::DropCompletedEventArgs^ args)
                {
                    LOG_OUTPUT(L"Rectangle DropCompleted with result %d.", static_cast<int>(args->DropResult));
                    // A drag aborted right after it started (before reaching any target) also completes; only the drag
                    // that dropped on the target is of interest.
                    if (state->targetDropCount > 0)
                    {
                        state->isDropCompletedAfterDrop = true;
                        state->dropResult = args->DropResult;
                        state->dropCompletedEvent->Set();
                    }
                }));

            canvasDragEnterRegistration.Attach(canvas, ref new xaml::DragEventHandler(
                [state](Platform::Object^, xaml::DragEventArgs^)
                {
                    ++state->canvasDragEnterCount;
                    LOG_OUTPUT(L"Canvas DragEnter.");
                    state->canvasDragEnterEvent->Set();
                }));

            canvasDragLeaveRegistration.Attach(canvas, ref new xaml::DragEventHandler(
                [state](Platform::Object^, xaml::DragEventArgs^)
                {
                    ++state->canvasDragLeaveCount;
                    LOG_OUTPUT(L"Canvas DragLeave.");
                }));

            targetDragEnterRegistration.Attach(target, ref new xaml::DragEventHandler(
                [state](Platform::Object^, xaml::DragEventArgs^ args)
                {
                    ++state->targetDragEnterCount;
                    LOG_OUTPUT(L"Popup target DragEnter.");
                    args->AcceptedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                    state->targetDragEnterEvent->Set();
                }));

            targetDragOverRegistration.Attach(target, ref new xaml::DragEventHandler(
                [](Platform::Object^, xaml::DragEventArgs^ args)
                {
                    args->AcceptedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                }));

            targetDropRegistration.Attach(target, ref new xaml::DragEventHandler(
                [state](Platform::Object^, xaml::DragEventArgs^ args)
                {
                    ++state->targetDropCount;
                    LOG_OUTPUT(L"Popup target Drop.");
                    args->AcceptedOperation = ::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy;
                }));

            TestServices::WindowHelper->WindowContent = canvas;
        });

        canvasLoadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto closePopup = wil::scope_exit([popup]()
        {
            try
            {
                RunOnUIThread([popup]() { popup->IsOpen = false; });
            }
            catch (...)
            {
            }
        });
        RunOnUIThread([&]() { popup->IsOpen = true; });
        VERIFY_IS_TRUE(targetLoadedEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();

        // Points in window content coordinates: on the source, on the content, over the transparent part of the popup
        // beyond the content, and on the popup's drop target.
        const wf::Point source{ 50.0f, 50.0f };
        const wf::Point onContent{ 200.0f, 175.0f };
        const wf::Point beyondContent{ 425.0f, 175.0f };
        wf::Point onTarget{};
        RunOnUIThread([&]()
        {
            onTarget = target->TransformToVisual(canvas)->TransformPoint(wf::Point{ 50.0f, 30.0f });
        });
        LOG_OUTPUT(L"Popup target center in content coordinates: (%f, %f).", onTarget.X, onTarget.Y);
        VERIFY_IS_GREATER_THAN(onTarget.X, 400.0f);

        auto mouse = std::make_shared<std::pair<wf::Point, bool>>(source, false);
        auto releaseMouse = wil::scope_exit([mouse]()
        {
            if (mouse->second)
            {
                mouse->second = false;
                try
                {
                    TestServices::InputHelper->MouseButtonUp(mouse->first, MouseButton::Left);
                }
                catch (...)
                {
                }
            }
        });

        LOG_OUTPUT(L"Press the Rectangle and drag it over the Canvas.");
        TestServices::InputHelper->MoveMouse(source);
        TestServices::WindowHelper->WaitForIdle();
        mouse->second = true;
        TestServices::InputHelper->MouseButtonDown(source, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MouseDrag(source, onContent, MouseButton::Left);
        mouse->first = onContent;
        VERIFY_IS_TRUE(state->canvasDragEnterEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));

        LOG_OUTPUT(L"Drag over the transparent part of the popup beyond the content, then onto the popup's drop target.");
        TestServices::InputHelper->MouseDrag(onContent, beyondContent, MouseButton::Left);
        mouse->first = beyondContent;
        wf::Point current = beyondContent;
        for (int step = 0; step < 3; ++step)
        {
            const wf::Point next{ current.X, current.Y + 5.0f };
            TestServices::InputHelper->MouseDrag(current, next, MouseButton::Left);
            mouse->first = next;
            current = next;
            ::Sleep(100);
        }
        TestServices::InputHelper->MouseDrag(current, onTarget, MouseButton::Left);
        mouse->first = onTarget;
        VERIFY_IS_TRUE(state->targetDragEnterEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));

        LOG_OUTPUT(L"Drop on the popup's drop target.");
        mouse->second = false;
        TestServices::InputHelper->MouseButtonUp(onTarget, MouseButton::Left);
        VERIFY_IS_TRUE(state->dropCompletedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        RestoreForegroundWindowIfAvailable();
        TestServices::WindowHelper->WaitForIdle();

        PopupDragState result;
        RunOnUIThread([&]()
        {
            result = *state;
        });
        LOG_OUTPUT(L"Canvas DragEnter=%d DragLeave=%d, popup target DragEnter=%d Drop=%d, DropCompleted after the drop=%d result=%d.",
            result.canvasDragEnterCount, result.canvasDragLeaveCount, result.targetDragEnterCount, result.targetDropCount,
            result.isDropCompletedAfterDrop, static_cast<int>(result.dropResult));

        // Every DragEnter on the Canvas was matched by a DragLeave once the drag moved on; the popup's target was entered
        // once and the drop there completed with its operation.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(result.canvasDragLeaveCount, 1);
        VERIFY_ARE_EQUAL(result.canvasDragEnterCount, result.canvasDragLeaveCount);
        VERIFY_ARE_EQUAL(1, result.targetDragEnterCount);
        VERIFY_ARE_EQUAL(1, result.targetDropCount);
        VERIFY_IS_TRUE(result.isDropCompletedAfterDrop);
        VERIFY_ARE_EQUAL(::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy, result.dropResult);
    }

    } } }
} } } }
