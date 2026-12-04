// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    // Covers the PropertyMetadata.Create overloads (default value, default-value factory, factory plus change
    // callback) and app-derived PropertyMetadata classes used to register custom dependency properties.
    class PropertyMetadataFactoryIntegrationTests : public WEX::TestClass<PropertyMetadataFactoryIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PropertyMetadataFactoryIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyCreateWithDefaultValue)
            TEST_METHOD_PROPERTY(L"Description", L"PropertyMetadata.Create(defaultValue) exposes the value with no default-value factory, and a property registered with it reports that value as its metadata default and as the value of a fresh owner, also after SetValue/ClearValue.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCreateWithDefaultValueCallback)
            TEST_METHOD_PROPERTY(L"Description", L"PropertyMetadata.Create(factory[, changedCallback]) exposes the factory and no default value; a registered property takes its default from the factory and raises the change callback with the factory default as old value; a null factory is rejected with E_INVALIDARG; GetIids lists IPropertyMetadata.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDerivedPropertyMetadataRegistration)
            TEST_METHOD_PROPERTY(L"Description", L"An app class derived from PropertyMetadata keeps its identity, base default value, change callback and own members, and can be used to register a dependency property whose default value is the supplied one.")
        END_TEST_METHOD()
    };

} } } } } }
