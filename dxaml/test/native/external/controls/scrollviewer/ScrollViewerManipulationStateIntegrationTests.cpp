// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerManipulationStateIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <ScrollingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        // ScrollViewer view-change bookkeeping; UI thread only.
        struct ViewLog
        {
            bool armed = false;               // record the next intermediate ViewChanging
            bool wasInDirectManipulation = false;
            std::function<void()> onFirstViewChanging;
            std::shared_ptr<Event> changingEvent = std::make_shared<Event>();
            std::shared_ptr<Event> finalEvent = std::make_shared<Event>();
        };

        struct ViewLogRegistrations
        {
            SafeEventRegistrationType(xaml_controls::ScrollViewer, ViewChanging) changing = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanging);
            SafeEventRegistrationType(xaml_controls::ScrollViewer, ViewChanged) changed = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        };

        void AttachViewLog(ViewLogRegistrations& registrations, xaml_controls::ScrollViewer^ scrollViewer, std::shared_ptr<ViewLog> log)
        {
            registrations.changing.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangingEventArgs^>(
                [log](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangingEventArgs^ args)
                {
                    if (log->armed)
                    {
                        log->armed = false;
                        auto scrollViewerPrivate = dynamic_cast<xaml_controls::IScrollViewerPrivate^>(sender);
                        log->wasInDirectManipulation = scrollViewerPrivate && scrollViewerPrivate->IsInDirectManipulation;
                        if (log->onFirstViewChanging)
                        {
                            log->onFirstViewChanging();
                        }
                        log->changingEvent->Set();
                    }
                }));
            registrations.changed.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [log](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                {
                    if (!args->IsIntermediate)
                    {
                        log->finalEvent->Set();
                    }
                }));
        }

        void Arm(const std::shared_ptr<ViewLog>& log)
        {
            log->changingEvent->Reset();
            log->finalEvent->Reset();
            RunOnUIThread([&]() { log->armed = true; });
        }

        // Ctrl+mouse wheel over the element; Ctrl stays down until the zoom's final ViewChanged.
        void CtrlWheelZoomIn(xaml::FrameworkElement^ element, const std::shared_ptr<ViewLog>& log)
        {
            TestServices::InputHelper->MoveMouse(element);
            TestServices::WindowHelper->WaitForIdle();
            Arm(log);
            // Armed before the press: if Ctrl-down is delivered but its acknowledgement throws, Ctrl is still released.
            auto releaseCtrl = wil::scope_exit([]()
            {
                try { TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl"); } catch (...) {}
            });
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
            TestServices::InputHelper->ScrollMouseWheel(element, 2);
            VERIFY_IS_TRUE(log->finalEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool ScrollViewerManipulationStateIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerManipulationStateIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerManipulationStateIntegrationTests::ScrollAndZoomModeChangesDuringAnimatedChangeViewApplyAfterCompletion()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        auto root = LoadContent<xaml_controls::Grid>(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
            L"<ScrollViewer Width='300' Height='240' HorizontalAlignment='Left' VerticalAlignment='Top' IsTabStop='True' ZoomMode='Enabled' "
            L"HorizontalScrollBarVisibility='Auto'><Rectangle Width='900' Height='2400' Fill='SteelBlue'/></ScrollViewer></Grid>");
        VERIFY_IS_NOT_NULL(root);
        if (!root) return;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        RunOnUIThread([&]()
        {
            scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(root->Children->GetAt(0));
            if (scrollViewer)
            {
                scrollViewer->Focus(xaml::FocusState::Keyboard);
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer) return;

        auto log = std::make_shared<ViewLog>();
        ViewLogRegistrations registrations;
        AttachViewLog(registrations, scrollViewer, log);

        // Positive controls: wheel, Down and PageDown each scroll down while the modes are enabled.
        auto scrollsDown = [&](std::function<void()> input, const wchar_t* name)
        {
            const double before = ReadView(scrollViewer).verticalOffset;
            log->finalEvent->Reset();
            input();
            VERIFY_IS_TRUE(log->finalEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
            TestServices::WindowHelper->WaitForIdle();
            const double after = ReadView(scrollViewer).verticalOffset;
            LOG_OUTPUT(L"%s: %.1f -> %.1f", name, before, after);
            VERIFY_IS_GREATER_THAN(after, before + 1.0);
        };
        auto isFocused = [&]()
        {
            bool focused = false;
            RunOnUIThread([&]() { focused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot), scrollViewer); });
            return focused;
        };
        TestServices::InputHelper->MoveMouse(scrollViewer);
        scrollsDown([&]() { TestServices::InputHelper->ScrollMouseWheel(scrollViewer, -1); }, L"Wheel");
        VERIFY_IS_TRUE(isFocused());
        scrollsDown([]() { TestServices::KeyboardHelper->Down(); }, L"Down");
        scrollsDown([]() { TestServices::KeyboardHelper->PageDown(); }, L"PageDown");

        // A programmatic zoom during the DManip-driven animation cancels it and is not overridden by DManip's final zoom.
        log->onFirstViewChanging = [scrollViewer]() { scrollViewer->ZoomToFactor(2.0f); };
        Arm(log);
        RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, 1200.0, nullptr, false /*disableAnimation*/); });
        VERIFY_IS_TRUE(log->changingEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        VERIFY_IS_TRUE(log->finalEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();
        ::Sleep(500);
        TestServices::WindowHelper->WaitForIdle();
        bool zoomedInDManip = false;
        RunOnUIThread([&]() { zoomedInDManip = log->wasInDirectManipulation; });
        const ViewState zoomed = ReadView(scrollViewer);
        LOG_OUTPUT(L"Zoomed during animation: (%.1f, %.1f, %.3f), in DManip=%d", zoomed.horizontalOffset, zoomed.verticalOffset, zoomed.zoomFactor, zoomedInDManip);
        VERIFY_IS_TRUE(zoomedInDManip);
        VERIFY_ARE_EQUAL(2.0f, zoomed.zoomFactor);
        ChangeViewAndWait(scrollViewer, 0.0, 0.0, 1.0f, true /*disableAnimation*/);
        VERIFY_ARE_EQUAL(1.0f, ReadView(scrollViewer).zoomFactor);

        // The handler only touches the ScrollViewer that raised the event.
        log->onFirstViewChanging = [scrollViewer]()
        {
            scrollViewer->HorizontalScrollMode = xaml_controls::ScrollMode::Disabled;
            scrollViewer->VerticalScrollMode = xaml_controls::ScrollMode::Disabled;
            scrollViewer->ZoomMode = xaml_controls::ZoomMode::Disabled;
        };

        Arm(log);
        RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, 1500.0, nullptr, false /*disableAnimation*/); });
        VERIFY_IS_TRUE(log->changingEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        VERIFY_IS_TRUE(log->finalEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();
        const ViewState landed = ReadView(scrollViewer);
        bool wasInDirectManipulation = false;
        RunOnUIThread([&]() { wasInDirectManipulation = log->wasInDirectManipulation; log->onFirstViewChanging = nullptr; });
        LOG_OUTPUT(L"Landed at (%.1f, %.1f, %.2f); modes changed in DManip=%d", landed.horizontalOffset, landed.verticalOffset, landed.zoomFactor, wasInDirectManipulation);
        // The modes changed while DirectManipulation drove the animation (the path under test).
        VERIFY_IS_TRUE(wasInDirectManipulation);
        VERIFY_ARE_EQUAL(1500.0, landed.verticalOffset);
        VERIFY_ARE_EQUAL(0.0, landed.horizontalOffset);
        VERIFY_ARE_EQUAL(1.0f, landed.zoomFactor);

        // User input no longer scrolls or zooms; the keys still go to the focused ScrollViewer.
        VERIFY_IS_TRUE(isFocused());
        TestServices::KeyboardHelper->Down();
        TestServices::KeyboardHelper->PageDown();
        TestServices::InputHelper->ScrollMouseWheel(scrollViewer, -3);
        TestServices::WindowHelper->WaitForIdle();
        ::Sleep(1000);
        TestServices::WindowHelper->WaitForIdle();
        const ViewState afterInput = ReadView(scrollViewer);
        VERIFY_ARE_EQUAL(1500.0, afterInput.verticalOffset);
        VERIFY_ARE_EQUAL(0.0, afterInput.horizontalOffset);

        // A ScrollBar whose ScrollViewer has VerticalScrollMode=Disabled ignores user input: once the deferred mode
        // change is applied, pressing and dragging its Thumb starts no Thumb drag (no Thumb.DragStarted) and does not
        // scroll; re-enabling the mode restores both.
        struct DragResult { double offset = -1.0; int dragStarted = -1; };
        auto dragThumb = [&]()
        {
            DragResult result;
            auto dragStarts = std::make_shared<int>(0);
            auto dragStartedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragStarted);
            xaml_primitives::ScrollBar^ scrollBar = nullptr;
            xaml_primitives::Thumb^ thumb = nullptr;
            wf::Rect bounds = {};
            RunOnUIThread([&]()
            {
                scrollBar = dynamic_cast<xaml_primitives::ScrollBar^>(TreeHelper::GetVisualChildByName(scrollViewer, L"VerticalScrollBar"));
                thumb = dynamic_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(scrollViewer, L"VerticalThumb"));
                if (scrollBar && thumb)
                {
                    bounds = ControlHelper::GetBounds(thumb);
                    dragStartedRegistration.Attach(thumb, ref new xaml_primitives::DragStartedEventHandler(
                        [dragStarts](Platform::Object^, xaml_primitives::DragStartedEventArgs^) { ++*dragStarts; }));
                }
            });
            VERIFY_IS_NOT_NULL(scrollBar);
            VERIFY_IS_NOT_NULL(thumb);
            if (!scrollBar || !thumb) return result;
            TestServices::InputHelper->MoveMouse(scrollBar);
            TestServices::WindowHelper->WaitForIdle();
            const wf::Point center(bounds.X + bounds.Width / 2, bounds.Y + bounds.Height / 2);
            auto release = wil::scope_exit([&]() { try { TestServices::InputHelper->MouseButtonUp(thumb, 0, 0, MouseButton::Left); } catch (...) {} });
            TestServices::InputHelper->MouseButtonDown(thumb, 0, 0, MouseButton::Left);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->MouseDrag(center, wf::Point(center.X, center.Y + 30), MouseButton::Left);
            TestServices::WindowHelper->WaitForIdle(false /*waitForBuildTreeWork*/);
            release.reset();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                result.dragStarted = *dragStarts;
                dragStartedRegistration.Detach();
            });
            result.offset = ReadView(scrollViewer).verticalOffset;
            LOG_OUTPUT(L"Thumb drag: offset %.1f, DragStarted %d", result.offset, result.dragStarted);
            return result;
        };
        const DragResult ignored = dragThumb();
        VERIFY_ARE_EQUAL(1500.0, ignored.offset);
        VERIFY_ARE_EQUAL(0, ignored.dragStarted);
        RunOnUIThread([&]() { scrollViewer->VerticalScrollMode = xaml_controls::ScrollMode::Enabled; });
        const DragResult dragged = dragThumb();
        VERIFY_ARE_EQUAL(1, dragged.dragStarted);
        VERIFY_IS_GREATER_THAN(dragged.offset, 1501.0);

        // Programmatic changes still apply.
        ChangeViewAndWait(scrollViewer, 100.0, 700.0, nullptr, true /*disableAnimation*/);
        const ViewState programmatic = ReadView(scrollViewer);
        VERIFY_ARE_EQUAL(100.0, programmatic.horizontalOffset);
        VERIFY_ARE_EQUAL(700.0, programmatic.verticalOffset);
    }

    void ScrollViewerManipulationStateIntegrationTests::CtrlWheelZoomWithDisabledVerticalScrollBarRestoresVerticalOffset()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        // The hit-test-invisible marker puts the wheel at (250, 250), right of and below the viewport center.
        auto root = LoadContent<xaml_controls::Grid>(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
            L"<ScrollViewer Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top' ZoomMode='Enabled' "
            L"VerticalScrollBarVisibility='Disabled' HorizontalScrollBarVisibility='Auto'><Rectangle Width='900' Height='300' Fill='SteelBlue'/></ScrollViewer>"
            L"<Canvas IsHitTestVisible='False'><Border Canvas.Left='240' Canvas.Top='240' Width='20' Height='20'/></Canvas></Grid>");
        VERIFY_IS_NOT_NULL(root);
        if (!root) return;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml::FrameworkElement^ marker = nullptr;
        RunOnUIThread([&]()
        {
            scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(root->Children->GetAt(0));
            auto canvas = dynamic_cast<xaml_controls::Canvas^>(root->Children->GetAt(1));
            marker = canvas ? dynamic_cast<xaml::FrameworkElement^>(canvas->Children->GetAt(0)) : nullptr;
        });
        VERIFY_IS_NOT_NULL(scrollViewer);
        VERIFY_IS_NOT_NULL(marker);
        if (!scrollViewer || !marker) return;

        auto log = std::make_shared<ViewLog>();
        ViewLogRegistrations registrations;
        AttachViewLog(registrations, scrollViewer, log);
        CtrlWheelZoomIn(marker, log);

        const ViewState view = ReadView(scrollViewer);
        LOG_OUTPUT(L"After Ctrl+wheel: (%.2f, %.2f, %.3f), scrollable=(%.1f, %.1f)", view.horizontalOffset, view.verticalOffset, view.zoomFactor, view.scrollableWidth, view.scrollableHeight);
        VERIFY_IS_GREATER_THAN(view.zoomFactor, 1.01f);
        VERIFY_IS_LESS_THAN(std::abs(view.verticalOffset), 0.5);
        // Zooming about x=250 keeps that content point under the pointer horizontally.
        VERIFY_IS_LESS_THAN(std::abs(view.horizontalOffset - 250.0 * (view.zoomFactor - 1.0f)), 2.0);
    }

    void ScrollViewerManipulationStateIntegrationTests::CtrlWheelZoomOnHorizontalVirtualizedListKeepsValidOffset()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        auto listBox = LoadContent<xaml_controls::ListBox>(
            L"<ListBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='300' Height='120' HorizontalAlignment='Left' VerticalAlignment='Top' "
            L"ScrollViewer.ZoomMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' ScrollViewer.VerticalScrollBarVisibility='Disabled' "
            L"ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.VerticalScrollMode='Disabled'>"
            L"<ListBox.ItemsPanel><ItemsPanelTemplate><VirtualizingStackPanel Orientation='Horizontal'/></ItemsPanelTemplate></ListBox.ItemsPanel></ListBox>");
        VERIFY_IS_NOT_NULL(listBox);
        if (!listBox) return;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 200; i++)
            {
                listBox->Items->Append(ref new Platform::String((L"Item " + std::to_wstring(i)).c_str()));
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        RunOnUIThread([&]()
        {
            listBox->ScrollIntoView(listBox->Items->GetAt(10));
            scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(listBox, L"ScrollViewer"));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer) return;

        // The wheel goes to the ListBox center (x=150); find the realized item under it.
        xaml::FrameworkElement^ item = nullptr;
        for (int i = 0; i < 20 && !item; i++)
        {
            xaml::FrameworkElement^ candidate = nullptr;
            RunOnUIThread([&]() { candidate = dynamic_cast<xaml::FrameworkElement^>(listBox->ContainerFromIndex(i)); });
            if (candidate)
            {
                wf::Rect bounds = BoundsIn(candidate, listBox);
                item = (bounds.Left <= 150.0f && bounds.Right > 150.0f) ? candidate : nullptr;
            }
        }
        VERIFY_IS_NOT_NULL(item);
        if (!item) return;
        wf::Rect itemBefore = BoundsIn(item, listBox);
        const ViewState before = ReadView(scrollViewer);

        auto log = std::make_shared<ViewLog>();
        ViewLogRegistrations registrations;
        AttachViewLog(registrations, scrollViewer, log);
        CtrlWheelZoomIn(listBox, log);

        const ViewState after = ReadView(scrollViewer);
        wf::Rect itemAfter = BoundsIn(item, listBox);
        LOG_OUTPUT(L"Before (%.2f, z=%.2f, sw=%.1f) item x=[%.1f, %.1f]; after (%.2f, z=%.3f, sw=%.1f) item x=[%.1f, %.1f]",
            before.horizontalOffset, before.zoomFactor, before.scrollableWidth, itemBefore.Left, itemBefore.Right,
            after.horizontalOffset, after.zoomFactor, after.scrollableWidth, itemAfter.Left, itemAfter.Right);
        VERIFY_IS_GREATER_THAN(after.zoomFactor, 1.01f);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(after.horizontalOffset, 0.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(after.horizontalOffset, after.scrollableWidth + 0.5);
        // The item under the pointer stays under it and grows by the zoom factor.
        VERIFY_IS_LESS_THAN_OR_EQUAL(itemAfter.Left, 151.0f);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(itemAfter.Right, 149.0f);
        VERIFY_IS_LESS_THAN(std::abs(itemAfter.Width - itemBefore.Width * after.zoomFactor), 1.0f);
    }

    void ScrollViewerManipulationStateIntegrationTests::ViewportWidenedDuringAnimatedChangeViewKeepsAnimationTarget()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        auto root = LoadContent<xaml_controls::Grid>(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
            L"<ScrollViewer Width='300' Height='240' HorizontalAlignment='Left' VerticalAlignment='Top' "
            L"HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Auto'>"
            L"<Rectangle Width='600' Height='2000' Fill='Red'/></ScrollViewer></Grid>");
        VERIFY_IS_NOT_NULL(root);
        if (!root)
        {
            return;
        }
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        RunOnUIThread([&]() { scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(root->Children->GetAt(0)); });
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }
        const ViewState before = ReadView(scrollViewer);
        VERIFY_ARE_EQUAL(0.0, before.horizontalOffset);
        VERIFY_ARE_EQUAL(0.0, before.verticalOffset);
        VerifyNear(300.0, before.scrollableWidth, L"scrollable width before");

        auto log = std::make_shared<ViewLog>();
        ViewLogRegistrations registrations;
        RunOnUIThread([&]()
        {
            AttachViewLog(registrations, scrollViewer, log);
            // From the first animation frame: widen the viewport while the horizontal offset stays 0.
            log->onFirstViewChanging = [scrollViewer]() { scrollViewer->Width = 360; };
        });
        auto detach = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    log->onFirstViewChanging = nullptr;
                    registrations.changing.Detach();
                    registrations.changed.Detach();
                });
            }
            catch (...) {}
        });

        Arm(log);
        bool accepted = false;
        RunOnUIThread([&]() { accepted = scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(900.0), nullptr, false); });
        VERIFY_IS_TRUE(accepted);
        VERIFY_IS_TRUE(log->changingEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));

        // Wait (bounded) for the animation to land on its target.
        ViewState after = {};
        for (int elapsed = 0; elapsed < 10000; elapsed += 100)
        {
            log->finalEvent->WaitForNoThrow(std::chrono::milliseconds(100));
            after = ReadView(scrollViewer);
            if (std::abs(after.verticalOffset - 900.0) <= 0.5)
            {
                break;
            }
        }
        TestServices::WindowHelper->WaitForIdle();
        after = ReadView(scrollViewer);
        bool widenedDuringDirectManipulation = false;
        double viewportWidth = 0;
        RunOnUIThread([&]()
        {
            widenedDuringDirectManipulation = log->wasInDirectManipulation;
            viewportWidth = scrollViewer->ViewportWidth;
        });
        LOG_OUTPUT(L"In DManip at the width change: %d; offsets (%.2f, %.2f); viewport width %.2f; scrollable width %.2f.",
            static_cast<int>(widenedDuringDirectManipulation), after.horizontalOffset, after.verticalOffset, viewportWidth, after.scrollableWidth);
        // Precondition: the width changed while the DManip animation was running.
        VERIFY_IS_TRUE(widenedDuringDirectManipulation);
        VerifyNear(900.0, after.verticalOffset, L"vertical offset");
        VERIFY_ARE_EQUAL(0.0, after.horizontalOffset);
        VerifyNear(360.0, viewportWidth, L"viewport width");
        VerifyNear(240.0, after.scrollableWidth, L"scrollable width");
    }

} } } } } }
