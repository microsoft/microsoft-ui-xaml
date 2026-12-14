// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace TextRange {

    // Tests for the text range objects that XAML text elements expose to app code through their Text pattern.
    class TextRangeAdapterDirectApiIntegrationTests : public WEX::TestClass<TextRangeAdapterDirectApiIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextRangeAdapterDirectApiIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyDirectRangeCompareMoveAndChildren)
            TEST_METHOD_PROPERTY(L"Description", L"Validates Clone, Compare, CompareEndpoints, MoveEndpointByRange and GetChildren on the document range of a TextBlock called directly from app code.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDirectRangeOperationsRejectForeignRanges)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a XAML text range rejects a text range implemented by the app and stays unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextRangeInterfacesAndCloneIndependence)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a XAML text range and its clone report ITextRangeProvider and that a clone moves independently of its source.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextProviderInterfacesAndAttachedProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the Text pattern object of a TextBlock reports ITextProvider among its queryable interfaces and, being a DependencyObject, stores and returns attached automation properties.")
        END_TEST_METHOD()
    };

} } } } } }
