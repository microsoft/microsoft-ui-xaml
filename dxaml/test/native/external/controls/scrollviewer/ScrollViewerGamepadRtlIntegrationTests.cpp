// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerGamepadRtlIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include "KeyboardInjectionOverride.h"
#include <ScrollingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        // Last KeyDown seen by the parent Grid (handled events too); UI thread only.
        struct KeyDownLog
        {
            bool handled = false;
            std::shared_ptr<Event> event = std::make_shared<Event>();
        };

        struct Scene
        {
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        };

        // A focused IsTabStop ScrollViewer (300x200) inside a Grid, over non-focusable content.
        Scene LoadFocusedScrollViewer(const wchar_t* scrollViewerAttributes, const wchar_t* contentSize)
        {
            EnsureForegroundWindow();
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
            std::wstring markup =
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"<ScrollViewer Width='300' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' IsTabStop='True' ";
            markup.append(scrollViewerAttributes).append(L"><Rectangle Fill='SteelBlue' ").append(contentSize).append(L"/></ScrollViewer></Grid>");

            Scene scene;
            scene.root = LoadContent<xaml_controls::Grid>(ref new Platform::String(markup.c_str()));
            if (!scene.root)
            {
                return scene;
            }
            RunOnUIThread([&]()
            {
                scene.scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(scene.root->Children->GetAt(0));
                if (scene.scrollViewer)
                {
                    scene.scrollViewer->Focus(xaml::FocusState::Keyboard);
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            if (!scene.scrollViewer)
            {
                return scene;
            }
            bool focused = false;
            RunOnUIThread([&]()
            {
                focused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(scene.root->XamlRoot), scene.scrollViewer);
            });
            VERIFY_IS_TRUE(focused);
            return scene;
        }

        // Reads the view until two reads separated by WaitForIdle agree (animated scrolls can chain).
        ViewState SettledView(xaml_controls::ScrollViewer^ scrollViewer)
        {
            ViewState previous = ReadView(scrollViewer);
            for (int i = 0; i < 20; i++)
            {
                TestServices::WindowHelper->WaitForIdle();
                ::Sleep(100);
                const ViewState current = ReadView(scrollViewer);
                if (current.horizontalOffset == previous.horizontalOffset && current.verticalOffset == previous.verticalOffset)
                {
                    return current;
                }
                previous = current;
            }
            return previous;
        }
    }

    bool ScrollViewerGamepadRtlIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerGamepadRtlIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerGamepadRtlIntegrationTests::ValidateGamepadPageNavigationInRightToLeftScrollViewer()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFocusedScrollViewer(
            L"FlowDirection='RightToLeft' HorizontalScrollBarVisibility='Visible' VerticalScrollBarVisibility='Disabled'",
            L"Width='1200' Height='200'");
        VERIFY_IS_NOT_NULL(scene.scrollViewer);
        if (!scene.scrollViewer) return;

        auto keyLog = std::make_shared<KeyDownLog>();
        auto keyDownRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyDownEvent);
        keyDownRegistration.Attach(scene.root, ref new xaml_input::KeyEventHandler([keyLog](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            keyLog->handled = args->Handled;
            keyLog->event->Set();
        }));

        auto keyboard = TestServices::KeyboardHelper;
        struct Step
        {
            const wchar_t* name;
            std::function<void()> press;
            double expectedOffset; // -1: any offset larger than the previous one
            bool expectedHandled;
        };
        // Viewport is 300 wide and 200 high, ScrollableWidth is 900. In RightToLeft, Left means larger offsets.
        const Step fromStart[] =
        {
            { L"LeftShoulder", [keyboard]() { keyboard->GamepadLeftShoulder(); }, 300.0, true },
            { L"DpadLeft", [keyboard]() { keyboard->GamepadDpadLeft(); }, 450.0, true },
            { L"RightShoulder", [keyboard]() { keyboard->GamepadRightShoulder(); }, 150.0, true },
            { L"Left", [keyboard]() { keyboard->Left(); }, -1.0, true },
        };
        const Step fromLeftEdge[] =
        {
            { L"LeftShoulder", [keyboard]() { keyboard->GamepadLeftShoulder(); }, 900.0, false },
            { L"Left", [keyboard]() { keyboard->Left(); }, 900.0, false },
            { L"RightShoulder", [keyboard]() { keyboard->GamepadRightShoulder(); }, 600.0, true },
        };

        auto runSteps = [&](const Step* steps, size_t count)
        {
            for (size_t i = 0; i < count; i++)
            {
                const double previous = ReadView(scene.scrollViewer).horizontalOffset;
                keyLog->event->Reset();
                steps[i].press();
                VERIFY_IS_TRUE(keyLog->event->WaitForNoThrow(std::chrono::milliseconds(5000)));
                const ViewState view = SettledView(scene.scrollViewer);
                bool handled = false;
                RunOnUIThread([&]() { handled = keyLog->handled; });
                LOG_OUTPUT(L"%s: offset %.1f -> %.1f, handled=%d", steps[i].name, previous, view.horizontalOffset, handled);

                if (steps[i].expectedOffset < 0)
                {
                    VERIFY_IS_GREATER_THAN(view.horizontalOffset, previous + 1.0);
                }
                else
                {
                    VERIFY_IS_LESS_THAN(std::abs(view.horizontalOffset - steps[i].expectedOffset), 0.5);
                }
                VERIFY_ARE_EQUAL(steps[i].expectedHandled, handled);
                VERIFY_ARE_EQUAL(0.0, view.verticalOffset);
            }
        };

        runSteps(fromStart, ARRAYSIZE(fromStart));
        ChangeViewAndWait(scene.scrollViewer, 900.0, nullptr, nullptr, true /*disableAnimation*/);
        runSteps(fromLeftEdge, ARRAYSIZE(fromLeftEdge));
    }

    void ScrollViewerGamepadRtlIntegrationTests::ValidateRapidGamepadPageNavigationAccumulatesFromTargetView()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadFocusedScrollViewer(L"VerticalScrollBarVisibility='Visible'", L"Width='300' Height='3000'");
        VERIFY_IS_NOT_NULL(scene.scrollViewer);
        if (!scene.scrollViewer) return;

        // First intermediate ViewChanging after each Reset: its FinalView and IsInertial (UI thread only).
        struct ViewChangingLog
        {
            bool armed = false;
            double finalVerticalOffset = -1.0;
            bool isInertial = false;
            std::shared_ptr<Event> event = std::make_shared<Event>();
        };
        auto changing = std::make_shared<ViewChangingLog>();
        auto viewChangingRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanging);
        viewChangingRegistration.Attach(scene.scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangingEventArgs^>(
            [changing](Platform::Object^, xaml_controls::ScrollViewerViewChangingEventArgs^ args)
            {
                if (changing->armed)
                {
                    changing->armed = false;
                    changing->finalVerticalOffset = args->FinalView->VerticalOffset;
                    changing->isInertial = args->IsInertial;
                    changing->event->Set();
                }
            }));
        auto arm = [&]()
        {
            changing->event->Reset();
            RunOnUIThread([&]() { changing->armed = true; });
        };
        // VerticalOffset whenever a key bubbles to the Grid, i.e. right after the ScrollViewer processed it (UI thread only).
        auto keyOffsets = std::make_shared<std::vector<double>>();
        auto keyEvent = std::make_shared<Event>();
        auto keyDownRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyDownEvent);
        auto scrollViewer = scene.scrollViewer;
        keyDownRegistration.Attach(scene.root, ref new xaml_input::KeyEventHandler([keyOffsets, keyEvent, scrollViewer](Platform::Object^, xaml_input::KeyRoutedEventArgs^)
        {
            keyOffsets->push_back(scrollViewer->VerticalOffset);
            keyEvent->Set();
        }));

        // Two page-down presses injected back to back: the second one is processed while the first animated scroll is under way.
        {
            KeyboardInjectionIgnoreEventWaitOverride noWait(KeyboardWaitKind::None);
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_GamepadRightTrigger#$u$_GamepadRightTrigger#$d$_GamepadRightTrigger#$u$_GamepadRightTrigger");
        }
        const ViewState twoPages = SettledView(scene.scrollViewer);
        std::vector<double> offsets;
        RunOnUIThread([&]() { offsets = *keyOffsets; });
        LOG_OUTPUT(L"Two rapid pages: %.1f (%d keys, second at %.1f)", twoPages.verticalOffset, static_cast<int>(offsets.size()), offsets.size() > 1 ? offsets[1] : -1.0);
        VERIFY_ARE_EQUAL(2u, offsets.size());
        // Precondition: the first page (to 200) had not completed when the second one was processed.
        VERIFY_IS_TRUE(offsets.size() > 1 && offsets[1] < 199.0);
        VERIFY_IS_LESS_THAN(std::abs(twoPages.verticalOffset - 400.0), 0.5);

        // A page-down during mouse-wheel inertia pages from the end-of-inertia offset. The key is injected without the
        // default wait-for-idle (which would also wait for the inertia to finish), so it is processed mid-inertia.
        ChangeViewAndWait(scene.scrollViewer, nullptr, 0.0, nullptr, true /*disableAnimation*/);
        TestServices::InputHelper->MoveMouse(scene.scrollViewer);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { keyOffsets->clear(); });
        keyEvent->Reset();
        arm();
        TestServices::InputHelper->ScrollMouseWheel(scene.scrollViewer, -3);
        VERIFY_IS_TRUE(changing->event->WaitForNoThrow(std::chrono::milliseconds(5000)));
        {
            KeyboardInjectionIgnoreEventWaitOverride noWait(KeyboardWaitKind::None);
            TestServices::KeyboardHelper->GamepadRightTrigger();
        }
        VERIFY_IS_TRUE(keyEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        const ViewState afterInertia = SettledView(scene.scrollViewer);
        double inertiaEnd = -1.0;
        bool isInertial = false;
        RunOnUIThread([&]() { inertiaEnd = changing->finalVerticalOffset; isInertial = changing->isInertial; offsets = *keyOffsets; });
        const double offsetAtKey = offsets.empty() ? -1.0 : offsets[0];
        LOG_OUTPUT(L"Wheel inertia end %.1f (inertial=%d), page key processed at %.1f, after page %.1f", inertiaEnd, isInertial, offsetAtKey, afterInertia.verticalOffset);
        VERIFY_IS_TRUE(isInertial);
        VERIFY_IS_GREATER_THAN(inertiaEnd, 0.0);
        VERIFY_ARE_EQUAL(1u, offsets.size());
        // Precondition: the wheel inertia had not reached its target when the page key was processed.
        VERIFY_IS_LESS_THAN(offsetAtKey, inertiaEnd - 0.5);
        VERIFY_IS_LESS_THAN(std::abs(afterInertia.verticalOffset - (inertiaEnd + 200.0)), 0.5);
        VERIFY_ARE_EQUAL(0.0, afterInertia.horizontalOffset);
    }

} } } } } }
