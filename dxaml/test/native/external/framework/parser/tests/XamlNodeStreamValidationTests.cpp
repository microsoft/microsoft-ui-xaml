// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <functional>
#include <string>
#include <vector>
#include "XamlNodeStreamValidationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    namespace
    {
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        struct NativeTypeParseOutcome
        {
            bool constructibleControlLoaded = false;
            bool constructibleControlIsBorder = false;
            bool constructibleControlThrew = false;
            bool targetReturnedObject = false;
            bool targetThrew = false;
            HRESULT targetHResult = S_OK;
            bool errorNamesTargetType = false;
            bool windowContentUnchanged = false;
        };

        struct TemplateBindingParseOutcome
        {
            bool validControlLoaded = false;
            bool validControlHasTemplate = false;
            bool validSimplePropertyWasApplied = false;
            bool validTemplateBindingWasApplied = false;
            bool invalidMarkupThrew = false;
            HRESULT invalidMarkupHResult = S_OK;
            bool errorNamesTargetProperty = false;
            bool windowContentUnchanged = false;
        };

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

        void RunNonConstructibleNativeTypeScenario(std::vector<NativeTypeParseOutcome>& outcomes)
        {
            NativeTypeParseOutcome outcome;
            auto priorWindowContent = TestServices::WindowHelper->WindowContent;

            try
            {
                auto root = XamlReader::Load(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' />");
                outcome.constructibleControlLoaded = root != nullptr;
                outcome.constructibleControlIsBorder = root != nullptr && safe_cast<Border^>(root) != nullptr;
            }
            catch (Exception^)
            {
                outcome.constructibleControlThrew = true;
            }

            try
            {
                auto root = XamlReader::Load(
                    L"<UIElement xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' />");
                outcome.targetReturnedObject = root != nullptr;
            }
            catch (Exception^ e)
            {
                outcome.targetThrew = true;
                outcome.targetHResult = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    outcome.errorNamesTargetType = std::wstring(e->Message->Data()).find(L"UIElement") != std::wstring::npos;
                }
            }

            outcome.windowContentUnchanged =
                TestServices::WindowHelper->WindowContent == priorWindowContent;
            outcomes.push_back(outcome);
        }

        void RunTemplateBindingOnSimplePropertyScenario(std::vector<TemplateBindingParseOutcome>& outcomes)
        {
            TemplateBindingParseOutcome outcome;
            auto priorWindowContent = TestServices::WindowHelper->WindowContent;

            try
            {
                auto root = XamlReader::Load(
                    L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"  <Button.Content><Border Rotation='3.43' /></Button.Content>"
                    L"  <Button.Template>"
                    L"    <ControlTemplate TargetType='Button'>"
                    L"      <Border Opacity='{TemplateBinding Opacity}' />"
                    L"    </ControlTemplate>"
                    L"  </Button.Template>"
                    L"</Button>");
                auto button = root != nullptr ? safe_cast<Button^>(root) : nullptr;
                outcome.validControlLoaded = button != nullptr;
                outcome.validControlHasTemplate = button != nullptr && button->Template != nullptr;
                auto contentBorder = button != nullptr ? safe_cast<Border^>(button->Content) : nullptr;
                outcome.validSimplePropertyWasApplied =
                    contentBorder != nullptr &&
                    contentBorder->Rotation > 3.429 &&
                    contentBorder->Rotation < 3.431;

                if (button != nullptr)
                {
                    // A valid dependency-property TemplateBinding must reach the instantiated template,
                    // not merely survive parsing as a ControlTemplate object.
                    button->Opacity = 0.37f;
                    auto templateHost = ref new Canvas();
                    templateHost->Children->Append(button);
                    button->ApplyTemplate();

                    if (VisualTreeHelper::GetChildrenCount(button) == 1)
                    {
                        auto templateBorder = safe_cast<Border^>(VisualTreeHelper::GetChild(button, 0));
                        outcome.validTemplateBindingWasApplied =
                            templateBorder != nullptr &&
                            templateBorder->Opacity > 0.369f &&
                            templateBorder->Opacity < 0.371f;
                    }
                }
            }
            catch (Exception^)
            {
            }

            try
            {
                XamlReader::Load(
                    L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"  <Button.Template>"
                    L"    <ControlTemplate TargetType='Button'>"
                    L"      <Border Rotation='{TemplateBinding Rotation}' />"
                    L"    </ControlTemplate>"
                    L"  </Button.Template>"
                    L"</Button>");
            }
            catch (Exception^ e)
            {
                outcome.invalidMarkupThrew = true;
                outcome.invalidMarkupHResult = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    outcome.errorNamesTargetProperty = std::wstring(e->Message->Data()).find(L"Rotation") != std::wstring::npos;
                }
            }

            outcome.windowContentUnchanged =
                TestServices::WindowHelper->WindowContent == priorWindowContent;
            outcomes.push_back(outcome);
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

    void XamlNodeStreamValidationTests::NonConstructibleNativeTypeIsRejected()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        std::vector<NativeTypeParseOutcome> outcomes;
        RunOnBothParserRoutes(std::bind(&RunNonConstructibleNativeTypeScenario, std::ref(outcomes)));

        VERIFY_ARE_EQUAL(2u, outcomes.size());
        for (const auto& outcome : outcomes)
        {
            VERIFY_IS_TRUE(outcome.constructibleControlLoaded);
            VERIFY_IS_TRUE(outcome.constructibleControlIsBorder);
            VERIFY_IS_FALSE(outcome.constructibleControlThrew);
            VERIFY_IS_FALSE(outcome.targetReturnedObject);
            VERIFY_IS_TRUE(outcome.targetThrew);
            VERIFY_ARE_EQUAL(c_xamlParseFailed, outcome.targetHResult);
            VERIFY_IS_TRUE(outcome.errorNamesTargetType);
            VERIFY_IS_TRUE(outcome.windowContentUnchanged);
        }
    }

    void XamlNodeStreamValidationTests::TemplateBindingOnSimplePropertyIsRejected()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        std::vector<TemplateBindingParseOutcome> outcomes;
        RunOnBothParserRoutes(std::bind(&RunTemplateBindingOnSimplePropertyScenario, std::ref(outcomes)));

        VERIFY_ARE_EQUAL(2u, outcomes.size());
        for (const auto& outcome : outcomes)
        {
            VERIFY_IS_TRUE(outcome.validControlLoaded);
            VERIFY_IS_TRUE(outcome.validControlHasTemplate);
            VERIFY_IS_TRUE(outcome.validSimplePropertyWasApplied);
            VERIFY_IS_TRUE(outcome.validTemplateBindingWasApplied);
            VERIFY_IS_TRUE(outcome.invalidMarkupThrew);
            VERIFY_ARE_EQUAL(c_xamlParseFailed, outcome.invalidMarkupHResult);
            VERIFY_IS_TRUE(outcome.errorNamesTargetProperty);
            VERIFY_IS_TRUE(outcome.windowContentUnchanged);
        }
    }

    void XamlNodeStreamValidationTests::DocumentTypeDeclarationIsRejected()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validControl = safe_cast<Grid^>(XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border /></Grid>"));
            VERIFY_IS_NOT_NULL(validControl);
            VERIFY_ARE_EQUAL(1u, validControl->Children->Size);
            VERIFY_IS_NOT_NULL(safe_cast<Border^>(validControl->Children->GetAt(0)));

            auto priorWindowContent = TestServices::WindowHelper->WindowContent;
            VerifyLoadFailsWithMessage(
                L"<!DOCTYPE Grid [<!ELEMENT Grid ANY>]>"
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border /></Grid>",
                { L"DTD was found but is prohibited" });
            VERIFY_IS_TRUE(TestServices::WindowHelper->WindowContent == priorWindowContent);
        });
    }

    void XamlNodeStreamValidationTests::PropertyElementAtDocumentRootIsRejected()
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
            VERIFY_IS_NOT_NULL(validTextBlock);
            VERIFY_ARE_EQUAL(StringReference(L"valid nested property element"), validTextBlock->Text);

            auto priorWindowContent = TestServices::WindowHelper->WindowContent;
            VerifyLoadFailsWithMessage(
                L"<TextBlock.Text xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  invalid root property element"
                L"</TextBlock.Text>",
                { L"A property element cannot be at the root of a document." });
            VERIFY_IS_TRUE(TestServices::WindowHelper->WindowContent == priorWindowContent);
        });
    }

    void XamlNodeStreamValidationTests::UnknownPropertyElementReportsUnknownProperty()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validTextBlock = safe_cast<TextBlock^>(XamlReader::Load(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <TextBlock.Text>known property</TextBlock.Text>"
                L"</TextBlock>"));
            VERIFY_IS_NOT_NULL(validTextBlock);
            VERIFY_ARE_EQUAL(StringReference(L"known property"), validTextBlock->Text);

            auto priorWindowContent = TestServices::WindowHelper->WindowContent;
            VerifyLoadFailsWithMessage(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <TextBlock.NotARealProperty>invalid</TextBlock.NotARealProperty>"
                L"</TextBlock>",
                { L"The property 'NotARealProperty' was not found in type 'TextBlock'" });
            VERIFY_IS_TRUE(TestServices::WindowHelper->WindowContent == priorWindowContent);
        });
    }

    void XamlNodeStreamValidationTests::PropertyElementRejectsNonUidAttributes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validBorder = safe_cast<Border^>(XamlReader::Load(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Border.Child x:Uid='CoverageCampaign36aChild'><TextBlock Text='valid child'/></Border.Child>"
                L"</Border>"));
            VERIFY_IS_NOT_NULL(validBorder);
            auto validChild = safe_cast<TextBlock^>(validBorder->Child);
            VERIFY_IS_NOT_NULL(validChild);
            VERIFY_ARE_EQUAL(StringReference(L"valid child"), validChild->Text);

            auto priorWindowContent = TestServices::WindowHelper->WindowContent;
            VerifyLoadFailsWithMessage(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <Border.Child Background='Red'><TextBlock Text='invalid child'/></Border.Child>"
                L"</Border>",
                { L"Cannot set properties on property elements." });
            VERIFY_IS_TRUE(TestServices::WindowHelper->WindowContent == priorWindowContent);
        });
    }

} } } } } }
