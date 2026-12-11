// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerDManipInterruptInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <RuntimeEnabledFeatureOverride.h>

#include <cmath>
#include <functional>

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

            // When set, run once on the UI thread from the next intermediate ViewChanged.
            std::function<void(xaml_controls::ScrollViewer^)> intermediateViewAction;
            bool intermediateViewActionFailed = false;
            double offsetAtIntermediateViewAction = -1.0;
            std::shared_ptr<Event> intermediateViewActionDoneEvent = std::make_shared<Event>();

            // Offsets of every view change, as text, for logging.
            std::wstring viewLog;
        };

        struct Scene
        {
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
            xaml::FrameworkElement^ content = nullptr;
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

        // A 300x300 ScrollViewer, scrollable and zoomable, over the content returned by createContent. configure runs on the
        // UI thread before the ScrollViewer enters the tree.
        std::shared_ptr<Scene> CreateScene(
            const std::function<xaml::FrameworkElement^()>& createContent,
            const std::function<void(xaml_controls::ScrollViewer^)>& configure = nullptr)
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

                scene->content = createContent();
                sv->Content = scene->content;

                if (configure)
                {
                    configure(sv);
                }

                auto view = scene->view;
                scene->viewChangedToken = sv->ViewChanged += ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                    [view](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                    {
                        ++view->viewChangedCount;
                        view->anyViewChangedEvent->Set();
                        {
                            auto source = safe_cast<xaml_controls::ScrollViewer^>(sender);
                            view->viewLog += L" (" + std::to_wstring(source->HorizontalOffset) + L"," + std::to_wstring(source->VerticalOffset) + (args->IsIntermediate ? L")" : L")F");
                        }
                        if (args->IsIntermediate && view->intermediateViewAction)
                        {
                            auto action = view->intermediateViewAction;
                            view->intermediateViewAction = nullptr;
                            auto scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(sender);
                            view->offsetAtIntermediateViewAction = scrollViewer->VerticalOffset;
                            try
                            {
                                action(scrollViewer);
                            }
                            catch (...)
                            {
                                view->intermediateViewActionFailed = true;
                            }
                            view->intermediateViewActionDoneEvent->Set();
                        }
                        if (!args->IsIntermediate)
                        {
                            ++view->finalViewChangedCount;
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

        std::shared_ptr<Scene> CreateRectangleScene(double contentWidth, double contentHeight)
        {
            return CreateScene([contentWidth, contentHeight]()
            {
                return CreateRectangle(contentWidth, contentHeight, Microsoft::UI::Colors::Red);
            });
        }

        void DetachViewChanged(const std::shared_ptr<Scene>& scene)
        {
            try
            {
                RunOnUIThread([scene]()
                {
                    scene->view->intermediateViewAction = nullptr;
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

        // Logs and clears the view changes recorded since the previous call.
        void LogViewChanges(const std::shared_ptr<Scene>& scene)
        {
            std::wstring viewLog;
            RunOnUIThread([&]()
            {
                viewLog = scene->view->viewLog;
                scene->view->viewLog.clear();
            });
            LOG_OUTPUT(L"View changes (horizontal, vertical; F = final):%s", viewLog.c_str());
        }

        // Waits, for a bounded time, until final view changes leave the offsets at the expected values.
        void WaitForOffsets(const std::shared_ptr<Scene>& scene, double expectedHorizontal, double expectedVertical)
        {
            double horizontalOffset = -1.0;
            double verticalOffset = -1.0;
            for (int attempt = 0; attempt < 10; ++attempt)
            {
                scene->view->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(1000));
                scene->view->finalViewChangedEvent->Reset();
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    horizontalOffset = scene->scrollViewer->HorizontalOffset;
                    verticalOffset = scene->scrollViewer->VerticalOffset;
                });
                if (std::abs(horizontalOffset - expectedHorizontal) < c_offsetTolerance &&
                    std::abs(verticalOffset - expectedVertical) < c_offsetTolerance)
                {
                    return;
                }
            }
            LOG_OUTPUT(L"Offsets (%f, %f) did not settle at (%f, %f).", horizontalOffset, verticalOffset, expectedHorizontal, expectedVertical);
        }

        // Waits, for a bounded time, until the vertical offset stops changing (three identical reads 100 ms apart),
        // and returns it. Used where the final value is not known in advance.
        double WaitForStableVerticalOffset(xaml_controls::ScrollViewer^ scrollViewer)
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
                    current = scrollViewer->VerticalOffset;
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

        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return false;
            }
            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            if (FAILED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity))) ||
                FAILED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity))))
            {
                return false;
            }
            return firstIdentity.Get() == secondIdentity.Get();
        }
    }

    bool ScrollViewerDManipInterruptInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerDManipInterruptInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ScrollViewerDManipInterruptInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerDManipInterruptInputCoverageIntegrationTests::MouseWheelOverContentCollapsedDuringAnimatedBringIntoViewIsNotHandled()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride globalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);

        // Tall content and a distant target make the bring-into-view animation long compared to the time it takes
        // to inject a wheel notch.
        const double target = 3000.0;
        auto scene = CreateScene([]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->Width = 300;
            panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            panel->VerticalAlignment = xaml::VerticalAlignment::Top;
            panel->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
            for (int i = 0; i < 12; ++i)
            {
                panel->Children->Append(CreateRectangle(300, 300, (i % 2 == 0) ? Microsoft::UI::Colors::Red : Microsoft::UI::Colors::Blue));
            }
            return panel;
        });
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        struct WheelObservation
        {
            bool collapseOnWheel = false;
            int contentWheelCount = 0;
            double offsetAtContentWheel = -1.0;
            int finalViewChangesAtContentWheel = -1;
            int rootWheelCount = 0;
            bool handledAtRoot = false;
            std::shared_ptr<Event> rootWheelEvent = std::make_shared<Event>();
        };
        auto wheel = std::make_shared<WheelObservation>();

        xaml_input::PointerEventHandler^ rootHandler = nullptr;
        wf::EventRegistrationToken contentWheelToken{};
        RunOnUIThread([&]()
        {
            auto sv = scene->scrollViewer;
            auto view = scene->view;
            // Wheel events bubble from the content to the ScrollViewer, so this handler runs before the ScrollViewer
            // processes the wheel.
            contentWheelToken = scene->content->PointerWheelChanged += ref new xaml_input::PointerEventHandler(
                [wheel, view, sv](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
                {
                    ++wheel->contentWheelCount;
                    wheel->offsetAtContentWheel = sv->VerticalOffset;
                    wheel->finalViewChangesAtContentWheel = view->finalViewChangedCount;
                    if (wheel->collapseOnWheel)
                    {
                        safe_cast<xaml::UIElement^>(sender)->Visibility = xaml::Visibility::Collapsed;
                    }
                });
            rootHandler = ref new xaml_input::PointerEventHandler(
                [wheel](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
                {
                    ++wheel->rootWheelCount;
                    wheel->handledAtRoot = args->Handled;
                    wheel->rootWheelEvent->Set();
                });
            scene->root->AddHandler(xaml::UIElement::PointerWheelChangedEvent, rootHandler, true /*handledEventsToo*/);
        });
        auto detachWheelHandlers = wil::scope_exit([scene, rootHandler, contentWheelToken]()
        {
            try
            {
                RunOnUIThread([scene, rootHandler, contentWheelToken]()
                {
                    scene->root->RemoveHandler(xaml::UIElement::PointerWheelChangedEvent, rootHandler);
                    scene->content->PointerWheelChanged -= contentWheelToken;
                });
            }
            catch (...)
            {
            }
        });

        struct RunResult
        {
            int contentWheelCount = 0;
            double offsetAtContentWheel = -1.0;
            bool animationReportedFinalViewBeforeWheel = true;
            int rootWheelCount = 0;
            bool handledAtRoot = false;
            bool rootWheelReceived = false;
            double finalOffset = -1.0;
        };

        const auto runWheelDuringBringIntoView = [scene, wheel, target](bool collapseOnWheel)
        {
            double horizontalOffset = 0;
            double verticalOffset = 0;
            float zoomFactor = 0;
            GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
            if (verticalOffset != 0.0)
            {
                VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(0.0), nullptr, true));
                WaitForOffsets(scene, 0.0, 0.0);
            }
            GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
            VERIFY_ARE_EQUAL(0.0, verticalOffset);

            int finalViewChangesAtStart = 0;
            RunOnUIThread([&]()
            {
                wheel->collapseOnWheel = collapseOnWheel;
                wheel->contentWheelCount = 0;
                wheel->offsetAtContentWheel = -1.0;
                wheel->finalViewChangesAtContentWheel = -1;
                wheel->rootWheelCount = 0;
                wheel->handledAtRoot = false;
                wheel->rootWheelEvent->Reset();
                finalViewChangesAtStart = scene->view->finalViewChangedCount;
                scene->view->anyViewChangedEvent->Reset();

                auto options = ref new xaml::BringIntoViewOptions();
                options->AnimationDesired = true;
                options->TargetRect = ref new Platform::Box<wf::Rect>(wf::Rect{ 0, static_cast<float>(target), 300, 300 });
                options->VerticalAlignmentRatio = 0.0;
                options->HorizontalAlignmentRatio = 0.0;
                scene->content->StartBringIntoView(options);
            });
            scene->view->anyViewChangedEvent->WaitForDefault();
            TestServices::InputHelper->ScrollMouseWheel(scene->scrollViewer, -1);

            RunResult result;
            result.rootWheelReceived = wheel->rootWheelEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                result.contentWheelCount = wheel->contentWheelCount;
                result.offsetAtContentWheel = wheel->offsetAtContentWheel;
                result.animationReportedFinalViewBeforeWheel = wheel->finalViewChangesAtContentWheel != finalViewChangesAtStart;
                result.rootWheelCount = wheel->rootWheelCount;
                result.handledAtRoot = wheel->handledAtRoot;
            });
            result.finalOffset = WaitForStableVerticalOffset(scene->scrollViewer);
            LOG_OUTPUT(L"collapseOnWheel=%d: content saw %d wheel event(s) at offset %f (final view before wheel=%d); root saw %d wheel event(s), Handled=%d; final offset %f",
                collapseOnWheel, result.contentWheelCount, result.offsetAtContentWheel, result.animationReportedFinalViewBeforeWheel,
                result.rootWheelCount, result.handledAtRoot, result.finalOffset);
            return result;
        };

        LOG_OUTPUT(L"Reference: turn the wheel during an animated bring-into-view of visible content.");
        const auto reference = runWheelDuringBringIntoView(false /*collapseOnWheel*/);
        VERIFY_IS_TRUE(reference.rootWheelReceived);
        VERIFY_ARE_EQUAL(1, reference.contentWheelCount);
        VERIFY_ARE_EQUAL(1, reference.rootWheelCount);
        // Premise: the wheel reached the content while the bring-into-view animation was still in flight.
        VERIFY_IS_LESS_THAN(reference.offsetAtContentWheel, target - 1.0);
        VERIFY_IS_FALSE(reference.animationReportedFinalViewBeforeWheel);
        // The ScrollViewer processes the wheel: the bring-into-view completes and the view scrolls beyond its target.
        VERIFY_IS_TRUE(reference.handledAtRoot);
        VERIFY_IS_GREATER_THAN(reference.finalOffset, target + 1.0);

        LOG_OUTPUT(L"Turn the wheel during the same animated bring-into-view; the content collapses itself when it sees the wheel.");
        const auto collapsed = runWheelDuringBringIntoView(true /*collapseOnWheel*/);
        VERIFY_IS_TRUE(collapsed.rootWheelReceived);
        VERIFY_ARE_EQUAL(1, collapsed.contentWheelCount);
        VERIFY_ARE_EQUAL(1, collapsed.rootWheelCount);
        // Premise: the wheel reached the content while the bring-into-view animation was still in flight.
        VERIFY_IS_LESS_THAN(collapsed.offsetAtContentWheel, target - 1.0);
        VERIFY_IS_FALSE(collapsed.animationReportedFinalViewBeforeWheel);
        // The bring-into-view animation of collapsed content cannot be completed at its target, so the ScrollViewer
        // leaves the wheel unhandled instead of scrolling from an unknown position.
        VERIFY_IS_FALSE(collapsed.handledAtRoot);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, scene->content->Visibility);
        });
    }

    void ScrollViewerDManipInterruptInputCoverageIntegrationTests::MouseWheelScrollsDraggableScrollViewerWithoutStartingDrag()
    {
        TestCleanupWrapper cleanup;

        auto scene = CreateRectangleScene(900, 900);
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        LOG_OUTPUT(L"Reference: one mouse wheel notch over a ScrollViewer without CanDrag.");
        scene->view->finalViewChangedEvent->Reset();
        TestServices::InputHelper->ScrollMouseWheel(scene->scrollViewer, -1);
        scene->view->finalViewChangedEvent->WaitForDefault();
        const double notchDistance = WaitForStableVerticalOffset(scene->scrollViewer);
        VERIFY_IS_GREATER_THAN(notchDistance, 1.0);
        VERIFY_IS_LESS_THAN(notchDistance, 300.0);

        VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(0.0), nullptr, true));
        WaitForOffsets(scene, 0.0, 0.0);

        auto dragStartingCount = std::make_shared<int>(0);
        wf::EventRegistrationToken dragStartingToken{};
        RunOnUIThread([&]()
        {
            scene->scrollViewer->CanDrag = true;
            dragStartingToken = scene->scrollViewer->DragStarting += ref new wf::TypedEventHandler<xaml::UIElement^, xaml::DragStartingEventArgs^>(
                [dragStartingCount](xaml::UIElement^, xaml::DragStartingEventArgs^)
                {
                    ++(*dragStartingCount);
                });
        });
        auto detachDragStarting = wil::scope_exit([scene, dragStartingToken]()
        {
            try
            {
                RunOnUIThread([scene, dragStartingToken]()
                {
                    scene->scrollViewer->DragStarting -= dragStartingToken;
                });
            }
            catch (...)
            {
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"One mouse wheel notch over the same ScrollViewer with CanDrag set.");
        scene->view->finalViewChangedEvent->Reset();
        TestServices::InputHelper->ScrollMouseWheel(scene->scrollViewer, -1);
        scene->view->finalViewChangedEvent->WaitForDefault();
        const double draggableOffset = WaitForStableVerticalOffset(scene->scrollViewer);

        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        int dragStartings = -1;
        bool canDrag = false;
        RunOnUIThread([&]()
        {
            dragStartings = *dragStartingCount;
            canDrag = scene->scrollViewer->CanDrag;
        });
        LOG_OUTPUT(L"Notch distance without CanDrag=%f, with CanDrag=%f, DragStarting raised %d time(s)", notchDistance, draggableOffset, dragStartings);
        VERIFY_IS_TRUE(canDrag);
        // CanDrag does not change how far the wheel scrolls, and the wheel does not start a drag.
        VERIFY_IS_LESS_THAN(std::abs(draggableOffset - notchDistance), 1.0);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset), c_offsetTolerance);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);
        VERIFY_ARE_EQUAL(0, dragStartings);
    }

    void ScrollViewerDManipInterruptInputCoverageIntegrationTests::NonAnimatedZoomDuringMouseWheelScrollIsApplied()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride globalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);

        auto scene = CreateRectangleScene(900, 900);
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        LOG_OUTPUT(L"Turn the wheel one notch and request a non-animated zoom to 1.5 from the first intermediate view change it causes.");
        auto zoomAccepted = std::make_shared<bool>(false);
        RunOnUIThread([&]()
        {
            scene->view->intermediateViewActionDoneEvent->Reset();
            scene->view->intermediateViewAction = [zoomAccepted](xaml_controls::ScrollViewer^ scrollViewer)
            {
                *zoomAccepted = scrollViewer->ChangeView(nullptr, nullptr, ref new Platform::Box<float>(1.5f), true /*disableAnimation*/);
            };
        });
        scene->view->finalViewChangedEvent->Reset();
        TestServices::InputHelper->ScrollMouseWheel(scene->scrollViewer, -1);
        const bool actionRan = scene->view->intermediateViewActionDoneEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        scene->view->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        const double offsetAfterZoom = WaitForStableVerticalOffset(scene->scrollViewer);

        bool actionFailed = true;
        bool accepted = false;
        double offsetAtAction = -1.0;
        RunOnUIThread([&]()
        {
            scene->view->intermediateViewAction = nullptr;
            actionFailed = scene->view->intermediateViewActionFailed;
            accepted = *zoomAccepted;
            offsetAtAction = scene->view->offsetAtIntermediateViewAction;
        });
        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        LOG_OUTPUT(L"Zoom requested at vertical offset %f (accepted=%d, failed=%d); offset after the wheel and zoom=%f", offsetAtAction, accepted, actionFailed, offsetAfterZoom);
        VERIFY_IS_TRUE(actionRan);
        // Premise: the zoom was requested once the wheel scroll had started moving the view.
        VERIFY_IS_GREATER_THAN(offsetAtAction, 0.0);
        VERIFY_IS_FALSE(actionFailed);
        VERIFY_IS_TRUE(accepted);
        VERIFY_IS_LESS_THAN(std::abs(zoomFactor - 1.5f), 0.001f);

        LOG_OUTPUT(L"The wheel keeps scrolling at the new zoom factor.");
        scene->view->finalViewChangedEvent->Reset();
        TestServices::InputHelper->ScrollMouseWheel(scene->scrollViewer, -1);
        scene->view->finalViewChangedEvent->WaitForDefault();
        const double offsetAfterSecondWheel = WaitForStableVerticalOffset(scene->scrollViewer);
        GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_GREATER_THAN(offsetAfterSecondWheel, offsetAfterZoom + 1.0);
        VERIFY_IS_LESS_THAN(std::abs(zoomFactor - 1.5f), 0.001f);
    }

