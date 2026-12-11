// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <XamlResourcePropertyBagOverrider.h>
#include <string>
#include "XamlSchemaContextCoverageIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Automation;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    namespace
    {
        typedef std::map<std::wstring, std::vector<std::pair<std::wstring, std::wstring>>> UidPropertyBag;

        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        // The test infrastructure converts text XAML to XBFv2 by default (EnforceXbfV2Stream); the product
        // default writes text directly through the ObjectWriter. Run each scenario on both routes.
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

        Object^ TryLoad(const std::wstring& markup, HRESULT& hr)
        {
            hr = S_OK;
            try
            {
                return XamlReader::Load(ref new String(markup.c_str()));
            }
            catch (Exception^ e)
            {
                hr = e->HResult;
                return nullptr;
            }
        }
    }

    bool XamlSchemaContextCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlSchemaContextCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlSchemaContextCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlSchemaContextCoverageIntegrationTests::VerifyUidFullyQualifiedAttachedPropertiesApply()
    {
        TestCleanupWrapper cleanup;

        UidPropertyBag bag;
        bag[L"FqUid"] =
        {
            { L"[using:Microsoft.UI.Xaml.Automation]AutomationProperties.Name", L"Hello" },
            // MakePri writes attached properties as Type/Property.
            { L"[using:Microsoft.UI.Xaml.Automation]AutomationProperties/HelpText", L"Help" },
            { L"[using:Microsoft.UI.Xaml.Controls]Grid.Row", L"2" },
            { L"[using:Microsoft.UI.Xaml.Controls]Grid.Column", L"1" },
        };

        const std::wstring markup = std::wstring(L"<Grid") + c_xmlns + L">"
            L"<Grid.RowDefinitions><RowDefinition/><RowDefinition/><RowDefinition/></Grid.RowDefinitions>"
            L"<Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>"
            L"<Button x:Name='first' x:Uid='FqUid' Content='1'/>"
            L"<Button x:Name='second' x:Uid='FqUid' Content='2'/>"
            L"<Button x:Name='plain' Content='3'/>"
            L"</Grid>";

        RunOnBothParserRoutes([&]()
        {
            XamlResourcePropertyBagOverrider propertyBagOverride(&bag);
            HRESULT hr = S_OK;
            auto grid = dynamic_cast<Grid^>(TryLoad(markup, hr));
            VERIFY_ARE_EQUAL(S_OK, hr);
            VERIFY_IS_NOT_NULL(grid);
            if (!grid)
            {
                return;
            }

            // The second element resolves the same names again (cached lookups).
            for (auto name : { L"first", L"second" })
            {
                auto button = dynamic_cast<Button^>(grid->FindName(ref new String(name)));
                VERIFY_IS_NOT_NULL(button, name);
                if (button)
                {
                    VERIFY_ARE_EQUAL(ref new String(L"Hello"), AutomationProperties::GetName(button));
                    VERIFY_ARE_EQUAL(ref new String(L"Help"), AutomationProperties::GetHelpText(button));
                    VERIFY_ARE_EQUAL(2, Grid::GetRow(button));
                    VERIFY_ARE_EQUAL(1, Grid::GetColumn(button));
                }
            }

            auto plain = dynamic_cast<Button^>(grid->FindName(L"plain"));
            VERIFY_IS_NOT_NULL(plain);
            if (plain)
            {
                VERIFY_IS_TRUE(AutomationProperties::GetName(plain)->IsEmpty());
                VERIFY_IS_TRUE(AutomationProperties::GetHelpText(plain)->IsEmpty());
                VERIFY_ARE_EQUAL(0, Grid::GetRow(plain));
                VERIFY_ARE_EQUAL(0, Grid::GetColumn(plain));
            }
        });
    }

    void XamlSchemaContextCoverageIntegrationTests::VerifyUidMalformedFullyQualifiedPropertyNamesFail()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        const wchar_t* malformedNames[] =
        {
            L"Automation[using:Microsoft.UI.Xaml.Automation]AutomationProperties.Name", // does not start with '['
            L"[using:Microsoft.UI.Xaml.AutomationAutomationProperties.Name",            // no ']'
            L"[]AutomationProperties.Name",                                              // no namespace
            L"[using:Microsoft.UI.Xaml.Automation].Name",                                // no type
            L"[using:Microsoft.UI.Xaml.Automation]AutomationProperties",                 // no property
            L"[using:Microsoft.UI.Xaml.Automation]NoSuchType.Name",
            L"[using:Microsoft.UI.Xaml.Automation]AutomationProperties.NoSuchProperty",
            L"[using:Microsoft.UI.Xaml Automation]AutomationProperties.Name",            // space in the namespace
        };

        UidPropertyBag bag;
        const std::wstring buttonMarkup = std::wstring(L"<Button") + c_xmlns + L" x:Uid='Uid' Content='b'/>";

        RunOnBothParserRoutes([&]()
        {
            HRESULT hr = S_OK;
            {
                LOG_OUTPUT(L"Control: the well-formed name applies.");
                bag[L"Uid"] = { { L"[using:Microsoft.UI.Xaml.Automation]AutomationProperties.Name", L"Hello" } };
                XamlResourcePropertyBagOverrider propertyBagOverride(&bag);
                auto button = dynamic_cast<Button^>(TryLoad(buttonMarkup, hr));
                VERIFY_ARE_EQUAL(S_OK, hr);
                VERIFY_IS_NOT_NULL(button);
                if (button)
                {
                    VERIFY_ARE_EQUAL(ref new String(L"Hello"), AutomationProperties::GetName(button));
                }
            }

            for (auto name : malformedNames)
            {
                bag[L"Uid"] = { { name, L"Hello" } };
                XamlResourcePropertyBagOverrider propertyBagOverride(&bag);
                auto result = TryLoad(buttonMarkup, hr);
                LOG_OUTPUT(L"%s -> hr=0x%08x", name, hr);
                VERIFY_IS_NULL(result, name);
                VERIFY_ARE_EQUAL(c_xamlParseFailed, hr, name);
            }

            LOG_OUTPUT(L"A using: xmlns with a space does not resolve types; the same namespace without it does.");
            auto controlGrid = dynamic_cast<Grid^>(TryLoad(std::wstring(L"<Grid") + c_xmlns + L" xmlns:c='using:Microsoft.UI.Xaml.Controls'><c:Button/></Grid>", hr));
            VERIFY_ARE_EQUAL(S_OK, hr);
            VERIFY_IS_TRUE(controlGrid && controlGrid->Children->Size == 1 && dynamic_cast<Button^>(controlGrid->Children->GetAt(0)) != nullptr);
            VERIFY_IS_NULL(TryLoad(std::wstring(L"<Grid") + c_xmlns + L" xmlns:c='using:Microsoft.UI.Xaml Controls'><c:Button/></Grid>", hr));
            VERIFY_ARE_EQUAL(c_xamlParseFailed, hr);
        });
    }

} } } } } }
