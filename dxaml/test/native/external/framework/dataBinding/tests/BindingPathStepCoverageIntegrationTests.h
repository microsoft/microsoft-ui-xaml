// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace DataBinding {

class BindingPathStepCoverageIntegrationTests : public WEX::TestClass<BindingPathStepCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(BindingPathStepCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyBindingGetterFailuresReportBindingFailed)
        TEST_METHOD_PROPERTY(L"Description", L"A throwing custom property getter and a throwing string indexer getter leave the target at its last good value, raise BindingFailed naming the property/index and source type only when tracing is on, and the bindings recover once the getters succeed again. An unresolvable string index uses FallbackValue. Runs with PerfOptIn off (non-inline path steps) and on.")
        TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{false,true}")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyBindingPathStepNonInlineAndEmptyNameBranches)
        TEST_METHOD_PROPERTY(L"Description", L"With PerfOptIn off and on: an attached-property path step bound to a DependencyObject source, and an intermediate step whose value is an empty IPropertyValue (first connect and reconnect) produce the FallbackValue and recover when a real value returns. A string index that cannot connect in the middle of the path uses FallbackValue until the indexed value exists.")
        TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{false,true}")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyBindingToMapAndCollectionViewCurrentItem)
        TEST_METHOD_PROPERTY(L"Description", L"Bindings to a PropertySet key follow insert/replace/remove, and bindings through a CollectionView follow the current item, including position -1 (before first) and an empty collection, which use FallbackValue.")
    END_TEST_METHOD()
};

} } } } } }
