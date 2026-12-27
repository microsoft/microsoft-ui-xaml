// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing {

    class RichTextBlockOverflowPrintIntegrationTests : public WEX::TestClass<RichTextBlockOverflowPrintIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichTextBlockOverflowPrintIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPrintPreviewDrawsOverflowTextAndSelection)
            TEST_METHOD_PROPERTY(L"Description", L"Print preview of a page with a RichTextBlock and its RichTextBlockOverflow draws the overflow's text at the overflow's position, fills the selected characters of both with a highlight (the RichTextBlock's in its SelectionHighlightColor) while the RichTextBlock has focus, and prints no highlight for the same selection without focus.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_METHOD()
    };

} } } } } }
