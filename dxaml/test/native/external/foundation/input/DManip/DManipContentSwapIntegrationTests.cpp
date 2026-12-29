// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "DManipContentSwapIntegrationTests.h"
#include <XamlTailored.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <HostingCoverageTestHelpers.h>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace Microsoft::UI::Xaml::Tests::Foundation::Input {

namespace
{
    const double c_viewerWidth = 300.0;
    const double c_viewerHeight = 200.0;
    // Item heights of the original and the replacement content; their snap points first meet at 630.
    const double c_oldItemHeight = 90.0;
    const double c_newItemHeight = 70.0;
    const double c_firstCommonSnapPoint = 630.0;
    const int c_oldItemCount = 25;
    const int c_newItemCount = 30;
    const std::chrono::milliseconds c_swapTimeout(5000);

    xaml_controls::StackPanel^ CreateItems(int count, double itemHeight, bool regularSnapPoints)
    {
        auto panel = ref new xaml_controls::StackPanel();
        panel->Width = c_viewerWidth;
        panel->AreScrollSnapPointsRegular = regularSnapPoints;
        for (int i = 0; i < count; ++i)
        {
            auto item = ref new xaml_controls::Border();
            item->Height = itemHeight;
            item->Background = ref new xaml_media::SolidColorBrush((i % 2) ? Microsoft::UI::Colors::LightBlue : Microsoft::UI::Colors::Orange);
            panel->Children->Append(item);
        }
        return panel;
    }

