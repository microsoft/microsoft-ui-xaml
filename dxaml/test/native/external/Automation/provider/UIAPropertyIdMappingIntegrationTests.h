// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    // Tests for how XAML reports automation property changes and control types to UIA clients.
    class UIAPropertyIdMappingIntegrationTests : public WEX::TestClass<UIAPropertyIdMappingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(UIAPropertyIdMappingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPropertyChangedEventsCarryMappedUiaPropertyIds)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that RaisePropertyChangedEvent for every element and pattern automation property reaches a UIA client with the matching UIA property id and the new value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyItemStatusAndIsRequiredForFormWhenItemStatusIsReadFirst)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ItemStatus and IsRequiredForForm changes each reach a UIA client as their own property when the ItemStatus identifier is read first.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyItemStatusAndIsRequiredForFormWhenIsRequiredForFormIsReadFirst)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ItemStatus and IsRequiredForForm changes each reach a UIA client as their own property when the IsRequiredForForm identifier is read first.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAnnotationsPropertyChangedRaisesAnnotationTypesAndObjects)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a change of the Annotations property is reported as both the AnnotationTypes and the AnnotationObjects UIA property changes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPropertyChangesWithoutUiaValueDoNotBreakLaterEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that property changes XAML cannot express as UIA values do not throw, are not reported as a different value, and do not stop later property changes from being delivered.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyControlTypeIdForEveryAutomationControlType)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the UIA control type id that a UIA client reads for every AutomationControlType an app peer reports.")
        END_TEST_METHOD()
    };

} } } } } }
