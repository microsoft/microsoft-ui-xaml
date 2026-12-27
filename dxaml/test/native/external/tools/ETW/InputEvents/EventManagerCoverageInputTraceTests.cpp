// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "EventManagerCoverageInputTraceTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include "FocusTestHelper.h"
#include "TraceConsumerSession.h"
#include "MUX-ETWEvents.h"
#include <HostingCoverageTestHelpers.h>
#include <wil\resource.h>
#include <atomic>
#include <functional>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools { namespace ETW { namespace InputEvents {

    namespace
    {
        bool IsMouse(Microsoft::UI::Input::PointerDeviceType deviceType)
        {
            return deviceType == Microsoft::UI::Input::PointerDeviceType::Mouse;
        }

        std::vector<int> Concat(std::initializer_list<std::vector<int>> lists)
        {
            std::vector<int> result;
            for (const auto& list : lists)
            {
                result.insert(result.end(), list.begin(), list.end());
            }
            return result;
        }

        // Releases the left mouse button if the test leaves a phase with it pressed, so later tests don't start with a
        // stuck button.
        auto ReleaseLeftMouseButtonOnExit(FrameworkElement^ element, int dx, int dy)
        {
            return wil::scope_exit([element, dx, dy]()
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(element, dx, dy, MouseButton::Left);
                }
                catch (...)
                {
                }
            });
        }

        // Runs one input phase inside its own trace session, counting only the events this process emits after the
        // phase starts. Every id in tracedIds must be traced at least once and every id in absentIds must not be traced.
        // The routed events are traced once per element on the route, so the exact counts depend on the host's tree
        // and aren't asserted.
        void RunTracedInputPhase(
            const wchar_t* phaseName,
            const std::vector<int>& enabledIds,
            const std::vector<int>& tracedIds,
            const std::vector<int>& absentIds,
            const std::function<void()>& injectInput)
        {
            LOG_OUTPUT(L"Traced input phase: %s", phaseName);
            RestoreHostForegroundNoThrow();

            TraceConsumerSession traceSession(WINDOWS_UI_XAML_DIAG_ETW_PROVIDER);
            for (int id : enabledIds)
            {
                TraceConsumer::EnableTracingByEventId(id);
            }
            TraceConsumer::BeginCountingForCurrentProcess();

            injectInput();
            TestServices::WindowHelper->WaitForIdle();

            traceSession.Stop();

            for (int id : tracedIds)
            {
                VERIFY_NO_THROW(TraceConsumer::VerifyEventTraced(id));
            }
            for (int id : absentIds)
            {
                VERIFY_NO_THROW(TraceConsumer::VerifyEventTraced(id, 0u));
            }
        }

        struct PointerObservations
        {
            // Compared only, never dereferenced; the test keeps both elements alive while handlers are attached.
            IUnknown* targetIdentity = nullptr;
            IUnknown* hitElementIdentity = nullptr;

            std::atomic<int> entered{ 0 };
            std::atomic<int> moved{ 0 };
            std::atomic<int> pressed{ 0 };
            std::atomic<int> released{ 0 };
            std::atomic<int> captureLost{ 0 };
            std::atomic<int> exited{ 0 };
            std::atomic<int> wheelChanged{ 0 };
            std::atomic<int> tapped{ 0 };
            std::atomic<int> doubleTapped{ 0 };
            std::atomic<int> rightTapped{ 0 };

            std::atomic<int> nonMouseArgs{ 0 };
            std::atomic<int> wrongSender{ 0 };
            std::atomic<int> wrongOriginalSource{ 0 };
            std::atomic<int> failedCaptures{ 0 };

            std::shared_ptr<Event> enteredEvent = std::make_shared<Event>();
            std::shared_ptr<Event> movedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> captureLostEvent = std::make_shared<Event>();
            std::shared_ptr<Event> exitedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> wheelChangedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> tappedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> doubleTappedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> rightTappedEvent = std::make_shared<Event>();

            void ResetCounts()
            {
                for (auto* counter : { &entered, &moved, &pressed, &released, &captureLost, &exited, &wheelChanged, &tapped,
                    &doubleTapped, &rightTapped, &nonMouseArgs, &wrongSender, &wrongOriginalSource, &failedCaptures })
                {
                    *counter = 0;
                }
                for (const auto& waitEvent : { enteredEvent, movedEvent, captureLostEvent, exitedEvent, wheelChangedEvent, tappedEvent,
                    doubleTappedEvent, rightTappedEvent })
                {
                    waitEvent->Reset();
                }
            }

            void Log(const wchar_t* phaseName)
            {
                LOG_OUTPUT(L"%s handlers: entered=%d moved=%d pressed=%d released=%d captureLost=%d exited=%d wheel=%d tapped=%d doubleTapped=%d rightTapped=%d",
                    phaseName, entered.load(), moved.load(), pressed.load(), released.load(), captureLost.load(), exited.load(),
                    wheelChanged.load(), tapped.load(), doubleTapped.load(), rightTapped.load());
                LOG_OUTPUT(L"%s args: nonMouse=%d wrongSender=%d wrongOriginalSource=%d failedCaptures=%d",
                    phaseName, nonMouseArgs.load(), wrongSender.load(), wrongOriginalSource.load(), failedCaptures.load());
            }

            void VerifyArgsMatchedTheInjectedMouseInput()
            {
                VERIFY_ARE_EQUAL(0, nonMouseArgs.load());
                VERIFY_ARE_EQUAL(0, wrongSender.load());
                VERIFY_ARE_EQUAL(0, wrongOriginalSource.load());
                VERIFY_ARE_EQUAL(0, failedCaptures.load());
            }

            void CheckSender(Platform::Object^ sender)
            {
                if (IdentityOf(sender) != targetIdentity)
                {
                    ++wrongSender;
                }
            }

            // While the target holds pointer capture, events can be raised with the target itself as their source, so
            // those handlers also accept the target. Otherwise the source must be the hit-tested child.
            void CheckOriginalSource(Platform::Object^ originalSource, bool allowTarget)
            {
                auto sourceIdentity = IdentityOf(originalSource);
                if (sourceIdentity != hitElementIdentity && !(allowTarget && sourceIdentity == targetIdentity))
                {
                    ++wrongOriginalSource;
                }
            }

            void CheckPointerArgs(Platform::Object^ sender, PointerRoutedEventArgs^ args)
            {
                CheckSender(sender);
                if (args->Pointer == nullptr || !IsMouse(args->Pointer->PointerDeviceType))
                {
                    ++nonMouseArgs;
                }
            }
        };

        struct ManipulationObservations
        {
            // Compared only, never dereferenced; the test keeps both elements alive while handlers are attached.
            IUnknown* targetIdentity = nullptr;
            IUnknown* containerIdentity = nullptr;

            std::atomic<int> pressed{ 0 };
            std::atomic<int> tapped{ 0 };
            std::atomic<int> starting{ 0 };
            std::atomic<int> started{ 0 };
            std::atomic<int> delta{ 0 };
            std::atomic<int> inertiaStarting{ 0 };
            std::atomic<int> completed{ 0 };

            std::atomic<int> wrongMode{ 0 };
            std::atomic<int> wrongSender{ 0 };
            std::atomic<int> wrongContainer{ 0 };
            std::atomic<int> nonMouseArgs{ 0 };
            std::atomic<int> inertialEvents{ 0 };
            std::atomic<int> outOfOrderEvents{ 0 };
            std::atomic<bool> completedTranslatedRightAndDown{ false };

            std::shared_ptr<Event> tappedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> completedEvent = std::make_shared<Event>();

            void ResetCounts()
            {
                for (auto* counter : { &pressed, &tapped, &starting, &started, &delta, &inertiaStarting, &completed, &wrongMode,
                    &wrongSender, &wrongContainer, &nonMouseArgs, &inertialEvents, &outOfOrderEvents })
                {
                    *counter = 0;
                }
                completedTranslatedRightAndDown = false;
                tappedEvent->Reset();
                completedEvent->Reset();
            }

            void Log(const wchar_t* phaseName)
            {
                LOG_OUTPUT(L"%s handlers: pressed=%d tapped=%d starting=%d started=%d delta=%d inertiaStarting=%d completed=%d",
                    phaseName, pressed.load(), tapped.load(), starting.load(), started.load(), delta.load(), inertiaStarting.load(),
                    completed.load());
                LOG_OUTPUT(L"%s args: wrongMode=%d wrongSender=%d wrongContainer=%d nonMouse=%d inertial=%d outOfOrder=%d translatedRightAndDown=%d",
                    phaseName, wrongMode.load(), wrongSender.load(), wrongContainer.load(), nonMouseArgs.load(), inertialEvents.load(),
                    outOfOrderEvents.load(), completedTranslatedRightAndDown.load() ? 1 : 0);
            }

            void CheckSenderAndContainer(Platform::Object^ sender, UIElement^ container)
            {
                if (IdentityOf(sender) != targetIdentity)
                {
                    ++wrongSender;
                }
                if (IdentityOf(container) != containerIdentity)
                {
                    ++wrongContainer;
                }
            }
        };
    }

    bool EventManagerCoverageInputTraceTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool EventManagerCoverageInputTraceTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //------------------------------------------------------------------------
    // Test case: Move, click, scroll, right-click, double-click and leave a
    // focusable element with the mouse. Each phase runs in its own trace
    // session; the XAML handlers prove that the input was delivered as mouse
    // input, and the traces must contain the Begin and End events of exactly
    // the routed events that the phase raised.
    //------------------------------------------------------------------------
    void EventManagerCoverageInputTraceTests::PointerAndGestureInputEventsAreTracedWhenProviderEnabled()
    {
        TestCleanupWrapper cleanup;
        RestoreHostForegroundNoThrow();

        auto observations = std::make_shared<PointerObservations>();
        auto warmUpTappedEvent = std::make_shared<Event>();
        auto targetLoadedEvent = std::make_shared<Event>();

        Border^ warmUp = nullptr;
        ContentControl^ target = nullptr;
        Border^ hitElement = nullptr;

        auto warmUpTappedRegistration = CreateSafeEventRegistration(UIElement, Tapped);
        auto loadedRegistration = CreateSafeEventRegistration(FrameworkElement, Loaded);
        auto enteredRegistration = CreateSafeEventRegistration(UIElement, PointerEntered);
        auto movedRegistration = CreateSafeEventRegistration(UIElement, PointerMoved);
        auto pressedRegistration = CreateSafeEventRegistration(UIElement, PointerPressed);
        auto releasedRegistration = CreateSafeEventRegistration(UIElement, PointerReleased);
        auto captureLostRegistration = CreateSafeEventRegistration(UIElement, PointerCaptureLost);
        auto exitedRegistration = CreateSafeEventRegistration(UIElement, PointerExited);
        auto wheelChangedRegistration = CreateSafeEventRegistration(UIElement, PointerWheelChanged);
        auto tappedRegistration = CreateSafeEventRegistration(UIElement, Tapped);
        auto doubleTappedRegistration = CreateSafeEventRegistration(UIElement, DoubleTapped);
        auto rightTappedRegistration = CreateSafeEventRegistration(UIElement, RightTapped);

        RunOnUIThread([&]()
        {
            auto root = ref new Grid();
            root->Background = ref new SolidColorBrush(Microsoft::UI::Colors::White);

            auto panel = ref new StackPanel();
            panel->Orientation = Orientation::Horizontal;
            panel->Spacing = 80;
            panel->HorizontalAlignment = HorizontalAlignment::Center;
            panel->VerticalAlignment = VerticalAlignment::Center;
            root->Children->Append(panel);

            warmUp = ref new Border();
            warmUp->Width = 100;
            warmUp->Height = 100;
            warmUp->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Gray);
            panel->Children->Append(warmUp);

            // A focusable target, because a mouse right-click raises RightTapped on the focused element.
            hitElement = ref new Border();
            hitElement->Width = 160;
            hitElement->Height = 120;
            hitElement->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            target = ref new ContentControl();
            target->IsTabStop = true;
            target->Content = hitElement;
            panel->Children->Append(target);

            observations->targetIdentity = IdentityOf(target);
            observations->hitElementIdentity = IdentityOf(hitElement);

            warmUpTappedRegistration.Attach(warmUp, ref new TappedEventHandler(
                [warmUpTappedEvent](Platform::Object^, TappedRoutedEventArgs^)
            {
                warmUpTappedEvent->Set();
            }));
            loadedRegistration.Attach(target, ref new RoutedEventHandler(
                [targetLoadedEvent](Platform::Object^, RoutedEventArgs^)
            {
                targetLoadedEvent->Set();
            }));

            TestServices::WindowHelper->WindowContent = root;
        });
        targetLoadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // The first injected input after a XAML reset waits for a compositor round trip and sends its own dummy input,
        // so click an unrelated element first, before any handler or trace session is active.
        TestServices::InputHelper->LeftMouseClick(warmUp);
        warmUpTappedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            enteredRegistration.Attach(target, ref new PointerEventHandler(
                [observations](Platform::Object^ sender, PointerRoutedEventArgs^ args)
            {
                observations->CheckPointerArgs(sender, args);
                ++observations->entered;
                observations->enteredEvent->Set();
            }));
            movedRegistration.Attach(target, ref new PointerEventHandler(
                [observations](Platform::Object^ sender, PointerRoutedEventArgs^ args)
            {
                observations->CheckPointerArgs(sender, args);
                ++observations->moved;
                observations->movedEvent->Set();
            }));
            pressedRegistration.Attach(target, ref new PointerEventHandler(
                [observations](Platform::Object^ sender, PointerRoutedEventArgs^ args)
            {
                observations->CheckPointerArgs(sender, args);
                observations->CheckOriginalSource(args->OriginalSource, false /*allowTarget*/);
                ++observations->pressed;
                auto element = dynamic_cast<UIElement^>(sender);
                if (element == nullptr || !element->CapturePointer(args->Pointer))
                {
                    ++observations->failedCaptures;
                }
            }));
            releasedRegistration.Attach(target, ref new PointerEventHandler(
                [observations](Platform::Object^ sender, PointerRoutedEventArgs^ args)
            {
                observations->CheckPointerArgs(sender, args);
                observations->CheckOriginalSource(args->OriginalSource, true /*allowTarget*/);
                ++observations->released;
            }));
            captureLostRegistration.Attach(target, ref new PointerEventHandler(
                [observations](Platform::Object^ sender, PointerRoutedEventArgs^ args)
            {
                observations->CheckPointerArgs(sender, args);
                ++observations->captureLost;
                observations->captureLostEvent->Set();
            }));
            exitedRegistration.Attach(target, ref new PointerEventHandler(
                [observations](Platform::Object^ sender, PointerRoutedEventArgs^ args)
            {
                observations->CheckPointerArgs(sender, args);
                ++observations->exited;
                observations->exitedEvent->Set();
            }));
            wheelChangedRegistration.Attach(target, ref new PointerEventHandler(
                [observations](Platform::Object^ sender, PointerRoutedEventArgs^ args)
            {
                observations->CheckPointerArgs(sender, args);
                observations->CheckOriginalSource(args->OriginalSource, false /*allowTarget*/);
                ++observations->wheelChanged;
                observations->wheelChangedEvent->Set();
            }));
            tappedRegistration.Attach(target, ref new TappedEventHandler(
                [observations](Platform::Object^ sender, TappedRoutedEventArgs^ args)
            {
                observations->CheckSender(sender);
                if (!IsMouse(args->PointerDeviceType)) { ++observations->nonMouseArgs; }
                observations->CheckOriginalSource(args->OriginalSource, true /*allowTarget*/);
                ++observations->tapped;
                observations->tappedEvent->Set();
            }));
            doubleTappedRegistration.Attach(target, ref new DoubleTappedEventHandler(
                [observations](Platform::Object^ sender, DoubleTappedRoutedEventArgs^ args)
            {
                observations->CheckSender(sender);
                if (!IsMouse(args->PointerDeviceType)) { ++observations->nonMouseArgs; }
                observations->CheckOriginalSource(args->OriginalSource, true /*allowTarget*/);
                ++observations->doubleTapped;
                observations->doubleTappedEvent->Set();
            }));
            // A mouse right-click can be raised from the context-menu path with the focused element as its source, so
            // the original source isn't checked here.
            rightTappedRegistration.Attach(target, ref new RightTappedEventHandler(
                [observations](Platform::Object^ sender, RightTappedRoutedEventArgs^ args)
            {
                observations->CheckSender(sender);
                if (!IsMouse(args->PointerDeviceType)) { ++observations->nonMouseArgs; }
                ++observations->rightTapped;
                observations->rightTappedEvent->Set();
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        const std::vector<int> enabledIds = {
            PointerEnteredBegin_value, PointerEnteredEnd_value, PointerMovedBegin_value, PointerMovedEnd_value,
            PointerPressedBegin_value, PointerPressedEnd_value, PointerReleasedBegin_value, PointerReleasedEnd_value,
            PointerCaptureLostBegin_value, PointerCaptureLostEnd_value, PointerExitedBegin_value, PointerExitedEnd_value,
            PointerCanceledBegin_value, PointerCanceledEnd_value, PointerWheelChangedBegin_value, PointerWheelChangedEnd_value,
            TappedBegin_value, TappedEnd_value, DoubleTappedBegin_value, DoubleTappedEnd_value,
            RightTappedBegin_value, RightTappedEnd_value };
        const std::vector<int> pressedIds = { PointerPressedBegin_value, PointerPressedEnd_value };
        const std::vector<int> releasedIds = { PointerReleasedBegin_value, PointerReleasedEnd_value };
        const std::vector<int> captureLostIds = { PointerCaptureLostBegin_value, PointerCaptureLostEnd_value };
        const std::vector<int> canceledIds = { PointerCanceledBegin_value, PointerCanceledEnd_value };
        const std::vector<int> wheelIds = { PointerWheelChangedBegin_value, PointerWheelChangedEnd_value };
        const std::vector<int> tappedIds = { TappedBegin_value, TappedEnd_value };
        const std::vector<int> doubleTappedIds = { DoubleTappedBegin_value, DoubleTappedEnd_value };
        const std::vector<int> rightTappedIds = { RightTappedBegin_value, RightTappedEnd_value };

        // Phase 1: hovering raises PointerEntered and PointerMoved only.
        observations->ResetCounts();
        RunTracedInputPhase(L"MoveIntoTarget", enabledIds,
            { PointerEnteredBegin_value, PointerEnteredEnd_value, PointerMovedBegin_value, PointerMovedEnd_value },
            Concat({ pressedIds, releasedIds, captureLostIds, canceledIds, wheelIds, tappedIds, doubleTappedIds, rightTappedIds }),
            [&]()
        {
            TestServices::InputHelper->MoveMouse(target);
            observations->enteredEvent->WaitForDefault();
            TestServices::InputHelper->MoveMouse(target, 10, 10);
            observations->movedEvent->WaitForDefault();
        });
        observations->Log(L"MoveIntoTarget");
        VERIFY_ARE_EQUAL(1, observations->entered.load());
        // The number of moves depends on how the input helper moves the mouse, so only "at least one" is asserted.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(observations->moved.load(), 1);
        VERIFY_ARE_EQUAL(0, observations->pressed.load());
        VERIFY_ARE_EQUAL(0, observations->released.load());
        VERIFY_ARE_EQUAL(0, observations->captureLost.load());
        VERIFY_ARE_EQUAL(0, observations->wheelChanged.load());
        VERIFY_ARE_EQUAL(0, observations->tapped.load());
        VERIFY_ARE_EQUAL(0, observations->doubleTapped.load());
        VERIFY_ARE_EQUAL(0, observations->rightTapped.load());
        VERIFY_ARE_EQUAL(0, observations->exited.load());
        observations->VerifyArgsMatchedTheInjectedMouseInput();

        // Phase 2: a left click that captures the pointer on press raises Pressed, Released, CaptureLost and Tapped.
        observations->ResetCounts();
        RunTracedInputPhase(L"LeftClickWithCapture", enabledIds,
            Concat({ pressedIds, releasedIds, captureLostIds, tappedIds }),
            Concat({ canceledIds, wheelIds, doubleTappedIds, rightTappedIds }),
            [&]()
        {
            TestServices::InputHelper->LeftMouseClick(target);
            observations->captureLostEvent->WaitForDefault();
            observations->tappedEvent->WaitForDefault();
        });
        observations->Log(L"LeftClickWithCapture");
        VERIFY_ARE_EQUAL(1, observations->pressed.load());
        VERIFY_ARE_EQUAL(1, observations->released.load());
        VERIFY_ARE_EQUAL(1, observations->captureLost.load());
        VERIFY_ARE_EQUAL(1, observations->tapped.load());
        VERIFY_ARE_EQUAL(0, observations->doubleTapped.load());
        VERIFY_ARE_EQUAL(0, observations->rightTapped.load());
        VERIFY_ARE_EQUAL(0, observations->wheelChanged.load());
        VERIFY_ARE_EQUAL(0, observations->entered.load(), L"The pointer is already over the target.");
        VERIFY_ARE_EQUAL(0, observations->exited.load(), L"The pointer stays over the target.");
        observations->VerifyArgsMatchedTheInjectedMouseInput();

        // Phase 3: a wheel click raises PointerWheelChanged and no button or gesture events.
        observations->ResetCounts();
        RunTracedInputPhase(L"MouseWheel", enabledIds,
            wheelIds,
            Concat({ pressedIds, releasedIds, captureLostIds, canceledIds, tappedIds, doubleTappedIds, rightTappedIds }),
            [&]()
        {
            TestServices::InputHelper->ScrollMouseWheel(target, 1);
            observations->wheelChangedEvent->WaitForDefault();
        });
        observations->Log(L"MouseWheel");
        VERIFY_ARE_EQUAL(1, observations->wheelChanged.load(), L"One wheel notch should raise one PointerWheelChanged.");
        VERIFY_ARE_EQUAL(0, observations->pressed.load());
        VERIFY_ARE_EQUAL(0, observations->released.load());
        VERIFY_ARE_EQUAL(0, observations->captureLost.load());
        VERIFY_ARE_EQUAL(0, observations->tapped.load());
        VERIFY_ARE_EQUAL(0, observations->doubleTapped.load());
        VERIFY_ARE_EQUAL(0, observations->rightTapped.load());
        VERIFY_ARE_EQUAL(0, observations->entered.load());
        VERIFY_ARE_EQUAL(0, observations->exited.load());
        observations->VerifyArgsMatchedTheInjectedMouseInput();

        // Phase 4: a right click on the focused target raises RightTapped (with the device reported as mouse).
        FocusTestHelper::EnsureFocus(target, FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        observations->ResetCounts();
        RunTracedInputPhase(L"RightClick", enabledIds,
            Concat({ pressedIds, releasedIds, rightTappedIds }),
            Concat({ canceledIds, wheelIds, doubleTappedIds }),
            [&]()
        {
            TestServices::InputHelper->ClickMouseButton(MouseButton::Right, target);
            observations->rightTappedEvent->WaitForDefault();
        });
        observations->Log(L"RightClick");
        VERIFY_ARE_EQUAL(1, observations->rightTapped.load(), L"One right click should raise one RightTapped.");
        VERIFY_ARE_EQUAL(1, observations->pressed.load());
        VERIFY_ARE_EQUAL(1, observations->released.load());
        // The PointerPressed handler captures the pointer for every button, so the release ends that capture.
        VERIFY_ARE_EQUAL(1, observations->captureLost.load());
        VERIFY_ARE_EQUAL(0, observations->tapped.load(), L"A right click is not a tap.");
        VERIFY_ARE_EQUAL(0, observations->doubleTapped.load());
        VERIFY_ARE_EQUAL(0, observations->wheelChanged.load());
        observations->VerifyArgsMatchedTheInjectedMouseInput();

        // Phase 5: two quick left clicks at one point raise Tapped once and then DoubleTapped. The point is offset from
        // the earlier clicks, so neither click can pair with them.
        observations->ResetCounts();
        RunTracedInputPhase(L"DoubleClick", enabledIds,
            Concat({ pressedIds, releasedIds, tappedIds, doubleTappedIds }),
            Concat({ canceledIds, wheelIds, rightTappedIds }),
            [&]()
        {
            auto releaseGuard = ReleaseLeftMouseButtonOnExit(target, 15, 15);
            TestServices::InputHelper->MouseButtonDown(target, 15, 15, MouseButton::Left);
            TestServices::InputHelper->MouseButtonUp(target, 15, 15, MouseButton::Left);
            TestServices::InputHelper->MouseButtonDown(target, 15, 15, MouseButton::Left);
            TestServices::InputHelper->MouseButtonUp(target, 15, 15, MouseButton::Left);
            releaseGuard.release();
            observations->doubleTappedEvent->WaitForDefault();
        });
        observations->Log(L"DoubleClick");
        VERIFY_ARE_EQUAL(1, observations->doubleTapped.load());
        VERIFY_ARE_EQUAL(1, observations->tapped.load());
        VERIFY_ARE_EQUAL(2, observations->pressed.load());
        VERIFY_ARE_EQUAL(2, observations->released.load());
        VERIFY_ARE_EQUAL(2, observations->captureLost.load(), L"Each release ends the capture taken on its press.");
        VERIFY_ARE_EQUAL(0, observations->rightTapped.load());
        VERIFY_ARE_EQUAL(0, observations->wheelChanged.load());
        observations->VerifyArgsMatchedTheInjectedMouseInput();

        // Phase 6: leaving the target raises PointerExited and no button or gesture events.
        observations->ResetCounts();
        RunTracedInputPhase(L"MoveOutOfTarget", enabledIds,
            { PointerExitedBegin_value, PointerExitedEnd_value },
            Concat({ pressedIds, releasedIds, canceledIds, wheelIds, tappedIds, doubleTappedIds, rightTappedIds }),
            [&]()
        {
            TestServices::InputHelper->MoveMouse(warmUp);
            observations->exitedEvent->WaitForDefault();
        });
        observations->Log(L"MoveOutOfTarget");
        VERIFY_ARE_EQUAL(1, observations->exited.load());
        VERIFY_ARE_EQUAL(0, observations->entered.load());
        VERIFY_ARE_EQUAL(0, observations->moved.load(), L"The pointer is no longer over the target.");
        VERIFY_ARE_EQUAL(0, observations->pressed.load());
        VERIFY_ARE_EQUAL(0, observations->released.load());
        VERIFY_ARE_EQUAL(0, observations->captureLost.load());
        VERIFY_ARE_EQUAL(0, observations->tapped.load());
        observations->VerifyArgsMatchedTheInjectedMouseInput();

        RunOnUIThread([&]()
        {
            warmUp = nullptr;
            target = nullptr;
            hitElement = nullptr;
        });
    }

    //------------------------------------------------------------------------
    // Test case: Click and then drag an element whose ManipulationMode is
    // TranslateX | TranslateY with the mouse. The click must not trace
    // ManipulationStarted or ManipulationDelta. The drag must raise
    // Starting, Started, Delta and Completed in order, without inertia and
    // with the container chosen in ManipulationStarting, and must trace the
    // Begin and End events of each.
    //------------------------------------------------------------------------
    void EventManagerCoverageInputTraceTests::ManipulationInputEventsAreTracedWhenProviderEnabled()
    {
        TestCleanupWrapper cleanup;
        RestoreHostForegroundNoThrow();

        const auto expectedMode = ManipulationModes::TranslateX | ManipulationModes::TranslateY;
        auto observations = std::make_shared<ManipulationObservations>();
        auto warmUpTappedEvent = std::make_shared<Event>();
        auto targetLoadedEvent = std::make_shared<Event>();

        Border^ warmUp = nullptr;
        Canvas^ container = nullptr;
        Border^ target = nullptr;

        auto warmUpTappedRegistration = CreateSafeEventRegistration(UIElement, Tapped);
        auto loadedRegistration = CreateSafeEventRegistration(FrameworkElement, Loaded);
        auto pressedRegistration = CreateSafeEventRegistration(UIElement, PointerPressed);
        auto tappedRegistration = CreateSafeEventRegistration(UIElement, Tapped);
        auto startingRegistration = CreateSafeEventRegistration(UIElement, ManipulationStarting);
        auto startedRegistration = CreateSafeEventRegistration(UIElement, ManipulationStarted);
        auto deltaRegistration = CreateSafeEventRegistration(UIElement, ManipulationDelta);
        auto inertiaStartingRegistration = CreateSafeEventRegistration(UIElement, ManipulationInertiaStarting);
        auto completedRegistration = CreateSafeEventRegistration(UIElement, ManipulationCompleted);

        RunOnUIThread([&]()
        {
            auto root = ref new Grid();
            root->Background = ref new SolidColorBrush(Microsoft::UI::Colors::White);

            auto panel = ref new StackPanel();
            panel->Orientation = Orientation::Horizontal;
            panel->Spacing = 60;
            panel->HorizontalAlignment = HorizontalAlignment::Center;
            panel->VerticalAlignment = VerticalAlignment::Center;
            root->Children->Append(panel);

            warmUp = ref new Border();
            warmUp->Width = 100;
            warmUp->Height = 100;
            warmUp->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Gray);
            panel->Children->Append(warmUp);

            container = ref new Canvas();
            container->Width = 280;
            container->Height = 240;
            container->Background = ref new SolidColorBrush(Microsoft::UI::Colors::LightBlue);
            panel->Children->Append(container);

            target = ref new Border();
            target->Width = 120;
            target->Height = 120;
            target->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
            target->ManipulationMode = expectedMode;
            Canvas::SetLeft(target, 80);
            Canvas::SetTop(target, 60);
            container->Children->Append(target);

            observations->targetIdentity = IdentityOf(target);
            observations->containerIdentity = IdentityOf(container);

            warmUpTappedRegistration.Attach(warmUp, ref new TappedEventHandler(
                [warmUpTappedEvent](Platform::Object^, TappedRoutedEventArgs^)
            {
                warmUpTappedEvent->Set();
            }));
            loadedRegistration.Attach(target, ref new RoutedEventHandler(
                [targetLoadedEvent](Platform::Object^, RoutedEventArgs^)
            {
                targetLoadedEvent->Set();
            }));

            TestServices::WindowHelper->WindowContent = root;
        });
        targetLoadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Same input warm-up as the pointer test: the first injection after a XAML reset sends its own dummy input.
        TestServices::InputHelper->LeftMouseClick(warmUp);
        warmUpTappedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            pressedRegistration.Attach(target, ref new PointerEventHandler(
                [observations](Platform::Object^, PointerRoutedEventArgs^ args)
            {
                if (args->Pointer == nullptr || !IsMouse(args->Pointer->PointerDeviceType)) { ++observations->nonMouseArgs; }
                ++observations->pressed;
            }));
            tappedRegistration.Attach(target, ref new TappedEventHandler(
                [observations](Platform::Object^, TappedRoutedEventArgs^ args)
            {
                if (!IsMouse(args->PointerDeviceType)) { ++observations->nonMouseArgs; }
                ++observations->tapped;
                observations->tappedEvent->Set();
            }));
            startingRegistration.Attach(target, ref new ManipulationStartingEventHandler(
                [observations, expectedMode](Platform::Object^ sender, ManipulationStartingRoutedEventArgs^ args)
            {
                if (IdentityOf(sender) != observations->targetIdentity) { ++observations->wrongSender; }
                if (args->Mode != expectedMode) { ++observations->wrongMode; }
                if (observations->started > 0 || observations->completed > 0) { ++observations->outOfOrderEvents; }
                ++observations->starting;
                // The later manipulation events must report the container chosen here.
                auto element = dynamic_cast<FrameworkElement^>(sender);
                if (element != nullptr)
                {
                    auto parent = dynamic_cast<UIElement^>(element->Parent);
                    if (parent != nullptr)
                    {
                        args->Container = parent;
                    }
                }
            }));
            startedRegistration.Attach(target, ref new ManipulationStartedEventHandler(
                [observations](Platform::Object^ sender, ManipulationStartedRoutedEventArgs^ args)
            {
                observations->CheckSenderAndContainer(sender, args->Container);
                if (!IsMouse(args->PointerDeviceType)) { ++observations->nonMouseArgs; }
                if (observations->starting != 1 || observations->started > 0 || observations->delta > 0 || observations->completed > 0)
                {
                    ++observations->outOfOrderEvents;
                }
                ++observations->started;
            }));
            deltaRegistration.Attach(target, ref new ManipulationDeltaEventHandler(
                [observations](Platform::Object^ sender, ManipulationDeltaRoutedEventArgs^ args)
            {
                observations->CheckSenderAndContainer(sender, args->Container);
                if (!IsMouse(args->PointerDeviceType)) { ++observations->nonMouseArgs; }
                if (args->IsInertial) { ++observations->inertialEvents; }
                if (observations->started != 1 || observations->completed > 0) { ++observations->outOfOrderEvents; }
                ++observations->delta;
            }));
            inertiaStartingRegistration.Attach(target, ref new ManipulationInertiaStartingEventHandler(
                [observations](Platform::Object^, ManipulationInertiaStartingRoutedEventArgs^)
            {
                ++observations->inertiaStarting;
            }));
            completedRegistration.Attach(target, ref new ManipulationCompletedEventHandler(
                [observations](Platform::Object^ sender, ManipulationCompletedRoutedEventArgs^ args)
            {
                observations->CheckSenderAndContainer(sender, args->Container);
                if (!IsMouse(args->PointerDeviceType)) { ++observations->nonMouseArgs; }
                if (args->IsInertial) { ++observations->inertialEvents; }
                if (observations->started != 1 || observations->delta < 1 || observations->completed > 0) { ++observations->outOfOrderEvents; }
                LOG_OUTPUT(L"ManipulationCompleted: cumulative translation (%f, %f), IsInertial=%d",
                    args->Cumulative.Translation.X, args->Cumulative.Translation.Y, args->IsInertial ? 1 : 0);
                observations->completedTranslatedRightAndDown = args->Cumulative.Translation.X > 0 && args->Cumulative.Translation.Y > 0;
                ++observations->completed;
                observations->completedEvent->Set();
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        const std::vector<int> startingIds = { ManipulationStartingBegin_value, ManipulationStartingEnd_value };
        const std::vector<int> startedIds = { ManipulationStartedBegin_value, ManipulationStartedEnd_value };
        const std::vector<int> deltaIds = { ManipulationDeltaBegin_value, ManipulationDeltaEnd_value };
        const std::vector<int> completedIds = { ManipulationCompletedBegin_value, ManipulationCompletedEnd_value };
        const std::vector<int> pressedIds = { PointerPressedBegin_value, PointerPressedEnd_value };
        const std::vector<int> tappedIds = { TappedBegin_value, TappedEnd_value };
        const std::vector<int> doubleTappedIds = { DoubleTappedBegin_value, DoubleTappedEnd_value };
        const std::vector<int> rightTappedIds = { RightTappedBegin_value, RightTappedEnd_value };
        const std::vector<int> inertiaStartingIds = { ManipulationInertiaStartingBegin_value, ManipulationInertiaStartingEnd_value };
        const std::vector<int> enabledIds = Concat({ startingIds, startedIds, deltaIds, completedIds, pressedIds, tappedIds,
            doubleTappedIds, rightTappedIds, inertiaStartingIds });

        // Phase 1: a click without movement is a tap, not a manipulation.
        observations->ResetCounts();
        RunTracedInputPhase(L"ClickWithoutMovement", enabledIds,
            Concat({ pressedIds, tappedIds }),
            Concat({ startedIds, deltaIds, doubleTappedIds, rightTappedIds, inertiaStartingIds }),
            [&]()
        {
            TestServices::InputHelper->LeftMouseClick(target);
            observations->tappedEvent->WaitForDefault();
        });
        observations->Log(L"ClickWithoutMovement");
        VERIFY_ARE_EQUAL(1, observations->pressed.load());
        VERIFY_ARE_EQUAL(1, observations->tapped.load());
        // ManipulationStarting is raised when the press is first seen, before it is known whether the input moves.
        VERIFY_ARE_EQUAL(1, observations->starting.load());
        VERIFY_ARE_EQUAL(0, observations->started.load());
        VERIFY_ARE_EQUAL(0, observations->delta.load());
        VERIFY_ARE_EQUAL(0, observations->inertiaStarting.load());
        VERIFY_ARE_EQUAL(0, observations->completed.load());
        VERIFY_ARE_EQUAL(0, observations->wrongMode.load());
        VERIFY_ARE_EQUAL(0, observations->wrongSender.load());
        VERIFY_ARE_EQUAL(0, observations->nonMouseArgs.load());

        // Phase 2: a drag down and to the right. It starts away from the clicked point, so it can't pair with the click.
        observations->ResetCounts();
        RunTracedInputPhase(L"MouseDrag", enabledIds,
            Concat({ startingIds, startedIds, deltaIds, completedIds, pressedIds }),
            // The mode has no inertia flag, so the drag must neither raise nor trace ManipulationInertiaStarting.
            Concat({ tappedIds, doubleTappedIds, rightTappedIds, inertiaStartingIds }),
            [&]()
        {
            auto releaseGuard = ReleaseLeftMouseButtonOnExit(target, 20, 20);
            TestServices::InputHelper->MouseButtonDown(target, -20, -20, MouseButton::Left);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->MoveMouse(target, 0, 0);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->MoveMouse(target, 20, 20);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->MouseButtonUp(target, 20, 20, MouseButton::Left);
            releaseGuard.release();
            observations->completedEvent->WaitForDefault();
        });
        observations->Log(L"MouseDrag");
        VERIFY_ARE_EQUAL(1, observations->pressed.load());
        VERIFY_ARE_EQUAL(0, observations->tapped.load());
        VERIFY_ARE_EQUAL(1, observations->starting.load());
        VERIFY_ARE_EQUAL(1, observations->started.load());
        VERIFY_IS_GREATER_THAN_OR_EQUAL(observations->delta.load(), 1);
        VERIFY_ARE_EQUAL(1, observations->completed.load());
        // The mode has no inertia flag, so a mouse release ends the manipulation without inertia.
        VERIFY_ARE_EQUAL(0, observations->inertiaStarting.load());
        VERIFY_ARE_EQUAL(0, observations->inertialEvents.load());
        VERIFY_ARE_EQUAL(0, observations->wrongMode.load());
        VERIFY_ARE_EQUAL(0, observations->wrongSender.load());
        VERIFY_ARE_EQUAL(0, observations->wrongContainer.load());
        VERIFY_ARE_EQUAL(0, observations->nonMouseArgs.load());
        VERIFY_ARE_EQUAL(0, observations->outOfOrderEvents.load());
        VERIFY_IS_TRUE(observations->completedTranslatedRightAndDown.load());

        RunOnUIThread([&]()
        {
            warmUp = nullptr;
            container = nullptr;
            target = nullptr;
        });
    }

} } } } } } }
