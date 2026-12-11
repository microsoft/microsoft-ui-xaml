// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerGamepadRtlIntegrationTests : public WEX::TestClass<ScrollViewerGamepadRtlIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerGamepadRtlIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ValidateGamepadPageNavigationInRightToLeftScrollViewer)
            TEST_METHOD_PROPERTY(L"Description", L"In a RightToLeft ScrollViewer gamepad shoulder and DPad navigation scroll in mirrored directions by a viewport width and half a viewport width; at the mirrored left edge Left keys stay unhandled and route to the parent.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateRapidGamepadPageNavigationAccumulatesFromTargetView)
            TEST_METHOD_PROPERTY(L"Description", L"A gamepad page navigation issued while a previous scroll is still animating pages from that scroll's target view, not from the intermediate offset.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }
