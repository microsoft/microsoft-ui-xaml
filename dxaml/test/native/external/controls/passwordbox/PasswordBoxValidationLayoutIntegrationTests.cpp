// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PasswordBoxValidationLayoutIntegrationTests.h"
#include <TextStringTestHelpers.h>

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>

#include <chrono>
#include <cmath>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace std::chrono_literals;

namespace {

    const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);
    const double c_layoutTolerance = 0.01;
    // Consecutive 50 ms samples that must agree before the reveal button state counts as settled.
    const int c_stableSamples = 10;

    using TextStringTestHelpers::ToStd;

    Platform::String^ WrapInPanel(const std::wstring& body)
    {
        return ref new Platform::String((std::wstring(
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>") + body + L"</StackPanel>").c_str());
    }

    // Loads the markup on the UI thread; returns the HRESULT of XamlReader.Load and the loaded root.
    HRESULT LoadPanel(const std::wstring& body, xaml::FrameworkElement^* root)
    {
        HRESULT hr = E_PENDING;
        RunOnUIThread([&]()
        {
            try
            {
                *root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(WrapInPanel(body)));
                hr = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
        });
        return hr;
    }

    std::wstring ResourceMarkup(const wchar_t* resource)
    {
        return std::wstring(L"<StackPanel.Resources>") + resource + L"</StackPanel.Resources>";
    }

    // Mirrors CPasswordBox::EnsureDisablePasswordRevealRegKeyChecked: the CredUI policy hides the reveal button.
    bool IsPasswordRevealDisabledByPolicy()
    {
        const wchar_t* keyPath = L"SOFTWARE\\Policies\\Microsoft\\Windows\\CredUI";
        for (HKEY rootKey : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER })
        {
            wil::unique_hkey key;
            if (RegOpenKeyExW(rootKey, keyPath, 0, KEY_READ, &key) == ERROR_SUCCESS)
            {
                DWORD value = 0;
                DWORD size = sizeof(value);
                return RegGetValueW(key.get(), nullptr, L"DisablePasswordReveal", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS && value != 0;
            }
        }
        return false;
    }

    struct RevealState
    {
        std::wstring buttonState;
        bool buttonFound = false;
        bool buttonVisible = false;
        double actualWidth = 0;
        std::wstring password;
        xaml::FocusState focusState = xaml::FocusState::Unfocused;
    };

    RevealState ReadRevealState(xaml_controls::PasswordBox^ passwordBox)
    {
        RevealState state;
        RunOnUIThread([&]()
        {
            // RevealButton and the ButtonStates visual state group are documented parts of the default PasswordBox template.
            auto button = TreeHelper::GetVisualChildByName(passwordBox, L"RevealButton");
            state.buttonFound = button != nullptr;
            state.buttonVisible = button != nullptr && button->Visibility == xaml::Visibility::Visible;
            auto templateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(passwordBox, 0));
            auto group = templateRoot ? dynamic_cast<xaml::VisualStateGroup^>(templateRoot->FindName(L"ButtonStates")) : nullptr;
            state.buttonState = (group && group->CurrentState) ? ToStd(group->CurrentState->Name) : std::wstring(L"<none>");
            state.actualWidth = passwordBox->ActualWidth;
            state.password = ToStd(passwordBox->Password);
            state.focusState = passwordBox->FocusState;
        });
        LOG_OUTPUT(L"ActualWidth=%.2f ButtonStates=%s RevealButton found=%d visible=%d FocusState=%d",
            state.actualWidth, state.buttonState.c_str(), state.buttonFound ? 1 : 0, state.buttonVisible ? 1 : 0, static_cast<int>(state.focusState));
        return state;
    }

    // Applies the size, waits (bounded) until the arranged width and the expected ButtonStates state have held for
    // c_stableSamples consecutive samples, then verifies the state. The state is sampled instead of waiting for idle, so
    // a reveal button that keeps toggling at the threshold fails the stability check instead of never going idle.
    void VerifyRevealButtonAtSize(xaml_controls::PasswordBox^ passwordBox, double fontSize, double width, bool expectVisible)
    {
        LOG_OUTPUT(L"FontSize %d, Width %d: the reveal button is expected %s.", static_cast<int>(fontSize), static_cast<int>(width), expectVisible ? L"visible" : L"collapsed");
        RunOnUIThread([&]()
        {
            passwordBox->FontSize = fontSize;
            passwordBox->Width = width;
        });
        const std::wstring expectedState = expectVisible ? L"ButtonVisible" : L"ButtonCollapsed";
        const auto matches = [&](const RevealState& s) { return std::abs(s.actualWidth - width) <= c_layoutTolerance && s.buttonState == expectedState; };
        RevealState state = ReadRevealState(passwordBox);
        int stableSamples = matches(state) ? 1 : 0;
        const auto deadline = std::chrono::steady_clock::now() + 5s;
        while (stableSamples < c_stableSamples && std::chrono::steady_clock::now() < deadline)
        {
            ::Sleep(50);
            state = ReadRevealState(passwordBox);
            stableSamples = matches(state) ? stableSamples + 1 : 0;
        }
        VERIFY_ARE_EQUAL(c_stableSamples, stableSamples, L"The width and the reveal button state stay settled");
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(state.actualWidth - width), c_layoutTolerance);
        VERIFY_ARE_EQUAL(expectedState, state.buttonState);
        VERIFY_IS_TRUE(state.buttonFound);
        VERIFY_ARE_EQUAL(expectVisible, state.buttonVisible);
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), state.password);
        VERIFY_ARE_EQUAL(static_cast<int>(xaml::FocusState::Keyboard), static_cast<int>(state.focusState));
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace PasswordBox {

    bool PasswordBoxValidationLayoutIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PasswordBoxValidationLayoutIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PasswordBoxValidationLayoutIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PasswordBoxValidationLayoutIntegrationTests::VerifyNegativeMaxLengthAndStringResourcePasswordCharValidation()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto passwordBox = ref new xaml_controls::PasswordBox();
            passwordBox->MaxLength = 5;

            HRESULT hr = S_OK;
            try
            {
                passwordBox->MaxLength = -1;
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            LOG_OUTPUT(L"MaxLength = -1 -> 0x%08x, MaxLength now %d", hr, passwordBox->MaxLength);
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
            VERIFY_ARE_EQUAL(5, passwordBox->MaxLength);

            // 0 means "no limit" and is the smallest valid value.
            passwordBox->MaxLength = 0;
            VERIFY_ARE_EQUAL(0, passwordBox->MaxLength);
        });

        // The test infrastructure loads XAML through an XBFv2 stream by default; cover the direct ObjectWriter route too.
        for (bool enforceXbfV2Stream : { true, false })
        {
            RuntimeEnabledFeatureOverride xbfRoute(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%d", enforceXbfV2Stream ? 1 : 0);

            xaml::FrameworkElement^ root = nullptr;
            const HRESULT loadHr = LoadPanel(ResourceMarkup(L"<x:String x:Key='pc'>#</x:String>") + L"<PasswordBox x:Name='pb' PasswordChar='{StaticResource pc}'/>", &root);
            bool passwordBoxFound = false;
            std::wstring passwordChar;
            RunOnUIThread([&]()
            {
                auto passwordBox = root ? dynamic_cast<xaml_controls::PasswordBox^>(root->FindName(L"pb")) : nullptr;
                passwordBoxFound = passwordBox != nullptr;
                passwordChar = passwordBox ? ToStd(passwordBox->PasswordChar) : std::wstring();
                root = nullptr;
            });
            VERIFY_ARE_EQUAL(S_OK, loadHr);
            VERIFY_IS_TRUE(passwordBoxFound);
            VERIFY_ARE_EQUAL(std::wstring(L"#"), passwordChar);

            DisableErrorReportingScopeGuard disableErrors;
            for (const wchar_t* resource : { L"<x:String x:Key='pc'>ab</x:String>", L"<x:String x:Key='pc'></x:String>" })
            {
                LOG_OUTPUT(L"Resource %s", resource);
                xaml::FrameworkElement^ rejected = nullptr;
                const HRESULT rejectedHr = LoadPanel(ResourceMarkup(resource) + L"<PasswordBox PasswordChar='{StaticResource pc}'/>", &rejected);
                const bool rejectedLoaded = rejected != nullptr;

                // The resource itself is valid: the rejection comes from the PasswordChar validation.
                xaml::FrameworkElement^ accepted = nullptr;
                const HRESULT acceptedHr = LoadPanel(ResourceMarkup(resource) + L"<TextBlock Text='{StaticResource pc}'/>", &accepted);
                RunOnUIThread([&]()
                {
                    rejected = nullptr;
                    accepted = nullptr;
                });
                VERIFY_ARE_EQUAL(c_xamlParseFailed, rejectedHr);
                VERIFY_IS_FALSE(rejectedLoaded);
                VERIFY_ARE_EQUAL(S_OK, acceptedHr);
            }
        }
    }

    void PasswordBoxValidationLayoutIntegrationTests::VerifyRevealButtonFollowsFiveEmWidthThreshold()
    {
        TestCleanupWrapper cleanup;

        if (IsPasswordRevealDisabledByPolicy())
        {
            LOG_OUTPUT(L"The CredUI DisablePasswordReveal policy is set on this machine; the reveal button is never shown.");
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
            return;
        }

        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

        xaml_controls::PasswordBox^ passwordBox = nullptr;
        auto releasePasswordBox = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { passwordBox = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the PasswordBox on the UI thread failed.");
            }
        });
        // Leaves the box away from the 5em threshold before the cleanup waits for idle, also when a check failed.
        auto restoreSize = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (passwordBox)
                    {
                        passwordBox->FontSize = 20;
                        passwordBox->Width = 200;
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Restoring the PasswordBox size on the UI thread failed.");
            }
        });
        auto passwordChanged = std::make_shared<Event>();
        auto passwordChangedRegistration = CreateSafeEventRegistration(xaml_controls::PasswordBox, PasswordChanged);
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            passwordBox = ref new xaml_controls::PasswordBox();
            passwordBox->Width = 200;
            passwordBox->FontSize = 20;
            passwordBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            passwordBox->PasswordRevealMode = xaml_controls::PasswordRevealMode::Peek;
            passwordChangedRegistration.Attach(passwordBox, ref new xaml::RoutedEventHandler(
                [passwordChanged](Platform::Object^, xaml::RoutedEventArgs^) { passwordChanged->Set(); }));
            loadedRegistration.Attach(passwordBox, [loadedEvent]() { loadedEvent->Set(); });
            root->Children->Append(passwordBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        if (!TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
        }
        VERIFY_IS_TRUE(TestServices::WindowHelper->IsFocusedWindow);
        FocusTestHelper::EnsureFocus(passwordBox, xaml::FocusState::Keyboard);
        // Typing into the focused, empty box is what makes the reveal button available.
        TestServices::KeyboardHelper->PressKeySequence(L"abc");
        passwordChanged->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        VerifyRevealButtonAtSize(passwordBox, 20, 200, true);
        // 5em = 100 at FontSize 20: exactly 5em has no room for the button.
        VerifyRevealButtonAtSize(passwordBox, 20, 100, false);
        VerifyRevealButtonAtSize(passwordBox, 20, 101, true);
        VerifyRevealButtonAtSize(passwordBox, 20, 100, false);
        // The threshold scales with the font size: 5em = 150 at FontSize 30.
        VerifyRevealButtonAtSize(passwordBox, 30, 150, false);
        VerifyRevealButtonAtSize(passwordBox, 30, 151, true);

        RunOnUIThread([&]() { passwordChangedRegistration.Detach(); });
    }

} } } } } }
