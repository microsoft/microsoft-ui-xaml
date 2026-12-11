// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace DataBinding {

class IntIndexerPathStepCoverageIntegrationTests : public WEX::TestClass<IntIndexerPathStepCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(IntIndexerPathStepCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyIntegerIndexerBindsEveryVectorInterfaceOfTheSource)
        TEST_METHOD_PROPERTY(L"Description", L"A binding path [n] reads item n of a source that implements IBindableVector with INotifyCollectionChanged (and follows its changes), of a plain IBindableVector, of an IVectorView<Object>, and of an IBindableVectorView; an index beyond the end uses FallbackValue, and a data context that changes between these sources moves the binding to each source and detaches it from the previous one.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyIntegerIndexerFollowedByAPropertyRequiresAnItemAtTheIndex)
        TEST_METHOD_PROPERTY(L"Description", L"A path [n].Property reads the property of item n, uses FallbackValue while the vector has no item n (the first step is not connected), and connects once the item appears.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyIntegerIndexerOfCustomPropertyProviderReportsGetterFailureOnlyWhenTracing)
        TEST_METHOD_PROPERTY(L"Description", L"A binding path [n] on a custom property provider with an Int32 indexer keeps the last good value when the indexer getter throws, reports BindingFailed with the index and the source type only when binding tracing is on, and recovers when the getter succeeds again.")
    END_TEST_METHOD()
};

} } } } } }