#ifdef DBG
    void ScrollViewerDManipInterruptInputCoverageIntegrationTests::ListViewArrowKeyDuringAnimatedScrollCompletesTheScroll()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride globalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
        // Debug builds animate ListView keyboard navigation when this feature is turned on.
        RuntimeEnabledFeatureOverride animatedListViewScrolling(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableAnimatedListViewBaseScrolling, true);

        const double target = 3000.0;
        const int itemCount = 200;

        xaml_controls::Grid^ root = nullptr;
        xaml_controls::ListView^ listView = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ListView, Loaded);
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            listView = ref new xaml_controls::ListView();
            listView->Width = 300;
            listView->Height = 400;
            listView->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            listView->VerticalAlignment = xaml::VerticalAlignment::Top;
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < itemCount; ++i)
            {
                items->Append(ref new Platform::String((L"Item " + std::to_wstring(i)).c_str()));
            }
            listView->ItemsSource = items;
            loadedRegistration.Attach(listView, [loadedEvent]() { loadedEvent->Set(); });
            root->Children->Append(listView);
            TestServices::WindowHelper->WindowContent = root;
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        RunOnUIThread([&]()
        {
            scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(listView, L"ScrollViewer"));
        });
        VERIFY_IS_NOT_NULL(scrollViewer);
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = listView->XamlRoot;
        });

        struct ScrollObservation
        {
            int finalViewChangedCount = 0;
            std::shared_ptr<Event> finalViewChangedEvent = std::make_shared<Event>();
            bool armInertialViewChanging = false;
            std::shared_ptr<Event> inertialViewChangingEvent = std::make_shared<Event>();
            int keyDownCount = 0;
            double offsetAtKeyDown = -1.0;
            int finalViewChangesAtKeyDown = -1;
            bool keyDownHandled = false;
            // Offsets of the view changes raised after the key, in order.
            std::vector<double> offsetsAfterKeyDown;
        };
        auto observation = std::make_shared<ScrollObservation>();
        wf::EventRegistrationToken viewChangedToken{};
        wf::EventRegistrationToken viewChangingToken{};
        xaml_input::KeyEventHandler^ keyDownHandler = nullptr;
        RunOnUIThread([&]()
        {
            viewChangedToken = scrollViewer->ViewChanged += ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [observation](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                {
                    if (observation->keyDownCount > 0)
                    {
                        observation->offsetsAfterKeyDown.push_back(safe_cast<xaml_controls::ScrollViewer^>(sender)->VerticalOffset);
                    }
                    if (!args->IsIntermediate)
                    {
                        ++observation->finalViewChangedCount;
                        observation->finalViewChangedEvent->Set();
                    }
                });
            viewChangingToken = scrollViewer->ViewChanging += ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangingEventArgs^>(
                [observation](Platform::Object^, xaml_controls::ScrollViewerViewChangingEventArgs^ args)
                {
                    if (observation->armInertialViewChanging && args->IsInertial)
                    {
                        observation->armInertialViewChanging = false;
                        observation->inertialViewChangingEvent->Set();
                    }
                });
            auto sv = scrollViewer;
            keyDownHandler = ref new xaml_input::KeyEventHandler(
                [observation, sv](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
                {
                    if (args->Key == ::Windows::System::VirtualKey::Down)
                    {
                        ++observation->keyDownCount;
                        observation->offsetAtKeyDown = sv->VerticalOffset;
                        observation->finalViewChangesAtKeyDown = observation->finalViewChangedCount;
                        observation->keyDownHandled = args->Handled;
                    }
                });
            root->AddHandler(xaml::UIElement::KeyDownEvent, keyDownHandler, true /*handledEventsToo*/);
        });
        auto detachHandlers = wil::scope_exit([root, scrollViewer, keyDownHandler, viewChangedToken, viewChangingToken]()
        {
            try
            {
                RunOnUIThread([root, scrollViewer, keyDownHandler, viewChangedToken, viewChangingToken]()
                {
                    root->RemoveHandler(xaml::UIElement::KeyDownEvent, keyDownHandler);
                    scrollViewer->ViewChanged -= viewChangedToken;
                    scrollViewer->ViewChanging -= viewChangingToken;
                });
            }
            catch (...)
            {
            }
        });

        const auto scrollTo = [scrollViewer, observation](double offset)
        {
            observation->finalViewChangedEvent->Reset();
            bool accepted = false;
            RunOnUIThread([&]()
            {
                accepted = scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(offset), nullptr, true /*disableAnimation*/);
            });
            VERIFY_IS_TRUE(accepted);
            observation->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
            TestServices::WindowHelper->WaitForIdle();
            double verticalOffset = -1.0;
            RunOnUIThread([&]()
            {
                verticalOffset = scrollViewer->VerticalOffset;
            });
            VERIFY_IS_LESS_THAN(std::abs(verticalOffset - offset), c_offsetTolerance);
        };

        LOG_OUTPUT(L"Focus an item that is in view, with its next item, once the view is at %f.", target);
        scrollTo(target);
        int focusedIndex = -1;
        double itemHeight = 0;
        bool focusAccepted = false;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < itemCount - 1 && focusedIndex < 0; ++i)
            {
                auto container = dynamic_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(i));
                auto next = dynamic_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(i + 1));
                if (container == nullptr || next == nullptr)
                {
                    continue;
                }
                const auto position = GetPositionInScrollViewer(container, scrollViewer);
                const auto nextPosition = GetPositionInScrollViewer(next, scrollViewer);
                if (position.Y >= 100 && nextPosition.Y + next->ActualHeight <= scrollViewer->ViewportHeight - 50)
                {
                    focusedIndex = i;
                    itemHeight = container->ActualHeight;
                    focusAccepted = container->Focus(xaml::FocusState::Keyboard);
                }
            }
        });
        LOG_OUTPUT(L"Focused item %d (height %f, Focus returned %d).", focusedIndex, itemHeight, focusAccepted);
        VERIFY_IS_GREATER_THAN(focusedIndex, 0);
        VERIFY_IS_GREATER_THAN(itemHeight, 0.0);
        VERIFY_IS_TRUE(focusAccepted);
        TestServices::WindowHelper->WaitForIdle();

        const auto isFocused = [listView](int index)
        {
            bool focused = false;
            RunOnUIThread([&]()
            {
                auto focusedElement = xaml_input::FocusManager::GetFocusedElement(listView->XamlRoot);
                auto container = listView->ContainerFromIndex(index);
                focused = container != nullptr && AreSameObject(focusedElement, container);
            });
            return focused;
        };
        VERIFY_IS_TRUE(isFocused(focusedIndex));

        LOG_OUTPUT(L"Start an animated ChangeView from the top to %f and press Down as soon as the animation reports an inertial view change.", target);
        scrollTo(0.0);
        VERIFY_IS_TRUE(isFocused(focusedIndex));

        int finalViewChangesAtStart = 0;
        bool accepted = false;
        RunOnUIThread([&]()
        {
            observation->inertialViewChangingEvent->Reset();
            observation->armInertialViewChanging = true;
            finalViewChangesAtStart = observation->finalViewChangedCount;
            accepted = scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(target), nullptr, false /*disableAnimation*/);
        });
        VERIFY_IS_TRUE(accepted);
        const bool inertialViewChangingSeen = observation->inertialViewChangingEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        double offsetBeforeKey = -1.0;
        RunOnUIThread([&]()
        {
            offsetBeforeKey = scrollViewer->VerticalOffset;
        });
        TestServices::WindowHelper->InjectWindowMessage(WM_KEYDOWN, VK_DOWN, 0x00000001, xamlRoot);
        TestServices::WindowHelper->InjectWindowMessage(WM_KEYUP, VK_DOWN, 0xC0000001, xamlRoot);
        observation->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        const double finalOffset = WaitForStableVerticalOffset(scrollViewer);

        int keyDownCount = 0;
        double offsetAtKeyDown = -1.0;
        bool finalViewBeforeKeyDown = true;
        bool keyDownHandled = false;
        std::vector<double> offsetsAfterKeyDown;
        RunOnUIThread([&]()
        {
            observation->armInertialViewChanging = false;
            keyDownCount = observation->keyDownCount;
            offsetAtKeyDown = observation->offsetAtKeyDown;
            finalViewBeforeKeyDown = observation->finalViewChangesAtKeyDown != finalViewChangesAtStart;
            keyDownHandled = observation->keyDownHandled;
            offsetsAfterKeyDown = observation->offsetsAfterKeyDown;
        });
        std::wstring text;
        for (const double offset : offsetsAfterKeyDown)
        {
            text += L" " + std::to_wstring(offset);
        }
        const bool nextItemFocused = isFocused(focusedIndex + 1);
        LOG_OUTPUT(L"Inertial view change seen=%d; offset just before the key=%f; Down key seen %d time(s) at offset %f (handled=%d, final view before the key=%d); view changes after the key:%s; final offset %f; next item focused=%d",
            inertialViewChangingSeen, offsetBeforeKey, keyDownCount, offsetAtKeyDown, keyDownHandled, finalViewBeforeKeyDown, text.c_str(), finalOffset, nextItemFocused);

        // Premise: the key reached the ListView while the animated scroll was still in flight, short of its target.
        VERIFY_IS_TRUE(inertialViewChangingSeen);
        VERIFY_IS_LESS_THAN(offsetBeforeKey, target - itemHeight);
        VERIFY_ARE_EQUAL(1, keyDownCount);
        VERIFY_IS_FALSE(finalViewBeforeKeyDown);
        VERIFY_IS_TRUE(keyDownHandled);
        // The key completes the animated scroll: by the time the ListView has handled the key, the view is at the target,
        // without passing through the remaining intermediate offsets, and stays there because the next item is already in
        // view. Focus moves to the next item.
        VERIFY_IS_LESS_THAN(std::abs(offsetAtKeyDown - target), c_offsetTolerance);
        VERIFY_IS_FALSE(offsetsAfterKeyDown.empty());
        for (const double offset : offsetsAfterKeyDown)
        {
            VERIFY_IS_LESS_THAN(std::abs(offset - target), c_offsetTolerance);
        }
        VERIFY_IS_LESS_THAN(std::abs(finalOffset - target), c_offsetTolerance);
        VERIFY_IS_TRUE(nextItemFocused);
    }
