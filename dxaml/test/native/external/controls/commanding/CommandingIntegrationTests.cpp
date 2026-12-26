// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CommandingIntegrationTests.h"

#include <XamlTailored.h>
#include <ControlHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <CommandHelper.h>
#include <EnablePseudoLoc.h>
#include "FocusTestHelper.h"
#include <CommonInputHelper.h>
#include <functional>
#include <map>
#include <vector>

using namespace ::Windows::Foundation;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Commanding {

    // ICommand whose CanExecute result is changed by the test; every change raises CanExecuteChanged.
    // The event keeps its own handler list so tests can count subscriptions and run code from the add accessor.
    ref class ToggleableTestCommand sealed : public xaml_input::ICommand
    {
    public:
        ToggleableTestCommand(bool canExecute)
        {
            m_canExecute = canExecute;
        }

        virtual event wf::EventHandler<Platform::Object^>^ CanExecuteChanged
        {
            ::Windows::Foundation::EventRegistrationToken add(wf::EventHandler<Platform::Object^>^ handler)
            {
                if (ThrowOnAdd)
                {
                    throw ref new Platform::NotImplementedException();
                }

                ::Windows::Foundation::EventRegistrationToken token;
                token.Value = m_nextToken++;
                m_handlers[token.Value] = handler;

                if (OnHandlerAdded)
                {
                    auto onHandlerAdded = OnHandlerAdded;
                    OnHandlerAdded = nullptr;
                    onHandlerAdded();
                }

                return token;
            }

            void remove(::Windows::Foundation::EventRegistrationToken token)
            {
                m_handlers.erase(token.Value);

                if (OnHandlerRemoved)
                {
                    auto onHandlerRemoved = OnHandlerRemoved;
                    OnHandlerRemoved = nullptr;
                    onHandlerRemoved();
                }
            }

            void raise(Platform::Object^ sender, Platform::Object^ args)
            {
                std::vector<wf::EventHandler<Platform::Object^>^> handlers;
                for (auto& entry : m_handlers)
                {
                    handlers.push_back(entry.second);
                }

                for (auto& handler : handlers)
                {
                    handler(sender, args);
                }
            }
        }

        virtual bool CanExecute(Platform::Object^ parameter)
        {
            return m_canExecute;
        }

        virtual void Execute(Platform::Object^ parameter)
        {
        }

        void SetCanExecute(bool canExecute)
        {
            m_canExecute = canExecute;
            CanExecuteChanged(this, nullptr);
        }

        void RaiseCanExecuteChangedWithNullSender()
        {
            CanExecuteChanged(nullptr, nullptr);
        }

        // Changes CanExecute without raising CanExecuteChanged.
        void CanExecuteFlagForTest(bool canExecute)
        {
            m_canExecute = canExecute;
        }

    internal:
        int HandlerCount()
        {
            return static_cast<int>(m_handlers.size());
        }

        // Run once, from inside the add / remove accessor, after the handler list is updated.
        std::function<void()> OnHandlerAdded;
        std::function<void()> OnHandlerRemoved;

        // The add accessor throws (an ICommand that does not support CanExecuteChanged subscriptions).
        bool ThrowOnAdd = false;

    private:
        bool m_canExecute;
        long long m_nextToken = 1;
        std::map<long long, wf::EventHandler<Platform::Object^>^> m_handlers;
    };

    // Pass-through converter that runs a one-shot callback from ConvertBack.
    ref class CommandReplacingConverter sealed : public xaml_data::IValueConverter
    {
    public:
        virtual Platform::Object^ Convert(Platform::Object^ value, ::Windows::UI::Xaml::Interop::TypeName, Platform::Object^, Platform::String^)
        {
            return value;
        }

        virtual Platform::Object^ ConvertBack(Platform::Object^ value, ::Windows::UI::Xaml::Interop::TypeName, Platform::Object^, Platform::String^)
        {
            m_convertBackCalled = true;
            if (OnConvertBack)
            {
                auto onConvertBack = OnConvertBack;
                OnConvertBack = nullptr;
                onConvertBack();
            }
            return value;
        }

        property bool ConvertBackCalled { bool get() { return m_convertBackCalled; } }

    internal:
        std::function<void()> OnConvertBack;

    private:
        bool m_convertBackCalled = false;
    };

    bool CommandingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }
     
    bool CommandingIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CommandingIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void CommandingIntegrationTests::ValidateUICommandExecute()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            auto executeRequestedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, ExecuteRequested);
            bool commandExecuted = false;
            
            executeRequestedRegistration.Attach(uiCommand, [&commandExecuted]() { commandExecuted = true; } );
            uiCommand->Execute(nullptr);
            
            VERIFY_IS_TRUE(commandExecuted);
        });
    }

    void CommandingIntegrationTests::ValidateUICommandCanExecuteDefaultsToTrue()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            VERIFY_IS_TRUE(uiCommand->CanExecute(nullptr));
        });
    }

    void CommandingIntegrationTests::ValidateUICommandCanExecute()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            auto canExecuteRequestedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteRequested);
            
            canExecuteRequestedRegistration.Attach(uiCommand, ref new wf::TypedEventHandler<xaml_input::XamlUICommand^, xaml_input::CanExecuteRequestedEventArgs^>(
                [](xaml_input::XamlUICommand^ sender, xaml_input::CanExecuteRequestedEventArgs^ args)
                {
                    args->CanExecute = false;
                }));
                
            VERIFY_IS_FALSE(uiCommand->CanExecute(nullptr));
        });
    }

    void CommandingIntegrationTests::UICommandCanUpdateCanExecute()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);
            bool canExecuteChangedRaised = false;
            
            canExecuteChangedRegistration.Attach(uiCommand, [&canExecuteChangedRaised]() { canExecuteChangedRaised = true; } );
            uiCommand->NotifyCanExecuteChanged();
            
            VERIFY_IS_TRUE(canExecuteChangedRaised);
        });
    }

    void CommandingIntegrationTests::ValidateChildCommandIsDelegatedTo()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            
            auto parameter = ref new Platform::String(L"Test string");
            bool executeCalled = false;
            auto childCommand = ref new MenuCommand(ref new ExecuteDelegate([&executeCalled](auto param) { executeCalled = true; }), false /* canExecute */, parameter);
            
            uiCommand->Command = childCommand;
            VERIFY_IS_FALSE(uiCommand->CanExecute(parameter));
            childCommand->CanExecuteFlag = true;
            VERIFY_IS_TRUE(uiCommand->CanExecute(parameter));
            
            uiCommand->Execute(parameter);
            VERIFY_IS_TRUE(executeCalled);
        });
    }

    void CommandingIntegrationTests::ValidateCommandLibraryProperties()
    {
        TestCleanupWrapper cleanup;
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Cut,
            ref new Platform::String(L"Cut"),
            xaml_controls::Symbol::Cut,
            ::Windows::System::VirtualKey::X,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Remove the selected content and put it on the clipboard"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Copy,
            ref new Platform::String(L"Copy"),
            xaml_controls::Symbol::Copy,
            ::Windows::System::VirtualKey::C,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Copy the selected content to the clipboard"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Paste,
            ref new Platform::String(L"Paste"),
            xaml_controls::Symbol::Paste,
            ::Windows::System::VirtualKey::V,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Insert the contents of the clipboard at the current location"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::SelectAll,
            ref new Platform::String(L"Select All"),
            xaml_controls::Symbol::SelectAll,
            ::Windows::System::VirtualKey::A,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Select all content"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Delete,
            ref new Platform::String(L"Delete"),
            xaml_controls::Symbol::Delete,
            ::Windows::System::VirtualKey::Delete,
            ::Windows::System::VirtualKeyModifiers::None,
            ref new Platform::String(L"Delete the selected content"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Share,
            ref new Platform::String(L"Share"),
            xaml_controls::Symbol::Share,
            ::Windows::System::VirtualKey::None,
            ::Windows::System::VirtualKeyModifiers::None,
            ref new Platform::String(L"Share the selected content"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Save,
            ref new Platform::String(L"Save"),
            xaml_controls::Symbol::Save,
            ::Windows::System::VirtualKey::S,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Save your changes"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Open,
            ref new Platform::String(L"Open"),
            xaml_controls::Symbol::OpenFile,
            ::Windows::System::VirtualKey::O,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Open"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Close,
            ref new Platform::String(L"Close"),
            xaml_controls::Symbol::Cancel,
            ::Windows::System::VirtualKey::W,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Close"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Pause,
            ref new Platform::String(L"Pause"),
            xaml_controls::Symbol::Pause,
            ::Windows::System::VirtualKey::None,
            ::Windows::System::VirtualKeyModifiers::None,
            ref new Platform::String(L"Pause"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Play,
            ref new Platform::String(L"Play"),
            xaml_controls::Symbol::Play,
            ::Windows::System::VirtualKey::None,
            ::Windows::System::VirtualKeyModifiers::None,
            ref new Platform::String(L"Play"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Stop,
            ref new Platform::String(L"Stop"),
            xaml_controls::Symbol::Stop,
            ::Windows::System::VirtualKey::None,
            ::Windows::System::VirtualKeyModifiers::None,
            ref new Platform::String(L"Stop"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Forward,
            ref new Platform::String(L"Forward"),
            xaml_controls::Symbol::Forward,
            ::Windows::System::VirtualKey::None,
            ::Windows::System::VirtualKeyModifiers::None,
            ref new Platform::String(L"Go to the next item"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Backward,
            ref new Platform::String(L"Backward"),
            xaml_controls::Symbol::Back,
            ::Windows::System::VirtualKey::None,
            ::Windows::System::VirtualKeyModifiers::None,
            ref new Platform::String(L"Go to the previous item"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Undo,
            ref new Platform::String(L"Undo"),
            xaml_controls::Symbol::Undo,
            ::Windows::System::VirtualKey::Z,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Reverse the most recent action"));
        
        ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind::Redo,
            ref new Platform::String(L"Redo"),
            xaml_controls::Symbol::Redo,
            ::Windows::System::VirtualKey::Y,
            ::Windows::System::VirtualKeyModifiers::Control,
            ref new Platform::String(L"Repeat the most recently undone action"));
    }

    void CommandingIntegrationTests::ValidateCommandLibraryPropertiesNonEnglish()
    {
        TestCleanupWrapper cleanup;
        EnablePseudoLoc pseudoLoc;
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Cut,
            ref new Platform::String(L"Cut"),
            ref new Platform::String(L"Remove the selected content and put it on the clipboard"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Copy,
            ref new Platform::String(L"Copy"),
            ref new Platform::String(L"Copy the selected content to the clipboard"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Paste,
            ref new Platform::String(L"Paste"),
            ref new Platform::String(L"Insert the contents of the clipboard at the current location"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::SelectAll,
            ref new Platform::String(L"Select All"),
            ref new Platform::String(L"Select all content"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Delete,
            ref new Platform::String(L"Delete"),
            ref new Platform::String(L"Delete the selected content"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Share,
            ref new Platform::String(L"Share"),
            ref new Platform::String(L"Share the selected content"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Save,
            ref new Platform::String(L"Save"),
            ref new Platform::String(L"Save your changes"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Open,
            ref new Platform::String(L"Open"),
            ref new Platform::String(L"Open"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Close,
            ref new Platform::String(L"Close"),
            ref new Platform::String(L"Close"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Pause,
            ref new Platform::String(L"Pause"),
            ref new Platform::String(L"Pause"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Play,
            ref new Platform::String(L"Play"),
            ref new Platform::String(L"Play"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Stop,
            ref new Platform::String(L"Stop"),
            ref new Platform::String(L"Stop"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Forward,
            ref new Platform::String(L"Forward"),
            ref new Platform::String(L"Go to the next item"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Backward,
            ref new Platform::String(L"Backward"),
            ref new Platform::String(L"Go to the previous item"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Undo,
            ref new Platform::String(L"Undo"),
            ref new Platform::String(L"Reverse the most recent action"));
        
        ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind::Redo,
            ref new Platform::String(L"Redo"),
            ref new Platform::String(L"Repeat the most recently undone action"));
    }
    
    void CommandingIntegrationTests::ValidateCommandLibraryCanBeUsedInXaml()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto command = safe_cast<xaml_input::StandardUICommand^>(xaml_markup::XamlReader::Load(
                LR"(<StandardUICommand
                        xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
                        Kind="Cut"/>)"));
                        
            ValidateCommandLibraryKind(
                command,
                ref new Platform::String(L"Cut"),
                xaml_controls::Symbol::Cut,
                ::Windows::System::VirtualKey::X,
                ::Windows::System::VirtualKeyModifiers::Control,
                ref new Platform::String(L"Remove the selected content and put it on the clipboard"));
        });
    }
    
    void CommandingIntegrationTests::ValidateChangingStandardUICommandKindChangesProperties()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto command = ref new xaml_input::StandardUICommand();
                        
            ValidateCommandLibraryKind(
                command,
                nullptr,
                nullptr,
                ::Windows::System::VirtualKey::None,
                ::Windows::System::VirtualKeyModifiers::None,
                nullptr);
                
            command->Kind = xaml_input::StandardUICommandKind::Cut;
                        
            ValidateCommandLibraryKind(
                command,
                ref new Platform::String(L"Cut"),
                xaml_controls::Symbol::Cut,
                ::Windows::System::VirtualKey::X,
                ::Windows::System::VirtualKeyModifiers::Control,
                ref new Platform::String(L"Remove the selected content and put it on the clipboard"));
                
            command->Kind = xaml_input::StandardUICommandKind::Copy;
        
            ValidateCommandLibraryKind(
                command,
                ref new Platform::String(L"Copy"),
                xaml_controls::Symbol::Copy,
                ::Windows::System::VirtualKey::C,
                ::Windows::System::VirtualKeyModifiers::Control,
                ref new Platform::String(L"Copy the selected content to the clipboard"));
        });
    }
    
    void CommandingIntegrationTests::ValidateChangingStandardUICommandKindDoesNotOverrideDirectlySetProperties()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto customLabel = ref new Platform::String(L"Custom label");
            auto customDescription = ref new Platform::String(L"Custom description");
            
            auto command = ref new xaml_input::StandardUICommand(xaml_input::StandardUICommandKind::Cut);
            command->Label = customLabel;
            command->Description = customDescription;
            
            auto newAccelerator = ref new xaml_input::KeyboardAccelerator();
            newAccelerator->Key = ::Windows::System::VirtualKey::A;
            newAccelerator->Modifiers = ::Windows::System::VirtualKeyModifiers::Menu;
            
            command->KeyboardAccelerators->SetAt(0, newAccelerator);
                        
            ValidateCommandLibraryKind(
                command,
                customLabel,
                xaml_controls::Symbol::Cut,
                ::Windows::System::VirtualKey::A,
                ::Windows::System::VirtualKeyModifiers::Menu,
                customDescription);
                
            command->Kind = xaml_input::StandardUICommandKind::Copy;
                        
            ValidateCommandLibraryKind(
                command,
                customLabel,
                xaml_controls::Symbol::Copy,
                ::Windows::System::VirtualKey::A,
                ::Windows::System::VirtualKeyModifiers::Menu,
                customDescription);
                
            auto customSymbol = xaml_controls::Symbol::Favorite;
            auto symbolIconSource = ref new xaml_controls::SymbolIconSource();
            symbolIconSource->Symbol = customSymbol;
            command->IconSource = symbolIconSource;
            command->Kind = xaml_input::StandardUICommandKind::SelectAll;
                        
            ValidateCommandLibraryKind(
                command,
                customLabel,
                customSymbol,
                ::Windows::System::VirtualKey::A,
                ::Windows::System::VirtualKeyModifiers::Menu,
                customDescription);
        });
    }

    void CommandingIntegrationTests::ValidateStandardUICommandCedesAcceleratorOwnership()
    {
        TestCleanupWrapper cleanup;
        using xaml_input::StandardUICommand;
        using xaml_input::StandardUICommandKind;

        // "<key>/<modifiers>;" for each keyboard accelerator, in order.
        auto describeAccelerators = [](StandardUICommand^ command)
        {
            std::wstring text;
            for (unsigned int i = 0; i < command->KeyboardAccelerators->Size; ++i)
            {
                auto accelerator = command->KeyboardAccelerators->GetAt(i);
                text += std::to_wstring(static_cast<int>(accelerator->Key)) + L"/" + std::to_wstring(static_cast<unsigned int>(accelerator->Modifiers)) + L";";
            }
            return text;
        };
        auto labelText = [](Platform::String^ value) { return value == nullptr ? std::wstring() : std::wstring(value->Data()); };

        struct Results
        {
            std::wstring cutAccelerators, copyAccelerators, pasteAccelerators, copyLabel, pasteLabel;
            std::wstring untouchedAccelerators;
            std::wstring clearedAccelerators, clearedLabel, clearedAcceleratorsAfterPaste, clearedLabelAfterPaste;
            std::wstring extendedAccelerators, extendedLabel, extendedAcceleratorsAfterPaste;
            std::wstring clearedReaddedAccelerators, extendedTrimmedAccelerators;
        } results;
        const std::wstring f5 = std::to_wstring(static_cast<int>(::Windows::System::VirtualKey::F5)) + L"/0;";

        RunOnUIThread([&]()
        {
            // The localized accelerators and labels of each kind, from commands nobody changed.
            auto cutReference = ref new StandardUICommand(StandardUICommandKind::Cut);
            results.cutAccelerators = describeAccelerators(cutReference);
            auto copyReference = ref new StandardUICommand(StandardUICommandKind::Copy);
            results.copyAccelerators = describeAccelerators(copyReference);
            results.copyLabel = labelText(copyReference->Label);
            auto pasteReference = ref new StandardUICommand(StandardUICommandKind::Paste);
            results.pasteAccelerators = describeAccelerators(pasteReference);
            results.pasteLabel = labelText(pasteReference->Label);

            auto untouched = ref new StandardUICommand(StandardUICommandKind::Cut);
            untouched->Kind = StandardUICommandKind::Copy;
            results.untouchedAccelerators = describeAccelerators(untouched);

            auto cleared = ref new StandardUICommand(StandardUICommandKind::Cut);
            cleared->KeyboardAccelerators->Clear();
            cleared->Kind = StandardUICommandKind::Copy;
            results.clearedAccelerators = describeAccelerators(cleared);
            results.clearedLabel = labelText(cleared->Label);
            cleared->Kind = StandardUICommandKind::Paste;
            results.clearedAcceleratorsAfterPaste = describeAccelerators(cleared);
            results.clearedLabelAfterPaste = labelText(cleared->Label);
            // The app now adds back an accelerator equal to the one the command had set (Cut's): it is still the app's.
            auto readded = ref new xaml_input::KeyboardAccelerator();
            readded->Key = cutReference->KeyboardAccelerators->GetAt(0)->Key;
            readded->Modifiers = cutReference->KeyboardAccelerators->GetAt(0)->Modifiers;
            cleared->KeyboardAccelerators->Append(readded);
            cleared->Kind = StandardUICommandKind::Copy;
            results.clearedReaddedAccelerators = describeAccelerators(cleared);

            auto extended = ref new StandardUICommand(StandardUICommandKind::Cut);
            auto extraAccelerator = ref new xaml_input::KeyboardAccelerator();
            extraAccelerator->Key = ::Windows::System::VirtualKey::F5;
            extended->KeyboardAccelerators->Append(extraAccelerator);
            extended->Kind = StandardUICommandKind::Copy;
            results.extendedAccelerators = describeAccelerators(extended);
            results.extendedLabel = labelText(extended->Label);
            extended->Kind = StandardUICommandKind::Paste;
            results.extendedAcceleratorsAfterPaste = describeAccelerators(extended);
            // Removing the app's extra accelerator leaves exactly Cut's: the command does not take ownership back.
            extended->KeyboardAccelerators->RemoveAt(1);
            extended->Kind = StandardUICommandKind::Copy;
            results.extendedTrimmedAccelerators = describeAccelerators(extended);
        });

        LOG_OUTPUT(L"Cut: %s Copy: %s Paste: %s", results.cutAccelerators.c_str(), results.copyAccelerators.c_str(), results.pasteAccelerators.c_str());
        // Each kind has exactly one accelerator, and they differ.
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(std::count(results.cutAccelerators.begin(), results.cutAccelerators.end(), L';')));
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(std::count(results.copyAccelerators.begin(), results.copyAccelerators.end(), L';')));
        VERIFY_ARE_NOT_EQUAL(results.cutAccelerators, results.copyAccelerators);
        VERIFY_ARE_NOT_EQUAL(results.copyAccelerators, results.pasteAccelerators);
        VERIFY_ARE_NOT_EQUAL(results.copyLabel, results.pasteLabel);

        // Accelerators the app did not touch follow the kind.
        VERIFY_ARE_EQUAL(results.copyAccelerators, results.untouchedAccelerators);

        // Accelerators the app cleared stay cleared, also on a later Kind change; the label still follows the kind.
        VERIFY_ARE_EQUAL(std::wstring(), results.clearedAccelerators);
        VERIFY_ARE_EQUAL(results.copyLabel, results.clearedLabel);
        VERIFY_ARE_EQUAL(std::wstring(), results.clearedAcceleratorsAfterPaste);
        VERIFY_ARE_EQUAL(results.pasteLabel, results.clearedLabelAfterPaste);
        // An accelerator the app adds back after clearing is kept on a later Kind change, even if it equals the one the
        // command had set itself.
        VERIFY_ARE_EQUAL(results.cutAccelerators, results.clearedReaddedAccelerators);

        // With a second accelerator added by the app, both accelerators are kept.
        VERIFY_ARE_EQUAL(results.cutAccelerators + f5, results.extendedAccelerators);
        VERIFY_ARE_EQUAL(results.copyLabel, results.extendedLabel);
        VERIFY_ARE_EQUAL(results.cutAccelerators + f5, results.extendedAcceleratorsAfterPaste);
        // After the app removes its extra accelerator, the remaining one (Cut's) is still kept on a Kind change.
        VERIFY_ARE_EQUAL(results.cutAccelerators, results.extendedTrimmedAccelerators);
    }
    
    void CommandingIntegrationTests::ValidateKeyboardAcceleratorsFromCommands()
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);
        auto standardCommandButtonClickEvent = std::make_shared<Event>();
        auto standardCommandButtonClickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);
        auto customCommandButtonClickEvent = std::make_shared<Event>();
        auto customCommandButtonClickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);

        xaml_controls::Button^ standardCommandButton;
        xaml_controls::Button^ customCommandButton;

        RunOnUIThread([&]
        {
            xaml_controls::StackPanel^ stackPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel
                        xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                        <StackPanel.Resources>
                            <StandardUICommand x:Name="OpenCommand" Kind="Open" />
                            <XamlUICommand x:Name="CustomCommand" Label="Custom command">
                                <XamlUICommand.KeyboardAccelerators>
                                    <KeyboardAccelerator Key="C" Modifiers="Control" />
                                </XamlUICommand.KeyboardAccelerators>
                            </XamlUICommand>
                        </StackPanel.Resources>
                        <Button x:Name="StandardCommandButton" Command="{StaticResource OpenCommand}" />
                        <Button x:Name="CustomCommandButton"  Command="{StaticResource CustomCommand}" />
                    </StackPanel>)"));

            standardCommandButton = safe_cast<xaml_controls::Button^>(stackPanel->FindName(L"StandardCommandButton"));
            customCommandButton = safe_cast<xaml_controls::Button^>(stackPanel->FindName(L"CustomCommandButton"));

            loadedRegistration.Attach(stackPanel, [loadedEvent]()
            {
                LOG_OUTPUT(L"Root panel loaded.");
                loadedEvent->Set();
            });

            standardCommandButtonClickRegistration.Attach(standardCommandButton, [standardCommandButtonClickEvent]()
            {
                LOG_OUTPUT(L"Standard command button invoked.");
                standardCommandButtonClickEvent->Set();
            });

            customCommandButtonClickRegistration.Attach(customCommandButton, [customCommandButtonClickEvent]()
            {
                LOG_OUTPUT(L"Custom command button invoked.");
                customCommandButtonClickEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        LOG_OUTPUT(L"Waiting for root panel to load.");
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        FocusTestHelper::EnsureFocus(standardCommandButton, FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Pressing Ctrl+O to invoke the standard command button.");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrlscan#$d$_o#$u$_o#$u$_ctrlscan");
        
        standardCommandButtonClickEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Pressing Ctrl+C to invoke the custom command button.");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrlscan#$d$_c#$u$_c#$u$_ctrlscan");
        
        customCommandButtonClickEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void CommandingIntegrationTests::ValidateKeyboardAcceleratorsAddedAfterCommandAssignmentNotPropagated()
    {
        // This test validates a known behavioral limitation: the binding between a
        // XamlUICommand's KeyboardAccelerators collection and a target element (e.g.
        // Button) is a property-level binding, not a collection-change binding.
        // The DirectSourceBindingExpression listens for DP change notifications on
        // XamlUICommand.KeyboardAccelerators, which only fire when the entire collection
        // object is replaced, NOT when items are added/removed within the collection.
        // Since KeyboardAccelerators is a get-only property (no setter), the collection
        // object never changes, so late additions never trigger the binding.
        //
        // Because of this, the early-out optimization in BindToKeyboardAcceleratorsIfUnset
        // (which skips binding setup when the command has no accelerators) is safe.
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);

        xaml_controls::Button^ button;

        RunOnUIThread([&]
        {
            // Create a XamlUICommand with NO keyboard accelerators initially.
            auto uiCommand = ref new xaml_input::XamlUICommand();
            uiCommand->Label = ref new Platform::String(L"Test command");

            // Create a Button and assign the command.
            button = ref new xaml_controls::Button();
            button->Command = uiCommand;

            // Now add a keyboard accelerator to the command AFTER it's been assigned.
            auto accelerator = ref new xaml_input::KeyboardAccelerator();
            accelerator->Key = ::Windows::System::VirtualKey::T;
            accelerator->Modifiers = ::Windows::System::VirtualKeyModifiers::Control;
            uiCommand->KeyboardAccelerators->Append(accelerator);

            // Verify the accelerator is on the command.
            VERIFY_ARE_EQUAL(1u, uiCommand->KeyboardAccelerators->Size);

            // Verify the accelerator was NOT propagated to the button,
            // since the binding was never set up (early-out optimization)
            // and even if it had been, collection mutations don't trigger
            // the DP change notification that would refresh the binding.
            VERIFY_ARE_EQUAL(0u, button->KeyboardAccelerators->Size);

            auto stackPanel = ref new xaml_controls::StackPanel();
            stackPanel->Children->Append(button);

            loadedRegistration.Attach(stackPanel, [loadedEvent]()
            {
                loadedEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify again after layout that the accelerator still hasn't propagated.
        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(0u, button->KeyboardAccelerators->Size);
        });
    }

        void CommandingIntegrationTests::ValidateLaterKeyboardAcceleratorsIgnored()
    {
        // This test validates a known behavioral limitation: the binding between a
        // XamlUICommand's KeyboardAccelerators collection and a target element (e.g.
        // Button) is a property-level binding, not a collection-change binding.
        // The DirectSourceBindingExpression listens for DP change notifications on
        // XamlUICommand.KeyboardAccelerators, which only fire when the entire collection
        // object is replaced, NOT when items are added/removed within the collection.
        // Since KeyboardAccelerators is a get-only property (no setter), the collection
        // object never changes, so late additions never trigger the binding.
        //
        // Because of this, the early-out optimization in BindToKeyboardAcceleratorsIfUnset
        // (which skips binding setup when the command has no accelerators) is safe.
        //
        // In contrast, scalar properties like Label, Description, and AccessKey ARE
        // standard DP-to-DP OneWay bindings, so changes to those properties on the
        // XamlUICommand DO propagate to the target element after binding is established.
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);

        xaml_controls::Button^ button;
        xaml_input::XamlUICommand^ uiCommand;

        RunOnUIThread([&]
        {
            // Create a XamlUICommand with NO keyboard accelerators initially.
            uiCommand = ref new xaml_input::XamlUICommand();
            uiCommand->Label = ref new Platform::String(L"Test command");
            uiCommand->Description = ref new Platform::String(L"Test description");
            uiCommand->AccessKey = ref new Platform::String(L"T");

            // Create a Button and assign the command.
            button = ref new xaml_controls::Button();
            button->Command = uiCommand;

            // Verify the initial scalar property bindings propagated.
            auto content = safe_cast<Platform::String^>(button->Content);
            VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(content, L"Test command"), 0);
            VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(button->AccessKey, L"T"), 0);

            // Now add a keyboard accelerator to the command AFTER it's been assigned.
            auto accelerator = ref new xaml_input::KeyboardAccelerator();
            accelerator->Key = ::Windows::System::VirtualKey::T;
            accelerator->Modifiers = ::Windows::System::VirtualKeyModifiers::Control;
            uiCommand->KeyboardAccelerators->Append(accelerator);

            // Verify the accelerator is on the command.
            VERIFY_ARE_EQUAL(1u, uiCommand->KeyboardAccelerators->Size);

            // Verify the accelerator was NOT propagated to the button,
            // since the binding was never set up (early-out optimization)
            // and even if it had been, collection mutations don't trigger
            // the DP change notification that would refresh the binding.
            VERIFY_ARE_EQUAL(0u, button->KeyboardAccelerators->Size);

            // Now change the scalar properties AFTER binding is established.
            // These should propagate because they are standard DP-to-DP OneWay bindings.
            uiCommand->Label = ref new Platform::String(L"Updated label");
            uiCommand->Description = ref new Platform::String(L"Updated description");
            uiCommand->AccessKey = ref new Platform::String(L"U");

            // Verify the scalar property changes DID propagate to the button.
            auto updatedContent = safe_cast<Platform::String^>(button->Content);
            VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(updatedContent, L"Updated label"), 0);
            VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(button->AccessKey, L"U"), 0);

            auto stackPanel = ref new xaml_controls::StackPanel();
            stackPanel->Children->Append(button);

            loadedRegistration.Attach(stackPanel, [loadedEvent]()
            {
                loadedEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify again after layout that the accelerator still hasn't propagated,
        // but the scalar properties remain correct.
        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(0u, button->KeyboardAccelerators->Size);

            auto finalContent = safe_cast<Platform::String^>(button->Content);
            VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(finalContent, L"Updated label"), 0);
            VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(button->AccessKey, L"U"), 0);
        });
    }

    void CommandingIntegrationTests::ValidateInitialAcceleratorPropagatedButLateAdditionNot()
    {
        // This test validates that when a XamlUICommand has a keyboard accelerator
        // set BEFORE being assigned to a Button, that initial accelerator IS propagated
        // to the button. However, adding another accelerator AFTER assignment does NOT
        // propagate, because the binding is property-level (not collection-change-level).
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);

        xaml_controls::Button^ button;
        xaml_input::XamlUICommand^ uiCommand;

        RunOnUIThread([&]
        {
            // Create a XamlUICommand with one keyboard accelerator set initially.
            uiCommand = ref new xaml_input::XamlUICommand();
            uiCommand->Label = ref new Platform::String(L"Test command");

            auto initialAccelerator = ref new xaml_input::KeyboardAccelerator();
            initialAccelerator->Key = ::Windows::System::VirtualKey::T;
            initialAccelerator->Modifiers = ::Windows::System::VirtualKeyModifiers::Control;
            uiCommand->KeyboardAccelerators->Append(initialAccelerator);

            VERIFY_ARE_EQUAL(1u, uiCommand->KeyboardAccelerators->Size);

            // Create a Button and assign the command.
            button = ref new xaml_controls::Button();
            button->Command = uiCommand;

            // Verify the initial accelerator WAS propagated to the button.
            VERIFY_ARE_EQUAL(1u, button->KeyboardAccelerators->Size);
            VERIFY_ARE_EQUAL(::Windows::System::VirtualKey::T, button->KeyboardAccelerators->GetAt(0)->Key);
            VERIFY_ARE_EQUAL(::Windows::System::VirtualKeyModifiers::Control, button->KeyboardAccelerators->GetAt(0)->Modifiers);

            // Now add another keyboard accelerator to the command AFTER assignment.
            auto lateAccelerator = ref new xaml_input::KeyboardAccelerator();
            lateAccelerator->Key = ::Windows::System::VirtualKey::U;
            lateAccelerator->Modifiers = ::Windows::System::VirtualKeyModifiers::Control;
            uiCommand->KeyboardAccelerators->Append(lateAccelerator);

            // Verify both accelerators are on the command.
            VERIFY_ARE_EQUAL(2u, uiCommand->KeyboardAccelerators->Size);

            // Verify only the initial accelerator is on the button - the late
            // addition was NOT propagated because the binding listens for DP
            // change notifications, not collection mutations.
            VERIFY_ARE_EQUAL(1u, button->KeyboardAccelerators->Size);

            auto stackPanel = ref new xaml_controls::StackPanel();
            stackPanel->Children->Append(button);

            loadedRegistration.Attach(stackPanel, [loadedEvent]()
            {
                loadedEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // Verify again after layout that only the initial accelerator is on the button.
        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(2u, uiCommand->KeyboardAccelerators->Size);
            VERIFY_ARE_EQUAL(1u, button->KeyboardAccelerators->Size);
            VERIFY_ARE_EQUAL(::Windows::System::VirtualKey::T, button->KeyboardAccelerators->GetAt(0)->Key);
            VERIFY_ARE_EQUAL(::Windows::System::VirtualKeyModifiers::Control, button->KeyboardAccelerators->GetAt(0)->Modifiers);
        });
    }

    void CommandingIntegrationTests::ValidateChildCommandCanExecuteChangedIsRelayed()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            auto firstChild = ref new ToggleableTestCommand(false /* canExecute */);
            auto secondChild = ref new ToggleableTestCommand(false /* canExecute */);
            uiCommand->Command = firstChild;

            int canExecuteChangedCount = 0;
            auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);
            canExecuteChangedRegistration.Attach(uiCommand, [&canExecuteChangedCount]() { canExecuteChangedCount++; });

            VERIFY_IS_FALSE(uiCommand->CanExecute(nullptr));

            LOG_OUTPUT(L"The child command raises CanExecuteChanged. We expect the XamlUICommand to raise CanExecuteChanged.");
            firstChild->SetCanExecute(true);
            VERIFY_IS_TRUE(uiCommand->CanExecute(nullptr));
            VERIFY_ARE_EQUAL(1, canExecuteChangedCount);

            LOG_OUTPUT(L"Replacing the child command. We expect the XamlUICommand to raise CanExecuteChanged.");
            uiCommand->Command = secondChild;
            VERIFY_IS_FALSE(uiCommand->CanExecute(nullptr));
            VERIFY_ARE_EQUAL(2, canExecuteChangedCount);

            LOG_OUTPUT(L"The old child command raises CanExecuteChanged. We expect no CanExecuteChanged from the XamlUICommand.");
            firstChild->SetCanExecute(false);
            VERIFY_ARE_EQUAL(2, canExecuteChangedCount);

            LOG_OUTPUT(L"The new child command raises CanExecuteChanged. We expect the XamlUICommand to raise CanExecuteChanged.");
            secondChild->SetCanExecute(true);
            VERIFY_IS_TRUE(uiCommand->CanExecute(nullptr));
            VERIFY_ARE_EQUAL(3, canExecuteChangedCount);

            LOG_OUTPUT(L"Clearing the child command. We expect the XamlUICommand to raise CanExecuteChanged and stop listening to the old child.");
            uiCommand->Command = nullptr;
            VERIFY_ARE_EQUAL(4, canExecuteChangedCount);
            secondChild->SetCanExecute(false);
            VERIFY_ARE_EQUAL(4, canExecuteChangedCount);
            VERIFY_IS_TRUE(uiCommand->CanExecute(nullptr));
        });
    }

    void CommandingIntegrationTests::ValidateChildCommandCanExecuteChangedOffThreadIsNotRelayed()
    {
        TestCleanupWrapper cleanup;

        xaml_input::XamlUICommand^ uiCommand;
        ToggleableTestCommand^ childCommand;
        int canExecuteChangedCount = 0;
        auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);

        RunOnUIThread([&]
        {
            uiCommand = ref new xaml_input::XamlUICommand();
            childCommand = ref new ToggleableTestCommand(false /* canExecute */);
            uiCommand->Command = childCommand;
            canExecuteChangedRegistration.Attach(uiCommand, [&canExecuteChangedCount]() { canExecuteChangedCount++; });
        });

        LOG_OUTPUT(L"The child command raises CanExecuteChanged on the test thread. We expect no exception and no CanExecuteChanged from the XamlUICommand.");
        childCommand->SetCanExecute(true);
        VERIFY_ARE_EQUAL(0, canExecuteChangedCount);

        RunOnUIThread([&]
        {
            LOG_OUTPUT(L"The child command raises CanExecuteChanged on the UI thread. We expect the XamlUICommand to raise CanExecuteChanged.");
            childCommand->SetCanExecute(false);
            VERIFY_ARE_EQUAL(1, canExecuteChangedCount);

            canExecuteChangedRegistration.Detach();
            uiCommand = nullptr;
            childCommand = nullptr;
        });
    }

    void CommandingIntegrationTests::ValidateChildCommandSubscriptionFollowsReentrantCommandChange()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            auto source = ref new xaml_controls::Border();
            auto initialChild = ref new ToggleableTestCommand(false /* canExecute */);
            auto replacedChild = ref new ToggleableTestCommand(false /* canExecute */);
            auto finalChild = ref new ToggleableTestCommand(false /* canExecute */);
            std::vector<ToggleableTestCommand^> children = { initialChild, replacedChild, finalChild };
            source->Tag = initialChild;

            // TwoWay binding on XamlUICommand.Command. The target change is pushed to the source from inside the
            // target's property-changed processing; the converter replaces Command there.
            auto converter = ref new CommandReplacingConverter();
            auto binding = ref new xaml_data::Binding();
            binding->Source = source;
            binding->Path = ref new xaml::PropertyPath(L"Tag");
            binding->Mode = xaml_data::BindingMode::TwoWay;
            binding->Converter = converter;
            xaml_data::BindingOperations::SetBinding(uiCommand, xaml_input::XamlUICommand::CommandProperty, binding);
            VERIFY_ARE_EQUAL(1, initialChild->HandlerCount());

            int canExecuteChangedCount = 0;
            auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);
            canExecuteChangedRegistration.Attach(uiCommand, [&canExecuteChangedCount]() { canExecuteChangedCount++; });

            converter->OnConvertBack = [uiCommand, finalChild]() { uiCommand->Command = finalChild; };

            LOG_OUTPUT(L"Setting Command; the binding's ConvertBack replaces it with another command.");
            uiCommand->Command = replacedChild;
            converter->OnConvertBack = nullptr;
            VERIFY_IS_TRUE(converter->ConvertBackCalled);

            auto current = dynamic_cast<ToggleableTestCommand^>(uiCommand->Command);
            VERIFY_IS_NOT_NULL(current);

            LOG_OUTPUT(L"We expect XamlUICommand to listen only to its current child command.");
            for (auto child : children)
            {
                VERIFY_ARE_EQUAL(child == current ? 1 : 0, child->HandlerCount());
            }

            for (auto child : children)
            {
                canExecuteChangedCount = 0;
                child->SetCanExecute(true);
                VERIFY_ARE_EQUAL(child == current ? 1 : 0, canExecuteChangedCount);
            }

            uiCommand->ClearValue(xaml_input::XamlUICommand::CommandProperty);
        });
    }
    void CommandingIntegrationTests::ValidateReleasedXamlUICommandUnsubscribesFromChildCommand()
    {
        TestCleanupWrapper cleanup;

        ToggleableTestCommand^ childCommand;
        xaml_input::XamlUICommand^ liveCommand;
        int liveNotificationCount = 0;
        auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);

        RunOnUIThread([&]
        {
            childCommand = ref new ToggleableTestCommand(false /* canExecute */);

            auto released1 = ref new xaml_input::XamlUICommand();
            released1->Command = childCommand;
            liveCommand = ref new xaml_input::XamlUICommand();
            liveCommand->Command = childCommand;
            auto released2 = ref new xaml_input::XamlUICommand();
            released2->Command = childCommand;
            VERIFY_ARE_EQUAL(3, childCommand->HandlerCount());

            canExecuteChangedRegistration.Attach(liveCommand, [&liveNotificationCount]() { liveNotificationCount++; });
            LOG_OUTPUT(L"Releasing two of the three XamlUICommands that share the child command.");
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            LOG_OUTPUT(L"We expect the released XamlUICommands to have removed their handlers from the child command.");
            VERIFY_ARE_EQUAL(1, childCommand->HandlerCount());

            LOG_OUTPUT(L"The child command raises CanExecuteChanged with a null sender. We expect only the live XamlUICommand to notify, once.");
            childCommand->RaiseCanExecuteChangedWithNullSender();
            VERIFY_ARE_EQUAL(1, liveNotificationCount);

            canExecuteChangedRegistration.Detach();
            liveCommand = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(0, childCommand->HandlerCount());
            childCommand->RaiseCanExecuteChangedWithNullSender();
            childCommand = nullptr;
        });
    }
    void CommandingIntegrationTests::ValidateChildCommandThatRejectsHandlerCanStillBeSet()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            auto childCommand = ref new ToggleableTestCommand(false /* canExecute */);
            childCommand->ThrowOnAdd = true;

            LOG_OUTPUT(L"Setting Command to a command whose CanExecuteChanged add accessor throws. We expect no exception.");
            HRESULT setResult = S_OK;
            try
            {
                uiCommand->Command = childCommand;
            }
            catch (Platform::Exception^ e)
            {
                setResult = e->HResult;
            }
            VERIFY_ARE_EQUAL(S_OK, setResult);
            VERIFY_IS_TRUE(dynamic_cast<ToggleableTestCommand^>(uiCommand->Command) == childCommand);
            VERIFY_ARE_EQUAL(0, childCommand->HandlerCount());

            LOG_OUTPUT(L"CanExecute still uses the child command.");
            VERIFY_IS_FALSE(uiCommand->CanExecute(nullptr));
            childCommand->CanExecuteFlagForTest(true);
            VERIFY_IS_TRUE(uiCommand->CanExecute(nullptr));

            uiCommand->Command = nullptr;
            VERIFY_IS_NULL(uiCommand->Command);
        });
    }

    void CommandingIntegrationTests::ValidateChildCommandAddAccessorClearingCommand()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            auto childCommand = ref new ToggleableTestCommand(false /* canExecute */);

            int canExecuteChangedCount = 0;
            auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);
            canExecuteChangedRegistration.Attach(uiCommand, [&canExecuteChangedCount]() { canExecuteChangedCount++; });

            childCommand->OnHandlerAdded = [uiCommand]() { uiCommand->Command = nullptr; };

            LOG_OUTPUT(L"Setting Command; the child command's add accessor clears XamlUICommand.Command.");
            uiCommand->Command = childCommand;
            VERIFY_IS_NULL(uiCommand->Command);

            LOG_OUTPUT(L"We expect XamlUICommand not to stay subscribed to the cleared child command.");
            VERIFY_ARE_EQUAL(0, childCommand->HandlerCount());

            LOG_OUTPUT(L"Setting Command again. We expect one subscription and a relayed CanExecuteChanged.");
            uiCommand->Command = childCommand;
            VERIFY_ARE_EQUAL(1, childCommand->HandlerCount());
            canExecuteChangedCount = 0;
            childCommand->SetCanExecute(true);
            VERIFY_ARE_EQUAL(1, canExecuteChangedCount);

            uiCommand->Command = nullptr;
            VERIFY_ARE_EQUAL(0, childCommand->HandlerCount());
        });
    }

    void CommandingIntegrationTests::ValidateSelfOrCyclicChildCommandDoesNotRelayRecursively()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto uiCommand = ref new xaml_input::XamlUICommand();
            int selfCommandNotificationCount = 0;
            bool recursiveNotificationDetected = false;
            auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);
            canExecuteChangedRegistration.Attach(uiCommand, [&]()
            {
                if (uiCommand->Command == uiCommand && ++selfCommandNotificationCount == 10)
                {
                    // Break the relay cycle before it overflows the stack; clearing also raises an event.
                    recursiveNotificationDetected = true;
                    uiCommand->Command = nullptr;
                }
            });

            LOG_OUTPUT(L"Assigning a self child must not start a recursive event relay. Neither CanExecute nor Execute is invoked.");
            uiCommand->Command = uiCommand;
            int notificationsForAssignment = selfCommandNotificationCount;
            bool selfCommandWasStored = uiCommand->Command == uiCommand;
            uiCommand->Command = nullptr;
            canExecuteChangedRegistration.Detach();

            VERIFY_IS_FALSE(recursiveNotificationDetected);
            VERIFY_IS_TRUE(selfCommandWasStored);
            LOG_OUTPUT(L"We expect exactly one notification for the Command change: the relay back to itself is not repeated.");
            VERIFY_ARE_EQUAL(1, notificationsForAssignment);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            auto first = ref new xaml_input::XamlUICommand();
            auto second = ref new xaml_input::XamlUICommand();
            int firstNotificationCount = 0;
            bool recursiveNotificationDetected = false;
            auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);
            canExecuteChangedRegistration.Attach(first, [&]()
            {
                if (++firstNotificationCount == 10)
                {
                    // Break the relay cycle before it overflows the stack.
                    recursiveNotificationDetected = true;
                    second->Command = nullptr;
                }
            });

            int secondNotificationCount = 0;
            auto secondCanExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);
            secondCanExecuteChangedRegistration.Attach(second, [&secondNotificationCount]() { secondNotificationCount++; });

            LOG_OUTPUT(L"Making two XamlUICommands each other's child Command, then notifying one of them.");
            first->Command = second;
            second->Command = first;
            firstNotificationCount = 0;
            secondNotificationCount = 0;
            first->NotifyCanExecuteChanged();
            VERIFY_IS_FALSE(recursiveNotificationDetected);
            LOG_OUTPUT(L"We expect each command to notify exactly once: the second relays the first, and the relay back to the first is not repeated.");
            VERIFY_ARE_EQUAL(1, firstNotificationCount);
            VERIFY_ARE_EQUAL(1, secondNotificationCount);

            second->Command = nullptr;
            first->Command = nullptr;
            canExecuteChangedRegistration.Detach();
            secondCanExecuteChangedRegistration.Detach();
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void CommandingIntegrationTests::ValidateButtonFollowsChainedStandardUICommandChild()
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Loaded);

        xaml_controls::Button^ button;
        xaml_input::StandardUICommand^ standardCommand;
        ToggleableTestCommand^ childCommand;

        RunOnUIThread([&]
        {
            childCommand = ref new ToggleableTestCommand(false /* canExecute */);

            standardCommand = ref new xaml_input::StandardUICommand(xaml_input::StandardUICommandKind::Copy);
            standardCommand->Command = childCommand;

            auto outerCommand = ref new xaml_input::XamlUICommand();
            outerCommand->Command = standardCommand;

            button = ref new xaml_controls::Button();
            button->Command = outerCommand;

            loadedRegistration.Attach(button, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = button;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_FALSE(button->IsEnabled);

            LOG_OUTPUT(L"The app command changes CanExecute to true. We expect the Button to be enabled through both wrappers.");
            childCommand->SetCanExecute(true);
            VERIFY_IS_TRUE(button->IsEnabled);

            childCommand->SetCanExecute(false);
            VERIFY_IS_FALSE(button->IsEnabled);
        });
    }

    void CommandingIntegrationTests::ValidateStandardUICommandKeepsChildSubscriptionWhenKindChanges()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]
        {
            auto childCommand = ref new ToggleableTestCommand(false /* canExecute */);
            auto standardCommand = ref new xaml_input::StandardUICommand(xaml_input::StandardUICommandKind::Copy);
            standardCommand->Command = childCommand;

            int canExecuteChangedCount = 0;
            auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::StandardUICommand, CanExecuteChanged);
            canExecuteChangedRegistration.Attach(standardCommand, [&canExecuteChangedCount]() { canExecuteChangedCount++; });

            childCommand->SetCanExecute(true);
            VERIFY_ARE_EQUAL(1, canExecuteChangedCount);

            LOG_OUTPUT(L"Changing StandardUICommand.Kind. We expect the StandardUICommand to keep listening to its child command.");
            standardCommand->Kind = xaml_input::StandardUICommandKind::Paste;
            VERIFY_ARE_EQUAL(1, childCommand->HandlerCount());

            canExecuteChangedCount = 0;
            childCommand->SetCanExecute(false);
            VERIFY_ARE_EQUAL(1, canExecuteChangedCount);
            VERIFY_IS_FALSE(standardCommand->CanExecute(nullptr));

            canExecuteChangedRegistration.Detach();
            standardCommand->Command = nullptr;
            VERIFY_ARE_EQUAL(0, childCommand->HandlerCount());
        });
    }

    void CommandingIntegrationTests::ValidateButtonFollowsChildChangeMadeByCanExecuteChangedListener()
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Loaded);
        auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);

        xaml_controls::Button^ button;
        xaml_input::XamlUICommand^ uiCommand;
        ToggleableTestCommand^ childCommand;

        RunOnUIThread([&]
        {
            childCommand = ref new ToggleableTestCommand(false /* canExecute */);
            uiCommand = ref new xaml_input::XamlUICommand();
            uiCommand->Command = childCommand;

            button = ref new xaml_controls::Button();
            button->Command = uiCommand;

            loadedRegistration.Attach(button, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = button;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_FALSE(button->IsEnabled);

            // Added after the Button's handler, so it runs after the Button has read CanExecute. Each time it runs it
            // applies the next queued CanExecute value to the child command (which raises CanExecuteChanged again).
            std::vector<bool> valuesToApply;
            canExecuteChangedRegistration.Attach(uiCommand, [&]()
            {
                if (!valuesToApply.empty())
                {
                    bool value = valuesToApply.front();
                    valuesToApply.erase(valuesToApply.begin());
                    childCommand->SetCanExecute(value);
                }
            });

            LOG_OUTPUT(L"The app command changes CanExecute to true; a listener sets it back to false while the event is raised.");
            valuesToApply = { false };
            childCommand->SetCanExecute(true);
            VERIFY_IS_TRUE(valuesToApply.empty());
            LOG_OUTPUT(L"We expect the Button to show the final state: disabled.");
            VERIFY_IS_FALSE(button->IsEnabled);

            LOG_OUTPUT(L"The app command changes CanExecute to true; the listener sets it to false, then back to true.");
            valuesToApply = { false, true };
            childCommand->SetCanExecute(true);
            VERIFY_IS_TRUE(valuesToApply.empty());
            LOG_OUTPUT(L"We expect the Button to show the final state: enabled.");
            VERIFY_IS_TRUE(childCommand->CanExecute(nullptr));
            VERIFY_IS_TRUE(button->IsEnabled);

            canExecuteChangedRegistration.Detach();
            childCommand->SetCanExecute(false);
            VERIFY_IS_FALSE(button->IsEnabled);
        });
    }

    void CommandingIntegrationTests::ValidateCommandReplacedFromChildRemoveAccessorOrListener()
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Loaded);
        auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);

        xaml_controls::Button^ button;
        xaml_input::XamlUICommand^ uiCommand;
        ToggleableTestCommand^ first;
        ToggleableTestCommand^ second;
        ToggleableTestCommand^ third;

        RunOnUIThread([&]
        {
            first = ref new ToggleableTestCommand(false /* canExecute */);
            second = ref new ToggleableTestCommand(false /* canExecute */);
            third = ref new ToggleableTestCommand(true /* canExecute */);
            uiCommand = ref new xaml_input::XamlUICommand();
            uiCommand->Command = first;

            button = ref new xaml_controls::Button();
            button->Command = uiCommand;

            loadedRegistration.Attach(button, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = button;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_FALSE(button->IsEnabled);

            LOG_OUTPUT(L"Replacing Command; the old child's remove accessor sets Command to a third command.");
            first->OnHandlerRemoved = [&]() { uiCommand->Command = third; };
            uiCommand->Command = second;
            VERIFY_IS_TRUE(dynamic_cast<ToggleableTestCommand^>(uiCommand->Command) == third);
            VERIFY_ARE_EQUAL(0, first->HandlerCount());
            VERIFY_ARE_EQUAL(0, second->HandlerCount());
            VERIFY_ARE_EQUAL(1, third->HandlerCount());
            LOG_OUTPUT(L"We expect the Button to follow the third command (CanExecute true).");
            VERIFY_IS_TRUE(button->IsEnabled);
            third->SetCanExecute(false);
            VERIFY_IS_FALSE(button->IsEnabled);

            LOG_OUTPUT(L"A CanExecuteChanged listener sets Command to another command while the event is raised.");
            bool replacedByListener = false;
            canExecuteChangedRegistration.Attach(uiCommand, [&]()
            {
                if (!replacedByListener)
                {
                    replacedByListener = true;
                    uiCommand->Command = first;
                }
            });
            third->SetCanExecute(true);
            VERIFY_IS_TRUE(replacedByListener);
            VERIFY_IS_TRUE(dynamic_cast<ToggleableTestCommand^>(uiCommand->Command) == first);
            VERIFY_ARE_EQUAL(1, first->HandlerCount());
            VERIFY_ARE_EQUAL(0, third->HandlerCount());
            LOG_OUTPUT(L"We expect the Button to follow the new command (CanExecute false), and then its changes.");
            VERIFY_IS_FALSE(button->IsEnabled);
            canExecuteChangedRegistration.Detach();
            first->SetCanExecute(true);
            VERIFY_IS_TRUE(button->IsEnabled);
            third->SetCanExecute(false);
            VERIFY_IS_TRUE(button->IsEnabled);
        });
    }

    void CommandingIntegrationTests::ValidateNotifyCanExecuteChangedWorkaroundStillWorks()
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Button, Loaded);
        auto canExecuteChangedRegistration = CreateSafeEventRegistration(xaml_input::XamlUICommand, CanExecuteChanged);

        xaml_controls::Button^ button;
        xaml_input::XamlUICommand^ uiCommand;
        ToggleableTestCommand^ childCommand;
        ::Windows::Foundation::EventRegistrationToken workaroundToken;

        RunOnUIThread([&]
        {
            childCommand = ref new ToggleableTestCommand(false /* canExecute */);
            uiCommand = ref new xaml_input::XamlUICommand();
            uiCommand->Command = childCommand;

            // The workaround apps used before XamlUICommand relayed CanExecuteChanged.
            xaml_input::XamlUICommand^ captured = uiCommand;
            workaroundToken = childCommand->CanExecuteChanged += ref new wf::EventHandler<Platform::Object^>(
                [captured](Platform::Object^, Platform::Object^) { captured->NotifyCanExecuteChanged(); });

            button = ref new xaml_controls::Button();
            button->Command = uiCommand;

            loadedRegistration.Attach(button, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = button;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_FALSE(button->IsEnabled);

            int canExecuteChangedCount = 0;
            canExecuteChangedRegistration.Attach(uiCommand, [&canExecuteChangedCount]() { canExecuteChangedCount++; });

            LOG_OUTPUT(L"The app command changes CanExecute; the app also calls XamlUICommand.NotifyCanExecuteChanged from its own handler.");
            childCommand->SetCanExecute(true);
            LOG_OUTPUT(L"We expect the Button to be enabled, with one notification from the app and one from the relay.");
            VERIFY_IS_TRUE(button->IsEnabled);
            VERIFY_ARE_EQUAL(2, canExecuteChangedCount);

            childCommand->SetCanExecute(false);
            VERIFY_IS_FALSE(button->IsEnabled);

            canExecuteChangedRegistration.Detach();
            childCommand->CanExecuteChanged -= workaroundToken;
        });
    }
    void CommandingIntegrationTests::ValidateAppBarButtonFollowsChildCommandCanExecuteChanged()
    {
        // GitHub #8906: AppBarButton.Command is a XamlUICommand whose Command is an app ICommand.
        // The button must follow the app command's CanExecuteChanged, also when CanExecute was false when the button loaded.
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);

        xaml_controls::StackPanel^ root;
        xaml_controls::CommandBar^ commandBar;
        xaml_controls::AppBarButton^ appBarButton;
        xaml_controls::Button^ directButton;
        ToggleableTestCommand^ childCommand;

        RunOnUIThread([&]
        {
            childCommand = ref new ToggleableTestCommand(false /* canExecute */);

            auto uiCommand = ref new xaml_input::XamlUICommand();
            uiCommand->Label = ref new Platform::String(L"Command");
            uiCommand->Command = childCommand;

            appBarButton = ref new xaml_controls::AppBarButton();
            appBarButton->Command = uiCommand;

            // Control: a Button that uses the app command directly already follows CanExecuteChanged.
            directButton = ref new xaml_controls::Button();
            directButton->Content = ref new Platform::String(L"Direct");
            directButton->Command = childCommand;

            commandBar = ref new xaml_controls::CommandBar();
            commandBar->PrimaryCommands->Append(appBarButton);

            root = ref new xaml_controls::StackPanel();
            root->Children->Append(commandBar);
            root->Children->Append(directButton);

            loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = root;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            LOG_OUTPUT(L"CanExecute was false when the buttons loaded. We expect both buttons to be disabled.");
            VERIFY_IS_FALSE(directButton->IsEnabled);
            VERIFY_IS_FALSE(appBarButton->IsEnabled);

            LOG_OUTPUT(L"The app command changes CanExecute to true and raises CanExecuteChanged.");
            childCommand->SetCanExecute(true);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_TRUE(directButton->IsEnabled);
            LOG_OUTPUT(L"We expect the AppBarButton to be enabled.");
            VERIFY_IS_TRUE(appBarButton->IsEnabled);

            LOG_OUTPUT(L"The app command changes CanExecute to false. We expect the AppBarButton to be disabled.");
            childCommand->SetCanExecute(false);
            VERIFY_IS_FALSE(appBarButton->IsEnabled);

            LOG_OUTPUT(L"Unloading the CommandBar while CanExecute is false.");
            root->Children->RemoveAt(0);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            LOG_OUTPUT(L"Reloading the CommandBar while CanExecute is still false.");
            root->Children->InsertAt(0, commandBar);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_FALSE(appBarButton->IsEnabled);

            LOG_OUTPUT(L"The app command changes CanExecute to true. We expect the reloaded AppBarButton to be enabled.");
            childCommand->SetCanExecute(true);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_TRUE(appBarButton->IsEnabled);
        });
    }

    void CommandingIntegrationTests::ValidateSelectionFlyoutDismissalOnPointerMove()
    {
        ValidateSelectionFlyoutDismissalOnPointerMove(false /* shouldExpandBeforePointerMove */);
    }
    
    void CommandingIntegrationTests::ValidateSelectionFlyoutDoesNotDismissAfterExpand()
    {
        ValidateSelectionFlyoutDismissalOnPointerMove(true /* shouldExpandBeforePointerMove */);
    }
    
    void CommandingIntegrationTests::ValidateSelectionFlyoutDismissalOnPointerMove(bool shouldExpandBeforePointerMove)
    {
        TestCleanupWrapper cleanup;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);
        auto openedEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto closedEvent = std::make_shared<Event>();
        auto closedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);

        xaml_controls::RichEditBox^ richEditBox = nullptr;
        xaml_controls::Button^ button = nullptr;

        RunOnUIThread([&]
        {
            xaml_controls::StackPanel^ stackPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel
                        xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                        <RichEditBox x:Name="richEditBox" Margin="50"/>
                        <Button x:Name="button" Content="button" Margin="50"/>
                    </StackPanel>)"));

            VERIFY_IS_NOT_NULL(stackPanel);

            richEditBox = safe_cast<xaml_controls::RichEditBox^>(stackPanel->FindName(L"richEditBox"));
            button = safe_cast<xaml_controls::Button^>(stackPanel->FindName(L"button"));

            loadedRegistration.Attach(stackPanel, [loadedEvent]()
            {
                LOG_OUTPUT(L"StackPanel Loaded event raised.");
                loadedEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        LOG_OUTPUT(L"Waiting for StackPanel to load.");
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Focusing RichEditBox control.");
        ControlHelper::EnsureFocused(richEditBox);

        RunOnUIThread([&]
        {
            LOG_OUTPUT(L"Hooking up Opened and Closed events.");
            openedRegistration.Attach(richEditBox->SelectionFlyout, [openedEvent]()
            {
                LOG_OUTPUT(L"FlyoutBase Opened event raised.");
                openedEvent->Set();
            });

            closedRegistration.Attach(richEditBox->SelectionFlyout, [closedEvent]()
            {
                LOG_OUTPUT(L"FlyoutBase Closed event raised.");
                closedEvent->Set();
            });
        });

        LOG_OUTPUT(L"Entering text into the first RichEditBox.");
        TestServices::KeyboardHelper->PressKeySequence(L"test");
        TestServices::WindowHelper->WaitForIdle();
        
        wf::Point doubleClickPoint{};
        
        RunOnUIThread([&]
        {
            auto transformToRoot = richEditBox->TransformToVisual(nullptr);
            doubleClickPoint = transformToRoot->TransformPoint(wf::Point(20, 20));
        });

        LOG_OUTPUT(L"Moving mouse over the first RichEditBox.");
        TestServices::InputHelper->MoveMouse(doubleClickPoint);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Double-clicking the first RichEditBox to select text and bring up the SelectionFlyout.");
        TestServices::InputHelper->LeftMouseClick(doubleClickPoint);
        TestServices::WindowHelper->WaitForIdle();

        TestServices::InputHelper->LeftMouseClick(doubleClickPoint);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Waiting for SelectionFlyout to open.");
        openedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_TRUE(richEditBox->SelectionFlyout->IsOpen);
        });
        
        if (shouldExpandBeforePointerMove)
        {
            xaml_controls::Button^ moreButton = nullptr;
            
            auto commandBarOpenedEvent = std::make_shared<Event>();
            auto commandBarOpenedRegistration = CreateSafeEventRegistration(xaml_controls::CommandBar, Opened);
            
            RunOnUIThread([&]
            {
                auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(button->XamlRoot);
                auto commandBar = TreeHelper::GetVisualChildByType<xaml_controls::CommandBar>(safe_cast<xaml::FrameworkElement^>(popups->GetAt(popups->Size - 1)->Child));
                moreButton = safe_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(commandBar, L"MoreButton"));
                
                commandBarOpenedRegistration.Attach(commandBar, [commandBarOpenedEvent]()
                {
                    LOG_OUTPUT(L"CommandBar Opened event raised.");
                    commandBarOpenedEvent->Set();
                });
            });

            TestServices::InputHelper->LeftMouseClick(moreButton);
            
            commandBarOpenedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        LOG_OUTPUT(L"Moving mouse over the Button to hide the SelectionFlyout.");
        TestServices::InputHelper->MoveMouse(button);
        TestServices::WindowHelper->WaitForIdle();

        if (shouldExpandBeforePointerMove)
        {
            LOG_OUTPUT(L"SelectionFlyout should not have closed.");
            VERIFY_IS_FALSE(closedEvent->HasFired());
            
            RunOnUIThread([&]
            {
                VERIFY_IS_TRUE(richEditBox->SelectionFlyout->IsOpen);
                
                LOG_OUTPUT(L"Now manually close the SelectionFlyout so we don't have a leftover open popup.");
                richEditBox->SelectionFlyout->Hide();
            });
        }

        LOG_OUTPUT(L"Waiting for SelectionFlyout to close.");
        closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_IS_FALSE(richEditBox->SelectionFlyout->IsOpen);
        });
    }

    void CommandingIntegrationTests::ValidateKeyboardingToOpenSubMenuGivesFocus()
    {
        TestCleanupWrapper cleanup;

        auto gridLoadedEvent = std::make_shared<Event>();
        auto gridLoadedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, Loaded);
        auto outerFlyoutOpenedEvent = std::make_shared<Event>();
        auto outerFlyoutOpenedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto outerFlyoutClosedEvent = std::make_shared<Event>();
        auto outerFlyoutClosedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);
        auto menuFlyoutItem1GotFocusEvent = std::make_shared<Event>();
        auto menuFlyoutItem1GotFocusRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyoutItem, GotFocus);
        auto menuFlyoutItem2GotFocusEvent = std::make_shared<Event>();
        auto menuFlyoutItem2GotFocusRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyoutItem, GotFocus);

        xaml_controls::Grid^ rootGrid = nullptr;
        xaml_controls::AppBarButton^ appBarButtonWithFlyout = nullptr;
        xaml_controls::MenuFlyoutSubItem^ menuFlyoutSubItem = nullptr;

        RunOnUIThread([&]
        {
            rootGrid = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                LR"(<Grid
                        xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
                        Background="Transparent">
                        <Grid.ContextFlyout>
                            <CommandBarFlyout x:Name="CommandBarFlyout" Placement="BottomEdgeAlignedLeft">
                                <CommandBarFlyout.SecondaryCommands>
                                    <AppBarButton Label="Item 1" />
                                    <AppBarButton Label="Item 2" x:Name="AppBarButtonWithFlyout">
                                        <AppBarButton.Flyout>
                                            <MenuFlyout>
                                                <MenuFlyoutItem Text="Sub item 1" x:Name="MenuFlyoutItem1" />
                                                <MenuFlyoutSubItem Text="Sub item 2" x:Name="MenuFlyoutSubItem">
                                                    <MenuFlyoutItem Text="Sub sub item 1" x:Name="MenuFlyoutItem2" />
                                                </MenuFlyoutSubItem>
                                            </MenuFlyout>
                                        </AppBarButton.Flyout>
                                    </AppBarButton>
                                </CommandBarFlyout.SecondaryCommands>
                            </CommandBarFlyout>
                        </Grid.ContextFlyout>
                    </Grid>)"));

            auto commandBarFlyout = safe_cast<xaml_controls::CommandBarFlyout^>(rootGrid->FindName(L"CommandBarFlyout"));
            appBarButtonWithFlyout = safe_cast<xaml_controls::AppBarButton^>(rootGrid->FindName(L"AppBarButtonWithFlyout"));
            auto menuFlyoutItem1 = safe_cast<xaml_controls::MenuFlyoutItem^>(rootGrid->FindName(L"MenuFlyoutItem1"));
            menuFlyoutSubItem = safe_cast<xaml_controls::MenuFlyoutSubItem^>(rootGrid->FindName(L"MenuFlyoutSubItem"));
            auto menuFlyoutItem2 = safe_cast<xaml_controls::MenuFlyoutItem^>(rootGrid->FindName(L"MenuFlyoutItem2"));

            gridLoadedRegistration.Attach(rootGrid, [gridLoadedEvent]()
            {
                LOG_OUTPUT(L"Grid loaded.");
                gridLoadedEvent->Set();
            });

            outerFlyoutOpenedRegistration.Attach(commandBarFlyout, [outerFlyoutOpenedEvent]()
            {
                LOG_OUTPUT(L"CommandBarFlyout opened.");
                outerFlyoutOpenedEvent->Set();
            });

            outerFlyoutClosedRegistration.Attach(commandBarFlyout, [outerFlyoutClosedEvent]()
            {
                LOG_OUTPUT(L"CommandBarFlyout closed.");
                outerFlyoutClosedEvent->Set();
            });

            menuFlyoutItem1GotFocusRegistration.Attach(menuFlyoutItem1, [menuFlyoutItem1GotFocusEvent]()
            {
                LOG_OUTPUT(L"MenuFlyoutItem1 got focus.");
                menuFlyoutItem1GotFocusEvent->Set();
            });

            menuFlyoutItem2GotFocusRegistration.Attach(menuFlyoutItem2, [menuFlyoutItem2GotFocusEvent]()
            {
                LOG_OUTPUT(L"MenuFlyoutItem2 got focus.");
                menuFlyoutItem2GotFocusEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = rootGrid;
        });

        LOG_OUTPUT(L"Waiting for the grid to load.");
        gridLoadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Right-click to open the context flyout.");
        TestServices::InputHelper->MoveMouse(rootGrid);
        TestServices::InputHelper->MouseButtonDown(rootGrid, 50, 50, MouseButton::Right);
        TestServices::InputHelper->MouseButtonUp(rootGrid, 50, 50, MouseButton::Right);

        outerFlyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Mouse over the AppBarButton with a flyout to open the flyout. The flyout should get focus.");
        TestServices::InputHelper->MoveMouse(appBarButtonWithFlyout);

        menuFlyoutItem1GotFocusEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Mouse over the MenuFlyoutSubItem to open the sub-menu. The sub-menu should get focus");
        TestServices::InputHelper->MoveMouse(menuFlyoutSubItem);

        menuFlyoutItem2GotFocusEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Cancel three times to close the flyouts.");
        CommonInputHelper::Cancel(InputDevice::Keyboard);
        CommonInputHelper::Cancel(InputDevice::Keyboard);
        CommonInputHelper::Cancel(InputDevice::Keyboard);

        outerFlyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    
    void CommandingIntegrationTests::ValidateNoLayoutCycleAt125PercentScale()
    {
        TestCleanupWrapper cleanup;
        
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(::Windows::Foundation::Size(400, 400), 1.25f);

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);
        auto openedEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto closedEvent = std::make_shared<Event>();
        auto closedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);

        xaml_controls::Button^ button = nullptr;
        xaml_controls::CommandBarFlyout^ flyout = nullptr;
        xaml_controls::AppBarSeparator^ appBarSeparator = nullptr;

        RunOnUIThread([&]
        {
            xaml_controls::StackPanel^ stackPanel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel
                        xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                        <Button x:Name="Button" Content="button" Margin="50">
                            <Button.Flyout>
                                <CommandBarFlyout x:Name="CommandBarFlyout" Placement="Right">
                                    <CommandBarFlyout.SecondaryCommands>
                                        <AppBarButton Label="Undo" Icon="Undo" />
                                        <AppBarSeparator IsTabStop="False" />
                                        <AppBarButton Label="Redo" Icon="Redo" />
                                        <AppBarButton Label="Select all" />
                                        <AppBarToggleButton Label="Favorite" Icon="Favorite" />
                                        <AppBarButton Label="AppBarButton with long label" Visibility="Collapsed" />
                                        <AppBarSeparator x:Name="AppBarSeparator" IsTabStop="False" />
                                        <AppBarButton Label="Text" />
                                        <AppBarButton Label="Text" />
                                        <AppBarSeparator IsTabStop="False" />
                                        <AppBarButton Label="Text" />
                                        <AppBarButton Label="Text" />
                                    </CommandBarFlyout.SecondaryCommands>
                                </CommandBarFlyout>
                            </Button.Flyout>
                        </Button>
                    </StackPanel>)"));

            button = safe_cast<xaml_controls::Button^>(stackPanel->FindName(L"Button"));
            flyout = safe_cast<xaml_controls::CommandBarFlyout^>(stackPanel->FindName(L"CommandBarFlyout"));
            appBarSeparator = safe_cast<xaml_controls::AppBarSeparator^>(stackPanel->FindName(L"AppBarSeparator"));

            loadedRegistration.Attach(stackPanel, [loadedEvent]()
            {
                LOG_OUTPUT(L"StackPanel Loaded event raised.");
                loadedEvent->Set();
            });
            
            openedRegistration.Attach(flyout, [openedEvent]()
            {
                LOG_OUTPUT(L"CommandBarFlyout Opened event raised.");
                openedEvent->Set();
            });

            closedRegistration.Attach(flyout, [closedEvent]()
            {
                LOG_OUTPUT(L"CommandBarFlyout Closed event raised.");
                closedEvent->Set();
            });

            TestServices::WindowHelper->WindowContent = stackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Opening the flyout.");
        
        RunOnUIThread([&]
        {
            flyout->ShowAt(button);
        });
        
        openedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Try scrolling down. We should not hit a layout cycle.");
        
        // We'll use the AppBarSeparator just as something in the middle of the CommandBarFlyout's ScrollViewer.
        TestServices::InputHelper->ScrollMouseWheel(appBarSeparator, -1);

        LOG_OUTPUT(L"Closing the flyout. The app would have crashed by now if the layout cycle repro'd.");

        RunOnUIThread([&]
        {
            flyout->Hide();
        });
        
        closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }
    
    void CommandingIntegrationTests::ValidateCommandLibraryKind(
        xaml_input::StandardUICommandKind kind,
        Platform::String^ expectedLabel,
        xaml_controls::Symbol expectedSymbol,
        ::Windows::System::VirtualKey expectedAcceleratorKey,
        ::Windows::System::VirtualKeyModifiers expectedAcceleratorModifiers,
        Platform::String^ expectedDescription)
    {
        RunOnUIThread([&]
        {
            ValidateCommandLibraryKind(
                ref new xaml_input::StandardUICommand(kind),
                expectedLabel,
                expectedSymbol,
                expectedAcceleratorKey,
                expectedAcceleratorModifiers,
                expectedDescription);
        });
    }
    
    void CommandingIntegrationTests::ValidateCommandLibraryKind(
        xaml_input::StandardUICommand^ command,
        Platform::String^ expectedLabel,
        xaml_controls::Symbol expectedSymbol,
        ::Windows::System::VirtualKey expectedAcceleratorKey,
        ::Windows::System::VirtualKeyModifiers expectedAcceleratorModifiers,
        Platform::String^ expectedDescription)
    {
        RunOnUIThread([&]
        {
            auto expectedSymbolIconSource = ref new xaml_controls::SymbolIconSource();
            expectedSymbolIconSource->Symbol = expectedSymbol;
            
            ValidateCommandLibraryKind(
                command,
                expectedLabel,
                expectedSymbolIconSource,
                expectedAcceleratorKey,
                expectedAcceleratorModifiers,
                expectedDescription);
        });
    }
    
    void CommandingIntegrationTests::ValidateCommandLibraryKind(
        xaml_input::StandardUICommand^ command,
        Platform::String^ expectedLabel,
        xaml_controls::SymbolIconSource^ expectedSymbolIconSource,
        ::Windows::System::VirtualKey expectedAcceleratorKey,
        ::Windows::System::VirtualKeyModifiers expectedAcceleratorModifiers,
        Platform::String^ expectedDescription)
    {
        RunOnUIThread([&]
        {
            LOG_OUTPUT(L"Expected label: \"%s\"", expectedLabel->Data());
            LOG_OUTPUT(L"Actual label: \"%s\"", command->Label->Data());
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(expectedLabel, command->Label) == 0);
            
            auto symbolIconSource = safe_cast<xaml_controls::SymbolIconSource^>(command->IconSource);

            if (expectedSymbolIconSource != nullptr)
            {
                VERIFY_IS_NOT_NULL(symbolIconSource);
                VERIFY_ARE_EQUAL(expectedSymbolIconSource->Symbol, symbolIconSource->Symbol);
            }
            else
            {
                VERIFY_IS_NULL(symbolIconSource);
            }

            if (expectedAcceleratorKey != ::Windows::System::VirtualKey::None)
            {
                VERIFY_ARE_EQUAL(1u, command->KeyboardAccelerators->Size);
                xaml_input::KeyboardAccelerator^ actualKeyboardAccelerator = command->KeyboardAccelerators->GetAt(0);

                LOG_OUTPUT(L"Expected keyboard accelerator key: %d", expectedAcceleratorKey);
                LOG_OUTPUT(L"Actual keyboard accelerator key: %d", actualKeyboardAccelerator->Key);
                VERIFY_ARE_EQUAL(expectedAcceleratorKey, actualKeyboardAccelerator->Key);
                LOG_OUTPUT(L"Expected keyboard accelerator key modifiers: %d", expectedAcceleratorModifiers);
                LOG_OUTPUT(L"Actual keyboard accelerator key modifiers: %d", actualKeyboardAccelerator->Modifiers);
                VERIFY_ARE_EQUAL(expectedAcceleratorModifiers, actualKeyboardAccelerator->Modifiers);
            }
            else
            {
                VERIFY_ARE_EQUAL(0u, command->KeyboardAccelerators->Size);
            }

            LOG_OUTPUT(L"Expected description: \"%s\"", expectedDescription->Data());
            LOG_OUTPUT(L"Actual description: \"%s\"", command->Description->Data());
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(expectedDescription, command->Description) == 0);
        });
    }

    void CommandingIntegrationTests::ValidateCommandLibraryKindPseudoLoc(
        xaml_input::StandardUICommandKind kind,
        Platform::String^ englishLabel,
        Platform::String^ englishDescription)
    {
        RunOnUIThread([&]
        {
            auto command = ref new xaml_input::StandardUICommand(kind);
            
            LOG_OUTPUT(L"English label: \"%s\"", englishLabel->Data());
            LOG_OUTPUT(L"Pseudo-loc label: \"%s\"", command->Label->Data());
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(englishLabel, command->Label) != 0);

            LOG_OUTPUT(L"English description: \"%s\"", englishDescription->Data());
            LOG_OUTPUT(L"Pseudo-loc description: \"%s\"", command->Description->Data());
            VERIFY_IS_TRUE(Platform::String::CompareOrdinal(englishDescription, command->Description) != 0);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Commanding