    xaml_controls::ScrollViewer^ CreateScrollViewer(xaml_controls::StackPanel^ content, xaml_controls::SnapPointsType snapPointsType)
    {
        xaml_controls::ScrollViewer^ viewer = nullptr;
        RunOnUIThread([&]()
        {
            viewer = ref new xaml_controls::ScrollViewer();
            viewer->Width = c_viewerWidth;
            viewer->Height = c_viewerHeight;
            viewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Disabled;
            viewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
            viewer->VerticalSnapPointsType = snapPointsType;
            viewer->Content = content;

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(viewer);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        return viewer;
    }

    // ViewChanged bookkeeping, written on the UI thread and read there after bounded waits.
    struct WheelScrollLog
    {
        bool armed = false;
        // The content is only changed from an intermediate ViewChanged whose offset is below this limit (the offset where
        // the notch ends without a change), which proves the wheel animation is still running.
        double inFlightLimit = 0.0;
        int contentChanges = 0;
        HRESULT contentChangeHr = S_OK;
        double offsetAtContentChange = -1.0;
        int finalViewChanges = 0;
        double lastFinalOffset = -1.0;
        double lastFinalExtent = -1.0;
    };

    // UI thread. Whether an intermediate ViewChanged at this offset may change the content.
    bool ShouldChangeContent(const WheelScrollLog& log, double offset)
    {
        return log.armed && log.contentChanges == 0 && offset > 0.0 && offset < log.inFlightLimit;
    }

    // UI thread. Records a final ViewChanged. A notch that ends before the content was changed disarms the log: that
    // attempt missed the in-flight window.
    void RecordFinalViewChange(WheelScrollLog& log, xaml_controls::ScrollViewer^ viewer, Event& finalViewChangedEvent)
    {
        if (log.armed)
        {
            if (log.contentChanges > 0)
            {
                ++log.finalViewChanges;
                log.lastFinalOffset = viewer->VerticalOffset;
                log.lastFinalExtent = viewer->ExtentHeight;
            }
            else
            {
                log.armed = false;
            }
        }
        finalViewChangedEvent.Set();
    }

    double ReadVerticalOffset(xaml_controls::ScrollViewer^ viewer)
    {
        double offset = -1.0;
        RunOnUIThread([&]() { offset = viewer->VerticalOffset; });
        return offset;
    }

    void ResetToTop(xaml_controls::ScrollViewer^ viewer)
    {
        RunOnUIThread([&]() { viewer->ChangeView(nullptr, 0.0, nullptr, true /*disableAnimation*/); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0.0, ReadVerticalOffset(viewer));
    }

    // One mouse-wheel notch down from the top that ends without any content change. Returns where it ends.
    double ScrollReferenceNotch(xaml_controls::ScrollViewer^ viewer, Event& finalViewChangedEvent)
    {
        ResetToTop(viewer);
        finalViewChangedEvent.Reset();
        TestServices::InputHelper->ScrollMouseWheel(viewer, -1);
        finalViewChangedEvent.WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        return ReadVerticalOffset(viewer);
    }

    struct NotchOutcome
    {
        bool changed = false;
        bool finished = false;
        bool timedOut = false;
    };

    const int c_maxNotchAttempts = 5;

    // Scrolls one mouse-wheel notch down from the top until the ViewChanged handler changed the content while the
    // wheel animation was still running. The notch can end before XAML reports an in-flight offset (a busy machine can
    // process the queued DManip statuses in one UI tick, and the last delta is reported as intermediate too): only such
    // an observed miss, whose final ViewChanged was seen so the notch is over, is retried from the top, a bounded number
    // of times. A notch without a final ViewChanged within the timeout is reported as timed out and not retried, since
    // its late notifications could otherwise be attributed to the next attempt.
    NotchOutcome ScrollNotchChangingContentInFlight(
        xaml_controls::ScrollViewer^ viewer,
        const std::shared_ptr<WheelScrollLog>& log,
        Event& finalViewChangedEvent,
        double inFlightLimit)
    {
        NotchOutcome outcome;
        for (int attempt = 1; attempt <= c_maxNotchAttempts && !outcome.changed; ++attempt)
        {
            ResetToTop(viewer);
            finalViewChangedEvent.Reset();
            RunOnUIThread([&]()
            {
                *log = WheelScrollLog{};
                log->inFlightLimit = inFlightLimit;
                log->armed = true;
            });
            TestServices::InputHelper->ScrollMouseWheel(viewer, -1);
            outcome.finished = finalViewChangedEvent.WaitForNoThrow(c_swapTimeout);
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                outcome.changed = log->contentChanges > 0;
                if (!outcome.changed)
                {
                    log->armed = false;
                }
            });
            if (!outcome.finished)
            {
                outcome.timedOut = true;
                LOG_OUTPUT(L"Attempt %d: no final ViewChanged within %lld ms.", attempt, static_cast<long long>(c_swapTimeout.count()));
                break;
            }
            if (!outcome.changed)
            {
                LOG_OUTPUT(L"Attempt %d: the notch ended before a ViewChanged reported an offset below %.2f; retrying.", attempt, inFlightLimit);
            }
        }
        outcome.finished = outcome.changed && outcome.finished;
        return outcome;
    }
}

bool DManipContentSwapIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool DManipContentSwapIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool DManipContentSwapIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void DManipContentSwapIntegrationTests::SwapContentDuringMouseWheelScrollAppliesNewSnapPoints()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 400), 1.0f);

    auto log = std::make_shared<WheelScrollLog>();
    auto finalViewChangedEvent = std::make_shared<Event>();
    auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);

    xaml_controls::StackPanel^ oldContent = nullptr;
    xaml_controls::StackPanel^ newContent = nullptr;
    RunOnUIThread([&]()
    {
        // Old content: irregular snap points at every 90-pixel item. New content: regular 70-pixel snap points, measured
        // up front so its snap points are known when it replaces the old content.
        oldContent = CreateItems(c_oldItemCount, c_oldItemHeight, false /*regularSnapPoints*/);
        newContent = CreateItems(c_newItemCount, c_newItemHeight, true /*regularSnapPoints*/);
        newContent->Measure(wf::Size(static_cast<float>(c_viewerWidth), std::numeric_limits<float>::infinity()));
    });
    auto viewer = CreateScrollViewer(oldContent, xaml_controls::SnapPointsType::Mandatory);
    auto release = wil::scope_exit([&]()
    {
        RunCleanupStepOnUIThread([&]() { if (viewChangedRegistration.IsAttached()) { viewChangedRegistration.Detach(); } });
        RunCleanupStepOnUIThread([&]() { viewer = nullptr; oldContent = nullptr; newContent = nullptr; });
    });

    double initialExtent = -1.0;
    RunOnUIThread([&]()
    {
        initialExtent = viewer->ExtentHeight;
        auto replacement = newContent;
        viewChangedRegistration.Attach(viewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
            [log, finalViewChangedEvent, replacement](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
        {
            auto sv = safe_cast<xaml_controls::ScrollViewer^>(sender);
            if (args->IsIntermediate)
            {
                // Swap while the wheel animation is still running.
                if (ShouldChangeContent(*log, sv->VerticalOffset))
                {
                    ++log->contentChanges;
                    log->offsetAtContentChange = sv->VerticalOffset;
                    try
                    {
                        sv->Content = replacement;
                    }
                    catch (Platform::Exception^ e)
                    {
                        log->contentChangeHr = e->HResult;
                    }
                }
            }
            else
            {
                RecordFinalViewChange(*log, sv, *finalViewChangedEvent);
            }
        }));
    });

    VERIFY_ARE_EQUAL(c_oldItemCount * c_oldItemHeight, initialExtent);
    LOG_OUTPUT(L"Reference: one mouse-wheel notch down from the top with the original content.");
    const double notchOffset = ScrollReferenceNotch(viewer, *finalViewChangedEvent);
    LOG_OUTPUT(L"One notch scrolls to %.2f.", notchOffset);
    VERIFY_IS_TRUE(notchOffset > 0.0);

    LOG_OUTPUT(L"Same notch; the content is swapped while the scroll animates.");
    const auto notch = ScrollNotchChangingContentInFlight(viewer, log, *finalViewChangedEvent, notchOffset - 0.01);
    const bool swapped = notch.changed;
    const bool finished = notch.finished;
    TestServices::WindowHelper->WaitForIdle();

    WheelScrollLog result;
    double offset = -1.0;
    double extent = -1.0;
    bool hasNewContent = false;
    RunOnUIThread([&]()
    {
        log->armed = false;
        result = *log;
        offset = viewer->VerticalOffset;
        extent = viewer->ExtentHeight;
        hasNewContent = IdentityOf(viewer->Content) == IdentityOf(newContent);
        viewChangedRegistration.Detach();
    });

    LOG_OUTPUT(L"Swapped at offset %.2f; %d final ViewChanged, last at %.2f; offset now %.2f, extent %.2f.",
        result.offsetAtContentChange, result.finalViewChanges, result.lastFinalOffset, offset, extent);
    VERIFY_IS_FALSE(notch.timedOut, L"Every wheel notch attempt ends with a final ViewChanged within the timeout.");
    VERIFY_IS_TRUE(swapped, L"An intermediate ViewChanged reports an offset short of the notch's end, while the wheel animation runs.");
    VERIFY_IS_TRUE(finished, L"The wheel scroll completes after the swap.");
    VERIFY_ARE_EQUAL(1, result.contentChanges);
    VERIFY_ARE_EQUAL(S_OK, result.contentChangeHr);
    VERIFY_IS_TRUE(hasNewContent);
    VERIFY_IS_TRUE(result.finalViewChanges >= 1);
    VERIFY_ARE_EQUAL(result.lastFinalOffset, offset, L"Nothing moves after the last final ViewChanged.");
    VERIFY_ARE_EQUAL(c_newItemCount * c_newItemHeight, extent);
    VERIFY_ARE_EQUAL(c_newItemCount * c_newItemHeight, result.lastFinalExtent);
    // One notch lands on a mandatory snap point of the new content: a positive multiple of 70 below 630 (the first
    // offset that is also a snap point of the old content).
    VERIFY_IS_TRUE(offset > 0.0);
    VERIFY_IS_TRUE(offset < c_firstCommonSnapPoint);
    VERIFY_ARE_EQUAL(0.0, std::fmod(offset, c_newItemHeight));
}

