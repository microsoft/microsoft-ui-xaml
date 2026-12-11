// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <StringUtilities.h>
#include <string>
#include "ParserNamespaceCoverageIntegrationTests.h"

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

        struct IgnoredNamespaceAttributeOutcome
        {
            bool rootLoaded = false;
            bool rootIsStackPanel = false;
            unsigned int childCount = 0;
            bool childIsTextBlock = false;
            std::wstring childText;
            bool windowContentUnchanged = false;
        };

        template <typename TBody>
        void RunOnBothParserRoutes(TBody body)
        {
            for (bool enforceXbfV2Stream : { true, false })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(
                    RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream,
                    enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
                RunOnUIThread(body);
            }
        }

        void VerifyLoadFailsWithFragments(
            String^ markup,
            std::initializer_list<const wchar_t*> expectedFragments)
        {
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
            try
            {
                XamlReader::Load(markup);
            }
            catch (Exception^ exception)
            {
                threw = true;
                hr = static_cast<HRESULT>(exception->HResult);
                if (exception->Message != nullptr)
                {
                    message = exception->Message->Data();
                }
            }

            VERIFY_IS_TRUE(threw, L"Invalid markup must not load.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, hr);
            for (auto fragment : expectedFragments)
            {
                VERIFY_IS_TRUE(message.find(fragment) != std::wstring::npos, fragment);
            }
        }

        std::vector<IgnoredNamespaceAttributeOutcome> LoadWithIgnoredNamespaceAttribute(String^ markup)
        {
            std::vector<IgnoredNamespaceAttributeOutcome> outcomes;
            RunOnBothParserRoutes([&]()
            {
                IgnoredNamespaceAttributeOutcome outcome;
                auto priorWindowContent = TestServices::WindowHelper->WindowContent;
                auto root = XamlReader::Load(markup);
                outcome.rootLoaded = root != nullptr;
                auto stackPanel = dynamic_cast<StackPanel^>(root);
                outcome.rootIsStackPanel = stackPanel != nullptr;
                if (stackPanel != nullptr)
                {
                    outcome.childCount = stackPanel->Children->Size;
                    if (outcome.childCount == 1)
                    {
                        auto child = dynamic_cast<TextBlock^>(stackPanel->Children->GetAt(0));
                        outcome.childIsTextBlock = child != nullptr;
                        if (child != nullptr && child->Text != nullptr)
                        {
                            outcome.childText = child->Text->Data();
                        }
                    }
                }
                outcome.windowContentUnchanged =
                    TestServices::WindowHelper->WindowContent == priorWindowContent;
                outcomes.push_back(outcome);
            });
            return outcomes;
        }
    }

    bool ParserNamespaceCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ParserNamespaceCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ParserNamespaceCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ParserNamespaceCoverageIntegrationTests::IgnoredUnknownNamespaceAttributeIsSkipped()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        auto outcomes = LoadWithIgnoredNamespaceAttribute(
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"xmlns:mc='http://schemas.openxmlformats.org/markup-compatibility/2006' "
            L"xmlns:vendor='urn:unit36a:ignored' mc:Ignorable='vendor'>"
            L"  <TextBlock vendor:Marker='ignored' Text='retained' />"
            L"</StackPanel>");

        VERIFY_ARE_EQUAL(2U, outcomes.size());
        for (const auto& outcome : outcomes)
        {
            VERIFY_IS_TRUE(outcome.rootLoaded);
            VERIFY_IS_TRUE(outcome.rootIsStackPanel);
            VERIFY_ARE_EQUAL(1U, outcome.childCount);
            VERIFY_IS_TRUE(outcome.childIsTextBlock);
            VERIFY_ARE_STRINGS_EQUAL(L"retained", outcome.childText.c_str());
            VERIFY_IS_TRUE(outcome.windowContentUnchanged);
        }
    }

    void ParserNamespaceCoverageIntegrationTests::UnknownNamespaceAttributeReportsUnknownProperty()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto priorWindowContent = TestServices::WindowHelper->WindowContent;
            VerifyLoadFailsWithFragments(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:vendor='urn:unit36a:unknown' vendor:Caption='not-a-property' Text='control' />",
                { L"The property 'Caption' was not found in type 'TextBlock'" });

            VERIFY_IS_TRUE(TestServices::WindowHelper->WindowContent == priorWindowContent);
        });
    }

    void ParserNamespaceCoverageIntegrationTests::UnknownAttachedOwnerReportsUnknownAttachableProperty()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto validAttachedProperty = safe_cast<Border^>(XamlReader::Load(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Grid.Row='2' />"));
            VERIFY_IS_NOT_NULL(validAttachedProperty);
            VERIFY_ARE_EQUAL(2, Grid::GetRow(validAttachedProperty));

            auto priorWindowContent = TestServices::WindowHelper->WindowContent;
            VerifyLoadFailsWithFragments(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"MissingOwner.MissingProperty='1' />",
                { L"The attachable property 'MissingProperty' was not found in type 'MissingOwner'" });

            VERIFY_IS_TRUE(TestServices::WindowHelper->WindowContent == priorWindowContent);
        });
    }

    void ParserNamespaceCoverageIntegrationTests::ConditionalXamlDirectiveIsRejected()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            auto normalDirective = safe_cast<Border^>(XamlReader::Load(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' x:Name='ordinary' />"));
            VERIFY_IS_NOT_NULL(normalDirective);
            VERIFY_IS_TRUE(normalDirective->Name == L"ordinary");

            auto priorWindowContent = TestServices::WindowHelper->WindowContent;
            VerifyLoadFailsWithFragments(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:conditionalX='http://schemas.microsoft.com/winfx/2006/xaml?IsApiContractPresent(Microsoft.UI.Xaml.WinUIContract, 8)' "
                L"conditionalX:Name='conditional' />",
                { L"Directive properties may not be conditionally declared." });

            VERIFY_IS_TRUE(TestServices::WindowHelper->WindowContent == priorWindowContent);
        });
    }

} } } } } }
