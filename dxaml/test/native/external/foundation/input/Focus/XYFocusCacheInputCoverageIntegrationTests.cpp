// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XYFocusCacheInputCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>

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

    } } }
} } } }
