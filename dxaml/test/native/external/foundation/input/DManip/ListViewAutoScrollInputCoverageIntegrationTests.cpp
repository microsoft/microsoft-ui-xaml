// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ListViewAutoScrollInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <collection.h>

#include "../InputCoverageTestHelpers.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DManip {

    namespace
    {
        const double c_tolerance = 0.5;
        const double c_headerSize = 30.0;
        const double c_listViewTop = 25.0;
        const double c_listViewWidth = 300.0;
        const double c_listViewHeight = 350.0;
        const int c_groupCount = 8;
        const int c_itemsPerGroup = 6;

        // Points inside the bottom and top edge-scrolling areas of the ListView, in root coordinates.
        const float c_bottomEdgeY = static_cast<float>(c_listViewTop + c_listViewHeight - 5.0);
        const float c_topEdgeY = static_cast<float>(c_listViewTop + 20.0);

        const std::chrono::milliseconds c_autoScrollTimeout(10000);
        const std::chrono::milliseconds c_settleTimeout(15000);
        const std::chrono::milliseconds c_settleNudgeInterval(250);

        // With animations enabled, an edge auto-scroll can come to rest a few pixels short of the end of the content
        // (observed up to 6 px), where it would otherwise stop exactly at the end.
        const double c_animatedAutoScrollEndTolerance = 10.0;

        const wchar_t* c_listViewMarkup =
            L"<ListView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
            L"  <ListView.GroupStyle>"
            L"    <GroupStyle>"
            L"      <GroupStyle.HeaderTemplate>"
            L"        <DataTemplate><TextBlock Text='Group header'/></DataTemplate>"
            L"      </GroupStyle.HeaderTemplate>"
            L"    </GroupStyle>"
            L"  </ListView.GroupStyle>"
            L"</ListView>";

        // Header helpers stay local: they read the headers of this scene (also from the ViewChanged handler).
        struct HeaderPositions
        {
            wf::Point top{};
            wf::Point left{};
            wf::Point topLeft{};
        };

        // An offset-only ChangeView issued during an edge auto-scroll, and when the view reached its target.
        struct ChangeViewStep
        {
            double threshold = 0.0;
            double delta = 0.0;
            bool disableAnimation = true;
            bool isIssued = false;
            double origin = -1.0;
            double target = -1.0;
            bool isAccepted = false;
            bool threw = false;
            double issuedTime = 0.0;
            // Auto-scroll rate (px/ms) measured over the view changes just before the request, and the time span and
            // number of view changes it was measured over.
            double autoScrollRate = 0.0;
            double rateMeasurementSpan = 0.0;
            int rateSampleCount = 0;
            bool isTargetReached = false;
            double offsetWhenTargetReached = -1.0;
            double scrollableHeightWhenTargetReached = -1.0;
            double millisecondsToReachTarget = 0.0;
            // Logged only.
            int viewChangesSinceIssued = 0;
            double firstIncrementAfterIssued = 0.0;
            double millisecondsToFirstViewChange = 0.0;
        };

        // Time in milliseconds on a monotonic clock.
        double GetMilliseconds()
        {
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }

        // Span of the recent view changes the auto-scroll rate is measured over before a ChangeView is issued.
        const double c_rateMeasurementSpan = 250.0;

        struct OffsetSample
        {
            double time = 0.0;
            double offset = 0.0;
        };

        // View changes observed during an edge auto-scroll, shared with the ViewChanged handler by value.
        // Only accessed on the UI thread.
        struct AutoScrollObservation
        {
            // Headers sampled by the handler; cleared when the handler is detached.
            xaml_controls::Border^ topHeader = nullptr;
            xaml_controls::Border^ leftHeader = nullptr;
            xaml_controls::Border^ topLeftHeader = nullptr;
            HeaderPositions initialHeaders;

            int intermediateCount = 0;
            int finalCount = 0;
            int decreaseCount = 0;
            double lastOffset = 0.0;
            double maxOffset = 0.0;
            bool handlerFailed = false;

            // Largest deviation, over intermediate view changes, of the header coordinates that must not move:
            // top header (both axes, the horizontal offset stays 0), top-left header (both axes), left header X.
            double maxPinnedHeaderDeviation = 0.0;
            // Largest deviation, over intermediate view changes, of the left header Y from its initial Y minus the offset
            // reported by the same view change. Only logged: the two can be sampled one frame apart.
            double maxLeftHeaderDeviation = 0.0;

            // Set once the vertical offset reaches highThreshold.
            double highThreshold = (std::numeric_limits<double>::max)();
            bool highThresholdReached = false;
            std::shared_ptr<Event> highThresholdEvent = std::make_shared<Event>();

            // When lowThreshold >= 0: set once, after highThreshold was reached, the offset drops to lowThreshold or below.
            double lowThreshold = -1.0;
            bool lowThresholdReached = false;
            std::shared_ptr<Event> lowThresholdEvent = std::make_shared<Event>();

            // Set on a final view change after the last threshold of interest was reached and the view is at the end
            // of the content (within endTolerance), or, when lowThreshold is used, back at the start of the content.
            std::shared_ptr<Event> settledEvent = std::make_shared<Event>();
            double endTolerance = c_tolerance;

            // Offset-only ChangeView calls issued from the handler during the auto-scroll: each one targets the current
            // offset plus its delta, once the offset reaches its threshold.
            std::vector<ChangeViewStep> changeViewSteps;
            // Recent view changes, used to measure the auto-scroll rate. Cleared when a ChangeView is issued, so that a
            // rate never includes the offset change caused by an earlier request.
            std::vector<OffsetSample> recentSamples;
        };

        struct Scene
        {
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::ListView^ listView = nullptr;
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
            xaml_controls::ItemsPresenter^ itemsPresenter = nullptr;
            xaml_controls::Border^ topHeader = nullptr;
            xaml_controls::Border^ leftHeader = nullptr;
            xaml_controls::Border^ topLeftHeader = nullptr;
            std::shared_ptr<AutoScrollObservation> observation = std::make_shared<AutoScrollObservation>();
            wf::EventRegistrationToken viewChangedToken{};
            bool isViewChangedAttached = false;
        };

        // Mouse state shared with the release guard. Unlike the shared ReleaseMouseOnExit, it follows the pointer as the
        // drag moves it, so the button is released where the pointer is.
        struct MouseState
        {
            wf::Point position{};
            bool isLeftButtonDown = false;
        };

        xaml_controls::Border^ CreateBorder(double width, double height, ::Windows::UI::Color color)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = width;
            border->Height = height;
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->VerticalAlignment = xaml::VerticalAlignment::Top;
            border->Background = ref new xaml_media::SolidColorBrush(color);
            return border;
        }

        // UI thread only.
        HeaderPositions ReadHeaderPositions(xaml_controls::Border^ topHeader, xaml_controls::Border^ leftHeader, xaml_controls::Border^ topLeftHeader, xaml_controls::ScrollViewer^ scrollViewer)
        {
            HeaderPositions positions;
            positions.top = GetPositionInScrollViewer(topHeader, scrollViewer);
            positions.left = GetPositionInScrollViewer(leftHeader, scrollViewer);
            positions.topLeft = GetPositionInScrollViewer(topLeftHeader, scrollViewer);
            return positions;
        }

        HeaderPositions GetHeaderPositions(const std::shared_ptr<Scene>& scene)
        {
            HeaderPositions positions;
            RunOnUIThread([&]()
            {
                positions = ReadHeaderPositions(scene->topHeader, scene->leftHeader, scene->topLeftHeader, scene->scrollViewer);
            });
            LOG_OUTPUT(L"Headers: top (%f, %f) left (%f, %f) top-left (%f, %f)",
                positions.top.X, positions.top.Y, positions.left.X, positions.left.Y, positions.topLeft.X, positions.topLeft.Y);
            return positions;
        }

        // A 400x400 window with a 300x350 grouped ListView (8 groups of 6 items, sticky group headers) that can drag its
        // items and accepts drops. Its ScrollViewer gets 30 px top, left and top-left headers.
        std::shared_ptr<Scene> CreateScene()
        {
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);

            auto scene = std::make_shared<Scene>();
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ListView, Loaded);

            RunOnUIThread([&]()
            {
                scene->root = ref new xaml_controls::Grid();
                scene->root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);

                auto listView = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_listViewMarkup)));
                scene->listView = listView;
                listView->Width = c_listViewWidth;
                listView->Height = c_listViewHeight;
                listView->Margin = xaml::Thickness{ 0, c_listViewTop, 0, 0 };
                listView->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                listView->VerticalAlignment = xaml::VerticalAlignment::Top;
                listView->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::DarkBlue);
                listView->CanDragItems = true;
                listView->AllowDrop = true;

                auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int groupIndex = 0; groupIndex < c_groupCount; ++groupIndex)
                {
                    auto group = ref new Platform::Collections::Vector<Platform::Object^>();
                    for (int itemIndex = 0; itemIndex < c_itemsPerGroup; ++itemIndex)
                    {
                        wchar_t text[32];
                        StringCchPrintf(text, ARRAYSIZE(text), L"Item %d.%d", groupIndex, itemIndex);
                        group->Append(ref new Platform::String(text));
                    }
                    groups->Append(group);
                }

                auto collectionViewSource = ref new xaml_data::CollectionViewSource();
                collectionViewSource->IsSourceGrouped = true;
                collectionViewSource->Source = groups;
                listView->ItemsSource = collectionViewSource->View;

                loadedRegistration.Attach(listView, [loadedEvent]() { loadedEvent->Set(); });

                scene->root->Children->Append(listView);
                TestServices::WindowHelper->WindowContent = scene->root;
            });

            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                scene->scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(scene->listView, L"ScrollViewer"));
                if (scene->scrollViewer)
                {
                    scene->itemsPresenter = dynamic_cast<xaml_controls::ItemsPresenter^>(scene->scrollViewer->Content);
                }
            });
            VERIFY_IS_NOT_NULL(scene->scrollViewer);
            VERIFY_IS_NOT_NULL(scene->itemsPresenter);

            RunOnUIThread([&]()
            {
                // ScrollViewer headers require top-left aligned content.
                scene->itemsPresenter->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                scene->itemsPresenter->VerticalAlignment = xaml::VerticalAlignment::Top;
                scene->itemsPresenter->Width = c_listViewWidth - c_headerSize;

                scene->topHeader = CreateBorder(c_listViewWidth - c_headerSize, c_headerSize, Microsoft::UI::Colors::Green);
                scene->leftHeader = CreateBorder(c_headerSize, 600, Microsoft::UI::Colors::Yellow);
                scene->topLeftHeader = CreateBorder(c_headerSize, c_headerSize, Microsoft::UI::Colors::Purple);
                scene->scrollViewer->TopHeader = scene->topHeader;
                scene->scrollViewer->LeftHeader = scene->leftHeader;
                scene->scrollViewer->TopLeftHeader = scene->topLeftHeader;
            });
            TestServices::WindowHelper->WaitForIdle();

            return scene;
        }

        void AttachViewChanged(const std::shared_ptr<Scene>& scene, const HeaderPositions& initialHeaders)
        {
            RunOnUIThread([&]()
            {
                auto observation = scene->observation;
                observation->topHeader = scene->topHeader;
                observation->leftHeader = scene->leftHeader;
                observation->topLeftHeader = scene->topLeftHeader;
                observation->initialHeaders = initialHeaders;

                scene->viewChangedToken = scene->scrollViewer->ViewChanged += ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                    [observation](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                    {
                        try
                        {
                            auto scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(sender);
                            const double offset = scrollViewer->VerticalOffset;
                            const bool isIntermediate = args->IsIntermediate;

                            if (offset < observation->lastOffset - c_tolerance)
                            {
                                ++observation->decreaseCount;
                            }

                            if (isIntermediate)
                            {
                                ++observation->intermediateCount;

                                if (observation->topHeader && observation->leftHeader && observation->topLeftHeader)
                                {
                                    const auto initial = observation->initialHeaders;
                                    const auto current = ReadHeaderPositions(observation->topHeader, observation->leftHeader, observation->topLeftHeader, scrollViewer);
                                    const double pinnedDeviation = (std::max)({
                                        std::abs(current.top.X - initial.top.X),
                                        std::abs(current.top.Y - initial.top.Y),
                                        std::abs(current.topLeft.X - initial.topLeft.X),
                                        std::abs(current.topLeft.Y - initial.topLeft.Y),
                                        std::abs(current.left.X - initial.left.X) });
                                    const double leftDeviation = std::abs(current.left.Y - (initial.left.Y - offset));
                                    observation->maxPinnedHeaderDeviation = (std::max)(observation->maxPinnedHeaderDeviation, pinnedDeviation);
                                    observation->maxLeftHeaderDeviation = (std::max)(observation->maxLeftHeaderDeviation, leftDeviation);
                                    LOG_OUTPUT(L"Intermediate ViewChanged: VerticalOffset=%f, top header (%f, %f), left header (%f, %f), top-left header (%f, %f).",
                                        offset, current.top.X, current.top.Y, current.left.X, current.left.Y, current.topLeft.X, current.topLeft.Y);
                                }
                            }
                            else
                            {
                                ++observation->finalCount;
                                LOG_OUTPUT(L"Final ViewChanged: VerticalOffset=%f.", offset);
                            }

                            observation->lastOffset = offset;
                            observation->maxOffset = (std::max)(observation->maxOffset, offset);

                            const double now = GetMilliseconds();
                            for (auto& step : observation->changeViewSteps)
                            {
                                if (step.isIssued && !step.isTargetReached)
                                {
                                    ++step.viewChangesSinceIssued;
                                    if (step.viewChangesSinceIssued == 1)
                                    {
                                        step.firstIncrementAfterIssued = offset - step.origin;
                                        step.millisecondsToFirstViewChange = now - step.issuedTime;
                                    }
                                    if (offset >= step.target - c_tolerance)
                                    {
                                        step.isTargetReached = true;
                                        step.offsetWhenTargetReached = offset;
                                        step.scrollableHeightWhenTargetReached = scrollViewer->ScrollableHeight;
                                        step.millisecondsToReachTarget = now - step.issuedTime;
                                        LOG_OUTPUT(L"ChangeView target %f reached at VerticalOffset %f (ScrollableHeight %f) after %d view change(s), %f ms.",
                                            step.target, offset, step.scrollableHeightWhenTargetReached, step.viewChangesSinceIssued, step.millisecondsToReachTarget);
                                    }
                                }
                            }

                            auto& samples = observation->recentSamples;
                            samples.push_back(OffsetSample{ now, offset });
                            while (samples.size() > 2 && samples[1].time <= now - c_rateMeasurementSpan)
                            {
                                samples.erase(samples.begin());
                            }

                            for (auto& step : observation->changeViewSteps)
                            {
                                if (!step.isIssued && isIntermediate && offset >= step.threshold)
                                {
                                    step.isIssued = true;
                                    step.origin = offset;
                                    step.target = offset + step.delta;
                                    if (samples.size() >= 2)
                                    {
                                        step.rateSampleCount = static_cast<int>(samples.size());
                                        step.rateMeasurementSpan = samples.back().time - samples.front().time;
                                        if (step.rateMeasurementSpan > 0.0)
                                        {
                                            step.autoScrollRate = (samples.back().offset - samples.front().offset) / step.rateMeasurementSpan;
                                        }
                                    }
                                    samples.clear();
                                    LOG_OUTPUT(L"ChangeView %s from %f to %f during the auto-scroll, which ran at %f px/ms over the last %d view change(s) (%f ms).",
                                        step.disableAnimation ? L"without animation" : L"with animation", offset, step.target,
                                        step.autoScrollRate, step.rateSampleCount, step.rateMeasurementSpan);
                                    step.issuedTime = GetMilliseconds();
                                    try
                                    {
                                        step.isAccepted = scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(step.target), nullptr, step.disableAnimation);
                                    }
                                    catch (...)
                                    {
                                        step.threw = true;
                                    }
                                    LOG_OUTPUT(L"ChangeView returned %d, VerticalOffset now %f.", step.isAccepted, scrollViewer->VerticalOffset);
                                    break;
                                }
                            }

                            if (!observation->highThresholdReached && offset >= observation->highThreshold)
                            {
                                observation->highThresholdReached = true;
                                LOG_OUTPUT(L"VerticalOffset reached %f.", observation->highThreshold);
                                observation->highThresholdEvent->Set();
                            }

                            if (observation->highThresholdReached && observation->lowThreshold >= 0.0 && !observation->lowThresholdReached && offset <= observation->lowThreshold)
                            {
                                observation->lowThresholdReached = true;
                                LOG_OUTPUT(L"VerticalOffset dropped to %f.", observation->lowThreshold);
                                observation->lowThresholdEvent->Set();
                            }

                            if (!isIntermediate && observation->highThresholdReached)
                            {
                                const bool isSettled = (observation->lowThreshold >= 0.0)
                                    ? observation->lowThresholdReached && offset <= c_tolerance
                                    : offset >= scrollViewer->ScrollableHeight - observation->endTolerance;
                                if (isSettled)
                                {
                                    observation->settledEvent->Set();
                                }
                            }
                        }
                        catch (...)
                        {
                            observation->handlerFailed = true;
                        }
                    });
                scene->isViewChangedAttached = true;
            });
        }

        void DetachViewChanged(const std::shared_ptr<Scene>& scene)
        {
            try
            {
                RunOnUIThread([scene]()
                {
                    if (scene->isViewChangedAttached)
                    {
                        scene->scrollViewer->ViewChanged -= scene->viewChangedToken;
                        scene->isViewChangedAttached = false;
                    }
                    scene->observation->topHeader = nullptr;
                    scene->observation->leftHeader = nullptr;
                    scene->observation->topLeftHeader = nullptr;
                });
            }
            catch (...)
            {
            }
        }

        // Copies the observation on the UI thread, where the handler updates it.
        AutoScrollObservation ReadObservation(const std::shared_ptr<Scene>& scene)
        {
            AutoScrollObservation copy;
            RunOnUIThread([&]()
            {
                copy = *scene->observation;
            });
            LOG_OUTPUT(L"Observed %d intermediate and %d final view change(s), %d decrease(s), max VerticalOffset %f, pinned header deviation %f, left header deviation %f.",
                copy.intermediateCount, copy.finalCount, copy.decreaseCount, copy.maxOffset, copy.maxPinnedHeaderDeviation, copy.maxLeftHeaderDeviation);
            return copy;
        }

        // Unlike the shared GetView, also reads the ScrollableHeight, which the auto-scroll tests compare the offset to.
        void GetView(const std::shared_ptr<Scene>& scene, double& horizontalOffset, double& verticalOffset, double& scrollableHeight, float& zoomFactor)
        {
            RunOnUIThread([&]()
            {
                horizontalOffset = scene->scrollViewer->HorizontalOffset;
                verticalOffset = scene->scrollViewer->VerticalOffset;
                scrollableHeight = scene->scrollViewer->ScrollableHeight;
                zoomFactor = scene->scrollViewer->ZoomFactor;
            });
            LOG_OUTPUT(L"View: HorizontalOffset=%f VerticalOffset=%f ScrollableHeight=%f ZoomFactor=%f", horizontalOffset, verticalOffset, scrollableHeight, zoomFactor);
        }

        // Presses the left mouse button on the first ListView item, tears it out to the right to start a drag and holds
        // it over the bottom edge of the ListView. The button stays pressed.
        void DragFirstItemToBottomEdge(const std::shared_ptr<Scene>& scene, const std::shared_ptr<MouseState>& mouse)
        {
            wf::Point start{};
            bool isItemFound = false;
            RunOnUIThread([&]()
            {
                auto item = dynamic_cast<xaml::FrameworkElement^>(scene->listView->ContainerFromIndex(0));
                if (item)
                {
                    isItemFound = true;
                    start = item->TransformToVisual(scene->root)->TransformPoint(wf::Point{ 30.0f, static_cast<float>(item->ActualHeight / 2.0) });
                }
            });
            VERIFY_IS_TRUE(isItemFound);
            LOG_OUTPUT(L"First item point: (%f, %f).", start.X, start.Y);

            TestServices::InputHelper->MoveMouse(start);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(2);

            LOG_OUTPUT(L"Left mouse button down over the first item.");
            mouse->position = start;
            mouse->isLeftButtonDown = true;
            TestServices::InputHelper->MouseButtonDown(start, MouseButton::Left);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->SynchronouslyTickUIThread(2);

            LOG_OUTPUT(L"Tear out the first item by pulling it toward the right.");
            wf::Point current = start;
            for (int step = 0; step < 3; ++step)
            {
                const wf::Point next{ current.X + 60.0f, current.Y };
                TestServices::InputHelper->MouseDrag(current, next, MouseButton::Left);
                mouse->position = next;
                TestServices::WindowHelper->WaitForIdle();
                current = next;
            }
            TestServices::WindowHelper->SynchronouslyTickUIThread(2);

            LOG_OUTPUT(L"Drag the item to the bottom edge of the ListView and hold it there.");
            const wf::Point bottom{ current.X, c_bottomEdgeY };
            TestServices::InputHelper->MouseDrag(current, bottom, MouseButton::Left);
            mouse->position = bottom;
        }

        void ReleaseMouse(const std::shared_ptr<MouseState>& mouse)
        {
            if (mouse->isLeftButtonDown)
            {
                mouse->isLeftButtonDown = false;
                TestServices::InputHelper->MouseButtonUp(mouse->position, MouseButton::Left);
            }
        }

        // Waits, for a bounded time, for the settled event: the auto-scroll toward the bottom edge coming to rest at the end
        // of the content. Drag events are raised as the mouse moves, and the auto-scroll can stop short of the end once the
        // pointer stops moving: keep moving the held pointer by one pixel inside the bottom edge area, as a user's hand
        // does, until the view comes to rest there.
        bool WaitForAutoScrollToSettleAtBottom(const std::shared_ptr<Scene>& scene, const std::shared_ptr<MouseState>& mouse)
        {
            bool isSettled = false;
            int nudgeCount = 0;
            const auto attempts = c_settleTimeout / c_settleNudgeInterval;
            for (int attempt = 0; attempt < attempts && !isSettled; ++attempt)
            {
                isSettled = scene->observation->settledEvent->WaitForNoThrow(c_settleNudgeInterval);
                if (!isSettled)
                {
                    const wf::Point next{ mouse->position.X + ((attempt % 2 == 0) ? 1.0f : -1.0f), c_bottomEdgeY };
                    LOG_OUTPUT(L"Not at rest at the end of the content yet: move the pointer to (%f, %f).", next.X, next.Y);
                    TestServices::InputHelper->MouseDrag(mouse->position, next, MouseButton::Left);
                    mouse->position = next;
                    ++nudgeCount;
                }
            }
            LOG_OUTPUT(L"Auto-scroll at rest at the end of the content=%d, after %d pointer move(s) of one pixel.", isSettled, nudgeCount);
            return isSettled;
        }

        struct StickyHeaderState
        {
            bool isItemFound = false;
            bool isHeaderFound = false;
            double viewportTop = 0.0;
            double itemTop = 0.0;
            double itemBottom = 0.0;
            double headerTop = 0.0;
            double headerBottom = 0.0;
        };

        // Finds the item container crossing the top of the scrolling viewport (right below the ScrollViewer top header)
        // and the header container of its group, in ScrollViewer coordinates.
        StickyHeaderState GetStickyHeaderState(const std::shared_ptr<Scene>& scene)
        {
            StickyHeaderState state;
            RunOnUIThread([&]()
            {
                auto scrollViewer = scene->scrollViewer;
                state.viewportTop = GetPositionInScrollViewer(scene->topHeader, scrollViewer).Y + scene->topHeader->ActualHeight;

                auto panel = scene->listView->ItemsPanelRoot;
                if (!panel)
                {
                    return;
                }

                for (unsigned int index = 0; index < panel->Children->Size; ++index)
                {
                    auto item = dynamic_cast<xaml_controls::ListViewItem^>(panel->Children->GetAt(index));
                    if (!item || item->Visibility != xaml::Visibility::Visible || item->ActualHeight <= 0.0)
                    {
                        continue;
                    }

                    const double top = GetPositionInScrollViewer(item, scrollViewer).Y;
                    const double bottom = top + item->ActualHeight;
                    if (top <= state.viewportTop + c_tolerance && bottom > state.viewportTop + c_tolerance)
                    {
                        state.isItemFound = true;
                        state.itemTop = top;
                        state.itemBottom = bottom;

                        auto header = dynamic_cast<xaml::FrameworkElement^>(scene->listView->GroupHeaderContainerFromItemContainer(item));
                        if (header)
                        {
                            state.isHeaderFound = true;
                            state.headerTop = GetPositionInScrollViewer(header, scrollViewer).Y;
                            state.headerBottom = state.headerTop + header->ActualHeight;
                        }
                        break;
                    }
                }
            });
            LOG_OUTPUT(L"Viewport top %f, top item [%f, %f] (found=%d), its group header [%f, %f] (found=%d).",
                state.viewportTop, state.itemTop, state.itemBottom, state.isItemFound, state.headerTop, state.headerBottom, state.isHeaderFound);
            return state;
        }

        // The top header scrolls only horizontally, the left header only vertically, the top-left header not at all.
        void VerifyHeadersFollowOffsets(const HeaderPositions& initial, const HeaderPositions& current, double horizontalOffset, double verticalOffset)
        {
            VERIFY_IS_LESS_THAN(std::abs(current.top.X - (initial.top.X - horizontalOffset)), c_tolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.top.Y - initial.top.Y), c_tolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.left.X - initial.left.X), c_tolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.left.Y - (initial.left.Y - verticalOffset)), c_tolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.topLeft.X - initial.topLeft.X), c_tolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.topLeft.Y - initial.topLeft.Y), c_tolerance);
        }

        // Verifies the initial view, starts observing view changes and returns the initial header positions.
        HeaderPositions PrepareInitialView(const std::shared_ptr<Scene>& scene)
        {
            double horizontalOffset = -1.0;
            double verticalOffset = -1.0;
            double scrollableHeight = 0.0;
            float zoomFactor = 0.0f;
            GetView(scene, horizontalOffset, verticalOffset, scrollableHeight, zoomFactor);
            VERIFY_ARE_EQUAL(0.0, horizontalOffset);
            VERIFY_ARE_EQUAL(0.0, verticalOffset);
            // Enough content for a long auto-scroll.
            VERIFY_IS_GREATER_THAN(scrollableHeight, 1200.0);

            const auto initialHeaders = GetHeaderPositions(scene);
            AttachViewChanged(scene, initialHeaders);
            return initialHeaders;
        }
    }

    bool ListViewAutoScrollInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ListViewAutoScrollInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ListViewAutoScrollInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ListViewAutoScrollInputCoverageIntegrationTests::EdgeAutoScrollKeepsScrollViewerHeadersAndStickyGroupHeaderInPlace()
    {
        TestCleanupWrapper cleanup;
        // The edge auto-scroll is checked to stop exactly at the end of the content, which it does with animations off
        // (see c_animatedAutoScrollEndTolerance); turn them off so the result does not depend on the system setting.
        RuntimeEnabledFeatureOverride disableGlobalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::DisableGlobalAnimations, true);

        auto scene = CreateScene();
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });
        auto mouse = std::make_shared<MouseState>();
        auto releaseMouse = wil::scope_exit([mouse]() { try { ReleaseMouse(mouse); } catch (...) {} });

        const auto initialHeaders = PrepareInitialView(scene);
        RunOnUIThread([&]() { scene->observation->highThreshold = 300.0; });

        DragFirstItemToBottomEdge(scene, mouse);

        LOG_OUTPUT(L"Waiting for the auto-scroll to pass VerticalOffset 300.");
        VERIFY_IS_TRUE(scene->observation->highThresholdEvent->WaitForNoThrow(c_autoScrollTimeout));
        LOG_OUTPUT(L"Waiting for the auto-scroll to stop at the end of the content.");
        VERIFY_IS_TRUE(WaitForAutoScrollToSettleAtBottom(scene, mouse));

        LOG_OUTPUT(L"Release the left mouse button.");
        ReleaseMouse(mouse);
        TestServices::WindowHelper->WaitForIdle();
        const double finalOffset = WaitForStableVerticalOffset(scene->scrollViewer);

        const auto observation = ReadObservation(scene);
        VERIFY_IS_FALSE(observation.handlerFailed);

        double horizontalOffset = -1.0;
        double verticalOffset = -1.0;
        double scrollableHeight = 0.0;
        float zoomFactor = 0.0f;
        GetView(scene, horizontalOffset, verticalOffset, scrollableHeight, zoomFactor);
        VERIFY_ARE_EQUAL(finalOffset, verticalOffset);

        // The auto-scroll ran through many frames, only downward, up to the end of the content.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(observation.intermediateCount, 10);
        VERIFY_ARE_EQUAL(0, observation.decreaseCount);
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - scrollableHeight), c_tolerance);
        VERIFY_ARE_EQUAL(0.0, horizontalOffset);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);

        LOG_OUTPUT(L"The header of the group at the top of the viewport stays visible there.");
        const auto sticky = GetStickyHeaderState(scene);

        LOG_OUTPUT(L"Headers after the auto-scroll.");
        VerifyHeadersFollowOffsets(initialHeaders, GetHeaderPositions(scene), horizontalOffset, verticalOffset);

        LOG_OUTPUT(L"Headers during the auto-scroll.");
        VERIFY_IS_LESS_THAN(observation.maxPinnedHeaderDeviation, c_tolerance);

        VERIFY_IS_TRUE(sticky.isItemFound);
        VERIFY_IS_TRUE(sticky.isHeaderFound);
        VERIFY_IS_LESS_THAN_OR_EQUAL(sticky.headerTop, sticky.viewportTop + c_tolerance);
        VERIFY_IS_GREATER_THAN(sticky.headerBottom, sticky.viewportTop + c_tolerance);
    }

    void ListViewAutoScrollInputCoverageIntegrationTests::EdgeAutoScrollReversesWhenDragMovesToOppositeEdge()
    {
        TestCleanupWrapper cleanup;
        // The edge auto-scroll is checked to stop exactly at the end of the content, which it does with animations off
        // (see c_animatedAutoScrollEndTolerance); turn them off so the result does not depend on the system setting.
        RuntimeEnabledFeatureOverride disableGlobalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::DisableGlobalAnimations, true);

        auto scene = CreateScene();
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });
        auto mouse = std::make_shared<MouseState>();
        auto releaseMouse = wil::scope_exit([mouse]() { try { ReleaseMouse(mouse); } catch (...) {} });

        PrepareInitialView(scene);
        RunOnUIThread([&]()
        {
            scene->observation->highThreshold = 600.0;
            scene->observation->lowThreshold = 100.0;
        });

        DragFirstItemToBottomEdge(scene, mouse);

        LOG_OUTPUT(L"Waiting for the auto-scroll to pass VerticalOffset 600.");
        VERIFY_IS_TRUE(scene->observation->highThresholdEvent->WaitForNoThrow(c_autoScrollTimeout));

        LOG_OUTPUT(L"Move the dragged item to the top edge of the ListView and hold it there.");
        const wf::Point top{ mouse->position.X, c_topEdgeY };
        TestServices::InputHelper->MouseDrag(mouse->position, top, MouseButton::Left);
        mouse->position = top;

        // Drag events are raised as the mouse moves: keep the pointer moving by one pixel inside the top edge area, as a
        // user's hand does, until the ListView scrolls back up.
        LOG_OUTPUT(L"Waiting for the auto-scroll to come back below VerticalOffset 100.");
        bool isLowThresholdReached = false;
        for (int attempt = 0; attempt < 40 && !isLowThresholdReached; ++attempt)
        {
            isLowThresholdReached = scene->observation->lowThresholdEvent->WaitForNoThrow(std::chrono::milliseconds(250));
            if (!isLowThresholdReached)
            {
                const wf::Point next{ mouse->position.X + ((attempt % 2 == 0) ? 1.0f : -1.0f), c_topEdgeY };
                TestServices::InputHelper->MouseDrag(mouse->position, next, MouseButton::Left);
                mouse->position = next;
            }
        }
        VERIFY_IS_TRUE(isLowThresholdReached);
        // The auto-scroll can stop short of the start of the content once the pointer stops moving: keep moving it inside
        // the top edge area until the view comes to rest at the start of the content.
        LOG_OUTPUT(L"Waiting for the auto-scroll to stop at the start of the content.");
        bool isSettled = false;
        for (int attempt = 0; attempt < 60 && !isSettled; ++attempt)
        {
            isSettled = scene->observation->settledEvent->WaitForNoThrow(std::chrono::milliseconds(250));
            if (!isSettled)
            {
                const wf::Point next{ mouse->position.X + ((attempt % 2 == 0) ? 1.0f : -1.0f), c_topEdgeY };
                TestServices::InputHelper->MouseDrag(mouse->position, next, MouseButton::Left);
                mouse->position = next;
            }
        }
        VERIFY_IS_TRUE(isSettled);

        LOG_OUTPUT(L"Release the left mouse button.");
        ReleaseMouse(mouse);
        TestServices::WindowHelper->WaitForIdle();
        WaitForStableVerticalOffset(scene->scrollViewer);

        const auto observation = ReadObservation(scene);
        VERIFY_IS_FALSE(observation.handlerFailed);

        double horizontalOffset = -1.0;
        double verticalOffset = -1.0;
        double scrollableHeight = 0.0;
        float zoomFactor = 0.0f;
        GetView(scene, horizontalOffset, verticalOffset, scrollableHeight, zoomFactor);

        // Scrolled down at least to 600, then back up to the start of the content.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(observation.maxOffset, 600.0);
        VERIFY_IS_LESS_THAN(verticalOffset, c_tolerance);
        VERIFY_ARE_EQUAL(0.0, horizontalOffset);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);
    }

    void ListViewAutoScrollInputCoverageIntegrationTests::ChangeViewDuringEdgeAutoScrollReachesTargetAndAutoScrollContinues()
    {
        TestCleanupWrapper cleanup;
        // Animations on, so that the ChangeView requested with animation is not turned into one without animation.
        RuntimeEnabledFeatureOverride globalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);

        // Without animation at 300, then with animation at 1000, each 400 px ahead of the current offset.
        ChangeViewStep withoutAnimation;
        withoutAnimation.threshold = 300.0;
        withoutAnimation.delta = 400.0;
        withoutAnimation.disableAnimation = true;
        ChangeViewStep withAnimation;
        withAnimation.threshold = 1000.0;
        withAnimation.delta = 400.0;
        withAnimation.disableAnimation = false;
        // Reaching a target must be distinguishable from reaching the end of the content.
        const double minimumDistanceFromTargetToEnd = 200.0;

        auto scene = CreateScene();
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });
        auto mouse = std::make_shared<MouseState>();
        auto releaseMouse = wil::scope_exit([mouse]() { try { ReleaseMouse(mouse); } catch (...) {} });

        PrepareInitialView(scene);
        double initialHorizontalOffset = -1.0;
        double initialVerticalOffset = -1.0;
        double initialScrollableHeight = 0.0;
        float initialZoomFactor = 0.0f;
        GetView(scene, initialHorizontalOffset, initialVerticalOffset, initialScrollableHeight, initialZoomFactor);
        // Premise: the content extends well beyond the largest target (issued at or just past its threshold).
        VERIFY_IS_GREATER_THAN(initialScrollableHeight, withAnimation.threshold + withAnimation.delta + minimumDistanceFromTargetToEnd);

        RunOnUIThread([&]()
        {
            scene->observation->highThreshold = withoutAnimation.threshold;
            scene->observation->endTolerance = c_animatedAutoScrollEndTolerance;
            scene->observation->changeViewSteps = { withoutAnimation, withAnimation };
        });

        DragFirstItemToBottomEdge(scene, mouse);

        LOG_OUTPUT(L"Waiting for the auto-scroll to pass VerticalOffset 300, where the first ChangeView is called.");
        VERIFY_IS_TRUE(scene->observation->highThresholdEvent->WaitForNoThrow(c_autoScrollTimeout));
        LOG_OUTPUT(L"Waiting for the auto-scroll to stop at the end of the content.");
        VERIFY_IS_TRUE(WaitForAutoScrollToSettleAtBottom(scene, mouse));

        LOG_OUTPUT(L"Release the left mouse button.");
        ReleaseMouse(mouse);
        TestServices::WindowHelper->WaitForIdle();
        WaitForStableVerticalOffset(scene->scrollViewer);

        const auto observation = ReadObservation(scene);
        VERIFY_IS_FALSE(observation.handlerFailed);
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(observation.changeViewSteps.size()));
        double largestTarget = 0.0;
        for (const auto& step : observation.changeViewSteps)
        {
            LOG_OUTPUT(L"ChangeView %s from %f to %f: issued=%d accepted=%d threw=%d, target reached=%d at VerticalOffset %f (ScrollableHeight %f) after %d view change(s), %f ms.",
                step.disableAnimation ? L"without animation" : L"with animation",
                step.origin, step.target, step.isIssued, step.isAccepted, step.threw, step.isTargetReached,
                step.offsetWhenTargetReached, step.scrollableHeightWhenTargetReached, step.viewChangesSinceIssued, step.millisecondsToReachTarget);
            LOG_OUTPUT(L"  Auto-scroll rate before the request: %f px/ms over %d view change(s) (%f ms), so %f ms to cover %f px by auto-scrolling alone. First view change after the request: +%f px after %f ms (%f px at the auto-scroll rate).",
                step.autoScrollRate, step.rateSampleCount, step.rateMeasurementSpan,
                (step.autoScrollRate > 0.0) ? step.delta / step.autoScrollRate : 0.0, step.delta,
                step.firstIncrementAfterIssued, step.millisecondsToFirstViewChange, step.autoScrollRate * step.millisecondsToFirstViewChange);
            largestTarget = (std::max)(largestTarget, step.target);
        }

        double horizontalOffset = -1.0;
        double verticalOffset = -1.0;
        double scrollableHeight = 0.0;
        float zoomFactor = 0.0f;
        GetView(scene, horizontalOffset, verticalOffset, scrollableHeight, zoomFactor);
        // Premise, on the targets actually requested: the largest one is well short of the end of the content.
        VERIFY_IS_LESS_THAN(largestTarget + minimumDistanceFromTargetToEnd, scrollableHeight);

        for (const auto& step : observation.changeViewSteps)
        {
            VERIFY_IS_TRUE(step.isIssued);
            VERIFY_IS_FALSE(step.threw);
            VERIFY_IS_TRUE(step.isAccepted);
            // The view reached the requested offset while the auto-scroll was still short of the end of the content.
            VERIFY_IS_TRUE(step.isTargetReached);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(step.offsetWhenTargetReached, step.target - c_tolerance);
            VERIFY_IS_LESS_THAN(step.offsetWhenTargetReached, step.scrollableHeightWhenTargetReached - c_tolerance);
            // The auto-scroll alone would also pass the target eventually: the request must have moved the view there in
            // well under half the time the auto-scroll, at the rate it ran just before the request, takes to cover the
            // distance.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(step.rateSampleCount, 3);
            VERIFY_IS_GREATER_THAN(step.autoScrollRate, 0.0);
            VERIFY_IS_LESS_THAN(step.millisecondsToReachTarget, 0.5 * step.delta / step.autoScrollRate);
        }
        // Neither request stopped the auto-scroll: it continued, never scrolling back up, to the end of the content.
        LOG_OUTPUT(L"The auto-scroll came to rest %f px short of the end of the content.", scrollableHeight - verticalOffset);
        VERIFY_ARE_EQUAL(0, observation.decreaseCount);
        VERIFY_IS_GREATER_THAN(verticalOffset, scrollableHeight - c_animatedAutoScrollEndTolerance);
        VERIFY_IS_LESS_THAN_OR_EQUAL(verticalOffset, scrollableHeight + c_tolerance);
        VERIFY_ARE_EQUAL(0.0, horizontalOffset);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);
    }

    } } }
} } } }
