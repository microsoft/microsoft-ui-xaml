// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "XamlDiagnosticsTestBase.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        class XamlPredicateDiagnosticsTests : public BaseTestClass<XamlPredicateDiagnosticsTests>
        {
        public:
            BEGIN_TEST_CLASS(XamlPredicateDiagnosticsTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"ArtifactUnderTest", L"sdk\\inc\\xamlom.idl")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
                TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
                TEST_CLASS_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)

            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(PropertyAndApiContractPredicatesMatchApiInformation)
                TEST_METHOD_PROPERTY(L"Description", L"Validates the conditional XAML predicates IsPropertyPresent, IsPropertyNotPresent, IsApiContractPresent and IsApiContractNotPresent (created through XAML Diagnostics): for a present and an absent property, and for a present contract by major version and by major and minor version (including versions above the installed one, so the version arguments must be honored), and an absent contract, each predicate returns what Windows.Foundation.Metadata.ApiInformation reports (the NotPresent predicates the negation).")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PropertyAndApiContractPredicatesRejectWrongArgumentCounts)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that IsPropertyPresent, IsPropertyNotPresent, IsApiContractPresent and IsApiContractNotPresent fail with E_INVALIDARG when they get a number of arguments their condition does not take (property predicates need 2, contract predicates 2 or 3), and still answer correctly afterwards.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };
    }
} } } } }
