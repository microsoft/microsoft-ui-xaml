// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    class RichTextBlockOverflowLinkingIntegrationTests : public WEX::TestClass<RichTextBlockOverflowLinkingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichTextBlockOverflowLinkingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyOverflowTargetReassignmentAndStealingReflowChain)
            TEST_METHOD_PROPERTY(L"Description", L"Setting, clearing and re-setting a RichTextBlockOverflow's OverflowContentTarget links and unlinks the next overflow (contiguous text, ContentSource), and another chain taking that next overflow detaches it from the first overflow, which then shows the rest of its text again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowRejectsCyclesInvalidTargetsAndNegativeMaxLines)
            TEST_METHOD_PROPERTY(L"Description", L"OverflowContentTarget rejects the overflow itself, an earlier overflow of its chain and a non-overflow element with E_INVALIDARG and keeps the chain unchanged; MaxLines rejects -1 with E_INVALIDARG and keeps its value, accepts 0, and an object key frame animation with an Int32 value limits the overflow to that many lines until it stops.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowRemeasuresEmbeddedElementAndClearsBreakWhenContentFits)
            TEST_METHOD_PROPERTY(L"Description", L"A Button in an InlineUIContainer shown by a RichTextBlockOverflow takes its new Width when it changes together with the overflow's MaxLines, and when the overflow grows so that all remaining text fits, it no longer reports overflow content and the next overflow shows nothing.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowMaxLinesFromInt32ResourceLimitsLines)
            TEST_METHOD_PROPERTY(L"Description", L"On both parser routes (XBFv2 stream and direct), a RichTextBlockOverflow whose MaxLines comes from an x:Int32 StaticResource of 2 shows exactly two of the remaining one-line paragraphs and reports overflow content, one of 0 shows all of the remaining text, and one of -1 makes XamlReader.Load fail with E_XAML_PARSE (0x802B000A) while the same resource loads on Canvas.ZIndex.")
        END_TEST_METHOD()
    };

} } } } } }
