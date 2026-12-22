// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

    class DataTemplateKeyActivationIntegrationTests : public WEX::TestClass<DataTemplateKeyActivationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(DataTemplateKeyActivationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(FactoryCreateInstanceWithTypeReturnsInnerObject)
            TEST_METHOD_PROPERTY(L"Description", L"IDataTemplateKeyFactory.CreateInstanceWithType without an outer object returns both an inner object and an instance with the same COM identity whose DataType is the TypeName passed in; the key works as a ResourceDictionary key that matches other DataTemplateKeys of the same type only. Missing data type, instance out-pointer, or inner out-pointer for an outer object are rejected.")
        END_TEST_METHOD()
    };

} } } } }
