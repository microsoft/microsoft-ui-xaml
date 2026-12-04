// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace AutomationPeer {

    // Tests for the <X>PatternIdentifiers activation factories.
    class PatternIdentifiersIntegrationTests : public WEX::TestClass<PatternIdentifiersIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PatternIdentifiersIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPatternIdentifierFactoriesExposeTheirInterfaces)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that every pattern identifier activation factory reports and implements its public instance and statics interfaces and returns stable property identifiers.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPatternIdentifierPropertiesAfterXamlRestart)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that pattern identifier properties read after XAML is shut down and initialized again are valid and stable, and that a change raised with each of them reaches a UIA client with its UIA property id and value.")
        END_TEST_METHOD()
    };

} } } } } }
