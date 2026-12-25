// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SplitViewCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <BackButtonHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SplitView {

    namespace
    {
        // Pane event counts; handlers hold it through a shared_ptr so a late event never touches the test's stack.
        struct PaneEventLog
        {
            int openingCount = 0;
            int openedCount = 0;
            int closingCount = 0;
            int closedCount = 0;
        };

        uintptr_t GetIdentity(Platform::Object^ object)
        {
            Microsoft::WRL::ComPtr<IUnknown> identity;
            return (object != nullptr && SUCCEEDED(reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
                ? reinterpret_cast<uintptr_t>(identity.Get()) : 0;
        }

        // Must be called on the UI thread.
        void AttachPaneEventLog(
            xaml_controls::SplitView^ splitView,
            std::shared_ptr<PaneEventLog> log,
            std::shared_ptr<Event> openedEvent,
            std::shared_ptr<Event> closedEvent)
        {
            splitView->PaneOpening += ref new wf::TypedEventHandler<xaml_controls::SplitView^, Platform::Object^>(
                [log](xaml_controls::SplitView^, Platform::Object^) { ++log->openingCount; });
            splitView->PaneOpened += ref new wf::TypedEventHandler<xaml_controls::SplitView^, Platform::Object^>(
                [log, openedEvent](xaml_controls::SplitView^, Platform::Object^) { ++log->openedCount; openedEvent->Set(); });
            splitView->PaneClosing += ref new wf::TypedEventHandler<xaml_controls::SplitView^, xaml_controls::SplitViewPaneClosingEventArgs^>(
                [log](xaml_controls::SplitView^, xaml_controls::SplitViewPaneClosingEventArgs^) { ++log->closingCount; });
            splitView->PaneClosed += ref new wf::TypedEventHandler<xaml_controls::SplitView^, Platform::Object^>(
                [log, closedEvent](xaml_controls::SplitView^, Platform::Object^) { ++log->closedCount; closedEvent->Set(); });
        }

        // Must be called on the UI thread.
        void VerifyPaneEventCounts(const std::shared_ptr<PaneEventLog>& log, int opening, int opened, int closing, int closed)
        {
            VERIFY_ARE_EQUAL(opening, log->openingCount);
            VERIFY_ARE_EQUAL(opened, log->openedCount);
            VERIFY_ARE_EQUAL(closing, log->closingCount);
            VERIFY_ARE_EQUAL(closed, log->closedCount);
        }

        // Closes the pane if a test exits early, so no pane (or its outer dismiss layer) stays open for later tests.
        auto CloseSplitViewCoveragePaneOnExit(xaml_controls::SplitView^ splitView)
        {
            return wil::scope_exit([splitView]()
            {
                try
                {
                    RunOnUIThread([splitView]()
                    {
                        try { splitView->IsPaneOpen = false; } catch (...) {}
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }
                catch (...) {}
            });
        }

        // Must be called on the UI thread.
        xaml_controls::SplitView^ CreateSplitViewInRoot(xaml_controls::SplitViewDisplayMode displayMode)
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<SplitView x:Name='splitView' Width='400' Height='300' OpenPaneLength='150' CompactPaneLength='48' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<SplitView.Pane><Button Content='Pane'/></SplitView.Pane>"
                L"<Border Background='Purple'/>"
                L"</SplitView>"
                L"</Grid>"));

            auto splitView = safe_cast<xaml_controls::SplitView^>(root->FindName(L"splitView"));
            splitView->DisplayMode = displayMode;
            TestServices::WindowHelper->WindowContent = root;
            return splitView;
        }

        // Must be called on the UI thread: current state of the DisplayModeStates group of the template root.
        void VerifyDisplayModeState(xaml_controls::SplitView^ splitView, const wchar_t* expectedStateName)
        {
            auto templateRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(splitView, 0));
            Platform::String^ actual = L"<no group>";
            auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
            for (unsigned int i = 0; i < groups->Size; ++i)
            {
                auto group = groups->GetAt(i);
                if (Platform::String::CompareOrdinal(group->Name, L"DisplayModeStates") == 0)
                {
                    actual = group->CurrentState ? group->CurrentState->Name : ref new Platform::String(L"<no current state>");
                }
            }
            LOG_OUTPUT(L"DisplayModeStates current state: %s", actual->Data());
            VERIFY_ARE_EQUAL(ref new Platform::String(expectedStateName), actual);
        }

        bool AreClose(float expected, float actual)
        {
            return std::abs(expected - actual) <= 1.0f;
        }

        // Must be called on the UI thread. Bounds of the element in XamlRoot coordinates.
        wf::Rect GetBoundsInRoot(xaml::FrameworkElement^ element)
        {
            return element->TransformToVisual(nullptr)->TransformBounds(
                wf::Rect(0, 0, static_cast<float>(element->ActualWidth), static_cast<float>(element->ActualHeight)));
        }

        const wchar_t c_templateWithoutStates[] =
            L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='SplitView'>"
            L"<Grid x:Name='NoStatesRoot' Background='{TemplateBinding Background}'/>"
            L"</ControlTemplate>";

        // A DisplayModeStates group with every state the SplitView goes to, without storyboards.
        const wchar_t c_templateWithStates[] =
            L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='SplitView'>"
            L"<Grid x:Name='StatesRoot' Background='{TemplateBinding Background}'>"
            L"<VisualStateManager.VisualStateGroups>"
            L"<VisualStateGroup x:Name='DisplayModeStates'>"
            L"<VisualState x:Name='Closed'/><VisualState x:Name='ClosedCompactLeft'/><VisualState x:Name='ClosedCompactRight'/>"
            L"<VisualState x:Name='OpenOverlayLeft'/><VisualState x:Name='OpenOverlayRight'/>"
            L"<VisualState x:Name='OpenInlineLeft'/><VisualState x:Name='OpenInlineRight'/>"
            L"<VisualState x:Name='OpenCompactOverlayLeft'/><VisualState x:Name='OpenCompactOverlayRight'/>"
            L"</VisualStateGroup>"
            L"</VisualStateManager.VisualStateGroups>"
            L"</Grid>"
            L"</ControlTemplate>";

        // Shows the pane and the content in a Border each, like the default template.
        const wchar_t c_templateWithBorders[] =
            L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='SplitView'>"
            L"<Grid>"
            L"<Border x:Name='PaneHost' Width='150' HorizontalAlignment='Left' Child='{TemplateBinding Pane}'/>"
            L"<Border x:Name='ContentHost' Margin='150,0,0,0' Child='{TemplateBinding Content}'/>"
            L"</Grid>"
            L"</ControlTemplate>";

        // Hands the pane and the content on to another SplitView. The outer one keeps it as its PaneRoot part.
        const wchar_t c_templateWithSplitView[] =
            L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='SplitView'>"
            L"<SplitView x:Name='PaneRoot' DisplayMode='Inline' IsPaneOpen='True' OpenPaneLength='150' Pane='{TemplateBinding Pane}' Content='{TemplateBinding Content}'/>"
            L"</ControlTemplate>";

        // Must be called on the UI thread.
        xaml_controls::ControlTemplate^ LoadSplitViewTemplate(const wchar_t* markup)
        {
            return safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
        }

        // Must be called on the UI thread.
        xaml_controls::Button^ CreateButton(const wchar_t* text)
        {
            auto button = ref new xaml_controls::Button();
            button->Content = ref new Platform::String(text);
            return button;
        }

        // A SplitView, and the buttons that the test uses as its Pane and Content.
        struct RetemplatedSplitView
        {
            xaml_controls::SplitView^ splitView = nullptr;
            xaml_controls::Button^ pane = nullptr;
            xaml_controls::Button^ content = nullptr;
        };

        // Must be called on the UI thread.
        void SetPaneAndContent(const RetemplatedSplitView& scene)
        {
            scene.splitView->Pane = scene.pane;
            scene.splitView->Content = scene.content;
        }

        // Shows a SplitView with an open Inline pane in the window. Without markup it has its default template.
        RetemplatedSplitView LoadOpenSplitView(const wchar_t* templateMarkup, bool hasPaneAndContent)
        {
            RetemplatedSplitView scene;
            RunOnUIThread([&]()
            {
                scene.pane = CreateButton(L"Pane");
                scene.content = CreateButton(L"Content");
                scene.splitView = ref new xaml_controls::SplitView();
                scene.splitView->DisplayMode = xaml_controls::SplitViewDisplayMode::Inline;
                scene.splitView->IsPaneOpen = true;
                scene.splitView->OpenPaneLength = 150;
                scene.splitView->Width = 400;
                scene.splitView->Height = 300;
                if (templateMarkup != nullptr)
                {
                    scene.splitView->Template = LoadSplitViewTemplate(templateMarkup);
                }
                if (hasPaneAndContent)
                {
                    SetPaneAndContent(scene);
                }

                auto root = ref new xaml_controls::Grid();
                root->Children->Append(scene.splitView);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return scene;
        }

        // Must be called on the UI thread: the named part of the current template shows this very button.
        void VerifyShownInPart(xaml_controls::SplitView^ splitView, const wchar_t* partName, xaml_controls::Button^ button)
        {
            LOG_OUTPUT(L"Expected in %s", partName);
            auto part = TreeHelper::GetVisualChildByName(splitView, ref new Platform::String(partName));
            VERIFY_IS_NOT_NULL(part);
            VERIFY_IS_TRUE(TreeHelper::IsAncestorOf(part, button));
            VERIFY_IS_TRUE(button->ActualWidth > 0 && button->ActualHeight > 0);
        }

        // Runs the change and the layout pass after it, then checks that the named parts of the template show the two buttons of the test.
        template <typename TChange>
        void ChangeAndVerifyPaneAndContent(const RetemplatedSplitView& scene, const TChange& change, const wchar_t* panePartName, const wchar_t* contentPartName)
        {
            HRESULT hr = S_OK;
            RunOnUIThread([&]()
            {
                try
                {
                    change();
                    scene.splitView->UpdateLayout();
                }
                catch (Platform::Exception^ e)
                {
                    // A regular layout pass that fails ends the process, so don't let the next one try again.
                    hr = e->HResult;
                    TestServices::WindowHelper->WindowContent = nullptr;
                }
            });
            VERIFY_SUCCEEDED(hr, L"The change and the layout pass that applies the template");
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(scene.pane->Equals(scene.splitView->Pane));
                VERIFY_IS_TRUE(scene.content->Equals(scene.splitView->Content));
                VerifyShownInPart(scene.splitView, panePartName, scene.pane);
                VerifyShownInPart(scene.splitView, contentPartName, scene.content);
            });
        }
    }

    bool SplitViewCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SplitViewCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SplitViewCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void SplitViewCoverageIntegrationTests::BackButtonPressClosesOnlyLightDismissPane()
    {
        TestCleanupWrapper cleanup;

        struct BackButtonCase
        {
            xaml_controls::SplitViewDisplayMode displayMode;
            bool isLightDismissible;
            const wchar_t* name;
        };

        const BackButtonCase cases[] =
        {
            { xaml_controls::SplitViewDisplayMode::Overlay, true, L"Overlay" },
            { xaml_controls::SplitViewDisplayMode::CompactOverlay, true, L"CompactOverlay" },
            { xaml_controls::SplitViewDisplayMode::Inline, false, L"Inline" },
            { xaml_controls::SplitViewDisplayMode::CompactInline, false, L"CompactInline" },
        };

        for (const auto& testCase : cases)
        {
            LOG_OUTPUT(L"DisplayMode=%s", testCase.name);

            xaml_controls::SplitView^ splitView = nullptr;
            auto log = std::make_shared<PaneEventLog>();
            auto openedEvent = std::make_shared<Event>();
            auto closedEvent = std::make_shared<Event>();

            RunOnUIThread([&]()
            {
                splitView = CreateSplitViewInRoot(testCase.displayMode);
                AttachPaneEventLog(splitView, log, openedEvent, closedEvent);
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_NOT_NULL(splitView);
            auto closePane = CloseSplitViewCoveragePaneOnExit(splitView);

            LOG_OUTPUT(L"A press on a closed pane is not handled and changes nothing.");
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(splitView->IsPaneOpen);
                VERIFY_IS_FALSE(BackButtonHelper::PressBackButton(splitView));
                VERIFY_IS_FALSE(splitView->IsPaneOpen);
                VERIFY_ARE_EQUAL(testCase.displayMode, splitView->DisplayMode);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VerifyPaneEventCounts(log, 0, 0, 0, 0); });

            RunOnUIThread([&]() { splitView->IsPaneOpen = true; });
            openedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(splitView->IsPaneOpen);
                VerifyPaneEventCounts(log, 1, 1, 0, 0);
            });

            bool handled = !testCase.isLightDismissible;
            RunOnUIThread([&]() { handled = BackButtonHelper::PressBackButton(splitView); });

            // A light-dismissible pane handles the press and closes; any other pane ignores it and stays open.
            // A second press is not handled in either case.
            const int closeCount = testCase.isLightDismissible ? 1 : 0;
            VERIFY_ARE_EQUAL(testCase.isLightDismissible, handled);
            if (testCase.isLightDismissible)
            {
                closedEvent->WaitForDefault();
            }
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(!testCase.isLightDismissible, splitView->IsPaneOpen);
                VERIFY_ARE_EQUAL(testCase.displayMode, splitView->DisplayMode);
                VerifyPaneEventCounts(log, 1, 1, closeCount, closeCount);

                VERIFY_IS_FALSE(BackButtonHelper::PressBackButton(splitView));
                VERIFY_ARE_EQUAL(!testCase.isLightDismissible, splitView->IsPaneOpen);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VerifyPaneEventCounts(log, 1, 1, closeCount, closeCount); });
        }
    }

    void SplitViewCoverageIntegrationTests::PaneBackgroundAndDependencyPropertyIdentifiers()
    {
        TestCleanupWrapper cleanup;
        using xaml_controls::SplitView;

        SplitView^ splitView = nullptr;
        xaml_media::SolidColorBrush^ firstBrush = nullptr;
        xaml_media::SolidColorBrush^ secondBrush = nullptr;

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Every static dependency property identifier is available and distinct.");
            xaml::DependencyProperty^ identifiers[] =
            {
                SplitView::ContentProperty,
                SplitView::PaneProperty,
                SplitView::IsPaneOpenProperty,
                SplitView::OpenPaneLengthProperty,
                SplitView::CompactPaneLengthProperty,
                SplitView::PanePlacementProperty,
                SplitView::DisplayModeProperty,
                SplitView::TemplateSettingsProperty,
                SplitView::PaneBackgroundProperty,
                SplitView::LightDismissOverlayModeProperty,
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

            // Reading an identifier twice returns the same identifier.
            VERIFY_ARE_EQUAL(GetIdentity(SplitView::PaneBackgroundProperty), GetIdentity(identifiers[8]));

            splitView = ref new SplitView();
            auto content = ref new xaml_controls::Border();
            auto pane = ref new xaml_controls::Grid();
            firstBrush = ref new xaml_media::SolidColorBrush(::Windows::UI::Color{ 255, 255, 165, 0 });
            secondBrush = ref new xaml_media::SolidColorBrush(::Windows::UI::Color{ 255, 0, 128, 128 });

            splitView->Content = content;
            splitView->Pane = pane;
            splitView->OpenPaneLength = 200;
            splitView->CompactPaneLength = 48;
            splitView->PanePlacement = xaml_controls::SplitViewPanePlacement::Right;
            splitView->LightDismissOverlayMode = xaml_controls::LightDismissOverlayMode::On;
            splitView->PaneBackground = firstBrush;

            LOG_OUTPUT(L"Values written through the typed setters are read back through the identifiers.");
            VERIFY_ARE_EQUAL(GetIdentity(content), GetIdentity(splitView->GetValue(SplitView::ContentProperty)));
            VERIFY_ARE_EQUAL(GetIdentity(content), GetIdentity(splitView->Content));
            VERIFY_ARE_EQUAL(GetIdentity(pane), GetIdentity(splitView->GetValue(SplitView::PaneProperty)));
            VERIFY_ARE_EQUAL(GetIdentity(pane), GetIdentity(splitView->Pane));
            VERIFY_ARE_EQUAL(200.0, safe_cast<double>(splitView->GetValue(SplitView::OpenPaneLengthProperty)));
            VERIFY_ARE_EQUAL(xaml_controls::SplitViewPanePlacement::Right,
                safe_cast<xaml_controls::SplitViewPanePlacement>(splitView->GetValue(SplitView::PanePlacementProperty)));
            VERIFY_ARE_EQUAL(xaml_controls::LightDismissOverlayMode::On,
                safe_cast<xaml_controls::LightDismissOverlayMode>(splitView->GetValue(SplitView::LightDismissOverlayModeProperty)));
            VERIFY_ARE_EQUAL(GetIdentity(firstBrush), GetIdentity(splitView->GetValue(SplitView::PaneBackgroundProperty)));
            VERIFY_ARE_EQUAL(GetIdentity(firstBrush), GetIdentity(splitView->PaneBackground));

            LOG_OUTPUT(L"TemplateSettings is the same object through the identifier and reflects the pane lengths.");
            auto templateSettings = splitView->TemplateSettings;
            VERIFY_IS_NOT_NULL(templateSettings);
            VERIFY_ARE_EQUAL(GetIdentity(templateSettings), GetIdentity(splitView->GetValue(SplitView::TemplateSettingsProperty)));
            VERIFY_ARE_EQUAL(200.0, templateSettings->OpenPaneLength);
            VERIFY_ARE_EQUAL(-200.0, templateSettings->NegativeOpenPaneLength);
            VERIFY_ARE_EQUAL(152.0, templateSettings->OpenPaneLengthMinusCompactLength);
            VERIFY_ARE_EQUAL(-152.0, templateSettings->NegativeOpenPaneLengthMinusCompactLength);
            VERIFY_ARE_EQUAL(200.0, templateSettings->OpenPaneGridLength.Value);
            VERIFY_ARE_EQUAL(xaml::GridUnitType::Pixel, templateSettings->OpenPaneGridLength.GridUnitType);
            VERIFY_ARE_EQUAL(48.0, templateSettings->CompactPaneGridLength.Value);
            VERIFY_ARE_EQUAL(xaml::GridUnitType::Pixel, templateSettings->CompactPaneGridLength.GridUnitType);

            LOG_OUTPUT(L"A PaneBackground written through the identifier is read back through the typed getter; nothing else changes.");
            splitView->SetValue(SplitView::PaneBackgroundProperty, secondBrush);
            VERIFY_ARE_EQUAL(GetIdentity(secondBrush), GetIdentity(splitView->PaneBackground));
            VERIFY_ARE_NOT_EQUAL(GetIdentity(firstBrush), GetIdentity(splitView->PaneBackground));
            VERIFY_ARE_EQUAL(GetIdentity(content), GetIdentity(splitView->Content));
            VERIFY_ARE_EQUAL(GetIdentity(pane), GetIdentity(splitView->Pane));
            VERIFY_ARE_EQUAL(200.0, splitView->OpenPaneLength);
            VERIFY_ARE_EQUAL(xaml_controls::SplitViewPanePlacement::Right, splitView->PanePlacement);

            TestServices::WindowHelper->WindowContent = splitView;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The pane area uses PaneBackground; a typed null write stores a local null value.");
            auto paneRoot = dynamic_cast<xaml_controls::Panel^>(TreeHelper::GetVisualChildByName(splitView, L"PaneRoot"));
            VERIFY_IS_NOT_NULL(paneRoot);
            VERIFY_ARE_EQUAL(GetIdentity(secondBrush), GetIdentity(paneRoot->Background));

            splitView->PaneBackground = nullptr;
            VERIFY_IS_NULL(splitView->PaneBackground);
            VERIFY_IS_NULL(splitView->GetValue(SplitView::PaneBackgroundProperty));
            VERIFY_ARE_NOT_EQUAL(GetIdentity(xaml::DependencyProperty::UnsetValue),
                GetIdentity(splitView->ReadLocalValue(SplitView::PaneBackgroundProperty)));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto paneRoot = dynamic_cast<xaml_controls::Panel^>(TreeHelper::GetVisualChildByName(splitView, L"PaneRoot"));
            VERIFY_IS_NOT_NULL(paneRoot);
            VERIFY_IS_NULL(paneRoot->Background);

            LOG_OUTPUT(L"Clearing the local value leaves the typed getter and GetValue in agreement.");
            splitView->ClearValue(SplitView::PaneBackgroundProperty);
            VERIFY_ARE_EQUAL(GetIdentity(xaml::DependencyProperty::UnsetValue),
                GetIdentity(splitView->ReadLocalValue(SplitView::PaneBackgroundProperty)));
            VERIFY_ARE_EQUAL(GetIdentity(splitView->GetValue(SplitView::PaneBackgroundProperty)), GetIdentity(splitView->PaneBackground));
            VERIFY_ARE_NOT_EQUAL(GetIdentity(secondBrush), GetIdentity(splitView->PaneBackground));
        });
    }

    void SplitViewCoverageIntegrationTests::RetemplatingAfterPaneOpenKeepsPaneEvents()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::SplitView^ splitView = nullptr;
        auto log = std::make_shared<PaneEventLog>();
        auto openedEvent = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();
            splitView = ref new xaml_controls::SplitView();
            splitView->DisplayMode = xaml_controls::SplitViewDisplayMode::Inline;
            splitView->Width = 400;
            splitView->Height = 300;
            splitView->Pane = ref new xaml_controls::Button();
            AttachPaneEventLog(splitView, log, openedEvent, closedEvent);
            root->Children->Append(splitView);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(splitView);
        auto closePane = CloseSplitViewCoveragePaneOnExit(splitView);

        // Opens and closes the pane once; expectedCount is the number of opens/closes afterwards. With a template
        // that has a DisplayModeStates group, also checks the group's state while open and after closing.
        auto openAndClose = [&](int expectedCount, bool hasDisplayModeStates)
        {
            RunOnUIThread([&]() { splitView->IsPaneOpen = true; });
            openedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(splitView->IsPaneOpen);
                VerifyPaneEventCounts(log, expectedCount, expectedCount, expectedCount - 1, expectedCount - 1);
                if (hasDisplayModeStates)
                {
                    VerifyDisplayModeState(splitView, L"OpenInlineLeft");
                }
            });

            RunOnUIThread([&]() { splitView->IsPaneOpen = false; });
            closedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(splitView->IsPaneOpen);
                VerifyPaneEventCounts(log, expectedCount, expectedCount, expectedCount, expectedCount);
                if (hasDisplayModeStates)
                {
                    VerifyDisplayModeState(splitView, L"Closed");
                }
            });
        };

        auto applyTemplate = [&](const wchar_t* markup, Platform::String^ rootName)
        {
            RunOnUIThread([&]()
            {
                splitView->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto templateRoot = TreeHelper::GetVisualChildByName(splitView, rootName);
                VERIFY_IS_NOT_NULL(templateRoot);
                VERIFY_ARE_EQUAL(GetIdentity(templateRoot), GetIdentity(xaml_media::VisualTreeHelper::GetChild(splitView, 0)));
            });
        };

        LOG_OUTPUT(L"Default template.");
        openAndClose(1, false);

        LOG_OUTPUT(L"Template with its own DisplayModeStates group.");
        applyTemplate(c_templateWithStates, L"StatesRoot");
        openAndClose(2, true);

        LOG_OUTPUT(L"Template without a DisplayModeStates group.");
        applyTemplate(c_templateWithoutStates, L"NoStatesRoot");
        openAndClose(3, false);

        LOG_OUTPUT(L"No late duplicate events arrive.");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VerifyPaneEventCounts(log, 3, 3, 3, 3); });
    }

    void SplitViewCoverageIntegrationTests::NewTemplateShowsPaneAndContent()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadOpenSplitView(nullptr, true /*hasPaneAndContent*/);

        LOG_OUTPUT(L"Another template instead of the default one.");
        ChangeAndVerifyPaneAndContent(scene, [&]()
        {
            scene.splitView->Template = LoadSplitViewTemplate(c_templateWithBorders);
        }, L"PaneHost", L"ContentHost");

        LOG_OUTPUT(L"Back to the default template.");
        ChangeAndVerifyPaneAndContent(scene, [&]()
        {
            scene.splitView->ClearValue(xaml_controls::Control::TemplateProperty);
        }, L"PaneRoot", L"ContentRoot");

        LOG_OUTPUT(L"A Style with another template.");
        ChangeAndVerifyPaneAndContent(scene, [&]()
        {
            const std::wstring markup =
                std::wstring(L"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='SplitView'><Setter Property='Template'><Setter.Value>") +
                c_templateWithBorders +
                L"</Setter.Value></Setter></Style>";
            scene.splitView->Style = safe_cast<xaml::Style^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
        }, L"PaneHost", L"ContentHost");
    }

    void SplitViewCoverageIntegrationTests::NewTemplateOutsideOfTreeShowsPaneAndContent()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadOpenSplitView(nullptr, true /*hasPaneAndContent*/);

        xaml_controls::Grid^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::Grid^>(scene.splitView->Parent);
            root->Children->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        ChangeAndVerifyPaneAndContent(scene, [&]()
        {
            scene.splitView->Template = LoadSplitViewTemplate(c_templateWithBorders);
            root->Children->Append(scene.splitView);
        }, L"PaneHost", L"ContentHost");
    }

    void SplitViewCoverageIntegrationTests::OldTemplateThatStaysAliveGivesPaneBack()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadOpenSplitView(c_templateWithBorders, true /*hasPaneAndContent*/);

        xaml_controls::Border^ oldPaneHost = nullptr;
        xaml_controls::Border^ oldContentHost = nullptr;
        RunOnUIThread([&]()
        {
            oldPaneHost = safe_cast<xaml_controls::Border^>(TreeHelper::GetVisualChildByName(scene.splitView, L"PaneHost"));
            oldContentHost = safe_cast<xaml_controls::Border^>(TreeHelper::GetVisualChildByName(scene.splitView, L"ContentHost"));
            VERIFY_IS_TRUE(scene.pane->Equals(oldPaneHost->Child));
            VERIFY_IS_TRUE(scene.content->Equals(oldContentHost->Child));
        });

        LOG_OUTPUT(L"The new template gets both, although the test keeps the Borders of the old one.");
        ChangeAndVerifyPaneAndContent(scene, [&]()
        {
            scene.splitView->Template = LoadSplitViewTemplate(c_templateWithBorders);
        }, L"PaneHost", L"ContentHost");

        LOG_OUTPUT(L"The next pane goes to the new template too.");
        ChangeAndVerifyPaneAndContent(scene, [&]()
        {
            scene.pane = CreateButton(L"Next pane");
            scene.splitView->Pane = scene.pane;
        }, L"PaneHost", L"ContentHost");

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(oldPaneHost->Child);
            VERIFY_IS_NULL(oldContentHost->Child);
        });
    }

    void SplitViewCoverageIntegrationTests::PaneSetRightAfterNewTemplateIsShown()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadOpenSplitView(nullptr, false /*hasPaneAndContent*/);

        // SplitView holds parts of the old template until the next layout pass has applied the new one.
        ChangeAndVerifyPaneAndContent(scene, [&]()
        {
            scene.splitView->Template = LoadSplitViewTemplate(c_templateWithBorders);
            SetPaneAndContent(scene);
        }, L"PaneHost", L"ContentHost");
    }

    void SplitViewCoverageIntegrationTests::NewTemplateGetsPaneBackFromSplitViewInOldTemplate()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadOpenSplitView(c_templateWithSplitView, true /*hasPaneAndContent*/);

        ChangeAndVerifyPaneAndContent(scene, [&]()
        {
            scene.splitView->Template = LoadSplitViewTemplate(c_templateWithBorders);
        }, L"PaneHost", L"ContentHost");
    }

    void SplitViewCoverageIntegrationTests::OuterDismissLayerTracksSplitViewEdges()
    {
        TestCleanupWrapper cleanup;

        // The outer dismiss layer covers the window outside the SplitView. In this window the first placement
        // (Margin 100) leaves 100 px of outside area on every side.
        const float windowWidth = 600;
        const float windowHeight = 500;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(windowWidth, windowHeight));

        enum { Top, Left, Right, Bottom, ButtonCount };
        xaml_controls::SplitView^ splitView = nullptr;
        xaml_controls::Button^ buttons[ButtonCount] = {};
        auto log = std::make_shared<PaneEventLog>();
        auto clicks = std::make_shared<std::vector<int>>(ButtonCount, 0);
        auto openedEvent = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<SplitView x:Name='splitView' DisplayMode='Overlay' PanePlacement='Left' OpenPaneLength='200' Margin='100'>"
                L"<SplitView.Pane>"
                L"<Grid>"
                L"<Button x:Name='topButton' Content='T' Width='40' Height='40' Margin='260,40,0,0' HorizontalAlignment='Left' VerticalAlignment='Top'/>"
                L"<Button x:Name='leftButton' Content='L' Width='40' Height='40' Margin='40,240,0,0' HorizontalAlignment='Left' VerticalAlignment='Top'/>"
                L"<Button x:Name='rightButton' Content='R' Width='40' Height='40' Margin='540,240,0,0' HorizontalAlignment='Left' VerticalAlignment='Top'/>"
                L"<Button x:Name='bottomButton' Content='B' Width='40' Height='40' Margin='260,330,0,0' HorizontalAlignment='Left' VerticalAlignment='Top'/>"
                L"</Grid>"
                L"</SplitView.Pane>"
                L"<Border Background='Purple'/>"
                L"</SplitView>"
                L"</Grid>"));

            splitView = safe_cast<xaml_controls::SplitView^>(root->FindName(L"splitView"));
            AttachPaneEventLog(splitView, log, openedEvent, closedEvent);

            const wchar_t* names[ButtonCount] = { L"topButton", L"leftButton", L"rightButton", L"bottomButton" };
            for (int i = 0; i < ButtonCount; ++i)
            {
                buttons[i] = safe_cast<xaml_controls::Button^>(root->FindName(ref new Platform::String(names[i])));
                buttons[i]->Click += ref new xaml::RoutedEventHandler([clicks, i](Platform::Object^, xaml::RoutedEventArgs^) { ++(*clicks)[i]; });
            }

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(splitView);
        auto closePane = CloseSplitViewCoveragePaneOnExit(splitView);

        auto verifySplitViewBounds = [&](float x, float y, float width, float height)
        {
            RunOnUIThread([&]()
            {
                const auto bounds = GetBoundsInRoot(splitView);
                LOG_OUTPUT(L"SplitView bounds: (%f, %f) %f x %f", bounds.X, bounds.Y, bounds.Width, bounds.Height);
                VERIFY_IS_TRUE(AreClose(x, bounds.X));
                VERIFY_IS_TRUE(AreClose(y, bounds.Y));
                VERIFY_IS_TRUE(AreClose(width, bounds.Width));
                VERIFY_IS_TRUE(AreClose(height, bounds.Height));
                VERIFY_IS_FALSE(splitView->IsPaneOpen);
            });
        };

        auto openPane = [&]()
        {
            RunOnUIThread([&]() { splitView->IsPaneOpen = true; });
            openedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VERIFY_IS_TRUE(splitView->IsPaneOpen); });
        };

        // UI thread only: the button's center lies strictly inside the given window area.
        auto verifyCenterInside = [&](int index, float left, float top, float right, float bottom)
        {
            const auto bounds = GetBoundsInRoot(buttons[index]);
            const float x = bounds.X + bounds.Width / 2;
            const float y = bounds.Y + bounds.Height / 2;
            LOG_OUTPUT(L"Button %d center: (%f, %f)", index, x, y);
            VERIFY_IS_TRUE(x > left && x < right && y > top && y < bottom);
        };

        // The click reaches the pane button and the pane stays open.
        auto clickPaneButton = [&](int index, int expectedClosingCount)
        {
            const int clicksBefore = (*clicks)[index];
            TestServices::InputHelper->LeftMouseClick(buttons[index]);
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(clicksBefore + 1, (*clicks)[index]);
                VERIFY_IS_TRUE(splitView->IsPaneOpen);
                VERIFY_ARE_EQUAL(expectedClosingCount, log->closingCount);
            });
        };

        // A click on a window point outside the SplitView light-dismisses the pane without clicking any button.
        auto clickOutsideAndVerifyDismissed = [&](wf::Point point, int expectedCloseCount)
        {
            const std::vector<int> clicksBefore = *clicks;
            TestServices::InputHelper->LeftMouseClick(point);
            closedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(splitView->IsPaneOpen);
                VERIFY_ARE_EQUAL(expectedCloseCount, log->closingCount);
                VERIFY_ARE_EQUAL(expectedCloseCount, log->closedCount);
                for (int i = 0; i < ButtonCount; ++i)
                {
                    VERIFY_ARE_EQUAL(clicksBefore[i], (*clicks)[i]);
                }
            });
        };

        LOG_OUTPUT(L"Placement A: outside area on every side; a click in the top one light-dismisses the pane.");
        verifySplitViewBounds(100, 100, 400, 300);
        openPane();
        clickOutsideAndVerifyDismissed(wf::Point(50, 50), 1);

        LOG_OUTPUT(L"Placement B: past the top, left and right window edges; only a bottom outside area remains.");
        RunOnUIThread([&]()
        {
            splitView->Margin = xaml::ThicknessHelper::FromLengths(-10, -10, -10, 100);
            splitView->OpenPaneLength = 620;
        });
        TestServices::WindowHelper->WaitForIdle();
        verifySplitViewBounds(-10, -10, 620, 410);
        openPane();

        RunOnUIThread([&]()
        {
            // Each button lies where placement A had outside area.
            verifyCenterInside(Top, 100, 0, 500, 100);
            verifyCenterInside(Left, 0, 100, 100, 400);
            verifyCenterInside(Right, 500, 100, windowWidth, 400);
        });

        clickPaneButton(Top, 1);
        clickPaneButton(Left, 1);
        clickPaneButton(Right, 1);
        clickOutsideAndVerifyDismissed(wf::Point(300, 450), 2);

        LOG_OUTPUT(L"Placement C: past the left, right and bottom window edges; only a top outside area remains.");
        RunOnUIThread([&]() { splitView->Margin = xaml::ThicknessHelper::FromLengths(-10, 100, -10, -10); });
        TestServices::WindowHelper->WaitForIdle();
        verifySplitViewBounds(-10, 100, 620, 410);
        openPane();

        RunOnUIThread([&]()
        {
            // The bottom button lies where placement B had outside area; left and right where placement A had.
            verifyCenterInside(Bottom, 100, 400, 500, windowHeight);
            verifyCenterInside(Left, 0, 100, 100, 400);
            verifyCenterInside(Right, 500, 100, windowWidth, 400);
        });

        clickPaneButton(Bottom, 2);
        clickPaneButton(Left, 2);
        clickPaneButton(Right, 2);

        LOG_OUTPUT(L"A click in the top outside area, which placement B did not have, light-dismisses the pane.");
        clickOutsideAndVerifyDismissed(wf::Point(300, 50), 3);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, (*clicks)[Top]);
            VERIFY_ARE_EQUAL(2, (*clicks)[Left]);
            VERIFY_ARE_EQUAL(2, (*clicks)[Right]);
            VERIFY_ARE_EQUAL(1, (*clicks)[Bottom]);
            VerifyPaneEventCounts(log, 3, 3, 3, 3);
        });
    }

} } } } } }
