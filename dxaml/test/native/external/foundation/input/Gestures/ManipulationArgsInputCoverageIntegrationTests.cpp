// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ManipulationArgsInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>

#include <cmath>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace abi_input = ABI::Microsoft::UI::Xaml::Input;
namespace mui_input = ::Microsoft::UI::Input;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Gestures {

    namespace
    {
        // Injected pointer positions are rounded to whole physical pixels at both ends of the drag.
        const double c_pointerTolerance = 2.0;

        // A mouse manipulation starts only after the pointer has moved a few pixels; the translation before that point
        // is not part of the cumulative delta.
        const double c_manipulationStartThreshold = 10.0;

        uintptr_t GetIdentity(Platform::Object^ object)
        {
            wrl::ComPtr<IUnknown> identity;
            if (object == nullptr || FAILED(reinterpret_cast<IInspectable*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
            {
                return 0;
            }

            return reinterpret_cast<uintptr_t>(identity.Get());
        }

        // Releases the left mouse button over the element if the test leaves the pressed interval early. It must not
        // throw while the stack unwinds.
        auto ReleaseMouseOnExit(xaml::FrameworkElement^ element)
        {
            return wil::scope_exit([element]()
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(element, 0, 0, MouseButton::Left);
                }
                catch (...)
                {
                }
            });
        }

        struct ManipulationObservation
        {
            int startingCount = 0;
            int startedCount = 0;
            int deltaCount = 0;
            int completedCount = 0;
            float lastDeltaLinearVelocityX = 0.0f;
            uintptr_t startedContainer = 0;
            wf::Point startedPosition{};
            uintptr_t completedContainer = 0;
            mui_input::ManipulationDelta completedCumulative{};
            mui_input::ManipulationVelocities completedVelocities{};
            mui_input::PointerDeviceType completedDeviceType = mui_input::PointerDeviceType::Touch;
            bool completedIsInertial = true;
            std::shared_ptr<Event> completedEvent = std::make_shared<Event>();
        };

        // A Canvas offset inside the window, with one Rectangle that supports manipulations.
        void CreateManipulationScene(
            xaml_input::ManipulationModes mode,
            xaml_controls::Canvas^& canvas,
            xaml_shapes::Rectangle^& rectangle)
        {
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::Grid();
                root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);

                canvas = ref new xaml_controls::Canvas();
                canvas->Width = 400;
                canvas->Height = 300;
                canvas->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                canvas->VerticalAlignment = xaml::VerticalAlignment::Top;
                canvas->Margin = xaml::ThicknessHelper::FromLengths(20, 30, 0, 0);
                canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::LightGray);

                rectangle = ref new xaml_shapes::Rectangle();
                rectangle->Width = 120;
                rectangle->Height = 100;
                rectangle->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
                rectangle->ManipulationMode = mode;
                xaml_controls::Canvas::SetLeft(rectangle, 60);
                xaml_controls::Canvas::SetTop(rectangle, 40);

