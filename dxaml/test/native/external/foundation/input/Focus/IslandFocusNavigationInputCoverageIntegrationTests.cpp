// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "IslandFocusNavigationInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>

#ifdef BUILD_WINDOWS
    #error "BUILD_WINDOWS must not be defined."
#endif
#include <Microsoft.UI.Interop.h>

#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Focus {

    namespace
    {
        const wchar_t c_childWindowClassName[] = L"IslandFocusNavigationInputCoverageChild";
        const float c_boundsTolerance = 0.5f;
        const int c_childWindowOffset = 10;

        // Observations of DesktopWindowXamlSource.TakeFocusRequested, shared with the event handler by value.
        struct TakeFocusObservation
        {
            int count = 0;
            xaml_hosting::XamlSourceFocusNavigationReason reason = xaml_hosting::XamlSourceFocusNavigationReason::First;
            wf::Rect hintRect{};
            GUID correlationId{};
        };

        // Observations of GettingFocus on the island content, shared with the event handler by value.
        struct GettingFocusObservation
        {
            int count = 0;
            xaml_input::FocusInputDeviceKind inputDevice = xaml_input::FocusInputDeviceKind::None;
        };

        // A second XAML island hosted in a child window of the test window, on the test's UI thread.
        struct ChildIsland
        {
            HWND hwnd = nullptr;
            xaml_hosting::DesktopWindowXamlSource^ source = nullptr;
            wf::EventRegistrationToken takeFocusToken{};
            std::shared_ptr<TakeFocusObservation> takeFocus = std::make_shared<TakeFocusObservation>();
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

        bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == second;
            }
            wrl::ComPtr<IUnknown> firstIdentity;
            wrl::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }

        // Closes the island and destroys its window on the UI thread. Called from a scope guard, so it must not throw.
        void CloseChildIsland(const std::shared_ptr<ChildIsland>& island)
        {
            try
            {
                RunOnUIThread([island]()
                {
                    if (island->source)
                    {
                        if (island->takeFocusToken.Value != 0)
                        {
                            island->source->TakeFocusRequested -= island->takeFocusToken;
                        }
                        delete island->source;
                        island->source = nullptr;
                    }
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

        // Creates the island on the UI thread with the given content. The content is placed before the island is
        // returned so that tests start from an island where nothing has been focused yet.
        std::shared_ptr<ChildIsland> CreateChildIsland(xaml::UIElement^ content)
        {
            auto island = std::make_shared<ChildIsland>();
            // Release whatever was created if any step below fails.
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
                    c_childWindowOffset, c_childWindowOffset, 320, 220, mainHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
                VERIFY_IS_NOT_NULL(island->hwnd);

                ABI::Microsoft::UI::WindowId childWindowId{};
                VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowIdFromWindow(island->hwnd, &childWindowId));

                island->source = ref new xaml_hosting::DesktopWindowXamlSource();
                island->source->Initialize(::Microsoft::UI::WindowId{ childWindowId.Value });
                island->source->Content = content;

                auto takeFocus = island->takeFocus;
                island->takeFocusToken = island->source->TakeFocusRequested +=
                    ref new wf::TypedEventHandler<xaml_hosting::DesktopWindowXamlSource^, xaml_hosting::DesktopWindowXamlSourceTakeFocusRequestedEventArgs^>(
                        [takeFocus](xaml_hosting::DesktopWindowXamlSource^, xaml_hosting::DesktopWindowXamlSourceTakeFocusRequestedEventArgs^ args)
                        {
                            ++takeFocus->count;
                            takeFocus->reason = args->Request->Reason;
                            takeFocus->hintRect = args->Request->HintRect;
                            takeFocus->correlationId = args->Request->CorrelationId;
                        });
            });
            TestServices::WindowHelper->WaitForIdle();

            // Back on the test thread: the child window and the island exist, and the island hosts the content.
            VERIFY_IS_NOT_NULL(island->hwnd);
            VERIFY_IS_TRUE(!!::IsWindow(island->hwnd));
            VERIFY_IS_NOT_NULL(island->source);
            bool contentIsHosted = false;
            RunOnUIThread([&]()
            {
                contentIsHosted = IsSameObject(island->source->Content, content) && (content == nullptr || content->XamlRoot != nullptr);
            });
            VERIFY_IS_TRUE(contentIsHosted);

            closeOnFailure.release();
            return island;
        }

        // NavigateFocus moves keyboard focus into the island, so the test window must be the foreground window.
        void EnsureTestWindowIsForeground()
        {
            if (!TestServices::WindowHelper->IsFocusedWindow)
            {
                TestServices::WindowHelper->RestoreForegroundWindow();
                TestServices::WindowHelper->WaitForIdle();
            }
        }

        // Creates a fresh request id that a host would use to correlate a departure with its own request.
        GUID CreateCorrelationId()
        {
            GUID id{};
            VERIFY_SUCCEEDED(::CoCreateGuid(&id));
            return id;
        }

        xaml_controls::Button^ CreateButton(Platform::String^ name, double left, double top)
        {
            auto button = ref new xaml_controls::Button();
            button->Name = name;
            button->Content = name;
            button->Width = 100;
            button->Height = 50;
            xaml_controls::Canvas::SetLeft(button, left);
            xaml_controls::Canvas::SetTop(button, top);
            return button;
        }

        // A 2x2 grid of buttons on a Canvas:  TL (20,20)  TR (180,20)
        //                                     BL (20,120) BR (180,120)
        xaml_controls::Canvas^ CreateFourButtonScene()
        {
            auto canvas = ref new xaml_controls::Canvas();
            canvas->Width = 300;
            canvas->Height = 200;
            canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
            canvas->Children->Append(CreateButton(L"TL", 20, 20));
            canvas->Children->Append(CreateButton(L"TR", 180, 20));
            canvas->Children->Append(CreateButton(L"BL", 20, 120));
            canvas->Children->Append(CreateButton(L"BR", 180, 120));
            return canvas;
        }

        xaml_controls::Canvas^ CreateTextOnlyScene()
        {
            auto canvas = ref new xaml_controls::Canvas();
            canvas->Width = 300;
            canvas->Height = 200;
            canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
            auto text = ref new xaml_controls::TextBlock();
            text->Text = L"No focusable content";
            canvas->Children->Append(text);
            return canvas;
        }
    }

    bool IslandFocusNavigationInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool IslandFocusNavigationInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool IslandFocusNavigationInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void IslandFocusNavigationInputCoverageIntegrationTests::DirectionalNavigateFocusUsesHintRect()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        });
        TestServices::WindowHelper->WaitForIdle();
        EnsureTestWindowIsForeground();

        xaml_controls::Canvas^ scene = nullptr;
        RunOnUIThread([&]() { scene = CreateFourButtonScene(); });
        auto island = CreateChildIsland(scene);
        auto closeIsland = wil::scope_exit([island]() { CloseChildIsland(island); });

        // Every directional request is directional navigation by the host: GettingFocus reports a directional input
        // device even when the island's last input was the mouse.
        auto gettingFocus = std::make_shared<GettingFocusObservation>();
        xaml::XamlRoot^ islandRoot = nullptr;
        wf::EventRegistrationToken gettingFocusToken{};
        RunOnUIThread([&]()
        {
            islandRoot = scene->XamlRoot;
            gettingFocusToken = scene->GettingFocus += ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::GettingFocusEventArgs^>(
                [gettingFocus](xaml::UIElement^, xaml_input::GettingFocusEventArgs^ args)
                {
                    ++gettingFocus->count;
                    gettingFocus->inputDevice = args->InputDevice;
                });
        });
        auto removeGettingFocus = wil::scope_exit([scene, gettingFocusToken]()
        {
            try
            {
                RunOnUIThread([scene, gettingFocusToken]() { scene->GettingFocus -= gettingFocusToken; });
            }
            catch (...)
            {
            }
        });
        VERIFY_IS_NOT_NULL(islandRoot);

        struct Step
        {
            xaml_hosting::XamlSourceFocusNavigationReason reason;
            wf::Rect hint;
            const wchar_t* expected;
            const wchar_t* focusedBefore;
        };

        // Each hint lies outside the island's buttons, aligned with one row or column; the element nearest to it in
        // the navigation direction is focused. Consecutive steps target different buttons so every step moves focus.
        // Hints are in island coordinates.
        const Step steps[] =
        {
            { xaml_hosting::XamlSourceFocusNavigationReason::Right, wf::Rect{ -40, 125, 20, 40 }, L"BL", nullptr },
            { xaml_hosting::XamlSourceFocusNavigationReason::Down,  wf::Rect{ 185, -40, 90, 20 }, L"TR", nullptr },
            // A tall, narrow hint (overlapping only the BL/BR row) whose right edge (x = 10) is left of the BL column
            // (x = 20): BL lies to the right of it. A hint whose right edge were computed from its height (0 + 130)
            // would lie beyond BL and leave only BR to its right.
            { xaml_hosting::XamlSourceFocusNavigationReason::Right, wf::Rect{ 0, 120, 10, 130 }, L"BL", nullptr },
            // A wide, short hint whose bottom edge (y = 10) is above the TR row (y = 20): TR lies below it. A hint
            // whose bottom edge were computed from its width (0 + 100) would rule TR out.
            { xaml_hosting::XamlSourceFocusNavigationReason::Down,  wf::Rect{ 185, 0, 100, 10 }, L"TR", nullptr },
            // Starting from BL (moved there programmatically), a hint spanning both columns but reaching further
            // over the left one: the request's own hint, not the column of the previous downward move (TR), decides
            // between the two buttons of the top row.
            { xaml_hosting::XamlSourceFocusNavigationReason::Down,  wf::Rect{ 10, -40, 260, 20 }, L"TL", L"BL" },
            { xaml_hosting::XamlSourceFocusNavigationReason::Up,    wf::Rect{ 25, 300, 90, 20 },  L"BL", nullptr },
            { xaml_hosting::XamlSourceFocusNavigationReason::Left,  wf::Rect{ 400, 25, 20, 40 },  L"TR", nullptr },
        };

        for (const auto& step : steps)
        {
            if (step.focusedBefore)
            {
                RunOnUIThread([&]()
                {
                    auto before = safe_cast<xaml_controls::Button^>(scene->FindName(ref new Platform::String(step.focusedBefore)));
                    VERIFY_IS_TRUE(before->Focus(xaml::FocusState::Programmatic));
                });
                TestServices::WindowHelper->WaitForIdle();
            }

            TestServices::WindowHelper->SetLastInputMethod(LastInputDeviceType::Mouse, islandRoot);
            const int gettingFocusCountBefore = gettingFocus->count;

            RunOnUIThread([&]()
            {
                const GUID correlationId = CreateCorrelationId();
                auto request = ref new xaml_hosting::XamlSourceFocusNavigationRequest(step.reason, step.hint, correlationId);
                auto result = island->source->NavigateFocus(request);

                auto expected = safe_cast<xaml_controls::Button^>(scene->FindName(ref new Platform::String(step.expected)));
                auto focused = xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot);
                LOG_OUTPUT(L"Reason %d, hint (%f, %f, %f, %f): WasFocusMoved=%d, focused=%s",
                    static_cast<int>(step.reason), step.hint.X, step.hint.Y, step.hint.Width, step.hint.Height,
                    result->WasFocusMoved,
                    focused ? safe_cast<xaml::FrameworkElement^>(focused)->Name->Data() : L"(none)");

                VERIFY_IS_TRUE(result->WasFocusMoved);
                VERIFY_IS_TRUE(IsSameObject(expected, focused));
                VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, expected->FocusState);

                LOG_OUTPUT(L"GettingFocus count %d -> %d, InputDevice=%d",
                    gettingFocusCountBefore, gettingFocus->count, static_cast<int>(gettingFocus->inputDevice));
                // The focus change is attributed to the host's directional navigation (a keyboard or game controller
                // device), not to the island's last input, which was the mouse.
                VERIFY_ARE_EQUAL(gettingFocusCountBefore + 1, gettingFocus->count);
                VERIFY_IS_TRUE(
                    gettingFocus->inputDevice == xaml_input::FocusInputDeviceKind::Keyboard ||
                    gettingFocus->inputDevice == xaml_input::FocusInputDeviceKind::GameController);
            });
        }

        // Focus stayed inside the island, so the island never asked the host to take focus.
        VERIFY_ARE_EQUAL(0, island->takeFocus->count);
    }

    void IslandFocusNavigationInputCoverageIntegrationTests::DirectionalNavigateFocusWithoutCandidateDepartsWithProjectedOrigin()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        });
        TestServices::WindowHelper->WaitForIdle();
        EnsureTestWindowIsForeground();

        // The island content is placed at different horizontal and vertical offsets inside the island, so that its
        // left and top edges cannot be mistaken for one another.
        xaml_controls::Canvas^ scene = nullptr;
        RunOnUIThread([&]()
        {
            scene = CreateTextOnlyScene();
            scene->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            scene->VerticalAlignment = xaml::VerticalAlignment::Top;
            scene->Margin = xaml::ThicknessHelper::FromLengths(10, 30, 0, 0);
        });
        auto island = CreateChildIsland(scene);
        auto closeIsland = wil::scope_exit([island]() { CloseChildIsland(island); });

        // The departing origin is expressed in the island's coordinate space, where the content occupies its
        // layout bounds.
        wf::Rect contentBounds{};
        RunOnUIThread([&]()
        {
            const auto topLeft = scene->TransformToVisual(nullptr)->TransformPoint(wf::Point{ 0, 0 });
            contentBounds = wf::Rect{ topLeft.X, topLeft.Y, static_cast<float>(scene->ActualWidth), static_cast<float>(scene->ActualHeight) };
        });
        LOG_OUTPUT(L"Island content bounds in the island (%f, %f, %f, %f)", contentBounds.X, contentBounds.Y, contentBounds.Width, contentBounds.Height);
        VERIFY_IS_LESS_THAN(std::abs(contentBounds.X - 10.0f), c_boundsTolerance);
        VERIFY_IS_LESS_THAN(std::abs(contentBounds.Y - 30.0f), c_boundsTolerance);
        VERIFY_ARE_EQUAL(300.0f, contentBounds.Width);
        VERIFY_ARE_EQUAL(200.0f, contentBounds.Height);

        LOG_OUTPUT(L"Right: the departing origin spans the island horizontally and keeps the hint's vertical extent.");
        {
            const wf::Rect hint{ -40, 50, 20, 40 };
            const GUID correlationId = CreateCorrelationId();
            RunOnUIThread([&]()
            {
                auto result = island->source->NavigateFocus(
                    ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Right, hint, correlationId));
                VERIFY_IS_FALSE(result->WasFocusMoved);
                VERIFY_IS_NULL(xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot));
            });

            const auto observation = *island->takeFocus;
            LOG_OUTPUT(L"TakeFocusRequested count=%d reason=%d hint=(%f, %f, %f, %f)", observation.count,
                static_cast<int>(observation.reason), observation.hintRect.X, observation.hintRect.Y, observation.hintRect.Width, observation.hintRect.Height);
            VERIFY_ARE_EQUAL(1, observation.count);
            VERIFY_ARE_EQUAL(xaml_hosting::XamlSourceFocusNavigationReason::Right, observation.reason);
            VERIFY_IS_TRUE(!!InlineIsEqualGUID(correlationId, observation.correlationId));
            VERIFY_IS_LESS_THAN(std::abs(observation.hintRect.X - contentBounds.X), c_boundsTolerance);
            VERIFY_IS_LESS_THAN(std::abs(observation.hintRect.Width - contentBounds.Width), c_boundsTolerance);
            VERIFY_ARE_EQUAL(hint.Y, observation.hintRect.Y);
            VERIFY_ARE_EQUAL(hint.Height, observation.hintRect.Height);
        }

        LOG_OUTPUT(L"Down: the departing origin spans the island vertically and keeps the hint's horizontal extent.");
        {
            const wf::Rect hint{ 50, -40, 60, 20 };
            const GUID correlationId = CreateCorrelationId();
            RunOnUIThread([&]()
            {
                auto result = island->source->NavigateFocus(
                    ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Down, hint, correlationId));
                VERIFY_IS_FALSE(result->WasFocusMoved);
            });

            const auto observation = *island->takeFocus;
            LOG_OUTPUT(L"TakeFocusRequested count=%d reason=%d hint=(%f, %f, %f, %f)", observation.count,
                static_cast<int>(observation.reason), observation.hintRect.X, observation.hintRect.Y, observation.hintRect.Width, observation.hintRect.Height);
            VERIFY_ARE_EQUAL(2, observation.count);
            VERIFY_ARE_EQUAL(xaml_hosting::XamlSourceFocusNavigationReason::Down, observation.reason);
            VERIFY_IS_TRUE(!!InlineIsEqualGUID(correlationId, observation.correlationId));
            VERIFY_IS_LESS_THAN(std::abs(observation.hintRect.Y - contentBounds.Y), c_boundsTolerance);
            VERIFY_IS_LESS_THAN(std::abs(observation.hintRect.Height - contentBounds.Height), c_boundsTolerance);
            VERIFY_ARE_EQUAL(hint.X, observation.hintRect.X);
            VERIFY_ARE_EQUAL(hint.Width, observation.hintRect.Width);
        }
    }

    void IslandFocusNavigationInputCoverageIntegrationTests::ProgrammaticAndRestoreNavigateFocus()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        });
        TestServices::WindowHelper->WaitForIdle();
        EnsureTestWindowIsForeground();

        xaml_controls::StackPanel^ scene = nullptr;
        xaml_controls::Button^ first = nullptr;
        xaml_controls::Button^ second = nullptr;
        RunOnUIThread([&]()
        {
            scene = ref new xaml_controls::StackPanel();
            auto text = ref new xaml_controls::TextBlock();
            text->Text = L"Not focusable";
            first = ref new xaml_controls::Button();
            first->Content = L"First";
            second = ref new xaml_controls::Button();
            second->Content = L"Second";
            scene->Children->Append(text);
            scene->Children->Append(first);
            scene->Children->Append(second);
        });
        auto island = CreateChildIsland(scene);
        auto closeIsland = wil::scope_exit([island]() { CloseChildIsland(island); });

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot));

            LOG_OUTPUT(L"Programmatic with nothing focused focuses the first focusable element.");
            auto result = island->source->NavigateFocus(
                ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Programmatic));
            VERIFY_IS_TRUE(result->WasFocusMoved);
            VERIFY_IS_TRUE(IsSameObject(first, xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot)));
            VERIFY_ARE_NOT_EQUAL(xaml::FocusState::Unfocused, first->FocusState);
            VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, second->FocusState);

            LOG_OUTPUT(L"Restore keeps the focused element.");
            result = island->source->NavigateFocus(
                ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Restore));
            VERIFY_IS_TRUE(result->WasFocusMoved);
            VERIFY_IS_TRUE(IsSameObject(first, xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot)));

            LOG_OUTPUT(L"Programmatic with an element focused keeps that element, even if it is not the first one.");
            VERIFY_IS_TRUE(second->Focus(xaml::FocusState::Programmatic));
            result = island->source->NavigateFocus(
                ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Programmatic));
            VERIFY_IS_TRUE(result->WasFocusMoved);
            VERIFY_IS_TRUE(IsSameObject(second, xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot)));
            VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, first->FocusState);
        });

        // None of these requests departs from the island.
        VERIFY_ARE_EQUAL(0, island->takeFocus->count);
    }

    void IslandFocusNavigationInputCoverageIntegrationTests::NavigateFocusIntoIslandWithoutFocusableContent()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        });
        TestServices::WindowHelper->WaitForIdle();
        EnsureTestWindowIsForeground();

        LOG_OUTPUT(L"An island whose content has no focusable element.");
        {
            xaml_controls::Canvas^ scene = nullptr;
            RunOnUIThread([&]() { scene = CreateTextOnlyScene(); });
            auto island = CreateChildIsland(scene);
            auto closeIsland = wil::scope_exit([island]() { CloseChildIsland(island); });

            RunOnUIThread([&]()
            {
                auto result = island->source->NavigateFocus(
                    ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Programmatic));
                auto focused = xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot);
                LOG_OUTPUT(L"Programmatic: WasFocusMoved=%d, focused element %s", result->WasFocusMoved,
                    focused ? safe_cast<Platform::Object^>(focused)->GetType()->FullName->Data() : L"(none)");

                // No element can take focus, so nothing is focused and the request reports that focus did not move.
                VERIFY_IS_FALSE(result->WasFocusMoved);
                VERIFY_IS_NULL(focused);
            });
            VERIFY_ARE_EQUAL(0, island->takeFocus->count);
        }

        LOG_OUTPUT(L"An island without content.");
        {
            auto island = CreateChildIsland(nullptr);
            auto closeIsland = wil::scope_exit([island]() { CloseChildIsland(island); });

            RunOnUIThread([&]()
            {
                auto result = island->source->NavigateFocus(
                    ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Programmatic));
                LOG_OUTPUT(L"Programmatic: WasFocusMoved=%d", result->WasFocusMoved);
                VERIFY_IS_FALSE(result->WasFocusMoved);

                result = island->source->NavigateFocus(
                    ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::Left, wf::Rect{ 400, 20, 10, 10 }));
                LOG_OUTPUT(L"Left: WasFocusMoved=%d", result->WasFocusMoved);
                VERIFY_IS_FALSE(result->WasFocusMoved);
            });
            // Without content there is nothing to navigate from or to, so the island does not hand focus back either.
            VERIFY_ARE_EQUAL(0, island->takeFocus->count);
        }
    }

    } } }
} } } }
