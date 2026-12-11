// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ControlApiIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <TreeHelper.h>
#include <xcperrorresource.h>
#include <sstream>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Control {

    namespace ControlApiTestTypes
    {
        // Records the manipulation overrides a derived control receives.
        struct ManipulationLog
        {
            std::vector<wchar_t> order; // 'S' started, 'D' delta, 'I' inertia starting, 'C' completed
            double completedCumulativeX = 0.0;
        };

        ref class ManipulationRecordingControl sealed : public xaml_controls::ContentControl
        {
        internal:
            void SetLog(std::shared_ptr<ManipulationLog> log, std::shared_ptr<Event> completedEvent)
            {
                m_log = log;
                m_completedEvent = completedEvent;
            }

        protected:
            virtual void OnManipulationStarted(xaml_input::ManipulationStartedRoutedEventArgs^ e) override
            {
                Record(L'S');
                xaml_controls::ContentControl::OnManipulationStarted(e);
            }

            virtual void OnManipulationDelta(xaml_input::ManipulationDeltaRoutedEventArgs^ e) override
            {
                Record(L'D');
                xaml_controls::ContentControl::OnManipulationDelta(e);
            }

            virtual void OnManipulationInertiaStarting(xaml_input::ManipulationInertiaStartingRoutedEventArgs^ e) override
            {
                Record(L'I');
                xaml_controls::ContentControl::OnManipulationInertiaStarting(e);
            }

            virtual void OnManipulationCompleted(xaml_input::ManipulationCompletedRoutedEventArgs^ e) override
            {
                Record(L'C');
                if (m_log)
                {
                    m_log->completedCumulativeX = e->Cumulative.Translation.X;
                }
                xaml_controls::ContentControl::OnManipulationCompleted(e);
                if (m_completedEvent)
                {
                    m_completedEvent->Set();
                }
            }

        private:
            void Record(wchar_t kind)
            {
                if (m_log)
                {
                    m_log->order.push_back(kind);
                }
            }

            std::shared_ptr<ManipulationLog> m_log;
            std::shared_ptr<Event> m_completedEvent;
        };

        // Exposes the protected DefaultStyleKey setter.
        ref class StyleKeyControl sealed : public xaml_controls::ContentControl
        {
        internal:
            void SetStyleKey(Platform::Object^ key)
            {
                DefaultStyleKey = key;
            }
        };

        // Product bug: InputValidationError is created through a derived class because direct activation is
        // non-aggregated and InputValidationErrorFactory::CreateInstanceImpl then writes through the null inner pointer,
        // which terminates the process. Once fixed, the tests can use ref new InputValidationError directly.
        ref class TestValidationError sealed : public xaml_controls::InputValidationError
        {
        internal:
            TestValidationError(Platform::String^ message)
                : xaml_controls::InputValidationError(message)
            {
            }
        };
    }

    namespace
    {
        void VerifyStableIdentifier(xaml::DependencyProperty^ first, xaml::DependencyProperty^ second)
        {
            VERIFY_IS_NOT_NULL(first);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(first, second));
        }

        // Releases the left mouse button if a test exits early, so a failed assertion cannot leave it pressed.
        auto ReleaseMouseOnExit(xaml::FrameworkElement^ element, int dx, int dy)
        {
            return wil::scope_exit([element, dx, dy]()
            {
                try { TestServices::InputHelper->MouseButtonUp(element, dx, dy, MouseButton::Left); } catch (...) {}
            });
        }

        std::wstring ToStd(Platform::String^ text)
        {
            return text ? std::wstring(text->Data()) : std::wstring();
        }

        // Compares '|'-separated fields; an expected field of '*' matches anything.
        void VerifyFields(const wchar_t* expected, const std::wstring& actual)
        {
            LOG_OUTPUT(L"Expected '%s', actual '%s'", expected, actual.c_str());
            std::wstringstream expectedStream(expected);
            std::wstringstream actualStream(actual);
            std::wstring expectedField;
            std::wstring actualField;
            bool match = true;
            while (std::getline(expectedStream, expectedField, L'|'))
            {
                const bool hasActual = static_cast<bool>(std::getline(actualStream, actualField, L'|'));
                match = match && hasActual && (expectedField == L"*" || expectedField == actualField);
            }
            match = match && !std::getline(actualStream, actualField, L'|');
            VERIFY_IS_TRUE(match);
        }

        // Runs 'action' and returns 0, or the HRESULT of the exception it threw.
        int HResultOf(const std::function<void()>& action)
        {
            try
            {
                action();
                return 0;
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
        }

        wxaml_interop::TypeName TypeNameOf(const wchar_t* name)
        {
            wxaml_interop::TypeName typeName;
            typeName.Name = ref new Platform::String(name);
            typeName.Kind = wxaml_interop::TypeKind::Metadata;
            return typeName;
        }

        // Must run on the UI thread.
        std::wstring StyleKeyName(xaml_controls::Control^ control)
        {
            auto key = control->GetValue(xaml_controls::Control::DefaultStyleKeyProperty);
            auto typeName = dynamic_cast<Platform::IBox<wxaml_interop::TypeName>^>(key);
            return typeName ? ToStd(typeName->Value.Name) : (key ? L"(other)" : L"(null)");
        }

        // Must run on the UI thread.
        xaml::DataTemplate^ CreateErrorTemplate()
        {
            return safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Value is required'/></DataTemplate>"));
        }

        // Must run on the UI thread. A template with the validation visual state groups and an always loaded
        // ErrorPresenter (built-in templates have neither).
        xaml_controls::ControlTemplate^ CreateValidationTemplate(const wchar_t* targetType)
        {
            const std::wstring markup = std::wstring(L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='") +
                targetType + L"'><Grid><VisualStateManager.VisualStateGroups>"
                L"<VisualStateGroup x:Name='InputValidationEnabledStates'><VisualState x:Name='CompactValidationEnabled'/><VisualState x:Name='InlineValidationEnabled'/><VisualState x:Name='ValidationDisabled'/></VisualStateGroup>"
                L"<VisualStateGroup x:Name='InputValidationErrorStates'><VisualState x:Name='CompactErrors'/><VisualState x:Name='InlineErrors'/><VisualState x:Name='ErrorsCleared'/></VisualStateGroup>"
                L"</VisualStateManager.VisualStateGroups><ContentPresenter x:Name='ErrorPresenter'/></Grid></ControlTemplate>";
            return safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
        }

        // Must run on the UI thread. Current state of a visual state group of the control's template root.
        std::wstring StateOf(xaml_controls::Control^ control, const wchar_t* groupName)
        {
            auto root = xaml_media::VisualTreeHelper::GetChildrenCount(control) > 0 ?
                dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(control, 0)) : nullptr;
            auto groups = root ? xaml::VisualStateManager::GetVisualStateGroups(root) : nullptr;
            for (unsigned int i = 0; groups && i < groups->Size; ++i)
            {
                auto group = groups->GetAt(i);
                if (ToStd(group->Name) == groupName)
                {
                    return group->CurrentState ? ToStd(group->CurrentState->Name) : L"(none)";
                }
            }
            return L"-";
        }

        // Must run on the UI thread. "<ErrorPresenter content>|<enabled state>|<error state>|<has errors>".
        std::wstring DescribeValidationStates(xaml_controls::Control^ control)
        {
            auto presenter = dynamic_cast<xaml_controls::ContentPresenter^>(TreeHelper::GetVisualChildByName(control, L"ErrorPresenter"));
            auto validation = safe_cast<xaml_controls::IInputValidationControl^>(control);
            return std::wstring(presenter ? (presenter->Content ? L"filled" : L"empty") : L"nopresenter") + L"|" +
                StateOf(control, L"InputValidationEnabledStates") + L"|" + StateOf(control, L"InputValidationErrorStates") + L"|" +
                (validation->HasValidationErrors ? L"errors" : L"noerrors");
        }

        struct KeyTipPlacement
        {
            bool shown = false;
            double keyTipCenter = 0;
            double partCenter = 0;
            double controlCenter = 0;
        };

        // UI thread. True if 'root' or one of its visual descendants is a TextBlock showing 'text'.
        bool HasTextBlockWithText(xaml::DependencyObject^ root, const wchar_t* text)
        {
            auto textBlock = dynamic_cast<xaml_controls::TextBlock^>(root);
            if (textBlock && ToStd(textBlock->Text) == text)
            {
                return true;
            }
            const int count = xaml_media::VisualTreeHelper::GetChildrenCount(root);
            for (int i = 0; i < count; ++i)
            {
                if (HasTextBlockWithText(xaml_media::VisualTreeHelper::GetChild(root, i), text))
                {
                    return true;
                }
            }
            return false;
        }

        // Test thread. Enters access key display mode and returns the horizontal centers (root coordinates) of the
        // control's KeyTip, the part and the control; on every path restores the display mode it found (leaves it again).
        KeyTipPlacement MeasureKeyTipPlacement(xaml_controls::Control^ control, xaml::FrameworkElement^ part, const wchar_t* accessKey)
        {
            KeyTipPlacement placement;
            auto wasDisplayModeEnabled = std::make_shared<bool>(true);
            auto restoreDisplayMode = wil::scope_exit([wasDisplayModeEnabled]()
            {
                try
                {
                    RunOnUIThread([wasDisplayModeEnabled]()
                    {
                        try
                        {
                            if (!*wasDisplayModeEnabled)
                            {
                                xaml_input::AccessKeyManager::ExitDisplayMode();
                            }
                        }
                        catch (...) {}
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }
                catch (...) {}
            });
            RunOnUIThread([&]()
            {
                try
                {
                    *wasDisplayModeEnabled = xaml_input::AccessKeyManager::IsDisplayModeEnabled;
                    xaml_input::AccessKeyManager::EnterDisplayMode(control->XamlRoot);
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"Entering access key display mode failed with 0x%08x.", e->HResult);
                }
            });
            for (int attempt = 0; attempt < 20 && !placement.shown; ++attempt)
            {
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(control->XamlRoot);
                    for (unsigned int i = 0; i < popups->Size && !placement.shown; ++i)
                    {
                        auto popup = popups->GetAt(i);
                        auto child = dynamic_cast<xaml::FrameworkElement^>(popup->Child);
                        // The KeyTip popup is the open popup whose content shows the access key in some TextBlock.
                        if (child && HasTextBlockWithText(child, accessKey))
                        {
                            placement.shown = true;
                            placement.keyTipCenter = popup->HorizontalOffset + child->ActualWidth / 2;
                        }
                    }
                    placement.partCenter = part->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0)).X + part->ActualWidth / 2;
                    placement.controlCenter = control->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0)).X + control->ActualWidth / 2;
                });
            }
            LOG_OUTPUT(L"KeyTip shown=%d center=%f, part center=%f, control center=%f", placement.shown, placement.keyTipCenter, placement.partCenter, placement.controlCenter);
            return placement;
        }
    }

    bool ControlApiIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ControlApiIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ControlApiIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ControlApiIntegrationTests::ControlTypedPropertiesRoundTripThroughDependencyProperties()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            using C = xaml_controls::Control;

            VerifyStableIdentifier(C::BackgroundSizingProperty, C::BackgroundSizingProperty);
            VerifyStableIdentifier(C::CharacterSpacingProperty, C::CharacterSpacingProperty);
            VerifyStableIdentifier(C::ElementSoundModeProperty, C::ElementSoundModeProperty);
            VerifyStableIdentifier(C::FontStretchProperty, C::FontStretchProperty);
            VerifyStableIdentifier(C::FontStyleProperty, C::FontStyleProperty);
            VerifyStableIdentifier(C::RequiresPointerProperty, C::RequiresPointerProperty);
            VerifyStableIdentifier(C::IsFocusEngagementEnabledProperty, C::IsFocusEngagementEnabledProperty);
            VerifyStableIdentifier(C::IsFocusEngagedProperty, C::IsFocusEngagedProperty);
            VerifyStableIdentifier(C::IsTextScaleFactorEnabledProperty, C::IsTextScaleFactorEnabledProperty);
            VerifyStableIdentifier(C::TabNavigationProperty, C::TabNavigationProperty);
            VerifyStableIdentifier(C::BorderBrushProperty, C::BorderBrushProperty);
            VerifyStableIdentifier(C::DefaultStyleKeyProperty, C::DefaultStyleKeyProperty);
            VerifyStableIdentifier(C::DefaultStyleResourceUriProperty, C::DefaultStyleResourceUriProperty);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(C::FontStretchProperty, C::FontStyleProperty));

            auto control = ref new xaml_controls::ContentControl();

            LOG_OUTPUT(L"Values set through the typed properties are read through the identifiers.");
            control->BackgroundSizing = xaml_controls::BackgroundSizing::OuterBorderEdge;
            control->CharacterSpacing = 120;
            control->ElementSoundMode = xaml::ElementSoundMode::Off;
            control->FontStretch = ::Windows::UI::Text::FontStretch::Condensed;
            control->FontStyle = ::Windows::UI::Text::FontStyle::Italic;
            control->RequiresPointer = xaml_controls::RequiresPointer::WhenFocused;
            control->IsFocusEngagementEnabled = true;
            control->IsTextScaleFactorEnabled = false;
            control->TabNavigation = xaml_input::KeyboardNavigationMode::Cycle;
            auto borderBrush = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Orange);
            control->BorderBrush = borderBrush;

            VERIFY_ARE_EQUAL(xaml_controls::BackgroundSizing::OuterBorderEdge, safe_cast<xaml_controls::BackgroundSizing>(control->GetValue(C::BackgroundSizingProperty)));
            VERIFY_ARE_EQUAL(120, safe_cast<int>(control->GetValue(C::CharacterSpacingProperty)));
            VERIFY_ARE_EQUAL(xaml::ElementSoundMode::Off, safe_cast<xaml::ElementSoundMode>(control->GetValue(C::ElementSoundModeProperty)));
            VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStretch::Condensed, safe_cast<::Windows::UI::Text::FontStretch>(control->GetValue(C::FontStretchProperty)));
            VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Italic, safe_cast<::Windows::UI::Text::FontStyle>(control->GetValue(C::FontStyleProperty)));
            VERIFY_ARE_EQUAL(xaml_controls::RequiresPointer::WhenFocused, safe_cast<xaml_controls::RequiresPointer>(control->GetValue(C::RequiresPointerProperty)));
            VERIFY_IS_TRUE(safe_cast<bool>(control->GetValue(C::IsFocusEngagementEnabledProperty)));
            VERIFY_IS_FALSE(safe_cast<bool>(control->GetValue(C::IsTextScaleFactorEnabledProperty)));
            VERIFY_ARE_EQUAL(xaml_input::KeyboardNavigationMode::Cycle, safe_cast<xaml_input::KeyboardNavigationMode>(control->GetValue(C::TabNavigationProperty)));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(borderBrush, control->GetValue(C::BorderBrushProperty)));

            LOG_OUTPUT(L"Values set through the identifiers are read through the typed properties.");
            control->SetValue(C::BackgroundSizingProperty, xaml_controls::BackgroundSizing::InnerBorderEdge);
            control->SetValue(C::RequiresPointerProperty, xaml_controls::RequiresPointer::Never);
            control->SetValue(C::ElementSoundModeProperty, xaml::ElementSoundMode::FocusOnly);
            VERIFY_ARE_EQUAL(xaml_controls::BackgroundSizing::InnerBorderEdge, control->BackgroundSizing);
            VERIFY_ARE_EQUAL(xaml_controls::RequiresPointer::Never, control->RequiresPointer);
            VERIFY_ARE_EQUAL(xaml::ElementSoundMode::FocusOnly, control->ElementSoundMode);

            LOG_OUTPUT(L"Read-only and protected identifiers read the same values as the control.");
            VERIFY_ARE_EQUAL(control->IsFocusEngaged, safe_cast<bool>(control->GetValue(C::IsFocusEngagedProperty)));
            VERIFY_IS_FALSE(control->IsFocusEngaged);
            VERIFY_IS_NULL(control->GetValue(C::DefaultStyleResourceUriProperty));

            LOG_OUTPUT(L"After ClearValue, the typed properties and the identifiers still agree.");
            control->ClearValue(C::BackgroundSizingProperty);
            control->ClearValue(C::CharacterSpacingProperty);
            control->ClearValue(C::FontStretchProperty);
            control->ClearValue(C::FontStyleProperty);
            control->ClearValue(C::IsTextScaleFactorEnabledProperty);
            VERIFY_ARE_EQUAL(control->BackgroundSizing, safe_cast<xaml_controls::BackgroundSizing>(control->GetValue(C::BackgroundSizingProperty)));
            VERIFY_ARE_EQUAL(control->CharacterSpacing, safe_cast<int>(control->GetValue(C::CharacterSpacingProperty)));
            VERIFY_ARE_EQUAL(control->FontStretch, safe_cast<::Windows::UI::Text::FontStretch>(control->GetValue(C::FontStretchProperty)));
            VERIFY_ARE_EQUAL(control->FontStyle, safe_cast<::Windows::UI::Text::FontStyle>(control->GetValue(C::FontStyleProperty)));
            VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStretch::Normal, control->FontStretch);
            VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Normal, control->FontStyle);
            VERIFY_ARE_EQUAL(0, control->CharacterSpacing);
            VERIFY_IS_TRUE(control->IsTextScaleFactorEnabled);
        });
    }

    void ControlApiIntegrationTests::IsTemplateKeyTipTargetAttachedPropertyRoundTrips()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            using C = xaml_controls::Control;
            VerifyStableIdentifier(C::IsTemplateKeyTipTargetProperty, C::IsTemplateKeyTipTargetProperty);

            auto element = ref new xaml_controls::Border();
            auto other = ref new xaml_controls::Border();
            VERIFY_IS_FALSE(C::GetIsTemplateKeyTipTarget(element));
            VERIFY_IS_FALSE(safe_cast<bool>(element->GetValue(C::IsTemplateKeyTipTargetProperty)));

            C::SetIsTemplateKeyTipTarget(element, true);
            VERIFY_IS_TRUE(C::GetIsTemplateKeyTipTarget(element));
            VERIFY_IS_TRUE(safe_cast<bool>(element->GetValue(C::IsTemplateKeyTipTargetProperty)));
            VERIFY_IS_FALSE(C::GetIsTemplateKeyTipTarget(other));

            LOG_OUTPUT(L"A value set through the identifier is read through the attached accessor.");
            other->SetValue(C::IsTemplateKeyTipTargetProperty, true);
            VERIFY_IS_TRUE(C::GetIsTemplateKeyTipTarget(other));
            C::SetIsTemplateKeyTipTarget(other, false);
            VERIFY_IS_FALSE(safe_cast<bool>(other->GetValue(C::IsTemplateKeyTipTargetProperty)));

            element->ClearValue(C::IsTemplateKeyTipTargetProperty);
            VERIFY_IS_FALSE(C::GetIsTemplateKeyTipTarget(element));
        });
    }

    void ControlApiIntegrationTests::DerivedControlReceivesManipulationOverrides()
    {
        TestCleanupWrapper cleanup;
        ControlApiTestTypes::ManipulationRecordingControl^ control = nullptr;
        auto log = std::make_shared<ControlApiTestTypes::ManipulationLog>();
        auto completedEvent = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            control = ref new ControlApiTestTypes::ManipulationRecordingControl();
            control->SetLog(log, completedEvent);
            control->Width = 200;
            control->Height = 200;
            control->ManipulationMode = xaml_input::ManipulationModes::TranslateX | xaml_input::ManipulationModes::TranslateY;

            auto surface = ref new xaml_controls::Border();
            surface->Width = 200;
            surface->Height = 200;
            surface->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            control->Content = surface;
            control->HorizontalContentAlignment = xaml::HorizontalAlignment::Stretch;
            control->VerticalContentAlignment = xaml::VerticalAlignment::Stretch;

            // The window host only accepts built-in element types as its direct content, so the derived control is
            // placed inside a Grid.
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(control);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Drag with the mouse from the center of the control 60 pixels to the right.");
        {
            auto releaseMouse = ReleaseMouseOnExit(control, 60, 0);
            TestServices::InputHelper->MouseDrag(control, 0, 0, control, 60, 0, MouseButton::Left);
            TestServices::InputHelper->MouseButtonUp(control, 60, 0, MouseButton::Left);
            releaseMouse.release();
        }

        const bool completed = completedEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            std::wstring order(log->order.begin(), log->order.end());
            LOG_OUTPUT(L"Override order: '%s', completed cumulative X: %f", order.c_str(), log->completedCumulativeX);
            VERIFY_IS_TRUE(completed);

            VERIFY_IS_TRUE(log->order.size() >= 3);
            VERIFY_ARE_EQUAL(static_cast<int>(L'S'), static_cast<int>(log->order.front()));
            VERIFY_ARE_EQUAL(static_cast<int>(L'C'), static_cast<int>(log->order.back()));
            VERIFY_ARE_EQUAL(1, static_cast<int>(std::count(log->order.begin(), log->order.end(), L'S')));
            VERIFY_ARE_EQUAL(1, static_cast<int>(std::count(log->order.begin(), log->order.end(), L'C')));
            VERIFY_IS_TRUE(std::count(log->order.begin(), log->order.end(), L'D') >= 1);
            VERIFY_IS_TRUE(log->completedCumulativeX > 0.0);
        });
    }

    void ControlApiIntegrationTests::ControlSetValueRejectsInvalidValues()
    {
        TestCleanupWrapper cleanup;
        const int E_FAIL_HR = static_cast<int>(E_FAIL);
        const int E_INVALIDARG_HR = static_cast<int>(E_INVALIDARG);
        const int E_NER_ARGUMENT_EXCEPTION_HR = static_cast<int>(E_NER_ARGUMENT_EXCEPTION); // CControl::SetValue rejects a null FontFamily with it

        ControlApiTestTypes::StyleKeyControl^ styled = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { styled = nullptr; }); } catch (...) {}
        });
        int fontFamilyHr = 0;
        std::wstring fontFamilyAfter;
        int earlyStyleKeyHr = -1;
        std::wstring styleKeyBeforeLoad;
        int lateStyleKeyHr = 0;
        std::wstring styleKeyAfterLoad;
        int borderContentHr = -1;
        bool borderAccepted = false;
        int stringContentHr = 0;
        bool borderKept = false;

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorReportingGuard;

            auto button = ref new xaml_controls::Button();
            button->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            fontFamilyHr = HResultOf([&]() { button->FontFamily = nullptr; });
            fontFamilyAfter = button->FontFamily ? ToStd(button->FontFamily->Source) : L"(null)";

            styled = ref new ControlApiTestTypes::StyleKeyControl();
            // Before load the key can be changed to another type and back to the type whose style should apply.
            earlyStyleKeyHr = HResultOf([&]()
            {
                styled->SetStyleKey(TypeNameOf(L"Microsoft.UI.Xaml.Controls.Button"));
                styleKeyBeforeLoad = StyleKeyName(styled);
                styled->SetStyleKey(TypeNameOf(L"Microsoft.UI.Xaml.Controls.ContentControl"));
            });

            auto userControl = ref new xaml_controls::UserControl();
            auto border = ref new xaml_controls::Border();
            borderContentHr = HResultOf([&]() { userControl->SetValue(xaml_controls::UserControl::ContentProperty, border); });
            borderAccepted = ControlHelper::AreSameObject(userControl->Content, border);
            stringContentHr = HResultOf([&]() { userControl->SetValue(xaml_controls::UserControl::ContentProperty, ref new Platform::String(L"text")); });
            borderKept = ControlHelper::AreSameObject(userControl->Content, border);

            auto root = ref new xaml_controls::Grid();
            root->Children->Append(styled);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorReportingGuard;
            lateStyleKeyHr = HResultOf([&]() { styled->SetStyleKey(TypeNameOf(L"Microsoft.UI.Xaml.Controls.Button")); });
            styleKeyAfterLoad = StyleKeyName(styled);
        });

        LOG_OUTPUT(L"FontFamily=null: 0x%08x, family after: '%s'", fontFamilyHr, fontFamilyAfter.c_str());
        LOG_OUTPUT(L"DefaultStyleKey before load: 0x%08x '%s'; after load: 0x%08x '%s'", earlyStyleKeyHr, styleKeyBeforeLoad.c_str(), lateStyleKeyHr, styleKeyAfterLoad.c_str());
        LOG_OUTPUT(L"UserControl.Content = Border: 0x%08x; = string: 0x%08x", borderContentHr, stringContentHr);

        LOG_OUTPUT(L"A null FontFamily is rejected and the previous family is kept.");
        VERIFY_ARE_EQUAL(E_NER_ARGUMENT_EXCEPTION_HR, fontFamilyHr);
        VERIFY_IS_TRUE(fontFamilyAfter == L"Consolas");

        LOG_OUTPUT(L"DefaultStyleKey can be changed before the built-in style is applied, but not afterwards.");
        VERIFY_ARE_EQUAL(0, earlyStyleKeyHr);
        VERIFY_IS_TRUE(styleKeyBeforeLoad == L"Microsoft.UI.Xaml.Controls.Button");
        VERIFY_ARE_EQUAL(E_FAIL_HR, lateStyleKeyHr);
        VERIFY_IS_TRUE(styleKeyAfterLoad == L"Microsoft.UI.Xaml.Controls.ContentControl");

        LOG_OUTPUT(L"UserControl.Content accepts a UIElement and rejects a string, keeping the element.");
        VERIFY_ARE_EQUAL(0, borderContentHr);
        VERIFY_IS_TRUE(borderAccepted);
        VERIFY_ARE_EQUAL(E_INVALIDARG_HR, stringContentHr);
        VERIFY_IS_TRUE(borderKept);
    }

    void ControlApiIntegrationTests::VerifyValidationErrorsRaiseEventsForEachValidatingControlType()
    {
        TestCleanupWrapper cleanup;
        using ErrorHandler = wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^>;
        using Mode = xaml_controls::InputValidationMode;

        struct Trace
        {
            std::wstring events;    // e.g. "+e1 -e1": Added/Removed and which error
            std::wstring hasErrors; // HasValidationErrors after each step
            std::wstring sizes;     // ValidationErrors.Size after each step
            bool modeWasDisabled = false;
            bool senderIsControl = true;
            int hr = 0;
        };
        std::vector<std::shared_ptr<Trace>> traces;
        std::vector<wf::EventRegistrationToken> tokens;
        std::vector<xaml_controls::Control^> controls;
        // Detaches the ValidationError handlers and releases the controls on the UI thread on every path.
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    for (size_t i = 0; i < controls.size() && i < tokens.size(); ++i)
                    {
                        try
                        {
                            if (tokens[i].Value != 0)
                            {
                                safe_cast<xaml_controls::IInputValidationControl^>(controls[i])->ValidationError -= tokens[i];
                            }
                        }
                        catch (...) {}
                    }
                    controls.clear();
                });
            }
            catch (...) {}
        });
        const wchar_t* names[] = { L"TextBox", L"PasswordBox", L"ComboBox", L"AutoSuggestBox" };

        // ValidationError is raised asynchronously, so the events are read after waiting for idle.
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            controls = { ref new xaml_controls::TextBox(), ref new xaml_controls::PasswordBox(), ref new xaml_controls::ComboBox(), ref new xaml_controls::AutoSuggestBox() };
            for (auto control : controls)
            {
                panel->Children->Append(control);
            }
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            for (auto element : controls)
            {
                auto trace = std::make_shared<Trace>();
                traces.push_back(trace);
                tokens.emplace_back();
                try
                {
                    auto control = safe_cast<xaml_controls::IInputValidationControl^>(element);
                    auto errors = control->ValidationErrors;
                    xaml_controls::InputValidationError^ e1 = ref new ControlApiTestTypes::TestValidationError(L"first");
                    xaml_controls::InputValidationError^ e2 = ref new ControlApiTestTypes::TestValidationError(L"second");
                    Platform::WeakReference weakElement(element);
                    tokens.back() = control->ValidationError += ref new ErrorHandler(
                        [trace, e1, e2, weakElement](xaml_controls::IInputValidationControl^ sender, xaml_controls::InputValidationErrorEventArgs^ args)
                        {
                            const wchar_t* which = ControlHelper::AreSameObject(args->Error, e1) ? L"e1" : (ControlHelper::AreSameObject(args->Error, e2) ? L"e2" : L"?");
                            const bool added = args->Action == xaml_controls::InputValidationErrorEventAction::Added;
                            trace->events += std::wstring(trace->events.empty() ? L"" : L" ") + (added ? L"+" : L"-") + which;
                            trace->senderIsControl = trace->senderIsControl && ControlHelper::AreSameObject(sender, weakElement.Resolve<xaml_controls::Control>());
                        });
                    auto record = [&]()
                    {
                        trace->hasErrors += control->HasValidationErrors ? L'1' : L'0';
                        trace->sizes += std::to_wstring(errors->Size);
                    };

                    errors->Append(e1);
                    record();
                    control->ErrorTemplate = CreateErrorTemplate();
                    record();
                    control->InputValidationMode = Mode::Disabled;
                    trace->modeWasDisabled = control->InputValidationMode == Mode::Disabled;
                    record();
                    errors->Append(e2);
                    record();
                    control->InputValidationMode = Mode::Auto;
                    record();
                    errors->RemoveAt(1);
                    record();
                    errors->RemoveAtEnd();
                    record();
                }
                catch (Platform::Exception^ e)
                {
                    trace->hr = e->HResult;
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<Trace> results;
        RunOnUIThread([&]()
        {
            for (const auto& trace : traces)
            {
                results.push_back(*trace);
            }
        });

        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(results.size()));
        for (size_t i = 0; i < results.size(); ++i)
        {
            const auto& trace = results[i];
            LOG_OUTPUT(L"%s: hr=0x%08x events='%s' hasErrors='%s' sizes='%s' disabled=%d sender=%d", names[i % ARRAYSIZE(names)], trace.hr,
                trace.events.c_str(), trace.hasErrors.c_str(), trace.sizes.c_str(), trace.modeWasDisabled, trace.senderIsControl);
        }
        for (size_t i = 0; i < results.size(); ++i)
        {
            const auto& trace = results[i];
            LOG_OUTPUT(L"%s", names[i % ARRAYSIZE(names)]);
            VERIFY_ARE_EQUAL(0, trace.hr);
            VerifyFields(L"+e1 +e2 -e2 -e1", trace.events);
            VerifyFields(L"1111110", trace.hasErrors);
            VerifyFields(L"1112210", trace.sizes);
            VERIFY_IS_TRUE(trace.modeWasDisabled);
            VERIFY_IS_TRUE(trace.senderIsControl);
        }
    }

    void ControlApiIntegrationTests::VerifyValidationStatesFollowInputValidationKindAndMode()
    {
        TestCleanupWrapper cleanup;
        using Validation = xaml_controls::IInputValidationControl;
        using Error = xaml_controls::InputValidationError;

        std::vector<xaml_controls::Control^> controls;
        std::vector<Error^> errors;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { controls.clear(); errors.clear(); }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            const std::pair<xaml_controls::Control^, const wchar_t*> created[] =
            {
                { ref new xaml_controls::TextBox(), L"TextBox" },
                { ref new xaml_controls::PasswordBox(), L"PasswordBox" },
                { ref new xaml_controls::ComboBox(), L"ComboBox" },
                { ref new xaml_controls::AutoSuggestBox(), L"AutoSuggestBox" },
            };
            for (const auto& entry : created)
            {
                auto control = entry.first;
                control->Width = 200;
                control->Template = CreateValidationTemplate(entry.second);
                safe_cast<Validation^>(control)->InputValidationKind = xaml_controls::InputValidationKind::Inline;
                errors.push_back(ref new ControlApiTestTypes::TestValidationError(L"Value is required"));
                controls.push_back(control);
                panel->Children->Append(control);
            }
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Applies 'action' to every control, waits for idle and checks each control's validation states.
        auto step = [&](const wchar_t* description, const std::function<void(Validation^, Error^)>& action, const wchar_t* expected)
        {
            LOG_OUTPUT(L"%s", description);
            int hr = 0;
            std::vector<std::wstring> observed;
            RunOnUIThread([&]()
            {
                hr = HResultOf([&]()
                {
                    for (size_t i = 0; i < controls.size(); ++i)
                    {
                        action(safe_cast<Validation^>(controls[i]), errors[i]);
                    }
                });
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                const int observeHr = HResultOf([&]()
                {
                    for (auto control : controls)
                    {
                        observed.push_back(DescribeValidationStates(control));
                    }
                });
                hr = hr ? hr : observeHr;
            });
            VERIFY_ARE_EQUAL(0, hr);
            VERIFY_ARE_EQUAL(controls.size(), observed.size());
            for (const auto& line : observed)
            {
                VerifyFields(expected, line);
            }
        };

        step(L"Inline validation without errors.", [](Validation^, Error^) {}, L"empty|InlineValidationEnabled|ErrorsCleared|noerrors");
        step(L"Inline: an error goes to InlineErrors.",
            [](Validation^ control, Error^ error) { control->ValidationErrors->Append(error); },
            L"empty|InlineValidationEnabled|InlineErrors|errors");
        step(L"Removing the last error goes to ErrorsCleared.",
            [](Validation^ control, Error^) { control->ValidationErrors->RemoveAtEnd(); },
            L"empty|InlineValidationEnabled|ErrorsCleared|noerrors");
        step(L"Compact: an error goes to CompactErrors.",
            [](Validation^ control, Error^ error)
            {
                control->InputValidationKind = xaml_controls::InputValidationKind::Compact;
                control->ValidationErrors->Append(error);
            },
            L"empty|CompactValidationEnabled|CompactErrors|errors");
        step(L"Disabling validation keeps the error but goes to ValidationDisabled.",
            [](Validation^ control, Error^) { control->InputValidationMode = xaml_controls::InputValidationMode::Disabled; },
            L"empty|ValidationDisabled|*|errors");
        step(L"Enabling validation again shows the error.",
            [](Validation^ control, Error^) { control->InputValidationMode = xaml_controls::InputValidationMode::Auto; },
            L"empty|CompactValidationEnabled|CompactErrors|errors");
        step(L"Positive control: the VisualStateManager moves the validation states to ValidationDisabled and ErrorsCleared.",
            [](Validation^ control, Error^)
            {
                auto asControl = safe_cast<xaml_controls::Control^>(control);
                xaml::VisualStateManager::GoToState(asControl, L"ValidationDisabled", false);
                xaml::VisualStateManager::GoToState(asControl, L"ErrorsCleared", false);
            },
            L"empty|ValidationDisabled|ErrorsCleared|errors");
        // Product bug: an ErrorTemplate with content is not used here because CControl::EnsureErrors loading it into a
        // realized ErrorPresenter terminates the process with an assertion failure on checked builds. Once fixed, set an
        // ErrorTemplate with content and assert that the ErrorPresenter is "filled".
        step(L"Setting an ErrorTemplate without content while an error exists restores the error states and leaves the ErrorPresenter empty.",
            [](Validation^ control, Error^)
            {
                control->ErrorTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'/>"));
            },
            L"empty|CompactValidationEnabled|CompactErrors|errors");
        step(L"Removing the error goes to ErrorsCleared.",
            [](Validation^ control, Error^) { control->ValidationErrors->RemoveAtEnd(); },
            L"empty|CompactValidationEnabled|ErrorsCleared|noerrors");
    }

    void ControlApiIntegrationTests::ClearingIsTemplateKeyTipTargetResetsKeyTipAnchor()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ button = nullptr;
        xaml::FrameworkElement^ part = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { button = nullptr; part = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<Button x:Name='button' AccessKey='K' Width='300' Height='80' Margin='20,20,0,0' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<Button.Template><ControlTemplate TargetType='Button'><Grid Background='Gray'>"
                L"<Border x:Name='part' Width='40' Height='20' HorizontalAlignment='Right' VerticalAlignment='Top' Background='Red' Control.IsTemplateKeyTipTarget='True'/>"
                L"</Grid></ControlTemplate></Button.Template></Button></Grid>"));
            button = safe_cast<xaml_controls::Button^>(root->FindName(L"button"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            part = TreeHelper::GetVisualChildByName(button, L"part");
            button->Focus(xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(part);

        LOG_OUTPUT(L"The KeyTip is placed at the template part marked as the KeyTip target.");
        const auto atPart = MeasureKeyTipPlacement(button, part, L"K");

        LOG_OUTPUT(L"After the part's flag is cleared, the KeyTip is placed at the control.");
        RunOnUIThread([&]() { xaml_controls::Control::SetIsTemplateKeyTipTarget(part, false); });
        TestServices::WindowHelper->WaitForIdle();
        const auto atControl = MeasureKeyTipPlacement(button, part, L"K");

        LOG_OUTPUT(L"Access key display mode is left again after each measurement.");
        bool displayModeLeft = false;
        for (int attempt = 0; attempt < 10 && !displayModeLeft; ++attempt)
        {
            RunOnUIThread([&]() { displayModeLeft = !xaml_input::AccessKeyManager::IsDisplayModeEnabled; });
            if (!displayModeLeft)
            {
                TestServices::WindowHelper->WaitForIdle();
            }
        }

        VERIFY_IS_TRUE(displayModeLeft);
        VERIFY_IS_TRUE(atPart.shown);
        VERIFY_IS_TRUE(std::abs(atPart.keyTipCenter - atPart.partCenter) < std::abs(atPart.keyTipCenter - atPart.controlCenter));
        VERIFY_IS_TRUE(atControl.shown);
        VERIFY_IS_TRUE(std::abs(atControl.keyTipCenter - atControl.controlCenter) < std::abs(atControl.keyTipCenter - atControl.partCenter));
    }

} } } } } }
