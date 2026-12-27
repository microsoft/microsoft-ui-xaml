// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    // Verifies how XAML marshals edge-case values from app pattern providers: empty and oversized arrays, string
    // arrays, and custom navigation targets that are not plain XAML peers.
    class PatternProviderMarshallingEdgeIntegrationTests : public WEX::TestClass<PatternProviderMarshallingEdgeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PatternProviderMarshallingEdgeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // Matches the other UIA provider classes (per-test XAML initialization).
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyEmptyGridTableAndViewArraysReachClients)
            TEST_METHOD_PROPERTY(L"Description", L"Empty MultipleView, TableItem and Table arrays from the app reach a UIA client and XAML's provider objects as empty results, and one- and two-entry view lists keep their values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEmptyTextAndSpreadsheetArraysReachClients)
            TEST_METHOD_PROPERTY(L"Description", L"Empty Text selection/visible ranges, TextRange bounding rectangles and SpreadsheetItem annotation arrays reach a UIA client (and XAML's SpreadsheetItem provider object) as empty results; one and three annotation types keep their values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDropTargetEffectsAreMarshalledInOrder)
            TEST_METHOD_PROPERTY(L"Description", L"A non-empty DropTargetEffects string array reaches a UIA client with every value in order.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCustomNavigationReturnsNativeNodeAndEventsSource)
            TEST_METHOD_PROPERTY(L"Description", L"Custom navigation returns a non-XAML UIA node as its own provider interface and redirects a peer to its EventsSource.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOversizedIntArraysKeepAppValues)
            TEST_METHOD_PROPERTY(L"Description", L"MultipleView supported views and SpreadsheetItem annotation types with 16,777,216 entries come back with at most the app's entries and every returned entry equal to the app's value at its position; running out of memory is reported as Blocked and any other failure fails.")
        END_TEST_METHOD()
    };

} } } } } }
