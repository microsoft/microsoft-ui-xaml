// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XYFocusCacheInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <RuntimeEnabledFeatureOverride.h>

#ifdef BUILD_WINDOWS
    #error "BUILD_WINDOWS must not be defined."
#endif
#include <Microsoft.UI.Interop.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Focus {

    namespace
    {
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

        const wchar_t* GetDirectionName(xaml_input::FocusNavigationDirection direction)
        {
            switch (direction)
            {
            case xaml_input::FocusNavigationDirection::Left: return L"Left";
            case xaml_input::FocusNavigationDirection::Right: return L"Right";
            case xaml_input::FocusNavigationDirection::Up: return L"Up";
            case xaml_input::FocusNavigationDirection::Down: return L"Down";
            default: return L"Other";
            }
        }

        const wchar_t c_childWindowClassName[] = L"XYFocusCacheInputCoverageChild";

        // A Canvas with one button above another, both left-aligned.
        xaml_controls::Canvas^ CreateTopBottomScene(xaml_controls::Button^& top, xaml_controls::Button^& bottom)
        {
            auto canvas = ref new xaml_controls::Canvas();
            canvas->Width = 300;
            canvas->Height = 200;
            canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);

            top = ref new xaml_controls::Button();
            top->Content = L"Top";
            top->Width = 100;
            top->Height = 40;
            xaml_controls::Canvas::SetLeft(top, 20);
            xaml_controls::Canvas::SetTop(top, 20);
            canvas->Children->Append(top);

            bottom = ref new xaml_controls::Button();
            bottom->Content = L"Bottom";
            bottom->Width = 100;
            bottom->Height = 40;
            xaml_controls::Canvas::SetLeft(bottom, 20);
            xaml_controls::Canvas::SetTop(bottom, 120);
            canvas->Children->Append(bottom);
            return canvas;
        }

        // A second XAML island, with its own content root, hosted in a child window of the test window.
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

        // Closes the island and destroys its window on the UI thread. Called from scope guards, so it must not throw.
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
                    330, 10, 320, 220, mainHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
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

    bool XYFocusCacheInputCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XYFocusCacheInputCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XYFocusCacheInputCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XYFocusCacheInputCoverageIntegrationTests::RepeatedDirectionalSearchWithoutCandidateInOneTick()
    {
        TestCleanupWrapper cleanup;

        // The only focusable element is in the middle of an otherwise empty search root, so no direction has a candidate.
        xaml_controls::Canvas^ root = nullptr;
        xaml_controls::Button^ origin = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Canvas();
            root->Width = 400;
            root->Height = 300;
            root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);

            origin = ref new xaml_controls::Button();
            origin->Content = L"Origin";
            origin->Width = 100;
            origin->Height = 50;
            xaml_controls::Canvas::SetLeft(origin, 150);
            xaml_controls::Canvas::SetTop(origin, 125);
            root->Children->Append(origin);

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        FocusTestHelper::EnsureFocus(origin, xaml::FocusState::Keyboard);

        const xaml_input::FocusNavigationDirection directions[] =
        {
            xaml_input::FocusNavigationDirection::Left,
            xaml_input::FocusNavigationDirection::Up,
            xaml_input::FocusNavigationDirection::Right,
            xaml_input::FocusNavigationDirection::Down,
        };

        RunOnUIThread([&]()
        {
            auto options = ref new xaml_input::FindNextElementOptions();
            options->SearchRoot = root;

            // All searches run in one UI-thread callback, i.e. within one UI tick.
            for (const auto direction : directions)
            {
                auto first = xaml_input::FocusManager::FindNextElement(direction, options);
                auto repeated = xaml_input::FocusManager::FindNextElement(direction, options);
                LOG_OUTPUT(L"%s: first found=%d repeated found=%d", GetDirectionName(direction),
                    first != nullptr, repeated != nullptr);
                VERIFY_IS_NULL(first);
                VERIFY_IS_NULL(repeated);

                // Moving focus in that direction fails and leaves focus where it was.
                VERIFY_IS_FALSE(xaml_input::FocusManager::TryMoveFocus(direction, options));
                VERIFY_IS_TRUE(IsSameObject(origin, xaml_input::FocusManager::GetFocusedElement(root->XamlRoot)));
            }
        });

        LOG_OUTPUT(L"Add a candidate on the right; after the next tick it is found.");
        xaml_controls::Button^ right = nullptr;
        RunOnUIThread([&]()
        {
            right = ref new xaml_controls::Button();
            right->Content = L"Right";
            right->Width = 100;
            right->Height = 50;
            xaml_controls::Canvas::SetLeft(right, 290);
            xaml_controls::Canvas::SetTop(right, 125);
            root->Children->Append(right);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto options = ref new xaml_input::FindNextElementOptions();
            options->SearchRoot = root;

            VERIFY_IS_TRUE(IsSameObject(right, xaml_input::FocusManager::FindNextElement(xaml_input::FocusNavigationDirection::Right, options)));
            // Directions without a candidate still have none, also when repeated.
            VERIFY_IS_NULL(xaml_input::FocusManager::FindNextElement(xaml_input::FocusNavigationDirection::Left, options));
            VERIFY_IS_NULL(xaml_input::FocusManager::FindNextElement(xaml_input::FocusNavigationDirection::Left, options));
            // The new candidate is reachable after a repeated failed search in another direction.
            VERIFY_IS_TRUE(IsSameObject(right, xaml_input::FocusManager::FindNextElement(xaml_input::FocusNavigationDirection::Right, options)));
            VERIFY_IS_TRUE(IsSameObject(origin, xaml_input::FocusManager::GetFocusedElement(root->XamlRoot)));
        });
    }

    void XYFocusCacheInputCoverageIntegrationTests::AutoFocusWeightOverridesApplyToContentRootsCreatedAfterwards()
    {
        TestCleanupWrapper cleanup;

        // The override takes each weight from the XAML configuration key; with no value configured a weight is zero.
        // Only that unconfigured state is supported by this test.
        const wchar_t* const weightNames[] = { L"AutoFocus_Distance", L"AutoFocus_SecondaryDistance", L"AutoFocus_ManifoldShadow", L"AutoFocus_Shadow" };
        for (const auto name : weightNames)
        {
            DWORD value = 0;
            DWORD size = sizeof(value);
            const LSTATUS status = ::RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\WinUI\\XAML", name, RRF_RT_REG_DWORD, nullptr, &value, &size);
            LOG_OUTPUT(L"%s configured: %d", name, status == ERROR_SUCCESS);
            VERIFY_ARE_NOT_EQUAL(static_cast<LSTATUS>(ERROR_SUCCESS), status);
        }

        struct IslandSearch
        {
            bool focused = false;
            bool topIsFocused = false;
            bool foundBottom = false;
            bool foundAny = true;
            bool moved = false;
            bool topStillFocused = false;
            bool bottomFocused = false;
        };

        // Creates an island (and so a new content root) with a button above another, focuses the top button and
        // searches Down from it.
        const auto searchDownInNewIsland = [](const wchar_t* label)
        {
            xaml_controls::Canvas^ scene = nullptr;
            xaml_controls::Button^ top = nullptr;
            xaml_controls::Button^ bottom = nullptr;
            RunOnUIThread([&]()
            {
                scene = CreateTopBottomScene(top, bottom);
            });
            auto island = CreateChildIsland(scene);
            auto closeIsland = wil::scope_exit([island]() { CloseChildIsland(island); });

            IslandSearch result;
            RunOnUIThread([&]()
            {
                result.focused = top->Focus(xaml::FocusState::Programmatic);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                result.topIsFocused = IsSameObject(top, xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot));

                auto options = ref new xaml_input::FindNextElementOptions();
                options->SearchRoot = scene;
                auto next = xaml_input::FocusManager::FindNextElement(xaml_input::FocusNavigationDirection::Down, options);
                result.foundAny = next != nullptr;
                result.foundBottom = IsSameObject(bottom, next);
                result.moved = xaml_input::FocusManager::TryMoveFocus(xaml_input::FocusNavigationDirection::Down, options);
                result.topStillFocused = IsSameObject(top, xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot));
                result.bottomFocused = IsSameObject(bottom, xaml_input::FocusManager::GetFocusedElement(scene->XamlRoot));
            });
            LOG_OUTPUT(L"%s: Focus()=%d top focused=%d; Down found any=%d bottom=%d; moved=%d; then top focused=%d bottom focused=%d",
                label, result.focused, result.topIsFocused, result.foundAny, result.foundBottom, result.moved,
                result.topStillFocused, result.bottomFocused);
            return result;
        };

        RunOnUIThread([&]()
        {
            auto mainContent = ref new xaml_controls::Grid();
            mainContent->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
            TestServices::WindowHelper->WindowContent = mainContent;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Without the overrides, Down from the top button of a new island moves focus to the button below.");
        const auto reference = searchDownInNewIsland(L"Island without overrides");
        VERIFY_IS_TRUE(reference.focused);
        VERIFY_IS_TRUE(reference.topIsFocused);
        VERIFY_IS_TRUE(reference.foundBottom);
        VERIFY_IS_TRUE(reference.moved);
        VERIFY_IS_TRUE(reference.bottomFocused);

        LOG_OUTPUT(L"Enable the auto-focus weight overrides and create another island with the same layout.");
        IslandSearch overridden;
        {
            RuntimeEnabledFeatureOverride autoFocusOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableAutoFocusOverride, true);
            RuntimeEnabledFeatureOverride distanceOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::AutoFocus_Distance, true);
            RuntimeEnabledFeatureOverride secondaryDistanceOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::AutoFocus_SecondaryDistance, true);
            RuntimeEnabledFeatureOverride manifoldShadowOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::AutoFocus_ManifoldShadow, true);
            RuntimeEnabledFeatureOverride shadowOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::AutoFocus_Shadow, true);

            // The island is closed before the overrides are restored.
            overridden = searchDownInNewIsland(L"Island with overrides");
        }

        VERIFY_IS_TRUE(overridden.focused);
        VERIFY_IS_TRUE(overridden.topIsFocused);
        // The island's content root was created with every weight overridden to zero, so no candidate scores: the
        // directional search finds nothing and focus stays on the top button.
        VERIFY_IS_FALSE(overridden.foundAny);
        VERIFY_IS_FALSE(overridden.moved);
        VERIFY_IS_TRUE(overridden.topStillFocused);
    }
    } } }
} } } }
