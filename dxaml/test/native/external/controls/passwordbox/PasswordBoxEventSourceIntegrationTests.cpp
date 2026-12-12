// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PasswordBoxEventSourceIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>
#include <UIAutomationHelper.h>
#include <AutomationClient\AutomationClientManager.h>
#include <array>
#include <atomic>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace PasswordBoxEventSourceTestTypes {

    inline uintptr_t GetIdentity(Platform::Object^ object)
    {
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if (object == nullptr || FAILED(reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
        {
            return 0;
        }
        return reinterpret_cast<uintptr_t>(identity.Get());
    }

    // An app validation command that records the controls it is asked about; CanValidateCore returns a fixed answer.
    ref class RecordingPasswordValidationCommand sealed : public xaml_controls::InputValidationCommand
    {
    internal:
        RecordingPasswordValidationCommand(bool canValidateResult) : m_canValidateResult(canValidateResult) {}

        int canValidateCount = 0;
        int validateCount = 0;
        uintptr_t lastCanValidateControl = 0;
        uintptr_t lastValidateControl = 0;

    public:
        virtual bool CanValidateCore(xaml_controls::IInputValidationControl^ validationControl) override
        {
            ++canValidateCount;
            lastCanValidateControl = GetIdentity(validationControl);
            return m_canValidateResult;
        }

        virtual void ValidateCore(xaml_controls::IInputValidationControl^ validationControl) override
        {
            ++validateCount;
            lastValidateControl = GetIdentity(validationControl);
        }

    private:
        bool m_canValidateResult;
    };

    // Direct activation of InputValidationContext crashes (its factory writes through a null inner pointer),
    // so the test constructs it through this aggregating subclass.
    ref class RequiredInputValidationContext sealed : public xaml_controls::InputValidationContext
    {
    internal:
        RequiredInputValidationContext(Platform::String^ memberName, bool isInputRequired)
            : xaml_controls::InputValidationContext(memberName, isInputRequired)
        {}
    };

    // InputValidationError's factory has the same direct-activation problem, so errors are created through a subclass.
    ref class PasswordValidationError sealed : public xaml_controls::InputValidationError
    {
    internal:
        PasswordValidationError(Platform::String^ errorMessage) : xaml_controls::InputValidationError(errorMessage) {}
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace PasswordBox {

    namespace
    {
        // Returns the text of the first UIA TextPattern selection range of the element with the given automation name.
        std::wstring GetUiaSelectionText(const wchar_t* automationName)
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
                    wrl::ComPtr<IUIAutomationTextRangeArray> ranges;
                    wrl::ComPtr<IUIAutomationTextRange> range;
                    int count = 0;
                    AutoBSTR value;
                    if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern))) && pattern &&
                        SUCCEEDED(pattern->GetSelection(&ranges)) && ranges &&
                        SUCCEEDED(ranges->get_Length(&count)) && count > 0 &&
                        SUCCEEDED(ranges->GetElement(0, &range)) && range &&
                        SUCCEEDED(range->GetText(-1, value.ReleaseAndGetAddressOf())))
                    {
                        text = value ? static_cast<BSTR>(value) : L"";
                    }
                    else
                    {
                        text = L"<no UIA selection>";
                    }
                });
            }
            LOG_OUTPUT(L"UIA selection text of '%s': '%s'", automationName, text.c_str());
            return text;
        }

        // Must be called on the UI thread. Current state of the template's InputValidationEnabledStates group.
        std::wstring GetValidationEnabledState(xaml_controls::Control^ control)
        {
            auto rootVisual = xaml_media::VisualTreeHelper::GetChildrenCount(control) > 0
                ? dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(control, 0)) : nullptr;
            if (rootVisual)
            {
                std::wstring names;
                for (auto group : xaml::VisualStateManager::GetVisualStateGroups(rootVisual))
                {
                    if (group->Name == L"InputValidationEnabledStates")
                    {
                        return group->CurrentState ? std::wstring(group->CurrentState->Name->Data()) : std::wstring(L"<none>");
                    }
                    names += std::wstring(group->Name->Data()) + L" ";
                }
                LOG_OUTPUT(L"Template root %s has the state groups: %s", rootVisual->GetType()->FullName->Data(), names.c_str());
            }
            return std::wstring(L"<no group>");
        }

        // Must be called on the UI thread.
        bool IsRequiredHeaderShown(xaml_controls::PasswordBox^ passwordBox)
        {
            auto presenter = TreeHelper::GetVisualChildByName(passwordBox, L"RequiredHeaderPresenter");
            return presenter != nullptr && presenter->Visibility == xaml::Visibility::Visible;
        }

        struct ValidationEventLog
        {
            std::array<int, 3> errorCount{};
            std::array<xaml_controls::InputValidationErrorEventAction, 3> errorAction{};
            std::array<uintptr_t, 3> errorIdentity{};
            int errorsChangedCount = 0; // logged only (see VerifyValidationEventSubscriptionsSurvivePasswordChanges)
            int foreignSenderCount = 0;
        };

        struct DoubleTapLog
        {
            int count = 0;
            Microsoft::UI::Input::PointerDeviceType deviceType = Microsoft::UI::Input::PointerDeviceType::Touch;
            bool handled = false;
            Platform::Object^ originalSource;
        };
    }

    bool PasswordBoxEventSourceIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PasswordBoxEventSourceIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PasswordBoxEventSourceIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PasswordBoxEventSourceIntegrationTests::VerifyMouseDoubleClickRaisesDoubleTapped()
    {
        TestCleanupWrapper cleanup;

        const wchar_t* automationName = L"W7DoubleTapPasswordBox";
        auto log = std::make_shared<DoubleTapLog>();
        auto doubleTappedEvent = std::make_shared<Event>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::PasswordBox^ passwordBox = nullptr;
        xaml_input::DoubleTappedEventHandler^ handler = nullptr;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            passwordBox = ref new xaml_controls::PasswordBox();
            passwordBox->Width = 200;
            passwordBox->PasswordChar = L"%";
            passwordBox->Password = L"abcdef";
            xaml_automation::AutomationProperties::SetName(passwordBox, ref new Platform::String(automationName));
            root->Children->Append(passwordBox);
            handler = ref new xaml_input::DoubleTappedEventHandler([log, doubleTappedEvent](Platform::Object^, xaml_input::DoubleTappedRoutedEventArgs^ args)
            {
                ++log->count;
                log->deviceType = args->PointerDeviceType;
                log->handled = args->Handled;
                log->originalSource = args->OriginalSource;
                doubleTappedEvent->Set();
            });
            root->AddHandler(xaml::UIElement::DoubleTappedEvent, handler, true /*handledEventsToo*/);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        if (!TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }

        wf::Point clickPoint{};
        RunOnUIThread([&]()
        {
            clickPoint = passwordBox->TransformToVisual(nullptr)->TransformPoint(wf::Point(20, static_cast<float>(passwordBox->ActualHeight / 2)));
        });

        LOG_OUTPUT(L"Double-clicking inside the PasswordBox text.");
        TestServices::InputHelper->MoveMouse(clickPoint);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->LeftMouseClick(clickPoint);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->LeftMouseClick(clickPoint);
        doubleTappedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        int count = 0;
        bool sourceInPasswordBox = false;
        bool handled = false;
        auto deviceType = Microsoft::UI::Input::PointerDeviceType::Touch;
        std::wstring password;
        RunOnUIThread([&]()
        {
            count = log->count;
            handled = log->handled;
            deviceType = log->deviceType;
            auto source = dynamic_cast<xaml::DependencyObject^>(log->originalSource);
            sourceInPasswordBox = source != nullptr && TreeHelper::IsAncestorOf(passwordBox, source);
            password = passwordBox->Password->Data();
            root->RemoveHandler(xaml::UIElement::DoubleTappedEvent, handler);
        });

        VERIFY_ARE_EQUAL(1, count);
        VERIFY_ARE_EQUAL(Microsoft::UI::Input::PointerDeviceType::Mouse, deviceType);
        VERIFY_IS_TRUE(sourceInPasswordBox);
        LOG_OUTPUT(L"The PasswordBox forwards the double tap to its text engine, which handles it and selects the word under the pointer.");
        VERIFY_IS_TRUE(handled);
        VERIFY_ARE_EQUAL(std::wstring(L"%%%%%%"), GetUiaSelectionText(automationName));
        VERIFY_ARE_EQUAL(std::wstring(L"abcdef"), password);

        RunOnUIThread([&]()
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot);
            LOG_OUTPUT(L"Closing %u open popup(s).", popups->Size);
            for (auto popup : popups)
            {
                popup->IsOpen = false;
            }
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void PasswordBoxEventSourceIntegrationTests::VerifyInputValidationPropertiesAndCommandOnPasswordChange()
    {
        TestCleanupWrapper cleanup;

        using PasswordBoxEventSourceTestTypes::GetIdentity;
        using PasswordBoxEventSourceTestTypes::RecordingPasswordValidationCommand;

        xaml_controls::PasswordBox^ requiredBox = nullptr;
        xaml_controls::PasswordBox^ plainBox = nullptr;
        xaml_controls::InputValidationContext^ context = nullptr;

        RunOnUIThread([&]()
        {
            // The default style in this host has no validation visuals, so the boxes use a template that declares
            // the documented validation state group and header parts.
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(LR"(
                <StackPanel xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                            xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
                    <StackPanel.Resources>
                        <ControlTemplate x:Key="ValidationTemplate" TargetType="PasswordBox">
                            <Grid>
                                <VisualStateManager.VisualStateGroups>
                                    <VisualStateGroup x:Name="InputValidationEnabledStates">
                                        <VisualState x:Name="CompactValidationEnabled" />
                                        <VisualState x:Name="InlineValidationEnabled" />
                                        <VisualState x:Name="ValidationDisabled" />
                                    </VisualStateGroup>
                                </VisualStateManager.VisualStateGroups>
                                <StackPanel>
                                    <ContentPresenter x:Name="HeaderContentPresenter" Content="{TemplateBinding Header}" Visibility="Collapsed" />
                                    <ContentPresenter x:Name="RequiredHeaderPresenter" Content="*" Visibility="Collapsed" />
                                    <ScrollViewer x:Name="ContentElement" MinHeight="32" />
                                </StackPanel>
                            </Grid>
                        </ControlTemplate>
                    </StackPanel.Resources>
                    <PasswordBox x:Name="RequiredBox" Width="200" Header="Pin" Template="{StaticResource ValidationTemplate}" />
                    <PasswordBox x:Name="PlainBox" Width="200" Header="Plain" Template="{StaticResource ValidationTemplate}" />
                </StackPanel>)"));
            requiredBox = safe_cast<xaml_controls::PasswordBox^>(root->FindName(L"RequiredBox"));
            plainBox = safe_cast<xaml_controls::PasswordBox^>(root->FindName(L"PlainBox"));
            context = ref new PasswordBoxEventSourceTestTypes::RequiredInputValidationContext(L"Pin", true);
            safe_cast<xaml_controls::IInputValidationControl^>(requiredBox)->ValidationContext = context;
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(requiredBox);

            LOG_OUTPUT(L"Defaults: compact, enabled validation without errors.");
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationKind::Auto), static_cast<int>(control->InputValidationKind));
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationMode::Auto), static_cast<int>(control->InputValidationMode));
            VERIFY_IS_NULL(control->ErrorTemplate);
            VERIFY_IS_FALSE(control->HasValidationErrors);
            VERIFY_IS_NOT_NULL(control->ValidationErrors);
            if (control->ValidationErrors)
            {
                VERIFY_ARE_EQUAL(0u, control->ValidationErrors->Size);
            }
            LOG_OUTPUT(L"Required header shown: required=%d plain=%d", IsRequiredHeaderShown(requiredBox), IsRequiredHeaderShown(plainBox));
            VERIFY_ARE_EQUAL(std::wstring(L"CompactValidationEnabled"), GetValidationEnabledState(requiredBox));

            LOG_OUTPUT(L"A required-input context marks the header; a box without one does not show the marker.");
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(context, control->ValidationContext));
            VERIFY_IS_TRUE(control->ValidationContext->IsInputRequired);
            VERIFY_ARE_EQUAL(std::wstring(L"Pin"), std::wstring(control->ValidationContext->MemberName->Data()));
            VERIFY_IS_TRUE(IsRequiredHeaderShown(requiredBox));
            VERIFY_IS_FALSE(IsRequiredHeaderShown(plainBox));
            VERIFY_IS_NULL(safe_cast<xaml_controls::IInputValidationControl^>(plainBox)->ValidationContext);
        });

        auto setAndReadState = [&](std::function<void(xaml_controls::IInputValidationControl^)> change)
        {
            RunOnUIThread([&]() { change(safe_cast<xaml_controls::IInputValidationControl^>(requiredBox)); });
            TestServices::WindowHelper->WaitForIdle();
            std::wstring state;
            RunOnUIThread([&]() { state = GetValidationEnabledState(requiredBox); });
            return state;
        };

        LOG_OUTPUT(L"InputValidationKind and InputValidationMode drive the validation visual state.");
        VERIFY_ARE_EQUAL(std::wstring(L"InlineValidationEnabled"), setAndReadState([](xaml_controls::IInputValidationControl^ c)
        {
            c->InputValidationKind = xaml_controls::InputValidationKind::Inline;
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationKind::Inline), static_cast<int>(c->InputValidationKind));
        }));
        VERIFY_ARE_EQUAL(std::wstring(L"ValidationDisabled"), setAndReadState([](xaml_controls::IInputValidationControl^ c)
        {
            c->InputValidationMode = xaml_controls::InputValidationMode::Disabled;
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationMode::Disabled), static_cast<int>(c->InputValidationMode));
        }));
        VERIFY_ARE_EQUAL(std::wstring(L"InlineValidationEnabled"), setAndReadState([](xaml_controls::IInputValidationControl^ c)
        {
            c->InputValidationMode = xaml_controls::InputValidationMode::Auto;
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationMode::Auto), static_cast<int>(c->InputValidationMode));
        }));
        VERIFY_ARE_EQUAL(std::wstring(L"CompactValidationEnabled"), setAndReadState([](xaml_controls::IInputValidationControl^ c)
        {
            c->InputValidationKind = xaml_controls::InputValidationKind::Compact;
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationKind::Compact), static_cast<int>(c->InputValidationKind));
        }));

        RunOnUIThread([&]()
        {
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(requiredBox);
            auto commandOwner = safe_cast<xaml_controls::IInputValidationControl2^>(requiredBox);
            const uintptr_t requiredBoxIdentity = GetIdentity(requiredBox);

            LOG_OUTPUT(L"The other PasswordBox keeps its default validation state.");
            VERIFY_ARE_EQUAL(std::wstring(L"CompactValidationEnabled"), GetValidationEnabledState(plainBox));

            LOG_OUTPUT(L"ErrorTemplate keeps the assigned template and can be cleared.");
            auto errorTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding ErrorMessage}' /></DataTemplate>"));
            control->ErrorTemplate = errorTemplate;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(errorTemplate, control->ErrorTemplate));
            control->ErrorTemplate = nullptr;
            VERIFY_IS_NULL(control->ErrorTemplate);

            LOG_OUTPUT(L"A password change asks the validation command whether to validate, then validates the PasswordBox.");
            auto approvingCommand = ref new RecordingPasswordValidationCommand(true);
            commandOwner->ValidationCommand = approvingCommand;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(approvingCommand, commandOwner->ValidationCommand));
            requiredBox->Password = L"x";
            VERIFY_ARE_EQUAL(1, approvingCommand->canValidateCount);
            VERIFY_ARE_EQUAL(requiredBoxIdentity, approvingCommand->lastCanValidateControl);
            VERIFY_ARE_EQUAL(1, approvingCommand->validateCount);
            VERIFY_ARE_EQUAL(requiredBoxIdentity, approvingCommand->lastValidateControl);

            LOG_OUTPUT(L"A command that declines is asked but does not validate; the replaced command is no longer used.");
            auto vetoingCommand = ref new RecordingPasswordValidationCommand(false);
            commandOwner->ValidationCommand = vetoingCommand;
            requiredBox->Password = L"xy";
            VERIFY_ARE_EQUAL(1, vetoingCommand->canValidateCount);
            VERIFY_ARE_EQUAL(requiredBoxIdentity, vetoingCommand->lastCanValidateControl);
            VERIFY_ARE_EQUAL(0, vetoingCommand->validateCount);
            VERIFY_ARE_EQUAL(1, approvingCommand->canValidateCount);
            VERIFY_ARE_EQUAL(1, approvingCommand->validateCount);

            requiredBox->Password = L"";
            VERIFY_ARE_EQUAL(2, vetoingCommand->canValidateCount);
            VERIFY_ARE_EQUAL(0, vetoingCommand->validateCount);
            VERIFY_IS_FALSE(control->HasValidationErrors);
            VERIFY_ARE_EQUAL(0u, control->ValidationErrors->Size);

            LOG_OUTPUT(L"After the command is cleared, password changes no longer reach it.");
            commandOwner->ValidationCommand = nullptr;
            VERIFY_IS_NULL(commandOwner->ValidationCommand);
            requiredBox->Password = L"z";
            VERIFY_ARE_EQUAL(2, vetoingCommand->canValidateCount);
            VERIFY_ARE_EQUAL(0, vetoingCommand->validateCount);
            VERIFY_ARE_EQUAL(std::wstring(L"z"), std::wstring(requiredBox->Password->Data()));
        });
    }

    void PasswordBoxEventSourceIntegrationTests::VerifyValidationEventSubscriptionsSurvivePasswordChanges()
    {
        TestCleanupWrapper cleanup;

        using PasswordBoxEventSourceTestTypes::GetIdentity;
        using PasswordBoxEventSourceTestTypes::PasswordValidationError;

        auto log = std::make_shared<ValidationEventLog>();
        xaml_controls::PasswordBox^ passwordBox = nullptr;
        xaml_controls::IInputValidationControl^ control = nullptr;
        PasswordValidationError^ firstError = nullptr;
        PasswordValidationError^ secondError = nullptr;
        std::array<wf::EventRegistrationToken, 3> errorsChangedTokens{};
        std::array<wf::EventRegistrationToken, 3> errorTokens{};
        uintptr_t boxIdentity = 0;

        // Must be called on the UI thread. PasswordBox currently never raises HasValidationErrorsChanged, so those handlers
        // only exercise the add/remove token API and their raise count is logged. Once fixed, assert one invocation per
        // subscribed handler with NewValue true when an error is added and false when the last error is removed.
        auto subscribe = [&](int index)
        {
            errorsChangedTokens[index] = control->HasValidationErrorsChanged += ref new wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^>(
                [log](xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^)
            {
                ++log->errorsChangedCount;
            });
            errorTokens[index] = control->ValidationError += ref new wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^>(
                [log, index, boxIdentity](xaml_controls::IInputValidationControl^ sender, xaml_controls::InputValidationErrorEventArgs^ args)
            {
                ++log->errorCount[index];
                log->errorAction[index] = args->Action;
                log->errorIdentity[index] = GetIdentity(args->Error);
                log->foreignSenderCount += GetIdentity(sender) == boxIdentity ? 0 : 1;
            });
        };

        RunOnUIThread([&]()
        {
            passwordBox = ref new xaml_controls::PasswordBox();
            passwordBox->Password = L"a";
            control = safe_cast<xaml_controls::IInputValidationControl^>(passwordBox);
            boxIdentity = GetIdentity(passwordBox);
            firstError = ref new PasswordValidationError(L"First");
            secondError = ref new PasswordValidationError(L"Second");
            TestServices::WindowHelper->WindowContent = passwordBox;
            subscribe(0);
            subscribe(1);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_NOT_EQUAL(0LL, errorsChangedTokens[0].Value, L"Adding a HasValidationErrorsChanged handler returns a token");
        VERIFY_ARE_NOT_EQUAL(0LL, errorsChangedTokens[1].Value);
        VERIFY_ARE_NOT_EQUAL(errorsChangedTokens[0].Value, errorsChangedTokens[1].Value, L"Each added handler gets its own token");

        // Runs the change on the UI thread, lets queued events run and verifies the handler counts and the error state.
        auto changeAndVerify = [&](std::function<void()> change, std::array<int, 3> expectedErrors, bool expectedHasErrors)
        {
            bool changed = false;
            RunOnUIThread([&]()
            {
                try { change(); changed = true; }
                catch (Platform::Exception^ e) { LOG_OUTPUT(L"Change threw 0x%08x", e->HResult); }
            });
            VERIFY_IS_TRUE(changed);
            TestServices::WindowHelper->WaitForIdle();
            ValidationEventLog snapshot;
            bool hasErrors = !expectedHasErrors;
            unsigned int errorsSize = 99;
            RunOnUIThread([&]()
            {
                snapshot = *log;
                hasErrors = control->HasValidationErrors;
                errorsSize = control->ValidationErrors->Size;
            });
            LOG_OUTPUT(L"ValidationError counts %d/%d/%d, HasValidationErrors=%d, errors=%u, HasValidationErrorsChanged raises %d",
                snapshot.errorCount[0], snapshot.errorCount[1], snapshot.errorCount[2], hasErrors, errorsSize, snapshot.errorsChangedCount);
            for (size_t i = 0; i < expectedErrors.size(); ++i)
            {
                VERIFY_ARE_EQUAL(expectedErrors[i], snapshot.errorCount[i]);
            }
            VERIFY_ARE_EQUAL(0, snapshot.foreignSenderCount);
            VERIFY_ARE_EQUAL(expectedHasErrors, hasErrors);
            VERIFY_ARE_EQUAL(expectedHasErrors ? 1u : 0u, errorsSize);
            return snapshot;
        };
        auto verifyLast = [](const ValidationEventLog& snapshot, int index, xaml_controls::InputValidationErrorEventAction action, uintptr_t error)
        {
            VERIFY_ARE_EQUAL(static_cast<int>(action), static_cast<int>(snapshot.errorAction[index]));
            VERIFY_ARE_EQUAL(error, snapshot.errorIdentity[index]);
        };
        const auto added = xaml_controls::InputValidationErrorEventAction::Added;
        const auto removed = xaml_controls::InputValidationErrorEventAction::Removed;

        LOG_OUTPUT(L"Password edits without validation errors raise no validation event.");
        changeAndVerify([&]() { passwordBox->Password = L"ab"; passwordBox->Password = L""; }, { 0, 0, 0 }, false);

        LOG_OUTPUT(L"Adding an error sets HasValidationErrors and raises ValidationError(Added, error) on both subscribers.");
        auto snapshot = changeAndVerify([&]() { control->ValidationErrors->Append(firstError); }, { 1, 1, 0 }, true);
        verifyLast(snapshot, 0, added, GetIdentity(firstError));
        verifyLast(snapshot, 1, added, GetIdentity(firstError));

        LOG_OUTPUT(L"A password edit while the error is present raises no further validation event.");
        changeAndVerify([&]() { passwordBox->Password = L"abc"; }, { 1, 1, 0 }, true);

        LOG_OUTPUT(L"After one handler of each event is removed, removing the error reaches only the remaining ValidationError handler.");
        snapshot = changeAndVerify([&]()
        {
            control->HasValidationErrorsChanged -= errorsChangedTokens[1];
            control->ValidationError -= errorTokens[0];
            control->ValidationErrors->RemoveAt(0);
        }, { 1, 2, 0 }, false);
        verifyLast(snapshot, 0, added, GetIdentity(firstError));
        verifyLast(snapshot, 1, removed, GetIdentity(firstError));

        LOG_OUTPUT(L"With every handler removed, adding an error reaches no handler.");
        changeAndVerify([&]()
        {
            control->HasValidationErrorsChanged -= errorsChangedTokens[0];
            control->ValidationError -= errorTokens[1];
            control->ValidationErrors->Append(secondError);
        }, { 1, 2, 0 }, true);

        LOG_OUTPUT(L"Handlers subscribed again receive the next change.");
        snapshot = changeAndVerify([&]()
        {
            subscribe(2);
            control->ValidationErrors->RemoveAt(0);
        }, { 1, 2, 1 }, false);
        verifyLast(snapshot, 2, removed, GetIdentity(secondError));
        VERIFY_ARE_NOT_EQUAL(0LL, errorsChangedTokens[2].Value, L"Re-adding a HasValidationErrorsChanged handler after every handler was removed returns a token");

        std::wstring password;
        bool unsubscribed = false;
        RunOnUIThread([&]()
        {
            try
            {
                control->HasValidationErrorsChanged -= errorsChangedTokens[2];
                control->ValidationError -= errorTokens[2];
                unsubscribed = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Removing the handlers threw 0x%08x", e->HResult);
            }
            password = passwordBox->Password->Data();
        });
        VERIFY_IS_TRUE(unsubscribed);
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), password);
    }

    void PasswordBoxEventSourceIntegrationTests::VerifyCopyAndCutKeysDoNotExposePassword()
    {
        TestCleanupWrapper cleanup;

        const std::wstring clipboardText = L"copied before";
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::PasswordBox^ passwordBox = nullptr;
        auto keyUps = std::make_shared<std::atomic<int>>(0);
        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 200;
            textBox->Text = ref new Platform::String(clipboardText.c_str());
            passwordBox = ref new xaml_controls::PasswordBox();
            passwordBox->Width = 200;
            passwordBox->Password = L"secret";
            for (xaml::UIElement^ element : { static_cast<xaml::UIElement^>(textBox), static_cast<xaml::UIElement^>(passwordBox) })
            {
                element->AddHandler(xaml::UIElement::KeyUpEvent, ref new xaml_input::KeyEventHandler(
                    [keyUps](Platform::Object^, xaml_input::KeyRoutedEventArgs^) { ++(*keyUps); }), true);
            }
            root->Children->Append(textBox);
            root->Children->Append(passwordBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Each sequence ends with the Ctrl key-up, so waiting for one more KeyUp than before waits for the whole chord.
        auto pressCtrlChord = [keyUps](const wchar_t* key)
        {
            const int before = keyUps->load();
            const std::wstring sequence = std::wstring(L"$d$_ctrlscan#$d$_") + key + L"#$u$_" + key + L"#$u$_ctrlscan";
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(sequence.c_str()));
            const auto deadline = ::GetTickCount64() + 5000;
            while (keyUps->load() < before + 2 && ::GetTickCount64() < deadline)
            {
                ::Sleep(20);
            }
            VERIFY_IS_GREATER_THAN_OR_EQUAL(keyUps->load(), before + 2);
            TestServices::WindowHelper->WaitForIdle();
        };

        LOG_OUTPUT(L"Copy the TextBox text to the clipboard.");
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        pressCtrlChord(L"a");
        pressCtrlChord(L"c");

        LOG_OUTPUT(L"Select the whole password, then press Ctrl+C and Ctrl+X.");
        FocusTestHelper::EnsureFocus(passwordBox, xaml::FocusState::Keyboard);
        pressCtrlChord(L"a");
        pressCtrlChord(L"c");
        pressCtrlChord(L"x");

        std::wstring password;
        RunOnUIThread([&]() { password = passwordBox->Password->Data(); });
        VERIFY_ARE_EQUAL(std::wstring(L"secret"), password, L"Ctrl+X does not remove the password.");

        LOG_OUTPUT(L"Paste into the cleared TextBox: the clipboard still holds the text copied before.");
        RunOnUIThread([&]() { textBox->Text = L""; });
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        pressCtrlChord(L"v");
        std::wstring pasted;
        RunOnUIThread([&]() { auto text = textBox->Text; pasted = text ? text->Data() : L""; });
        VERIFY_ARE_EQUAL(clipboardText, pasted);
    }

    void PasswordBoxEventSourceIntegrationTests::VerifyImplicitStyleSetsPasswordOfParsedPasswordBox()
    {
        TestCleanupWrapper cleanup;

        // The PasswordBoxes are not touched from code before they are shown, so the style is the first to set Password.
        xaml_controls::StackPanel^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<StackPanel.Resources><Style TargetType='PasswordBox'><Setter Property='Password' Value='styled'/></Style></StackPanel.Resources>"
                L"<PasswordBox x:Name='styledBox' Width='200'/>"
                L"<PasswordBox x:Name='localBox' Width='200' Password='local'/>"
                L"</StackPanel>"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        std::wstring styled;
        std::wstring local;
        RunOnUIThread([&]()
        {
            styled = safe_cast<xaml_controls::PasswordBox^>(root->FindName(L"styledBox"))->Password->Data();
            local = safe_cast<xaml_controls::PasswordBox^>(root->FindName(L"localBox"))->Password->Data();
        });
        VERIFY_ARE_EQUAL(std::wstring(L"styled"), styled);
        VERIFY_ARE_EQUAL(std::wstring(L"local"), local, L"A local Password wins over the implicit style.");
    }

} } } } } }
