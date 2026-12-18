// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ResourceLoading {

    class CustomXamlResourceLoaderDefaultBehaviorTests :
        public WEX::TestClass<CustomXamlResourceLoaderDefaultBehaviorTests>
    {
    public:
        BEGIN_TEST_CLASS(CustomXamlResourceLoaderDefaultBehaviorTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(DefaultGetResourceReturnsNotImplemented)
            TEST_METHOD_PROPERTY(L"Description", L"Calling the public GetResource API on the unoverridden base loader reports the exact E_NOTIMPL failure rather than succeeding.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CurrentReturnsAssignedLoaderAndNullAfterClearing)
            TEST_METHOD_PROPERTY(L"Description", L"The Current getter returns the exact loader assigned to the public static property, returns null after clearing it, and returns the original value after it is reassigned.")
        END_TEST_METHOD()
    };

} } } } } }
