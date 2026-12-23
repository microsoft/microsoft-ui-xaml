// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerViewportLifecycleInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <RuntimeEnabledFeatureOverride.h>

#include "../InputCoverageTestHelpers.h"

#include <algorithm>
#include <cmath>
#include <functional>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DManip {

    namespace
    {
        using SecondaryContentRelationship = ::Microsoft::UI::Xaml::Internal::SecondaryContentRelationship;

        const double c_offsetTolerance = 0.5;
        // An offset clamped by a content size change during a manipulation can stop a fraction of a pixel short.
        const double c_clampTolerance = 1.0;
        const double c_viewportSize = 300.0;
        const double c_contentWidth = 900.0;
        const double c_tallContentHeight = 3000.0;
        const double c_headerThickness = 40.0;
        // Clip transform relationships clamp the clip translation to [0, extent - viewport].
        const double c_clipListExtentHeight = 3000.0;
        const double c_clipListViewportHeight = 300.0;

        // A scenario step run on the UI thread from an intermediate ViewChanged handler, i.e. while an animated view
        // change is in flight.
        struct AnimationStep
        {
            std::wstring name;
            // Minimum number of intermediate view changes since the previous step (or since the steps were armed).
            int minIntermediateViewChanges;
            // Optional condition on the current vertical offset.
            std::function<bool(double verticalOffset)> isReady;
            std::function<void()> action;
            // When set, the action runs from a separate dispatcher callback queued by the ViewChanged handler, so it
            // runs outside the view change notification, still before the animation completes.
            bool runFromDispatcherQueue = false;
        };

        struct AnimationStepRunner
        {
            std::vector<AnimationStep> steps;
            size_t nextStep = 0;
            size_t completedSteps = 0;
            bool finalViewChangeSeen = false;
            int intermediateViewChangesSinceLastStep = 0;
            std::vector<double> offsetsAtSteps;
            std::vector<std::wstring> errors;
            std::shared_ptr<Event> allStepsRanEvent = std::make_shared<Event>();
        };

        struct StepResults
        {
            bool allStepsRan = false;
            std::vector<double> offsetsAtSteps;
            std::vector<std::wstring> errors;
        };

        // ViewChanged observations, shared with the handler by value.
        struct ViewObservation
        {
            int viewChangedCount = 0;
            int finalViewChangedCount = 0;
            std::shared_ptr<Event> finalViewChangedEvent = std::make_shared<Event>();
            std::shared_ptr<AnimationStepRunner> stepRunner;
        };

        struct ObservedScrollViewer
        {
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
            std::shared_ptr<ViewObservation> view = std::make_shared<ViewObservation>();
            wf::EventRegistrationToken viewChangedToken{};
        };

        struct Headers
        {
            xaml_shapes::Rectangle^ top = nullptr;
            xaml_shapes::Rectangle^ left = nullptr;
            xaml_shapes::Rectangle^ topLeft = nullptr;
        };

        // An element inside the ScrollViewer content driven by a secondary content relationship.
        struct RelationshipTarget
        {
            std::wstring name;
            bool targetsClip = false;
            xaml_controls::Border^ element = nullptr;
            // Render transform (static element relationship) or clip transform (clip transform relationship).
            xaml_media::CompositeTransform^ transform = nullptr;
            // Updated by static element relationships, which never update their main transform.
            xaml_media::CompositeTransform^ auxiliaryTransform = nullptr;
            SecondaryContentRelationship^ relationship = nullptr;
        };

        void RunStep(const std::shared_ptr<AnimationStepRunner>& runner, const AnimationStep& step)
        {
            if (runner->finalViewChangeSeen)
            {
                runner->errors.push_back(step.name + L": ran after the animation had completed");
            }

            try
            {
                step.action();
            }
            catch (Platform::Exception^ e)
            {
                runner->errors.push_back(step.name + L": " + std::wstring(e->Message->Data()));
            }
            catch (...)
            {
                runner->errors.push_back(step.name + L": unexpected exception");
            }

            if (++runner->completedSteps == runner->steps.size())
            {
                runner->allStepsRanEvent->Set();
            }
        }

        void OnViewChanged(const std::shared_ptr<ViewObservation>& view, xaml_controls::ScrollViewer^ scrollViewer, bool isIntermediate)
        {
            ++view->viewChangedCount;
            auto runner = view->stepRunner;
            if (!isIntermediate)
            {
                ++view->finalViewChangedCount;
                if (runner)
                {
                    runner->finalViewChangeSeen = true;
                }
                view->finalViewChangedEvent->Set();
                return;
            }

            if (!runner || runner->nextStep >= runner->steps.size())
            {
                return;
            }

            ++runner->intermediateViewChangesSinceLastStep;
            const double verticalOffset = scrollViewer->VerticalOffset;
            const AnimationStep step = runner->steps[runner->nextStep];
            if (runner->intermediateViewChangesSinceLastStep < step.minIntermediateViewChanges ||
                (step.isReady && !step.isReady(verticalOffset)))
            {
                return;
            }

            runner->offsetsAtSteps.push_back(verticalOffset);
            runner->intermediateViewChangesSinceLastStep = 0;
            ++runner->nextStep;
            if (step.runFromDispatcherQueue)
            {
                const bool queued = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread()->TryEnqueue(
                    ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([runner, step]()
                    {
                        RunStep(runner, step);
                    }));
                if (!queued)
                {
                    runner->errors.push_back(step.name + L": could not be queued");
                }
            }
            else
            {
                RunStep(runner, step);
            }
        }

        xaml_controls::Grid^ CreateContentGrid(double height)
        {
            auto grid = ref new xaml_controls::Grid();
            grid->Width = c_contentWidth;
            grid->Height = height;
            grid->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            grid->VerticalAlignment = xaml::VerticalAlignment::Top;
            grid->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::LightBlue);
            return grid;
        }

        // Must run on the UI thread. A 300x300 ScrollViewer, scrollable and zoomable, with hidden scroll bars.
        std::shared_ptr<ObservedScrollViewer> CreateObservedScrollViewer(xaml::UIElement^ content)
        {
            auto observed = std::make_shared<ObservedScrollViewer>();
            auto sv = ref new xaml_controls::ScrollViewer();
            sv->Width = c_viewportSize;
            sv->Height = c_viewportSize;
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
            sv->Content = content;

            auto view = observed->view;
            observed->viewChangedToken = sv->ViewChanged += ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [view](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                {
                    OnViewChanged(view, safe_cast<xaml_controls::ScrollViewer^>(sender), args->IsIntermediate);
                });
            observed->scrollViewer = sv;
            return observed;
        }

        void DetachViewChanged(const std::shared_ptr<ObservedScrollViewer>& observed)
        {
            if (!observed)
            {
                return;
            }

            try
            {
                RunOnUIThread([observed]()
                {
                    observed->view->stepRunner = nullptr;
                    observed->scrollViewer->ViewChanged -= observed->viewChangedToken;
                });
            }
            catch (...)
            {
            }
        }

        // Runs product calls on the UI thread without letting an exception escape RunOnUIThread, and reports any
        // exception as a failure on the test thread. func must not VERIFY.
        void RunOnUIThreadAndVerifyNoException(const std::function<void()>& func)
        {
            std::wstring error;
            RunOnUIThread([&]()
            {
                try
                {
                    func();
                }
                catch (Platform::Exception^ e)
                {
                    error = L"HRESULT " + std::to_wstring(e->HResult) + L": " + std::wstring(e->Message ? e->Message->Data() : L"");
                }
                catch (...)
                {
                    error = L"unexpected exception";
                }
            });
            if (!error.empty())
            {
                LOG_OUTPUT(L"Exception on the UI thread: %s", error.c_str());
            }
            VERIFY_IS_TRUE(error.empty());
        }
        // Must run on the UI thread.
        Headers CreateHeaders()
        {
            Headers headers;
            headers.top = CreateRectangle(c_contentWidth, c_headerThickness, Microsoft::UI::Colors::Green);
            headers.left = CreateRectangle(c_headerThickness, c_tallContentHeight, Microsoft::UI::Colors::Yellow);
            headers.topLeft = CreateRectangle(c_headerThickness, c_headerThickness, Microsoft::UI::Colors::Purple);
            return headers;
        }

        // Must run on the UI thread.
        void SetHeaders(xaml_controls::ScrollViewer^ scrollViewer, const Headers& headers)
        {
            scrollViewer->TopHeader = headers.top;
            scrollViewer->LeftHeader = headers.left;
            scrollViewer->TopLeftHeader = headers.topLeft;
        }

        // Must run on the UI thread.
        xaml_controls::Border^ AddBorder(xaml_controls::Grid^ content, double top, bool collapsed, ::Windows::UI::Color color)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = 100;
            border->Height = 50;
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->VerticalAlignment = xaml::VerticalAlignment::Top;
            border->Margin = xaml::Thickness{ 0, top, 0, 0 };
            border->Background = ref new xaml_media::SolidColorBrush(color);
            if (collapsed)
            {
                border->Visibility = xaml::Visibility::Collapsed;
            }
            content->Children->Append(border);
            return border;
        }

        // Must run on the UI thread. The relationship is created but not applied.
        RelationshipTarget CreateStaticElementTarget(xaml_controls::ScrollViewer^ scrollViewer, xaml_controls::Grid^ content, double top, bool collapsed, const wchar_t* name)
        {
            RelationshipTarget target;
            target.name = name;
            target.element = AddBorder(content, top, collapsed, Microsoft::UI::Colors::Orange);
            target.transform = ref new xaml_media::CompositeTransform();
            target.element->RenderTransform = target.transform;
            target.auxiliaryTransform = ref new xaml_media::CompositeTransform();
            target.relationship = SecondaryContentRelationship::CreateStaticElementRelationship(
                scrollViewer, target.element, target.transform, false /*isHorizontallyStatic*/, false /*isInverted*/);
            target.relationship->SetAuxiliaryDependencyPropertyHolder(target.auxiliaryTransform);
            return target;
        }

        // Must run on the UI thread. The relationship is created but not applied.
        RelationshipTarget CreateClipTarget(xaml_controls::ScrollViewer^ scrollViewer, xaml_controls::Grid^ content, double top, bool collapsed, const wchar_t* name)
        {
            RelationshipTarget target;
            target.name = name;
            target.targetsClip = true;
            target.element = AddBorder(content, top, collapsed, Microsoft::UI::Colors::Teal);
            target.transform = ref new xaml_media::CompositeTransform();
            auto clip = ref new xaml_media::RectangleGeometry();
            clip->Rect = wf::Rect(0, 0, 100, 50);
            clip->Transform = target.transform;
            target.element->Clip = clip;
            target.relationship = SecondaryContentRelationship::CreateClipTransformRelationship(
                scrollViewer, target.element, target.transform, c_clipListExtentHeight, c_clipListViewportHeight);
            return target;
        }

        void ApplyRelationships(const std::vector<RelationshipTarget>& targets)
        {
            RunOnUIThreadAndVerifyNoException([&]()
            {
                for (const auto& target : targets)
                {
                    target.relationship->Apply();
                }
            });
        }

        void RemoveRelationships(const std::vector<RelationshipTarget>& targets)
        {
            try
            {
                RunOnUIThread([targets]()
                {
                    for (const auto& target : targets)
                    {
                        try
                        {
                            target.relationship->Remove();
                        }
                        catch (...)
                        {
                        }
                    }
                });
            }
            catch (...)
            {
            }
        }

        // Verifies the translation each relationship produces for the current ScrollViewer offsets: a static element
        // relationship moves its element along with the vertical offset, a clip transform relationship moves the clip
        // along with the vertical offset clamped to the scrollable range it was created with. When
        // updatedByCompletedManipulation is set, the view was last changed by a manipulation (an animated ChangeView)
        // that completed while the relationships were applied, which updates their dependency properties; the
        // translation is then checked both as left by that update and as recomputed by UpdateDependencyProperties.
        void VerifyRelationshipsFollowVerticalOffset(const std::vector<RelationshipTarget>& targets, double verticalOffset, bool updatedByCompletedManipulation)
        {
            for (const auto& target : targets)
            {
                double translateYBeforeUpdate = 0;
                double translateX = 0;
                double translateY = 0;
                RunOnUIThreadAndVerifyNoException([&]()
                {
                    auto holder = target.targetsClip ? target.transform : target.auxiliaryTransform;
                    translateYBeforeUpdate = holder->TranslateY;
                    // Sentinel values make the update below observable.
                    holder->TranslateX = 55;
                    holder->TranslateY = -1;
                    target.relationship->UpdateDependencyProperties();
                    translateX = holder->TranslateX;
                    translateY = holder->TranslateY;
                });

                const double expected = target.targetsClip
                    ? (std::min)(verticalOffset, c_clipListExtentHeight - c_clipListViewportHeight)
                    : verticalOffset;
                LOG_OUTPUT(L"%s: TranslateY before the update=%f, after the update (%f, %f), expected Y=%f",
                    target.name.c_str(), translateYBeforeUpdate, translateX, translateY, expected);
                if (updatedByCompletedManipulation)
                {
                    VERIFY_IS_LESS_THAN(std::abs(translateYBeforeUpdate - expected), c_offsetTolerance);
                }
                VERIFY_IS_LESS_THAN(std::abs(translateY - expected), c_offsetTolerance);
                VERIFY_ARE_EQUAL(0.0, translateX);
            }
        }

        // Adds the ScrollViewer built by createScrollViewer (on the UI thread) to root, makes root the window content
        // and waits for it to load.
        std::shared_ptr<ObservedScrollViewer> LoadInWindow(xaml_controls::Panel^ root, std::function<std::shared_ptr<ObservedScrollViewer>()> createScrollViewer)
        {
            std::shared_ptr<ObservedScrollViewer> observed;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, Loaded);
            RunOnUIThreadAndVerifyNoException([&]()
            {
                observed = createScrollViewer();
                loadedRegistration.Attach(observed->scrollViewer, [loadedEvent]() { loadedEvent->Set(); });
                root->Children->Append(observed->scrollViewer);
                if (TestServices::WindowHelper->WindowContent != root)
                {
                    TestServices::WindowHelper->WindowContent = root;
                }
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return observed;
        }

        bool ChangeView(const std::shared_ptr<ObservedScrollViewer>& observed, Platform::IBox<double>^ horizontal, Platform::IBox<double>^ vertical, bool disableAnimation)
        {
            bool accepted = false;
            observed->view->finalViewChangedEvent->Reset();
            RunOnUIThread([&]()
            {
                accepted = observed->scrollViewer->ChangeView(horizontal, vertical, nullptr, disableAnimation);
            });
            return accepted;
        }

        // Waits, for a bounded time, until a final view change leaves the vertical offset at the expected value, and
        // returns the last offset read.
        double WaitForVerticalOffset(const std::shared_ptr<ObservedScrollViewer>& observed, double expected)
        {
            double verticalOffset = -1.0;
            for (int attempt = 0; attempt < 10; ++attempt)
            {
                observed->view->finalViewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(1000));
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    verticalOffset = observed->scrollViewer->VerticalOffset;
                });
                if (std::abs(verticalOffset - expected) < c_offsetTolerance)
                {
                    break;
                }
            }
            LOG_OUTPUT(L"VerticalOffset=%f (expected %f).", verticalOffset, expected);
            return verticalOffset;
        }

        // Starts an animated vertical ChangeView and runs the steps, in order, from its intermediate view changes.
        // Every step must run before the animation completes: a lost race is reported as a failure.
        StepResults RunStepsDuringAnimatedChangeView(const std::shared_ptr<ObservedScrollViewer>& observed, double target, std::vector<AnimationStep> steps)
        {
            auto runner = std::make_shared<AnimationStepRunner>();
            runner->steps = std::move(steps);
            bool accepted = false;
            observed->view->finalViewChangedEvent->Reset();
            RunOnUIThread([&]()
            {
                observed->view->stepRunner = runner;
                accepted = observed->scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(target), nullptr, false /*disableAnimation*/);
            });
            VERIFY_IS_TRUE(accepted);

            StepResults results;
            results.allStepsRan = runner->allStepsRanEvent->WaitForNoThrow(std::chrono::milliseconds(10000));
            RunOnUIThread([&]()
            {
                observed->view->stepRunner = nullptr;
                results.offsetsAtSteps = runner->offsetsAtSteps;
                results.errors = runner->errors;
            });

            for (size_t i = 0; i < results.offsetsAtSteps.size(); ++i)
            {
                LOG_OUTPUT(L"Step %d ran from an intermediate view change at VerticalOffset=%f (animated ChangeView to %f in flight).",
                    static_cast<int>(i + 1), results.offsetsAtSteps[i], target);
            }
            for (const auto& error : results.errors)
            {
                LOG_OUTPUT(L"Step error: %s", error.c_str());
            }
            VERIFY_IS_TRUE(results.allStepsRan, L"Premise: every step ran from an intermediate view change of the animated ChangeView (race with the animation lost if this fails)");
            VERIFY_ARE_EQUAL(0, static_cast<int>(results.errors.size()));
            return results;
        }

        // Header helpers stay local: the top header may be absent in these scenes.
        struct HeaderPositions
        {
            wf::Point top{};
            wf::Point left{};
            wf::Point topLeft{};
        };

        HeaderPositions GetHeaderPositions(xaml_controls::ScrollViewer^ scrollViewer, const Headers& headers)
        {
            HeaderPositions positions;
            RunOnUIThread([&]()
            {
                if (headers.top)
                {
                    positions.top = GetPositionInScrollViewer(headers.top, scrollViewer);
                }
                positions.left = GetPositionInScrollViewer(headers.left, scrollViewer);
                positions.topLeft = GetPositionInScrollViewer(headers.topLeft, scrollViewer);
            });
            LOG_OUTPUT(L"Headers: top (%f, %f) left (%f, %f) top-left (%f, %f)",
                positions.top.X, positions.top.Y, positions.left.X, positions.left.Y, positions.topLeft.X, positions.topLeft.Y);
            return positions;
        }

        // The top header scrolls only horizontally, the left header only vertically, the top-left header not at all.
        void VerifyHeadersFollowOffsets(const HeaderPositions& initial, const HeaderPositions& current, double horizontalOffset, double verticalOffset, bool hasTopHeader)
        {
            if (hasTopHeader)
            {
                VERIFY_IS_LESS_THAN(std::abs(current.top.X - (initial.top.X - horizontalOffset)), c_offsetTolerance);
                VERIFY_IS_LESS_THAN(std::abs(current.top.Y - initial.top.Y), c_offsetTolerance);
            }
            VERIFY_IS_LESS_THAN(std::abs(current.left.X - initial.left.X), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.left.Y - (initial.left.Y - verticalOffset)), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.topLeft.X - initial.topLeft.X), c_offsetTolerance);
            VERIFY_IS_LESS_THAN(std::abs(current.topLeft.Y - initial.topLeft.Y), c_offsetTolerance);
        }

        void SetUpWindow(float width = 800.0f)
        {
            // Exact DIP positions are asserted.
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(width, 600), 1.0f);
        }

        // Removes the ScrollViewer from its parent panel and inserts it back at the same index, with no frame in
        // between, and records the vertical offset it had when it was removed.
        std::function<void()> CreateRemoveAndReAddAction(xaml_controls::Panel^ parent, xaml_controls::ScrollViewer^ scrollViewer, std::shared_ptr<double> offsetAtRemoval)
        {
            return [parent, scrollViewer, offsetAtRemoval]()
            {
                unsigned int index = 0;
                if (!parent->Children->IndexOf(scrollViewer, &index))
                {
                    throw ref new Platform::FailureException(ref new Platform::String(L"ScrollViewer not found in its parent"));
                }
                *offsetAtRemoval = scrollViewer->VerticalOffset;
                parent->Children->RemoveAt(index);
                parent->Children->InsertAt(index, scrollViewer);
            };
        }
    }

    bool ScrollViewerViewportLifecycleInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerViewportLifecycleInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ScrollViewerViewportLifecycleInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerViewportLifecycleInputCoverageIntegrationTests::SecondaryContentsFollowContentShrinkAndScrollViewerReAddDuringAnimatedChangeView()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride enableAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
        SetUpWindow();

        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Grid^ content = nullptr;
        Headers headers;
        std::vector<RelationshipTarget> targets;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
        });
        auto observed = LoadInWindow(root, [&]()
        {
            content = CreateContentGrid(c_tallContentHeight);
            auto created = CreateObservedScrollViewer(content);
            auto sv = created->scrollViewer;
            headers = CreateHeaders();
            SetHeaders(sv, headers);
            // Visible elements get a composition node with a shared manipulation transform; collapsed ones do not.
            targets.push_back(CreateStaticElementTarget(sv, content, 60, false /*collapsed*/, L"Visible static element"));
            targets.push_back(CreateClipTarget(sv, content, 120, false /*collapsed*/, L"Visible clip"));
            targets.push_back(CreateStaticElementTarget(sv, content, 180, true /*collapsed*/, L"Collapsed static element"));
            targets.push_back(CreateClipTarget(sv, content, 240, true /*collapsed*/, L"Collapsed clip"));
            return created;
        });
        // Set on the UI thread once the ScrollViewer was removed and re-added during the animation.
        auto reAdded = std::make_shared<bool>(false);
        auto detach = wil::scope_exit([observed, targets, reAdded]()
        {
            DetachViewChanged(observed);
            bool removeRelationships = false;
            try
            {
                RunOnUIThread([&]() { removeRelationships = !*reAdded; });
            }
            catch (...)
            {
            }
            // Re-entering the tree during a manipulation drops the secondary contents of the relationships from the
            // reused viewport and nothing applies them again, so they are only released, not removed.
            if (removeRelationships)
            {
                RemoveRelationships(targets);
            }
        });

        ApplyRelationships(targets);
        TestServices::WindowHelper->WaitForIdle();
        const auto initialHeaders = GetHeaderPositions(observed->scrollViewer, headers);

        const double shrunkContentHeight = 1000.0;
        LOG_OUTPUT(L"Animated ChangeView to 2500; once the view has passed 1100, shrink the content to %f so the offset must clamp.", shrunkContentHeight);
        const auto shrink = RunStepsDuringAnimatedChangeView(observed, 2500.0,
        {
            AnimationStep{ L"Shrink the content", 1, [](double offset) { return offset > 1100.0; }, [content, shrunkContentHeight]()
            {
                content->Height = shrunkContentHeight;
            } },
        });

        const double clampedOffset = WaitForStableVerticalOffset(observed->scrollViewer);
        double scrollableHeight = 0;
        double extentHeight = 0;
        RunOnUIThread([&]()
        {
            scrollableHeight = observed->scrollViewer->ScrollableHeight;
            extentHeight = observed->scrollViewer->ExtentHeight;
        });
        LOG_OUTPUT(L"Shrunk at VerticalOffset=%f. Now VerticalOffset=%f ScrollableHeight=%f ExtentHeight=%f",
            shrink.offsetsAtSteps[0], clampedOffset, scrollableHeight, extentHeight);
        // The extent covers the shrunk content plus at most the top header band, and the view clamped to its end.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(extentHeight, shrunkContentHeight - c_offsetTolerance);
        VERIFY_IS_LESS_THAN_OR_EQUAL(extentHeight, shrunkContentHeight + c_headerThickness + c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(scrollableHeight - (extentHeight - c_viewportSize)), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(scrollableHeight, shrink.offsetsAtSteps[0]);
        VERIFY_IS_LESS_THAN(std::abs(clampedOffset - scrollableHeight), c_clampTolerance);

        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(observed->scrollViewer, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);
        VerifyHeadersFollowOffsets(initialHeaders, GetHeaderPositions(observed->scrollViewer, headers), horizontalOffset, verticalOffset, true /*hasTopHeader*/);
        VerifyRelationshipsFollowVerticalOffset(targets, verticalOffset, true /*updatedByCompletedManipulation*/);

        LOG_OUTPUT(L"Animated ChangeView back to 0; while it runs, remove the ScrollViewer from the tree and add it back in the same dispatch.");
        auto offsetAtRemoval = std::make_shared<double>(-1.0);
        const auto removeAndReAdd = CreateRemoveAndReAddAction(root, observed->scrollViewer, offsetAtRemoval);
        RunStepsDuringAnimatedChangeView(observed, 0.0,
        {
            AnimationStep{ L"Remove and re-add the ScrollViewer", 1, [scrollableHeight](double offset) { return offset < scrollableHeight - 50.0; },
                [removeAndReAdd, reAdded]()
                {
                    *reAdded = true;
                    removeAndReAdd();
                },
                true /*runFromDispatcherQueue*/ },
        });

        const double settledOffset = WaitForStableVerticalOffset(observed->scrollViewer);
        TestServices::WindowHelper->WaitForIdle();
        double removalOffset = -1.0;
        double laterOffset = 0;
        bool isInTree = false;
        RunOnUIThread([&]()
        {
            removalOffset = *offsetAtRemoval;
            laterOffset = observed->scrollViewer->VerticalOffset;
            isInTree = xaml_media::VisualTreeHelper::GetParent(observed->scrollViewer) != nullptr;
        });
        LOG_OUTPUT(L"Removed and re-added at VerticalOffset=%f; settled at %f, later %f.", removalOffset, settledOffset, laterOffset);
        VERIFY_IS_TRUE(isInTree);
        // The animation was in flight, away from both ends of its path.
        VERIFY_IS_GREATER_THAN(removalOffset, 1.0);
        VERIFY_IS_LESS_THAN(removalOffset, scrollableHeight - 1.0);
        // Leaving the tree cancels the animation: it neither completes nor resumes after the ScrollViewer is back,
        // and the view stays where it was when the ScrollViewer left the tree.
        VERIFY_IS_LESS_THAN(std::abs(settledOffset - removalOffset), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(laterOffset - settledOffset), c_offsetTolerance);
        GetView(observed->scrollViewer, horizontalOffset, verticalOffset, zoomFactor);
        VerifyHeadersFollowOffsets(initialHeaders, GetHeaderPositions(observed->scrollViewer, headers), horizontalOffset, verticalOffset, true /*hasTopHeader*/);

        LOG_OUTPUT(L"The re-added ScrollViewer scrolls normally: animated ChangeView to (100, 200).");
        VERIFY_IS_TRUE(ChangeView(observed, ref new Platform::Box<double>(100.0), ref new Platform::Box<double>(200.0), false /*disableAnimation*/));
        WaitForVerticalOffset(observed, 200.0);
        GetView(observed->scrollViewer, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - 200.0), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset - 100.0), c_offsetTolerance);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);
        VerifyHeadersFollowOffsets(initialHeaders, GetHeaderPositions(observed->scrollViewer, headers), horizontalOffset, verticalOffset, true /*hasTopHeader*/);
        for (const auto& target : targets)
        {
            double translateY = 0;
            RunOnUIThread([&]()
            {
                translateY = (target.targetsClip ? target.transform : target.auxiliaryTransform)->TranslateY;
            });
            LOG_OUTPUT(L"%s: TranslateY=%f after the ChangeView that followed the re-add.", target.name.c_str(), translateY);
        }
    }

    void ScrollViewerViewportLifecycleInputCoverageIntegrationTests::PrimaryContentSwappedAndMovedToAnotherScrollViewerDuringAnimatedChangeView()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride enableAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
        // Room for three 300 wide ScrollViewers side by side.
        SetUpWindow(1000.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_shapes::Rectangle^ tallContent = nullptr;
        xaml_shapes::Rectangle^ shortContent = nullptr;
        xaml_shapes::Rectangle^ unrelatedContent = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            root->Orientation = xaml_controls::Orientation::Horizontal;
            tallContent = CreateRectangle(c_contentWidth, c_tallContentHeight, Microsoft::UI::Colors::Red);
            shortContent = CreateRectangle(c_contentWidth, 500.0, Microsoft::UI::Colors::Blue);
            unrelatedContent = CreateRectangle(c_contentWidth, c_tallContentHeight, Microsoft::UI::Colors::Green);
        });
        // Loaded in this order, the first and the unrelated ScrollViewers register their viewports first; the second
        // one starts empty and only gets a viewport when the content is moved into it, after both of them.
        auto first = LoadInWindow(root, [&]() { return CreateObservedScrollViewer(tallContent); });
        auto detachFirst = wil::scope_exit([first]() { DetachViewChanged(first); });
        auto unrelated = LoadInWindow(root, [&]() { return CreateObservedScrollViewer(unrelatedContent); });
        auto detachUnrelated = wil::scope_exit([unrelated]() { DetachViewChanged(unrelated); });
        auto second = LoadInWindow(root, [&]() { return CreateObservedScrollViewer(nullptr); });
        auto detachSecond = wil::scope_exit([second]() { DetachViewChanged(second); });

        LOG_OUTPUT(L"Animated ChangeView to 2500; while it runs, replace the content with a 500 tall one.");
        RunStepsDuringAnimatedChangeView(first, 2500.0,
        {
            AnimationStep{ L"Replace the content", 1, [](double offset) { return offset > 1.0; }, [first, shortContent]()
            {
                first->scrollViewer->Content = shortContent;
            } },
        });

        const double swappedOffset = WaitForStableVerticalOffset(first->scrollViewer);
        double extentHeight = 0;
        double scrollableHeight = 0;
        wf::Point contentPosition{};
        RunOnUIThread([&]()
        {
            extentHeight = first->scrollViewer->ExtentHeight;
            scrollableHeight = first->scrollViewer->ScrollableHeight;
            contentPosition = GetPositionInScrollViewer(shortContent, first->scrollViewer);
        });
        LOG_OUTPUT(L"After the swap: VerticalOffset=%f ScrollableHeight=%f ExtentHeight=%f content top=%f",
            swappedOffset, scrollableHeight, extentHeight, contentPosition.Y);
        VERIFY_IS_LESS_THAN(std::abs(extentHeight - 500.0), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(scrollableHeight - (500.0 - c_viewportSize)), c_offsetTolerance);
        // The view clamped to the end of the new content, which is laid out at that offset.
        VERIFY_IS_LESS_THAN(std::abs(swappedOffset - scrollableHeight), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(contentPosition.Y + swappedOffset), c_offsetTolerance);

        VERIFY_IS_TRUE(ChangeView(first, nullptr, ref new Platform::Box<double>(0.0), true /*disableAnimation*/));
        VERIFY_IS_LESS_THAN(std::abs(WaitForVerticalOffset(first, 0.0)), c_offsetTolerance);

        LOG_OUTPUT(L"Put the tall content back, run an animated ChangeView to 2500 and move the content to the second ScrollViewer while it runs.");
        RunOnUIThread([&]()
        {
            first->scrollViewer->Content = tallContent;
        });
        TestServices::WindowHelper->WaitForIdle();

        const double unrelatedHorizontalOffset = 50.0;
        const double unrelatedVerticalOffset = 400.0;
        VERIFY_IS_TRUE(ChangeView(unrelated, ref new Platform::Box<double>(unrelatedHorizontalOffset), ref new Platform::Box<double>(unrelatedVerticalOffset), true /*disableAnimation*/));
        VERIFY_IS_LESS_THAN(std::abs(WaitForVerticalOffset(unrelated, unrelatedVerticalOffset) - unrelatedVerticalOffset), c_offsetTolerance);
        int unrelatedViewChangesBeforeMove = -1;
        RunOnUIThread([&]()
        {
            unrelatedViewChangesBeforeMove = unrelated->view->viewChangedCount;
        });

        RunStepsDuringAnimatedChangeView(first, 2500.0,
        {
            AnimationStep{ L"Move the content", 1, [](double offset) { return offset > 1.0; }, [first, second, tallContent]()
            {
                first->scrollViewer->Content = nullptr;
                first->scrollViewer->UpdateLayout();
                second->scrollViewer->Content = tallContent;
                second->scrollViewer->UpdateLayout();
            } },
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->WaitForIdle();

        bool firstIsEmpty = false;
        double firstExtentHeight = -1;
        double firstVerticalOffset = -1;
        bool secondHostsContent = false;
        bool contentIsInTree = false;
        double secondExtentHeight = -1;
        double secondVerticalOffset = -1;
        RunOnUIThread([&]()
        {
            firstIsEmpty = first->scrollViewer->Content == nullptr;
            firstExtentHeight = first->scrollViewer->ExtentHeight;
            firstVerticalOffset = first->scrollViewer->VerticalOffset;
            secondHostsContent = IsSameObject(second->scrollViewer->Content, tallContent);
            contentIsInTree = xaml_media::VisualTreeHelper::GetParent(tallContent) != nullptr;
            secondExtentHeight = second->scrollViewer->ExtentHeight;
            secondVerticalOffset = second->scrollViewer->VerticalOffset;
        });
        LOG_OUTPUT(L"First: empty=%d VerticalOffset=%f ExtentHeight=%f. Second: hosts content=%d (in tree=%d) VerticalOffset=%f ExtentHeight=%f",
            firstIsEmpty, firstVerticalOffset, firstExtentHeight, secondHostsContent, contentIsInTree, secondVerticalOffset, secondExtentHeight);
        // The first ScrollViewer is empty and back at the origin.
        VERIFY_IS_TRUE(firstIsEmpty);
        VERIFY_ARE_EQUAL(0.0, firstExtentHeight);
        VERIFY_ARE_EQUAL(0.0, firstVerticalOffset);
        // The second one hosts the content, unscrolled: the animation of the first one did not carry over to it.
        VERIFY_IS_TRUE(secondHostsContent);
        VERIFY_IS_TRUE(contentIsInTree);
        VERIFY_IS_LESS_THAN(std::abs(secondExtentHeight - c_tallContentHeight), c_offsetTolerance);
        VERIFY_ARE_EQUAL(0.0, secondVerticalOffset);

        LOG_OUTPUT(L"The second ScrollViewer scrolls over the moved content.");
        VERIFY_IS_TRUE(ChangeView(second, nullptr, ref new Platform::Box<double>(300.0), true /*disableAnimation*/));
        VERIFY_IS_LESS_THAN(std::abs(WaitForVerticalOffset(second, 300.0) - 300.0), c_offsetTolerance);
        RunOnUIThread([&]()
        {
            contentPosition = GetPositionInScrollViewer(tallContent, second->scrollViewer);
            firstVerticalOffset = first->scrollViewer->VerticalOffset;
        });
        LOG_OUTPUT(L"Moved content top in the second ScrollViewer: %f; first VerticalOffset=%f", contentPosition.Y, firstVerticalOffset);
        VERIFY_IS_LESS_THAN(std::abs(contentPosition.Y + 300.0), c_offsetTolerance);
        VERIFY_ARE_EQUAL(0.0, firstVerticalOffset);

        // The unrelated ScrollViewer, whose viewport sits between the two others, kept its view and content through
        // the move and raised no view change.
        double unrelatedHorizontal = -1;
        double unrelatedVertical = -1;
        int unrelatedViewChangesAfterMove = -1;
        wf::Point unrelatedContentPosition{};
        RunOnUIThread([&]()
        {
            unrelatedHorizontal = unrelated->scrollViewer->HorizontalOffset;
            unrelatedVertical = unrelated->scrollViewer->VerticalOffset;
            unrelatedViewChangesAfterMove = unrelated->view->viewChangedCount;
            unrelatedContentPosition = GetPositionInScrollViewer(unrelatedContent, unrelated->scrollViewer);
        });
        LOG_OUTPUT(L"Unrelated: offsets (%f, %f), content at (%f, %f), view changes %d (before the move %d)",
            unrelatedHorizontal, unrelatedVertical, unrelatedContentPosition.X, unrelatedContentPosition.Y, unrelatedViewChangesAfterMove, unrelatedViewChangesBeforeMove);
        VERIFY_IS_LESS_THAN(std::abs(unrelatedHorizontal - unrelatedHorizontalOffset), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(unrelatedVertical - unrelatedVerticalOffset), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(unrelatedContentPosition.X + unrelatedHorizontalOffset), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(unrelatedContentPosition.Y + unrelatedVerticalOffset), c_offsetTolerance);
        VERIFY_ARE_EQUAL(unrelatedViewChangesBeforeMove, unrelatedViewChangesAfterMove);
    }

    void ScrollViewerViewportLifecycleInputCoverageIntegrationTests::HeadersAndRelationshipsAddedAndRemovedDuringAnimatedChangeView()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride enableAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
        SetUpWindow();

        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Grid^ content = nullptr;
        Headers headers;
        RelationshipTarget staticTarget;
        RelationshipTarget clipTarget;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
        });
        auto observed = LoadInWindow(root, [&]()
        {
            content = CreateContentGrid(c_tallContentHeight);
            auto created = CreateObservedScrollViewer(content);
            staticTarget = CreateStaticElementTarget(created->scrollViewer, content, 60, false /*collapsed*/, L"Static element");
            clipTarget = CreateClipTarget(created->scrollViewer, content, 120, false /*collapsed*/, L"Clip");
            headers = CreateHeaders();
            return created;
        });
        // Written on the UI thread by the steps, which may not run if the animation misses their timing: cleanup only
        // removes the relationships a step applied and no step removed (removing one that was never applied is not supported).
        struct RelationshipStates
        {
            bool staticApplied = false;
            bool clipApplied = false;
            bool clipRemoved = false;
        };
        auto states = std::make_shared<RelationshipStates>();
        auto detach = wil::scope_exit([observed, staticTarget, clipTarget, states]()
        {
            DetachViewChanged(observed);
            // Read on the UI thread, where the steps that apply and remove the relationships run.
            bool removeStatic = false;
            bool removeClip = false;
            try
            {
                RunOnUIThread([&]()
                {
                    removeStatic = states->staticApplied;
                    removeClip = states->clipApplied && !states->clipRemoved;
                });
            }
            catch (...)
            {
            }
            if (removeStatic)
            {
                RemoveRelationships({ staticTarget });
            }
            if (removeClip)
            {
                RemoveRelationships({ clipTarget });
            }
        });

        LOG_OUTPUT(L"Animated ChangeView to 2500. While it runs: add the three headers and apply two relationships, then two view changes later remove the top header and the clip relationship.");
        RunStepsDuringAnimatedChangeView(observed, 2500.0,
        {
            AnimationStep{ L"Add headers and apply relationships", 1, [](double offset) { return offset > 1.0; }, [observed, headers, staticTarget, clipTarget, states]()
            {
                auto sv = observed->scrollViewer;
                SetHeaders(sv, headers);
                staticTarget.relationship->Apply();
                states->staticApplied = true;
                clipTarget.relationship->Apply();
                states->clipApplied = true;
                // Parents the headers now, before the next frame.
                sv->UpdateLayout();
            } },
            AnimationStep{ L"Remove the top header and the clip relationship", 2, nullptr, [observed, clipTarget, states]()
            {
                auto sv = observed->scrollViewer;
                sv->TopHeader = nullptr;
                sv->UpdateLayout();
                states->clipRemoved = true;
                clipTarget.relationship->Remove();
            } },
        });

        const double finalOffset = WaitForVerticalOffset(observed, 2500.0);
        bool topHeaderCleared = false;
        bool removedTopHeaderDetached = false;
        bool leftHeadersParented = false;
        RunOnUIThread([&]()
        {
            topHeaderCleared = observed->scrollViewer->TopHeader == nullptr;
            removedTopHeaderDetached = xaml_media::VisualTreeHelper::GetParent(headers.top) == nullptr;
            leftHeadersParented = xaml_media::VisualTreeHelper::GetParent(headers.left) != nullptr &&
                xaml_media::VisualTreeHelper::GetParent(headers.topLeft) != nullptr;
        });
        VERIFY_IS_LESS_THAN(std::abs(finalOffset - 2500.0), c_offsetTolerance);
        VERIFY_IS_TRUE(topHeaderCleared);
        VERIFY_IS_TRUE(removedTopHeaderDetached);
        VERIFY_IS_TRUE(leftHeadersParented);
        VerifyRelationshipsFollowVerticalOffset({ staticTarget }, finalOffset, true /*updatedByCompletedManipulation*/);

        LOG_OUTPUT(L"The headers added during the animation stay pinned: scroll to (0, 0), then to (100, 300).");
        Headers remainingHeaders = headers;
        remainingHeaders.top = nullptr;
        VERIFY_IS_TRUE(ChangeView(observed, ref new Platform::Box<double>(0.0), ref new Platform::Box<double>(0.0), true /*disableAnimation*/));
        VERIFY_IS_LESS_THAN(std::abs(WaitForVerticalOffset(observed, 0.0)), c_offsetTolerance);
        double clipTranslateYAtOrigin = 0;
        RunOnUIThread([&]()
        {
            clipTranslateYAtOrigin = clipTarget.transform->TranslateY;
        });
        const auto originHeaders = GetHeaderPositions(observed->scrollViewer, remainingHeaders);
        VERIFY_IS_TRUE(ChangeView(observed, ref new Platform::Box<double>(100.0), ref new Platform::Box<double>(300.0), false /*disableAnimation*/));
        WaitForVerticalOffset(observed, 300.0);
        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(observed->scrollViewer, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - 300.0), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset - 100.0), c_offsetTolerance);
        VerifyHeadersFollowOffsets(originHeaders, GetHeaderPositions(observed->scrollViewer, remainingHeaders), horizontalOffset, verticalOffset, false /*hasTopHeader*/);
        VerifyRelationshipsFollowVerticalOffset({ staticTarget }, verticalOffset, true /*updatedByCompletedManipulation*/);
        double clipTranslateYAfterScroll = 0;
        RunOnUIThread([&]()
        {
            clipTranslateYAfterScroll = clipTarget.transform->TranslateY;
        });
        LOG_OUTPUT(L"Removed clip relationship: clip TranslateY %f at the origin, %f after scrolling.", clipTranslateYAtOrigin, clipTranslateYAfterScroll);
        // The removed relationship no longer drives its clip transform.
        VERIFY_ARE_EQUAL(clipTranslateYAtOrigin, clipTranslateYAfterScroll);

        LOG_OUTPUT(L"Remove a relationship whose secondary element no longer exists.");
        SecondaryContentRelationship^ orphanRelationship = nullptr;
        Platform::WeakReference temporaryElementWeak;
        RunOnUIThreadAndVerifyNoException([&]()
        {
            auto temporaryElement = ref new xaml_controls::Border();
            auto temporaryTransform = ref new xaml_media::CompositeTransform();
            temporaryElement->RenderTransform = temporaryTransform;
            temporaryElementWeak = Platform::WeakReference(temporaryElement);
            orphanRelationship = SecondaryContentRelationship::CreateStaticElementRelationship(
                observed->scrollViewer, temporaryElement, temporaryTransform, false /*isHorizontallyStatic*/, false /*isInverted*/);
        });
        // The relationship only references the temporary element weakly: wait, for a bounded time, until it is released.
        bool temporaryElementReleased = false;
        int releaseAttempts = 0;
        while (releaseAttempts < 20 && !temporaryElementReleased)
        {
            ++releaseAttempts;
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                temporaryElementReleased = temporaryElementWeak.Resolve<xaml_controls::Border>() == nullptr;
            });
        }
        LOG_OUTPUT(L"Temporary element released=%d after %d idle wait(s).", temporaryElementReleased, releaseAttempts);
        VERIFY_IS_TRUE(temporaryElementReleased);
        bool removed = false;
        RunOnUIThread([&]()
        {
            try
            {
                orphanRelationship->Remove();
                removed = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Remove threw 0x%08x: %s", e->HResult, e->Message->Data());
            }
            orphanRelationship = nullptr;
        });
        VERIFY_IS_TRUE(removed);
        VERIFY_IS_TRUE(ChangeView(observed, nullptr, ref new Platform::Box<double>(600.0), true /*disableAnimation*/));
        VERIFY_IS_LESS_THAN(std::abs(WaitForVerticalOffset(observed, 600.0) - 600.0), c_offsetTolerance);
    }

    void ScrollViewerViewportLifecycleInputCoverageIntegrationTests::SecondaryContentsFollowViewAfterZeroWidthToggle()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride enableAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
        SetUpWindow();

        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Grid^ content = nullptr;
        Headers headers;
        std::vector<RelationshipTarget> targets;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
        });
        auto observed = LoadInWindow(root, [&]()
        {
            content = CreateContentGrid(c_tallContentHeight);
            auto created = CreateObservedScrollViewer(content);
            headers = CreateHeaders();
            SetHeaders(created->scrollViewer, headers);
            targets.push_back(CreateStaticElementTarget(created->scrollViewer, content, 60, false /*collapsed*/, L"Static element"));
            targets.push_back(CreateClipTarget(created->scrollViewer, content, 120, false /*collapsed*/, L"Clip"));
            return created;
        });
        auto detach = wil::scope_exit([observed, targets]()
        {
            DetachViewChanged(observed);
            RemoveRelationships(targets);
        });

        ApplyRelationships(targets);
        TestServices::WindowHelper->WaitForIdle();
        const auto initialHeaders = GetHeaderPositions(observed->scrollViewer, headers);

        LOG_OUTPUT(L"Collapse the ScrollViewer to zero width, then restore it.");
        double collapsedViewportWidth = -1;
        double restoredViewportWidth = -1;
        RunOnUIThread([&]()
        {
            observed->scrollViewer->Width = 0;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            collapsedViewportWidth = observed->scrollViewer->ViewportWidth;
            observed->scrollViewer->Width = c_viewportSize;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            restoredViewportWidth = observed->scrollViewer->ViewportWidth;
        });
        LOG_OUTPUT(L"ViewportWidth collapsed=%f restored=%f", collapsedViewportWidth, restoredViewportWidth);
        VERIFY_ARE_EQUAL(0.0, collapsedViewportWidth);
        VERIFY_IS_GREATER_THAN(restoredViewportWidth, 0.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(restoredViewportWidth, c_viewportSize);

        LOG_OUTPUT(L"Animated ChangeView to (100, 200).");
        VERIFY_IS_TRUE(ChangeView(observed, ref new Platform::Box<double>(100.0), ref new Platform::Box<double>(200.0), false /*disableAnimation*/));
        WaitForVerticalOffset(observed, 200.0);
        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(observed->scrollViewer, horizontalOffset, verticalOffset, zoomFactor);
        VERIFY_IS_LESS_THAN(std::abs(verticalOffset - 200.0), c_offsetTolerance);
        VERIFY_IS_LESS_THAN(std::abs(horizontalOffset - 100.0), c_offsetTolerance);
        VERIFY_ARE_EQUAL(1.0f, zoomFactor);
        VerifyHeadersFollowOffsets(initialHeaders, GetHeaderPositions(observed->scrollViewer, headers), horizontalOffset, verticalOffset, true /*hasTopHeader*/);
        VerifyRelationshipsFollowVerticalOffset(targets, verticalOffset, true /*updatedByCompletedManipulation*/);
    }

    void ScrollViewerViewportLifecycleInputCoverageIntegrationTests::RelationshipAppliedBeforeScrollViewerEntersTreeTakesEffectOnceLoaded()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride enableAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
        SetUpWindow();

        // A value no relationship update produces here, so that any update of the auxiliary holder is observable.
        const double sentinelTranslateY = -13.0;

        xaml_controls::Grid^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
        });
        auto inTree = LoadInWindow(root, [&]()
        {
            return CreateObservedScrollViewer(CreateContentGrid(c_tallContentHeight));
        });

        LOG_OUTPUT(L"Apply static element relationships to two ScrollViewers that are not in the tree.");
        std::shared_ptr<ObservedScrollViewer> loadedLater;
        RelationshipTarget appliedBeforeLoad;
        xaml_controls::ScrollViewer^ neverLoaded = nullptr;
        RelationshipTarget leftPending;
        RunOnUIThreadAndVerifyNoException([&]()
        {
            auto loadedLaterContent = CreateContentGrid(c_tallContentHeight);
            loadedLater = CreateObservedScrollViewer(loadedLaterContent);
            loadedLater->scrollViewer->Margin = xaml::Thickness{ c_viewportSize + 20.0, 0, 0, 0 };
            appliedBeforeLoad = CreateStaticElementTarget(loadedLater->scrollViewer, loadedLaterContent, 0, false /*collapsed*/, L"Applied before load");
            appliedBeforeLoad.auxiliaryTransform->TranslateY = sentinelTranslateY;

            auto neverLoadedContent = CreateContentGrid(c_tallContentHeight);
            neverLoaded = ref new xaml_controls::ScrollViewer();
            neverLoaded->Content = neverLoadedContent;
            leftPending = CreateStaticElementTarget(neverLoaded, neverLoadedContent, 0, false /*collapsed*/, L"Left pending");
        });
        // The relationship on the ScrollViewer that never enters the tree is intentionally not removed: with no viewport
        // to attach to, it stays pending until XAML shuts down at the end of the test, which releases it.
        auto detach = wil::scope_exit([inTree, loadedLater, appliedBeforeLoad]()
        {
            DetachViewChanged(inTree);
            DetachViewChanged(loadedLater);
            RemoveRelationships({ appliedBeforeLoad });
        });
        ApplyRelationships({ appliedBeforeLoad, leftPending });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Animated ChangeView to 600 on the ScrollViewer in the tree.");
        VERIFY_IS_TRUE(ChangeView(inTree, nullptr, ref new Platform::Box<double>(600.0), false /*disableAnimation*/));
        VERIFY_IS_LESS_THAN(std::abs(WaitForVerticalOffset(inTree, 600.0) - 600.0), c_offsetTolerance);
        TestServices::WindowHelper->WaitForIdle();

        bool isLoadedLaterOutOfTree = false;
        double translateYOutOfTree = 0;
        RunOnUIThread([&]()
        {
            isLoadedLaterOutOfTree = xaml_media::VisualTreeHelper::GetParent(loadedLater->scrollViewer) == nullptr && loadedLater->scrollViewer->XamlRoot == nullptr;
            translateYOutOfTree = appliedBeforeLoad.auxiliaryTransform->TranslateY;
        });
        LOG_OUTPUT(L"ScrollViewer out of the tree=%d, auxiliary TranslateY %f.", isLoadedLaterOutOfTree, translateYOutOfTree);
        VERIFY_IS_TRUE(isLoadedLaterOutOfTree);
        // While its ScrollViewer is out of the tree, the relationship does not update its holder.
        VERIFY_ARE_EQUAL(sentinelTranslateY, translateYOutOfTree);

        LOG_OUTPUT(L"Add the ScrollViewer to the tree, then run an animated ChangeView to 600 on it.");
        LoadInWindow(root, [loadedLater]() { return loadedLater; });
        VERIFY_IS_TRUE(ChangeView(loadedLater, nullptr, ref new Platform::Box<double>(600.0), false /*disableAnimation*/));
        VERIFY_IS_LESS_THAN(std::abs(WaitForVerticalOffset(loadedLater, 600.0) - 600.0), c_offsetTolerance);
        TestServices::WindowHelper->WaitForIdle();

        double horizontalOffset = 0;
        double verticalOffset = 0;
        float zoomFactor = 0;
        GetView(loadedLater->scrollViewer, horizontalOffset, verticalOffset, zoomFactor);
        // The queued relationship took effect once its ScrollViewer was in the tree: the completed manipulation left the
        // holder translated by the new vertical offset.
        VerifyRelationshipsFollowVerticalOffset({ appliedBeforeLoad }, verticalOffset, true /*updatedByCompletedManipulation*/);

        bool isNeverLoadedOutOfTree = false;
        double neverLoadedVerticalOffset = -1;
        RunOnUIThread([&]()
        {
            isNeverLoadedOutOfTree = xaml_media::VisualTreeHelper::GetParent(neverLoaded) == nullptr && neverLoaded->XamlRoot == nullptr;
            neverLoadedVerticalOffset = neverLoaded->VerticalOffset;
        });
        LOG_OUTPUT(L"ScrollViewer never added to the tree: out of the tree=%d, VerticalOffset=%f.", isNeverLoadedOutOfTree, neverLoadedVerticalOffset);
        VERIFY_IS_TRUE(isNeverLoadedOutOfTree);
        VERIFY_ARE_EQUAL(0.0, neverLoadedVerticalOffset);
    }

    } } }
} } } }
