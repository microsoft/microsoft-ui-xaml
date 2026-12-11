// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PointerGestureInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <RuntimeEnabledFeatureOverride.h>

#ifdef BUILD_WINDOWS
    #error "BUILD_WINDOWS must not be defined."
#endif
#include <Microsoft.UI.Interop.h>

#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Pointer {

    namespace
    {
        const wchar_t c_childWindowClassName[] = L"PointerGestureInputCoverageChild";

        // A mouse manipulation starts only after the pointer has moved a few pixels.
        const float c_manipulationStartThreshold = 10.0f;

        uintptr_t GetIdentity(Platform::Object^ object)
        {
            wrl::ComPtr<IUnknown> identity;
            if (object == nullptr || FAILED(reinterpret_cast<IInspectable*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
            {
                return 0;
            }

            return reinterpret_cast<uintptr_t>(identity.Get());
        }

        // Releases the left mouse button at the given window point if the test leaves the pressed interval early. It
        // must not throw while the stack unwinds.
        auto ReleaseMouseOnExit(wf::Point point)
        {
            return wil::scope_exit([point]()
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(point, MouseButton::Left);
                }
                catch (...)
                {
                }
            });
        }

        // Waits longer than the system double-click time, so that the next click is a new single tap.
        void WaitForDoubleTapTimeout()
        {
            ::Sleep(::GetDoubleClickTime() + 250);
        }

        // A gray parent Grid (300 x 200) at (20, 30) in the window, with a blue child Border (120 x 80) at (40, 40)
        // inside it.
        void CreateParentChildScene(xaml_controls::Grid^& parent, xaml_controls::Border^& child)
        {
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::Grid();
                root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);

                parent = ref new xaml_controls::Grid();
                parent->Width = 300;
                parent->Height = 200;
                parent->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                parent->VerticalAlignment = xaml::VerticalAlignment::Top;
                parent->Margin = xaml::ThicknessHelper::FromLengths(20, 30, 0, 0);
                parent->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::LightGray);

                child = ref new xaml_controls::Border();
                child->Width = 120;
                child->Height = 80;
                child->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                child->VerticalAlignment = xaml::VerticalAlignment::Top;
                child->Margin = xaml::ThicknessHelper::FromLengths(40, 40, 0, 0);
                child->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);

                parent->Children->Append(child);
                root->Children->Append(parent);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        struct GestureCounts
        {
            int childTapped = 0;
            int parentTapped = 0;
            uintptr_t lastChildTappedSource = 0;
            uintptr_t lastParentTappedSource = 0;
            int childPressed = 0;
            int childReleased = 0;
        };

        // Written by the event handlers on the UI thread.
        struct GestureObservation
        {
            GestureCounts counts;
            bool disableTapOnNextPress = false;
        };

        // Copies the counts on the UI thread, where the handlers write them.
        GestureCounts ReadCounts(const std::shared_ptr<GestureObservation>& observation)
        {
            GestureCounts counts;
            RunOnUIThread([&]()
            {
                counts = observation->counts;
            });
            LOG_OUTPUT(L"Child Tapped=%d Pressed=%d Released=%d; parent Tapped=%d", counts.childTapped, counts.childPressed,
                counts.childReleased, counts.parentTapped);
            return counts;
        }

        // Tapped, PointerPressed and PointerReleased handlers on the child and a Tapped handler on the parent. The
        // child's PointerPressed handler turns IsTapEnabled off when asked to.
        struct GestureHandlers
        {
            SafeEventRegistration<xaml_controls::Border, xaml_input::TappedEventHandler> childTapped = CreateSafeEventRegistration(xaml_controls::Border, Tapped);
            SafeEventRegistration<xaml_controls::Border, xaml_input::PointerEventHandler> childPressed = CreateSafeEventRegistration(xaml_controls::Border, PointerPressed);
            SafeEventRegistration<xaml_controls::Border, xaml_input::PointerEventHandler> childReleased = CreateSafeEventRegistration(xaml_controls::Border, PointerReleased);
            SafeEventRegistration<xaml_controls::Grid, xaml_input::TappedEventHandler> parentTapped = CreateSafeEventRegistration(xaml_controls::Grid, Tapped);

            void Attach(xaml_controls::Grid^ parent, xaml_controls::Border^ child, const std::shared_ptr<GestureObservation>& observation)
            {
                childTapped.Attach(child, ref new xaml_input::TappedEventHandler(
                    [observation](Platform::Object^, xaml_input::TappedRoutedEventArgs^ args)
                    {
                        ++observation->counts.childTapped;
                        observation->counts.lastChildTappedSource = GetIdentity(args->OriginalSource);
                    }));
                childPressed.Attach(child, ref new xaml_input::PointerEventHandler(
                    [observation](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^)
                    {
                        ++observation->counts.childPressed;
                        if (observation->disableTapOnNextPress)
                        {
                            observation->disableTapOnNextPress = false;
                            safe_cast<xaml::UIElement^>(sender)->IsTapEnabled = false;
                        }
                    }));
                childReleased.Attach(child, ref new xaml_input::PointerEventHandler(
                    [observation](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                    {
                        ++observation->counts.childReleased;
                    }));
                parentTapped.Attach(parent, ref new xaml_input::TappedEventHandler(
                    [observation](Platform::Object^, xaml_input::TappedRoutedEventArgs^ args)
                    {
                        ++observation->counts.parentTapped;
                        observation->counts.lastParentTappedSource = GetIdentity(args->OriginalSource);
                    }));
            }

            void Detach()
            {
                childTapped.Detach();
                childPressed.Detach();
                childReleased.Detach();
                parentTapped.Detach();
            }
        };

        // A second XAML island hosted in a child window of the test window, on the test's UI thread.
        struct ChildIsland
        {
            HWND hwnd = nullptr;
            xaml_hosting::DesktopWindowXamlSource^ source = nullptr;
        };

        void RegisterChildWindowClass()
        {
            WNDCLASSEXW windowClass = {};
            windowClass.cbSize = sizeof(windowClass);
            windowClass.lpfnWndProc = ::DefWindowProcW;
            windowClass.hInstance = ::GetModuleHandleW(nullptr);
            windowClass.lpszClassName = c_childWindowClassName;
            if (!::RegisterClassExW(&windowClass))
            {
                VERIFY_ARE_EQUAL(static_cast<DWORD>(ERROR_CLASS_ALREADY_EXISTS), ::GetLastError());
            }
        }

        // Closes the island (with whatever content it still hosts) and destroys its window on the UI thread. Called
        // from scope guards, so it must not throw.
        void CloseChildIsland(const std::shared_ptr<ChildIsland>& island)
        {
            try
            {
                RunOnUIThread([island]()
                {
                    try
                    {
                        if (island->source)
                        {
                            delete island->source;
                        }
                    }
                    catch (...)
                    {
                    }
                    island->source = nullptr;
                    if (island->hwnd)
                    {
                        ::DestroyWindow(island->hwnd);
                        island->hwnd = nullptr;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
            }
        }

        // Creates the island in a child window of the test window, hosting the given content.
        std::shared_ptr<ChildIsland> CreateChildIsland(xaml::UIElement^ content)
        {
            auto island = std::make_shared<ChildIsland>();
            auto closeOnFailure = wil::scope_exit([island]() { CloseChildIsland(island); });

            RunOnUIThread([&]()
            {
                RegisterChildWindowClass();

                auto mainRoot = TestServices::WindowHelper->WindowContent->XamlRoot;
                VERIFY_IS_NOT_NULL(mainRoot);
                ABI::Microsoft::UI::WindowId mainWindowId{ mainRoot->ContentIslandEnvironment->AppWindowId.Value };
                HWND mainHwnd = nullptr;
                VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(mainWindowId, &mainHwnd));
                VERIFY_IS_NOT_NULL(mainHwnd);

                island->hwnd = ::CreateWindowExW(
                    0, c_childWindowClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                    10, 10, 320, 240, mainHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
                VERIFY_IS_NOT_NULL(island->hwnd);

                ABI::Microsoft::UI::WindowId childWindowId{};
                VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowIdFromWindow(island->hwnd, &childWindowId));

                island->source = ref new xaml_hosting::DesktopWindowXamlSource();
                island->source->Initialize(::Microsoft::UI::WindowId{ childWindowId.Value });
                island->source->Content = content;
            });
            TestServices::WindowHelper->WaitForIdle();

            bool contentIsHosted = false;
            RunOnUIThread([&]()
            {
                contentIsHosted = island->source != nullptr && content->XamlRoot != nullptr;
            });
            VERIFY_IS_TRUE(contentIsHosted);

            closeOnFailure.release();
            return island;
        }
    }

    bool PointerGestureInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PointerGestureInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PointerGestureInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PointerGestureInputCoverageIntegrationTests::DisablingAllGesturesMovesLaterTapsToInteractiveParent()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ parent = nullptr;
        xaml_controls::Border^ child = nullptr;
        CreateParentChildScene(parent, child);

        uintptr_t parentIdentity = 0;
        uintptr_t childIdentity = 0;
        RunOnUIThread([&]()
        {
            parentIdentity = GetIdentity(parent);
            childIdentity = GetIdentity(child);
        });
        VERIFY_ARE_NOT_EQUAL(static_cast<uintptr_t>(0), parentIdentity);
        VERIFY_ARE_NOT_EQUAL(static_cast<uintptr_t>(0), childIdentity);

        auto observation = std::make_shared<GestureObservation>();
        GestureHandlers handlers;
        handlers.Attach(parent, child, observation);

        LOG_OUTPUT(L"Click the child while it has the default gesture settings.");
        TestServices::InputHelper->LeftMouseClick(child);
        TestServices::WindowHelper->WaitForIdle();

        auto counts = ReadCounts(observation);
        // The child raises Tapped as its source, and the event bubbles to the parent.
        VERIFY_ARE_EQUAL(1, counts.childTapped);
        VERIFY_ARE_EQUAL(childIdentity, counts.lastChildTappedSource);
        VERIFY_ARE_EQUAL(1, counts.parentTapped);
        VERIFY_ARE_EQUAL(childIdentity, counts.lastParentTappedSource);

        LOG_OUTPUT(L"Turn off every gesture on the child, then click it again.");
        RunOnUIThread([&]()
        {
            child->IsTapEnabled = false;
            child->IsDoubleTapEnabled = false;
            child->IsRightTapEnabled = false;
            child->IsHoldingEnabled = false;
        });
        WaitForDoubleTapTimeout();

        TestServices::InputHelper->LeftMouseClick(child);
        TestServices::WindowHelper->WaitForIdle();

        counts = ReadCounts(observation);
        LOG_OUTPUT(L"Second Tapped source is the parent: %d, the child: %d", counts.lastParentTappedSource == parentIdentity,
            counts.lastParentTappedSource == childIdentity);
        // The child still receives the press but no longer raises Tapped: the nearest ancestor that takes part in
        // gestures, the parent, raises it instead, as its own source.
        VERIFY_ARE_EQUAL(2, counts.childPressed);
        VERIFY_ARE_EQUAL(1, counts.childTapped);
        VERIFY_ARE_EQUAL(2, counts.parentTapped);
        VERIFY_ARE_EQUAL(parentIdentity, counts.lastParentTappedSource);

        handlers.Detach();
    }

    void PointerGestureInputCoverageIntegrationTests::DisablingTapWhilePressedSuppressesThatTap()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ parent = nullptr;
        xaml_controls::Border^ child = nullptr;
        CreateParentChildScene(parent, child);

        uintptr_t childIdentity = 0;
        RunOnUIThread([&]()
        {
            childIdentity = GetIdentity(child);
        });
        VERIFY_ARE_NOT_EQUAL(static_cast<uintptr_t>(0), childIdentity);

        auto observation = std::make_shared<GestureObservation>();
        GestureHandlers handlers;
        handlers.Attach(parent, child, observation);

        LOG_OUTPUT(L"A first click on the child is a tap.");
        TestServices::InputHelper->LeftMouseClick(child);
        TestServices::WindowHelper->WaitForIdle();

        auto counts = ReadCounts(observation);
        VERIFY_ARE_EQUAL(1, counts.childTapped);
        VERIFY_ARE_EQUAL(childIdentity, counts.lastChildTappedSource);
        VERIFY_ARE_EQUAL(1, counts.parentTapped);
        VERIFY_ARE_EQUAL(1, counts.childReleased);

        LOG_OUTPUT(L"Click again; the PointerPressed handler turns IsTapEnabled off before the button is released.");
        WaitForDoubleTapTimeout();
        RunOnUIThread([&]()
        {
            observation->disableTapOnNextPress = true;
        });
        TestServices::InputHelper->LeftMouseClick(child);
        TestServices::WindowHelper->WaitForIdle();

        counts = ReadCounts(observation);
        bool isTapEnabled = true;
        bool isDoubleTapEnabled = false;
        RunOnUIThread([&]()
        {
            isTapEnabled = child->IsTapEnabled;
            isDoubleTapEnabled = child->IsDoubleTapEnabled;
        });
        LOG_OUTPUT(L"IsTapEnabled=%d IsDoubleTapEnabled=%d", isTapEnabled, isDoubleTapEnabled);
        VERIFY_IS_FALSE(isTapEnabled);
        VERIFY_IS_TRUE(isDoubleTapEnabled);

        // The press and the release are still reported, but the click that ends after Tapped was turned off raises
        // no Tapped, neither on the child nor on its parent.
        VERIFY_ARE_EQUAL(2, counts.childPressed);
        VERIFY_ARE_EQUAL(2, counts.childReleased);
        VERIFY_ARE_EQUAL(1, counts.childTapped);
        VERIFY_ARE_EQUAL(1, counts.parentTapped);

        handlers.Detach();
    }

    void PointerGestureInputCoverageIntegrationTests::CompleteInManipulationStartedEndsManipulationImmediately()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ parent = nullptr;
        xaml_controls::Border^ child = nullptr;
        CreateParentChildScene(parent, child);
        RunOnUIThread([&]()
        {
            child->ManipulationMode = xaml_input::ManipulationModes::TranslateX | xaml_input::ManipulationModes::TranslateY;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct CompleteObservation
        {
            int started = 0;
            int delta = 0;
            int completed = 0;
            int startedWhenCompleted = -1;
            int deltaWhenCompleted = -1;
            bool completedIsInertial = true;
            float startedTranslationX = 0.0f;
            float completedTranslationX = 0.0f;
        };
        auto observation = std::make_shared<CompleteObservation>();
        auto startedRegistration = CreateSafeEventRegistration(xaml_controls::Border, ManipulationStarted);
        auto deltaRegistration = CreateSafeEventRegistration(xaml_controls::Border, ManipulationDelta);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::Border, ManipulationCompleted);

        startedRegistration.Attach(child, ref new xaml_input::ManipulationStartedEventHandler(
            [observation](Platform::Object^, xaml_input::ManipulationStartedRoutedEventArgs^ args)
            {
                ++observation->started;
                observation->startedTranslationX = args->Cumulative.Translation.X;
                args->Complete();
            }));
        deltaRegistration.Attach(child, ref new xaml_input::ManipulationDeltaEventHandler(
            [observation](Platform::Object^, xaml_input::ManipulationDeltaRoutedEventArgs^)
            {
                ++observation->delta;
            }));
        completedRegistration.Attach(child, ref new xaml_input::ManipulationCompletedEventHandler(
            [observation](Platform::Object^, xaml_input::ManipulationCompletedRoutedEventArgs^ args)
            {
                ++observation->completed;
                observation->startedWhenCompleted = observation->started;
                observation->deltaWhenCompleted = observation->delta;
                observation->completedIsInertial = args->IsInertial;
                observation->completedTranslationX = args->Cumulative.Translation.X;
            }));

        const auto readObservation = [observation]()
        {
            CompleteObservation copy;
            RunOnUIThread([&]()
            {
                copy = *observation;
            });
            LOG_OUTPUT(L"Started=%d Delta=%d Completed=%d (Started=%d Delta=%d when completed); started T.X=%f completed T.X=%f inertial=%d",
                copy.started, copy.delta, copy.completed, copy.startedWhenCompleted, copy.deltaWhenCompleted,
                copy.startedTranslationX, copy.completedTranslationX, copy.completedIsInertial);
            return copy;
        };

        const int distance = 120;
        wf::Point releasePoint{};
        RunOnUIThread([&]()
        {
            releasePoint = child->TransformToVisual(nullptr)->TransformPoint(
                wf::Point{ static_cast<float>(child->ActualWidth / 2 + distance), static_cast<float>(child->ActualHeight / 2) });
        });

        auto mouseReleaseGuard = ReleaseMouseOnExit(releasePoint);
        TestServices::InputHelper->MouseButtonDown(child, 0, 0, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Drag far enough to start the manipulation; the ManipulationStarted handler calls Complete().");
        TestServices::InputHelper->MoveMouse(child, distance / 3, 0);
        TestServices::WindowHelper->WaitForIdle();
        const auto afterStart = readObservation();
        // Complete() ends the manipulation right away: ManipulationCompleted follows ManipulationStarted before any
        // ManipulationDelta, while the button is still pressed.
        VERIFY_ARE_EQUAL(1, afterStart.started);
        VERIFY_ARE_EQUAL(1, afterStart.completed);
        VERIFY_ARE_EQUAL(1, afterStart.startedWhenCompleted);
        VERIFY_ARE_EQUAL(0, afterStart.deltaWhenCompleted);
        VERIFY_IS_FALSE(afterStart.completedIsInertial);

        LOG_OUTPUT(L"Keep dragging and release; the completed manipulation does not resume.");
        TestServices::InputHelper->MoveMouse(child, 2 * distance / 3, 0);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(child, distance, 0);
        TestServices::InputHelper->MouseButtonUp(child, distance, 0, MouseButton::Left);
        mouseReleaseGuard.release();
        TestServices::WindowHelper->WaitForIdle();

        const auto final = readObservation();
        VERIFY_ARE_EQUAL(1, final.started);
        VERIFY_ARE_EQUAL(0, final.delta);
        VERIFY_ARE_EQUAL(1, final.completed);
        // The completed translation covers at most the movement up to the start, not the whole drag.
        VERIFY_IS_LESS_THAN(final.completedTranslationX, static_cast<float>(distance / 3) + c_manipulationStartThreshold);

        startedRegistration.Detach();
        deltaRegistration.Detach();
        completedRegistration.Detach();
    }

    void PointerGestureInputCoverageIntegrationTests::RepeatedCollapseDuringOneMoveRaisesPointerExitedOnce()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ parent = nullptr;
        xaml_controls::Border^ child = nullptr;
        CreateParentChildScene(parent, child);

        uintptr_t parentIdentity = 0;
        RunOnUIThread([&]()
        {
            parentIdentity = GetIdentity(parent);
        });
        VERIFY_ARE_NOT_EQUAL(static_cast<uintptr_t>(0), parentIdentity);

        LOG_OUTPUT(L"Hover the child.");
        TestServices::InputHelper->MoveMouse(child);
        TestServices::WindowHelper->WaitForIdle();

        struct ExitObservation
        {
            int childExited = 0;
            int parentExited = 0;
            int parentEntered = 0;
            bool toggledInChildExited = false;
            bool collapsedInParentMoved = false;
            int parentExitedWhenCollapsed = -1;
        };
        auto observation = std::make_shared<ExitObservation>();
        auto childExitedRegistration = CreateSafeEventRegistration(xaml_controls::Border, PointerExited);
        auto parentExitedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, PointerExited);
        auto parentEnteredRegistration = CreateSafeEventRegistration(xaml_controls::Grid, PointerEntered);
        auto parentMovedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, PointerMoved);

        // While the pointer moves from the child onto the parent, the child's PointerExited handler hides the parent
        // and shows it again right away, and then the parent's PointerMoved handler hides it for good. Both happen
        // while the same pointer message is being processed.
        childExitedRegistration.Attach(child, ref new xaml_input::PointerEventHandler(
            [observation, parent](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                ++observation->childExited;
                if (!observation->toggledInChildExited)
                {
                    observation->toggledInChildExited = true;
                    parent->Visibility = xaml::Visibility::Collapsed;
                    parent->Visibility = xaml::Visibility::Visible;
                }
            }));
        parentMovedRegistration.Attach(parent, ref new xaml_input::PointerEventHandler(
            [observation, parent, parentIdentity](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
            {
                if (observation->toggledInChildExited && !observation->collapsedInParentMoved &&
                    GetIdentity(args->OriginalSource) == parentIdentity)
                {
                    observation->collapsedInParentMoved = true;
                    observation->parentExitedWhenCollapsed = observation->parentExited;
                    parent->Visibility = xaml::Visibility::Collapsed;
                }
            }));
        parentExitedRegistration.Attach(parent, ref new xaml_input::PointerEventHandler(
            [observation](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                ++observation->parentExited;
            }));
        parentEnteredRegistration.Attach(parent, ref new xaml_input::PointerEventHandler(
            [observation](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                ++observation->parentEntered;
            }));

        const auto readObservation = [observation]()
        {
            ExitObservation copy;
            RunOnUIThread([&]()
            {
                copy = *observation;
            });
            LOG_OUTPUT(L"Child exited=%d; parent exited=%d entered=%d; toggled=%d collapsedInMoved=%d (parent exited=%d then)",
                copy.childExited, copy.parentExited, copy.parentEntered, copy.toggledInChildExited,
                copy.collapsedInParentMoved, copy.parentExitedWhenCollapsed);
            return copy;
        };

        LOG_OUTPUT(L"Move from the child to an empty part of the parent in one step.");
        // The parent's center is (150, 100) in the parent; (240, 160) is right of and below the child.
        TestServices::InputHelper->MoveMouse(parent, 90, 60);
        TestServices::WindowHelper->WaitForIdle();

        const auto afterMove = readObservation();
        auto parentVisibility = xaml::Visibility::Visible;
        RunOnUIThread([&]()
        {
            parentVisibility = parent->Visibility;
        });
        VERIFY_ARE_EQUAL(1, afterMove.childExited);
        VERIFY_IS_TRUE(afterMove.toggledInChildExited);
        VERIFY_IS_TRUE(afterMove.collapsedInParentMoved);
        VERIFY_IS_TRUE(parentVisibility == xaml::Visibility::Collapsed);
        // Hiding the parent under the pointer from an input event handler does not raise its PointerExited from
        // within the handler; it is raised once for that pointer message, although the parent was hidden twice.
        VERIFY_ARE_EQUAL(0, afterMove.parentExitedWhenCollapsed);
        VERIFY_ARE_EQUAL(1, afterMove.parentExited);

        LOG_OUTPUT(L"Move over the window background; no further PointerExited is raised.");
        TestServices::InputHelper->MoveMouse(wf::Point(8.0f, 8.0f));
        TestServices::WindowHelper->WaitForIdle();
        const auto afterLeave = readObservation();
        VERIFY_ARE_EQUAL(1, afterLeave.parentExited);
        VERIFY_ARE_EQUAL(1, afterLeave.childExited);

        LOG_OUTPUT(L"Show the parent again and hover it; it is entered again.");
        RunOnUIThread([&]()
        {
            parent->Visibility = xaml::Visibility::Visible;
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(parent, 90, 60);
        TestServices::WindowHelper->WaitForIdle();
        const auto afterReenter = readObservation();
        VERIFY_ARE_EQUAL(afterLeave.parentEntered + 1, afterReenter.parentEntered);
        VERIFY_ARE_EQUAL(1, afterReenter.parentExited);
        VERIFY_ARE_EQUAL(1, afterReenter.childExited);

        childExitedRegistration.Detach();
        parentExitedRegistration.Detach();
        parentEnteredRegistration.Detach();
        parentMovedRegistration.Detach();
    }

    void PointerGestureInputCoverageIntegrationTests::ClosingIslandDuringScrollViewerAnimationUnloadsContent()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride animations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);

        RunOnUIThread([&]()
        {
            auto mainContent = ref new xaml_controls::Grid();
            mainContent->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
            TestServices::WindowHelper->WindowContent = mainContent;
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        RunOnUIThread([&]()
        {
            scrollViewer = ref new xaml_controls::ScrollViewer();
            scrollViewer->Width = 300;
            scrollViewer->Height = 200;
            scrollViewer->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            scrollViewer->VerticalAlignment = xaml::VerticalAlignment::Top;
            auto content = ref new xaml_controls::Border();
            content->Width = 280;
            content->Height = 40000;
            content->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::LightBlue);
            scrollViewer->Content = content;
        });

        auto island = CreateChildIsland(scrollViewer);
        auto closeIsland = wil::scope_exit([island]() { CloseChildIsland(island); });

        struct AnimationObservation
        {
            int intermediateViewChanged = 0;
            int finalViewChanged = 0;
            int unloaded = 0;
            std::shared_ptr<Event> intermediateEvent = std::make_shared<Event>();
        };
        auto observation = std::make_shared<AnimationObservation>();
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        auto unloadedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, Unloaded);
        viewChangedRegistration.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
            [observation](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
            {
                if (args->IsIntermediate)
                {
                    ++observation->intermediateViewChanged;
                    observation->intermediateEvent->Set();
                }
                else
                {
                    ++observation->finalViewChanged;
                }
            }));
        unloadedRegistration.Attach(scrollViewer, ref new xaml::RoutedEventHandler(
            [observation](Platform::Object^, xaml::RoutedEventArgs^)
            {
                ++observation->unloaded;
            }));

        const double target = 30000.0;
        bool accepted = false;
        RunOnUIThread([&]()
        {
            accepted = scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(target), nullptr, false);
        });
        VERIFY_IS_TRUE(accepted);
        VERIFY_IS_TRUE(observation->intermediateEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));

        LOG_OUTPUT(L"The view is animating; close the island while the ScrollViewer is still its content.");
        double offsetAtClose = -1;
        bool wasLoaded = false;
        RunOnUIThread([&]()
        {
            offsetAtClose = scrollViewer->VerticalOffset;
            wasLoaded = scrollViewer->IsLoaded;
            try
            {
                delete island->source;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Closing the island threw 0x%08X", e->HResult);
            }
            island->source = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        closeIsland.reset();

        int unloaded = 0;
        bool isLoaded = true;
        int intermediate = 0;
        int finalCount = 0;
        RunOnUIThread([&]()
        {
            unloaded = observation->unloaded;
            isLoaded = scrollViewer->IsLoaded;
            intermediate = observation->intermediateViewChanged;
            finalCount = observation->finalViewChanged;
        });
        LOG_OUTPUT(L"Offset at close %f (target %f); intermediate ViewChanged=%d final=%d; loaded before=%d after=%d; Unloaded=%d",
            offsetAtClose, target, intermediate, finalCount, wasLoaded, isLoaded, unloaded);

        // The island was closed while the view was still far from the target.
        VERIFY_IS_TRUE(wasLoaded);
        VERIFY_IS_LESS_THAN(offsetAtClose, target - 1000.0);
        // Closing the island unloads its content once, although a view change was still running.
        VERIFY_IS_FALSE(isLoaded);
        VERIFY_ARE_EQUAL(1, unloaded);

        viewChangedRegistration.Detach();
        unloadedRegistration.Detach();

        // The main window keeps working after the island is gone.
        xaml_controls::Button^ button = nullptr;
        RunOnUIThread([&]()
        {
            button = ref new xaml_controls::Button();
            button->Content = L"Main";
            TestServices::WindowHelper->WindowContent = button;
        });
        TestServices::WindowHelper->WaitForIdle();
        bool buttonLoaded = false;
        RunOnUIThread([&]()
        {
            buttonLoaded = button->IsLoaded;
        });
        VERIFY_IS_TRUE(buttonLoaded);
    }

    } } }
} } } }
