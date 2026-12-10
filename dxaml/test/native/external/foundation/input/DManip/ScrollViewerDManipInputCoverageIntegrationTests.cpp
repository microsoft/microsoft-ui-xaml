// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerDManipInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>

#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DManip {

    namespace
    {
        const double c_offsetTolerance = 0.5;

        // ViewChanged observations, shared with the handler by value.
        struct ViewObservation
        {
            int viewChangedCount = 0;
            int finalViewChangedCount = 0;
            std::shared_ptr<Event> finalViewChangedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> anyViewChangedEvent = std::make_shared<Event>();
            // When set, the vertical offset of every final (non-intermediate) view change is recorded.
            bool recordFinalOffsets = false;
            std::vector<double> finalOffsets;
        };

        struct Scene
        {
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
            xaml_shapes::Rectangle^ content = nullptr;
            xaml_shapes::Rectangle^ topHeader = nullptr;
            xaml_shapes::Rectangle^ leftHeader = nullptr;
            xaml_shapes::Rectangle^ topLeftHeader = nullptr;
            std::shared_ptr<ViewObservation> view = std::make_shared<ViewObservation>();
            wf::EventRegistrationToken viewChangedToken{};
        };

        xaml_shapes::Rectangle^ CreateRectangle(double width, double height, ::Windows::UI::Color color)
        {
            auto rectangle = ref new xaml_shapes::Rectangle();
            rectangle->Width = width;
            rectangle->Height = height;
            rectangle->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            rectangle->VerticalAlignment = xaml::VerticalAlignment::Top;
            rectangle->Fill = ref new xaml_media::SolidColorBrush(color);
            return rectangle;
        }

        // A 300x300 ScrollViewer over 900 px wide content (900 px tall unless specified), optionally with top, left and
        // top-left headers.
        std::shared_ptr<Scene> CreateScene(bool withHeaders, double contentHeight = 900)
        {
            auto scene = std::make_shared<Scene>();
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, Loaded);

            RunOnUIThread([&]()
            {
                scene->root = ref new xaml_controls::Grid();
                auto sv = ref new xaml_controls::ScrollViewer();
                scene->scrollViewer = sv;
                sv->Width = 300;
                sv->Height = 300;
                sv->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                sv->VerticalAlignment = xaml::VerticalAlignment::Top;
                sv->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
                sv->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
                sv->HorizontalScrollMode = xaml_controls::ScrollMode::Enabled;
                sv->VerticalScrollMode = xaml_controls::ScrollMode::Enabled;
                sv->ZoomMode = xaml_controls::ZoomMode::Enabled;
                sv->MinZoomFactor = 0.5f;
                sv->MaxZoomFactor = 4.0f;
                sv->IsHorizontalRailEnabled = false;
                sv->IsVerticalRailEnabled = false;

                scene->content = CreateRectangle(900, contentHeight, Microsoft::UI::Colors::Red);
                sv->Content = scene->content;

                if (withHeaders)
                {
                    scene->topHeader = CreateRectangle(900, 40, Microsoft::UI::Colors::Green);
                    scene->leftHeader = CreateRectangle(40, 900, Microsoft::UI::Colors::Yellow);
                    scene->topLeftHeader = CreateRectangle(40, 40, Microsoft::UI::Colors::Purple);
                    sv->TopHeader = scene->topHeader;
                    sv->LeftHeader = scene->leftHeader;
                    sv->TopLeftHeader = scene->topLeftHeader;
                }

                auto view = scene->view;
                scene->viewChangedToken = sv->ViewChanged += ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                    [view](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                    {
                        ++view->viewChangedCount;
                        view->anyViewChangedEvent->Set();
                        if (!args->IsIntermediate)
                        {
                            ++view->finalViewChangedCount;
                            if (view->recordFinalOffsets)
                            {
                                view->finalOffsets.push_back(safe_cast<xaml_controls::ScrollViewer^>(sender)->VerticalOffset);
                            }
                            view->finalViewChangedEvent->Set();
                        }
                    });

                loadedRegistration.Attach(sv, [loadedEvent]() { loadedEvent->Set(); });

                scene->root->Children->Append(sv);
                TestServices::WindowHelper->WindowContent = scene->root;
            });

            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return scene;
        }

        void DetachViewChanged(const std::shared_ptr<Scene>& scene)
        {
            try
            {
                RunOnUIThread([scene]()
                {
                    scene->scrollViewer->ViewChanged -= scene->viewChangedToken;
                });
            }
            catch (...)
            {
            }
        }

        // Starts ChangeView on the UI thread and returns whether it was accepted.
        bool ChangeView(const std::shared_ptr<Scene>& scene, Platform::IBox<double>^ horizontal, Platform::IBox<double>^ vertical, Platform::IBox<float>^ zoom, bool disableAnimation)
        {
            bool accepted = false;
            scene->view->finalViewChangedEvent->Reset();
            RunOnUIThread([&]()
            {
                accepted = scene->scrollViewer->ChangeView(horizontal, vertical, zoom, disableAnimation);
            });
            return accepted;
        }

        void WaitForFinalView(const std::shared_ptr<Scene>& scene)
        {
            scene->view->finalViewChangedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        // Waits, for a bounded time, until a final view change leaves the vertical offset at the expected value.
        void WaitForVerticalOffset(const std::shared_ptr<Scene>& scene, double expected)
        {
            double verticalOffset = -1.0;
            for (int attempt = 0; attempt < 10; ++attempt)
            {
                scene->view->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(1000));
                scene->view->finalViewChangedEvent->Reset();
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    verticalOffset = scene->scrollViewer->VerticalOffset;
                });
                if (std::abs(verticalOffset - expected) < c_offsetTolerance)
                {
                    return;
                }
            }
            LOG_OUTPUT(L"VerticalOffset %f did not settle at %f.", verticalOffset, expected);
        }

        // Waits, for a bounded time, until the vertical offset stops changing (three identical reads 100 ms apart),
        // and returns it. Used where the final value is not known in advance.
        double WaitForStableVerticalOffset(const std::shared_ptr<Scene>& scene)
        {
            double previous = -1.0;
            double current = -1.0;
            int identicalReads = 0;
            for (int attempt = 0; attempt < 50 && identicalReads < 3; ++attempt)
            {
                TestServices::WindowHelper->WaitForIdle();
                ::Sleep(100);
                RunOnUIThread([&]()
                {
                    current = scene->scrollViewer->VerticalOffset;
                });
                identicalReads = (current == previous) ? identicalReads + 1 : 0;
                previous = current;
            }
            LOG_OUTPUT(L"VerticalOffset settled at %f (%d identical reads).", current, identicalReads);
            VERIFY_ARE_EQUAL(3, identicalReads);
            return current;
        }

        // Position of an element's origin in the ScrollViewer's coordinate space.
        wf::Point GetPositionInScrollViewer(xaml::UIElement^ element, xaml_controls::ScrollViewer^ scrollViewer)
        {
            return element->TransformToVisual(scrollViewer)->TransformPoint(wf::Point{ 0, 0 });
        }

        struct HeaderPositions
        {
            wf::Point top{};
            wf::Point left{};
            wf::Point topLeft{};
        };

        HeaderPositions GetHeaderPositions(const std::shared_ptr<Scene>& scene)
        {
            HeaderPositions positions;
            RunOnUIThread([&]()
            {
                positions.top = GetPositionInScrollViewer(scene->topHeader, scene->scrollViewer);
                positions.left = GetPositionInScrollViewer(scene->leftHeader, scene->scrollViewer);
                positions.topLeft = GetPositionInScrollViewer(scene->topLeftHeader, scene->scrollViewer);
            });
            LOG_OUTPUT(L"Headers: top (%f, %f) left (%f, %f) top-left (%f, %f)",
                positions.top.X, positions.top.Y, positions.left.X, positions.left.Y, positions.topLeft.X, positions.topLeft.Y);
            return positions;
        }

        // The top header scrolls only horizontally, the left header only vertically, the top-left header not at all.
        void VerifyHeadersFollowOffsets(const HeaderPositions& initial, const HeaderPositions& current, double horizontalOffset, double verticalOffset)
        {
            VERIFY_IS_LESS_THAN(std::abs(current.top.X - (initial.top.X - horizontalOffset)), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.top.Y - initial.top.Y), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.left.X - initial.left.X), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.left.Y - (initial.left.Y - verticalOffset)), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.topLeft.X - initial.topLeft.X), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.topLeft.Y - initial.topLeft.Y), c_offsetTolerance);
        }

        void GetView(const std::shared_ptr<Scene>& scene, double& horizontalOffset, double& verticalOffset, float& zoomFactor)
        {
            RunOnUIThread([&]()
            {
                horizontalOffset = scene->scrollViewer->HorizontalOffset;
                verticalOffset = scene->scrollViewer->VerticalOffset;
                zoomFactor = scene->scrollViewer->ZoomFactor;
            });
            LOG_OUTPUT(L"View: HorizontalOffset=%f VerticalOffset=%f ZoomFactor=%f", horizontalOffset, verticalOffset, zoomFactor);
        }
    }

    bool ScrollViewerDManipInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerDManipInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ScrollViewerDManipInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerDManipInputCoverageIntegrationTests::HeadersStayPinnedDuringAnimatedChangeViewAndMouseWheel()
    {
        TestCleanupWrapper cleanup;

        auto scene = CreateScene(true /*withHeaders*/);
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        const auto initial = GetHeaderPositions(scene);

        LOG_OUTPUT(L"Animated ChangeView to (200, 150).");
        VERIFY_IS_TRUE(ChangeView(scene, ref new Platform::Box<double>(200.0), ref new Platform::Box<double>(150.0), nullptr, false));
        WaitForFinalView(scene);

        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset - 200.0), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - 150.0), c_offsetTolerance);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);
        VerifyHeadersFollowOffsets(initial, GetHeaderPositions(scene), horizontalOffset, verticalOffset);

        LOG_OUTPUT(L"Scroll down with the mouse wheel.");
        scene->view->finalViewChangedEvent->Reset();
        TestServices::InputHelper->ScrollMouseWheel(scene->scrollViewer, -3);
        WaitForFinalView(scene);
        WaitForStableVerticalOffset(scene);

        double wheelHorizontalOffset = 0;
        double wheelVerticalOffset = 0;
        GetView(scene, wheelHorizontalOffset, wheelVerticalOffset, zoomFactor);
        // The wheel scrolls vertically only, further down the content.
        VERIFY_IS_LESS_THAN(std::abs(wheelHorizontalOffset - horizontalOffset), c_offsetTolerance);
        VERIFY_IS_GREATER_THAN(wheelVerticalOffset, verticalOffset + 1.0);
        VerifyHeadersFollowOffsets(initial, GetHeaderPositions(scene), wheelHorizontalOffset, wheelVerticalOffset);
    }

    void ScrollViewerDManipInputCoverageIntegrationTests::HeaderRemovalAndContentSwapWhileViewportActive()
    {
        TestCleanupWrapper cleanup;

        auto scene = CreateScene(true /*withHeaders*/);
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        const auto initial = GetHeaderPositions(scene);

        LOG_OUTPUT(L"Remove the top header right after starting an animated ChangeView.");
        xaml_shapes::Rectangle^ removedHeader = scene->topHeader;
        scene->view->finalViewChangedEvent->Reset();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(scene->scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(400.0), nullptr, false));
            scene->scrollViewer->TopHeader = nullptr;
        });
        WaitForFinalView(scene);

        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - 400.0), c_offsetTolerance);
        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(scene->scrollViewer->TopHeader);
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(removedHeader));
            // The remaining left header still follows the vertical offset.
            const auto left = GetPositionInScrollViewer(scene->leftHeader, scene->scrollViewer);
            VERIFY_IS_LESS_THAN(std::abs(left.Y - (initial.left.Y - verticalOffset)), c_offsetTolerance);
        });

        LOG_OUTPUT(L"Replace the content with a smaller one: the offset clamps to the new extent.");
        RunOnUIThread([&]()
        {
            scene->content = CreateRectangle(900, 500, Microsoft::UI::Colors::Blue);
            scene->scrollViewer->Content = scene->content;
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto sv = scene->scrollViewer;
            LOG_OUTPUT(L"After content swap: VerticalOffset=%f ScrollableHeight=%f ExtentHeight=%f ViewportHeight=%f",
                sv->VerticalOffset, sv->ScrollableHeight, sv->ExtentHeight, sv->ViewportHeight);
            // The extent covers the new content (plus any header band) and is smaller than before, so the old offset
            // of 400 is out of range and the offset clamps to the new end.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(sv->ExtentHeight, 500.0 - c_offsetTolerance);
            VERIFY_IS_LESS_THAN(sv->ExtentHeight, 900.0);
            VERIFY_IS_LESS_THAN(std::abs(sv->ScrollableHeight - (sv->ExtentHeight - sv->ViewportHeight)), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(sv->ScrollableHeight, 400.0);
            VERIFY_IS_LESS_THAN(std::abs(sv->VerticalOffset - sv->ScrollableHeight), c_offsetTolerance);
        });

        LOG_OUTPUT(L"Add the top header back: it is pinned to the top again.");
        RunOnUIThread([&]()
        {
            scene->scrollViewer->TopHeader = removedHeader;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(xaml_media::VisualTreeHelper::GetParent(removedHeader));
            const auto top = GetPositionInScrollViewer(removedHeader, scene->scrollViewer);
            VERIFY_IS_LESS_THAN(std::abs(top.Y - initial.top.Y), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(top.X - (initial.top.X - scene->scrollViewer->HorizontalOffset)), c_offsetTolerance);
        });
    }

    void ScrollViewerDManipInputCoverageIntegrationTests::AnimatedChangeViewRedirectedBySecondChangeView()
    {
        TestCleanupWrapper cleanup;

        auto scene = CreateScene(false /*withHeaders*/);
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        LOG_OUTPUT(L"Start an animated ChangeView to 600 and redirect it with a second animated ChangeView to 100.");
        scene->view->anyViewChangedEvent->Reset();
        VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(600.0), nullptr, false));
        scene->view->anyViewChangedEvent->WaitForDefault();
        VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(100.0), nullptr, false));
        // The first animation may report a final view when it is interrupted, so wait (bounded) for the view to
        // settle at the second target.
        WaitForVerticalOffset(scene, 100.0);

        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        // The latest request wins.
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - 100.0), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset), c_offsetTolerance);

        // The redirected animation does not resume later.
        TestServices::WindowHelper->WaitForIdle();
        double laterVerticalOffset = 0;
        GetView(scene, horizontalOffset, laterVerticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(laterVerticalOffset - 100.0), c_offsetTolerance);

        LOG_OUTPUT(L"Start an animated ChangeView to 500 and cancel direct manipulations on the content.");
        scene->view->anyViewChangedEvent->Reset();
        VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(500.0), nullptr, false));
        scene->view->anyViewChangedEvent->WaitForDefault();
        bool canceled = false;
        RunOnUIThread([&]()
        {
            canceled = scene->content->CancelDirectManipulations();
        });
        scene->view->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        TestServices::WindowHelper->WaitForIdle();

        double settledOffset = 0;
        GetView(scene, horizontalOffset, settledOffset, zoomFactor);
        LOG_OUTPUT(L"CancelDirectManipulations returned %d", canceled);
        // The in-flight animation is canceled: the view stops on the path of the animation, short of its target,
        // and stays there.
        VERIFY_IS_TRUE(canceled);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(settledOffset, 100.0 - c_offsetTolerance);
        VERIFY_IS_LESS_THAN(settledOffset, 500.0 - 1.0);
        TestServices::WindowHelper->WaitForIdle();
        double finalOffset = 0;
        GetView(scene, horizontalOffset, finalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(finalOffset - settledOffset), c_offsetTolerance);
    }

    void ScrollViewerDManipInputCoverageIntegrationTests::ZoomFactorFollowsZoomLimitChangesAfterAnimatedZoom()
    {
        TestCleanupWrapper cleanup;

        auto scene = CreateScene(false /*withHeaders*/);
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        LOG_OUTPUT(L"Animated zoom to 2.");
        VERIFY_IS_TRUE(ChangeView(scene, nullptr, nullptr, ref new Platform::Box<float>(2.0f), false));
        WaitForFinalView(scene);

        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(zoomFactor - 2.0f), 0.001f);

        LOG_OUTPUT(L"Lower MaxZoomFactor to 1.5 below the current zoom.");
        scene->view->finalViewChangedEvent->Reset();
        RunOnUIThread([&]()
        {
            scene->scrollViewer->MaxZoomFactor = 1.5f;
        });
        scene->view->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        TestServices::WindowHelper->WaitForIdle();
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(zoomFactor - 1.5f), 0.001f);

        LOG_OUTPUT(L"Raise MinZoomFactor to 1.25 and request zoom 1: the zoom clamps to the minimum.");
        RunOnUIThread([&]()
        {
            scene->scrollViewer->MinZoomFactor = 1.25f;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(ChangeView(scene, nullptr, nullptr, ref new Platform::Box<float>(1.0f), true));
        scene->view->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        TestServices::WindowHelper->WaitForIdle();
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(zoomFactor - 1.25f), 0.001f);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1.25f, scene->scrollViewer->MinZoomFactor);
            VERIFY_ARE_EQUAL(1.5f, scene->scrollViewer->MaxZoomFactor);
        });
    }

    void ScrollViewerDManipInputCoverageIntegrationTests::ScrollViewerRemovedDuringAnimatedChangeView()
    {
        TestCleanupWrapper cleanup;

        auto scene = CreateScene(false /*withHeaders*/);
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        LOG_OUTPUT(L"Remove the ScrollViewer right after starting an animated ChangeView.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(scene->scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(500.0), nullptr, false));
            unsigned int index = 0;
            VERIFY_IS_TRUE(scene->root->Children->IndexOf(scene->scrollViewer, &index));
            scene->root->Children->RemoveAt(index);
        });
        TestServices::WindowHelper->WaitForIdle();

        int countAfterRemoval = 0;
        RunOnUIThread([&]()
        {
            countAfterRemoval = scene->view->viewChangedCount;
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(scene->scrollViewer));
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            // Out of the tree, the ScrollViewer raises no more view changes.
            VERIFY_ARE_EQUAL(countAfterRemoval, scene->view->viewChangedCount);
        });

        LOG_OUTPUT(L"Add it back and scroll immediately to 200.");
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, Loaded);
        loadedRegistration.Attach(scene->scrollViewer, [loadedEvent]() { loadedEvent->Set(); });
        RunOnUIThread([&]()
        {
            scene->root->Children->Append(scene->scrollViewer);
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        // The animation was abandoned before its first frame: the view did not move, and the animation neither
        // completes nor resumes once the ScrollViewer is back in the tree.
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset), c_offsetTolerance);

        VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(200.0), nullptr, true));
        WaitForFinalView(scene);
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - 200.0), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset), c_offsetTolerance);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);
    }

    void ScrollViewerDManipInputCoverageIntegrationTests::MouseWheelDuringAnimatedBringIntoViewScrollsFromItsTarget()
    {
        TestCleanupWrapper cleanup;

        // Tall content and a distant target make the bring-into-view animation long compared to the time it takes
        // to inject a wheel notch.
        const double contentHeight = 3600.0;
        const double target = 3000.0;
        auto scene = CreateScene(false /*withHeaders*/, contentHeight);
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        LOG_OUTPUT(L"Measure how far one mouse wheel notch scrolls from a resting view.");
        scene->view->finalViewChangedEvent->Reset();
        TestServices::InputHelper->ScrollMouseWheel(scene->scrollViewer, -1);
        WaitForFinalView(scene);
        // The wheel scroll is animated; read the distance only once the view has come to rest.
        WaitForStableVerticalOffset(scene);
        double horizontalOffset = 0;
        double notchDistance = 0;
        float zoomFactor = 0;
        GetView(scene, horizontalOffset, notchDistance, zoomFactor);
        VERIFY_IS_GREATER_THAN(notchDistance, 1.0);
        VERIFY_IS_LESS_THAN(notchDistance, 300.0);

        const auto startBringIntoView = [scene, target]()
        {
            RunOnUIThread([scene, target]()
            {
                auto options = ref new xaml::BringIntoViewOptions();
                options->AnimationDesired = true;
                options->TargetRect = ref new Platform::Box<wf::Rect>(wf::Rect{ 0, static_cast<float>(target), 300, 300 });
                options->VerticalAlignmentRatio = 0.0;
                options->HorizontalAlignmentRatio = 0.0;
                scene->content->StartBringIntoView(options);
            });
        };
        const auto takeFinalOffsets = [scene]()
        {
            std::vector<double> finalOffsets;
            RunOnUIThread([&]()
            {
                scene->view->recordFinalOffsets = false;
                finalOffsets = scene->view->finalOffsets;
            });
            std::wstring text;
            for (const double offset : finalOffsets)
            {
                text += L" " + std::to_wstring(offset);
            }
            LOG_OUTPUT(L"Final view offsets since the bring-into-view started:%s", text.c_str());
            return finalOffsets;
        };
        const auto startRecordingFinalOffsets = [scene]()
        {
            RunOnUIThread([scene]()
            {
                scene->view->finalOffsets.clear();
                scene->view->recordFinalOffsets = true;
            });
        };

        LOG_OUTPUT(L"Reference: an animated bring-into-view that is not interrupted comes to rest at its target and reports a final view there.");
        VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(0.0), nullptr, true));
        WaitForVerticalOffset(scene, 0.0);
        startRecordingFinalOffsets();
        const ULONGLONG referenceStart = ::GetTickCount64();
        startBringIntoView();
        WaitForVerticalOffset(scene, target);
        const ULONGLONG referenceDuration = ::GetTickCount64() - referenceStart;
        const auto referenceFinalOffsets = takeFinalOffsets();
        LOG_OUTPUT(L"The uninterrupted animation settled within %llu ms.", referenceDuration);
        VERIFY_IS_FALSE(referenceFinalOffsets.empty());
        VERIFY_IS_LESS_THAN(std::abs(referenceFinalOffsets.back() - target), 1.0);

        LOG_OUTPUT(L"Start the same animated bring-into-view and turn the wheel one notch while it runs.");
        VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(0.0), nullptr, true));
        WaitForVerticalOffset(scene, 0.0);
        int finalViewChangesBeforeStart = 0;
        RunOnUIThread([&]()
        {
            finalViewChangesBeforeStart = scene->view->finalViewChangedCount;
        });
        startRecordingFinalOffsets();
        scene->view->anyViewChangedEvent->Reset();
        startBringIntoView();
        scene->view->anyViewChangedEvent->WaitForDefault();
        double offsetBeforeWheel = 0;
        int finalViewChangesBeforeWheel = 0;
        RunOnUIThread([&]()
        {
            offsetBeforeWheel = scene->scrollViewer->VerticalOffset;
            finalViewChangesBeforeWheel = scene->view->finalViewChangedCount;
        });
        const ULONGLONG wheelStart = ::GetTickCount64();
        TestServices::InputHelper->ScrollMouseWheel(scene->scrollViewer, -1);
        const ULONGLONG wheelInjectionTime = ::GetTickCount64() - wheelStart;
        double offsetAfterInjection = 0;
        RunOnUIThread([&]()
        {
            offsetAfterInjection = scene->scrollViewer->VerticalOffset;
        });
        LOG_OUTPUT(L"Offset just before the wheel=%f (%f of the target), just after the injection returned=%f; wheel injection took %llu ms",
            offsetBeforeWheel, offsetBeforeWheel / target, offsetAfterInjection, wheelInjectionTime);

        // Scenario premise, checked before any product assertion: the injection must take only a small share of the
        // time the same animation needs to settle, otherwise the animation may have finished before the wheel arrived
        // and the checks below would wrongly report the wheel as lost. The offset read after the injection is logged
        // only: injection does not wait for the wheel to be handled, and a handled wheel legitimately jumps the view
        // to the bring-into-view target, so it cannot be asserted to be short of the target.
        VERIFY_IS_LESS_THAN(wheelInjectionTime * 4, referenceDuration,
            L"Premise: the wheel was injected well within the bring-into-view animation (race with the animation lost if this fails)");

        // The animation was still in flight when the wheel was injected: it had covered less than the distance left
        // after one notch, and had not reported a final view yet.
        VERIFY_IS_LESS_THAN(offsetBeforeWheel, target - notchDistance);
        VERIFY_ARE_EQUAL(finalViewChangesBeforeStart, finalViewChangesBeforeWheel);

        // The wheel received during the animation is not lost: the animation is completed at its target and the
        // notch is applied from there.
        WaitForVerticalOffset(scene, target + notchDistance);
        double verticalOffset = 0;
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        LOG_OUTPUT(L"Offset before the wheel=%f, final offset=%f, one notch=%f", offsetBeforeWheel, verticalOffset, notchDistance);
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - (target + notchDistance)), 1.0);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset), c_offsetTolerance);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);

        // The wheel was processed while the animation was still running: unlike the uninterrupted reference above,
        // the bring-into-view never came to rest at its own target before the view settled one notch beyond it.
        // Triage note: this relies on the product not reporting a final view when the wheel interrupts the
        // animation. If it fails with a final view at the target, first check whether the animation simply finished
        // before the wheel arrived (offset and timing logged above) or the product started reporting one.
        const auto finalOffsets = takeFinalOffsets();
        VERIFY_IS_FALSE(finalOffsets.empty());
        VERIFY_IS_LESS_THAN(std::abs(finalOffsets.back() - (target + notchDistance)), 1.0);
        for (size_t i = 0; i + 1 < finalOffsets.size(); ++i)
        {
            VERIFY_IS_GREATER_THAN_OR_EQUAL(std::abs(finalOffsets[i] - target), 1.0);
        }

        // The view stays there.
        TestServices::WindowHelper->WaitForIdle();
        double laterVerticalOffset = 0;
        GetView(scene, horizontalOffset, laterVerticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(laterVerticalOffset - verticalOffset), c_offsetTolerance);
    }
    } } }
} } } }
