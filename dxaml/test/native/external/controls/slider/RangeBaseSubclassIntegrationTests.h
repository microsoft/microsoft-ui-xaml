// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Slider {

    class RangeBaseSubclassIntegrationTests : public WEX::TestClass<RangeBaseSubclassIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RangeBaseSubclassIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(CustomRangeBaseCreatesRangeBaseAutomationPeer)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a RangeBase subclass without an OnCreateAutomationPeer override gets a RangeBaseAutomationPeer whose RangeValue provider reflects and sets the RangeBase values.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RangeBaseRejectsInvalidValuesThroughPropertiesAndPeer)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that RangeBase rejects NaN and infinite values for its range properties, and that the RangeValue provider rejects out-of-range values and calls on a disabled control, leaving the values unchanged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RangeBaseTypesListTheirInterfacesFromGetIids)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Slider, a RangeBaseAutomationPeer and a RangeBaseValueChangedEventArgs report their public interfaces from GetIids, implement every reported interface and report their public runtime class names.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
