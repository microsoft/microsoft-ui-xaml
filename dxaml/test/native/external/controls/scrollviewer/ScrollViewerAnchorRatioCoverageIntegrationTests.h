// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerAnchorRatioCoverageIntegrationTests : public WEX::TestClass<ScrollViewerAnchorRatioCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerAnchorRatioCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(NaNAnchorRatioAnchorsOnlyTheOtherDimension)
            TEST_METHOD_PROPERTY(L"Description", L"A NaN anchor ratio disables anchoring in that dimension only: the other dimension keeps the anchor element in place; an anchoring shift never makes an offset negative.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(AnchorRequestedSelectionForEmptyAndSelfContent)
            TEST_METHOD_PROPERTY(L"Description", L"Without content there is no anchor and AnchorRequested is not raised; the content itself is a valid anchor chosen in AnchorRequested.")
        END_TEST_METHOD()
    };

} } } } } }