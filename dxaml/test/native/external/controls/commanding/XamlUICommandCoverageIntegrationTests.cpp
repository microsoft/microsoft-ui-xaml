// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlUICommandCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Commanding {

    namespace
    {
        uintptr_t GetIdentity(Platform::Object^ object)
        {
            Microsoft::WRL::ComPtr<IUnknown> identity;
            return (object != nullptr && SUCCEEDED(reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
                ? reinterpret_cast<uintptr_t>(identity.Get()) : 0;
        }

        // A null string reads as empty.
        std::wstring Text(Platform::String^ value)
        {
            return value ? std::wstring(value->Data(), value->Length()) : std::wstring();
        }

        // Must be called on the UI thread. Reads a string property through its identifier.
        std::wstring TextValue(xaml::DependencyObject^ owner, xaml::DependencyProperty^ property)
        {
            return Text(safe_cast<Platform::String^>(owner->GetValue(property)));
        }
    }

    bool XamlUICommandCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlUICommandCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlUICommandCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void XamlUICommandCoverageIntegrationTests::StaticPropertyIdentifiersAndAccessKeyRoundTrip()
    {
        TestCleanupWrapper cleanup;
        using xaml_input::XamlUICommand;

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Every static dependency property identifier is available and distinct.");
            xaml::DependencyProperty^ identifiers[] =
            {
                XamlUICommand::LabelProperty,
                XamlUICommand::IconSourceProperty,
                XamlUICommand::KeyboardAcceleratorsProperty,
                XamlUICommand::AccessKeyProperty,
                XamlUICommand::DescriptionProperty,
                XamlUICommand::CommandProperty,
            };
            const size_t identifierCount = ARRAYSIZE(identifiers);
            for (size_t i = 0; i < identifierCount; ++i)
            {
                VERIFY_IS_NOT_NULL(identifiers[i]);
                for (size_t j = i + 1; j < identifierCount; ++j)
                {
                    VERIFY_ARE_NOT_EQUAL(GetIdentity(identifiers[i]), GetIdentity(identifiers[j]));
                }
            }
            VERIFY_ARE_EQUAL(GetIdentity(identifiers[3]), GetIdentity(XamlUICommand::AccessKeyProperty));

            auto command = ref new XamlUICommand();

            LOG_OUTPUT(L"Defaults read through the identifiers match the typed properties.");
            VERIFY_ARE_EQUAL(std::wstring(), Text(command->Label));
            VERIFY_ARE_EQUAL(std::wstring(), TextValue(command, XamlUICommand::LabelProperty));
            VERIFY_ARE_EQUAL(std::wstring(), Text(command->Description));
            VERIFY_ARE_EQUAL(std::wstring(), TextValue(command, XamlUICommand::DescriptionProperty));
            VERIFY_ARE_EQUAL(std::wstring(), Text(command->AccessKey));
            VERIFY_ARE_EQUAL(std::wstring(), TextValue(command, XamlUICommand::AccessKeyProperty));
            VERIFY_IS_NULL(command->IconSource);
            VERIFY_IS_NULL(command->GetValue(XamlUICommand::IconSourceProperty));
            VERIFY_IS_NULL(command->Command);
            VERIFY_IS_NULL(command->GetValue(XamlUICommand::CommandProperty));
            auto accelerators = command->KeyboardAccelerators;
            VERIFY_IS_NOT_NULL(accelerators);
            VERIFY_ARE_EQUAL(0u, accelerators->Size);
            VERIFY_ARE_EQUAL(GetIdentity(accelerators),
                GetIdentity(command->GetValue(XamlUICommand::KeyboardAcceleratorsProperty)));

            LOG_OUTPUT(L"Values written through the typed setters are read back through the identifiers.");
            auto iconSource = ref new xaml_controls::SymbolIconSource();
            iconSource->Symbol = xaml_controls::Symbol::Save;
            auto innerCommand = ref new XamlUICommand();
            command->Label = L"Save";
            command->Description = L"Saves the document";
            command->AccessKey = L"S";
            command->IconSource = iconSource;
            command->Command = innerCommand;
            auto accelerator = ref new xaml_input::KeyboardAccelerator();
            accelerator->Key = ::Windows::System::VirtualKey::S;
            accelerator->Modifiers = ::Windows::System::VirtualKeyModifiers::Control;
            accelerators->Append(accelerator);

            VERIFY_ARE_EQUAL(std::wstring(L"Save"), TextValue(command, XamlUICommand::LabelProperty));
            VERIFY_ARE_EQUAL(std::wstring(L"Saves the document"), TextValue(command, XamlUICommand::DescriptionProperty));
            VERIFY_ARE_EQUAL(std::wstring(L"S"), TextValue(command, XamlUICommand::AccessKeyProperty));
            VERIFY_ARE_EQUAL(std::wstring(L"S"), Text(command->AccessKey));
            VERIFY_ARE_EQUAL(GetIdentity(iconSource), GetIdentity(command->GetValue(XamlUICommand::IconSourceProperty)));
            VERIFY_ARE_EQUAL(GetIdentity(innerCommand), GetIdentity(command->GetValue(XamlUICommand::CommandProperty)));
            auto acceleratorsValue = safe_cast<wfc::IVector<xaml_input::KeyboardAccelerator^>^>(command->GetValue(XamlUICommand::KeyboardAcceleratorsProperty));
            VERIFY_ARE_EQUAL(GetIdentity(accelerators), GetIdentity(acceleratorsValue));
            VERIFY_ARE_EQUAL(1u, acceleratorsValue->Size);
            VERIFY_ARE_EQUAL(GetIdentity(accelerator), GetIdentity(acceleratorsValue->GetAt(0)));

            LOG_OUTPUT(L"An AccessKey written through the identifier is read back through the typed getter, and only AccessKey changes.");
            command->SetValue(XamlUICommand::AccessKeyProperty, ref new Platform::String(L"K"));
            VERIFY_ARE_EQUAL(std::wstring(L"K"), Text(command->AccessKey));
            VERIFY_ARE_EQUAL(std::wstring(L"Save"), Text(command->Label));
            VERIFY_ARE_EQUAL(std::wstring(L"Saves the document"), Text(command->Description));

            LOG_OUTPUT(L"The AccessKey of another command is unaffected.");
            VERIFY_ARE_EQUAL(std::wstring(), Text(innerCommand->AccessKey));

            LOG_OUTPUT(L"A button whose Command is the XamlUICommand and has no AccessKey of its own takes the command's AccessKey and follows it.");
            std::wstring buttonAccessKeyFromCommand;
            std::wstring buttonAccessKeyAfterChange;
            std::wstring commandAccessKeyAfterChange;
            HRESULT buttonResult = S_OK;
            try
            {
                auto button = ref new xaml_controls::Button();
                button->Command = command;
                buttonAccessKeyFromCommand = Text(button->AccessKey);
                command->AccessKey = L"M";
                commandAccessKeyAfterChange = Text(command->AccessKey);
                buttonAccessKeyAfterChange = Text(button->AccessKey);
                button->Command = nullptr;
            }
            catch (Platform::Exception^ ex)
            {
                buttonResult = ex->HResult;
            }
            VERIFY_ARE_EQUAL(S_OK, buttonResult);
            VERIFY_ARE_EQUAL(std::wstring(L"K"), buttonAccessKeyFromCommand);
            VERIFY_ARE_EQUAL(std::wstring(L"M"), commandAccessKeyAfterChange);
            VERIFY_ARE_EQUAL(std::wstring(L"M"), buttonAccessKeyAfterChange);

            LOG_OUTPUT(L"Clearing the local AccessKey restores the empty default.");
            command->ClearValue(XamlUICommand::AccessKeyProperty);
            VERIFY_ARE_EQUAL(std::wstring(), Text(command->AccessKey));
            VERIFY_ARE_EQUAL(std::wstring(), TextValue(command, XamlUICommand::AccessKeyProperty));
            VERIFY_ARE_EQUAL(GetIdentity(xaml::DependencyProperty::UnsetValue),
                GetIdentity(command->ReadLocalValue(XamlUICommand::AccessKeyProperty)));
            VERIFY_ARE_EQUAL(std::wstring(L"Save"), Text(command->Label));
        });
    }

} } } } } }
