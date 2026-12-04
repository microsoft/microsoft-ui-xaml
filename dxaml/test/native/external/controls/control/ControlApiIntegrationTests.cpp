// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ControlApiIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>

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

} } } } } }