void DManipContentSwapIntegrationTests::ContentRemovedAndRestoredDuringWheelScroll()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 400), 1.0f);

    auto log = std::make_shared<WheelScrollLog>();
    auto finalViewChangedEvent = std::make_shared<Event>();
    auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);

    xaml_controls::StackPanel^ content = nullptr;
    RunOnUIThread([&]()
    {
        content = CreateItems(c_oldItemCount, c_oldItemHeight, false /*regularSnapPoints*/);
    });
    auto viewer = CreateScrollViewer(content, xaml_controls::SnapPointsType::None);
    auto release = wil::scope_exit([&]()
    {
        RunCleanupStepOnUIThread([&]() { if (viewChangedRegistration.IsAttached()) { viewChangedRegistration.Detach(); } });
        RunCleanupStepOnUIThread([&]() { viewer = nullptr; content = nullptr; });
    });
    const double extentHeight = c_oldItemCount * c_oldItemHeight;

    RunOnUIThread([&]()
    {
        viewChangedRegistration.Attach(viewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
            [log, finalViewChangedEvent](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
        {
            auto sv = safe_cast<xaml_controls::ScrollViewer^>(sender);
            if (args->IsIntermediate)
            {
                // Remove and restore the content within the same frame, while the wheel animation is running.
                if (ShouldChangeContent(*log, sv->VerticalOffset))
                {
                    ++log->contentChanges;
                    log->offsetAtContentChange = sv->VerticalOffset;
                    try
                    {
                        auto current = sv->Content;
                        sv->Content = nullptr;
                        sv->Content = current;
                    }
                    catch (Platform::Exception^ e)
                    {
                        log->contentChangeHr = e->HResult;
                    }
                }
            }
            else
            {
                RecordFinalViewChange(*log, sv, *finalViewChangedEvent);
            }
        }));
    });

    LOG_OUTPUT(L"Reference: one mouse-wheel notch down from the top.");
    const double notchOffset = ScrollReferenceNotch(viewer, *finalViewChangedEvent);
    LOG_OUTPUT(L"One notch scrolls to %.2f.", notchOffset);
    VERIFY_IS_TRUE(notchOffset > 0.0);
    VERIFY_IS_TRUE(notchOffset < extentHeight - c_viewerHeight);

    LOG_OUTPUT(L"Same notch; the content is removed and restored while the scroll animates.");
    const auto notch = ScrollNotchChangingContentInFlight(viewer, log, *finalViewChangedEvent, notchOffset - 0.01);
    const bool changed = notch.changed;
    const bool finished = notch.finished;
    TestServices::WindowHelper->WaitForIdle();

    WheelScrollLog afterChange;
    double extent = -1.0;
    double offsetAfterRestore = -1.0;
    bool hasSameContent = false;
    RunOnUIThread([&]()
    {
        log->armed = false;
        afterChange = *log;
        extent = viewer->ExtentHeight;
        offsetAfterRestore = viewer->VerticalOffset;
        hasSameContent = IdentityOf(viewer->Content) == IdentityOf(content);
    });
    LOG_OUTPUT(L"Content restored at offset %.2f; %d final ViewChanged, last at %.2f; offset now %.2f.",
        afterChange.offsetAtContentChange, afterChange.finalViewChanges, afterChange.lastFinalOffset, offsetAfterRestore);
    VERIFY_IS_FALSE(notch.timedOut, L"Every wheel notch attempt ends with a final ViewChanged within the timeout.");
    VERIFY_IS_TRUE(changed, L"An intermediate ViewChanged reports an offset short of the notch's end, while the wheel animation runs.");
    VERIFY_IS_TRUE(finished, L"A final ViewChanged ends the wheel scroll after the content is restored.");
    VERIFY_ARE_EQUAL(1, afterChange.contentChanges);
    VERIFY_ARE_EQUAL(S_OK, afterChange.contentChangeHr);
    VERIFY_IS_TRUE(hasSameContent);
    VERIFY_ARE_EQUAL(extentHeight, extent);
    // Removing the manipulated content cancels the in-flight scroll (CInputServices::NotifyManipulatableElementChanged
    // reuses the viewport of content that momentarily left the tree only after its manipulation was canceled, and
    // disables it). The restored content keeps the offset reached at the change: one final ViewChanged reports it, the
    // view stays there, and it is short of where the uninterrupted notch ended.
    VERIFY_ARE_EQUAL(1, afterChange.finalViewChanges);
    VERIFY_IS_GREATER_THAN(afterChange.offsetAtContentChange, 0.0);
    VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs(offsetAfterRestore - afterChange.offsetAtContentChange), 0.01);
    VERIFY_ARE_EQUAL(afterChange.lastFinalOffset, offsetAfterRestore);
    VERIFY_IS_LESS_THAN(offsetAfterRestore, notchOffset - 0.01);

    LOG_OUTPUT(L"The restored content scrolls like before: programmatically, then with one notch from the top.");
    RunOnUIThread([&]() { viewer->ChangeView(nullptr, 450.0, nullptr, true /*disableAnimation*/); });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(450.0, ReadVerticalOffset(viewer));
    ResetToTop(viewer);

    finalViewChangedEvent->Reset();
    TestServices::InputHelper->ScrollMouseWheel(viewer, -1);
    finalViewChangedEvent->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();
    const double secondNotchOffset = ReadVerticalOffset(viewer);
    LOG_OUTPUT(L"One notch now scrolls to %.2f.", secondNotchOffset);
    VERIFY_IS_TRUE(std::fabs(secondNotchOffset - notchOffset) <= 0.01);

    RunOnUIThread([&]() { viewChangedRegistration.Detach(); });
}

}
