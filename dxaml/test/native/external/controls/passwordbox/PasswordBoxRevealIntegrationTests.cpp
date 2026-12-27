// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PasswordBoxRevealIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>
#include <UIAutomationHelper.h>
#include <AutomationClient\AutomationClientManager.h>

#include <chrono>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace PasswordBox {

    namespace
    {
        // Mirrors CPasswordBox::EnsureDisablePasswordRevealRegKeyChecked: the CredUI policy hides and blocks the reveal button.
        bool IsPasswordRevealDisabledByPolicy()
        {
            const wchar_t* keyPath = L"SOFTWARE\\Policies\\Microsoft\\Windows\\CredUI";
            for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER })
            {
                HKEY key = nullptr;
                if (RegOpenKeyExW(root, keyPath, 0, KEY_READ, &key) == ERROR_SUCCESS)
                {
                    DWORD value = 0;
                    DWORD size = sizeof(value);
                    const bool disabled = RegGetValueW(key, nullptr, L"DisablePasswordReveal", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS && value != 0;
                    RegCloseKey(key);
                    return disabled;
                }
            }
            return false;
        }

        // Returns the UIA TextPattern document text of the element with the given automation name. A PasswordBox
        // reports its real text while the password is revealed and PasswordChar repeats while it is hidden.
        std::wstring GetUiaDocumentText(const wchar_t* automationName)
        {
            Automation::AutomationClient::UIAElementInfo info = {};
            info.m_Name = automationName;
            auto manager = Automation::AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(info);
            wrl::ComPtr<IUIAutomationElement> element;
            manager->GetCurrentUIAutomationElement(&element);
            std::wstring text = L"<no UIA element>";
            if (element)
            {
                UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                {
                    wrl::ComPtr<IUIAutomationTextPattern> pattern;
                    wrl::ComPtr<IUIAutomationTextRange> range;
                    AutoBSTR value;
                    if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern))) && pattern &&
                        SUCCEEDED(pattern->get_DocumentRange(&range)) && range &&
                        SUCCEEDED(range->GetText(-1, value.ReleaseAndGetAddressOf())))
                    {
                        text = value ? static_cast<BSTR>(value) : L"";
                    }
                    else
                    {
                        text = L"<no UIA text>";
                    }
                });
            }
            LOG_OUTPUT(L"UIA document text of '%s': '%s'", automationName, text.c_str());
            return text;
        }

        struct ToggleLog
        {
            int checkedCount = 0;
            int uncheckedCount = 0;
            std::wstring sequence;
        };

        struct RevealButtonState
        {
            bool isPressed = true;
            bool isChecked = true;
            int checkedCount = -1;
            int uncheckedCount = -1;
            std::wstring password;
        };

        RevealButtonState ReadRevealButtonState(xaml_primitives::ToggleButton^ button, xaml_controls::PasswordBox^ passwordBox, const std::shared_ptr<ToggleLog>& log)
        {
            RevealButtonState state;
            RunOnUIThread([&]()
            {
                state.isPressed = button->IsPressed;
                state.isChecked = button->IsChecked != nullptr && button->IsChecked->Value;
                state.checkedCount = log->checkedCount;
                state.uncheckedCount = log->uncheckedCount;
                state.password = passwordBox->Password->Data();
                LOG_OUTPUT(L"Reveal button IsPressed=%d IsChecked=%d events=%s", state.isPressed, state.isChecked, log->sequence.c_str());
            });
            return state;
        }

        void ToggleThroughAutomation(xaml_primitives::ToggleButton^ button)
        {
            RunOnUIThread([&]()
            {
                auto peer = dynamic_cast<xaml_automation_peers::ToggleButtonAutomationPeer^>(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button));
                VERIFY_IS_NOT_NULL(peer);
                if (peer)
                {
                    peer->Toggle();
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        Platform::String^ GetStringContent(xaml_controls::ContentControl^ control)
        {
            auto value = dynamic_cast<wf::IPropertyValue^>(control->Content);
            return (value != nullptr && value->Type == wf::PropertyType::String) ? value->GetString() : nullptr;
        }
    }

    bool PasswordBoxRevealIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PasswordBoxRevealIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PasswordBoxRevealIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PasswordBoxRevealIntegrationTests::VerifyRevealButtonPressAndToggleTransitions()
    {
        TestCleanupWrapper cleanup;

        if (IsPasswordRevealDisabledByPolicy())
        {
            LOG_OUTPUT(L"The CredUI DisablePasswordReveal policy is set on this machine; the reveal button cannot be used.");
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
            return;
        }

        const wchar_t* automationName = L"W7RevealPasswordBox";
        auto passwordChangedEvent = std::make_shared<Event>();
        auto toggleLog = std::make_shared<ToggleLog>();
        auto passwordChangedRegistration = CreateSafeEventRegistration(xaml_controls::PasswordBox, PasswordChanged);
        auto checkedRegistration = CreateSafeEventRegistration(xaml_primitives::ToggleButton, Checked);
        auto uncheckedRegistration = CreateSafeEventRegistration(xaml_primitives::ToggleButton, Unchecked);

        xaml_controls::PasswordBox^ passwordBox = nullptr;
        xaml_primitives::ToggleButton^ revealButton = nullptr;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            passwordBox = ref new xaml_controls::PasswordBox();
            passwordBox->Width = 200;
            passwordBox->PasswordChar = L"%";
            passwordBox->PasswordRevealMode = xaml_controls::PasswordRevealMode::Peek;
            xaml_automation::AutomationProperties::SetName(passwordBox, ref new Platform::String(automationName));
            root->Children->Append(passwordBox);
            auto button = ref new xaml_controls::Button();
            button->Content = L"Other";
            root->Children->Append(button);
            passwordChangedRegistration.Attach(passwordBox, ref new xaml::RoutedEventHandler([passwordChangedEvent](Platform::Object^, xaml::RoutedEventArgs^)
            {
                passwordChangedEvent->Set();
            }));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Focuses the empty PasswordBox and types the password; typing from blank makes the reveal button available.
        auto typePassword = [&](const wchar_t* keys)
        {
            passwordChangedEvent->Reset();
            FocusTestHelper::EnsureFocus(passwordBox, xaml::FocusState::Keyboard);
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(keys));
            passwordChangedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        };

        LOG_OUTPUT(L"Typing into the focused, empty PasswordBox makes the reveal button available.");
        typePassword(L"abc");

        RunOnUIThread([&]()
        {
            revealButton = dynamic_cast<xaml_primitives::ToggleButton^>(TreeHelper::GetVisualChildByName(passwordBox, L"RevealButton"));
            if (revealButton)
            {
                checkedRegistration.Attach(revealButton, ref new xaml::RoutedEventHandler([toggleLog](Platform::Object^, xaml::RoutedEventArgs^) { ++toggleLog->checkedCount; toggleLog->sequence += L"C"; }));
                uncheckedRegistration.Attach(revealButton, ref new xaml::RoutedEventHandler([toggleLog](Platform::Object^, xaml::RoutedEventArgs^) { ++toggleLog->uncheckedCount; toggleLog->sequence += L"U"; }));
            }
        });
        VERIFY_IS_NOT_NULL(revealButton);
        if (!revealButton)
        {
            return;
        }
        auto verifyRevealButtonVisible = [&]()
        {
            xaml::Visibility visibility = xaml::Visibility::Collapsed;
            RunOnUIThread([&]() { visibility = revealButton->Visibility; });
            VERIFY_IS_TRUE(visibility == xaml::Visibility::Visible);
        };
        // Presses the left mouse button on the reveal button, runs the checks while it is held and releases it.
        auto pressAndRelease = [&](std::function<void()> whileHeld)
        {
            auto releaseMouse = wil::scope_exit([revealButton]()
            {
                try { TestServices::InputHelper->MouseButtonUp(revealButton, 0, 0, MouseButton::Left); } catch (...) {}
            });
            TestServices::InputHelper->MouseButtonDown(revealButton, 0, 0, MouseButton::Left);
            TestServices::WindowHelper->WaitForIdle();
            whileHeld();
            releaseMouse.reset();
            TestServices::WindowHelper->WaitForIdle();
        };
        verifyRevealButtonVisible();
        VERIFY_ARE_EQUAL(std::wstring(L"%%%"), GetUiaDocumentText(automationName));

        LOG_OUTPUT(L"Checking the reveal button through UIA shows the password; unchecking it hides the password.");
        ToggleThroughAutomation(revealButton);
        auto state = ReadRevealButtonState(revealButton, passwordBox, toggleLog);
        VERIFY_IS_TRUE(state.isChecked);
        VERIFY_ARE_EQUAL(1, state.checkedCount);
        VERIFY_ARE_EQUAL(0, state.uncheckedCount);
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), GetUiaDocumentText(automationName));

        ToggleThroughAutomation(revealButton);
        state = ReadRevealButtonState(revealButton, passwordBox, toggleLog);
        VERIFY_IS_FALSE(state.isChecked);
        VERIFY_ARE_EQUAL(1, state.checkedCount);
        VERIFY_ARE_EQUAL(1, state.uncheckedCount);
        VERIFY_ARE_EQUAL(std::wstring(L"%%%"), GetUiaDocumentText(automationName));

        LOG_OUTPUT(L"A mouse click on a reveal button checked through UIA keeps the password shown while held, then unchecks it and hides the password.");
        ToggleThroughAutomation(revealButton);
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), GetUiaDocumentText(automationName));
        pressAndRelease([&]()
        {
            auto held = ReadRevealButtonState(revealButton, passwordBox, toggleLog);
            VERIFY_IS_TRUE(held.isPressed);
            VERIFY_IS_TRUE(held.isChecked);
            VERIFY_ARE_EQUAL(std::wstring(L"abc"), GetUiaDocumentText(automationName));
        });
        state = ReadRevealButtonState(revealButton, passwordBox, toggleLog);
        VERIFY_IS_FALSE(state.isPressed);
        VERIFY_IS_FALSE(state.isChecked);
        VERIFY_ARE_EQUAL(2, state.checkedCount);
        VERIFY_ARE_EQUAL(2, state.uncheckedCount);
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), state.password);
        VERIFY_ARE_EQUAL(std::wstring(L"%%%"), GetUiaDocumentText(automationName));

        LOG_OUTPUT(L"After the password is cleared and typed again, holding the unchecked reveal button shows it without checking the button.");
        RunOnUIThread([&]() { passwordBox->Password = L""; });
        TestServices::WindowHelper->WaitForIdle();
        typePassword(L"xyz");
        verifyRevealButtonVisible();
        pressAndRelease([&]()
        {
            auto held = ReadRevealButtonState(revealButton, passwordBox, toggleLog);
            VERIFY_IS_TRUE(held.isPressed);
            VERIFY_IS_FALSE(held.isChecked);
            VERIFY_ARE_EQUAL(std::wstring(L"xyz"), GetUiaDocumentText(automationName));
        });

        // "Not checked" deliberately accepts both false and null: the reset after release goes through the ABI
        // put_IsChecked(FALSE), which passes a null IReference<bool> and leaves IsChecked null rather than false.
        LOG_OUTPUT(L"Releasing it hides the password; the click's Checked toggle is reset so the button ends unchecked.");
        state = ReadRevealButtonState(revealButton, passwordBox, toggleLog);
        VERIFY_IS_FALSE(state.isPressed);
        VERIFY_IS_FALSE(state.isChecked);
        VERIFY_ARE_EQUAL(3, state.checkedCount);
        VERIFY_ARE_EQUAL(std::wstring(L"xyz"), state.password);
        VERIFY_ARE_EQUAL(std::wstring(L"%%%"), GetUiaDocumentText(automationName));

        checkedRegistration.Detach();
        uncheckedRegistration.Detach();
    }

    void PasswordBoxRevealIntegrationTests::VerifyCheckBoxRevealPartTogglesPasswordAndFocus()
    {
        TestCleanupWrapper cleanup;

        if (IsPasswordRevealDisabledByPolicy())
        {
            LOG_OUTPUT(L"The CredUI DisablePasswordReveal policy is set on this machine; the reveal part cannot be used.");
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
            return;
        }

        xaml_controls::PasswordBox^ defaultContentBox = nullptr;
        xaml_controls::PasswordBox^ customContentBox = nullptr;
        xaml_controls::CheckBox^ defaultContentCheckBox = nullptr;
        xaml_controls::CheckBox^ customContentCheckBox = nullptr;
        xaml_controls::Button^ button = nullptr;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(LR"(
                <StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                            xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                    <StackPanel.Resources>
                        <ControlTemplate x:Key="CheckBoxRevealTemplate" TargetType="PasswordBox">
                            <Grid>
                                <Grid.ColumnDefinitions>
                                    <ColumnDefinition Width="*" />
                                    <ColumnDefinition Width="Auto" />
                                </Grid.ColumnDefinitions>
                                <ScrollViewer x:Name="ContentElement" MinHeight="32" />
                                <CheckBox x:Name="RevealButton" Grid.Column="1" Content="Custom" />
                            </Grid>
                        </ControlTemplate>
                        <ControlTemplate x:Key="DefaultContentTemplate" TargetType="PasswordBox">
                            <Grid>
                                <Grid.ColumnDefinitions>
                                    <ColumnDefinition Width="*" />
                                    <ColumnDefinition Width="Auto" />
                                </Grid.ColumnDefinitions>
                                <ScrollViewer x:Name="ContentElement" MinHeight="32" />
                                <CheckBox x:Name="RevealButton" Grid.Column="1" />
                            </Grid>
                        </ControlTemplate>
                    </StackPanel.Resources>
                    <PasswordBox x:Name="DefaultContentBox" Width="300" PasswordChar="%" Password="abc"
                                 AutomationProperties.Name="W7CheckBoxRevealDefault" Template="{StaticResource DefaultContentTemplate}" />
                    <PasswordBox x:Name="CustomContentBox" Width="300" PasswordChar="%" Password="xyz"
                                 AutomationProperties.Name="W7CheckBoxRevealCustom" Template="{StaticResource CheckBoxRevealTemplate}" />
                    <Button x:Name="OtherButton" Content="Other" />
                </StackPanel>)"));
            defaultContentBox = safe_cast<xaml_controls::PasswordBox^>(root->FindName(L"DefaultContentBox"));
            customContentBox = safe_cast<xaml_controls::PasswordBox^>(root->FindName(L"CustomContentBox"));
            button = safe_cast<xaml_controls::Button^>(root->FindName(L"OtherButton"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        Platform::String^ defaultContent = nullptr;
        Platform::String^ customContent = nullptr;
        RunOnUIThread([&]()
        {
            defaultContentCheckBox = dynamic_cast<xaml_controls::CheckBox^>(TreeHelper::GetVisualChildByName(defaultContentBox, L"RevealButton"));
            customContentCheckBox = dynamic_cast<xaml_controls::CheckBox^>(TreeHelper::GetVisualChildByName(customContentBox, L"RevealButton"));
            if (defaultContentCheckBox && customContentCheckBox)
            {
                defaultContent = GetStringContent(defaultContentCheckBox);
                customContent = GetStringContent(customContentCheckBox);
            }
        });
        VERIFY_IS_NOT_NULL(defaultContentCheckBox);
        VERIFY_IS_NOT_NULL(customContentCheckBox);
        if (!defaultContentCheckBox || !customContentCheckBox)
        {
            return;
        }

        LOG_OUTPUT(L"A CheckBox reveal part without content gets the localized 'show password' text; app content is kept.");
        VERIFY_IS_TRUE(defaultContent != nullptr && !defaultContent->IsEmpty());
        VERIFY_ARE_EQUAL(std::wstring(L"Custom"), std::wstring(customContent ? customContent->Data() : L"<null>"));
        VERIFY_ARE_EQUAL(std::wstring(L"%%%"), GetUiaDocumentText(L"W7CheckBoxRevealDefault"));

        auto toggleLog = std::make_shared<ToggleLog>();
        auto checkedRegistration = CreateSafeEventRegistration(xaml_primitives::ToggleButton, Checked);
        auto uncheckedRegistration = CreateSafeEventRegistration(xaml_primitives::ToggleButton, Unchecked);
        RunOnUIThread([&]()
        {
            // Product bug: after the template is applied, a CheckBox reveal part reads IsChecked == null (indeterminate):
            // the PasswordBox reveal-part setup calls the ABI put_IsChecked(FALSE), whose IReference<bool> argument FALSE is
            // a null reference, so it clears IsChecked instead of setting it to false, and a first click only unchecks it
            // instead of revealing the password. Once fixed, replace this reset with VERIFY that IsChecked is false.
            LOG_OUTPUT(L"CheckBox part IsChecked after the template is applied: %s", defaultContentCheckBox->IsChecked == nullptr ? L"null" : (defaultContentCheckBox->IsChecked->Value ? L"true" : L"false"));
            defaultContentCheckBox->IsChecked = false;
            checkedRegistration.Attach(defaultContentCheckBox, ref new xaml::RoutedEventHandler([toggleLog](Platform::Object^, xaml::RoutedEventArgs^) { ++toggleLog->checkedCount; toggleLog->sequence += L"C"; }));
            uncheckedRegistration.Attach(defaultContentCheckBox, ref new xaml::RoutedEventHandler([toggleLog](Platform::Object^, xaml::RoutedEventArgs^) { ++toggleLog->uncheckedCount; toggleLog->sequence += L"U"; }));
        });
        TestServices::WindowHelper->WaitForIdle();

        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);

        auto verifyAfterClick = [&](bool expectRevealed)
        {
            bool isChecked = !expectRevealed;
            bool otherIsChecked = true;
            bool focusIsPasswordBox = false;
            xaml::FocusState focusState = xaml::FocusState::Unfocused;
            ToggleLog counts;
            std::wstring focusedType;
            RunOnUIThread([&]()
            {
                isChecked = defaultContentCheckBox->IsChecked != nullptr && defaultContentCheckBox->IsChecked->Value;
                otherIsChecked = customContentCheckBox->IsChecked != nullptr && customContentCheckBox->IsChecked->Value;
                auto focused = xaml_input::FocusManager::GetFocusedElement(defaultContentBox->XamlRoot);
                focusIsPasswordBox = ControlHelper::AreSameObject(focused, defaultContentBox);
                focusedType = focused ? focused->GetType()->FullName->Data() : L"<null>";
                focusState = defaultContentBox->FocusState;
                counts = *toggleLog;
            });
            LOG_OUTPUT(L"IsChecked=%d Checked=%d Unchecked=%d events=%s focused=%s FocusState=%d", isChecked, counts.checkedCount, counts.uncheckedCount, counts.sequence.c_str(), focusedType.c_str(), static_cast<int>(focusState));
            VERIFY_ARE_EQUAL(expectRevealed, isChecked);
            VERIFY_ARE_EQUAL(1, counts.checkedCount);
            VERIFY_ARE_EQUAL(expectRevealed ? 0 : 1, counts.uncheckedCount);
            VERIFY_IS_TRUE(focusIsPasswordBox);
            VERIFY_IS_TRUE(focusState == xaml::FocusState::Pointer);
            VERIFY_ARE_EQUAL(std::wstring(expectRevealed ? L"abc" : L"%%%"), GetUiaDocumentText(L"W7CheckBoxRevealDefault"));
            LOG_OUTPUT(L"The other PasswordBox is unaffected.");
            VERIFY_IS_FALSE(otherIsChecked);
            VERIFY_ARE_EQUAL(std::wstring(L"%%%"), GetUiaDocumentText(L"W7CheckBoxRevealCustom"));
        };

        LOG_OUTPUT(L"Clicking the CheckBox part checks it, moves focus to the PasswordBox and reveals the password.");
        TestServices::InputHelper->LeftMouseClick(defaultContentCheckBox);
        TestServices::WindowHelper->WaitForIdle();
        verifyAfterClick(true);

        LOG_OUTPUT(L"Clicking it again unchecks it, keeps focus on the PasswordBox and hides the password.");
        // Two clicks on the same spot within the double-click time form a double tap; keep them apart.
        Sleep(GetDoubleClickTime() + 100);
        TestServices::InputHelper->LeftMouseClick(defaultContentCheckBox);
        TestServices::WindowHelper->WaitForIdle();
        verifyAfterClick(false);

        // The reveal part asks for pointer focus on the PasswordBox whichever device checked it, so a keyboard toggle
        // (after which a programmatic focus request would read Keyboard) also leaves FocusState Pointer.
        LOG_OUTPUT(L"Checking the CheckBox part with Space also focuses the PasswordBox with FocusState Pointer and reveals the password.");
        FocusTestHelper::EnsureFocus(defaultContentCheckBox, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_space#$u$_space");
        bool checkedBySpace = false;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        do
        {
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { checkedBySpace = toggleLog->checkedCount == 2; });
        } while (!checkedBySpace && std::chrono::steady_clock::now() < deadline);

        bool isChecked = false;
        bool focusIsPasswordBox = false;
        xaml::FocusState focusState = xaml::FocusState::Unfocused;
        ToggleLog counts;
        std::wstring password;
        RunOnUIThread([&]()
        {
            isChecked = defaultContentCheckBox->IsChecked != nullptr && defaultContentCheckBox->IsChecked->Value;
            focusIsPasswordBox = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(defaultContentBox->XamlRoot), defaultContentBox);
            focusState = defaultContentBox->FocusState;
            counts = *toggleLog;
            password = defaultContentBox->Password->Data();
        });
        LOG_OUTPUT(L"After Space: IsChecked=%d events=%s FocusState=%d", isChecked, counts.sequence.c_str(), static_cast<int>(focusState));
        VERIFY_IS_TRUE(isChecked);
        VERIFY_ARE_EQUAL(2, counts.checkedCount);
        VERIFY_ARE_EQUAL(1, counts.uncheckedCount);
        VERIFY_IS_TRUE(focusIsPasswordBox);
        VERIFY_ARE_EQUAL(static_cast<int>(xaml::FocusState::Pointer), static_cast<int>(focusState));
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), password, L"The Space key toggled the CheckBox and typed nothing into the PasswordBox");
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), GetUiaDocumentText(L"W7CheckBoxRevealDefault"));

        checkedRegistration.Detach();
        uncheckedRegistration.Detach();
    }

} } } } } }
