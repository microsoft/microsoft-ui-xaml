// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlUICommandBindingCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Commanding {

    namespace
    {
        bool TextEquals(Platform::String^ expected, Platform::Object^ actual)
        {
            auto text = dynamic_cast<Platform::String^>(actual);
            return text && Platform::String::CompareOrdinal(expected, text) == 0;
        }

        xaml_data::Binding^ CreateBinding(Platform::Object^ source, Platform::String^ path)
        {
            auto binding = ref new xaml_data::Binding();
            binding->Source = source;
            binding->Path = ref new xaml::PropertyPath(path);
            return binding;
        }

        xaml_data::Binding^ CreateBinding(Platform::Object^ source)
        {
            return CreateBinding(source, L"Label");
        }

        xaml_input::KeyboardAccelerator^ CreateAccelerator(::Windows::System::VirtualKey key)
        {
            auto accelerator = ref new xaml_input::KeyboardAccelerator();
            accelerator->Key = key;
            accelerator->Modifiers = ::Windows::System::VirtualKeyModifiers::Control;
            return accelerator;
        }
    }

    bool XamlUICommandBindingCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlUICommandBindingCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlUICommandBindingCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlUICommandBindingCoverageIntegrationTests::VerifyCommandReplacementClearsOnlyBindingsToOldCommand()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ buttons[4] = {};
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            for (auto& button : buttons)
            {
                button = ref new xaml_controls::Button();
                root->Children->Append(button);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        unsigned int sizes[4] = { 99, 99, 99, 99 };
        bool appAcceleratorKept = false;
        RunOnUIThread([&]()
        {
            // Reading the command's accelerators materializes an empty collection.
            auto emptyCommand = ref new xaml_input::XamlUICommand();
            sizes[0] = emptyCommand->KeyboardAccelerators->Size;
            buttons[0]->Command = emptyCommand;
            auto appAccelerator = CreateAccelerator(::Windows::System::VirtualKey::K);
            buttons[0]->KeyboardAccelerators->Append(appAccelerator);
            buttons[0]->Command = nullptr;
            sizes[1] = buttons[0]->KeyboardAccelerators->Size;
            appAcceleratorKept = sizes[1] == 1 && ControlHelper::AreSameObject(appAccelerator, buttons[0]->KeyboardAccelerators->GetAt(0));

            // Positive control: accelerators bound from a non-empty command go away with the command.
            auto command = ref new xaml_input::XamlUICommand();
            command->KeyboardAccelerators->Append(CreateAccelerator(::Windows::System::VirtualKey::J));
            buttons[1]->Command = command;
            sizes[2] = buttons[1]->KeyboardAccelerators->Size;
            buttons[1]->Command = nullptr;
            sizes[3] = buttons[1]->KeyboardAccelerators->Size;
        });
        LOG_OUTPUT(L"A command with an empty accelerator collection neither binds nor clears the button's own accelerators.");
        VERIFY_ARE_EQUAL(0u, sizes[0]);
        VERIFY_ARE_EQUAL(1u, sizes[1]);
        VERIFY_IS_TRUE(appAcceleratorKept);
        VERIFY_ARE_EQUAL(1u, sizes[2]);
        VERIFY_ARE_EQUAL(0u, sizes[3]);

        HRESULT replaceResult = E_UNEXPECTED;
        bool before[2] = {};
        bool after[5] = {};
        bool afterSourceChanges[2] = {};
        RunOnUIThread([&]()
        {
            auto button = buttons[2];
            auto oldCommand = ref new xaml_input::XamlUICommand();
            oldCommand->Label = L"One";
            auto newCommand = ref new xaml_input::XamlUICommand();
            newCommand->Label = L"Two";
            newCommand->Description = L"Desc2";
            auto helper = ref new xaml_input::XamlUICommand();
            helper->Label = L"HelperTip";

            button->Command = oldCommand;
            // Each app binding has an explicit Source: a source-less app binding on these properties makes a command change fail.
            button->SetBinding(xaml_controls::ContentControl::ContentProperty, CreateBinding(oldCommand));
            button->SetBinding(xaml_controls::ToolTipService::ToolTipProperty, CreateBinding(helper));
            before[0] = TextEquals(L"One", button->Content);
            before[1] = TextEquals(L"HelperTip", xaml_controls::ToolTipService::GetToolTip(button));
            try
            {
                button->Command = newCommand;
                replaceResult = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                replaceResult = e->HResult;
                return;
            }
            after[0] = TextEquals(L"Two", button->Content);
            after[1] = button->GetBindingExpression(xaml_controls::ContentControl::ContentProperty) == nullptr;
            after[2] = TextEquals(L"HelperTip", xaml_controls::ToolTipService::GetToolTip(button));
            after[3] = button->GetBindingExpression(xaml_controls::ToolTipService::ToolTipProperty) != nullptr;
            after[4] = TextEquals(L"Desc2", xaml_automation::AutomationProperties::GetHelpText(button));
            oldCommand->Label = L"Changed";
            newCommand->Label = L"Three";
            helper->Label = L"HelperTip2";
            afterSourceChanges[0] = TextEquals(L"Three", button->Content);
            afterSourceChanges[1] = TextEquals(L"HelperTip2", xaml_controls::ToolTipService::GetToolTip(button));
        });
        TestServices::WindowHelper->WaitForIdle();

        // HelpText's "if unset" check reads the effective value, so an app binding to the old command that is not
        // cleared keeps its old text and blocks the new command's Description.
        HRESULT helpTextReplaceResult = E_UNEXPECTED;
        bool helpTextBefore[2] = {};
        bool helpTextAfter[2] = {};
        bool helpTextAfterSourceChanges[2] = {};
        RunOnUIThread([&]()
        {
            auto button = buttons[3];
            auto oldCommand = ref new xaml_input::XamlUICommand();
            oldCommand->Description = L"OldDesc";
            auto newCommand = ref new xaml_input::XamlUICommand();
            newCommand->Description = L"NewDesc";

            button->Command = oldCommand;
            button->SetBinding(xaml_automation::AutomationProperties::HelpTextProperty, CreateBinding(oldCommand, L"Description"));
            oldCommand->Description = L"OldDesc2";
            helpTextBefore[0] = TextEquals(L"OldDesc2", xaml_automation::AutomationProperties::GetHelpText(button));
            helpTextBefore[1] = button->GetBindingExpression(xaml_automation::AutomationProperties::HelpTextProperty) != nullptr;
            try
            {
                button->Command = newCommand;
                helpTextReplaceResult = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                helpTextReplaceResult = e->HResult;
                return;
            }
            helpTextAfter[0] = TextEquals(L"NewDesc", xaml_automation::AutomationProperties::GetHelpText(button));
            helpTextAfter[1] = button->GetBindingExpression(xaml_automation::AutomationProperties::HelpTextProperty) == nullptr;
            oldCommand->Description = L"OldDesc3";
            helpTextAfterSourceChanges[0] = TextEquals(L"NewDesc", xaml_automation::AutomationProperties::GetHelpText(button));
            newCommand->Description = L"NewDesc2";
            helpTextAfterSourceChanges[1] = TextEquals(L"NewDesc2", xaml_automation::AutomationProperties::GetHelpText(button));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { buttons[0] = buttons[1] = buttons[2] = buttons[3] = nullptr; });

        VERIFY_IS_TRUE(before[0]);
        VERIFY_IS_TRUE(before[1]);
        VERIFY_ARE_EQUAL(S_OK, replaceResult);
        LOG_OUTPUT(L"The app binding to the old command is cleared: Content follows the new command.");
        VERIFY_IS_TRUE(after[0]);
        VERIFY_IS_TRUE(after[1]);
        VERIFY_IS_TRUE(afterSourceChanges[0]);
        LOG_OUTPUT(L"The app binding to another object is kept and blocks the ToolTip from the new command; HelpText follows it.");
        VERIFY_IS_TRUE(after[2]);
        VERIFY_IS_TRUE(after[3]);
        VERIFY_IS_TRUE(afterSourceChanges[1]);
        VERIFY_IS_TRUE(after[4]);

        LOG_OUTPUT(L"An app HelpText binding to the old command is cleared: HelpText follows the new command's Description.");
        VERIFY_IS_TRUE(helpTextBefore[0]);
        VERIFY_IS_TRUE(helpTextBefore[1]);
        VERIFY_ARE_EQUAL(S_OK, helpTextReplaceResult);
        VERIFY_IS_TRUE(helpTextAfter[0]);
        VERIFY_IS_TRUE(helpTextAfter[1]);
        VERIFY_IS_TRUE(helpTextAfterSourceChanges[0]);
        VERIFY_IS_TRUE(helpTextAfterSourceChanges[1]);
    }

} } } } } }