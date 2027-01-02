// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "AutoSuggestBoxCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <CustomPropertySupport.h>
#include <collection.h>
#include <cmath>
#include <algorithm>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace AutoSuggestBoxCoverageIntegrationTestsTypes {

    // Returns the COM identity of an object without keeping a reference to it.
    inline uintptr_t GetIdentity(Platform::Object^ object)
    {
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if (object == nullptr || FAILED(reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
        {
            return 0;
        }
        return reinterpret_cast<uintptr_t>(identity.Get());
    }

    // Constructing InputValidationContext directly (no derived class) makes InputValidationContextFactory::CreateInstanceImpl
    // write the new object through the null inner pointer of a non-aggregated activation and crash the process. A derived
    // class is activated through the aggregated path, which is the route used here.
    ref class AsbCovValidationContext sealed : public xaml_controls::InputValidationContext
    {
    internal:
        AsbCovValidationContext(Platform::String^ memberName, bool isRequired)
            : xaml_controls::InputValidationContext(memberName, isRequired)
        {
        }
    };

    // Bound to an element of a template with the element itself as source, it hands that element to the test
    // while the template is being applied.
    ref class AsbCovElementHook sealed : public xaml_data::IValueConverter
    {
    internal:
        std::function<void(Platform::Object^)> onElement;

    public:
        virtual Platform::Object^ Convert(Platform::Object^ value, wxaml_interop::TypeName, Platform::Object^, Platform::String^)
        {
            if (onElement)
            {
                onElement(value);
            }
            return nullptr;
        }

        virtual Platform::Object^ ConvertBack(Platform::Object^, wxaml_interop::TypeName, Platform::Object^, Platform::String^)
        {
            throw ref new Platform::NotImplementedException();
        }
    };

    // Records every control it is asked about and never approves validation, so it cannot add validation errors.
    ref class AsbCovRecordingValidationCommand sealed : public xaml_controls::InputValidationCommand
    {
    internal:
        AsbCovRecordingValidationCommand() : validateCoreCallCount(0) {}

        std::vector<uintptr_t> askedControls;
        int validateCoreCallCount;

    public:
        virtual bool CanValidateCore(xaml_controls::IInputValidationControl^ control) override
        {
            askedControls.push_back(GetIdentity(control));
            return false;
        }

        virtual void ValidateCore(xaml_controls::IInputValidationControl^ control) override
        {
            ++validateCoreCallCount;
            xaml_controls::InputValidationCommand::ValidateCore(control);
        }
    };

    inline xaml_data::ICustomProperty^ CreateUriProperty(Platform::String^ name, wf::Uri^ value)
    {
        return ref new CustomProperty(ref new PropertyInfo(name, wf::Uri::typeid,
            ref new PropertyGetValue([value](Platform::Object^) -> Platform::Object^ { return value; }),
            ref new PropertySetValue([](Platform::Object^, Platform::Object^) {})));
    }

    // Exposes two Uri members through ICustomPropertyProvider and has its own string representation, so the text
    // produced for it shows which of the three values the AutoSuggestBox used.
    ref class AsbCovSuggestionItem sealed : public xaml_data::ICustomPropertyProvider
    {
    public:
        AsbCovSuggestionItem(wf::Uri^ link, wf::Uri^ alias, Platform::String^ representation)
            : m_link(CreateUriProperty(L"Link", link))
            , m_alias(CreateUriProperty(L"Alias", alias))
            , m_representation(representation)
        {}

        virtual xaml_data::ICustomProperty^ GetCustomProperty(Platform::String^ name)
        {
            if (Platform::String::CompareOrdinal(name, L"Link") == 0)
            {
                return m_link;
            }
            return Platform::String::CompareOrdinal(name, L"Alias") == 0 ? m_alias : nullptr;
        }

        virtual xaml_data::ICustomProperty^ GetIndexedProperty(Platform::String^, wxaml_interop::TypeName) { return nullptr; }
        virtual Platform::String^ GetStringRepresentation() { return m_representation; }

        virtual property wxaml_interop::TypeName Type
        {
            wxaml_interop::TypeName get()
            {
                wxaml_interop::TypeName typeName;
                typeName.Name = L"AsbCovSuggestionItem";
                typeName.Kind = wxaml_interop::TypeKind::Custom;
                return typeName;
            }
        }

    private:
        xaml_data::ICustomProperty^ m_link;
        xaml_data::ICustomProperty^ m_alias;
        Platform::String^ m_representation;
    };

} // AutoSuggestBoxCoverageIntegrationTestsTypes

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace AutoSuggestBox {

    using AutoSuggestBoxCoverageIntegrationTestsTypes::GetIdentity;
    using Asb = xaml_controls::AutoSuggestBox;
    using Reason = xaml_controls::AutoSuggestionBoxTextChangeReason;
    using StringVector = Platform::Collections::Vector<Platform::String^>;

    namespace
    {
        // Returns a boxed string item as a string, or nullptr if the item is not a string.
        Platform::String^ AsString(Platform::Object^ item)
        {
            try
            {
                return item != nullptr ? safe_cast<Platform::String^>(item) : nullptr;
            }
            catch (Platform::InvalidCastException^)
            {
                return nullptr;
            }
        }

        void VerifyText(Platform::String^ expected, Platform::String^ actual)
        {
            if (Platform::String::CompareOrdinal(expected, actual) != 0)
            {
                LOG_OUTPUT(L"Expected text '%s', actual '%s'.", expected->Data(), actual->Data());
            }
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(expected, actual));
        }

        void VerifyText(Platform::String^ expected, Platform::Object^ actual)
        {
            VerifyText(expected, AsString(actual));
        }

        template <typename T>
        void VerifyEnum(T expected, T actual)
        {
            VERIFY_ARE_EQUAL(static_cast<int>(expected), static_cast<int>(actual));
        }

        bool AreClose(double expected, double actual)
        {
            return std::abs(expected - actual) <= 0.5;
        }

        StringVector^ CreateStandardSuggestions()
        {
            auto suggestions = ref new StringVector();
            for (auto suggestion : { L"Red", L"Green", L"Blue" })
            {
                suggestions->Append(ref new Platform::String(suggestion));
            }
            return suggestions;
        }

        // The helpers below must be called on the UI thread unless they say otherwise.
        xaml_controls::TextBox^ GetTextBoxPart(Asb^ autoSuggestBox)
        {
            return dynamic_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(autoSuggestBox, L"TextBox"));
        }

        xaml_primitives::Popup^ GetSuggestionsPopup(Asb^ autoSuggestBox)
        {
            return dynamic_cast<xaml_primitives::Popup^>(TreeHelper::GetVisualChildByName(autoSuggestBox, L"SuggestionsPopup"));
        }

        // For templates whose SuggestionsContainer is a Border that directly holds the SuggestionsList.
        xaml_controls::ListView^ GetSuggestionsList(xaml_primitives::Popup^ popup)
        {
            auto container = dynamic_cast<xaml_controls::Border^>(popup->Child);
            return container != nullptr ? dynamic_cast<xaml_controls::ListView^>(container->Child) : nullptr;
        }

        // The list shows exactly the expected suggestions, in order.
        void VerifyListItems(StringVector^ expected, xaml_controls::ListView^ list)
        {
            VERIFY_ARE_EQUAL(expected->Size, list->Items->Size);
            for (unsigned int i = 0; i < expected->Size && i < list->Items->Size; ++i)
            {
                VerifyText(expected->GetAt(i), list->Items->GetAt(i));
            }
        }

        // The element's RenderTransform is a ScaleTransform that mirrors it vertically only.
        void VerifyVerticallyMirrored(xaml::UIElement^ element)
        {
            auto transform = dynamic_cast<xaml_media::ScaleTransform^>(element->RenderTransform);
            VERIFY_IS_NOT_NULL(transform);
            if (transform != nullptr)
            {
                VERIFY_ARE_EQUAL(-1.0, transform->ScaleY);
                VERIFY_ARE_EQUAL(1.0, transform->ScaleX);
            }
        }

        // Setting IsSuggestionListOpen runs a lot of product code; an exception escaping a UI-thread callback would
        // terminate the test host.
        bool TrySetIsSuggestionListOpen(Asb^ autoSuggestBox, bool isOpen)
        {
            try
            {
                autoSuggestBox->IsSuggestionListOpen = isOpen;
                return true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Setting IsSuggestionListOpen to %d failed with 0x%08x.", isOpen ? 1 : 0, e->HResult);
                return false;
            }
        }

        // Test thread. A non-throwing guard that runs the action on the UI thread and waits for idle when the scope
        // exits, so a failed assertion cannot leave a popup open.
        auto RunOnUIThreadOnExit(std::function<void()> action)
        {
            return wil::scope_exit([action]()
            {
                try
                {
                    RunOnUIThread([action]()
                    {
                        try { action(); } catch (...) {}
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }
                catch (...) {}
            });
        }

        auto CloseSuggestionListOnExit(Asb^ autoSuggestBox)
        {
            return RunOnUIThreadOnExit([autoSuggestBox]()
            {
                if (autoSuggestBox != nullptr)
                {
                    autoSuggestBox->IsSuggestionListOpen = false;
                }
            });
        }

        // Makes a StackPanel that holds the AutoSuggestBox at its top the window content.
        Asb^ HostAtTop(Asb^ autoSuggestBox, Platform::Object^ itemsSource = nullptr, double width = 200)
        {
            autoSuggestBox->Width = width;
            if (itemsSource != nullptr)
            {
                autoSuggestBox->ItemsSource = itemsSource;
            }
            auto root = ref new xaml_controls::StackPanel();
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Children->Append(autoSuggestBox);
            TestServices::WindowHelper->WindowContent = root;
            return autoSuggestBox;
        }

        // AutoSuggestBox measures the room above and below it from its position in the outermost ScrollViewer around it;
        // without one it takes its position as the top of the content. This ScrollViewer cannot scroll, so a child's
        // position in it is exactly its position in the content.
        xaml_controls::ScrollViewer^ CreateNonScrollingRootScrollViewer(xaml::UIElement^ content)
        {
            auto scrollViewer = ref new xaml_controls::ScrollViewer();
            scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Disabled;
            scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Disabled;
            scrollViewer->HorizontalScrollMode = xaml_controls::ScrollMode::Disabled;
            scrollViewer->VerticalScrollMode = xaml_controls::ScrollMode::Disabled;
            scrollViewer->Content = content;
            return scrollViewer;
        }

        // Makes a Canvas with the given content the window content and returns its AutoSuggestBox named autoSuggestBox.
        Asb^ LoadAutoSuggestBox(const wchar_t* canvasContent, Platform::Object^ itemsSource, bool inRootScrollViewer = false)
        {
            std::wstring markup = L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>";
            markup += canvasContent;
            markup += L"</Canvas>";
            auto root = safe_cast<xaml_controls::Canvas^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            auto autoSuggestBox = safe_cast<Asb^>(root->FindName(L"autoSuggestBox"));
            autoSuggestBox->ItemsSource = itemsSource;
            if (inRootScrollViewer)
            {
                TestServices::WindowHelper->WindowContent = CreateNonScrollingRootScrollViewer(root);
            }
            else
            {
                TestServices::WindowHelper->WindowContent = root;
            }
            return autoSuggestBox;
        }

        // An AutoSuggestBox with the default template far down in a root ScrollViewer that cannot scroll: there is more
        // room above it than below it, so its list opens above it.
        Asb^ LoadAutoSuggestBoxAbove(Platform::Object^ itemsSource)
        {
            return LoadAutoSuggestBox(LR"(<AutoSuggestBox x:Name="autoSuggestBox" Width="200" Canvas.Top="12000" />)", itemsSource, true /*inRootScrollViewer*/);
        }

        // An AutoSuggestBox with the text Rome, a search button and the given elements in its template. The names of the
        // elements decide which template parts it finds.
        Asb^ LoadAutoSuggestBoxWithTemplate(const std::wstring& templateElements, Platform::Object^ itemsSource)
        {
            const std::wstring markup = LR"(
                <AutoSuggestBox x:Name="autoSuggestBox" Width="200" Canvas.Top="20" Text="Rome" QueryIcon="Find">
                    <AutoSuggestBox.Template>
                        <ControlTemplate TargetType="AutoSuggestBox"><Grid x:Name="LayoutRoot">)" + templateElements + LR"(</Grid></ControlTemplate>
                    </AutoSuggestBox.Template>
                </AutoSuggestBox>)";
            return LoadAutoSuggestBox(markup.c_str(), itemsSource);
        }

        // The template has every part but the TextBox, because the app's text box has a name of its own.
        Asb^ LoadAutoSuggestBoxWithoutTextBoxPart()
        {
            return LoadAutoSuggestBoxWithTemplate(LR"(
                <TextBox x:Name="AppTextBox" />
                <Popup x:Name="SuggestionsPopup" ShouldConstrainToRootBounds="False">
                    <Border x:Name="SuggestionsContainer" Background="White"><ListView x:Name="SuggestionsList" IsItemClickEnabled="True" /></Border>
                </Popup>)", CreateStandardSuggestions());
        }

        void VerifyFocused(Asb^ autoSuggestBox, Platform::String^ elementName)
        {
            auto element = TreeHelper::GetVisualChildByName(autoSuggestBox, elementName);
            VERIFY_IS_NOT_NULL(element);
            VERIFY_ARE_EQUAL(GetIdentity(element), GetIdentity(xaml_input::FocusManager::GetFocusedElement(autoSuggestBox->XamlRoot)));
        }

        // The string items joined with ','.
        std::wstring JoinItems(wfc::IVector<Platform::Object^>^ items)
        {
            std::wstring joined;
            for (unsigned int i = 0; i < items->Size; ++i)
            {
                auto text = AsString(items->GetAt(i));
                joined += std::wstring(i ? L"," : L"") + (text ? text->Data() : L"?");
            }
            return joined;
        }

        // A TextBox style based on basedOn with one extra setter.
        xaml::Style^ CreateTextBoxStyle(xaml::Style^ basedOn, xaml::DependencyProperty^ property, Platform::Object^ value)
        {
            wxaml_interop::TypeName textBoxType;
            textBoxType.Name = L"Microsoft.UI.Xaml.Controls.TextBox";
            textBoxType.Kind = wxaml_interop::TypeKind::Metadata;
            auto style = ref new xaml::Style(textBoxType);
            style->BasedOn = basedOn;
            style->Setters->Append(ref new xaml::Setter(property, value));
            return style;
        }

        // An app's own template with the parts that AutoSuggestBox looks for. Each call returns another object, because
        // setting the same template again changes nothing.
        xaml_controls::ControlTemplate^ CreateAppTemplate()
        {
            return safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(LR"(
                <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='AutoSuggestBox'>
                    <Grid x:Name='LayoutRoot'>
                        <TextBox x:Name='TextBox' />
                        <Popup x:Name='SuggestionsPopup'>
                            <Border x:Name='SuggestionsContainer'><ListView x:Name='SuggestionsList' /></Border>
                        </Popup>
                    </Grid>
                </ControlTemplate>)"));
        }

        struct AsbEventLog
        {
            Reason lastTextChangeReason = Reason::ProgrammaticChange;
            int suggestionChosenCount = 0;
            Platform::Object^ lastChosenItem = nullptr;
            int querySubmittedCount = 0;
            Platform::String^ lastQueryText = nullptr;
            Platform::Object^ lastChosenSuggestion = nullptr;
        };

        // Records the KeyDown events that bubble through an element, handled or not.
        struct KeyDownLog
        {
            std::vector<wsy::VirtualKey> keys;
            std::vector<bool> handled;
        };

        // The events of one AutoSuggestBox and one popup. Handlers hold the log and events through shared_ptrs, so a
        // late event can never touch the test's stack; the registrations detach when the harness is destroyed.
        struct AsbHarness
        {
            std::shared_ptr<AsbEventLog> log = std::make_shared<AsbEventLog>();
            std::shared_ptr<Event> gotFocus = std::make_shared<Event>();
            std::shared_ptr<Event> textChanged = std::make_shared<Event>();
            std::shared_ptr<Event> suggestionChosen = std::make_shared<Event>();
            std::shared_ptr<Event> querySubmitted = std::make_shared<Event>();
            std::shared_ptr<Event> popupOpened = std::make_shared<Event>();
            std::shared_ptr<Event> popupClosed = std::make_shared<Event>();
            SafeEventRegistrationType(Asb, GotFocus) gotFocusRegistration = CreateSafeEventRegistration(Asb, GotFocus);
            SafeEventRegistrationType(Asb, TextChanged) textChangedRegistration = CreateSafeEventRegistration(Asb, TextChanged);
            SafeEventRegistrationType(Asb, SuggestionChosen) suggestionChosenRegistration = CreateSafeEventRegistration(Asb, SuggestionChosen);
            SafeEventRegistrationType(Asb, QuerySubmitted) querySubmittedRegistration = CreateSafeEventRegistration(Asb, QuerySubmitted);
            SafeEventRegistrationType(xaml_primitives::Popup, Opened) popupOpenedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Opened);
            SafeEventRegistrationType(xaml_primitives::Popup, Closed) popupClosedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);

            // UI thread.
            void Attach(Asb^ autoSuggestBox)
            {
                gotFocusRegistration.Attach(autoSuggestBox, [ev = gotFocus]() { ev->Set(); });
                textChangedRegistration.Attach(autoSuggestBox, ref new wf::TypedEventHandler<Asb^, xaml_controls::AutoSuggestBoxTextChangedEventArgs^>(
                    [eventLog = log, ev = textChanged](Asb^, xaml_controls::AutoSuggestBoxTextChangedEventArgs^ args)
                    {
                        eventLog->lastTextChangeReason = args->Reason;
                        ev->Set();
                    }));
                suggestionChosenRegistration.Attach(autoSuggestBox, ref new wf::TypedEventHandler<Asb^, xaml_controls::AutoSuggestBoxSuggestionChosenEventArgs^>(
                    [eventLog = log, ev = suggestionChosen](Asb^, xaml_controls::AutoSuggestBoxSuggestionChosenEventArgs^ args)
                    {
                        ++eventLog->suggestionChosenCount;
                        eventLog->lastChosenItem = args->SelectedItem;
                        ev->Set();
                    }));
                querySubmittedRegistration.Attach(autoSuggestBox, ref new wf::TypedEventHandler<Asb^, xaml_controls::AutoSuggestBoxQuerySubmittedEventArgs^>(
                    [eventLog = log, ev = querySubmitted](Asb^, xaml_controls::AutoSuggestBoxQuerySubmittedEventArgs^ args)
                    {
                        ++eventLog->querySubmittedCount;
                        eventLog->lastQueryText = args->QueryText;
                        eventLog->lastChosenSuggestion = args->ChosenSuggestion;
                        ev->Set();
                    }));
            }

            // UI thread.
            void AttachPopup(xaml_primitives::Popup^ popup)
            {
                popupOpenedRegistration.Attach(popup, [ev = popupOpened]() { ev->Set(); });
                popupClosedRegistration.Attach(popup, [ev = popupClosed]() { ev->Set(); });
            }

            // Test thread: opens or closes the suggestion list programmatically and waits for the popup.
            void SetListOpen(Asb^ autoSuggestBox, bool isOpen)
            {
                RunOnUIThread([&]() { VERIFY_IS_TRUE(TrySetIsSuggestionListOpen(autoSuggestBox, isOpen)); });
                (isOpen ? popupOpened : popupClosed)->WaitForDefault();
                TestServices::WindowHelper->WaitForIdle();
            }

            // Test thread: types into the focused AutoSuggestBox and waits for the list to open.
            void TypeAndWaitForList(Platform::String^ keys)
            {
                TestServices::KeyboardHelper->PressKeySequence(keys);
                textChanged->WaitForDefault();
                popupOpened->WaitForDefault();
                TestServices::WindowHelper->WaitForIdle();
            }

            // Test thread: Down highlights the next suggestion, which puts its text into the TextBox.
            void DownAndWaitForChosen()
            {
                textChanged->Reset();
                TestServices::KeyboardHelper->Down();
                suggestionChosen->WaitForDefault();
                textChanged->WaitForDefault();
                TestServices::WindowHelper->WaitForIdle();
            }

            // Test thread: Escape closes the list and restores the typed text.
            void EscapeAndWaitForClose()
            {
                textChanged->Reset();
                TestServices::KeyboardHelper->Escape();
                popupClosed->WaitForDefault();
                textChanged->WaitForDefault();
                TestServices::WindowHelper->WaitForIdle();
            }
        };

        // Test thread: opens the suggestion list and moves the focus to its first suggestion with the gamepad.
        xaml_controls::ListView^ OpenListAndFocusFirstSuggestion(Asb^ autoSuggestBox, AsbHarness& h)
        {
            xaml_controls::ListView^ suggestionsList = nullptr;
            RunOnUIThread([&]()
            {
                auto popup = GetSuggestionsPopup(autoSuggestBox);
                VERIFY_IS_NOT_NULL(popup);
                suggestionsList = GetSuggestionsList(popup);
                VERIFY_IS_NOT_NULL(suggestionsList);
                h.AttachPopup(popup);
            });
            h.SetListOpen(autoSuggestBox, true);

            TestServices::KeyboardHelper->GamepadDpadDown();
            h.suggestionChosen->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(0, suggestionsList->SelectedIndex);
                auto container = suggestionsList->ContainerFromIndex(0);
                VERIFY_IS_NOT_NULL(container);
                VERIFY_ARE_EQUAL(GetIdentity(container), GetIdentity(xaml_input::FocusManager::GetFocusedElement(autoSuggestBox->XamlRoot)));
            });
            return suggestionsList;
        }
    }

    bool AutoSuggestBoxCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool AutoSuggestBoxCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool AutoSuggestBoxCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void AutoSuggestBoxCoverageIntegrationTests::InputValidationPropertiesAndEventsAreExposed()
    {
        TestCleanupWrapper cleanup;

        using AutoSuggestBoxCoverageIntegrationTestsTypes::AsbCovRecordingValidationCommand;
        using AutoSuggestBoxCoverageIntegrationTestsTypes::AsbCovValidationContext;
        using HasErrorsChangedHandler = wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^>;
        using ValidationErrorHandler = wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^>;

        struct ValidationEventCounts
        {
            int hasErrorsChanged = 0;
            int validationError = 0;
        };

        Asb^ autoSuggestBox = nullptr;
        xaml_controls::InputValidationContext^ context = nullptr;
        AsbCovRecordingValidationCommand^ command = nullptr;
        wf::EventRegistrationToken hasErrorsChangedTokens[2] = {};
        wf::EventRegistrationToken validationErrorTokens[2] = {};
        uintptr_t textBoxIdentity = 0;
        auto counts = std::make_shared<ValidationEventCounts>();
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = ref new Asb();
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(autoSuggestBox);
            auto commandOwner = safe_cast<xaml_controls::IInputValidationControl2^>(autoSuggestBox);

            LOG_OUTPUT(L"A new AutoSuggestBox has no validation context, command, error template or errors.");
            VERIFY_IS_NULL(control->ValidationContext);
            VERIFY_IS_NULL(commandOwner->ValidationCommand);
            VERIFY_IS_NULL(control->ErrorTemplate);
            VERIFY_IS_FALSE(control->HasValidationErrors);
            auto errors = control->ValidationErrors;
            VERIFY_IS_NOT_NULL(errors);
            VERIFY_ARE_EQUAL(0u, errors->Size);

            LOG_OUTPUT(L"InputValidationMode, InputValidationKind and ErrorTemplate round-trip every written value.");
            for (auto mode : { xaml_controls::InputValidationMode::Disabled, xaml_controls::InputValidationMode::Auto })
            {
                control->InputValidationMode = mode;
                VerifyEnum(mode, control->InputValidationMode);
            }
            for (auto kind : { xaml_controls::InputValidationKind::Inline, xaml_controls::InputValidationKind::Compact })
            {
                control->InputValidationKind = kind;
                VerifyEnum(kind, control->InputValidationKind);
            }
            auto errorTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='invalid query' /></DataTemplate>"));
            control->ErrorTemplate = errorTemplate;
            VERIFY_ARE_EQUAL(GetIdentity(errorTemplate), GetIdentity(control->ErrorTemplate));
            control->ErrorTemplate = nullptr;
            VERIFY_IS_NULL(control->ErrorTemplate);
            control->ErrorTemplate = errorTemplate;
            VERIFY_ARE_EQUAL(GetIdentity(errorTemplate), GetIdentity(control->ErrorTemplate));

            LOG_OUTPUT(L"A required ValidationContext and a ValidationCommand are set before the template is applied.");
            context = ref new AsbCovValidationContext(L"Query", true);
            control->ValidationContext = context;
            VERIFY_ARE_EQUAL(GetIdentity(context), GetIdentity(control->ValidationContext));
            VERIFY_IS_TRUE(control->ValidationContext->IsInputRequired);
            VerifyText(L"Query", control->ValidationContext->MemberName);
            command = ref new AsbCovRecordingValidationCommand();
            commandOwner->ValidationCommand = command;
            VERIFY_ARE_EQUAL(GetIdentity(command), GetIdentity(commandOwner->ValidationCommand));

            LOG_OUTPUT(L"Two handlers are added to each validation event; the first of each is removed right away.");
            for (int i = 0; i < 2; ++i)
            {
                hasErrorsChangedTokens[i] = control->HasValidationErrorsChanged += ref new HasErrorsChangedHandler(
                    [counts](xaml_controls::IInputValidationControl^, xaml_controls::HasValidationErrorsChangedEventArgs^) { ++counts->hasErrorsChanged; });
                validationErrorTokens[i] = control->ValidationError += ref new ValidationErrorHandler(
                    [counts](xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^) { ++counts->validationError; });
            }
            control->HasValidationErrorsChanged -= hasErrorsChangedTokens[0];
            control->ValidationError -= validationErrorTokens[0];

            h.Attach(autoSuggestBox);
            HostAtTop(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            textBoxIdentity = GetIdentity(textBox);

            LOG_OUTPUT(L"The TextBox part got the ValidationContext and ValidationCommand; the AutoSuggestBox's settings are unchanged.");
            VERIFY_ARE_EQUAL(GetIdentity(context), GetIdentity(safe_cast<xaml_controls::IInputValidationControl^>(textBox)->ValidationContext));
            VERIFY_ARE_EQUAL(GetIdentity(command), GetIdentity(safe_cast<xaml_controls::IInputValidationControl2^>(textBox)->ValidationCommand));
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(autoSuggestBox);
            VERIFY_ARE_EQUAL(GetIdentity(context), GetIdentity(control->ValidationContext));
            VERIFY_IS_TRUE(control->ValidationContext->IsInputRequired);
            VERIFY_ARE_EQUAL(GetIdentity(command), GetIdentity(safe_cast<xaml_controls::IInputValidationControl2^>(autoSuggestBox)->ValidationCommand));
            VerifyEnum(xaml_controls::InputValidationMode::Auto, control->InputValidationMode);
            VerifyEnum(xaml_controls::InputValidationKind::Compact, control->InputValidationKind);
            VERIFY_IS_FALSE(control->HasValidationErrors);

            autoSuggestBox->Text = L"query";
        });
        h.textChanged->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const uintptr_t autoSuggestBoxIdentity = GetIdentity(autoSuggestBox);
            const auto& asked = command->askedControls;
            LOG_OUTPUT(L"The text change consulted the command %d time(s), only for the AutoSuggestBox and its TextBox.", static_cast<int>(asked.size()));
            VERIFY_IS_TRUE(std::find(asked.begin(), asked.end(), autoSuggestBoxIdentity) != asked.end());
            VERIFY_IS_TRUE(std::find(asked.begin(), asked.end(), textBoxIdentity) != asked.end());
            for (const auto identity : asked)
            {
                VERIFY_IS_TRUE(identity == autoSuggestBoxIdentity || identity == textBoxIdentity);
            }

            LOG_OUTPUT(L"The command never approved validation, so nothing was validated and no errors appeared.");
            VERIFY_ARE_EQUAL(0, command->validateCoreCallCount);
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(autoSuggestBox);
            VERIFY_IS_FALSE(control->HasValidationErrors);
            VERIFY_ARE_EQUAL(0u, control->ValidationErrors->Size);
            VERIFY_ARE_EQUAL(0, counts->hasErrorsChanged);
            VERIFY_ARE_EQUAL(0, counts->validationError);
            VerifyText(L"query", autoSuggestBox->Text);

            control->HasValidationErrorsChanged -= hasErrorsChangedTokens[1];
            control->ValidationError -= validationErrorTokens[1];
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::PropertyAccessorsMatchDependencyPropertyValues()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml::Style^ defaultStyle = nullptr;
        xaml::Style^ typedStyle = nullptr;
        xaml::Style^ dependencyPropertyStyle = nullptr;

        RunOnUIThread([&]() { autoSuggestBox = HostAtTop(ref new Asb()); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);

            LOG_OUTPUT(L"Text: typed and dependency property accessors agree, and the TextBox part follows.");
            VERIFY_ARE_EQUAL(0u, autoSuggestBox->Text->Length());
            VERIFY_ARE_EQUAL(0u, safe_cast<Platform::String^>(autoSuggestBox->GetValue(Asb::TextProperty))->Length());
            autoSuggestBox->Text = L"alpha";
            VerifyText(L"alpha", autoSuggestBox->GetValue(Asb::TextProperty));
            VerifyText(L"alpha", textBox->Text);
            autoSuggestBox->SetValue(Asb::TextProperty, ref new Platform::String(L"beta"));
            VerifyText(L"beta", autoSuggestBox->Text);
            VerifyText(L"beta", textBox->Text);
            autoSuggestBox->ClearValue(Asb::TextProperty);
            VERIFY_ARE_EQUAL(0u, autoSuggestBox->Text->Length());
            VERIFY_ARE_EQUAL(0u, textBox->Text->Length());

            LOG_OUTPUT(L"TextMemberPath.");
            VERIFY_ARE_EQUAL(0u, autoSuggestBox->TextMemberPath->Length());
            autoSuggestBox->TextMemberPath = L"Title";
            VerifyText(L"Title", autoSuggestBox->GetValue(Asb::TextMemberPathProperty));
            autoSuggestBox->SetValue(Asb::TextMemberPathProperty, ref new Platform::String(L"Code"));
            VerifyText(L"Code", autoSuggestBox->TextMemberPath);
            autoSuggestBox->ClearValue(Asb::TextMemberPathProperty);
            VERIFY_ARE_EQUAL(0u, autoSuggestBox->TextMemberPath->Length());

            LOG_OUTPUT(L"PlaceholderText, which the TextBox part shows.");
            VERIFY_ARE_EQUAL(0u, autoSuggestBox->PlaceholderText->Length());
            autoSuggestBox->PlaceholderText = L"Search colors";
            VerifyText(L"Search colors", autoSuggestBox->GetValue(Asb::PlaceholderTextProperty));
            VerifyText(L"Search colors", textBox->PlaceholderText);
            autoSuggestBox->SetValue(Asb::PlaceholderTextProperty, ref new Platform::String(L"Search shapes"));
            VerifyText(L"Search shapes", autoSuggestBox->PlaceholderText);
            VerifyText(L"Search shapes", textBox->PlaceholderText);
            autoSuggestBox->ClearValue(Asb::PlaceholderTextProperty);
            VERIFY_ARE_EQUAL(0u, autoSuggestBox->PlaceholderText->Length());

            LOG_OUTPUT(L"Header and Description, which the TextBox part shows.");
            VERIFY_IS_NULL(autoSuggestBox->Header);
            VERIFY_IS_NULL(autoSuggestBox->GetValue(Asb::HeaderProperty));
            autoSuggestBox->Header = ref new Platform::String(L"Color");
            VerifyText(L"Color", autoSuggestBox->GetValue(Asb::HeaderProperty));
            VerifyText(L"Color", textBox->Header);
            autoSuggestBox->SetValue(Asb::HeaderProperty, ref new Platform::String(L"Shape"));
            VerifyText(L"Shape", autoSuggestBox->Header);
            autoSuggestBox->ClearValue(Asb::HeaderProperty);
            VERIFY_IS_NULL(autoSuggestBox->Header);
            VERIFY_IS_NULL(textBox->Header);

            VERIFY_IS_NULL(autoSuggestBox->Description);
            VERIFY_IS_NULL(autoSuggestBox->GetValue(Asb::DescriptionProperty));
            autoSuggestBox->Description = ref new Platform::String(L"Pick a color");
            VerifyText(L"Pick a color", autoSuggestBox->GetValue(Asb::DescriptionProperty));
            VerifyText(L"Pick a color", autoSuggestBox->Description);
            VerifyText(L"Pick a color", textBox->Description);
            autoSuggestBox->SetValue(Asb::DescriptionProperty, ref new Platform::String(L"Pick a shape"));
            VerifyText(L"Pick a shape", autoSuggestBox->Description);
            autoSuggestBox->ClearValue(Asb::DescriptionProperty);
            VERIFY_IS_NULL(autoSuggestBox->Description);
            VERIFY_IS_NULL(autoSuggestBox->GetValue(Asb::DescriptionProperty));

            LOG_OUTPUT(L"UpdateTextOnSelect and AutoMaximizeSuggestionArea default to true.");
            for (int i = 0; i < 2; ++i)
            {
                auto property = i == 0 ? Asb::UpdateTextOnSelectProperty : Asb::AutoMaximizeSuggestionAreaProperty;
                auto typedValue = [&]() { return i == 0 ? autoSuggestBox->UpdateTextOnSelect : autoSuggestBox->AutoMaximizeSuggestionArea; };
                VERIFY_IS_TRUE(typedValue());
                VERIFY_IS_TRUE(safe_cast<bool>(autoSuggestBox->GetValue(property)));
                if (i == 0)
                {
                    autoSuggestBox->UpdateTextOnSelect = false;
                }
                else
                {
                    autoSuggestBox->AutoMaximizeSuggestionArea = false;
                }
                VERIFY_IS_FALSE(safe_cast<bool>(autoSuggestBox->GetValue(property)));
                autoSuggestBox->ClearValue(property);
                VERIFY_IS_TRUE(typedValue());
                autoSuggestBox->SetValue(property, false);
                VERIFY_IS_FALSE(typedValue());
                autoSuggestBox->ClearValue(property);
                VERIFY_IS_TRUE(typedValue());
            }

            LOG_OUTPUT(L"QueryIcon.");
            VERIFY_IS_NULL(autoSuggestBox->QueryIcon);
            VERIFY_IS_NULL(autoSuggestBox->GetValue(Asb::QueryIconProperty));
            auto findIcon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Find);
            auto acceptIcon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Accept);
            autoSuggestBox->QueryIcon = findIcon;
            VERIFY_ARE_EQUAL(GetIdentity(findIcon), GetIdentity(autoSuggestBox->GetValue(Asb::QueryIconProperty)));
            autoSuggestBox->SetValue(Asb::QueryIconProperty, acceptIcon);
            VERIFY_ARE_EQUAL(GetIdentity(acceptIcon), GetIdentity(autoSuggestBox->QueryIcon));
            autoSuggestBox->ClearValue(Asb::QueryIconProperty);
            VERIFY_IS_NULL(autoSuggestBox->QueryIcon);

            LOG_OUTPUT(L"LightDismissOverlayMode defaults to Auto.");
            using OverlayMode = xaml_controls::LightDismissOverlayMode;
            auto overlayModeValue = [&]() { return safe_cast<OverlayMode>(autoSuggestBox->GetValue(Asb::LightDismissOverlayModeProperty)); };
            VerifyEnum(OverlayMode::Auto, autoSuggestBox->LightDismissOverlayMode);
            VerifyEnum(OverlayMode::Auto, overlayModeValue());
            autoSuggestBox->LightDismissOverlayMode = OverlayMode::On;
            VerifyEnum(OverlayMode::On, overlayModeValue());
            autoSuggestBox->SetValue(Asb::LightDismissOverlayModeProperty, OverlayMode::Off);
            VerifyEnum(OverlayMode::Off, autoSuggestBox->LightDismissOverlayMode);
            autoSuggestBox->ClearValue(Asb::LightDismissOverlayModeProperty);
            VerifyEnum(OverlayMode::Auto, autoSuggestBox->LightDismissOverlayMode);

            LOG_OUTPUT(L"MaxSuggestionListHeight: ClearValue restores the default that was read first.");
            const double defaultMaxHeight = autoSuggestBox->MaxSuggestionListHeight;
            VERIFY_ARE_EQUAL(defaultMaxHeight, safe_cast<double>(autoSuggestBox->GetValue(Asb::MaxSuggestionListHeightProperty)));
            VERIFY_ARE_NOT_EQUAL(123.0, defaultMaxHeight);
            VERIFY_ARE_NOT_EQUAL(456.0, defaultMaxHeight);
            autoSuggestBox->MaxSuggestionListHeight = 123.0;
            VERIFY_ARE_EQUAL(123.0, safe_cast<double>(autoSuggestBox->GetValue(Asb::MaxSuggestionListHeightProperty)));
            autoSuggestBox->SetValue(Asb::MaxSuggestionListHeightProperty, 456.0);
            VERIFY_ARE_EQUAL(456.0, autoSuggestBox->MaxSuggestionListHeight);
            autoSuggestBox->ClearValue(Asb::MaxSuggestionListHeightProperty);
            VERIFY_ARE_EQUAL(defaultMaxHeight, autoSuggestBox->MaxSuggestionListHeight);

            LOG_OUTPUT(L"TextBoxStyle comes from the default AutoSuggestBox style and is the TextBox part's Style.");
            defaultStyle = autoSuggestBox->TextBoxStyle;
            VERIFY_IS_NOT_NULL(defaultStyle);
            VERIFY_ARE_EQUAL(GetIdentity(defaultStyle), GetIdentity(autoSuggestBox->GetValue(Asb::TextBoxStyleProperty)));
            VERIFY_ARE_EQUAL(GetIdentity(defaultStyle), GetIdentity(textBox->Style));
            VERIFY_IS_NULL(textBox->Tag);

            typedStyle = CreateTextBoxStyle(defaultStyle, xaml::FrameworkElement::TagProperty, ref new Platform::String(L"typed style"));
            dependencyPropertyStyle = CreateTextBoxStyle(defaultStyle, xaml::FrameworkElement::TagProperty, ref new Platform::String(L"dependency property style"));
            autoSuggestBox->TextBoxStyle = typedStyle;
            VERIFY_ARE_EQUAL(GetIdentity(typedStyle), GetIdentity(autoSuggestBox->GetValue(Asb::TextBoxStyleProperty)));
            VERIFY_ARE_EQUAL(GetIdentity(typedStyle), GetIdentity(autoSuggestBox->TextBoxStyle));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The TextBox part uses the TextBoxStyle set through the typed setter, then the one set through SetValue.");
            VERIFY_ARE_EQUAL(GetIdentity(typedStyle), GetIdentity(textBox->Style));
            VerifyText(L"typed style", textBox->Tag);
            autoSuggestBox->SetValue(Asb::TextBoxStyleProperty, dependencyPropertyStyle);
            VERIFY_ARE_EQUAL(GetIdentity(dependencyPropertyStyle), GetIdentity(autoSuggestBox->TextBoxStyle));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(GetIdentity(dependencyPropertyStyle), GetIdentity(textBox->Style));
            VerifyText(L"dependency property style", textBox->Tag);
            autoSuggestBox->ClearValue(Asb::TextBoxStyleProperty);
            VERIFY_ARE_EQUAL(GetIdentity(defaultStyle), GetIdentity(autoSuggestBox->TextBoxStyle));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"ClearValue restores the default style on the TextBox part.");
            VERIFY_ARE_EQUAL(GetIdentity(defaultStyle), GetIdentity(textBox->Style));
            VERIFY_IS_NULL(textBox->Tag);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::LegacyTemplatePartsMirrorSuggestionListAbove()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_controls::ListView^ suggestionsList = nullptr;
        xaml_media::TranslateTransform^ upwardTransform = nullptr;
        auto suggestions = CreateStandardSuggestions();
        AsbHarness h;

        // In a root ScrollViewer that cannot scroll, Canvas.Top=12000 puts the AutoSuggestBox far below the bottom of any
        // monitor, so there is more room above it than below it and the list opens above it.
        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBox(LR"(
                <AutoSuggestBox x:Name="autoSuggestBox" Width="200" Canvas.Top="12000">
                    <AutoSuggestBox.Template>
                        <ControlTemplate TargetType="AutoSuggestBox">
                            <Grid x:Name="LayoutRoot">
                                <TextBox x:Name="TextBox" Style="{TemplateBinding TextBoxStyle}" Width="{TemplateBinding Width}" />
                                <Popup x:Name="SuggestionsPopup" ShouldConstrainToRootBounds="False">
                                    <Border x:Name="SuggestionsContainer" Background="White">
                                        <Border.RenderTransform><TranslateTransform x:Name="UpwardTransform" /></Border.RenderTransform>
                                        <ListView x:Name="SuggestionsList" ItemsSource="{TemplateBinding ItemsSource}" IsItemClickEnabled="True">
                                            <ListView.RenderTransform><ScaleTransform x:Name="ListItemOrderTransform" /></ListView.RenderTransform>
                                        </ListView>
                                    </Border>
                                </Popup>
                            </Grid>
                        </ControlTemplate>
                    </AutoSuggestBox.Template>
                </AutoSuggestBox>)", suggestions, true /*inRootScrollViewer*/);
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            suggestionsList = GetSuggestionsList(popup);
            VERIFY_IS_NOT_NULL(suggestionsList);
            upwardTransform = dynamic_cast<xaml_media::TranslateTransform^>(safe_cast<xaml::UIElement^>(popup->Child)->RenderTransform);
            VERIFY_IS_NOT_NULL(upwardTransform);
            h.AttachPopup(popup);
        });
        h.SetListOpen(autoSuggestBox, true);

        RunOnUIThread([&]()
        {
            auto container = safe_cast<xaml::FrameworkElement^>(popup->Child);
            auto textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            auto contentElement = TreeHelper::GetVisualChildByName(textBox, L"ContentElement");
            VERIFY_IS_NOT_NULL(contentElement);
            VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_IS_TRUE(popup->IsOpen);

            LOG_OUTPUT(L"The items keep their order (the list is mirrored, not reversed).");
            VerifyListItems(suggestions, suggestionsList);

            LOG_OUTPUT(L"UpwardTransform puts the container's bottom at the top of the TextBox text area; the Popup offsets stay 0.");
            const double contentElementTop = contentElement->TransformToVisual(autoSuggestBox)->TransformPoint(wf::Point(0, 0)).Y;
            const double containerHeight = container->ActualHeight;
            LOG_OUTPUT(L"ContentElement top=%f, container height=%f, UpwardTransform=(%f, %f).", contentElementTop, containerHeight, upwardTransform->X, upwardTransform->Y);
            VERIFY_IS_TRUE(containerHeight > 0);
            VERIFY_IS_TRUE(AreClose(contentElementTop - containerHeight, upwardTransform->Y));
            VERIFY_IS_TRUE(upwardTransform->Y < 0);
            VERIFY_ARE_EQUAL(0.0, upwardTransform->X);
            VERIFY_ARE_EQUAL(0.0, popup->HorizontalOffset);
            VERIFY_ARE_EQUAL(0.0, popup->VerticalOffset);

            LOG_OUTPUT(L"The list and every realized item are mirrored vertically around their centers.");
            VerifyVerticallyMirrored(suggestionsList);
            unsigned int realizedItemCount = 0;
            for (unsigned int i = 0; i < suggestionsList->Items->Size; ++i)
            {
                auto itemContainer = dynamic_cast<xaml::UIElement^>(suggestionsList->ContainerFromIndex(i));
                if (itemContainer != nullptr)
                {
                    ++realizedItemCount;
                    VerifyVerticallyMirrored(itemContainer);
                    VERIFY_ARE_EQUAL(0.5f, itemContainer->RenderTransformOrigin.X);
                    VERIFY_ARE_EQUAL(0.5f, itemContainer->RenderTransformOrigin.Y);
                }
            }
            VERIFY_IS_TRUE(realizedItemCount > 0);
            VERIFY_ARE_EQUAL(-1, suggestionsList->SelectedIndex);
        });

        LOG_OUTPUT(L"With the list mirrored above the TextBox, Up highlights the first suggestion.");
        TestServices::KeyboardHelper->Up();
        h.suggestionChosen->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, suggestionsList->SelectedIndex);
            VERIFY_ARE_EQUAL(1, h.log->suggestionChosenCount);
            VerifyText(suggestions->GetAt(0), h.log->lastChosenItem);
            VerifyText(suggestions->GetAt(0), GetTextBoxPart(autoSuggestBox)->Text);
            VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
        });

        TestServices::KeyboardHelper->Escape();
        h.popupClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_ARE_EQUAL(0, h.log->querySubmittedCount);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::TextBoxStyleWithoutContentElementPlacesSuggestionsBelowTextBox()
    {
        TestCleanupWrapper cleanup;

        const double listTopMargin = 7;
        Asb^ autoSuggestBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        AsbHarness h;

        // Canvas.Top=-2000 leaves more room below the AutoSuggestBox than above it, so the list opens below it. The
        // TextBox is not a tab stop, so opening the list does not focus a TextBox that has no text view.
        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBox(LR"(
                <Canvas.Resources>
                    <Style x:Key="noContentElementStyle" TargetType="TextBox">
                        <Setter Property="IsTabStop" Value="False" />
                        <Setter Property="Template">
                            <Setter.Value>
                                <ControlTemplate TargetType="TextBox"><Border Height="40" Background="Gray" /></ControlTemplate>
                            </Setter.Value>
                        </Setter>
                    </Style>
                </Canvas.Resources>
                <AutoSuggestBox x:Name="autoSuggestBox" Width="200" Canvas.Top="-2000" TextBoxStyle="{StaticResource noContentElementStyle}" />)",
                CreateStandardSuggestions());
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            LOG_OUTPUT(L"Precondition: the TextBox template has no ContentElement.");
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(textBox, L"ContentElement"));
            VERIFY_IS_TRUE(textBox->ActualHeight > 0);

            popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            auto suggestionsList = GetSuggestionsList(popup);
            VERIFY_IS_NOT_NULL(suggestionsList);
            // A top-only margin makes the margin compensation observable.
            suggestionsList->Margin = xaml::ThicknessHelper::FromLengths(0, listTopMargin, 0, 0);
            h.AttachPopup(popup);
        });
        h.SetListOpen(autoSuggestBox, true);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_IS_TRUE(popup->IsOpen);

            const double textBoxTop = textBox->TransformToVisual(autoSuggestBox)->TransformPoint(wf::Point(0, 0)).Y;
            const double expectedVerticalOffset = textBoxTop + textBox->ActualHeight - listTopMargin;
            LOG_OUTPUT(L"The list starts at the TextBox's bottom edge less its top margin: expected VerticalOffset %f, actual %f.",
                expectedVerticalOffset, popup->VerticalOffset);
            VERIFY_IS_TRUE(AreClose(expectedVerticalOffset, popup->VerticalOffset));
            VERIFY_ARE_EQUAL(0.0, popup->HorizontalOffset);
            auto container = safe_cast<xaml::FrameworkElement^>(popup->Child);
            VERIFY_ARE_EQUAL(0.0, container->Margin.Right);
            VERIFY_ARE_EQUAL(autoSuggestBox->ActualWidth, container->Width);
        });
        h.SetListOpen(autoSuggestBox, false);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_IS_FALSE(popup->IsOpen);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::SuggestionTextComesFromTextMemberPathOrToString()
    {
        TestCleanupWrapper cleanup;

        using AutoSuggestBoxCoverageIntegrationTestsTypes::AsbCovSuggestionItem;

        Asb^ autoSuggestBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        wf::Uri^ link = nullptr;
        wf::Uri^ alias = nullptr;
        AsbCovSuggestionItem^ customItem = nullptr;
        wf::Uri^ uriItem = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            link = ref new wf::Uri(L"http://contoso.com/link");
            alias = ref new wf::Uri(L"http://contoso.com/alias");
            customItem = ref new AsbCovSuggestionItem(link, alias, L"custom item representation");
            uriItem = ref new wf::Uri(L"http://contoso.com/uri-item");
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            items->Append(customItem);
            items->Append(uriItem);
            autoSuggestBox = HostAtTop(ref new Asb(), items, 300);
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            auto popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            h.AttachPopup(popup);
            autoSuggestBox->Focus(xaml::FocusState::Keyboard);
        });
        h.gotFocus->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        const uintptr_t customItemIdentity = GetIdentity(customItem);
        const uintptr_t uriItemIdentity = GetIdentity(uriItem);
        Platform::String^ uriItemText = uriItem->ToString();
        int expectedChosenCount = 0;

        // Types one character, keyboards onto both suggestions (in whichever order the list shows them), checks the
        // text produced for each, then closes the list with Escape.
        auto typeAndChooseBothSuggestions = [&](Platform::String^ typedCharacter, Platform::String^ expectedTypedText, Platform::String^ expectedCustomItemText)
        {
            h.TypeAndWaitForList(typedCharacter);
            RunOnUIThread([&]()
            {
                VerifyText(expectedTypedText, autoSuggestBox->Text);
                VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
            });

            bool sawCustomItem = false;
            bool sawUriItem = false;
            for (int step = 0; step < 2; ++step)
            {
                h.DownAndWaitForChosen();
                ++expectedChosenCount;

                RunOnUIThread([&]()
                {
                    VERIFY_ARE_EQUAL(expectedChosenCount, h.log->suggestionChosenCount);
                    const uintptr_t chosenIdentity = GetIdentity(h.log->lastChosenItem);
                    VERIFY_IS_TRUE(chosenIdentity == customItemIdentity || chosenIdentity == uriItemIdentity);
                    const bool isCustomItem = chosenIdentity == customItemIdentity;
                    (isCustomItem ? sawCustomItem : sawUriItem) = true;
                    Platform::String^ expectedText = isCustomItem ? expectedCustomItemText : uriItemText;
                    VerifyText(expectedText, textBox->Text);
                    VerifyText(expectedText, autoSuggestBox->Text);
                    VerifyEnum(Reason::SuggestionChosen, h.log->lastTextChangeReason);
                });
            }
            VERIFY_IS_TRUE(sawCustomItem);
            VERIFY_IS_TRUE(sawUriItem);

            h.EscapeAndWaitForClose();
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
                VerifyText(expectedTypedText, autoSuggestBox->Text);
            });
        };

        LOG_OUTPUT(L"Without TextMemberPath: the custom item's string representation and the Uri's ToString().");
        typeAndChooseBothSuggestions(L"a", L"a", L"custom item representation");

        LOG_OUTPUT(L"TextMemberPath=Link: the custom item's Link member; the Uri item has no members and keeps its ToString().");
        RunOnUIThread([&]() { autoSuggestBox->TextMemberPath = L"Link"; });
        typeAndChooseBothSuggestions(L"b", L"ab", link->ToString());

        LOG_OUTPUT(L"Changing TextMemberPath to Alias takes effect for the next selection.");
        RunOnUIThread([&]() { autoSuggestBox->TextMemberPath = L"Alias"; });
        typeAndChooseBothSuggestions(L"c", L"abc", alias->ToString());

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(6, h.log->suggestionChosenCount);
            VERIFY_ARE_EQUAL(0, h.log->querySubmittedCount);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::SuggestionListConsumesKeysFromNonItemFocus()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ListView^ suggestionsList = nullptr;
        xaml_controls::ContentControl^ listHeader = nullptr;
        auto suggestions = CreateStandardSuggestions();
        auto keyDownLog = std::make_shared<KeyDownLog>();
        AsbHarness h;
        auto keyDownRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyDownEvent);

        RunOnUIThread([&]()
        {
            autoSuggestBox = HostAtTop(ref new Asb(), suggestions);
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            auto popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            suggestionsList = GetSuggestionsList(popup);
            VERIFY_IS_NOT_NULL(suggestionsList);
            h.AttachPopup(popup);

            // A focusable element inside the suggestion list that is not an item.
            listHeader = ref new xaml_controls::ContentControl();
            listHeader->Content = ref new Platform::String(L"Suggestions");
            listHeader->IsTabStop = true;
            suggestionsList->Header = listHeader;

            // Observes every key that reaches the suggestion list, including handled ones. The observer is on the list
            // itself because Enter closes the popup while the event is being handled, so it never bubbles past the list.
            keyDownRegistration.Attach(
                suggestionsList,
                ref new xaml_input::KeyEventHandler([keyDownLog](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
                {
                    keyDownLog->keys.push_back(args->Key);
                    keyDownLog->handled.push_back(args->Handled);
                }));

            autoSuggestBox->Focus(xaml::FocusState::Keyboard);
        });
        h.gotFocus->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        h.TypeAndWaitForList(L"r");

        LOG_OUTPUT(L"Gamepad Down highlights the first suggestion and moves focus into the list.");
        TestServices::KeyboardHelper->GamepadDpadDown();
        h.suggestionChosen->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        Platform::String^ firstSuggestion = suggestions->GetAt(0);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Precondition: the list opened below the TextBox, so gamepad Down highlighted the first suggestion.");
            VERIFY_ARE_EQUAL(0, suggestionsList->SelectedIndex);
            VerifyText(firstSuggestion, textBox->Text);
            VERIFY_IS_TRUE(listHeader->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(GetIdentity(listHeader), GetIdentity(xaml_input::FocusManager::GetFocusedElement(autoSuggestBox->XamlRoot)));
            VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
            keyDownLog->keys.clear();
            keyDownLog->handled.clear();
        });

        for (const auto key : { wsy::VirtualKey::Left, wsy::VirtualKey::Right })
        {
            LOG_OUTPUT(L"A horizontal key pressed on the list header is handled by the suggestion list and focus stays.");
            if (key == wsy::VirtualKey::Left)
            {
                TestServices::KeyboardHelper->Left();
            }
            else
            {
                TestServices::KeyboardHelper->Right();
            }
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(keyDownLog->keys.size()));
                if (keyDownLog->keys.size() == 1 && keyDownLog->handled.size() == 1)
                {
                    VerifyEnum(key, keyDownLog->keys[0]);
                    VERIFY_IS_TRUE(keyDownLog->handled[0]);
                }
                VERIFY_ARE_EQUAL(GetIdentity(listHeader), GetIdentity(xaml_input::FocusManager::GetFocusedElement(autoSuggestBox->XamlRoot)));
                VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
                VERIFY_ARE_EQUAL(0, suggestionsList->SelectedIndex);
                VerifyText(firstSuggestion, textBox->Text);
                VERIFY_ARE_EQUAL(0, h.log->querySubmittedCount);
                keyDownLog->keys.clear();
                keyDownLog->handled.clear();
            });
        }

        LOG_OUTPUT(L"Enter pressed on the list header submits the highlighted suggestion once and closes the list.");
        TestServices::KeyboardHelper->Enter();
        h.querySubmitted->WaitForDefault();
        h.popupClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, h.log->querySubmittedCount);
            VerifyText(firstSuggestion, h.log->lastQueryText);
            VerifyText(firstSuggestion, h.log->lastChosenSuggestion);
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_ARE_EQUAL(1, h.log->suggestionChosenCount);
            VerifyText(firstSuggestion, autoSuggestBox->Text);

            VERIFY_IS_TRUE(keyDownLog->keys.size() >= 1);
            if (keyDownLog->keys.size() >= 1 && keyDownLog->handled.size() >= 1)
            {
                VerifyEnum(wsy::VirtualKey::Enter, keyDownLog->keys[0]);
                VERIFY_IS_TRUE(keyDownLog->handled[0]);
            }
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::LightDismissOverlayInHostPopupIsAddedToLayoutRootWhileListOpen()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ root = nullptr;
        Asb^ autoSuggestBox = nullptr;
        xaml_primitives::Popup^ hostPopup = nullptr;
        xaml_controls::Grid^ layoutRoot = nullptr;
        unsigned int layoutRootChildCount = 0;
        AsbHarness h;
        AsbHarness host;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            autoSuggestBox = ref new Asb();
            autoSuggestBox->Width = 200;
            autoSuggestBox->LightDismissOverlayMode = xaml_controls::LightDismissOverlayMode::On;
            autoSuggestBox->ItemsSource = CreateStandardSuggestions();

            hostPopup = ref new xaml_primitives::Popup();
            hostPopup->XamlRoot = root->XamlRoot;
            hostPopup->Child = autoSuggestBox;
            host.AttachPopup(hostPopup);
            hostPopup->IsOpen = true;
        });
        host.popupOpened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto closeHostPopup = RunOnUIThreadOnExit([hostPopup]()
        {
            if (hostPopup != nullptr)
            {
                hostPopup->IsOpen = false;
            }
        });
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(xaml_media::VisualTreeHelper::GetParent(autoSuggestBox));
            layoutRoot = dynamic_cast<xaml_controls::Grid^>(xaml_media::VisualTreeHelper::GetChild(autoSuggestBox, 0));
            VERIFY_IS_NOT_NULL(layoutRoot);
            layoutRootChildCount = layoutRoot->Children->Size;
            VERIFY_IS_TRUE(layoutRootChildCount > 0);
            VERIFY_IS_NULL(dynamic_cast<xaml_shapes::Rectangle^>(layoutRoot->Children->GetAt(0)));

            auto suggestionsPopup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(suggestionsPopup);
            h.AttachPopup(suggestionsPopup);
        });

        for (int cycle = 1; cycle <= 2; ++cycle)
        {
            LOG_OUTPUT(L"Cycle %d: opening the list inserts the themed overlay as LayoutRoot's first child; closing removes it.", cycle);
            h.SetListOpen(autoSuggestBox, true);
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
                VERIFY_IS_TRUE(hostPopup->IsOpen);
                VERIFY_ARE_EQUAL(layoutRootChildCount + 1, layoutRoot->Children->Size);

                auto overlay = dynamic_cast<xaml_shapes::Rectangle^>(layoutRoot->Children->GetAt(0));
                VERIFY_IS_NOT_NULL(overlay);
                if (overlay != nullptr)
                {
                    auto expectedBrush = xaml::Application::Current->Resources->Lookup(L"AutoSuggestBoxLightDismissOverlayBackground");
                    VERIFY_IS_NOT_NULL(expectedBrush);
                    VERIFY_ARE_EQUAL(GetIdentity(expectedBrush), GetIdentity(overlay->Fill));
                    VERIFY_IS_FALSE(overlay->IsHitTestVisible);
                }
            });

            h.SetListOpen(autoSuggestBox, false);
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
                VERIFY_IS_TRUE(hostPopup->IsOpen);
                VERIFY_ARE_EQUAL(layoutRootChildCount, layoutRoot->Children->Size);
                VERIFY_IS_NULL(dynamic_cast<xaml_shapes::Rectangle^>(layoutRoot->Children->GetAt(0)));
            });
        }

        RunOnUIThread([&]() { hostPopup->IsOpen = false; });
        host.popupClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(hostPopup->IsOpen);
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_ARE_EQUAL(layoutRootChildCount, layoutRoot->Children->Size);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::TypingAfterKeyboardSelectionClearsHighlightedSuggestion()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ListView^ suggestionsList = nullptr;
        Platform::String^ highlightedSuggestion = nullptr;
        Platform::String^ typedText = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = HostAtTop(ref new Asb(), CreateStandardSuggestions());
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            auto popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            suggestionsList = GetSuggestionsList(popup);
            VERIFY_IS_NOT_NULL(suggestionsList);
            h.AttachPopup(popup);
            autoSuggestBox->Focus(xaml::FocusState::Keyboard);
        });
        h.gotFocus->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        h.TypeAndWaitForList(L"r");

        LOG_OUTPUT(L"Down highlights a suggestion and puts its text into the TextBox.");
        h.DownAndWaitForChosen();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, h.log->suggestionChosenCount);
            highlightedSuggestion = AsString(h.log->lastChosenItem);
            VERIFY_IS_NOT_NULL(highlightedSuggestion);
            VERIFY_ARE_EQUAL(0, suggestionsList->SelectedIndex);
            VerifyText(highlightedSuggestion, textBox->Text);
            VerifyText(highlightedSuggestion, autoSuggestBox->Text);
        });

        LOG_OUTPUT(L"Typing a character clears the highlighted suggestion without choosing another one.");
        h.textChanged->Reset();
        TestServices::KeyboardHelper->PressKeySequence(L"z");
        h.textChanged->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            typedText = highlightedSuggestion + ref new Platform::String(L"z");
            VERIFY_ARE_EQUAL(-1, suggestionsList->SelectedIndex);
            VERIFY_IS_NULL(suggestionsList->SelectedItem);
            VerifyText(typedText, textBox->Text);
            VerifyText(typedText, autoSuggestBox->Text);
            VerifyEnum(Reason::UserInput, h.log->lastTextChangeReason);
            VERIFY_ARE_EQUAL(1, h.log->suggestionChosenCount);
            VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
        });

        LOG_OUTPUT(L"The next Down starts from the TextBox again and highlights the same suggestion as the first Down.");
        h.DownAndWaitForChosen();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, h.log->suggestionChosenCount);
            VerifyText(highlightedSuggestion, h.log->lastChosenItem);
            VERIFY_ARE_EQUAL(0, suggestionsList->SelectedIndex);
            VerifyText(highlightedSuggestion, textBox->Text);
        });

        LOG_OUTPUT(L"Escape restores the text the user typed.");
        h.EscapeAndWaitForClose();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VerifyText(typedText, autoSuggestBox->Text);
            VERIFY_ARE_EQUAL(0, h.log->querySubmittedCount);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::TemplateWithoutTextBoxPartStillOpensSuggestionList()
    {
        TestCleanupWrapper cleanup;

        // Here the list is only opened and closed programmatically. The tests below submit a query and press keys without a
        // TextBox part, and close the list without a SuggestionsList part.
        Asb^ autoSuggestBox = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_controls::ListView^ suggestionsList = nullptr;
        auto suggestions = CreateStandardSuggestions();
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBox(LR"(
                <AutoSuggestBox x:Name="autoSuggestBox" Width="200" Canvas.Top="20">
                    <AutoSuggestBox.Template>
                        <ControlTemplate TargetType="AutoSuggestBox">
                            <Grid x:Name="LayoutRoot" Height="32">
                                <Popup x:Name="SuggestionsPopup" ShouldConstrainToRootBounds="False">
                                    <Border x:Name="SuggestionsContainer" Background="White"><ListView x:Name="SuggestionsList" IsItemClickEnabled="True" /></Border>
                                </Popup>
                            </Grid>
                        </ControlTemplate>
                    </AutoSuggestBox.Template>
                </AutoSuggestBox>)", suggestions);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(GetTextBoxPart(autoSuggestBox));
            popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            suggestionsList = GetSuggestionsList(popup);
            VERIFY_IS_NOT_NULL(suggestionsList);
            VERIFY_IS_FALSE(popup->IsOpen);
            h.AttachPopup(popup);
        });
        h.SetListOpen(autoSuggestBox, true);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_IS_TRUE(popup->IsOpen);

            LOG_OUTPUT(L"The list shows every suggestion in order and is as wide as the AutoSuggestBox.");
            VerifyListItems(suggestions, suggestionsList);
            auto container = safe_cast<xaml::FrameworkElement^>(popup->Child);
            VERIFY_ARE_EQUAL(200.0, autoSuggestBox->ActualWidth);
            VERIFY_ARE_EQUAL(autoSuggestBox->ActualWidth, container->Width);
            VERIFY_ARE_EQUAL(-1, suggestionsList->SelectedIndex);
        });
        h.SetListOpen(autoSuggestBox, false);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_IS_FALSE(popup->IsOpen);
            VERIFY_ARE_EQUAL(-1, suggestionsList->SelectedIndex);
            VERIFY_ARE_EQUAL(suggestions->Size, suggestionsList->Items->Size);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::SearchButtonSubmitsQueryWithoutSuggestionsListPart()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        xaml::FrameworkElement^ queryButton = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBoxWithTemplate(LR"(<TextBox x:Name="TextBox" Style="{TemplateBinding TextBoxStyle}" />)", nullptr);
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            queryButton = TreeHelper::GetVisualChildByName(autoSuggestBox, L"QueryButton");
            VERIFY_IS_NOT_NULL(queryButton);
        });

        TestServices::InputHelper->Tap(queryButton);
        h.querySubmitted->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, h.log->querySubmittedCount);
            VerifyText(L"Rome", h.log->lastQueryText);
            VERIFY_IS_NULL(h.log->lastChosenSuggestion);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::SuggestionListClosesWithoutSuggestionsListPart()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        auto suggestions = CreateStandardSuggestions();
        AsbHarness h;

        // The app's list has a name of its own and gets the suggestions from the template.
        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBoxWithTemplate(LR"(
                <TextBox x:Name="TextBox" />
                <Popup x:Name="SuggestionsPopup" ShouldConstrainToRootBounds="False">
                    <Border x:Name="SuggestionsContainer" Background="White"><ListView x:Name="AppList" ItemsSource="{TemplateBinding ItemsSource}" /></Border>
                </Popup>)", suggestions);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            h.AttachPopup(popup);
        });
        h.SetListOpen(autoSuggestBox, true);
        RunOnUIThread([&]() { VerifyListItems(suggestions, GetSuggestionsList(popup)); });

        h.SetListOpen(autoSuggestBox, false);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_IS_FALSE(popup->IsOpen);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::InvokeSubmitsOwnTextWithoutTextBoxPart()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBoxWithoutTextBoxPart();
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(autoSuggestBox);
            VERIFY_IS_NOT_NULL(peer);
            auto invokeProvider = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            VERIFY_IS_NOT_NULL(invokeProvider);
            invokeProvider->Invoke();

            VERIFY_ARE_EQUAL(1, h.log->querySubmittedCount);
            VerifyText(L"Rome", h.log->lastQueryText);
            VERIFY_IS_NULL(h.log->lastChosenSuggestion);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::EscapeClosesSuggestionListWithoutTextBoxPart()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        AsbHarness h;

        RunOnUIThread([&]() { autoSuggestBox = LoadAutoSuggestBoxWithoutTextBoxPart(); });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            auto popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            h.AttachPopup(popup);
        });
        h.SetListOpen(autoSuggestBox, true);
        RunOnUIThread([&]() { VerifyFocused(autoSuggestBox, L"AppTextBox"); });

        TestServices::KeyboardHelper->Escape();
        h.popupClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VerifyFocused(autoSuggestBox, L"AppTextBox");
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::EscapeInSuggestionListClosesItWithoutTextBoxPart()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBoxWithoutTextBoxPart();
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);
        OpenListAndFocusFirstSuggestion(autoSuggestBox, h);

        TestServices::KeyboardHelper->Escape();
        h.popupClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(autoSuggestBox->IsSuggestionListOpen);
            VERIFY_ARE_EQUAL(0, h.log->querySubmittedCount);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::UpAtFirstSuggestionClearsSelectionWithoutTextBoxPart()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBoxWithoutTextBoxPart();
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);
        auto suggestionsList = OpenListAndFocusFirstSuggestion(autoSuggestBox, h);

        TestServices::KeyboardHelper->GamepadDpadUp();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(-1, suggestionsList->SelectedIndex);
            VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::GamepadChoosesSuggestionWithoutSuggestionsPopupPart()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        AsbHarness h;

        // The app's popup has a name of its own, so nothing opens it, and no suggestion has a container to focus.
        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBoxWithTemplate(LR"(
                <TextBox x:Name="TextBox" />
                <Popup x:Name="AppPopup">
                    <Border x:Name="SuggestionsContainer"><ListView x:Name="SuggestionsList" /></Border>
                </Popup>)", CreateStandardSuggestions());
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]() { VERIFY_IS_TRUE(TrySetIsSuggestionListOpen(autoSuggestBox, true)); });
        h.gotFocus->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        TestServices::KeyboardHelper->GamepadDpadDown();
        h.suggestionChosen->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, h.log->suggestionChosenCount);
            VerifyText(L"Red", h.log->lastChosenItem);
            VerifyText(L"Red", GetTextBoxPart(autoSuggestBox)->Text);
            VerifyFocused(autoSuggestBox, L"TextBox");
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::SuggestionIsChosenAfterInvokeWithoutTextBoxAndPopupParts()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = LoadAutoSuggestBoxWithTemplate(LR"(<ListView x:Name="SuggestionsList" />)", CreateStandardSuggestions());
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(autoSuggestBox);
            VERIFY_IS_NOT_NULL(peer);
            auto invokeProvider = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            VERIFY_IS_NOT_NULL(invokeProvider);

            auto suggestionsList = dynamic_cast<xaml_controls::ListView^>(TreeHelper::GetVisualChildByName(autoSuggestBox, L"SuggestionsList"));
            VERIFY_IS_NOT_NULL(suggestionsList);
            autoSuggestBox->QuerySubmitted += ref new wf::TypedEventHandler<Asb^, xaml_controls::AutoSuggestBoxQuerySubmittedEventArgs^>(
                [suggestionsList](Asb^, xaml_controls::AutoSuggestBoxQuerySubmittedEventArgs^)
                {
                    suggestionsList->SelectedIndex = 0;
                });

            invokeProvider->Invoke();
            VERIFY_ARE_EQUAL(1, h.log->querySubmittedCount);
            VERIFY_ARE_EQUAL(0, suggestionsList->SelectedIndex);
            VERIFY_ARE_EQUAL(0, h.log->suggestionChosenCount, L"A selection made in QuerySubmitted is still ignored.");

            suggestionsList->SelectedIndex = 1;

            VERIFY_ARE_EQUAL(1, h.log->suggestionChosenCount, L"A selection after Invoke still raises SuggestionChosen.");
            VerifyText(L"Green", h.log->lastChosenItem);
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::TemplateReplacedWhileTextBoxGetsItsTextIsKept()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        AsbHarness h;
        auto hook = ref new AutoSuggestBoxCoverageIntegrationTestsTypes::AsbCovElementHook();
        auto replaced = std::make_shared<bool>(false);
        auto removeHook = RunOnUIThreadOnExit([hook]()
        {
            hook->onElement = nullptr;
            xaml::Application::Current->Resources->Remove(L"AsbCovElementHook");
        });

        RunOnUIThread([&]()
        {
            xaml::Application::Current->Resources->Insert(L"AsbCovElementHook", hook);
            autoSuggestBox = LoadAutoSuggestBoxWithTemplate(LR"(
                <TextBox x:Name="TextBox" Tag="{Binding RelativeSource={RelativeSource Self}, Converter={StaticResource AsbCovElementHook}}" />)", nullptr);
            h.Attach(autoSuggestBox);

            auto replacement = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                LR"(<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='AutoSuggestBox'>
                        <Grid x:Name='LayoutRoot'><Border x:Name='Replacement' /></Grid>
                    </ControlTemplate>)"));

            // The app's handler sets another template when AutoSuggestBox copies its Text into the new TextBox.
            Asb^ asb = autoSuggestBox;
            hook->onElement = [asb, replacement, replaced](Platform::Object^ element)
            {
                auto textBox = safe_cast<xaml_controls::TextBox^>(element);
                textBox->BeforeTextChanging += ref new wf::TypedEventHandler<xaml_controls::TextBox^, xaml_controls::TextBoxBeforeTextChangingEventArgs^>(
                    [asb, replacement, replaced](xaml_controls::TextBox^, xaml_controls::TextBoxBeforeTextChangingEventArgs^)
                    {
                        if (!*replaced)
                        {
                            *replaced = true;
                            asb->Template = replacement;
                            asb->ApplyTemplate();
                        }
                    });
            };
            autoSuggestBox->ApplyTemplate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(*replaced);
            VERIFY_IS_NOT_NULL(TreeHelper::GetVisualChildByName(autoSuggestBox, L"Replacement"));
            VERIFY_IS_NULL(GetTextBoxPart(autoSuggestBox));

            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(autoSuggestBox);
            VERIFY_IS_NOT_NULL(peer);
            auto invokeProvider = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            VERIFY_IS_NOT_NULL(invokeProvider);
            invokeProvider->Invoke();

            VERIFY_ARE_EQUAL(1, h.log->querySubmittedCount);
            VerifyText(L"Rome", h.log->lastQueryText);
        });

        // 2. Replacing the template when OnApplyTemplate sets SuggestionsList.ItemsSource must not crash.
        auto replacedOnItemsSource = std::make_shared<bool>(false);
        Asb^ listAsb = nullptr;
        RunOnUIThread([&]()
        {
            listAsb = LoadAutoSuggestBoxWithTemplate(LR"(
                <ListView x:Name="SuggestionsList" Tag="{Binding RelativeSource={RelativeSource Self}, Converter={StaticResource AsbCovElementHook}}" />)",
                CreateStandardSuggestions());

            auto replacement = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                LR"(<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='AutoSuggestBox'>
                        <Grid x:Name='LayoutRoot'><Border x:Name='ReplacementOnItemsSource' /></Grid>
                    </ControlTemplate>)"));

            Asb^ asb = listAsb;
            hook->onElement = [asb, replacement, replacedOnItemsSource](Platform::Object^ element)
            {
                auto list = safe_cast<xaml_controls::ListView^>(element);
                list->RegisterPropertyChangedCallback(xaml_controls::ItemsControl::ItemsSourceProperty,
                    ref new xaml::DependencyPropertyChangedCallback([asb, replacement, replacedOnItemsSource](xaml::DependencyObject^, xaml::DependencyProperty^)
                    {
                        if (!*replacedOnItemsSource)
                        {
                            *replacedOnItemsSource = true;
                            asb->Template = replacement;
                            asb->ApplyTemplate();
                        }
                    }));
            };
            listAsb->ApplyTemplate();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(*replacedOnItemsSource);
            VERIFY_IS_NOT_NULL(TreeHelper::GetVisualChildByName(listAsb, L"ReplacementOnItemsSource"));
        });

        // 3. Replacing the template during UpdateSuggestionListPosition's UpdateLayout (Above position)
        // exercises both the UpdateSuggestionListPosition guard and re-templating an already-templated AutoSuggestBox.
        auto replacedDuringAboveLayout = std::make_shared<bool>(false);
        Asb^ aboveAsb = nullptr;
        RunOnUIThread([&]()
        {
            aboveAsb = LoadAutoSuggestBoxAbove(CreateStandardSuggestions());
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeAboveSuggestionList = CloseSuggestionListOnExit(aboveAsb);
        RunOnUIThread([&]()
        {
            auto replacement = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                LR"(<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='AutoSuggestBox'>
                        <Grid x:Name='LayoutRoot'><Border x:Name='ReplacementAbove' /></Grid>
                    </ControlTemplate>)"));
            auto popup = GetSuggestionsPopup(aboveAsb);
            VERIFY_IS_NOT_NULL(popup);
            auto container = safe_cast<xaml::FrameworkElement^>(popup->Child);
            VERIFY_IS_NOT_NULL(container);
            Asb^ asb = aboveAsb;
            container->SizeChanged += ref new xaml::SizeChangedEventHandler(
                [asb, replacement, replacedDuringAboveLayout](Platform::Object^, xaml::SizeChangedEventArgs^)
                {
                    if (!*replacedDuringAboveLayout)
                    {
                        *replacedDuringAboveLayout = true;
                        asb->Template = replacement;
                        asb->ApplyTemplate();
                    }
                });
            aboveAsb->IsSuggestionListOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(*replacedDuringAboveLayout);
            VERIFY_IS_NOT_NULL(TreeHelper::GetVisualChildByName(aboveAsb, L"ReplacementAbove"));
        });
    }

    void AutoSuggestBoxCoverageIntegrationTests::TextChangedArgsCheckCurrentTracksLatestChange()
    {
        TestCleanupWrapper cleanup;

        struct TextChangedLog
        {
            std::vector<xaml_controls::AutoSuggestBoxTextChangedEventArgs^> args;
            std::vector<bool> currentInHandler;
            std::vector<Reason> reasons;
        };

        Asb^ autoSuggestBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        auto log = std::make_shared<TextChangedLog>();
        auto textChangedEvent = std::make_shared<Event>();
        AsbHarness h;
        auto textChangedRegistration = CreateSafeEventRegistration(Asb, TextChanged);

        // The args are XAML objects; release them on the UI thread even if the test fails early.
        auto releaseArgs = RunOnUIThreadOnExit([log]() { log->args.clear(); });

        RunOnUIThread([&]()
        {
            autoSuggestBox = HostAtTop(ref new Asb());
            h.Attach(autoSuggestBox);
            textChangedRegistration.Attach(
                autoSuggestBox,
                ref new wf::TypedEventHandler<Asb^, xaml_controls::AutoSuggestBoxTextChangedEventArgs^>(
                    [log, textChangedEvent](Asb^, xaml_controls::AutoSuggestBoxTextChangedEventArgs^ args)
                    {
                        log->args.push_back(args);
                        log->currentInHandler.push_back(args->CheckCurrent());
                        log->reasons.push_back(args->Reason);
                        textChangedEvent->Set();
                    }));
        });
        TestServices::WindowHelper->WaitForIdle();

        // UI thread. Only the latest args are current, inside and after their handler; every earlier args is stale.
        auto verifyOnlyLatestIsCurrent = [&](unsigned int expectedCount, Reason expectedReason)
        {
            VERIFY_ARE_EQUAL(expectedCount, static_cast<unsigned int>(log->args.size()));
            if (log->args.size() == expectedCount)
            {
                VERIFY_IS_TRUE(log->currentInHandler[expectedCount - 1]);
                VERIFY_IS_TRUE(log->args[expectedCount - 1]->CheckCurrent());
                for (unsigned int i = 0; i + 1 < expectedCount; ++i)
                {
                    VERIFY_IS_FALSE(log->args[i]->CheckCurrent());
                }
                VerifyEnum(expectedReason, log->reasons[expectedCount - 1]);
            }
        };

        LOG_OUTPUT(L"Args that no AutoSuggestBox raised are never current; the args of the only change are.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE((ref new xaml_controls::AutoSuggestBoxTextChangedEventArgs())->CheckCurrent());
            autoSuggestBox->Text = L"a";
        });
        textChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            verifyOnlyLatestIsCurrent(1, Reason::ProgrammaticChange);
            textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            autoSuggestBox->Focus(xaml::FocusState::Keyboard);
        });
        h.gotFocus->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { textBox->Select(textBox->Text->Length(), 0); });
        TestServices::KeyboardHelper->PressKeySequence(L"b");
        textChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"After a second (typed) change only its args are current.");
        RunOnUIThread([&]()
        {
            VerifyText(L"ab", autoSuggestBox->Text);
            verifyOnlyLatestIsCurrent(2, Reason::UserInput);
            autoSuggestBox->Text = L"abc";
        });
        textChangedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"A third change makes the second args stale as well.");
        RunOnUIThread([&]() { verifyOnlyLatestIsCurrent(3, Reason::ProgrammaticChange); });
    }

    void AutoSuggestBoxCoverageIntegrationTests::TextChangedIsRaisedOncePerChangeWithEveryTemplate()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = HostAtTop(ref new Asb());
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();

        for (int templateNumber = 1; templateNumber <= 3; ++templateNumber)
        {
            if (templateNumber > 1)
            {
                RunOnUIThread([&]() { autoSuggestBox->Template = CreateAppTemplate(); });
                TestServices::WindowHelper->WaitForIdle();
            }

            // The text changes in the TextBox, as when the user types. It ends empty, so that the next template has no
            // text to take over, which would be a change as well.
            for (auto text : { L"a", L"" })
            {
                h.textChanged->Reset();
                RunOnUIThread([&]()
                {
                    auto textBox = GetTextBoxPart(autoSuggestBox);
                    VERIFY_IS_NOT_NULL(textBox);
                    textBox->Text = ref new Platform::String(text);
                });
                h.textChanged->WaitForDefault();
                TestServices::WindowHelper->WaitForIdle();

                LOG_OUTPUT(L"Template %d, text '%s': TextChanged was raised %d time(s).", templateNumber, text, h.textChanged->TimesFired());
                VERIFY_ARE_EQUAL(1, h.textChanged->TimesFired());
            }
        }
    }

    void AutoSuggestBoxCoverageIntegrationTests::TextChangeRightBeforeAnotherTemplateIsRaisedOnce()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            autoSuggestBox = HostAtTop(ref new Asb());
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();

        // The next TextBox takes over the letter, which is a change as well. Nothing is left to take over when the text
        // goes away: then only the change before the template can raise the event.
        for (auto text : { L"a", L"" })
        {
            auto textBoxTextChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, TextChanged);
            h.textChanged->Reset();
            RunOnUIThread([&]()
            {
                textBox = GetTextBoxPart(autoSuggestBox);
                VERIFY_IS_NOT_NULL(textBox);
                // The AutoSuggestBox's own handler came first, so its TextChanged is on the way when this one runs.
                textBoxTextChangedRegistration.Attach(textBox, [autoSuggestBox]()
                {
                    autoSuggestBox->Template = CreateAppTemplate();
                    autoSuggestBox->UpdateLayout();
                });
                textBox->Text = ref new Platform::String(text);
            });
            h.textChanged->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Text '%s', then another template: TextChanged was raised %d time(s).", text, h.textChanged->TimesFired());
            VERIFY_ARE_EQUAL(1, h.textChanged->TimesFired());
            RunOnUIThread([&]()
            {
                auto nextTextBox = GetTextBoxPart(autoSuggestBox);
                VERIFY_IS_NOT_NULL(nextTextBox);
                VERIFY_ARE_NOT_EQUAL(GetIdentity(textBox), GetIdentity(nextTextBox));
                VerifyText(ref new Platform::String(text), nextTextBox->Text);
            });
        }
    }

    void AutoSuggestBoxCoverageIntegrationTests::PendingTextChangedDoesNotReachReleasedAutoSuggestBox()
    {
        TestCleanupWrapper cleanup;

        Asb^ remainingBox = nullptr;
        Platform::WeakReference releasedBox;
        auto releasedBoxTextChanged = std::make_shared<Event>();
        AsbHarness h;
        auto textBoxTextChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, TextChanged);

        RunOnUIThread([&]()
        {
            remainingBox = HostAtTop(ref new Asb());
            h.Attach(remainingBox);
            auto autoSuggestBox = ref new Asb();
            safe_cast<xaml_controls::Panel^>(remainingBox->Parent)->Children->Append(autoSuggestBox);
            releasedBox = Platform::WeakReference(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { releasedBox.Resolve<Asb>()->Template = CreateAppTemplate(); });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The AutoSuggestBox leaves the tree as soon as it has seen the change, and the test doesn't hold it.");
        RunOnUIThread([&]()
        {
            auto autoSuggestBox = releasedBox.Resolve<Asb>();
            auto textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            // Added without a registration, which would keep the AutoSuggestBox alive.
            autoSuggestBox->TextChanged += ref new wf::TypedEventHandler<Asb^, xaml_controls::AutoSuggestBoxTextChangedEventArgs^>(
                [ev = releasedBoxTextChanged](Asb^, xaml_controls::AutoSuggestBoxTextChangedEventArgs^) { ev->Set(); });
            textBoxTextChangedRegistration.Attach(textBox, [remainingBox]()
            {
                safe_cast<xaml_controls::Panel^>(remainingBox->Parent)->Children->RemoveAtEnd();
                remainingBox->Text = L"a";
            });
            textBox->Text = L"a";
        });

        // The text of the remaining box changed later. So when it raises TextChanged, the time of the other one has come
        // too. That one raises nothing: it was gone by then, and a call into it could have ended the process.
        h.textChanged->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, releasedBoxTextChanged->TimesFired());
        RunOnUIThread([&]() { VERIFY_IS_NULL(releasedBox.Resolve<Asb>()); });
    }

    void AutoSuggestBoxCoverageIntegrationTests::SuggestionAreaHeightIsClampedToZeroWhenNoRoom()
    {
        TestCleanupWrapper cleanup;

        // In a root ScrollViewer that cannot scroll, the AutoSuggestBox starts 16000 pixels above the content and its TextBox is 40000 pixels tall, so it extends
        // far beyond both edges of any monitor: the space above it is negative but still larger than the (even more
        // negative) space below it, whatever the monitor size, DPI or window position, so no suggestion area is left.
        const double textBoxHeight = 40000;
        const double offscreenTop = -16000;
        xaml_controls::Canvas^ root = nullptr;
        Asb^ autoSuggestBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        AsbHarness h;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Canvas();
            autoSuggestBox = ref new Asb();
            autoSuggestBox->Width = 200;
            autoSuggestBox->ItemsSource = CreateStandardSuggestions();
            root->Children->Append(autoSuggestBox);
            TestServices::WindowHelper->WindowContent = CreateNonScrollingRootScrollViewer(root);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);

        RunOnUIThread([&]()
        {
            textBox = GetTextBoxPart(autoSuggestBox);
            VERIFY_IS_NOT_NULL(textBox);
            popup = GetSuggestionsPopup(autoSuggestBox);
            VERIFY_IS_NOT_NULL(popup);
            h.AttachPopup(popup);

            VERIFY_IS_NOT_NULL(autoSuggestBox->TextBoxStyle);
            autoSuggestBox->TextBoxStyle = CreateTextBoxStyle(autoSuggestBox->TextBoxStyle, xaml::FrameworkElement::HeightProperty, textBoxHeight);
            autoSuggestBox->MaxSuggestionListHeight = -1;
            xaml_controls::Canvas::SetTop(autoSuggestBox, offscreenTop);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double top = autoSuggestBox->TransformToVisual(root)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"Precondition: the TextBox is %f pixels tall and starts at %f.", textBox->ActualHeight, top);
            VERIFY_IS_TRUE(AreClose(textBoxHeight, textBox->ActualHeight));
            VERIFY_IS_TRUE(AreClose(offscreenTop, top));
        });
        h.SetListOpen(autoSuggestBox, true);

        RunOnUIThread([&]()
        {
            auto container = safe_cast<xaml::FrameworkElement^>(popup->Child);
            LOG_OUTPUT(L"With no room on either side, the suggestion area is exactly 0, never negative (MaxHeight %f).", container->MaxHeight);
            VERIFY_ARE_EQUAL(0.0, container->MaxHeight);
            VERIFY_ARE_EQUAL(-1.0, autoSuggestBox->MaxSuggestionListHeight);
            VERIFY_IS_TRUE(autoSuggestBox->IsSuggestionListOpen);
        });
        h.SetListOpen(autoSuggestBox, false);

        LOG_OUTPUT(L"Once the AutoSuggestBox fits in the content again, reopening gives the list a positive height.");
        RunOnUIThread([&]()
        {
            autoSuggestBox->ClearValue(Asb::TextBoxStyleProperty);
            xaml_controls::Canvas::SetTop(autoSuggestBox, 0);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_TRUE(textBox->ActualHeight < textBoxHeight); });
        h.SetListOpen(autoSuggestBox, true);

        RunOnUIThread([&]()
        {
            auto container = safe_cast<xaml::FrameworkElement^>(popup->Child);
            LOG_OUTPUT(L"Suggestion container MaxHeight with room: %f.", container->MaxHeight);
            VERIFY_IS_TRUE(container->MaxHeight > 0);
            VERIFY_ARE_EQUAL(-1.0, autoSuggestBox->MaxSuggestionListHeight);
        });
        h.SetListOpen(autoSuggestBox, false);
    }

    void AutoSuggestBoxCoverageIntegrationTests::ReversedSuggestionListMirrorsSourceChanges()
    {
        TestCleanupWrapper cleanup;
        const int E_NOTIMPL_HR = static_cast<int>(E_NOTIMPL);

        Asb^ autoSuggestBox = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_controls::ListView^ suggestionsList = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ suggestions = nullptr;
        wfc::IVector<Platform::Object^>^ heldView = nullptr;
        // A suggestion change handler registered before the list subscribes to the reversed view; once armed, it makes the
        // list show another collection while the suggestion change is still being delivered.
        struct DetachState
        {
            bool armed = false;
            bool detached = false;
            Platform::WeakReference list;
        };
        auto detachState = std::make_shared<DetachState>();
        ::Windows::Foundation::EventRegistrationToken itemsChangedToken{};
        AsbHarness h;
        auto releaseLists = RunOnUIThreadOnExit([&]()
        {
            if (autoSuggestBox && itemsChangedToken.Value != 0)
            {
                autoSuggestBox->Items->VectorChanged -= itemsChangedToken;
            }
            heldView = nullptr; suggestionsList = nullptr; suggestions = nullptr; popup = nullptr; autoSuggestBox = nullptr;
        });

        RunOnUIThread([&]()
        {
            suggestions = ref new Platform::Collections::Vector<Platform::Object^>();
            for (auto text : { L"a", L"b", L"c" })
            {
                suggestions->Append(ref new Platform::String(text));
            }
            autoSuggestBox = LoadAutoSuggestBoxAbove(suggestions);
            h.Attach(autoSuggestBox);
            itemsChangedToken = autoSuggestBox->Items->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [detachState](wfc::IObservableVector<Platform::Object^>^, wfc::IVectorChangedEventArgs^)
                {
                    if (detachState->armed)
                    {
                        detachState->armed = false;
                        auto list = detachState->list.Resolve<xaml_controls::ListView>();
                        if (list)
                        {
                            try
                            {
                                list->ItemsSource = ref new Platform::Collections::Vector<Platform::Object^>();
                                detachState->detached = true;
                            }
                            catch (Platform::Exception^)
                            {
                            }
                        }
                    }
                });
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);
        RunOnUIThread([&]() { popup = GetSuggestionsPopup(autoSuggestBox); });
        VERIFY_IS_NOT_NULL(popup);
        RunOnUIThread([&]() { h.AttachPopup(popup); });
        h.SetListOpen(autoSuggestBox, true);

        bool reversedView = false;
        std::wstring viewItems;
        auto changes = std::make_shared<std::wstring>();
        std::wstring viewItemsAfterReplace;
        struct ReadResult { std::wstring name; int hr; std::wstring items; std::wstring suggestionsAfter; };
        std::vector<ReadResult> readResults;
        std::vector<std::pair<std::wstring, int>> memberResults;
        std::wstring suggestionsAfter;
        RunOnUIThread([&]()
        {
            suggestionsList = GetSuggestionsList(popup);
            auto view = suggestionsList ? dynamic_cast<wfc::IObservableVector<Platform::Object^>^>(suggestionsList->ItemsSource) : nullptr;
            reversedView = view && GetIdentity(view) != GetIdentity(suggestions);
            if (!reversedView)
            {
                return;
            }
            auto vector = safe_cast<wfc::IVector<Platform::Object^>^>(view);
            heldView = vector;
            viewItems = JoinItems(vector);

            auto token = view->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [changes](wfc::IObservableVector<Platform::Object^>^, wfc::IVectorChangedEventArgs^ args)
                {
                    *changes += (args->CollectionChange == wfc::CollectionChange::ItemChanged ? L"C" : L"?") + std::to_wstring(args->Index) + L" ";
                });
            {
                auto removeHandler = wil::scope_exit([&]() { try { view->VectorChanged -= token; } catch (...) {} });
                suggestions->SetAt(0, ref new Platform::String(L"z"));
            }
            viewItemsAfterReplace = JoinItems(vector);

            // Reading members may be supported or not; when one succeeds it must enumerate the mirrored items.
            const std::pair<const wchar_t*, std::function<std::wstring()>> readers[] =
            {
                { L"First", [vector]()
                    {
                        std::wstring joined;
                        for (auto it = vector->First(); it->HasCurrent; it->MoveNext())
                        {
                            auto text = AsString(it->Current);
                            joined += std::wstring(joined.empty() ? L"" : L",") + (text ? text->Data() : L"?");
                        }
                        return joined;
                    } },
                { L"GetView", [vector]()
                    {
                        auto readOnlyView = vector->GetView();
                        std::wstring joined;
                        for (unsigned int i = 0; i < readOnlyView->Size; ++i)
                        {
                            auto text = AsString(readOnlyView->GetAt(i));
                            joined += std::wstring(i ? L"," : L"") + (text ? text->Data() : L"?");
                        }
                        return joined;
                    } },
            };
            for (const auto& reader : readers)
            {
                ReadResult result{ reader.first, 0, L"" };
                try
                {
                    result.items = reader.second();
                }
                catch (Platform::Exception^ e)
                {
                    result.hr = e->HResult;
                }
                result.suggestionsAfter = JoinItems(suggestions);
                readResults.push_back(result);
            }

            const std::pair<const wchar_t*, std::function<void()>> members[] =
            {
                { L"SetAt", [vector]() { vector->SetAt(0, ref new Platform::String(L"x")); } },
                { L"InsertAt", [vector]() { vector->InsertAt(0, ref new Platform::String(L"x")); } },
                { L"RemoveAt", [vector]() { vector->RemoveAt(0); } },
                { L"Append", [vector]() { vector->Append(ref new Platform::String(L"x")); } },
                { L"RemoveAtEnd", [vector]() { vector->RemoveAtEnd(); } },
                { L"Clear", [vector]() { vector->Clear(); } },
            };
            for (const auto& member : members)
            {
                int hr = 0;
                try
                {
                    member.second();
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                memberResults.emplace_back(member.first, hr);
            }
            suggestionsAfter = JoinItems(suggestions);
        });
        TestServices::WindowHelper->WaitForIdle();

        Platform::String^ lastContainerText = nullptr;
        RunOnUIThread([&]()
        {
            auto container = suggestionsList ? dynamic_cast<xaml_controls::ContentControl^>(suggestionsList->ContainerFromIndex(2)) : nullptr;
            lastContainerText = container ? AsString(container->Content) : nullptr;
        });

        LOG_OUTPUT(L"The list opened above the TextBox shows the suggestions through a reversed view.");
        VERIFY_IS_TRUE(reversedView);
        VERIFY_IS_TRUE(viewItems == L"c,b,a");

        LOG_OUTPUT(L"Replacing the first suggestion changes the last item of the view, with one notification.");
        LOG_OUTPUT(L"Notifications: '%s', view after: '%s'", changes->c_str(), viewItemsAfterReplace.c_str());
        VERIFY_IS_TRUE(*changes == L"C2 ");
        VERIFY_IS_TRUE(viewItemsAfterReplace == L"c,b,z");
        VerifyText(L"z", lastContainerText);

        LOG_OUTPUT(L"Reading the view through First/GetView either enumerates the mirrored items or fails, and never changes the suggestions.");
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(readResults.size()));
        for (const auto& result : readResults)
        {
            LOG_OUTPUT(L"%s -> 0x%08x items='%s' suggestions='%s'", result.name.c_str(), result.hr, result.items.c_str(), result.suggestionsAfter.c_str());
            if (result.hr == 0)
            {
                VERIFY_IS_TRUE(result.items == L"c,b,z");
            }
            VERIFY_IS_TRUE(result.suggestionsAfter == L"z,b,c");
        }

        LOG_OUTPUT(L"The view is read-only: every modifying member fails with E_NOTIMPL and the suggestions stay unchanged.");
        VERIFY_ARE_EQUAL(6u, static_cast<unsigned int>(memberResults.size()));
        for (const auto& result : memberResults)
        {
            LOG_OUTPUT(L"%s -> 0x%08x", result.first.c_str(), result.second);
            VERIFY_ARE_EQUAL(E_NOTIMPL_HR, result.second);
        }
        VERIFY_IS_TRUE(suggestionsAfter == L"z,b,c");

        LOG_OUTPUT(L"A list that stops showing the view while a suggestion change is delivered leaves a view that still mirrors the suggestions.");
        std::wstring detachedViewItems;
        RunOnUIThread([&]()
        {
            if (suggestionsList && heldView)
            {
                detachState->list = Platform::WeakReference(suggestionsList);
                detachState->armed = true;
                suggestions->Append(ref new Platform::String(L"w"));
                detachedViewItems = JoinItems(heldView);
            }
        });
        LOG_OUTPUT(L"Detached during the change: %d, view: '%s'", detachState->detached, detachedViewItems.c_str());
        VERIFY_IS_TRUE(detachState->detached);
        VERIFY_IS_TRUE(detachedViewItems == L"w,c,b,z");

        h.SetListOpen(autoSuggestBox, false);
    }

    void AutoSuggestBoxCoverageIntegrationTests::ReversedSuggestionListReleasesSourceSubscription()
    {
        TestCleanupWrapper cleanup;

        Asb^ autoSuggestBox = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ suggestions = nullptr;
        auto notifications = std::make_shared<int>(0);
        Platform::WeakReference weakView;
        AsbHarness h;
        auto releaseSuggestions = RunOnUIThreadOnExit([&]() { suggestions = nullptr; popup = nullptr; autoSuggestBox = nullptr; });

        RunOnUIThread([&]()
        {
            suggestions = ref new Platform::Collections::Vector<Platform::Object^>();
            for (auto text : { L"a", L"b", L"c" })
            {
                suggestions->Append(ref new Platform::String(text));
            }
            autoSuggestBox = LoadAutoSuggestBoxAbove(suggestions);
            h.Attach(autoSuggestBox);
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeSuggestionList = CloseSuggestionListOnExit(autoSuggestBox);
        RunOnUIThread([&]() { popup = GetSuggestionsPopup(autoSuggestBox); });
        VERIFY_IS_NOT_NULL(popup);
        RunOnUIThread([&]() { h.AttachPopup(popup); });
        h.SetListOpen(autoSuggestBox, true);

        bool reversedView = false;
        int notificationsWhileAbove = -1;
        RunOnUIThread([&]()
        {
            auto list = GetSuggestionsList(popup);
            auto view = list ? dynamic_cast<wfc::IObservableVector<Platform::Object^>^>(list->ItemsSource) : nullptr;
            reversedView = view && GetIdentity(view) != GetIdentity(suggestions);
            if (!reversedView)
            {
                return;
            }
            weakView = Platform::WeakReference(view);
            // Deliberately never removed: the view must still release its subscription to the suggestions when it goes away.
            view->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [notifications](wfc::IObservableVector<Platform::Object^>^, wfc::IVectorChangedEventArgs^) { ++*notifications; });
            suggestions->Append(ref new Platform::String(L"d"));
            notificationsWhileAbove = *notifications;
        });
        h.SetListOpen(autoSuggestBox, false);

        LOG_OUTPUT(L"Reopening the list below the TextBox shows the suggestions directly and drops the reversed view.");
        RunOnUIThread([&]() { xaml_controls::Canvas::SetTop(autoSuggestBox, -2000); });
        // The list position is chosen from the box's laid-out position when the list opens, so wait until layout has
        // moved the box above the window before reopening.
        float boxTop = 0;
        for (int attempt = 0; attempt < 20; ++attempt)
        {
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { boxTop = autoSuggestBox->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0)).Y; });
            if (boxTop < 0)
            {
                break;
            }
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
        }
        LOG_OUTPUT(L"Box top before reopening: %f", boxTop);
        VERIFY_IS_TRUE(boxTop < 0);

        // The list switches to the suggestions and the view is released asynchronously after the popup opens: poll for
        // both. The list is placed from the popup's asynchronous Opened handler (AutoSuggestBox::OnPopupOpened); in rare
        // runs that placement did not happen and the list kept its previous (above) placement, so the list is reopened
        // a bounded number of times until it shows the suggestions.
        bool showsSuggestions = false;
        bool released = false;
        double listOffset = 0;
        int opens = 0;
        int attempts = 0;
        for (; opens < 3 && !showsSuggestions; ++opens)
        {
            if (opens > 0)
            {
                LOG_OUTPUT(L"The reopened list was not placed below the TextBox (list offset %f); reopening it.", listOffset);
                h.SetListOpen(autoSuggestBox, false);
            }
            h.SetListOpen(autoSuggestBox, true);
            for (attempts = 0; attempts < 20 && !(showsSuggestions && released); ++attempts)
            {
                if (attempts > 0)
                {
                    TestServices::WindowHelper->SynchronouslyTickUIThread(1);
                }
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    auto list = GetSuggestionsList(popup);
                    showsSuggestions = list && GetIdentity(list->ItemsSource) == GetIdentity(suggestions);
                    released = weakView.Resolve<Platform::Object>() == nullptr;
                    listOffset = popup->VerticalOffset;
                });
            }
        }
        LOG_OUTPUT(L"Opens and polls until the list showed the suggestions and the view was released: %d, %d (list offset %f)", opens, attempts, listOffset);

        int notificationsAfterRelease = -1;
        RunOnUIThread([&]()
        {
            suggestions->Append(ref new Platform::String(L"e"));
            notificationsAfterRelease = *notifications;
        });
        h.SetListOpen(autoSuggestBox, false);

        LOG_OUTPUT(L"reversed=%d, notifications above=%d, below shows suggestions=%d, released=%d, notifications after=%d",
            reversedView, notificationsWhileAbove, showsSuggestions, released, notificationsAfterRelease);
        VERIFY_IS_TRUE(reversedView);
        VERIFY_ARE_EQUAL(1, notificationsWhileAbove);
        VERIFY_IS_TRUE(showsSuggestions);
        VERIFY_IS_TRUE(released);
        VERIFY_ARE_EQUAL(1, notificationsAfterRelease);
    }

} } } } } }
