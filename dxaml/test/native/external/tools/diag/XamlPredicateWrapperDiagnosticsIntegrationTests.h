// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <memory>
#include <wrl\module.h>
#include <wil\resource.h>
#include "XamlOM.WinUI.h"
#include <TestCleanupWrapper.h>
#include "XamlDiagnosticsHelper.h"
#include "XamlDiagnosticsTestBase.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        class XamlPredicateWrapperDiagnosticsIntegrationTests : public BaseTestClass<XamlPredicateWrapperDiagnosticsIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(XamlPredicateWrapperDiagnosticsIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"ArtifactUnderTest", L"sdk\\inc\\xamlom.idl")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
                TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_CLASS_CLEANUP(ClassCleanup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(TypePredicatesReportWhetherAPlatformTypeIsPresent)
                TEST_METHOD_PROPERTY(L"Description",
                    L"The IsTypePresent and IsTypeNotPresent predicate objects, created through XAML Diagnostics and evaluated through "
                    L"their IXamlPredicate interface, report a present platform type as present and an unknown type name as absent, "
                    L"as exact opposites of each other, matching ApiInformation.IsTypePresent.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(TypePredicatesRejectInvalidArgumentsAndOffThreadCalls)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Evaluating a type predicate with a null argument list, a null result pointer, or a number of arguments other "
                    L"than one fails with E_INVALIDARG (with a wrong number of arguments the result is reset to false); evaluating it "
                    L"from a thread without XAML fails with RPC_E_WRONG_THREAD; a valid evaluation still works afterwards.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(TypePredicateEvaluationWritesPublicApiCallEvents)
                TEST_METHOD_PROPERTY(L"Description",
                    L"Evaluating each type predicate writes a PublicApiCall start event (HR 0) and a stop event with the evaluation's "
                    L"HRESULT, also the failure HRESULT of a rejected evaluation, while the Xaml provider is enabled.")
            END_TEST_METHOD()
        };
    }
} } } } }
