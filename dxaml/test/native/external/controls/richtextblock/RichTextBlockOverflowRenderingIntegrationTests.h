// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    class RichTextBlockOverflowRenderingIntegrationTests : public WEX::TestClass<RichTextBlockOverflowRenderingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichTextBlockOverflowRenderingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyOverflowDrawsDottedFocusRectForHyperlink)
            TEST_METHOD_PROPERTY(L"Description", L"With DottedLine focus visuals, keyboard focus on a hyperlink shown by a RichTextBlockOverflow draws a focus rectangle in the overflow around the hyperlink text only, and moving focus away removes it again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowRerendersTextAfterSimulatedDeviceLost)
            TEST_METHOD_PROPERTY(L"Description", L"After a simulated device lost, a RichTextBlockOverflow renders its red overflow text again with the same pixels and still shows the same text range.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowRendersWhileItsBrushIsAnimated)
            TEST_METHOD_PROPERTY(L"Description", L"The color of a brush is animated from red to blue while three RichTextBlockOverflows have it as their FocusVisualPrimaryBrush: one shows text with the same brush and ends up blue, one has no RichTextBlock, and one has a RichTextBlock that is not in the tree.")
        END_TEST_METHOD()
    };

} } } } } }
