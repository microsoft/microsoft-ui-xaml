// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "InputValidationCommandParentIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    namespace
    {
        // The test host's TextBox style has no input validation states, so the test supplies a template with the
        // validation state groups and the ErrorPresenter part of the framework's generic TextBox template.
        const wchar_t c_validationTextBoxTemplate[] =
            L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='TextBox'>"
            L"<Grid>"
            L"<VisualStateManager.VisualStateGroups>"
            L"<VisualStateGroup x:Name='InputValidationEnabledStates'>"
            L"<VisualState x:Name='CompactValidationEnabled'/><VisualState x:Name='InlineValidationEnabled'/><VisualState x:Name='ValidationDisabled'/>"
            L"</VisualStateGroup>"
            L"<VisualStateGroup x:Name='InputValidationErrorStates'>"
            L"<VisualState x:Name='CompactErrors'/><VisualState x:Name='InlineErrors'/><VisualState x:Name='ErrorsCleared'/>"
            L"</VisualStateGroup>"
            L"</VisualStateManager.VisualStateGroups>"
            L"<Grid.RowDefinitions><RowDefinition Height='Auto'/><RowDefinition Height='Auto'/></Grid.RowDefinitions>"
            L"<ScrollViewer x:Name='ContentElement' ZoomMode='Disabled' IsTabStop='False'/>"
            L"<ContentPresenter x:Name='ErrorPresenter' Grid.Row='1'/>"
            L"</Grid>"
            L"</ControlTemplate>";

        const wchar_t c_disabled[] = L"ValidationDisabled";

        uintptr_t GetIdentity(Platform::Object^ object)
        {
            Microsoft::WRL::ComPtr<IUnknown> identity;
            return (object != nullptr && SUCCEEDED(reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
                ? reinterpret_cast<uintptr_t>(identity.Get()) : 0;
        }

        xaml_controls::IInputValidationControl2^ AsControl2(xaml_controls::TextBox^ textBox)
        {
            return safe_cast<xaml_controls::IInputValidationControl2^>(textBox);
        }

        // Must be called on the UI thread.
        xaml_controls::TextBox^ CreateValidationTextBox(
            xaml_controls::ControlTemplate^ validationTemplate,
            xaml_controls::InputValidationMode mode,
            xaml_controls::InputValidationKind kind,
            xaml_controls::InputValidationCommand^ command)
        {
            auto textBox = ref new xaml_controls::TextBox();
            textBox->Template = validationTemplate;

            auto control = safe_cast<xaml_controls::IInputValidationControl^>(textBox);
            control->ErrorTemplate = nullptr;
            control->InputValidationMode = mode;
            control->InputValidationKind = kind;
            if (command != nullptr)
            {
                AsControl2(textBox)->ValidationCommand = command;
            }
            return textBox;
        }

        // Must be called on the UI thread. Name of the current state of a group of the TextBox template.
        Platform::String^ GetValidationStateName(xaml_controls::TextBox^ textBox, Platform::String^ groupName)
        {
            auto templateRoot = xaml_media::VisualTreeHelper::GetChildrenCount(textBox) < 1
                ? nullptr : dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(textBox, 0));
            if (templateRoot == nullptr)
            {
                return L"<no template root>";
            }

            auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
            for (unsigned int i = 0; i < groups->Size; ++i)
            {
                auto group = groups->GetAt(i);
                if (group->Name == groupName)
                {
                    return group->CurrentState ? group->CurrentState->Name : ref new Platform::String(L"<no current state>");
                }
            }
            return L"<no group>";
        }

        // Must be called on the UI thread. Nothing is checked when expectedEnabledState is null. An enabled TextBox
        // without errors must be in ErrorsCleared; the error group of a disabled TextBox is not checked.
        void VerifyValidationStates(xaml_controls::TextBox^ textBox, const wchar_t* textBoxName, const wchar_t* expectedEnabledState)
        {
            if (expectedEnabledState == nullptr)
            {
                return;
            }

            auto enabledState = GetValidationStateName(textBox, L"InputValidationEnabledStates");
            LOG_OUTPUT(L"%s: InputValidationEnabledStates = %s", textBoxName, enabledState->Data());
            VERIFY_ARE_EQUAL(ref new Platform::String(expectedEnabledState), enabledState);

            if (wcscmp(expectedEnabledState, c_disabled) != 0)
            {
                VERIFY_ARE_EQUAL(ref new Platform::String(L"ErrorsCleared"), GetValidationStateName(textBox, L"InputValidationErrorStates"));
            }

            VERIFY_IS_FALSE(safe_cast<xaml_controls::IInputValidationControl^>(textBox)->HasValidationErrors);
        }
    }

    bool InputValidationCommandParentIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool InputValidationCommandParentIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool InputValidationCommandParentIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void InputValidationCommandParentIntegrationTests::AttachedCommandModeAndKindResolveTextBoxValidationStates()
    {
        TestCleanupWrapper cleanup;

        using xaml_controls::InputValidationKind;
        using xaml_controls::InputValidationMode;

        xaml_controls::InputValidationCommand^ command = nullptr;
        xaml_controls::TextBox^ textBoxA = nullptr;
        xaml_controls::TextBox^ textBoxB = nullptr;
        xaml_controls::TextBox^ textBoxC = nullptr;

        const wchar_t* const compact = L"CompactValidationEnabled";
        const wchar_t* const inlineEnabled = L"InlineValidationEnabled";
        const wchar_t* const disabled = c_disabled;

        RunOnUIThread([&]()
        {
            auto validationTemplate = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_validationTextBoxTemplate)));

            command = ref new xaml_controls::InputValidationCommand();
            VERIFY_ARE_EQUAL(InputValidationMode::Default, command->InputValidationMode);
            VERIFY_ARE_EQUAL(InputValidationKind::Auto, command->InputValidationKind);

            // A: validation enabled, compact. B: validation disabled, inline. Both share the command; C has none.
            textBoxA = CreateValidationTextBox(validationTemplate, InputValidationMode::Auto, InputValidationKind::Compact, command);
            textBoxB = CreateValidationTextBox(validationTemplate, InputValidationMode::Disabled, InputValidationKind::Inline, command);
            textBoxC = CreateValidationTextBox(validationTemplate, InputValidationMode::Auto, InputValidationKind::Compact, nullptr);

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(textBoxA);
            root->Children->Append(textBoxB);
            root->Children->Append(textBoxC);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(GetIdentity(command), GetIdentity(AsControl2(textBoxA)->ValidationCommand));
            VERIFY_ARE_EQUAL(GetIdentity(command), GetIdentity(AsControl2(textBoxB)->ValidationCommand));
            VERIFY_IS_NULL(AsControl2(textBoxC)->ValidationCommand);
        });

        // Each change returns after reading the written value back.
        auto setCommandMode = [&](InputValidationMode mode) -> std::function<void()>
        {
            return [&command, mode]()
            {
                command->InputValidationMode = mode;
                VERIFY_ARE_EQUAL(mode, command->InputValidationMode);
            };
        };
        auto setCommandKind = [&](InputValidationKind kind) -> std::function<void()>
        {
            return [&command, kind]()
            {
                command->InputValidationKind = kind;
                VERIFY_ARE_EQUAL(kind, command->InputValidationKind);
            };
        };
        auto setOwnMode = [](xaml_controls::TextBox^& textBox, InputValidationMode mode) -> std::function<void()>
        {
            return [&textBox, mode]() { safe_cast<xaml_controls::IInputValidationControl^>(textBox)->InputValidationMode = mode; };
        };
        auto setOwnKind = [](xaml_controls::TextBox^& textBox, InputValidationKind kind) -> std::function<void()>
        {
            return [&textBox, kind]() { safe_cast<xaml_controls::IInputValidationControl^>(textBox)->InputValidationKind = kind; };
        };

        // After each change: the InputValidationEnabledStates of A, B and C (null: not checked).
        // A change of the command's own InputValidationMode/Kind is not followed by a state check: the attached TextBoxes
        // keep their previous validation visual state until one of their own validation properties changes (observed on
        // the VM). Each TextBox property change below re-resolves the state from the command's current values.
        struct Step
        {
            const wchar_t* description;
            std::function<void()> change;
            const wchar_t* expectedA;
            const wchar_t* expectedB;
            const wchar_t* expectedC;
        };

        const Step steps[] =
        {
            { L"Initial: the Default/Auto command defers to each TextBox's own settings.", []() {}, compact, disabled, compact },
            { L"Command Kind Inline.", setCommandKind(InputValidationKind::Inline), nullptr, nullptr, compact },
            { L"Command Mode Disabled.", setCommandMode(InputValidationMode::Disabled), nullptr, nullptr, compact },
            { L"B's own Kind Compact: with the command in Disabled mode B stays disabled.", setOwnKind(textBoxB, InputValidationKind::Compact), nullptr, disabled, compact },
            { L"A's own Kind Inline: the command's Disabled mode wins over A's own Auto mode.", setOwnKind(textBoxA, InputValidationKind::Inline), disabled, nullptr, compact },
            { L"Command Mode Auto.", setCommandMode(InputValidationMode::Auto), nullptr, nullptr, compact },
            { L"B's own Kind Inline: the command's Auto mode enables B (own mode Disabled) and its Inline kind wins.", setOwnKind(textBoxB, InputValidationKind::Inline), nullptr, inlineEnabled, compact },
            { L"Command Kind Compact.", setCommandKind(InputValidationKind::Compact), nullptr, nullptr, compact },
            { L"A's own Mode Disabled: the command's Auto mode still wins.", setOwnMode(textBoxA, InputValidationMode::Disabled), compact, nullptr, nullptr },
            { L"Command Mode Default.", setCommandMode(InputValidationMode::Default), nullptr, nullptr, compact },
            { L"A's own Mode Auto: with the command in Default mode A's own mode enables it.", setOwnMode(textBoxA, InputValidationMode::Auto), compact, nullptr, nullptr },
            { L"Command Kind Inline.", setCommandKind(InputValidationKind::Inline), nullptr, nullptr, nullptr },
            { L"A's own Kind Auto: the command's Inline kind is used.", setOwnKind(textBoxA, InputValidationKind::Auto), inlineEnabled, nullptr, nullptr },
            { L"Command Kind Auto.", setCommandKind(InputValidationKind::Auto), nullptr, nullptr, nullptr },
            { L"B's own Mode Auto enables B with its own Inline kind.", setOwnMode(textBoxB, InputValidationMode::Auto), nullptr, inlineEnabled, nullptr },
            { L"Remove the command from A.", [&]()
                {
                    AsControl2(textBoxA)->ValidationCommand = nullptr;
                    VERIFY_IS_NULL(AsControl2(textBoxA)->ValidationCommand);
                }, nullptr, nullptr, nullptr },
            { L"Command Kind Inline.", setCommandKind(InputValidationKind::Inline), nullptr, nullptr, compact },
            { L"A's own Kind Compact again: without the command A uses its own Compact kind.", setOwnKind(textBoxA, InputValidationKind::Compact), compact, nullptr, compact },
            { L"B's own Kind Compact: B (still attached) uses the command's Inline kind.", setOwnKind(textBoxB, InputValidationKind::Compact), compact, inlineEnabled, compact },
        };

        for (const auto& step : steps)
        {
            LOG_OUTPUT(L"%s", step.description);
            RunOnUIThread([&]() { step.change(); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VerifyValidationStates(textBoxA, L"A", step.expectedA);
                VerifyValidationStates(textBoxB, L"B", step.expectedB);
                VerifyValidationStates(textBoxC, L"C", step.expectedC);
            });
        }

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(GetIdentity(command), GetIdentity(AsControl2(textBoxB)->ValidationCommand));
            AsControl2(textBoxB)->ValidationCommand = nullptr;
        });
    }

} } } } } }