#endif

    void ScrollViewerDManipInterruptInputCoverageIntegrationTests::OverpanModesChangedDuringAnimatedChangeViewKeepHeadersPinned()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride globalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);

        xaml_shapes::Rectangle^ topHeader = nullptr;
        xaml_shapes::Rectangle^ leftHeader = nullptr;
        xaml_shapes::Rectangle^ topLeftHeader = nullptr;
        auto scene = CreateScene(
            []() { return CreateRectangle(900, 900, Microsoft::UI::Colors::Red); },
            [&](xaml_controls::ScrollViewer^ sv)
            {
                topHeader = CreateRectangle(900, 40, Microsoft::UI::Colors::Green);
                leftHeader = CreateRectangle(40, 900, Microsoft::UI::Colors::Yellow);
                topLeftHeader = CreateRectangle(40, 40, Microsoft::UI::Colors::Purple);
                sv->TopHeader = topHeader;
                sv->LeftHeader = leftHeader;
                sv->TopLeftHeader = topLeftHeader;
            });
        auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

        struct HeaderPositions
        {
            wf::Point top{};
            wf::Point left{};
            wf::Point topLeft{};
        };
        const auto getHeaderPositions = [&]()
        {
            HeaderPositions positions;
            RunOnUIThread([&]()
            {
                positions.top = GetPositionInScrollViewer(topHeader, scene->scrollViewer);
                positions.left = GetPositionInScrollViewer(leftHeader, scene->scrollViewer);
                positions.topLeft = GetPositionInScrollViewer(topLeftHeader, scene->scrollViewer);
            });
            LOG_OUTPUT(L"Headers: top (%f, %f) left (%f, %f) top-left (%f, %f)",
                positions.top.X, positions.top.Y, positions.left.X, positions.left.Y, positions.topLeft.X, positions.topLeft.Y);
            return positions;
        };
        // The top header scrolls only horizontally, the left header only vertically, the top-left header not at all.
        const auto verifyHeadersFollowOffsets = [](const HeaderPositions& initial, const HeaderPositions& current, double horizontalOffset, double verticalOffset)
        {
            VERIFY_IS_LESS_THAN(std::abs(current.top.X - (initial.top.X - horizontalOffset)), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.top.Y - initial.top.Y), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.left.X - initial.left.X), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.left.Y - (initial.left.Y - verticalOffset)), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.topLeft.X - initial.topLeft.X), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.topLeft.Y - initial.topLeft.Y), c_offsetTolerance);
        };

        const auto initial = getHeaderPositions();

        // Calls DisableOverpan or EnableOverpan on the UI thread. Overpan itself only shows for touch or precision touchpad
        // manipulations past the content boundary (ChangeView clamps to the extent), so this test does not observe it; it
        // only checks that changing the overpan modes does not disturb ChangeView targets or header positions.
        struct OverpanCallResult
        {
            bool isPrivateInterfaceAvailable = false;
            bool callFailed = false;
        };
        const auto setOverpan = [](xaml_controls::ScrollViewer^ scrollViewer, bool disableOverpan, OverpanCallResult& result)
        {
            auto scrollViewerPrivate = dynamic_cast<xaml_controls::IScrollViewerPrivate^>(scrollViewer);
            result.isPrivateInterfaceAvailable = scrollViewerPrivate != nullptr;
            if (scrollViewerPrivate != nullptr)
            {
                try
                {
                    if (disableOverpan)
                    {
                        scrollViewerPrivate->DisableOverpan();
                    }
                    else
                    {
                        scrollViewerPrivate->EnableOverpan();
                    }
                }
                catch (...)
                {
                    result.callFailed = true;
                }
            }
        };
        const auto verifyView = [&](double expectedHorizontal, double expectedVertical)
        {
            WaitForOffsets(scene, expectedHorizontal, expectedVertical);
            LogViewChanges(scene);
            double horizontalOffset = 0;
            double verticalOffset = 0;
            float zoomFactor = 0;
            GetView(scene, horizontalOffset, verticalOffset, zoomFactor);
            VERIFY_IS_LESS_THAN(std::abs(horizontalOffset - expectedHorizontal), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(verticalOffset - expectedVertical), c_offsetTolerance);
            VERIFY_ARE_EQUAL(1.0f, zoomFactor);
            verifyHeadersFollowOffsets(initial, getHeaderPositions(), horizontalOffset, verticalOffset);
        };

        LOG_OUTPUT(L"Disable overpan while the ScrollViewer is idle, then run an animated ChangeView to (200, 400).");
        OverpanCallResult idleCall;
        RunOnUIThread([&]()
        {
            setOverpan(scene->scrollViewer, true /*disableOverpan*/, idleCall);
        });
        VERIFY_IS_TRUE(idleCall.isPrivateInterfaceAvailable);
        VERIFY_IS_FALSE(idleCall.callFailed);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(ChangeView(scene, ref new Platform::Box<double>(200.0), ref new Platform::Box<double>(400.0), nullptr, false /*disableAnimation*/));
        verifyView(200.0, 400.0);

        LOG_OUTPUT(L"Animated ChangeView from (200, 400) to (50, 100); enable overpan again from its first intermediate view change.");
        auto animatedCall = std::make_shared<OverpanCallResult>();
        RunOnUIThread([&]()
        {
            scene->view->intermediateViewActionDoneEvent->Reset();
            scene->view->intermediateViewAction = [animatedCall, setOverpan](xaml_controls::ScrollViewer^ scrollViewer)
            {
                setOverpan(scrollViewer, false /*disableOverpan*/, *animatedCall);
            };
        });
        VERIFY_IS_TRUE(ChangeView(scene, ref new Platform::Box<double>(50.0), ref new Platform::Box<double>(100.0), nullptr, false /*disableAnimation*/));
        const bool actionRan = scene->view->intermediateViewActionDoneEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        verifyView(50.0, 100.0);

        bool actionFailed = true;
        double offsetAtAction = -1.0;
        OverpanCallResult animatedCallResult;
        RunOnUIThread([&]()
        {
            scene->view->intermediateViewAction = nullptr;
            actionFailed = scene->view->intermediateViewActionFailed;
            offsetAtAction = scene->view->offsetAtIntermediateViewAction;
            animatedCallResult = *animatedCall;
        });
        LOG_OUTPUT(L"EnableOverpan called at vertical offset %f (ran=%d, failed=%d, call failed=%d).", offsetAtAction, actionRan, actionFailed, animatedCallResult.callFailed);
        VERIFY_IS_TRUE(actionRan);
        VERIFY_IS_FALSE(actionFailed);
        VERIFY_IS_TRUE(animatedCallResult.isPrivateInterfaceAvailable);
        VERIFY_IS_FALSE(animatedCallResult.callFailed);
        // Premise: overpan was enabled mid-animation, once the view had left its start offset and before it reached its target.
        VERIFY_IS_LESS_THAN(offsetAtAction, 400.0 - c_offsetTolerance);
        VERIFY_IS_GREATER_THAN(offsetAtAction, 100.0 + c_offsetTolerance);

        LOG_OUTPUT(L"Animated ChangeView to (300, 500) with overpan enabled again.");
        VERIFY_IS_TRUE(ChangeView(scene, ref new Platform::Box<double>(300.0), ref new Platform::Box<double>(500.0), nullptr, false /*disableAnimation*/));
        verifyView(300.0, 500.0);
    }

    void ScrollViewerDManipInterruptInputCoverageIntegrationTests::CenteredContentResizedDuringAnimatedChangeViewStaysAligned()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride globalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);

        // Starts an animated ChangeView along one axis on a ScrollViewer whose content is centered and smaller than the
        // viewport along the other axis, resizes the content along that other axis from the first intermediate view
        // change, and returns the content position once the ChangeView completed.
        struct RunResult
        {
            bool resized = false;
            double offsetAtResize = -1.0;
            double horizontalOffset = -1.0;
            double verticalOffset = -1.0;
            double extentWidth = -1.0;
            double extentHeight = -1.0;
            wf::Point contentPosition{};
        };
        const auto run = [](bool horizontalResize, double newSize)
        {
            const bool scrollVertically = horizontalResize;
            auto scene = CreateScene(
                [horizontalResize]()
                {
                    auto rectangle = horizontalResize ?
                        CreateRectangle(200, 900, Microsoft::UI::Colors::Red) :
                        CreateRectangle(900, 200, Microsoft::UI::Colors::Red);
                    rectangle->HorizontalAlignment = xaml::HorizontalAlignment::Center;
                    rectangle->VerticalAlignment = xaml::VerticalAlignment::Center;
                    return rectangle;
                },
                [](xaml_controls::ScrollViewer^ sv)
                {
                    sv->HorizontalContentAlignment = xaml::HorizontalAlignment::Center;
                    sv->VerticalContentAlignment = xaml::VerticalAlignment::Center;
                });
            auto detach = wil::scope_exit([scene]() { DetachViewChanged(scene); });

            RunResult result;
            RunOnUIThread([&]()
            {
                const auto position = GetPositionInScrollViewer(scene->content, scene->scrollViewer);
                LOG_OUTPUT(L"Initial content position (%f, %f), extent %f x %f",
                    position.X, position.Y, scene->scrollViewer->ExtentWidth, scene->scrollViewer->ExtentHeight);
            });

            auto content = scene->content;
            RunOnUIThread([&]()
            {
                scene->view->intermediateViewActionDoneEvent->Reset();
                scene->view->intermediateViewAction = [content, horizontalResize, newSize](xaml_controls::ScrollViewer^)
                {
                    if (horizontalResize)
                    {
                        content->Width = newSize;
                    }
                    else
                    {
                        content->Height = newSize;
                    }
                };
            });
            if (scrollVertically)
            {
                VERIFY_IS_TRUE(ChangeView(scene, nullptr, ref new Platform::Box<double>(500.0), nullptr, false /*disableAnimation*/));
            }
            else
            {
                VERIFY_IS_TRUE(ChangeView(scene, ref new Platform::Box<double>(500.0), nullptr, nullptr, false /*disableAnimation*/));
            }
            result.resized = scene->view->intermediateViewActionDoneEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
            WaitForOffsets(scene, scrollVertically ? 0.0 : 500.0, scrollVertically ? 500.0 : 0.0);
            TestServices::WindowHelper->WaitForIdle();

            bool actionFailed = true;
            RunOnUIThread([&]()
            {
                scene->view->intermediateViewAction = nullptr;
                actionFailed = scene->view->intermediateViewActionFailed;
                result.offsetAtResize = scene->view->offsetAtIntermediateViewAction;
                auto sv = scene->scrollViewer;
                result.horizontalOffset = sv->HorizontalOffset;
                result.verticalOffset = sv->VerticalOffset;
                result.extentWidth = sv->ExtentWidth;
                result.extentHeight = sv->ExtentHeight;
                result.contentPosition = GetPositionInScrollViewer(content, sv);
            });
            VERIFY_IS_FALSE(actionFailed);
            LOG_OUTPUT(L"Resize %s to %f at vertical offset %f (resized=%d): offsets (%f, %f), extent %f x %f, content position (%f, %f)",
                horizontalResize ? L"width" : L"height", newSize, result.offsetAtResize, result.resized, result.horizontalOffset, result.verticalOffset,
                result.extentWidth, result.extentHeight, result.contentPosition.X, result.contentPosition.Y);
            return result;
        };

        LOG_OUTPUT(L"Content 200 wide, centered: widen it to 250 (still narrower than the viewport) during a vertical animated ChangeView.");
        {
            const auto result = run(true /*horizontalResize*/, 250.0);
            VERIFY_IS_TRUE(result.resized);
            VERIFY_IS_GREATER_THAN(result.offsetAtResize, 0.0);
            VERIFY_IS_LESS_THAN(result.offsetAtResize, 500.0 - 1.0);
            VERIFY_IS_LESS_THAN(std::abs(result.verticalOffset - 500.0), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(result.horizontalOffset), c_offsetTolerance);
            // Still centered in the 300 wide viewport.
            VERIFY_IS_LESS_THAN(std::abs(result.contentPosition.X - 25.0), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(result.contentPosition.Y - (-500.0)), c_offsetTolerance);
        }

        LOG_OUTPUT(L"Content 200 wide, centered: widen it to 600 (wider than the viewport) during a vertical animated ChangeView.");
        {
            const auto result = run(true /*horizontalResize*/, 600.0);
            VERIFY_IS_TRUE(result.resized);
            VERIFY_IS_GREATER_THAN(result.offsetAtResize, 0.0);
            VERIFY_IS_LESS_THAN(result.offsetAtResize, 500.0 - 1.0);
            VERIFY_IS_LESS_THAN(std::abs(result.verticalOffset - 500.0), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(result.extentWidth - 600.0), c_offsetTolerance);
            // Wider than the viewport: the content scrolls horizontally and starts at the viewport origin.
            VERIFY_IS_LESS_THAN(std::abs(result.contentPosition.X - (-result.horizontalOffset)), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(result.contentPosition.Y - (-500.0)), c_offsetTolerance);
        }

        LOG_OUTPUT(L"Content 200 tall, centered: make it 600 tall (taller than the viewport) during a horizontal animated ChangeView.");
        {
            const auto result = run(false /*horizontalResize*/, 600.0);
            VERIFY_IS_TRUE(result.resized);
            VERIFY_IS_LESS_THAN(std::abs(result.horizontalOffset - 500.0), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(result.extentHeight - 600.0), c_offsetTolerance);
            // Taller than the viewport: the content scrolls vertically and starts at the viewport origin.
            VERIFY_IS_LESS_THAN(std::abs(result.contentPosition.Y - (-result.verticalOffset)), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(result.contentPosition.X - (-500.0)), c_offsetTolerance);
        }
    }

    } } }
} } } }
