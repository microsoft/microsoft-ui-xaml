// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBoxCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace TextBoxCoverageIntegrationTestTypes {

    // An object as XAML gets it from a C# app: it is no IPropertyValue, and ICustomPropertyProvider returns its ToString().
    ref class TbCovPerson sealed : public xaml_data::ICustomPropertyProvider
    {
    public:
        virtual property wxaml_interop::TypeName Type;
        virtual xaml_data::ICustomProperty^ GetCustomProperty(Platform::String^) { return nullptr; }
        virtual xaml_data::ICustomProperty^ GetIndexedProperty(Platform::String^, wxaml_interop::TypeName) { return nullptr; }
        virtual Platform::String^ GetStringRepresentation() { return L"Ada Lovelace"; }
    };

} // namespace TextBoxCoverageIntegrationTestTypes

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    using TextBoxCoverageIntegrationTestTypes::TbCovPerson;

    namespace
    {
        // Loads a TextBox (configured on the UI thread) at the top-left of the window and gives it keyboard focus.
        xaml_controls::TextBox^ LoadFocusedTextBox(const std::function<void(xaml_controls::TextBox^)>& configure)
        {
            xaml_controls::TextBox^ textBox = nullptr;
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::StackPanel();
                root->VerticalAlignment = xaml::VerticalAlignment::Top;
                root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                textBox = ref new xaml_controls::TextBox();
                configure(textBox);
                root->Children->Append(textBox);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            return textBox;
        }

        // Writes the opposite of the current value and back twice, checking each read-back.
        template <typename Get, typename Set>
        void VerifyBoolRoundTrip(const wchar_t* name, Get get, Set set)
        {
            const bool initial = get();
            LOG_OUTPUT(L"%s initially %d", name, initial);
            for (bool value : { !initial, initial, !initial, initial })
            {
                set(value);
                VERIFY_ARE_EQUAL(value, get(), name);
            }
        }

        xaml::Visibility GetHeaderPresenterVisibility(xaml_controls::TextBox^ textBox)
        {
            auto presenter = TreeHelper::GetVisualChildByName(textBox, L"HeaderContentPresenter");
            VERIFY_IS_NOT_NULL(presenter);
            return presenter ? presenter->Visibility : xaml::Visibility::Collapsed;
        }

        // The header presenter of a control, or nullptr if the control shows no header: the part is only created when it is needed.
        xaml::FrameworkElement^ GetVisibleHeader(xaml::FrameworkElement^ control)
        {
            auto presenter = TreeHelper::GetVisualChildByName(control, L"HeaderContentPresenter");
            return presenter && presenter->Visibility == xaml::Visibility::Visible ? presenter : nullptr;
        }

        Platform::String^ GetVisibleHeaderText(xaml::FrameworkElement^ control)
        {
            auto header = GetVisibleHeader(control);
            auto textBlock = header ? TreeHelper::GetVisualChildByType<xaml_controls::TextBlock>(header) : nullptr;
            return textBlock ? textBlock->Text : nullptr;
        }
    }

    bool TextBoxCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBoxCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBoxCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBoxCoverageIntegrationTests::VerifyPrivateInterfaceMembersRoundTrip()
    {
        TestCleanupWrapper cleanup;
        auto textBox = LoadFocusedTextBox([](xaml_controls::TextBox^ box) { box->Width = 200; box->Text = L"abc"; });

        RunOnUIThread([&]()
        {
            auto priv = dynamic_cast<xaml_controls::ITextBoxPriv2^>(textBox);
            auto validation = dynamic_cast<xaml_controls::IInputValidationControl^>(textBox);
            VERIFY_IS_NOT_NULL(priv);
            VERIFY_IS_NOT_NULL(validation);
            if (!priv || !validation)
            {
                return;
            }

            VerifyBoolRoundTrip(L"IsDesktopPopupMenuEnabled", [&]() { return priv->IsDesktopPopupMenuEnabled; }, [&](bool v) { priv->IsDesktopPopupMenuEnabled = v; });
            VerifyBoolRoundTrip(L"PreventEditFocusLoss", [&]() { return priv->PreventEditFocusLoss; }, [&](bool v) { priv->PreventEditFocusLoss = v; });
            // Not tested: writing ITelemetryCollectionPriv.IsTelemetryCollectionEnabled crashes the host.
            // CTextBoxBase::OnPropertyChanged calls m_pPrivateTextInputSettings->SetIsTelemetryCollectionEnabled without
            // EnsureTextInputSettings, and the settings object only exists with TSF3. Once fixed, round-trip it like the
            // members above.

            LOG_OUTPUT(L"ForceEditFocusLoss takes focus away from the focused TextBox and keeps its text.");
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(textBox, xaml_input::FocusManager::GetFocusedElement(textBox->XamlRoot)));
            priv->ForceEditFocusLoss();
            VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, textBox->FocusState);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(textBox, xaml_input::FocusManager::GetFocusedElement(textBox->XamlRoot)));
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"abc", textBox->Text));

            auto errorTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='error'/></DataTemplate>"));
            LOG_OUTPUT(L"Input validation members.");
            validation->ErrorTemplate = errorTemplate;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(errorTemplate, validation->ErrorTemplate));
            validation->ErrorTemplate = nullptr;
            VERIFY_IS_NULL(validation->ErrorTemplate);

            for (auto kind : { xaml_controls::InputValidationKind::Compact, xaml_controls::InputValidationKind::Inline, xaml_controls::InputValidationKind::Auto })
            {
                validation->InputValidationKind = kind;
                VERIFY_ARE_EQUAL(static_cast<int>(kind), static_cast<int>(validation->InputValidationKind));
            }

            // Errors are only read: appending one terminates the test host (see TextBoxIntegrationTests).
            VERIFY_IS_NOT_NULL(validation->ValidationErrors);
            VERIFY_ARE_EQUAL(0u, validation->ValidationErrors->Size);
            VERIFY_IS_FALSE(validation->HasValidationErrors);

            LOG_OUTPUT(L"Validation event handlers.");
            auto raised = std::make_shared<int>(0);
            for (int round = 0; round < 2; ++round)
            {
                auto changedToken = validation->HasValidationErrorsChanged += ref new wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^>(
                    [raised](xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^) { ++*raised; });
                auto errorToken = validation->ValidationError += ref new wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^>(
                    [raised](xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^) { ++*raised; });
                VERIFY_ARE_NOT_EQUAL(0ll, changedToken.Value);
                VERIFY_ARE_NOT_EQUAL(0ll, errorToken.Value);
                textBox->Text = round == 0 ? L"changed" : L"abc";
                validation->HasValidationErrorsChanged -= changedToken;
                validation->ValidationError -= errorToken;
            }
            VERIFY_ARE_EQUAL(0, *raised);
            VERIFY_IS_FALSE(validation->HasValidationErrors);
        });
    }

    void TextBoxCoverageIntegrationTests::VerifyLinguisticAlternativesCompleteEmptyWithoutIme()
    {
        TestCleanupWrapper cleanup;
        auto textBox = LoadFocusedTextBox([](xaml_controls::TextBox^ box) { box->Width = 200; box->Text = L"hello"; });

        RunOnUIThread([&]()
        {
            auto operation = textBox->GetLinguisticAlternativesAsync();
            VERIFY_IS_NOT_NULL(operation);
            if (!operation)
            {
                return;
            }
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), static_cast<int>(operation->Status));
            // GetResults is called exactly once: the operation hands out its result without an extra reference.
            auto results = operation->GetResults();
            VERIFY_IS_NOT_NULL(results);
            VERIFY_ARE_EQUAL(0u, results ? results->Size : 1u);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"hello", textBox->Text));
        });
    }

    void TextBoxCoverageIntegrationTests::VerifyHeaderPresenterVisibilityForTemplateAndEmptyStringHeader()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 200;
            textBox->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='templated'/></DataTemplate>"));
            root->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(textBox->Header);
            LOG_OUTPUT(L"A HeaderTemplate alone shows the header.");
            VERIFY_ARE_EQUAL(xaml::Visibility::Visible, GetHeaderPresenterVisibility(textBox));

            textBox->HeaderTemplate = nullptr;
            textBox->Header = L"Name";
            VERIFY_ARE_EQUAL(xaml::Visibility::Visible, GetHeaderPresenterVisibility(textBox));

            LOG_OUTPUT(L"A boxed empty string hides the header.");
            textBox->Header = wf::PropertyValue::CreateString(L"");
            VERIFY_IS_NOT_NULL(textBox->Header);
            VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, GetHeaderPresenterVisibility(textBox));

            textBox->Header = L"Other";
            VERIFY_ARE_EQUAL(xaml::Visibility::Visible, GetHeaderPresenterVisibility(textBox));
        });
    }

    void TextBoxCoverageIntegrationTests::VerifyObjectHeaderShowsItsText()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::TextBox^ textBoxWithInitialHeader = nullptr;
        xaml_controls::AutoSuggestBox^ autoSuggestBox = nullptr;
        xaml_controls::ComboBox^ editableComboBox = nullptr;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            root->Children->Append(textBox);
            autoSuggestBox = ref new xaml_controls::AutoSuggestBox();
            root->Children->Append(autoSuggestBox);
            editableComboBox = ref new xaml_controls::ComboBox();
            editableComboBox->IsEditable = true;
            root->Children->Append(editableComboBox);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Every case has a block of its own: a failed check ends only its block, so the other cases are still checked.
        LOG_OUTPUT(L"An object as Header of a loaded control. AutoSuggestBox and an editable ComboBox hand it on to the TextBox in their template.");
        RunOnUIThread([&]() { VERIFY_NO_THROW(textBox->Header = ref new TbCovPerson()); });
        RunOnUIThread([&]() { VERIFY_NO_THROW(autoSuggestBox->Header = ref new TbCovPerson()); });
        RunOnUIThread([&]() { VERIFY_NO_THROW(editableComboBox->Header = ref new TbCovPerson()); });

        LOG_OUTPUT(L"An object that is the Header before the template is applied.");
        RunOnUIThread([&]()
        {
            textBoxWithInitialHeader = ref new xaml_controls::TextBox();
            textBoxWithInitialHeader->Header = ref new TbCovPerson();
            root->Children->Append(textBoxWithInitialHeader);
            // The next layout would apply the template too, but an error in the layout ends the process.
            VERIFY_NO_THROW(textBoxWithInitialHeader->ApplyTemplate());
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto text = ref new Platform::String(L"Ada Lovelace");
            VERIFY_ARE_EQUAL(text, GetVisibleHeaderText(textBox));
            VERIFY_ARE_EQUAL(text, GetVisibleHeaderText(autoSuggestBox));
            VERIFY_ARE_EQUAL(text, GetVisibleHeaderText(editableComboBox));
            VERIFY_ARE_EQUAL(text, GetVisibleHeaderText(textBoxWithInitialHeader));
        });
    }

    void TextBoxCoverageIntegrationTests::VerifyEmptyStringHeaderStaysHiddenAndNumberHeaderShows()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ emptyStringHeader = nullptr;
        xaml_controls::TextBox^ numberHeader = nullptr;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            emptyStringHeader = ref new xaml_controls::TextBox();
            emptyStringHeader->Header = wf::PropertyValue::CreateString(L"");
            root->Children->Append(emptyStringHeader);
            numberHeader = ref new xaml_controls::TextBox();
            numberHeader->Header = 42;
            root->Children->Append(numberHeader);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(emptyStringHeader->Header);
            VERIFY_IS_NULL(GetVisibleHeader(emptyStringHeader));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"42"), GetVisibleHeaderText(numberHeader));
        });
    }

    void TextBoxCoverageIntegrationTests::VerifyDeleteButtonMouseClickClearsTextWithoutForwardingPointer()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Flyout^ contextFlyout = nullptr;
        auto textBox = LoadFocusedTextBox([&](xaml_controls::TextBox^ box)
        {
            box->Width = 300;
            box->Text = L"clear me";
            contextFlyout = ref new xaml_controls::Flyout();
            contextFlyout->Content = ref new xaml_controls::TextBlock();
            box->ContextFlyout = contextFlyout;
        });

        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto textChanged = std::make_shared<Event>();
        auto textChangedCount = std::make_shared<int>(0);
        auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);
        auto textChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, TextChanged);
        xaml_controls::Button^ deleteButton = nullptr;
        RunOnUIThread([&]()
        {
            openedRegistration.Attach(contextFlyout, [opened]() { opened->Set(); });
            closedRegistration.Attach(contextFlyout, [closed]() { closed->Set(); });
            textChangedRegistration.Attach(textBox, [textChanged, textChangedCount]() { ++*textChangedCount; textChanged->Set(); });
            deleteButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(textBox, L"DeleteButton"));
            VERIFY_IS_NOT_NULL(deleteButton);
            VERIFY_ARE_EQUAL(xaml::Visibility::Visible, deleteButton ? deleteButton->Visibility : xaml::Visibility::Collapsed);
        });
        if (!deleteButton)
        {
            return;
        }
        auto hideOnExit = wil::scope_exit([contextFlyout]()
        {
            try { RunOnUIThread([contextFlyout]() { contextFlyout->Hide(); }); } catch (...) {}
        });

        LOG_OUTPUT(L"A right-click on the delete button is not a TextBox context request.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, deleteButton);
        TestServices::WindowHelper->WaitForIdle();
        opened->WaitForNoThrow(std::chrono::milliseconds(1000));
        LOG_OUTPUT(L"Flyout opened after delete-button right-click: %d", opened->HasFired());
        VERIFY_IS_FALSE(opened->HasFired());
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"clear me", textBox->Text)); });

        LOG_OUTPUT(L"Control: a right-click on the text opens the ContextFlyout.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, textBox, -100, 0);
        opened->WaitForNoThrow(std::chrono::milliseconds(5000));
        VERIFY_IS_TRUE(opened->HasFired());
        RunOnUIThread([&]() { contextFlyout->Hide(); });
        closed->WaitForNoThrow(std::chrono::milliseconds(5000));
        TestServices::WindowHelper->WaitForIdle();
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"A left click on the delete button clears the text once and keeps focus.");
        textChanged->Reset();
        *textChangedCount = 0;
        TestServices::InputHelper->LeftMouseClick(deleteButton);
        textChanged->WaitForNoThrow(std::chrono::milliseconds(5000));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0u, textBox->Text->Length());
            VERIFY_ARE_EQUAL(1, *textChangedCount);
            VERIFY_ARE_EQUAL(0, textBox->SelectionStart);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(textBox, xaml_input::FocusManager::GetFocusedElement(textBox->XamlRoot)));
        });
    }

    void TextBoxCoverageIntegrationTests::VerifyEditHostPairsTextPressesReleasedOverDeleteButton()
    {
        TestCleanupWrapper cleanup;
        // Without a ContextFlyout the edit host raises ContextMenuOpening for each right-button release it receives inside
        // its view, so the template puts the delete button over the start of the text.
        auto textBox = LoadFocusedTextBox([](xaml_controls::TextBox^ box)
        {
            box->Width = 300;
            box->Text = L"clear me now";
            box->ContextFlyout = nullptr;
            box->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='TextBox'>"
                L"  <Grid Background='White'>"
                L"    <ScrollViewer x:Name='ContentElement' Foreground='Black' ZoomMode='Disabled'/>"
                L"    <Button x:Name='DeleteButton' Width='30' MinWidth='0' Padding='0' HorizontalAlignment='Left' VerticalAlignment='Stretch'/>"
                L"  </Grid>"
                L"</ControlTemplate>"));
        });

        auto raised = std::make_shared<Event>();
        auto count = std::make_shared<int>(0);
        auto openingRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ContextMenuOpening);
        xaml_controls::Button^ deleteButton = nullptr;
        RunOnUIThread([&]()
        {
            openingRegistration.Attach(textBox, ref new xaml_controls::ContextMenuOpeningEventHandler(
                [raised, count](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args)
            {
                args->Handled = true; // keeps the menu closed
                ++*count;
                raised->Set();
            }));
            deleteButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(textBox, L"DeleteButton"));
            VERIFY_IS_NOT_NULL(deleteButton);
        });
        if (!deleteButton)
        {
            return;
        }

        auto verifyMenuCount = [&](int expected)
        {
            raised->WaitForNoThrow(std::chrono::milliseconds(expected > *count ? 5000 : 1000));
            TestServices::WindowHelper->WaitForIdle();
            raised->Reset();
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"ContextMenuOpening raised %d time(s), text '%s'.", *count, textBox->Text->Data());
                VERIFY_ARE_EQUAL(expected, *count);
                VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"clear me now", textBox->Text));
            });
        };
        LOG_OUTPUT(L"A right-click on the delete button reaches the edit host neither as a press nor as a release.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, deleteButton);
        verifyMenuCount(0);

        LOG_OUTPUT(L"Control: a right-click on the text raises ContextMenuOpening once.");
        TestServices::InputHelper->ClickMouseButton(MouseButton::Right, textBox, -80, 0);
        verifyMenuCount(1);

        // Pressed on the text just right of the delete button and released 3 px to the left over it: still a right tap, so
        // the button leaves the release unhandled and the TextBox must pair it with the press it forwarded.
        LOG_OUTPUT(L"A right-click pressed on the text and released over the delete button still reaches the edit host.");
        {
            auto release = wil::scope_exit([deleteButton]()
            {
                try { TestServices::InputHelper->MouseButtonUp(deleteButton, 14, 0, MouseButton::Right); } catch (...) {}
            });
            TestServices::InputHelper->MouseButtonDown(deleteButton, 17, 0, MouseButton::Right);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->MoveMouse(deleteButton, 14, 0);
            TestServices::WindowHelper->WaitForIdle();
            release.release();
            TestServices::InputHelper->MouseButtonUp(deleteButton, 14, 0, MouseButton::Right);
        }
        verifyMenuCount(2);
    }

    void TextBoxCoverageIntegrationTests::VerifyMouseDragRaisesManipulationEvents()
    {
        TestCleanupWrapper cleanup;
        auto textBox = LoadFocusedTextBox([](xaml_controls::TextBox^ box)
        {
            box->Width = 300;
            box->Height = 100;
            box->Text = L"drag here";
            box->ManipulationMode = xaml_input::ManipulationModes::All;
        });

        auto started = std::make_shared<Event>();
        auto completed = std::make_shared<Event>();
        auto counts = std::make_shared<std::array<int, 3>>(); // started, completed, pointer canceled
        auto startedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ManipulationStarted);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ManipulationCompleted);
        xaml_input::PointerEventHandler^ canceledHandler = ref new xaml_input::PointerEventHandler(
            [counts](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { ++(*counts)[2]; });
        RunOnUIThread([&]()
        {
            startedRegistration.Attach(textBox, [started, counts]() { ++(*counts)[0]; started->Set(); });
            completedRegistration.Attach(textBox, [completed, counts]() { ++(*counts)[1]; completed->Set(); });
            textBox->AddHandler(xaml::UIElement::PointerCanceledEvent, canceledHandler, true);
        });

        auto releaseButton = wil::scope_exit([textBox]()
        {
            try { TestServices::InputHelper->MouseButtonUp(textBox, 100, 30, MouseButton::Left); } catch (...) {}
        });
        TestServices::InputHelper->MouseButtonDown(textBox, -100, 0, MouseButton::Left);
        TestServices::WindowHelper->SynchronouslyTickUIThread(2);
        TestServices::InputHelper->MoveMouse(textBox, 100, 30);
        started->WaitForNoThrow(std::chrono::milliseconds(5000));
        TestServices::WindowHelper->WaitForIdle();
        int startedBeforeRelease = (*counts)[0];
        int completedBeforeRelease = (*counts)[1];

        releaseButton.release();
        TestServices::InputHelper->MouseButtonUp(textBox, 100, 30, MouseButton::Left);
        completed->WaitForNoThrow(std::chrono::milliseconds(5000));
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { textBox->RemoveHandler(xaml::UIElement::PointerCanceledEvent, canceledHandler); });
        LOG_OUTPUT(L"started=%d/%d completed=%d/%d canceled=%d", startedBeforeRelease, (*counts)[0], completedBeforeRelease, (*counts)[1], (*counts)[2]);
        // PointerCanceled is only logged: a mouse drag normally ends without a cancel, but under a heavily slowed host
        // (instrumented coverage build) one cancel was observed while the manipulation events below were still correct.
        if ((*counts)[2] != 0)
        {
            LOG_OUTPUT(L"Note: PointerCanceled was raised %d time(s) during the drag.", (*counts)[2]);
        }
        VERIFY_ARE_EQUAL(1, startedBeforeRelease);
        VERIFY_ARE_EQUAL(0, completedBeforeRelease);
        VERIFY_ARE_EQUAL(1, (*counts)[0]);
        VERIFY_ARE_EQUAL(1, (*counts)[1]);
    }

}}}}}}
