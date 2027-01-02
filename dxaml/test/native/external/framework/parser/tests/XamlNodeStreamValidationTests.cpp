// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <string>
#include "XamlNodeStreamValidationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    namespace
    {
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        // Test infrastructure enables EnforceXbfV2Stream for every test (text XAML is converted to an XBFv2
        // stream before loading), while the product default is disabled (text is written directly by the
        // ObjectWriter). Run each scenario on both routes.
        template <typename TBody>
        void RunOnBothParserRoutes(TBody body)
        {
            for (bool enforceXbfV2Stream : { true, false })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
                RunOnUIThread(body);
            }
        }
        // Loads markup that must be rejected and verifies the parse HRESULT plus every expected
        // fragment of the error message (the message names the offending type/member).
        void VerifyLoadFailsWithMessage(String^ markup, std::initializer_list<const wchar_t*> expectedFragments)
        {
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
            try
            {
                XamlReader::Load(markup);
            }
            catch (Exception^ e)
            {
                threw = true;
                hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    message = e->Message->Data();
                }
            }

            VERIFY_IS_TRUE(threw, L"Invalid markup must not load.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, hr);
            LOG_OUTPUT(L"Error message: %s", message.c_str());
            for (auto fragment : expectedFragments)
            {
                VERIFY_IS_TRUE(message.find(fragment) != std::wstring::npos, fragment);
            }
        }

    }

    bool XamlNodeStreamValidationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlNodeStreamValidationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlNodeStreamValidationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlNodeStreamValidationTests::UnknownElementReportsUnknownType()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Control: the same markup with a real element loads, so the failure is caused by the unknown type.
            auto grid = safe_cast<Grid^>(XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border /></Grid>"));
            VERIFY_ARE_EQUAL(1u, grid->Children->Size);

            VerifyLoadFailsWithMessage(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><NotARealType /></Grid>",
                { L"The type 'NotARealType' was not found" });
        });
    }

    void XamlNodeStreamValidationTests::UnknownElementInUnknownNamespaceReportsUnknownNamespace()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            VerifyLoadFailsWithMessage(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L"      xmlns:bogus='http://example.invalid/not-a-xaml-namespace'>"
                L"  <bogus:Widget />"
                L"</Grid>",
                { L"Widget", L"http://example.invalid/not-a-xaml-namespace", L"unknown namespace" });
        });
    }

    void XamlNodeStreamValidationTests::UnknownAttributeReportsUnknownProperty()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            VerifyLoadFailsWithMessage(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' NotARealProperty='1' />",
                { L"The property 'NotARealProperty' was not found in type 'Grid'" });
        });
    }

    void XamlNodeStreamValidationTests::UnknownAttachedAttributeReportsUnknownAttachableProperty()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Control: a real attached property on the same owner loads.
            auto grid = safe_cast<Grid^>(XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Grid.Row='1' />"));
            VERIFY_ARE_EQUAL(1, Grid::GetRow(grid));

            VerifyLoadFailsWithMessage(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Grid.NotARealAttachedProperty='1' />",
                { L"The attachable property 'NotARealAttachedProperty' was not found in type 'Grid'" });
        });
    }

    void XamlNodeStreamValidationTests::ContentOnTypeWithoutContentPropertyReportsCannotAddContent()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            VerifyLoadFailsWithMessage(
                // Text content after a real attribute. XamlPullParser rejects element content earlier with a different
                // error, and treats text with no preceding real property as text initialization of the type, so the
                // Width attribute is needed for the text to become unknown content that the node-stream validator reports.
                L"<Rectangle xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='10'>hello</Rectangle>",
                { L"Cannot add content to an object of type", L"Rectangle" });
        });
    }

    void XamlNodeStreamValidationTests::NonConstructibleNativeTypeIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto constructible = dynamic_cast<Border^>(XamlReader::Load(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' />"));
            VERIFY_IS_NOT_NULL(constructible);

            VerifyLoadFailsWithMessage(
                L"<UIElement xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' />",
                { L"UIElement" });
        });
    }

    void XamlNodeStreamValidationTests::DocumentTypeDeclarationIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validControl = safe_cast<Grid^>(XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border /></Grid>"));
            VERIFY_ARE_EQUAL(1u, validControl->Children->Size);
            VERIFY_IS_NOT_NULL(dynamic_cast<Border^>(validControl->Children->GetAt(0)));

            VerifyLoadFailsWithMessage(
                L"<!DOCTYPE Grid [<!ELEMENT Grid ANY>]>"
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border /></Grid>",
                { L"DTD was found but is prohibited" });
        });
    }

    void XamlNodeStreamValidationTests::WhitespaceIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // The parser strips the first two completely, but not the other two.
            VerifyLoadFailsWithMessage(L"\r\n\r\n", { L"[Line: 1 Position: 1]" });
            VerifyLoadFailsWithMessage(L"\t\t", { L"[Line: 1 Position: 1]" });
            VerifyLoadFailsWithMessage(L" ", { L"[Line: 1 Position: 2]" });
            VerifyLoadFailsWithMessage(L"\n", { L"[Line: 2 Position: 1]" });
        });
    }

    void XamlNodeStreamValidationTests::PropertyElementAtDocumentRootIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validTextBlock = safe_cast<TextBlock^>(XamlReader::Load(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <TextBlock.Text><x:String>valid nested property element</x:String></TextBlock.Text>"
                L"</TextBlock>"));
            VERIFY_ARE_EQUAL(StringReference(L"valid nested property element"), validTextBlock->Text);

            VerifyLoadFailsWithMessage(
                L"<TextBlock.Text xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  invalid root property element"
                L"</TextBlock.Text>",
                { L"A property element cannot be at the root of a document." });
        });
    }

    void XamlNodeStreamValidationTests::UnknownPropertyElementReportsUnknownPropertyOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validTextBlock = safe_cast<TextBlock^>(XamlReader::Load(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <TextBlock.Text>known property</TextBlock.Text>"
                L"</TextBlock>"));
            VERIFY_ARE_EQUAL(StringReference(L"known property"), validTextBlock->Text);

            VerifyLoadFailsWithMessage(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <TextBlock.NotARealProperty>invalid</TextBlock.NotARealProperty>"
                L"</TextBlock>",
                { L"'NotARealProperty'", L"'TextBlock'", L"[Line: 1 Position: 81]" });
        });
    }

    void XamlNodeStreamValidationTests::PropertyElementWithAttributeIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validBorder = safe_cast<Border^>(XamlReader::Load(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <Border.Child><TextBlock Text='valid child'/></Border.Child>"
                L"</Border>"));
            auto validChild = safe_cast<TextBlock^>(validBorder->Child);
            VERIFY_ARE_EQUAL(StringReference(L"valid child"), validChild->Text);

            VerifyLoadFailsWithMessage(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <Border.Child Background='Red'><TextBlock Text='invalid child'/></Border.Child>"
                L"</Border>",
                { L"Cannot set properties on property elements." });
        });
    }

    void XamlNodeStreamValidationTests::IgnoredNamespaceAttributeIsSkippedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            auto panel = safe_cast<StackPanel^>(XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:mc='http://schemas.openxmlformats.org/markup-compatibility/2006' "
                L"xmlns:vendor='urn:unit36a:ignored' mc:Ignorable='vendor'>"
                L"  <TextBlock vendor:Marker='ignored' Text='retained' />"
                L"</StackPanel>"));
            VERIFY_ARE_EQUAL(1u, panel->Children->Size);
            auto child = safe_cast<TextBlock^>(panel->Children->GetAt(0));
            VERIFY_ARE_EQUAL(StringReference(L"retained"), child->Text);
        });
    }

    void XamlNodeStreamValidationTests::UnknownNamespaceAttributeReportsUnknownPropertyOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            VerifyLoadFailsWithMessage(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:vendor='urn:unit36a:unknown' vendor:Caption='not-a-property' Text='control' />",
                { L"'Caption'", L"'TextBlock'" });
        });
    }

    void XamlNodeStreamValidationTests::UnknownAttachedOwnerReportsUnknownAttachablePropertyOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validAttachedProperty = safe_cast<Border^>(XamlReader::Load(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Grid.Row='2' />"));
            VERIFY_ARE_EQUAL(2, Grid::GetRow(validAttachedProperty));

            VerifyLoadFailsWithMessage(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"MissingOwner.MissingProperty='1' />",
                { L"'MissingProperty'", L"'MissingOwner'" });
        });
    }

    void XamlNodeStreamValidationTests::ConditionalXamlDirectiveIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto normalDirective = safe_cast<Border^>(XamlReader::Load(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' x:Name='ordinary' />"));
            VERIFY_ARE_EQUAL(StringReference(L"ordinary"), normalDirective->Name);

            VerifyLoadFailsWithMessage(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:conditionalX='http://schemas.microsoft.com/winfx/2006/xaml?IsApiContractPresent(Microsoft.UI.Xaml.WinUIContract, 8)' "
                L"conditionalX:Name='conditional' />",
                { L"Directive properties may not be conditionally declared." });
        });
    }

    void XamlNodeStreamValidationTests::TemplateBindingOnSimplePropertyIsRejectedOnXbfRoute()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        const wchar_t* invalidMarkup =
            L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
            L"  <Button.Template>"
            L"    <ControlTemplate TargetType='Button'><Grid Rotation='{TemplateBinding Width}'/></ControlTemplate>"
            L"  </Button.Template>"
            L"</Button>";

        for (bool enforceXbfV2Stream : { true, false })
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
            RunOnUIThread([&]()
            {
                // A TemplateBinding between dependency properties is applied.
                auto button = safe_cast<Button^>(XamlReader::Load(
                    L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Opacity='0.25'>"
                    L"  <Button.Template>"
                    L"    <ControlTemplate TargetType='Button'><Grid Opacity='{TemplateBinding Opacity}'/></ControlTemplate>"
                    L"  </Button.Template>"
                    L"</Button>"));
                auto host = ref new Canvas();
                host->Children->Append(button);
                VERIFY_IS_TRUE(button->ApplyTemplate());
                VERIFY_ARE_EQUAL(1, Media::VisualTreeHelper::GetChildrenCount(button));
                auto templateRoot = safe_cast<Grid^>(Media::VisualTreeHelper::GetChild(button, 0));
                VERIFY_ARE_EQUAL(0.25, templateRoot->Opacity);

                // UIElement.Rotation is a simple property, which does not support TemplateBinding. The binary (XBF)
                // route validates the template content while it encodes the load. (The text route defers the template
                // content and reports the binding only when the template is applied.)
                if (enforceXbfV2Stream)
                {
                    VerifyLoadFailsWithMessage(ref new String(invalidMarkup), { L"UIElement.Rotation", L"[Line: 1 Position: 141]" });
                }
            });
        }
    }

    void XamlNodeStreamValidationTests::ElementWithoutNamespaceIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            VerifyLoadFailsWithMessage(L"<Grid/>", { L"[Line: 1 Position: 2]" });
        });
    }

    void XamlNodeStreamValidationTests::PropertyElementOfUnknownOwnerIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            VerifyLoadFailsWithMessage(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Unit36aOwner.Member/></Grid>",
                { L"Unit36aOwner" });
        });
    }

    void XamlNodeStreamValidationTests::MalformedIgnoredSubtreeIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // The ignored subtree is skipped, but it must still be well-formed XML.
            auto panel = safe_cast<Grid^>(XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:mc='http://schemas.openxmlformats.org/markup-compatibility/2006' "
                L"xmlns:a='urn:unit36a:ignored' mc:Ignorable='a'><a:Thing><Button></Button></a:Thing><Border/></Grid>"));
            VERIFY_ARE_EQUAL(1u, panel->Children->Size);
            VERIFY_IS_NOT_NULL(dynamic_cast<Border^>(panel->Children->GetAt(0)));

            VerifyLoadFailsWithMessage(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:mc='http://schemas.openxmlformats.org/markup-compatibility/2006' "
                L"xmlns:a='urn:unit36a:ignored' mc:Ignorable='a'><a:Thing><Button></Border></a:Thing><Border/></Grid>",
                { L"[Line: 1 Position: " });
        });
    }

    void XamlNodeStreamValidationTests::LooseTextWithoutContentWrapperIsRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Text is only valid content where a content property accepts it (TextBlock wraps it in a Run).
            auto textBlock = safe_cast<TextBlock^>(XamlReader::Load(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>loose text</TextBlock>"));
            VERIFY_ARE_EQUAL(StringReference(L"loose text"), textBlock->Text);

            // Native collection content property (UIElementCollection) without a text content wrapper.
            VerifyLoadFailsWithMessage(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>loose text</StackPanel>",
                { L"StackPanel", L"[Line: 1 Position: 79]" });
            // Dictionary content.
            VerifyLoadFailsWithMessage(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>loose text</ResourceDictionary>",
                { L"[Line: 1 Position: 87]" });
        });
    }

    void XamlNodeStreamValidationTests::ExtensionEnumAcceptsNumericAndEmptyTokensOnBothRoutes()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            // Pivot is described by the extension metadata provider; its enum text accepts names, numbers and
            // comma-separated flags, skipping empty tokens.
            const wchar_t* values[] = { L"ItemHeaders", L"1", L"ItemHeaders,,SelectedItemHeader", L"SelectedItemHeader,,ItemHeaders", L"SelectedItemHeader" };
            const PivotHeaderFocusVisualPlacement expected[] =
            {
                PivotHeaderFocusVisualPlacement::ItemHeaders,
                PivotHeaderFocusVisualPlacement::SelectedItemHeader,
                PivotHeaderFocusVisualPlacement::SelectedItemHeader,
                PivotHeaderFocusVisualPlacement::SelectedItemHeader,
                PivotHeaderFocusVisualPlacement::SelectedItemHeader,
            };
            for (unsigned int index = 0; index < ARRAYSIZE(values); ++index)
            {
                std::wstring markup = std::wstring(L"<Pivot xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' HeaderFocusVisualPlacement='")
                    + values[index] + L"'/>";
                auto pivot = safe_cast<Pivot^>(XamlReader::Load(ref new String(markup.c_str())));
                LOG_OUTPUT(L"HeaderFocusVisualPlacement='%s' -> %d", values[index], static_cast<int>(pivot->HeaderFocusVisualPlacement));
                VERIFY_IS_TRUE(expected[index] == pivot->HeaderFocusVisualPlacement);
            }
        });
    }

    void XamlNodeStreamValidationTests::LegacyXbfWithUnresolvableTypeIsRejectedOnBinaryRoute()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([&]()
        {
            // SampleXbf2.xbf is a precompiled XBF whose metadata names a type ('CalculatorButton' in the
            // 'Numbers.Controls' namespace of an assembly) that this process cannot resolve.
            HRESULT hr = S_OK;
            std::wstring message;
            try
            {
                Application::LoadComponent(
                    ref new UserControl(),
                    ref new ::Windows::Foundation::Uri(L"ms-appx:///resources/native/framework/parser/SampleXbf2.xaml"),
                    Primitives::ComponentResourceLocation::Application);
            }
            catch (Exception^ e)
            {
                hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    message = e->Message->Data();
                }
            }
            LOG_OUTPUT(L"LoadComponent(SampleXbf2) -> 0x%08x: %s", hr, message.c_str());
            VERIFY_ARE_EQUAL(c_xamlParseFailed, hr);
            VERIFY_IS_TRUE(message.find(L"CalculatorButton") != std::wstring::npos);
        });
    }

    void XamlNodeStreamValidationTests::PropertyValuesWithoutTextSyntaxAreRejectedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Setter.Property takes a DependencyProperty; an arbitrary object element is not assignable to it.
            VerifyLoadFailsWithMessage(
                L"<Setter xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"<Setter.Property><Button/></Setter.Property></Setter>",
                { L"Microsoft.UI.Xaml.Setter.Property", L"Microsoft.UI.Xaml.DependencyProperty" });

            // A Setter naming a property that the Style's TargetType does not have.
            VerifyLoadFailsWithMessage(
                L"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='Button'>"
                L"<Setter Property='Unit36aNoSuchProperty' Value='1'/></Style>",
                {});

            // A collection-typed property (ListView.GroupStyle) has no text syntax.
            VerifyLoadFailsWithMessage(
                L"<ListView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' GroupStyle='unit36a'/>",
                {});
        });
    }

} } } } } }
