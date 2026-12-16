// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    class MetadataTypeNameEdgeIntegrationTests : public WEX::TestClass<MetadataTypeNameEdgeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(MetadataTypeNameEdgeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(EventTriggerAcceptsLegacyTypePrefix)
            TEST_METHOD_PROPERTY(L"Description", L"On both parser routes, an EventTrigger whose RoutedEvent type name carries the legacy '!' prefix ('!Grid.Loaded') is accepted and runs its storyboard on Loaded, while an unknown type name, with or without the prefix, fails to load with E_XAMLPARSEFAILED.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ConverterTargetTypeForUnresolvedPropertyType)
            TEST_METHOD_PROPERTY(L"Description", L"Attached properties can be registered with property types that metadata cannot resolve, and a binding converter on such a property is called with the binding's source value; for the known Object property type the converter receives the primitive type 'Object', and an unresolvable property type is never reported as a different type (only an empty name or the registered name).")
        END_TEST_METHOD()
    };

} } } } } }
