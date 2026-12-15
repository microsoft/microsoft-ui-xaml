// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    class RichTextBlockOverflowPointerIntegrationTests : public WEX::TestClass<RichTextBlockOverflowPointerIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichTextBlockOverflowPointerIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyOverflowHyperlinkHoverResetsWhenPointerMovesToPlainText)
            TEST_METHOD_PROPERTY(L"Description", L"In a RichTextBlockOverflow of a non-selectable RichTextBlock, a hyperlink shows its pointer-over foreground while the mouse is over it and its normal foreground again after the mouse moves to plain text of the same overflow and after a left-button release over plain text that a layout change moved under the still mouse (whether the release itself applies the normal foreground is a conditional sub-check: it is distinguished only when the hyperlink still shows its pointer-over foreground after the layout change, otherwise a warning is logged); a click on plain text does not raise Click while a click on the hyperlink does, and a hyperlink that replaces the hovered one under the still mouse shows its pointer-over foreground after a middle-button release that does not raise Click (whether the release itself applies that foreground is a conditional sub-check: it is distinguished only when the replacement still shows its normal foreground before the release, otherwise a warning is logged), after which a left click raises its Click exactly once and not the removed hyperlink's.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowMouseSelectionContextAndRectHitTesting)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse double-click on a word shown by a RichTextBlockOverflow selects that word and its trailing space in the RichTextBlock, a following click collapses the selection to the clicked position, a right-click on an overflow without a source raises ContextRequested without opening a flyout while a right-click on the linked overflow opens its RichTextBlock's context flyout, and rect hit testing finds the linked overflow for a rect inside its layout slot but not for a rect right of it.")
        END_TEST_METHOD()
    };

} } } } } }