                canvas->Children->Append(rectangle);
                root->Children->Append(canvas);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // Presses the left mouse button on the element's center, moves right in two steps and releases.
        void DragRightWithMouse(xaml::FrameworkElement^ element, int distance)
        {
            TestServices::InputHelper->MouseButtonDown(element, 0, 0, MouseButton::Left);
            auto mouseReleaseGuard = ReleaseMouseOnExit(element);
            TestServices::WindowHelper->WaitForIdle();

            TestServices::InputHelper->MoveMouse(element, distance / 2, 0);
            TestServices::WindowHelper->WaitForIdle();
            // Release right after the last move, without pausing, so the pointer is still moving when it is released.
            TestServices::InputHelper->MoveMouse(element, distance, 0);
            TestServices::InputHelper->MouseButtonUp(element, distance, 0, MouseButton::Left);
            mouseReleaseGuard.release();
        }
    }

    bool ManipulationArgsInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ManipulationArgsInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ManipulationArgsInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ManipulationArgsInputCoverageIntegrationTests::DefaultManipulationCompletedArgsReportIdentityValues()
    {
        TestCleanupWrapper cleanup;

        xaml_input::ManipulationCompletedRoutedEventArgs^ args = nullptr;

        RunOnUIThread([&]()
        {
            args = ref new xaml_input::ManipulationCompletedRoutedEventArgs();

            // Args that were not raised for a manipulation have no container or source.
            VERIFY_IS_NULL(args->Container);
            VERIFY_IS_NULL(args->OriginalSource);
            VERIFY_IS_FALSE(args->IsInertial);

            // Without a manipulation, the cumulative delta is the identity transform.
            const auto cumulative = args->Cumulative;
            VERIFY_ARE_EQUAL(0.0f, cumulative.Translation.X);
            VERIFY_ARE_EQUAL(0.0f, cumulative.Translation.Y);
            VERIFY_ARE_EQUAL(1.0f, cumulative.Scale);
            VERIFY_ARE_EQUAL(0.0f, cumulative.Rotation);
            VERIFY_ARE_EQUAL(0.0f, cumulative.Expansion);

            // ...and nothing is moving.
            const auto velocities = args->Velocities;
            VERIFY_ARE_EQUAL(0.0f, velocities.Linear.X);
            VERIFY_ARE_EQUAL(0.0f, velocities.Linear.Y);
            VERIFY_ARE_EQUAL(0.0f, velocities.Angular);
            VERIFY_ARE_EQUAL(0.0f, velocities.Expansion);

            // Handled is writable and starts unhandled.
            VERIFY_IS_FALSE(args->Handled);
            args->Handled = true;
            VERIFY_IS_TRUE(args->Handled);
            args->Handled = false;
            VERIFY_IS_FALSE(args->Handled);

            // Reading the properties does not change them.
            VERIFY_ARE_EQUAL(1.0f, args->Cumulative.Scale);
            VERIFY_IS_NULL(args->Container);

            auto inspectable = reinterpret_cast<IInspectable*>(args);
            wrl::Wrappers::HString className;
            VERIFY_SUCCEEDED(inspectable->GetRuntimeClassName(className.GetAddressOf()));
            VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Input.ManipulationCompletedRoutedEventArgs"), std::wstring(className.GetRawBuffer(nullptr)));

            ULONG iidCount = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(inspectable->GetIids(&iidCount, &iids));
            auto freeIids = wil::scope_exit([iids]() { ::CoTaskMemFree(iids); });
            bool reportsArgsInterface = false;
            for (ULONG i = 0; i < iidCount; ++i)
            {
                reportsArgsInterface |= !!InlineIsEqualGUID(iids[i], __uuidof(abi_input::IManipulationCompletedRoutedEventArgs));
                wrl::ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(inspectable->QueryInterface(iids[i], reinterpret_cast<void**>(queried.GetAddressOf())));
            }
            VERIFY_IS_TRUE(reportsArgsInterface);
        });

        // The args belong to the UI thread that created them.
        VERIFY_THROWS_SPECIFIC_WINRT((void)args->Velocities, Platform::Exception^,
            [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
        VERIFY_THROWS_SPECIFIC_WINRT((void)args->Cumulative, Platform::Exception^,
            [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0.0f, args->Velocities.Angular);
            args = nullptr;
        });
    }

    void ManipulationArgsInputCoverageIntegrationTests::MouseManipulationCompletedReportsCumulativeAndVelocities()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Canvas^ canvas = nullptr;
        xaml_shapes::Rectangle^ rectangle = nullptr;
        CreateManipulationScene(xaml_input::ManipulationModes::TranslateX | xaml_input::ManipulationModes::TranslateY, canvas, rectangle);

        uintptr_t rectangleIdentity = 0;
        RunOnUIThread([&]()
        {
            rectangleIdentity = GetIdentity(rectangle);
        });
        VERIFY_ARE_NOT_EQUAL(static_cast<uintptr_t>(0), rectangleIdentity);

        auto observation = std::make_shared<ManipulationObservation>();
        auto startedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, ManipulationStarted);
        auto deltaRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, ManipulationDelta);
        auto completedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, ManipulationCompleted);

        startedRegistration.Attach(rectangle, ref new xaml_input::ManipulationStartedEventHandler(
            [observation](Platform::Object^, xaml_input::ManipulationStartedRoutedEventArgs^)
            {
                ++observation->startedCount;
            }));
        deltaRegistration.Attach(rectangle, ref new xaml_input::ManipulationDeltaEventHandler(
            [observation](Platform::Object^, xaml_input::ManipulationDeltaRoutedEventArgs^ args)
            {
                ++observation->deltaCount;
                observation->lastDeltaLinearVelocityX = args->Velocities.Linear.X;
            }));
        completedRegistration.Attach(rectangle, ref new xaml_input::ManipulationCompletedEventHandler(
            [observation](Platform::Object^, xaml_input::ManipulationCompletedRoutedEventArgs^ args)
            {
                ++observation->completedCount;
                observation->completedContainer = GetIdentity(args->Container);
                observation->completedCumulative = args->Cumulative;
                observation->completedVelocities = args->Velocities;
                observation->completedDeviceType = args->PointerDeviceType;
                observation->completedIsInertial = args->IsInertial;
                observation->completedEvent->Set();
            }));

        const int distance = 80;
        DragRightWithMouse(rectangle, distance);
        observation->completedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        startedRegistration.Detach();
        deltaRegistration.Detach();
        completedRegistration.Detach();

        const auto& cumulative = observation->completedCumulative;
        const auto& velocities = observation->completedVelocities;
        LOG_OUTPUT(L"Started=%d Delta=%d Completed=%d; Cumulative T=(%f, %f) S=%f R=%f E=%f; Velocities L=(%f, %f) A=%f E=%f; Device=%d Inertial=%d",
            observation->startedCount, observation->deltaCount, observation->completedCount,
            cumulative.Translation.X, cumulative.Translation.Y, cumulative.Scale, cumulative.Rotation, cumulative.Expansion,
            velocities.Linear.X, velocities.Linear.Y, velocities.Angular, velocities.Expansion,
            static_cast<int>(observation->completedDeviceType), observation->completedIsInertial);

        VERIFY_ARE_EQUAL(1, observation->startedCount);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(observation->deltaCount, 1);
        VERIFY_ARE_EQUAL(1, observation->completedCount);

        // Without an explicit container, the manipulated element is the container.
        VERIFY_ARE_EQUAL(rectangleIdentity, observation->completedContainer);
        VERIFY_ARE_EQUAL(mui_input::PointerDeviceType::Mouse, observation->completedDeviceType);
        VERIFY_IS_FALSE(observation->completedIsInertial);

        // The cumulative translation is the horizontal mouse movement after the manipulation started, which is the
        // drag distance minus at most the small movement needed to start a manipulation; a translation-only
        // manipulation neither scales nor rotates, and a single mouse pointer cannot pinch, so there is no expansion.
        VERIFY_IS_GREATER_THAN(cumulative.Translation.X, distance - c_manipulationStartThreshold);
        VERIFY_IS_LESS_THAN_OR_EQUAL(cumulative.Translation.X, distance + c_pointerTolerance);
        VERIFY_IS_LESS_THAN(std::abs(cumulative.Translation.Y), c_pointerTolerance);
        VERIFY_ARE_EQUAL(1.0f, cumulative.Scale);
        VERIFY_ARE_EQUAL(0.0f, cumulative.Rotation);
        VERIFY_ARE_EQUAL(0.0f, cumulative.Expansion);

        // The pointer was still moving right when the button was released, so the completed manipulation reports a
        // positive horizontal velocity, in the same direction as the last delta; a purely horizontal translation has
        // no vertical, angular or expansion velocity.
        LOG_OUTPUT(L"Last ManipulationDelta Velocities.Linear.X=%f", observation->lastDeltaLinearVelocityX);
        VERIFY_IS_TRUE(std::isfinite(velocities.Linear.X));
        VERIFY_IS_TRUE(std::isfinite(velocities.Linear.Y));
        VERIFY_IS_GREATER_THAN(velocities.Linear.X, 0.0f);
        VERIFY_IS_GREATER_THAN(observation->lastDeltaLinearVelocityX, 0.0f);
        VERIFY_IS_LESS_THAN(std::abs(velocities.Linear.Y), 0.001f);
        VERIFY_ARE_EQUAL(0.0f, velocities.Angular);
        VERIFY_ARE_EQUAL(0.0f, velocities.Expansion);
    }

    void ManipulationArgsInputCoverageIntegrationTests::ManipulationStartingContainerIsUsedAndPivotEnablesRotation()
    {
        TestCleanupWrapper cleanup;

        constexpr int distance = 60;

        // Runs one mouse drag on a fresh element whose ManipulationStarting handler redirects the container to the
        // parent Canvas and, optionally, sets a pivot.
        const auto dragWithContainer = [distance](bool setPivot, wf::Point& pressInCanvas, uintptr_t& canvasIdentity)
        {
            xaml_controls::Canvas^ canvas = nullptr;
            xaml_shapes::Rectangle^ rectangle = nullptr;
            CreateManipulationScene(
                xaml_input::ManipulationModes::TranslateX | xaml_input::ManipulationModes::TranslateY | xaml_input::ManipulationModes::Rotate,
                canvas, rectangle);

            RunOnUIThread([&]()
            {
                canvasIdentity = GetIdentity(canvas);
                pressInCanvas = rectangle->TransformToVisual(canvas)->TransformPoint(
                    wf::Point{ static_cast<float>(rectangle->ActualWidth / 2), static_cast<float>(rectangle->ActualHeight / 2) });
            });

            auto observation = std::make_shared<ManipulationObservation>();
            auto startingRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, ManipulationStarting);
            auto startedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, ManipulationStarted);
            auto completedRegistration = CreateSafeEventRegistration(xaml_shapes::Rectangle, ManipulationCompleted);

            xaml_controls::Canvas^ container = canvas;
            startingRegistration.Attach(rectangle, ref new xaml_input::ManipulationStartingEventHandler(
                [observation, container, setPivot](Platform::Object^, xaml_input::ManipulationStartingRoutedEventArgs^ args)
                {
                    ++observation->startingCount;
                    args->Container = container;
                    if (setPivot)
                    {
                        // The pointer stays farther from the pivot center than the pivot radius.
                        args->Pivot = ref new xaml_input::ManipulationPivot(wf::Point{ 60, 40 }, 40);
                    }
                }));
            startedRegistration.Attach(rectangle, ref new xaml_input::ManipulationStartedEventHandler(
                [observation](Platform::Object^, xaml_input::ManipulationStartedRoutedEventArgs^ args)
                {
                    ++observation->startedCount;
                    observation->startedContainer = GetIdentity(args->Container);
                    observation->startedPosition = args->Position;
                }));
            completedRegistration.Attach(rectangle, ref new xaml_input::ManipulationCompletedEventHandler(
                [observation](Platform::Object^, xaml_input::ManipulationCompletedRoutedEventArgs^ args)
                {
                    ++observation->completedCount;
                    observation->completedContainer = GetIdentity(args->Container);
                    observation->completedCumulative = args->Cumulative;
                    observation->completedEvent->Set();
                }));

            DragRightWithMouse(rectangle, distance);
            observation->completedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            startingRegistration.Detach();
            startedRegistration.Detach();
            completedRegistration.Detach();

            LOG_OUTPUT(L"Pivot=%d: Starting=%d Started=%d Completed=%d; press (%f, %f) Started.Position=(%f, %f); Cumulative T=(%f, %f) R=%f",
                setPivot, observation->startingCount, observation->startedCount, observation->completedCount,
                pressInCanvas.X, pressInCanvas.Y, observation->startedPosition.X, observation->startedPosition.Y,
                observation->completedCumulative.Translation.X, observation->completedCumulative.Translation.Y,
                observation->completedCumulative.Rotation);
            return observation;
        };

        // Positions are rounded to physical pixels at injection and again when transformed into the container.
        const double positionTolerance = c_pointerTolerance + 1.0;

        for (const bool setPivot : { false, true })
        {
            wf::Point pressInCanvas{};
            uintptr_t canvasIdentity = 0;
            const auto observation = dragWithContainer(setPivot, pressInCanvas, canvasIdentity);

            VERIFY_ARE_EQUAL(1, observation->startingCount);
            VERIFY_ARE_EQUAL(1, observation->startedCount);
            VERIFY_ARE_EQUAL(1, observation->completedCount);

            // The container chosen in ManipulationStarting is used for the whole manipulation.
            VERIFY_ARE_EQUAL(canvasIdentity, observation->startedContainer);
            VERIFY_ARE_EQUAL(canvasIdentity, observation->completedContainer);

            // The start position is reported in the Canvas: somewhere on the drag path from the press point. In the
            // Rectangle's own coordinates the press point would be its center, (60, 50), well left of and above that.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(observation->startedPosition.X, pressInCanvas.X - positionTolerance);
            VERIFY_IS_LESS_THAN_OR_EQUAL(observation->startedPosition.X, pressInCanvas.X + distance + positionTolerance);
            VERIFY_IS_LESS_THAN(std::abs(observation->startedPosition.Y - pressInCanvas.Y), positionTolerance);

            // The horizontal drag translates the element; the movement needed to start the manipulation is not
            // included.
            VERIFY_IS_GREATER_THAN(observation->completedCumulative.Translation.X, distance - c_manipulationStartThreshold);
            VERIFY_IS_LESS_THAN_OR_EQUAL(observation->completedCumulative.Translation.X, distance + c_pointerTolerance);

            if (!setPivot)
            {
                // A single pointer cannot rotate an element without a pivot, even with rotation enabled.
                VERIFY_ARE_EQUAL(0.0f, observation->completedCumulative.Rotation);
            }
            else
            {
                // With a pivot, the single mouse pointer also rotates the element. Only the presence of the pivot and
                // the direction of the rotation (the pointer moves right, below the element's top edge: counter-
                // clockwise) are verified, not the exact angle.
                VERIFY_IS_LESS_THAN(observation->completedCumulative.Rotation, -1.0f);
                VERIFY_IS_GREATER_THAN(observation->completedCumulative.Rotation, -40.0f);
            }
        }
    }
    } } }
} } } }
