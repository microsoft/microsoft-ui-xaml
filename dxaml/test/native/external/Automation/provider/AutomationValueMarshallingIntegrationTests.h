// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    // Tests for how values cross between UIA clients and XAML: app text attribute values, ItemContainer searches by
    // control type and search values of different VARIANT types.
    class AutomationValueMarshallingIntegrationTests : public WEX::TestClass<AutomationValueMarshallingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(AutomationValueMarshallingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyAppTextAttributeValuesOfEachBoxedType)
            TEST_METHOD_PROPERTY(L"Description", L"Validates which app text attribute values XAML reports to UIA clients, that other boxed value types fail the request instead of being reported as a different value, and that FindAttribute passes a convertible search value to the app range and rejects an unconvertible one.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFindItemByPropertyForEveryControlTypeId)
            TEST_METHOD_PROPERTY(L"Description", L"Validates ItemContainer FindItemByProperty by control type for every UIA control type id, with items of many control types.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFindItemByPropertyAndFindAttributeVariantTypes)
            TEST_METHOD_PROPERTY(L"Description", L"Validates FindItemByProperty and FindAttribute with search values of VARIANT types that do not match the property.")
        END_TEST_METHOD()
    };

} } } } } }
