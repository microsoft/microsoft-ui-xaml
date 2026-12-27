// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerMouseInputContractIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        // Last ViewChanged seen; written and read on the UI thread only.
        struct ViewChangedLog
        {
            int count = 0;
            double horizontalOffset = -1.0;
            double verticalOffset = -1.0;
            bool isIntermediate = true;
            std::shared_ptr<Event> finalEvent = std::make_shared<Event>();
        };

        wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>^ MakeViewChangedHandler(std::shared_ptr<ViewChangedLog> log)
        {
            return ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [log](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                {
                    auto scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(sender);
                    log->count++;
                    log->horizontalOffset = scrollViewer->HorizontalOffset;
                    log->verticalOffset = scrollViewer->VerticalOffset;
                    log->isIntermediate = args->IsIntermediate;
                    if (!args->IsIntermediate)
                    {
                        log->finalEvent->Set();
                    }
                });
        }

        ViewChangedLog ReadLog(const std::shared_ptr<ViewChangedLog>& log)
        {
            ViewChangedLog copy;
            RunOnUIThread([&]() { copy = *log; });
            return copy;
        }

        // 300x240 ScrollViewer with both ScrollBars visible over 1200x960 content (ScrollableWidth 900, ScrollableHeight 720).
        xaml_controls::ScrollViewer^ LoadScrollViewer(const wchar_t* extraAttributes)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
            std::wstring markup =
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"<ScrollViewer Width='300' Height='240' HorizontalAlignment='Left' VerticalAlignment='Top' "
                L"HorizontalScrollBarVisibility='Visible' VerticalScrollBarVisibility='Visible' ";
            markup.append(extraAttributes).append(L"><Rectangle Width='1200' Height='960' Fill='SteelBlue'/></ScrollViewer></Grid>");
            auto root = LoadContent<xaml_controls::Grid>(ref new Platform::String(markup.c_str()));
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
            if (root)
            {
                RunOnUIThread([&]() { scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(root->Children->GetAt(0)); });
            }
            return scrollViewer;
        }

        struct ScrollBarPart
        {
            xaml_primitives::ScrollBar^ scrollBar = nullptr;
            xaml::FrameworkElement^ part = nullptr;
            wf::Point center = {};
        };

        // Hovers the ScrollBar so it expands to its mouse layout, then hovers the named part (Thumb, SmallIncrease, LargeIncrease).
        ScrollBarPart HoverScrollBarPart(xaml_controls::ScrollViewer^ scrollViewer, bool horizontal, const wchar_t* partSuffix)
        {
            ScrollBarPart result;
            const std::wstring orientation = horizontal ? L"Horizontal" : L"Vertical";
            RunOnUIThread([&]()
            {
                result.scrollBar = dynamic_cast<xaml_primitives::ScrollBar^>(TreeHelper::GetVisualChildByName(scrollViewer, ref new Platform::String((orientation + L"ScrollBar").c_str())));
                if (result.scrollBar)
                {
                    result.part = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(result.scrollBar, ref new Platform::String((orientation + partSuffix).c_str())));
                }
            });
            if (!result.part)
            {
                return result;
            }
            TestServices::InputHelper->MoveMouse(result.scrollBar);
            TestServices::WindowHelper->WaitForIdle();
            // The ScrollBar animates to its mouse layout; wait (bounded) until the part's bounds stop changing, then
            // hover its final center so a following press lands on it.
            wf::Rect previous = {};
            for (int attempt = 0; attempt < 30; ++attempt)
            {
                TestServices::InputHelper->MoveMouse(result.part);
                TestServices::WindowHelper->WaitForIdle();
                wf::Rect bounds = {};
                RunOnUIThread([&]() { bounds = ControlHelper::GetBounds(result.part); });
                const bool stable = attempt > 0 && std::abs(bounds.X - previous.X) < 0.5 && std::abs(bounds.Y - previous.Y) < 0.5 &&
                    std::abs(bounds.Width - previous.Width) < 0.5 && std::abs(bounds.Height - previous.Height) < 0.5;
                previous = bounds;
                result.center = wf::Point(bounds.X + bounds.Width / 2, bounds.Y + bounds.Height / 2);
                if (stable) break;
                ::Sleep(100);
            }
            return result;
        }

        // MouseDrag leaves the left button pressed; this releases it if the test exits early.
        auto ReleaseLeftButtonOnExit(wf::Point point)
        {
            return wil::scope_exit([point]()
            {
                try { TestServices::InputHelper->MouseButtonUp(point, MouseButton::Left); } catch (...) {}
            });
        }

        double ReadScrollBarValue(xaml_primitives::ScrollBar^ scrollBar)
        {
            double value = -1.0;
            RunOnUIThread([&]() { value = scrollBar->Value; });
            return value;
        }

        wf::Point Offset(wf::Point point, bool horizontal, float distance)
        {
            return horizontal ? wf::Point(point.X + distance, point.Y) : wf::Point(point.X, point.Y + distance);
        }
    }

    bool ScrollViewerMouseInputContractIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerMouseInputContractIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerMouseInputContractIntegrationTests::ValidateDeferredScrollingWhileDraggingThumbs()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scrollViewer = LoadScrollViewer(L"IsDeferredScrollingEnabled='True'");
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer) return;

        auto log = std::make_shared<ViewChangedLog>();
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        viewChangedRegistration.Attach(scrollViewer, MakeViewChangedHandler(log));

        // Horizontal first, then vertical: the second drag must not re-apply the first axis' deferred value.
        for (const bool horizontal : { true, false })
        {
            LOG_OUTPUT(L"Deferred %s thumb drag.", horizontal ? L"horizontal" : L"vertical");
            const auto thumb = HoverScrollBarPart(scrollViewer, horizontal, L"Thumb");
            VERIFY_IS_NOT_NULL(thumb.part);
            if (!thumb.part) return;

            const ViewState before = ReadView(scrollViewer);
            const wf::Point end = Offset(thumb.center, horizontal, 60.0f);
            auto releaseButton = ReleaseLeftButtonOnExit(end);
            TestServices::InputHelper->MouseDrag(thumb.center, end, MouseButton::Left);
            TestServices::WindowHelper->WaitForIdle();

            const ViewState during = ReadView(scrollViewer);
            const double thumbValue = ReadScrollBarValue(thumb.scrollBar);
            const int viewChangedCountDuring = ReadLog(log).count;
            log->finalEvent->Reset();

            TestServices::InputHelper->MouseButtonUp(end, MouseButton::Left);
            releaseButton.release();
            VERIFY_IS_TRUE(log->finalEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
            TestServices::WindowHelper->WaitForIdle();

            const ViewState after = ReadView(scrollViewer);
            const ViewChangedLog last = ReadLog(log);
            const double barValueAfter = ReadScrollBarValue(thumb.scrollBar);
            LOG_OUTPUT(L"before=(%.1f,%.1f) during=(%.1f,%.1f) thumbValue=%.1f after=(%.1f,%.1f) bar=%.1f viewChanged=%d/%d",
                before.horizontalOffset, before.verticalOffset, during.horizontalOffset, during.verticalOffset, thumbValue,
                after.horizontalOffset, after.verticalOffset, barValueAfter, viewChangedCountDuring, last.count);

            const double offsetBefore = horizontal ? before.horizontalOffset : before.verticalOffset;
            const double offsetAfter = horizontal ? after.horizontalOffset : after.verticalOffset;
            const double otherBefore = horizontal ? before.verticalOffset : before.horizontalOffset;
            const double otherAfter = horizontal ? after.verticalOffset : after.horizontalOffset;

            // While pressed the thumb moved (the ScrollBar value follows it) but neither offset changed.
            VERIFY_IS_GREATER_THAN(thumbValue, offsetBefore + 50.0);
            VERIFY_ARE_EQUAL(before.horizontalOffset, during.horizontalOffset);
            VERIFY_ARE_EQUAL(before.verticalOffset, during.verticalOffset);

            // The release applies the deferred thumb value to the dragged axis only, and a final ViewChanged reports it.
            VERIFY_IS_LESS_THAN(std::abs(offsetAfter - thumbValue), 0.5);
            VERIFY_ARE_EQUAL(otherBefore, otherAfter);
            VERIFY_IS_LESS_THAN(std::abs(barValueAfter - offsetAfter), 0.5);
            VERIFY_IS_GREATER_THAN(last.count, viewChangedCountDuring);
            VERIFY_IS_FALSE(last.isIntermediate);
            VERIFY_IS_LESS_THAN(std::abs((horizontal ? last.horizontalOffset : last.verticalOffset) - offsetAfter), 0.5);

            if (horizontal)
            {
                // Move away from the applied value so a stale deferred horizontal value would show on the next release.
                ChangeViewAndWait(scrollViewer, 50.0, nullptr, nullptr, true /*disableAnimation*/);
            }
        }
    }

    void ScrollViewerMouseInputContractIntegrationTests::ValidateProgrammaticScrollDuringHorizontalThumbDrag()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scrollViewer = LoadScrollViewer(L"");
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer) return;

        const auto thumb = HoverScrollBarPart(scrollViewer, true /*horizontal*/, L"Thumb");
        VERIFY_IS_NOT_NULL(thumb.part);
        if (!thumb.part) return;

        // 400 is beyond where the whole 60 px drag alone could reach from 0, so the result shows where the drag continued from.
        const wf::Point middle = Offset(thumb.center, true, 30.0f);
        const wf::Point end = Offset(thumb.center, true, 60.0f);
        auto releaseButton = ReleaseLeftButtonOnExit(end);
        TestServices::InputHelper->MouseDrag(thumb.center, middle, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();
        const double firstSegment = ReadView(scrollViewer).horizontalOffset;

        bool accepted = false;
        bool isDragging = false;
        RunOnUIThread([&]() { accepted = scrollViewer->ChangeView(400.0, nullptr, nullptr, true /*disableAnimation*/); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { isDragging = safe_cast<xaml_primitives::Thumb^>(thumb.part)->IsDragging; });
        const double afterJump = ReadView(scrollViewer).horizontalOffset;

        TestServices::InputHelper->MoveMouse(end);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MouseButtonUp(end, MouseButton::Left);
        releaseButton.release();
        TestServices::WindowHelper->WaitForIdle();

        const ViewState result = ReadView(scrollViewer);
        const double barValue = ReadScrollBarValue(thumb.scrollBar);
        LOG_OUTPUT(L"Drag probe: first segment %.1f, dragging %d, after jump %.1f, result (%.1f, %.1f), bar %.1f",
            firstSegment, isDragging ? 1 : 0, afterJump, result.horizontalOffset, result.verticalOffset, barValue);

        VERIFY_IS_TRUE(isDragging);
        VERIFY_IS_TRUE(accepted);
        VERIFY_IS_GREATER_THAN(firstSegment, 20.0);
        VERIFY_IS_LESS_THAN(firstSegment, 300.0);
        VERIFY_ARE_EQUAL(400.0, afterJump);
        // The second 30 px segment scrolls further from the programmatic offset (the first segment loses some movement to the press).
        VERIFY_IS_GREATER_THAN(result.horizontalOffset, 400.0 + firstSegment);
        VERIFY_IS_LESS_THAN(result.horizontalOffset, 900.0);
        VERIFY_IS_LESS_THAN(std::abs(barValue - result.horizontalOffset), 0.5);
        VERIFY_ARE_EQUAL(0.0, result.verticalOffset);
    }

    void ScrollViewerMouseInputContractIntegrationTests::ValidateDisabledScrollModeIgnoresScrollBarRepeatButtons()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scrollViewer = LoadScrollViewer(L"HorizontalScrollMode='Disabled' VerticalScrollMode='Disabled'");
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer) return;

        auto log = std::make_shared<ViewChangedLog>();
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        viewChangedRegistration.Attach(scrollViewer, MakeViewChangedHandler(log));

        auto clickPart = [&](bool horizontal, const wchar_t* partSuffix)
        {
            const auto part = HoverScrollBarPart(scrollViewer, horizontal, partSuffix);
            VERIFY_IS_NOT_NULL(part.part);
            if (part.part)
            {
                TestServices::InputHelper->ClickMouseButton(MouseButton::Left, part.part);
                TestServices::WindowHelper->WaitForIdle();
            }
            return part.part != nullptr;
        };

        for (const bool horizontal : { true, false })
        {
            if (!clickPart(horizontal, L"SmallIncrease") || !clickPart(horizontal, L"LargeIncrease")) return;
        }
        const ViewState disabled = ReadView(scrollViewer);
        VERIFY_ARE_EQUAL(0.0, disabled.horizontalOffset);
        VERIFY_ARE_EQUAL(0.0, disabled.verticalOffset);
        VERIFY_ARE_EQUAL(0, ReadLog(log).count);

        // Positive control: the same buttons scroll by a line, then by a viewport, once the modes are enabled.
        double viewportWidth = 0.0;
        double viewportHeight = 0.0;
        RunOnUIThread([&]()
        {
            scrollViewer->HorizontalScrollMode = xaml_controls::ScrollMode::Enabled;
            scrollViewer->VerticalScrollMode = xaml_controls::ScrollMode::Enabled;
            viewportWidth = scrollViewer->ViewportWidth;
            viewportHeight = scrollViewer->ViewportHeight;
        });
        TestServices::WindowHelper->WaitForIdle();

        for (const bool horizontal : { true, false })
        {
            auto offsetOf = [horizontal](const ViewState& view) { return horizontal ? view.horizontalOffset : view.verticalOffset; };
            const double viewport = horizontal ? viewportWidth : viewportHeight;
            if (!clickPart(horizontal, L"SmallIncrease")) return;
            const ViewState afterLine = ReadView(scrollViewer);
            if (!clickPart(horizontal, L"LargeIncrease")) return;
            const ViewState afterPage = ReadView(scrollViewer);
            LOG_OUTPUT(L"%s: line=(%.1f,%.1f) page=(%.1f,%.1f) viewport=%.1f", horizontal ? L"horizontal" : L"vertical",
                afterLine.horizontalOffset, afterLine.verticalOffset, afterPage.horizontalOffset, afterPage.verticalOffset, viewport);

            VERIFY_IS_GREATER_THAN(offsetOf(afterLine), 0.0);
            VERIFY_IS_LESS_THAN(offsetOf(afterLine), viewport / 4);
            VERIFY_IS_LESS_THAN(std::abs(offsetOf(afterPage) - offsetOf(afterLine) - viewport), 0.5);
            // The other axis is not touched (vertical is still 0 after the horizontal clicks).
            VERIFY_ARE_EQUAL(horizontal ? 0.0 : afterLine.horizontalOffset, horizontal ? afterPage.verticalOffset : afterPage.horizontalOffset);
        }
    }

    void ScrollViewerMouseInputContractIntegrationTests::ValidatePrivateWheelAndBringIntoViewIgnoreFlags()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        std::wstring markup =
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
            L"<ScrollViewer Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'><StackPanel>";
        for (int i = 0; i < 20; i++)
        {
            markup.append(L"<Rectangle Height='50' Fill='").append(i % 2 ? L"Red" : L"Blue").append(L"'/>");
        }
        markup.append(L"</StackPanel></ScrollViewer></Grid>");
        auto root = LoadContent<xaml_controls::Grid>(ref new Platform::String(markup.c_str()));
        VERIFY_IS_NOT_NULL(root);
        if (!root) return;

        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_controls::IScrollViewerPrivate^ scrollViewerPrivate = nullptr;
        xaml::FrameworkElement^ target = nullptr;
        RunOnUIThread([&]()
        {
            scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(root->Children->GetAt(0));
            scrollViewerPrivate = dynamic_cast<xaml_controls::IScrollViewerPrivate^>(scrollViewer);
            auto panel = scrollViewer ? dynamic_cast<xaml_controls::StackPanel^>(scrollViewer->Content) : nullptr;
            target = panel ? dynamic_cast<xaml::FrameworkElement^>(panel->Children->GetAt(16)) : nullptr;
        });
        VERIFY_IS_NOT_NULL(scrollViewerPrivate);
        VERIFY_IS_NOT_NULL(target);
        if (!scrollViewerPrivate || !target) return;

        auto log = std::make_shared<ViewChangedLog>();
        auto wheelCount = std::make_shared<int>(0);
        auto wheelEvent = std::make_shared<Event>();
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        auto wheelRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, PointerWheelChangedEvent);
        viewChangedRegistration.Attach(scrollViewer, MakeViewChangedHandler(log));
        wheelRegistration.Attach(scrollViewer, ref new xaml_input::PointerEventHandler([wheelCount, wheelEvent](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
        {
            (*wheelCount)++;
            wheelEvent->Set();
        }));

        // Sets the flags (-1 leaves one unchanged) and verifies both getters read back the expected values.
        auto setAndVerifyFlags = [&](int wheelIgnored, int bringIntoViewIgnored, bool expectedWheel, bool expectedBringIntoView)
        {
            bool wheel = !expectedWheel;
            bool bringIntoView = !expectedBringIntoView;
            RunOnUIThread([&]()
            {
                if (wheelIgnored >= 0) scrollViewerPrivate->ArePointerWheelEventsIgnored = wheelIgnored != 0;
                if (bringIntoViewIgnored >= 0) scrollViewerPrivate->IsRequestBringIntoViewIgnored = bringIntoViewIgnored != 0;
                wheel = scrollViewerPrivate->ArePointerWheelEventsIgnored;
                bringIntoView = scrollViewerPrivate->IsRequestBringIntoViewIgnored;
            });
            VERIFY_ARE_EQUAL(expectedWheel, wheel);
            VERIFY_ARE_EQUAL(expectedBringIntoView, bringIntoView);
        };
        // Runs the input and reports whether a final ViewChanged followed (bounded wait).
        auto finalViewChangedAfter = [&](std::function<void()> input, int waitMs)
        {
            log->finalEvent->Reset();
            input();
            const bool changed = log->finalEvent->WaitForNoThrow(std::chrono::milliseconds(waitMs));
            TestServices::WindowHelper->WaitForIdle();
            return changed;
        };
        auto wheelDown = [&]()
        {
            wheelEvent->Reset();
            TestServices::InputHelper->ScrollMouseWheel(scrollViewer, -2);
            VERIFY_IS_TRUE(wheelEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        };
        auto bringTargetIntoView = [&]() { RunOnUIThread([&]() { target->StartBringIntoView(); }); };

        setAndVerifyFlags(-1, -1, false, false);
        setAndVerifyFlags(1, -1, true, false);
        TestServices::InputHelper->MoveMouse(scrollViewer);
        TestServices::WindowHelper->WaitForIdle();

        // Wheel input reaches the ScrollViewer but does not scroll it while ignored.
        VERIFY_IS_FALSE(finalViewChangedAfter(wheelDown, 1500));
        VERIFY_ARE_EQUAL(0.0, ReadView(scrollViewer).verticalOffset);
        int wheelEvents = 0;
        RunOnUIThread([&]() { wheelEvents = *wheelCount; });
        VERIFY_ARE_EQUAL(1, wheelEvents);

        setAndVerifyFlags(0, -1, false, false);
        VERIFY_IS_TRUE(finalViewChangedAfter(wheelDown, 5000));
        const double wheelOffset = ReadView(scrollViewer).verticalOffset;
        LOG_OUTPUT(L"Offset after the accepted wheel: %.1f", wheelOffset);
        VERIFY_IS_GREATER_THAN(wheelOffset, 0.0);

        ChangeViewAndWait(scrollViewer, nullptr, 0.0, nullptr, true /*disableAnimation*/);
        VERIFY_ARE_EQUAL(0.0, ReadView(scrollViewer).verticalOffset);

        // Bring-into-view requests from content are ignored while the flag is set.
        setAndVerifyFlags(-1, 1, false, true);
        VERIFY_IS_FALSE(finalViewChangedAfter(bringTargetIntoView, 1500));
        VERIFY_ARE_EQUAL(0.0, ReadView(scrollViewer).verticalOffset);

        setAndVerifyFlags(-1, 0, false, false);
        VERIFY_IS_TRUE(finalViewChangedAfter(bringTargetIntoView, 5000));
        wf::Rect targetBounds = BoundsIn(target, scrollViewer);
        LOG_OUTPUT(L"Target bounds in the viewport: top=%.1f bottom=%.1f", targetBounds.Top, targetBounds.Bottom);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(targetBounds.Top, -0.5f);
        VERIFY_IS_LESS_THAN_OR_EQUAL(targetBounds.Bottom, 200.5f);
        VERIFY_IS_GREATER_THAN(ReadView(scrollViewer).verticalOffset, 600.0);
    }

} } } } } }
