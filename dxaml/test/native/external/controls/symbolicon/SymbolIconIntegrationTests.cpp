// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>
#include <FileLoader.h>
#include <TreeHelper.h>
#include <WUCRenderingScopeGuard.h>
#include "SymbolIconIntegrationTests.h"

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace MockDComp;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SymbolIcon {

    bool SymbolIconIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SymbolIconIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SymbolIconIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void SymbolIconIntegrationTests::CanInstantiate()
    {
        Generic::DependencyObjectTests<xaml_controls::SymbolIcon>::CanInstantiate();
    }

    void SymbolIconIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        Generic::FrameworkElementTests<xaml_controls::SymbolIcon>::CanEnterAndLeaveLiveTree();
    }

    void SymbolIconIntegrationTests::CanSetAndGetSymbolProperty()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]
        {
            auto symbolIcon = ref new xaml_controls::SymbolIcon();
            VERIFY_ARE_EQUAL(symbolIcon->Symbol, xaml_controls::Symbol::Emoji);

            auto symbol = xaml_controls::Symbol::HangUp;
            symbolIcon->Symbol = symbol;
            VERIFY_ARE_EQUAL(symbolIcon->Symbol, symbol);
        });
    }

    void SymbolIconIntegrationTests::CanCreateFromXamlUsingTypeConverter()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]
        {
            auto button = safe_cast<xaml_controls::AppBarButton^>(
                xaml_markup::XamlReader::Load(L"<AppBarButton xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Icon='Video'/>"));

            VERIFY_IS_NOT_NULL(button->Icon);

            auto symbolIcon = safe_cast<xaml_controls::SymbolIcon^>(button->Icon);
            VERIFY_ARE_EQUAL(symbolIcon->Symbol, xaml_controls::Symbol::Video);
        });
    }

    void SymbolIconIntegrationTests::VerifySymbolGlyphText()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::SymbolIcon^ symbolIcon;
        xaml_controls::TextBlock^ textBlock = nullptr;
        WEX::Common::String perfOptIn;
        VERIFY_SUCCEEDED(WEX::TestExecution::TestData::TryGetValue(L"PerfOptIn", perfOptIn));
        const bool noGrid = perfOptIn.CompareNoCase(L"true") == 0 ||
            xaml_settings::XamlOptionalChanges::IsChangeEnabled(xaml_settings::XamlChangeId::SymbolIconNoGridOptimization);

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" >
                        <SymbolIcon x:Name="symbolIcon" Symbol="Accept" VerticalAlignment="Center" HorizontalAlignment="Center" />
                    </Grid>)"));

            symbolIcon = safe_cast<xaml_controls::SymbolIcon^>(rootPanel->FindName(L"symbolIcon"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(symbolIcon));
            auto child = xaml_media::VisualTreeHelper::GetChild(symbolIcon, 0);
            if (noGrid)
            {
                textBlock = dynamic_cast<xaml_controls::TextBlock^>(child);
            }
            else
            {
                auto grid = safe_cast<xaml_controls::Grid^>(child);
                VERIFY_ARE_EQUAL(1u, grid->Children->Size);
                VERIFY_ARE_EQUAL(0, safe_cast<xaml_media::SolidColorBrush^>(grid->Background)->Color.A);
                textBlock = safe_cast<xaml_controls::TextBlock^>(grid->Children->GetAt(0));
            }

            VERIFY_IS_NOT_NULL(textBlock);
            if (!textBlock)
            {
                return;
            }
            
            auto actualGlyph = textBlock->Text;
            auto expectedGlyph = ref new Platform::String(L"\uE8FB");

            LOG_OUTPUT(L"Expected glyph: %s", expectedGlyph->Data());
            LOG_OUTPUT(L"Actual glyph: %s", actualGlyph->Data());

            VERIFY_ARE_EQUAL(textBlock->Text, expectedGlyph);

            symbolIcon->Symbol = xaml_controls::Symbol::Cancel;
        });
        if (!textBlock)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"\uE711"), textBlock->Text);
            symbolIcon->Width = 80;
            symbolIcon->Height = 80;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(textBlock, TreeHelper::GetVisualChildByType<xaml_controls::TextBlock>(symbolIcon));
            VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(symbolIcon));

            // Only the legacy transparent Grid hits the blank area above the centered text.
            wf::Point blankPoint = { 1, 1 };
            auto hostPoint = symbolIcon->TransformToVisual(nullptr)->TransformPoint(blankPoint);
            auto hits = xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(hostPoint, symbolIcon)->First();
            VERIFY_ARE_EQUAL(!noGrid, hits->HasCurrent);

            symbolIcon->Symbol = xaml_controls::Symbol::Target;
            LOG_OUTPUT(L"Target glyph: expected U+E81D, actual U+%04X", textBlock->Text->Data()[0]);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"\uE81D"), textBlock->Text);
        });
    }

    void SymbolIconIntegrationTests::VerifyInheritedProperties()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ parent;
        xaml_controls::SymbolIcon^ symbolIcon;
        xaml_controls::TextBlock^ textBlock;

        RunOnUIThread([&]
        {
            parent = safe_cast<xaml_controls::Button^>(xaml_markup::XamlReader::Load(
                LR"(<Button xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                            Foreground="{ThemeResource SystemControlForegroundBaseHighBrush}"
                            FontSize="32" FontFamily="Arial" FontStyle="Italic" FontWeight="Bold"
                            FlowDirection="RightToLeft" Language="ar-SA" RequestedTheme="Light">
                        <Button.Template>
                            <ControlTemplate TargetType="Button">
                                <SymbolIcon Symbol="Accept" />
                            </ControlTemplate>
                        </Button.Template>
                    </Button>)"));
            TestServices::WindowHelper->WindowContent = parent;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            symbolIcon = TreeHelper::GetVisualChildByType<xaml_controls::SymbolIcon>(parent);
            VERIFY_IS_NOT_NULL(symbolIcon);
            textBlock = TreeHelper::GetVisualChildByType<xaml_controls::TextBlock>(symbolIcon);
            VERIFY_IS_NOT_NULL(textBlock);
            VERIFY_ARE_EQUAL(parent->Foreground, symbolIcon->Foreground);
            VERIFY_ARE_EQUAL(parent->Foreground, textBlock->Foreground);
            VERIFY_ARE_EQUAL(xaml::FlowDirection::RightToLeft, textBlock->FlowDirection);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"ar-SA"), textBlock->Language);
            VERIFY_ARE_EQUAL(20.0, textBlock->FontSize);
            VERIFY_ARE_EQUAL(wut::FontStyle::Normal, textBlock->FontStyle);
            VERIFY_ARE_EQUAL(Microsoft::UI::Text::FontWeights::Normal.Weight, textBlock->FontWeight.Weight);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Segoe Fluent Icons,Segoe MDL2 Assets"), textBlock->FontFamily->Source);
            VERIFY_IS_FALSE(textBlock->IsTextScaleFactorEnabled);

            parent->RequestedTheme = xaml::ElementTheme::Dark;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(parent->Foreground, symbolIcon->Foreground);
            VERIFY_ARE_EQUAL(parent->Foreground, textBlock->Foreground);
            parent->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            parent->FlowDirection = xaml::FlowDirection::LeftToRight;
            parent->FontSize = 48;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            VERIFY_ARE_EQUAL(parent->Foreground, symbolIcon->Foreground);
            VERIFY_ARE_EQUAL(parent->Foreground, textBlock->Foreground);
            VERIFY_ARE_EQUAL(xaml::FlowDirection::LeftToRight, textBlock->FlowDirection);
            VERIFY_ARE_EQUAL(20.0, textBlock->FontSize);
        });
    }

    void SymbolIconIntegrationTests::VerifyAutoSuggestBoxFontSizeInheritance()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::AutoSuggestBox^ autoSuggestBox;

        RunOnUIThread([&]
        {
            autoSuggestBox = safe_cast<xaml_controls::AutoSuggestBox^>(xaml_markup::XamlReader::Load(
                LR"(<AutoSuggestBox xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                                    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
                                    QueryIcon="Find">
                        <AutoSuggestBox.Resources>
                            <x:Double x:Key="AutoSuggestBoxIconFontSize">28</x:Double>
                        </AutoSuggestBox.Resources>
                    </AutoSuggestBox>)"));
            TestServices::WindowHelper->WindowContent = autoSuggestBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            auto symbolIcon = safe_cast<xaml_controls::SymbolIcon^>(autoSuggestBox->QueryIcon);
            auto textBlock = TreeHelper::GetVisualChildByType<xaml_controls::TextBlock>(symbolIcon);
            VERIFY_IS_NOT_NULL(textBlock);
            VERIFY_ARE_EQUAL(28.0, textBlock->FontSize);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"\uE721"), textBlock->Text);
        });
    }

    void SymbolIconIntegrationTests::ValidateFootprint()
    {
        TestCleanupWrapper cleanup;

        double const expectedSymbolIconWidth = 20;
        double const expectedSymbolIconHeight = 20;

        xaml_controls::SymbolIcon^ symbolIcon;

        RunOnUIThread([&]()
        {
            auto rootPanel = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" >
                        <SymbolIcon x:Name="symbolIcon" Symbol="Accept" VerticalAlignment="Center" HorizontalAlignment="Center" />
                    </Grid>)"));

            symbolIcon = safe_cast<xaml_controls::SymbolIcon^>(rootPanel->FindName(L"symbolIcon"));

            TestServices::WindowHelper->WindowContent = rootPanel;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(expectedSymbolIconWidth, symbolIcon->ActualWidth);
            VERIFY_ARE_EQUAL(expectedSymbolIconHeight, symbolIcon->ActualHeight);
        });
    }

    void SymbolIconIntegrationTests::ValidateSymbolsRS3()
    {
        WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

        auto openedEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::CommandBar, Opened);

        xaml_controls::CommandBar^ bar;

        RunOnUIThread([&]()
        {
            bar = ref new xaml_controls::CommandBar();

            openedRegistration.Attach(bar, [&]() { openedEvent->Set(); });

            auto button1 = ref new xaml_controls::AppBarButton();
            button1->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Print);
            auto button2 = ref new xaml_controls::AppBarButton();
            button2->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::GlobalNavigationButton);
            auto button3 = ref new xaml_controls::AppBarButton();
            button3->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Share);
            auto button4 = ref new xaml_controls::AppBarButton();
            button4->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::XboxOneConsole);

            bar->PrimaryCommands->Append(button1);
            bar->PrimaryCommands->Append(button2);
            bar->PrimaryCommands->Append(button3);
            bar->PrimaryCommands->Append(button4);

            auto root = ref new xaml_controls::Grid();
            root->Children->Append(bar);

            TestServices::WindowHelper->WindowContent = root;

        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            bar->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        openedEvent->WaitForDefault();

        TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::SymbolIcon
