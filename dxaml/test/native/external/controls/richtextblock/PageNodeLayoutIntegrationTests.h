// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    class PageNodeLayoutIntegrationTests : public WEX::TestClass<PageNodeLayoutIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PageNodeLayoutIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyOverflowBreakMovesAcrossExistingParagraphs)
            TEST_METHOD_PROPERTY(L"Description", L"With fixed 30 px lines, setting a linked RichTextBlock's Height to 45, 105 and 60 keeps exactly floor(Height / 30) paragraphs in it, and the auto-sized RichTextBlockOverflow continues at its ContentEnd and shows every remaining paragraph.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEmbeddedElementsFollowParagraphsAcrossRelayout)
            TEST_METHOD_PROPERTY(L"Description", L"InlineUIContainer children of lines that do not fit a RichTextBlock are not parented to it (including one that starts the first line that does not fit), and after growing, narrowing and shrinking it every shown child stays parented and arranged on its own line (the line-starting one at the line start).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
