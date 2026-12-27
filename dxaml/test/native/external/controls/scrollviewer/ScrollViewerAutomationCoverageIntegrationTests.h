// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerAutomationCoverageIntegrationTests : public WEX::TestClass<ScrollViewerAutomationCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerAutomationCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ValidateScrollProviderRejectsInvalidRequests)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollViewer IScrollProvider rejects scrolling in a non-scrollable direction or with an unknown ScrollAmount (invalid operation), percents outside 0..100 (E_INVALIDARG) and any request while disabled (element not enabled), without changing the view; 0 and 100 percent map to the scroll range ends.")
        END_TEST_METHOD()
    };

} } } } } }
