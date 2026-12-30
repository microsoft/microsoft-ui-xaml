// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBoxIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FlyoutHelper.h>
#include <TextControlHelper.h>
#include <collection.h>

using namespace Platform;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace TextBoxIntegrationTestTypes {

    // Returns the COM identity of an object without keeping a reference to it.
    inline uintptr_t GetIdentity(Platform::Object^ object)
    {
        if (object == nullptr)
        {
            return 0;
        }

        Microsoft::WRL::ComPtr<IUnknown> identity;
        if (FAILED(reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
        {
            return 0;
        }
        return reinterpret_cast<uintptr_t>(identity.Get());
    }

    // An InputValidationCommand subclass that records calls to its overrides. CanValidateCore either
    // returns a fixed answer or defers to the base implementation; ValidateCore always calls the base.
    // Only identities are recorded so the command never holds the control it is attached to.
    ref class RecordingValidationCommand sealed : public xaml_controls::InputValidationCommand
    {
    internal:
        RecordingValidationCommand(bool canValidateResult, bool useBaseCanValidateCore)
            : m_canValidateResult(canValidateResult)
            , m_useBaseCanValidateCore(useBaseCanValidateCore)
            , m_canValidateCoreCallCount(0)
            , m_validateCoreCallCount(0)
            , m_lastCanValidateCoreControl(0)
            , m_lastValidateCoreControl(0)
        {}

        int CanValidateCoreCallCount() const { return m_canValidateCoreCallCount; }
        int ValidateCoreCallCount() const { return m_validateCoreCallCount; }
        uintptr_t LastCanValidateCoreControl() const { return m_lastCanValidateCoreControl; }
        uintptr_t LastValidateCoreControl() const { return m_lastValidateCoreControl; }

    public:
        virtual bool CanValidateCore(xaml_controls::IInputValidationControl^ validationControl) override
        {
            ++m_canValidateCoreCallCount;
            m_lastCanValidateCoreControl = GetIdentity(validationControl);
            if (m_useBaseCanValidateCore)
            {
                return xaml_controls::InputValidationCommand::CanValidateCore(validationControl);
            }
            return m_canValidateResult;
        }

        virtual void ValidateCore(xaml_controls::IInputValidationControl^ validationControl) override
        {
            ++m_validateCoreCallCount;
            m_lastValidateCoreControl = GetIdentity(validationControl);
            xaml_controls::InputValidationCommand::ValidateCore(validationControl);
        }

    private:
        bool m_canValidateResult;
        bool m_useBaseCanValidateCore;
        int m_canValidateCoreCallCount;
        int m_validateCoreCallCount;
        uintptr_t m_lastCanValidateCoreControl;
        uintptr_t m_lastValidateCoreControl;
    };

    // A minimal validation control whose error state and InputValidationMode the test controls directly.
    // It lets the tests exercise InputValidationCommand with a control that has errors without going through
    // TextBox.ValidationErrors: appending an InputValidationError to that collection terminates the test host
    // on amd64chk (suspected path: ValidationErrorsCollection::OnAddToCollection -> CControl::RaiseValidationErrorEvent).
    // No bug is filed yet; it is reported as product concern PC-1 in microsoft/microsoft-ui-xaml#12796. Replace this
    // double with a real TextBox once that crash is fixed.
    ref class FakeInputValidationControl sealed : public xaml_controls::IInputValidationControl
    {
    internal:
        FakeInputValidationControl(bool hasValidationErrors, xaml_controls::InputValidationMode mode)
            : m_hasValidationErrors(hasValidationErrors)
            , m_inputValidationMode(mode)
            , m_inputValidationKind(xaml_controls::InputValidationKind::Auto)
            , m_validationErrors(ref new Platform::Collections::Vector<xaml_controls::InputValidationError^>())
        {}

    public:
        property wfc::IObservableVector<xaml_controls::InputValidationError^>^ ValidationErrors
        {
            virtual wfc::IObservableVector<xaml_controls::InputValidationError^>^ get() { return m_validationErrors; }
        }

        property bool HasValidationErrors
        {
            virtual bool get() { return m_hasValidationErrors; }
        }

        property xaml_controls::InputValidationContext^ ValidationContext
        {
            virtual xaml_controls::InputValidationContext^ get() { return m_validationContext; }
            virtual void set(xaml_controls::InputValidationContext^ value) { m_validationContext = value; }
        }

        property xaml::DataTemplate^ ErrorTemplate
        {
            virtual xaml::DataTemplate^ get() { return m_errorTemplate; }
            virtual void set(xaml::DataTemplate^ value) { m_errorTemplate = value; }
        }

        property xaml_controls::InputValidationMode InputValidationMode
        {
            virtual xaml_controls::InputValidationMode get() { return m_inputValidationMode; }
            virtual void set(xaml_controls::InputValidationMode value) { m_inputValidationMode = value; }
        }

        property xaml_controls::InputValidationKind InputValidationKind
        {
            virtual xaml_controls::InputValidationKind get() { return m_inputValidationKind; }
            virtual void set(xaml_controls::InputValidationKind value) { m_inputValidationKind = value; }
        }

        virtual event wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^>^ HasValidationErrorsChanged;
        virtual event wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^>^ ValidationError;

    private:
        bool m_hasValidationErrors;
        xaml_controls::InputValidationMode m_inputValidationMode;
        xaml_controls::InputValidationKind m_inputValidationKind;
        wfc::IObservableVector<xaml_controls::InputValidationError^>^ m_validationErrors;
        xaml_controls::InputValidationContext^ m_validationContext;
        xaml::DataTemplate^ m_errorTemplate;
    };

} // namespace TextBoxIntegrationTestTypes

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    bool TextBoxIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBoxIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBoxIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBoxIntegrationTests::ClearButton()
    {
        ClearButtonHelper(true /*clearButtonExpected*/);
    }

    void TextBoxIntegrationTests::ClearButtonOnXBox()
    {
        ClearButtonHelper(false /*clearButtonExpected*/);
    }

    void TextBoxIntegrationTests::ClearButtonHelper(bool clearButtonExpected) const
    {
        TestCleanupWrapper cleanup([]()
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
        });

        xaml_controls::Button^ clearSipButton = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::StackPanel^ rootStackPanel = nullptr;
        xaml_controls::Button^ clearAllButton;
        Platform::String^ strToType = ref new Platform::String(L"This is a TextBox with a Clear All Button!");

        auto loadedEvent = std::make_shared<Event>();
        auto focusTextBoxEvent = std::make_shared<Event>();
        auto focusButtonEvent = std::make_shared<Event>();
        auto textChangedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);
        auto focusTextBoxRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, GotFocus);
        auto focusButtonRegistration = CreateSafeEventRegistration(xaml_controls::Button, GotFocus);
        auto textChangedTextBoxRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, TextChanged);

        LOG_OUTPUT(L"Create the text box and stack panel.");
        RunOnUIThread([&]()
        {
            rootStackPanel = ref new xaml_controls::StackPanel();

            loadedRegistration.Attach(rootStackPanel, ref new xaml::RoutedEventHandler([loadedEvent](Platform::Object^, xaml::RoutedEventArgs^)
            {
                LOG_OUTPUT(L"Loaded event fired on StackPanel!");
                loadedEvent->Set();
            }));

            textBox = ref new xaml_controls::TextBox();
            VERIFY_IS_NOT_NULL(textBox);
            textBox->Width = 300;
            textBox->Height = 100;
            textBox->Text = strToType;

            focusTextBoxRegistration.Attach(
                textBox,
                ref new xaml::RoutedEventHandler(
                [focusTextBoxEvent](Platform::Object^ sender, xaml::IRoutedEventArgs^)
            {
                LOG_OUTPUT(L"GotFocus event fired on TextBox!");
                focusTextBoxEvent->Set();
            }));

            textChangedTextBoxRegistration.Attach(
                textBox,
                ref new xaml_controls::TextChangedEventHandler(
                [textChangedEvent](Platform::Object^ sender, xaml_controls::ITextChangedEventArgs ^)
            {
                LOG_OUTPUT(L"TextChanged event fired on TextBox!");
                textChangedEvent->Set();
            }));

            clearSipButton = ref new xaml_controls::Button();
            VERIFY_IS_NOT_NULL(clearSipButton);
            clearSipButton->Content = L"Clear Sip";

            focusButtonRegistration.Attach(
                clearSipButton,
                ref new xaml::RoutedEventHandler(
                [focusButtonEvent](Platform::Object^ sender, xaml::IRoutedEventArgs^)
            {
                LOG_OUTPUT(L"GotFocus event fired on Button!");
                focusButtonEvent->Set();
            }));

            rootStackPanel->Children->Append(textBox);
            rootStackPanel->Children->Append(clearSipButton);

            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });
        TestServices::WindowHelper->WaitForIdle();
        loadedEvent->WaitForDefault();

        LOG_OUTPUT(L"Set keyboard focus on the text box.");
        RunOnUIThread([&]()
        {
            textBox->Focus(xaml::FocusState::Keyboard);
        });
        focusTextBoxEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Check clear button visibility.");
        RunOnUIThread([&]()
        {
            clearAllButton = safe_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(textBox, L"DeleteButton"));
            VERIFY_IS_NOT_NULL(clearAllButton);
            auto visibility = clearAllButton->Visibility;
            if (clearButtonExpected)
            {
                VERIFY_IS_TRUE(visibility == xaml::Visibility::Visible);
            }
            else
            {
                VERIFY_IS_TRUE(visibility != xaml::Visibility::Visible);
            }
        });

        if (clearButtonExpected)
        {
            LOG_OUTPUT(L"Click the clear all button.");
            textChangedEvent->Reset();
            TestServices::InputHelper->Tap(clearAllButton);
            textChangedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Make sure the text box is empty.");
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(textBox->Text->IsEmpty());
            });
        }

        RunOnUIThread([&]()
        {
            // Disable the text box to prevent it from receiving focus (helps with stability)
            textBox->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Close down the SIP.");
        TestServices::InputHelper->Tap(clearSipButton);
        TestServices::WindowHelper->WaitForIdle();
        focusButtonEvent->WaitForDefault();
    }

    // Changes the view of the TextBox's inner ScrollViewer using ScrollViewer.ChangeView,
    // then scrolls back with the mouse wheel, and finally programmatically changes the view
    // again with ScrollViewer.ChangeView. Verifies the ScrollViewer.ViewChanging and
    // ScrollViewer.ViewChanged events are raised and the VerticalOffset property are updated.
    void TextBoxIntegrationTests::ChangeViewInInnerScrollViewer()
    {
        TestCleanupWrapper cleanup;

        ::Windows::Foundation::Size size(120, 120);
        TestServices::WindowHelper->SetWindowSizeOverride(size);

        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::StackPanel^ rootStackPanel = nullptr;

        int viewChangingCount = 0;
        int viewChangedCount = 0;
        double verticalOffset = 0.0;

        auto loadedEvent = std::make_shared<Event>();
        auto viewChangedEvent = std::make_shared<Event>();

        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::StackPanel, Loaded);
        auto viewChangingRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanging);
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Setting up the TextBox and StackPanel.");

            rootStackPanel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();

            loadedRegistration.Attach(rootStackPanel, ref new xaml::RoutedEventHandler([loadedEvent](Platform::Object^, xaml::RoutedEventArgs^)
            {
                LOG_OUTPUT(L"StackPanel.Loaded event raised.");
                loadedEvent->Set();
            }));

            textBox->Text = ref new Platform::String(L"This is a narrow TextBox control with an extra long content that allows vertical scrolling with the ScrollViewer.ChangeView method.");
            textBox->TextWrapping = Microsoft::UI::Xaml::TextWrapping::Wrap;
            textBox->MaxWidth = 120;
            textBox->MaxHeight = 120;
            textBox->FontSize = 15;
            textBox->Padding = xaml::Thickness({ 10, 3, 6, 5 }); // Restore old TextControlThemePadding padding value when TextBox defaulted to 15 font size instead of 14

            rootStackPanel->Children->Append(textBox);

            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });

        LOG_OUTPUT(L"Waiting for StackPanel.Loaded event.");
        TestServices::WindowHelper->WaitForIdle();
        loadedEvent->WaitForDefault();
        LOG_OUTPUT(L"UI set up.");

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Finding inner ScrollViewer.");
            auto grid = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(textBox, 0));
            VERIFY_IS_NOT_NULL(grid);

            int childCount = xaml_media::VisualTreeHelper::GetChildrenCount(grid);
            VERIFY_IS_GREATER_THAN(childCount, 0);

            for (int childIndex = 0; childIndex < childCount; childIndex++)
            {
                auto child = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(grid, childIndex));
                scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(child);

                if (scrollViewer) break;
            }
            VERIFY_IS_NOT_NULL(scrollViewer);
            LOG_OUTPUT(L"Inner ScrollViewer found.");

            viewChangingRegistration.Attach(
                scrollViewer,
                ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangingEventArgs^>(
                    [&viewChangingCount](Platform::Object^, xaml_controls::ScrollViewerViewChangingEventArgs^ args)
            {
                LOG_OUTPUT(L"ViewChanging raised. NextView=(%.3f, %.3f, %.3f), FinalView=(%.3f, %.3f, %.3f), IsInertial=%d.",
                    args->NextView->HorizontalOffset, args->NextView->VerticalOffset, args->NextView->ZoomFactor,
                    args->FinalView->HorizontalOffset, args->FinalView->VerticalOffset, args->FinalView->ZoomFactor,
                    args->IsInertial);
                viewChangingCount++;
            }));

            viewChangedRegistration.Attach(
                scrollViewer,
                ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                    [viewChangedEvent, &viewChangedCount](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
            {
                LOG_OUTPUT(L"ViewChanged raised. IsIntermediate=%d", args->IsIntermediate);
                viewChangedCount++;
                if (!args->IsIntermediate)
                {
                    viewChangedEvent->Set();
                }
            }));

            VERIFY_IS_GREATER_THAN(scrollViewer->ScrollableHeight, 0);

            LOG_OUTPUT(L"Invoking ScrollViewer.ChangeView(null, 150, null, false)");
            bool result = scrollViewer->ChangeView(nullptr, 150.0, nullptr, false /*disableAnimation*/);
            VERIFY_IS_TRUE(result);
        });

        LOG_OUTPUT(L"Waiting for view change completion.");
        TestServices::WindowHelper->WaitForIdle();
        viewChangedEvent->WaitForDefault();
        LOG_OUTPUT(L"View change completed.");

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Post-ChangeView view: %.3f, %.3f, %.3f.", scrollViewer->HorizontalOffset, scrollViewer->VerticalOffset, scrollViewer->ZoomFactor);
            VERIFY_ARE_EQUAL(scrollViewer->HorizontalOffset, 0.0);
            VERIFY_ARE_EQUAL(scrollViewer->ZoomFactor, 1.0f);
            VERIFY_IS_GREATER_THAN(scrollViewer->VerticalOffset, 100.0);
            verticalOffset = scrollViewer->VerticalOffset;

            VERIFY_IS_GREATER_THAN(viewChangingCount, 0);
            VERIFY_IS_GREATER_THAN(viewChangedCount, 0);
            viewChangingCount = 0;
            viewChangedCount = 0;
        });

        // Note that this code assumes that one of the two mouse wheel clicks may not be processed because of on the Phone.
        for (int wheelClicks = 0; wheelClicks < 2; wheelClicks++)
        {
            LOG_OUTPUT(L"Launching vertical scroll operation with the mouse wheel.");
            viewChangedEvent->Reset();
            TestServices::InputHelper->ScrollMouseWheel(scrollViewer, 1 /* numberOfWheelClicks */);

            TestServices::WindowHelper->WaitForIdle();
        }

        LOG_OUTPUT(L"Waiting for ScrollViewer's vertical scroll to complete.");
        viewChangedEvent->WaitForDefault();
        LOG_OUTPUT(L"Scroll completed.");

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Post-scroll view: %.3f, %.3f, %.3f.", scrollViewer->HorizontalOffset, scrollViewer->VerticalOffset, scrollViewer->ZoomFactor);
            VERIFY_IS_LESS_THAN(scrollViewer->VerticalOffset, verticalOffset);
            verticalOffset = scrollViewer->VerticalOffset;

            VERIFY_IS_GREATER_THAN(viewChangingCount, 0);
            VERIFY_IS_GREATER_THAN(viewChangedCount, 0);
            viewChangingCount = 0;
            viewChangedCount = 0;

            VERIFY_IS_LESS_THAN(verticalOffset, 100.0);

            viewChangedEvent->Reset();

            LOG_OUTPUT(L"Invoking ScrollViewer.ChangeView(null, 150, null, false)");
            bool result = scrollViewer->ChangeView(nullptr, 150.0, nullptr, false /*disableAnimation*/);
            VERIFY_IS_TRUE(result);
        });

        LOG_OUTPUT(L"Waiting for view change completion.");
        TestServices::WindowHelper->WaitForIdle();
        viewChangedEvent->WaitForDefault();
        LOG_OUTPUT(L"View change completed.");

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Post-ChangeView view: %.3f, %.3f, %.3f.", scrollViewer->HorizontalOffset, scrollViewer->VerticalOffset, scrollViewer->ZoomFactor);
            VERIFY_ARE_EQUAL(scrollViewer->HorizontalOffset, 0.0);
            VERIFY_ARE_EQUAL(scrollViewer->ZoomFactor, 1.0f);
            VERIFY_IS_GREATER_THAN(scrollViewer->VerticalOffset, verticalOffset);

            VERIFY_IS_GREATER_THAN(viewChangingCount, 0);
            VERIFY_IS_GREATER_THAN(viewChangedCount, 0);
        });
    }

    void TextBoxIntegrationTests::VerifyContextMenuAppearsAtCaretWithShiftF10()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;

        auto loadedEvent = std::make_shared<Event>();
        auto selectionChangedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, Loaded);
        auto selectionChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, SelectionChanged);

        RunOnUIThread([&]()
        {
            auto rootStackPanel = ref new xaml_controls::StackPanel();

            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 300;
            textBox->Height = 100;
            textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            textBox->Margin = xaml::ThicknessHelper::FromUniformLength(50);
            textBox->Text = ref new Platform::String(L"aaaaaaaaaaa");

            loadedRegistration.Attach(textBox, [loadedEvent]() { loadedEvent->Set(); });
            selectionChangedRegistration.Attach(textBox, [selectionChangedEvent]() { selectionChangedEvent->Set(); });

            rootStackPanel->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto flyoutOpenedEvent = std::make_shared<Event>();
        auto flyoutClosedEvent = std::make_shared<Event>();
        auto flyoutOpenedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto flyoutClosedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);

        RunOnUIThread([&]()
        {
            flyoutOpenedRegistration.Attach(textBox->ContextFlyout, [flyoutOpenedEvent]() { flyoutOpenedEvent->Set(); });
            flyoutClosedRegistration.Attach(textBox->ContextFlyout, [flyoutClosedEvent]() { flyoutClosedEvent->Set(); });
        });

        LOG_OUTPUT(L"Tap on the text box to set its cursor.");
        TestServices::InputHelper->Tap(textBox);

        selectionChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(textBox->Text->Length(), static_cast<unsigned int>(textBox->SelectionStart));
        });

        LOG_OUTPUT(L"Open the context menu using Shift+F10.");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_shift#$d$_f10#$u$_f10#$u$_shift");

        flyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The context menu should've been opened at the bottom-right edge of the caret.");
        RunOnUIThread([&]()
        {
            wfc::IVectorView<xaml_primitives::Popup^>^ popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(textBox->XamlRoot);
            VERIFY_IS_GREATER_THAN(popups->Size, 0u);

            auto flyoutPresenter = safe_cast<xaml::FrameworkElement^>(popups->GetAt(popups->Size - 1)->Child);
            auto flyoutBounds = ControlHelper::GetBounds(flyoutPresenter);

            LOG_OUTPUT(L"FlyoutPresenter bounds: %f, %f, %f, %f", flyoutBounds.X, flyoutBounds.Y, flyoutBounds.Width, flyoutBounds.Height);
            VERIFY_ARE_EQUAL(139, flyoutBounds.X);
            VERIFY_ARE_EQUAL(75, flyoutBounds.Y);
        });

        LOG_OUTPUT(L"Close the menu using the Esc key.");
        TestServices::KeyboardHelper->Escape();

        flyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void TextBoxIntegrationTests::VerifyContextMenuRaisesCutCopyPasteEvents()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::CommandBar^ commandBar = nullptr;

        auto loadedEvent = std::make_shared<Event>();
        auto cuttingToClipboardEvent = std::make_shared<Event>();
        auto copyingToClipboardEvent = std::make_shared<Event>();
        auto pasteEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, Loaded);
        auto cuttingToClipboardRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, CuttingToClipboard);
        auto copyingToClipboardRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, CopyingToClipboard);
        auto pasteRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, Paste);

        RunOnUIThread([&]()
        {
            auto rootStackPanel = ref new xaml_controls::StackPanel();

            textBox = ref new xaml_controls::TextBox();
            textBox->Text = ref new Platform::String(L"aaaaaaaaaaa");

            loadedRegistration.Attach(textBox, [loadedEvent]() { loadedEvent->Set(); });
            cuttingToClipboardRegistration.Attach(textBox, [cuttingToClipboardEvent]() { cuttingToClipboardEvent->Set(); });
            copyingToClipboardRegistration.Attach(textBox, [copyingToClipboardEvent]() { copyingToClipboardEvent->Set(); });
            pasteRegistration.Attach(textBox, [pasteEvent]() { pasteEvent->Set(); });

            rootStackPanel->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto flyoutOpenedEvent = std::make_shared<Event>();
        auto flyoutClosedEvent = std::make_shared<Event>();
        auto flyoutOpenedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto flyoutClosedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);

        RunOnUIThread([&]()
        {
            flyoutOpenedRegistration.Attach(textBox->ContextFlyout, [flyoutOpenedEvent]() { flyoutOpenedEvent->Set(); });
            flyoutClosedRegistration.Attach(textBox->ContextFlyout, [flyoutClosedEvent]() { flyoutClosedEvent->Set(); });

            LOG_OUTPUT(L"Select all text in the TextBox.");
            textBox->SelectAll();
        });

        auto rightClickFunc = [textBox]()
        {
            TestServices::InputHelper->ClickMouseButton(MouseButton::Right, textBox);
        };

        LOG_OUTPUT(L"Open the context menu with a right-click.");
        rightClickFunc();

        flyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::AppBarButton^ cutButton = nullptr;

        RunOnUIThread([&]()
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(textBox->XamlRoot);
            VERIFY_IS_GREATER_THAN(popups->Size, 0u);

            auto flyoutPresenter = safe_cast<xaml::FrameworkElement^>(popups->GetAt(popups->Size - 1)->Child);
            commandBar = TreeHelper::GetVisualChildByType<xaml_controls::CommandBar>(flyoutPresenter);
            cutButton = safe_cast<xaml_controls::AppBarButton^>(commandBar->SecondaryCommands->GetAt(0));
        });

        LOG_OUTPUT(L"Click on the cut button. The CuttingToClipboard event should be raised.");
        TestServices::InputHelper->LeftMouseClick(cutButton);

        cuttingToClipboardEvent->WaitForDefault();
        flyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Open the context menu with a right-click again.");
        rightClickFunc();

        flyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::AppBarButton^ pasteButton = nullptr;

        RunOnUIThread([&]()
        {
            pasteButton = safe_cast<xaml_controls::AppBarButton^>(commandBar->SecondaryCommands->GetAt(0));
        });

        LOG_OUTPUT(L"Click on the paste button. The Paste event should be raised.");
        TestServices::InputHelper->LeftMouseClick(pasteButton);

        pasteEvent->WaitForDefault();
        flyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Select all text and open the context menu with a right-click again.");

        RunOnUIThread([&]()
        {
            textBox->SelectAll();
        });

        rightClickFunc();

        flyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::AppBarButton^ copyButton = nullptr;

        RunOnUIThread([&]()
        {
            copyButton = safe_cast<xaml_controls::AppBarButton^>(commandBar->SecondaryCommands->GetAt(1));
        });

        LOG_OUTPUT(L"Click on the copy button. The CopyingToClipboard event should be raised.");
        TestServices::InputHelper->LeftMouseClick(copyButton);

        copyingToClipboardEvent->WaitForDefault();
        flyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void TextBoxIntegrationTests::VerifyPressAndHoldOnlyShowsContextMenu()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::CommandBar^ commandBar = nullptr;

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, Loaded);

        RunOnUIThread([&]()
        {
            auto rootStackPanel = ref new xaml_controls::StackPanel();

            textBox = ref new xaml_controls::TextBox();
            textBox->Text = ref new Platform::String(L"aaaaaaaaaaa");

            loadedRegistration.Attach(textBox, [loadedEvent]() { loadedEvent->Set(); });

            rootStackPanel->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto contextFlyoutOpenedEvent = std::make_shared<Event>();
        auto contextFlyoutClosedEvent = std::make_shared<Event>();
        auto selectionFlyoutOpenedEvent = std::make_shared<Event>();
        auto contextFlyoutOpenedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
        auto contextFlyoutClosedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);
        auto selectionFlyoutClosedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);

        RunOnUIThread([&]()
        {
            contextFlyoutOpenedRegistration.Attach(textBox->ContextFlyout, [contextFlyoutOpenedEvent]() { contextFlyoutOpenedEvent->Set(); });
            contextFlyoutClosedRegistration.Attach(textBox->ContextFlyout, [contextFlyoutClosedEvent]() { contextFlyoutClosedEvent->Set(); });
            selectionFlyoutClosedRegistration.Attach(textBox->ContextFlyout, [selectionFlyoutOpenedEvent]() { selectionFlyoutOpenedEvent->Set(); });
        });

        LOG_OUTPUT(L"Open the context menu with a press-and-hold gesture.");
        TestServices::InputHelper->Hold(textBox);

        contextFlyoutOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_FALSE(selectionFlyoutOpenedEvent->HasFired());

        LOG_OUTPUT(L"Hit ESC to close the context menu.");
        TestServices::KeyboardHelper->Escape();

        contextFlyoutClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void TextBoxIntegrationTests::VerifySelectingTextWithTouchShowsSelectionFlyout()
    {
        TextControlHelper::VerifySelectingTextWithTouchShowsSelectionFlyout<xaml_controls::TextBox>(
            [](xaml_controls::TextBox^ textBox) { textBox->Text = "aaaaaaaaaa"; });
    }

    void TextBoxIntegrationTests::VerifyHwndFromElementIsFocusedOne()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;

        auto loadedEvent = std::make_shared<Event>();
        auto selectionChangedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, Loaded);
        auto selectionChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, SelectionChanged);

        RunOnUIThread([&]()
        {
            auto rootStackPanel = ref new xaml_controls::StackPanel();

            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 300;
            textBox->Height = 100;
            textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            textBox->Margin = xaml::ThicknessHelper::FromUniformLength(50);
            textBox->Text = ref new Platform::String(L"aaaaaaaaaaa");

            loadedRegistration.Attach(textBox, [loadedEvent]() { loadedEvent->Set(); });
            selectionChangedRegistration.Attach(textBox, [selectionChangedEvent]() { selectionChangedEvent->Set(); });

            rootStackPanel->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = rootStackPanel;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Tap on the text box to set it as focused");
        TestServices::InputHelper->Tap(textBox);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() {
            HWND focusedWindow = GetFocus();
            HWND hwnd = reinterpret_cast<HWND>(TestServices::WindowHelper->GetElementInputWindow(textBox));
            VERIFY_ARE_EQUAL(hwnd, focusedWindow);
        });
    }

    void TextBoxIntegrationTests::InputValidationCommandCanValidateFollowsErrorsAndModes()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;

        RunOnUIThread([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            TestServices::WindowHelper->WindowContent = textBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto command = ref new xaml_controls::InputValidationCommand();

            // The core object starts in InputValidationMode::Default and InputValidationKind::Auto.
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationMode::Default), static_cast<int>(command->InputValidationMode));
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationKind::Auto), static_cast<int>(command->InputValidationKind));

            command->InputValidationKind = xaml_controls::InputValidationKind::Inline;
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationKind::Inline), static_cast<int>(command->InputValidationKind));
            command->InputValidationKind = xaml_controls::InputValidationKind::Compact;
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationKind::Compact), static_cast<int>(command->InputValidationKind));

            auto control = safe_cast<xaml_controls::IInputValidationControl^>(textBox);
            control->InputValidationMode = xaml_controls::InputValidationMode::Auto;

            LOG_OUTPUT(L"Without validation errors there is nothing to re-validate.");
            VERIFY_IS_FALSE(control->HasValidationErrors);
            VERIFY_IS_FALSE(command->CanValidate(control));

            LOG_OUTPUT(L"With validation errors the command can validate.");
            auto controlWithErrors = ref new TextBoxIntegrationTestTypes::FakeInputValidationControl(true /*hasValidationErrors*/, xaml_controls::InputValidationMode::Auto);
            VERIFY_IS_TRUE(command->CanValidate(controlWithErrors));

            LOG_OUTPUT(L"A command in Default mode does not look at the control's InputValidationMode.");
            controlWithErrors->InputValidationMode = xaml_controls::InputValidationMode::Disabled;
            VERIFY_IS_TRUE(command->CanValidate(controlWithErrors));

            LOG_OUTPUT(L"A command in Auto mode does not validate a control whose validation is Disabled.");
            command->InputValidationMode = xaml_controls::InputValidationMode::Auto;
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationMode::Auto), static_cast<int>(command->InputValidationMode));
            VERIFY_IS_FALSE(command->CanValidate(controlWithErrors));

            controlWithErrors->InputValidationMode = xaml_controls::InputValidationMode::Default;
            VERIFY_IS_TRUE(command->CanValidate(controlWithErrors));

            LOG_OUTPUT(L"A command in Auto mode still has nothing to re-validate on a control without errors.");
            VERIFY_IS_FALSE(command->CanValidate(control));
            auto controlWithoutErrors = ref new TextBoxIntegrationTestTypes::FakeInputValidationControl(false /*hasValidationErrors*/, xaml_controls::InputValidationMode::Default);
            VERIFY_IS_FALSE(command->CanValidate(controlWithoutErrors));

            LOG_OUTPUT(L"The default Validate implementation leaves the controls unchanged.");
            command->Validate(controlWithErrors);
            command->Validate(control);
            VERIFY_ARE_EQUAL(0u, controlWithErrors->ValidationErrors->Size);
            VERIFY_IS_FALSE(control->HasValidationErrors);
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationMode::Auto), static_cast<int>(control->InputValidationMode));
        });
    }

    void TextBoxIntegrationTests::InputValidationCommandRejectsNullControl()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto command = ref new xaml_controls::InputValidationCommand();

            VERIFY_THROWS_SPECIFIC_WINRT(command->CanValidate(nullptr), Platform::Exception^,
                [](Platform::Exception^ e) { return e->HResult == E_INVALIDARG; });
            VERIFY_THROWS_SPECIFIC_WINRT(command->Validate(nullptr), Platform::Exception^,
                [](Platform::Exception^ e) { return e->HResult == E_INVALIDARG; });

            // The rejected calls leave the command unchanged.
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationMode::Default), static_cast<int>(command->InputValidationMode));
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::InputValidationKind::Auto), static_cast<int>(command->InputValidationKind));
        });
    }

    void TextBoxIntegrationTests::DerivedInputValidationCommandOverridesRunOnTextChange()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;

        RunOnUIThread([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            TestServices::WindowHelper->WindowContent = textBox;
        });
        // Text changes only reach the ValidationCommand once the TextBox has applied its template.
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            using TextBoxIntegrationTestTypes::GetIdentity;
            using TextBoxIntegrationTestTypes::RecordingValidationCommand;

            auto control = safe_cast<xaml_controls::IInputValidationControl^>(textBox);
            auto commandOwner = safe_cast<xaml_controls::IInputValidationControl2^>(textBox);
            const uintptr_t textBoxIdentity = GetIdentity(textBox);

            LOG_OUTPUT(L"A command whose CanValidateCore returns true is asked to validate the TextBox.");
            auto approvingCommand = ref new RecordingValidationCommand(true /*canValidateResult*/, false /*useBaseCanValidateCore*/);
            commandOwner->ValidationCommand = approvingCommand;
            VERIFY_ARE_EQUAL(GetIdentity(approvingCommand), GetIdentity(commandOwner->ValidationCommand));
            VERIFY_ARE_EQUAL(0, approvingCommand->CanValidateCoreCallCount());

            textBox->Text = L"first";

            VERIFY_ARE_EQUAL(1, approvingCommand->CanValidateCoreCallCount());
            VERIFY_ARE_EQUAL(textBoxIdentity, approvingCommand->LastCanValidateCoreControl());
            VERIFY_ARE_EQUAL(1, approvingCommand->ValidateCoreCallCount());
            VERIFY_ARE_EQUAL(textBoxIdentity, approvingCommand->LastValidateCoreControl());

            LOG_OUTPUT(L"A command whose CanValidateCore returns false is not asked to validate.");
            auto vetoingCommand = ref new RecordingValidationCommand(false /*canValidateResult*/, false /*useBaseCanValidateCore*/);
            commandOwner->ValidationCommand = vetoingCommand;

            textBox->Text = L"second";

            VERIFY_ARE_EQUAL(1, vetoingCommand->CanValidateCoreCallCount());
            VERIFY_ARE_EQUAL(textBoxIdentity, vetoingCommand->LastCanValidateCoreControl());
            VERIFY_ARE_EQUAL(0, vetoingCommand->ValidateCoreCallCount());
            // The replaced command is no longer consulted.
            VERIFY_ARE_EQUAL(1, approvingCommand->CanValidateCoreCallCount());
            VERIFY_ARE_EQUAL(1, approvingCommand->ValidateCoreCallCount());

            LOG_OUTPUT(L"A command that defers to the base CanValidateCore only validates a TextBox with errors.");
            auto deferringCommand = ref new RecordingValidationCommand(false /*canValidateResult*/, true /*useBaseCanValidateCore*/);
            commandOwner->ValidationCommand = deferringCommand;

            textBox->Text = L"third";

            VERIFY_ARE_EQUAL(1, deferringCommand->CanValidateCoreCallCount());
            VERIFY_ARE_EQUAL(0, deferringCommand->ValidateCoreCallCount());

            LOG_OUTPUT(L"Calling CanValidate and Validate directly also reaches the overrides; the base CanValidateCore approves a control with errors.");
            auto controlWithErrors = ref new TextBoxIntegrationTestTypes::FakeInputValidationControl(true /*hasValidationErrors*/, xaml_controls::InputValidationMode::Auto);
            const uintptr_t controlWithErrorsIdentity = GetIdentity(controlWithErrors);

            VERIFY_IS_TRUE(deferringCommand->CanValidate(controlWithErrors));
            VERIFY_ARE_EQUAL(2, deferringCommand->CanValidateCoreCallCount());
            VERIFY_ARE_EQUAL(controlWithErrorsIdentity, deferringCommand->LastCanValidateCoreControl());

            VERIFY_IS_FALSE(deferringCommand->CanValidate(control));
            VERIFY_ARE_EQUAL(3, deferringCommand->CanValidateCoreCallCount());

            deferringCommand->Validate(controlWithErrors);
            VERIFY_ARE_EQUAL(1, deferringCommand->ValidateCoreCallCount());
            VERIFY_ARE_EQUAL(controlWithErrorsIdentity, deferringCommand->LastValidateCoreControl());

            commandOwner->ValidationCommand = nullptr;
        });
    }

    void TextBoxIntegrationTests::MinLinesMaxLinesDefaultsAndValidation()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ tbDefault = nullptr;
        xaml_controls::TextBox^ tbMismatch = nullptr;
        xaml_controls::TextBox^ tbRef4 = nullptr;

        RunOnUIThread([&]()
        {
            tbDefault = ref new xaml_controls::TextBox();
            VERIFY_ARE_EQUAL(1, tbDefault->MinLines);
            VERIFY_ARE_EQUAL(INT_MAX, tbDefault->MaxLines);
            VERIFY_IS_NOT_NULL(xaml_controls::TextBox::MinLinesProperty);
            VERIFY_IS_NOT_NULL(xaml_controls::TextBox::MaxLinesProperty);
            VERIFY_ARE_EQUAL(1, safe_cast<int>(tbDefault->GetValue(xaml_controls::TextBox::MinLinesProperty)));
            VERIFY_ARE_EQUAL(INT_MAX, safe_cast<int>(tbDefault->GetValue(xaml_controls::TextBox::MaxLinesProperty)));

            tbDefault->MinLines = 3;
            tbDefault->MaxLines = 5;
            auto isInvalidArg = [](Platform::Exception^ e) { return e->HResult == E_INVALIDARG; };
            VERIFY_THROWS_SPECIFIC_WINRT(tbDefault->MinLines = 0, Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(tbDefault->MinLines = -1, Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(tbDefault->MinLines = INT_MIN, Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(tbDefault->MaxLines = 0, Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(tbDefault->MaxLines = -5, Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(tbDefault->SetValue(xaml_controls::TextBox::MinLinesProperty, ref new Platform::Box<int>(0)), Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(tbDefault->SetValue(xaml_controls::TextBox::MaxLinesProperty, ref new Platform::Box<int>(-2)), Platform::Exception^, isInvalidArg);
            VERIFY_ARE_EQUAL(3, tbDefault->MinLines);
            VERIFY_ARE_EQUAL(5, tbDefault->MaxLines);

            tbDefault->ClearValue(xaml_controls::TextBox::MinLinesProperty);
            tbDefault->ClearValue(xaml_controls::TextBox::MaxLinesProperty);
            VERIFY_ARE_EQUAL(1, tbDefault->MinLines);
            VERIFY_ARE_EQUAL(INT_MAX, tbDefault->MaxLines);

            auto panel = ref new xaml_controls::StackPanel();
            tbMismatch = ref new xaml_controls::TextBox();
            tbMismatch->AcceptsReturn = true; tbMismatch->MinLines = 4; tbMismatch->MaxLines = 2; tbMismatch->Text = L"1\r2\r3\r4\r5\r6";
            tbRef4 = ref new xaml_controls::TextBox();
            tbRef4->AcceptsReturn = true; tbRef4->MinLines = 4; tbRef4->MaxLines = 4; tbRef4->Text = L"1\r2\r3\r4\r5\r6";
            panel->Children->Append(tbMismatch);
            panel->Children->Append(tbRef4);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(4, tbMismatch->MinLines);
            VERIFY_ARE_EQUAL(2, tbMismatch->MaxLines);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbMismatch->ActualHeight - tbRef4->ActualHeight), 1.0);
        });
    }

    void TextBoxIntegrationTests::MinLinesGrowsEmptyAndShortTextBox()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;
        double height1 = 0.0, height3 = 0.0, height5 = 0.0;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 250;
            panel->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { height1 = textBox->ActualHeight; VERIFY_IS_GREATER_THAN(height1, 0.0); textBox->MinLines = 3; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { height3 = textBox->ActualHeight; VERIFY_IS_GREATER_THAN(height3, height1 + 20.0); textBox->MinLines = 5; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { height5 = textBox->ActualHeight; VERIFY_IS_GREATER_THAN(height5, height3 + 20.0); textBox->MinLines = 1; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - height1), 1.0); textBox->MinLines = 4; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_GREATER_THAN(textBox->ActualHeight, height3); textBox->ClearValue(xaml_controls::TextBox::MinLinesProperty); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1, textBox->MinLines); VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - height1), 1.0); });
    }

    void TextBoxIntegrationTests::MaxLinesCapsMultilineAndEnablesVerticalScrolling()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::TextBox^ stretchedTextBox = nullptr;
        double uncappedHeight = 0.0, cappedHeight = 0.0;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 220; textBox->AcceptsReturn = true; textBox->TextWrapping = xaml::TextWrapping::Wrap;
            xaml_controls::ScrollViewer::SetVerticalScrollBarVisibility(textBox, xaml_controls::ScrollBarVisibility::Auto);
            textBox->Text = L"Line 1\rLine 2\rLine 3\rLine 4\rLine 5\rLine 6\rLine 7\rLine 8";

            auto stretchHost = ref new xaml_controls::Grid();
            stretchHost->Height = 400;
            stretchedTextBox = ref new xaml_controls::TextBox();
            stretchedTextBox->Width = 220; stretchedTextBox->AcceptsReturn = true; stretchedTextBox->MaxLines = 3;
            stretchedTextBox->Text = L"Line 1\rLine 2\rLine 3\rLine 4\rLine 5\rLine 6";
            stretchHost->Children->Append(stretchedTextBox);
            panel->Children->Append(textBox);
            panel->Children->Append(stretchHost);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            uncappedHeight = textBox->ActualHeight;
            VERIFY_IS_GREATER_THAN(uncappedHeight, 120.0);
            VERIFY_IS_LESS_THAN(stretchedTextBox->ActualHeight, 110.0);
            textBox->MaxLines = 3;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            cappedHeight = textBox->ActualHeight;
            VERIFY_IS_LESS_THAN(cappedHeight, uncappedHeight - 40.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(cappedHeight - stretchedTextBox->ActualHeight), 1.0);
            auto sv = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(textBox, L"ContentElement"));
            VERIFY_IS_NOT_NULL(sv);
            VERIFY_IS_GREATER_THAN(sv->ScrollableHeight, 20.0);
            sv->ChangeView(nullptr, 30.0, nullptr, true);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto sv = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(textBox, L"ContentElement"));
            VERIFY_IS_NOT_NULL(sv);
            VERIFY_IS_GREATER_THAN(sv->VerticalOffset, 0.0);
            textBox->MaxLines = INT_MAX;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - uncappedHeight), 1.0); });
    }

    void TextBoxIntegrationTests::MinLinesEqualsMaxLinesFixedHeightAndDynamicChanges()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;
        double fixedEmptyHeight = 0.0, largerFontHeight = 0.0, paddedHeight = 0.0;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 240; textBox->AcceptsReturn = true; textBox->TextWrapping = xaml::TextWrapping::Wrap;
            textBox->MinLines = 3; textBox->MaxLines = 3;
            panel->Children->Append(textBox);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { fixedEmptyHeight = textBox->ActualHeight; VERIFY_IS_GREATER_THAN(fixedEmptyHeight, 50.0); textBox->Text = L"1\r2\r3\r4\r5\r6\r7\r8\r9\r10"; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - fixedEmptyHeight), 1.0); textBox->FontSize = 24.0; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            largerFontHeight = textBox->ActualHeight;
            VERIFY_IS_GREATER_THAN(largerFontHeight, fixedEmptyHeight + 25.0);
            textBox->Padding = xaml::ThicknessHelper::FromLengths(10, 15, 10, 15);
            textBox->BorderThickness = xaml::ThicknessHelper::FromUniformLength(4);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { paddedHeight = textBox->ActualHeight; VERIFY_IS_GREATER_THAN(paddedHeight, largerFontHeight + 15.0); textBox->Header = L"Notes Header"; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_GREATER_THAN(textBox->ActualHeight, paddedHeight + 10.0); });
    }

    void TextBoxIntegrationTests::MinLinesMaxLinesPrecedenceWithExplicitHeightProperties()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::TextBox^ wrappedTextBox = nullptr;
        double lineSizedHeight = 0.0;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 240; textBox->AcceptsReturn = true; textBox->MinLines = 4; textBox->MaxLines = 4; textBox->Text = L"1\r2\r3\r4\r5\r6\r7\r8";
            wrappedTextBox = ref new xaml_controls::TextBox();
            wrappedTextBox->Width = 100; wrappedTextBox->TextWrapping = xaml::TextWrapping::Wrap; wrappedTextBox->MaxLines = 2;
            wrappedTextBox->Text = L"This is a very long single paragraph of text that will wrap across many lines inside a narrow TextBox.";
            panel->Children->Append(textBox);
            panel->Children->Append(wrappedTextBox);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            lineSizedHeight = textBox->ActualHeight;
            VERIFY_IS_GREATER_THAN(lineSizedHeight, 70.0);
            VERIFY_IS_LESS_THAN(wrappedTextBox->ActualHeight, lineSizedHeight - 20.0);
            textBox->Height = 160.0;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - 160.0), 1.0); textBox->ClearValue(xaml::FrameworkElement::HeightProperty); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - lineSizedHeight), 1.0); textBox->MinHeight = 180.0; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_GREATER_THAN_OR_EQUAL(textBox->ActualHeight, 179.0); textBox->ClearValue(xaml::FrameworkElement::MinHeightProperty); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - lineSizedHeight), 1.0); textBox->MaxHeight = 45.0; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(textBox->ActualHeight, 46.0); textBox->ClearValue(xaml::FrameworkElement::MaxHeightProperty); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - lineSizedHeight), 1.0);
        });
    }

    void TextBoxIntegrationTests::MaxLinesWithTallerFallbackFontDoesNotClipLines()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ tbFallbackRef2 = nullptr;
        xaml_controls::TextBox^ tbFallbackCapped2 = nullptr;
        xaml_controls::TextBox^ tbAsciiCapped2 = nullptr;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            auto consolas = ref new xaml_media::FontFamily(L"Consolas");
            auto makeBox = [&](Platform::String^ text, int maxLines)
            {
                auto tb = ref new xaml_controls::TextBox();
                tb->Width = 240; tb->FontFamily = consolas; tb->FontSize = 14.0; tb->AcceptsReturn = true;
                if (maxLines < INT_MAX) { tb->MaxLines = maxLines; }
                tb->Text = text;
                panel->Children->Append(tb);
                return tb;
            };
            tbFallbackRef2 = makeBox(L"\xD83D\xDE00\x6F22\x5B57\r\xD83D\xDE00\x6F22\x5B57", INT_MAX);
            tbFallbackCapped2 = makeBox(L"\xD83D\xDE00\x6F22\x5B57\r\xD83D\xDE00\x6F22\x5B57\r\xD83D\xDE00\x6F22\x5B57\r\xD83D\xDE00\x6F22\x5B57\r\xD83D\xDE00\x6F22\x5B57\r\xD83D\xDE00\x6F22\x5B57", 2);
            tbAsciiCapped2 = makeBox(L"Line 1\rLine 2\rLine 3\rLine 4\rLine 5\rLine 6", 2);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbFallbackCapped2->ActualHeight - tbFallbackRef2->ActualHeight), 2.0);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(tbFallbackCapped2->ActualHeight, tbAsciiCapped2->ActualHeight);
        });
    }

    void TextBoxIntegrationTests::MinLinesMaxLinesPreservedWhenHeightSetToNaN()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::TextBox^ tbRef4 = nullptr;
        double heightMin2 = 0.0, heightRef4 = 0.0;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 240; textBox->AcceptsReturn = true; textBox->MinLines = 2; textBox->MaxLines = 4; textBox->Text = L"Line 1";
            tbRef4 = ref new xaml_controls::TextBox();
            tbRef4->Width = 240; tbRef4->AcceptsReturn = true; tbRef4->MinLines = 4; tbRef4->MaxLines = 4; tbRef4->Text = L"1\r2\r3\r4\r5\r6\r7\r8";
            panel->Children->Append(textBox);
            panel->Children->Append(tbRef4);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            heightMin2 = textBox->ActualHeight; heightRef4 = tbRef4->ActualHeight;
            VERIFY_IS_GREATER_THAN(heightRef4, heightMin2 + 20.0);
            textBox->Height = std::numeric_limits<double>::quiet_NaN();
            textBox->Text = L"1\r2\r3\r4\r5\r6\r7\r8\r9\r10";
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - heightRef4), 2.0); textBox->Text = L"Line 1"; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - heightMin2), 2.0); textBox->Height = 150.0; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - 150.0), 1.0); textBox->Height = std::numeric_limits<double>::quiet_NaN(); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(textBox->ActualHeight - heightMin2), 2.0); });
    }

    void TextBoxIntegrationTests::MinLinesMaxLinesRestoredAfterSourceOnlyClearValue()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ tbMin = nullptr;
        xaml_controls::TextBox^ tbMax = nullptr;
        double minLines4Height = 0.0, maxLines2Height = 0.0;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            tbMin = ref new xaml_controls::TextBox();
            tbMin->Width = 240; tbMin->MinLines = 4;
            tbMax = ref new xaml_controls::TextBox();
            tbMax->Width = 240; tbMax->AcceptsReturn = true; tbMax->MaxLines = 2; tbMax->Text = L"1\r2\r3\r4\r5\r6";
            panel->Children->Append(tbMin);
            panel->Children->Append(tbMax);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            minLines4Height = tbMin->ActualHeight; maxLines2Height = tbMax->ActualHeight;
            VERIFY_IS_GREATER_THAN(minLines4Height, 70.0); VERIFY_IS_LESS_THAN(maxLines2Height, 80.0);
            tbMin->MinHeight = tbMin->MinHeight;
            tbMax->MaxHeight = tbMax->MaxHeight;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN(tbMin->ActualHeight, minLines4Height - 20.0);
            VERIFY_IS_GREATER_THAN(tbMax->ActualHeight, maxLines2Height + 40.0);
            tbMin->ClearValue(xaml::FrameworkElement::MinHeightProperty);
            tbMax->ClearValue(xaml::FrameworkElement::MaxHeightProperty);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbMin->ActualHeight - minLines4Height), 1.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbMax->ActualHeight - maxLines2Height), 1.0);
        });
    }

    void TextBoxIntegrationTests::MaxLinesCapsWrappedPlaceholderText()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ tbPlaceholderCapped = nullptr;
        xaml_controls::TextBox^ tbPlaceholderUncapped = nullptr;
        xaml_controls::TextBox^ tbRef2Lines = nullptr;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            Platform::String^ longPlaceholder = L"This is a very long placeholder text that wraps across many lines when placed inside a narrow TextBox control with wrapping enabled.";
            tbPlaceholderCapped = ref new xaml_controls::TextBox();
            tbPlaceholderCapped->Width = 160; tbPlaceholderCapped->TextWrapping = xaml::TextWrapping::Wrap; tbPlaceholderCapped->MaxLines = 2; tbPlaceholderCapped->PlaceholderText = longPlaceholder;
            tbPlaceholderUncapped = ref new xaml_controls::TextBox();
            tbPlaceholderUncapped->Width = 160; tbPlaceholderUncapped->TextWrapping = xaml::TextWrapping::Wrap; tbPlaceholderUncapped->PlaceholderText = longPlaceholder;
            tbRef2Lines = ref new xaml_controls::TextBox();
            tbRef2Lines->Width = 160; tbRef2Lines->AcceptsReturn = true; tbRef2Lines->TextWrapping = xaml::TextWrapping::Wrap; tbRef2Lines->MaxLines = 2; tbRef2Lines->Text = L"Line 1\rLine 2";
            panel->Children->Append(tbPlaceholderCapped);
            panel->Children->Append(tbPlaceholderUncapped);
            panel->Children->Append(tbRef2Lines);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN(tbPlaceholderUncapped->ActualHeight, tbRef2Lines->ActualHeight + 30.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbPlaceholderCapped->ActualHeight - tbRef2Lines->ActualHeight), 2.0);
        });
    }

    void TextBoxIntegrationTests::MaxLinesRespectsStyleMinHeightAndSmallFont()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ tbSmall = nullptr;
        xaml_controls::TextBox^ tbStyledMin = nullptr;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            tbSmall = ref new xaml_controls::TextBox();
            tbSmall->Width = 220; tbSmall->FontSize = 12.0; tbSmall->AcceptsReturn = true; tbSmall->MaxLines = 1; tbSmall->Text = L"Line 1\rLine 2\rLine 3";

            auto style = ref new xaml::Style(xaml_controls::TextBox::typeid);
            style->Setters->Append(ref new xaml::Setter(xaml::FrameworkElement::MinHeightProperty, ref new Platform::Box<double>(80.0)));
            tbStyledMin = ref new xaml_controls::TextBox();
            tbStyledMin->Style = style; tbStyledMin->Width = 220; tbStyledMin->AcceptsReturn = true; tbStyledMin->MaxLines = 1; tbStyledMin->Text = L"Line 1\rLine 2\rLine 3";

            panel->Children->Append(tbSmall);
            panel->Children->Append(tbStyledMin);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN_OR_EQUAL(tbSmall->ActualHeight, tbSmall->MinHeight - 0.5);
            auto border = dynamic_cast<xaml_controls::Border^>(TreeHelper::GetVisualChildByName(tbSmall, L"BorderElement"));
            VERIFY_IS_NOT_NULL(border);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(border->ActualHeight, tbSmall->MinHeight - 0.5);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(tbStyledMin->ActualHeight, 79.5);
        });
    }

    void TextBoxIntegrationTests::MaxLinesOneAndTwoWithAutoVerticalScrollBar()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ tbAuto1 = nullptr; xaml_controls::TextBox^ tbHidden1 = nullptr;
        xaml_controls::TextBox^ tbAuto2 = nullptr; xaml_controls::TextBox^ tbHidden2 = nullptr;

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            auto makeBox = [&](int maxLines, xaml_controls::ScrollBarVisibility vis, Platform::String^ text)
            {
                auto tb = ref new xaml_controls::TextBox();
                tb->Width = 220; tb->AcceptsReturn = true; tb->MaxLines = maxLines; tb->Text = text;
                xaml_controls::ScrollViewer::SetVerticalScrollBarVisibility(tb, vis);
                panel->Children->Append(tb);
                return tb;
            };
            tbAuto1 = makeBox(1, xaml_controls::ScrollBarVisibility::Auto, L"Line 1\rLine 2");
            tbHidden1 = makeBox(1, xaml_controls::ScrollBarVisibility::Hidden, L"Line 1\rLine 2");
            tbAuto2 = makeBox(2, xaml_controls::ScrollBarVisibility::Auto, L"Line 1\rLine 2\rLine 3");
            tbHidden2 = makeBox(2, xaml_controls::ScrollBarVisibility::Hidden, L"Line 1\rLine 2\rLine 3");
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbAuto1->ActualHeight - tbHidden1->ActualHeight), 1.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbAuto2->ActualHeight - tbHidden2->ActualHeight), 1.0);
            auto sv2 = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(tbAuto2, L"ContentElement"));
            VERIFY_IS_NOT_NULL(sv2);
            VERIFY_IS_GREATER_THAN(sv2->ScrollableHeight, 5.0);
        });
    }

    void TextBoxIntegrationTests::MaxLinesPreservesCustomTemplateOuterChrome()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ tbRef2 = nullptr;
        xaml_controls::TextBox^ tbCapped2 = nullptr;

        RunOnUIThread([&]()
        {
            Platform::String^ tmplXaml =
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='TextBox'>"
                L"<Border BorderBrush='Gray' BorderThickness='3' Padding='6'>"
                L"<Grid Padding='4' BorderBrush='Silver' BorderThickness='2' RowSpacing='8'>"
                L"<Grid.RowDefinitions><RowDefinition Height='20'/><RowDefinition Height='*'/><RowDefinition Height='Auto' MinHeight='14'/></Grid.RowDefinitions>"
                L"<Border Grid.Row='0' Background='LightBlue'/>"
                L"<ScrollViewer x:Name='ContentElement' Grid.Row='1' Margin='1' Padding='4'/>"
                L"<Border Grid.Row='2' Background='LightGreen'/>"
                L"</Grid></Border></ControlTemplate>";
            auto tmpl = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(tmplXaml));

            auto panel = ref new xaml_controls::StackPanel();
            tbRef2 = ref new xaml_controls::TextBox();
            tbRef2->Template = tmpl; tbRef2->Width = 220; tbRef2->AcceptsReturn = true; tbRef2->Text = L"Line 1\rLine 2";
            tbCapped2 = ref new xaml_controls::TextBox();
            tbCapped2->Template = tmpl; tbCapped2->Width = 220; tbCapped2->AcceptsReturn = true; tbCapped2->MaxLines = 2; tbCapped2->Text = L"1\r2\r3\r4\r5\r6";
            panel->Children->Append(tbRef2);
            panel->Children->Append(tbCapped2);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            // Expected chrome includes outer Border (18) + Grid Padding/Border (12) + RowSpacing (16) + Row0 (20) + Row2 (14) = 80+ DIPs.
            VERIFY_IS_GREATER_THAN(tbRef2->ActualHeight, 100.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbCapped2->ActualHeight - tbRef2->ActualHeight), 2.0);
        });
    }

    void TextBoxIntegrationTests::MinLinesMaxLinesLargeDocumentEditing()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ tbLarge = nullptr;
        xaml_controls::TextBox^ tbRef4 = nullptr;

        RunOnUIThread([&]()
        {
            std::wstring bigText;
            for (int i = 1; i <= 200; ++i) { bigText += L"Document line number " + std::to_wstring(i) + L" with wrapping content.\r"; }
            auto panel = ref new xaml_controls::StackPanel();
            tbLarge = ref new xaml_controls::TextBox();
            tbLarge->Width = 260; tbLarge->AcceptsReturn = true; tbLarge->TextWrapping = xaml::TextWrapping::Wrap;
            tbLarge->MinLines = 2; tbLarge->MaxLines = 4; tbLarge->Text = ref new Platform::String(bigText.c_str());
            tbRef4 = ref new xaml_controls::TextBox();
            tbRef4->Width = 260; tbRef4->AcceptsReturn = true; tbRef4->TextWrapping = xaml::TextWrapping::Wrap;
            tbRef4->MinLines = 4; tbRef4->MaxLines = 4; tbRef4->Text = L"1\r2\r3\r4\r5\r6";
            panel->Children->Append(tbLarge);
            panel->Children->Append(tbRef4);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbLarge->ActualHeight - tbRef4->ActualHeight), 2.0);
            tbLarge->Text = tbLarge->Text + L"Appended line A\rAppended line B";
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(tbLarge->ActualHeight - tbRef4->ActualHeight), 2.0);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::TextBox
