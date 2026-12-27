// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    // Mouse input routing into the text selection of selectable TextBlock and RichTextBlock elements: input from
    // elements hosted in the text, refused pointer focus, Shift+click and drags over a RichTextBlock overflow chain.
    class TextSelectionInputRoutingIntegrationTests : public WEX::TestClass<TextSelectionInputRoutingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextSelectionInputRoutingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyEmbeddedElementInputDoesNotChangeRichTextBlockSelection)
            TEST_METHOD_PROPERTY(L"Description", L"A click, a double-click and a right-click on a Rectangle hosted in a selectable RichTextBlock and a click on a hosted Button reach the RichTextBlock but keep its selection 'beta' and raise no ContextMenuOpening; the Button raises Click once. The same double-click and right-click on the RichTextBlock's own text select 'gamma ' and raise ContextMenuOpening once.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAllowFocusOnInteractionFalseIgnoresPointerSelection)
            TEST_METHOD_PROPERTY(L"Description", L"On a selectable TextBlock with AllowFocusOnInteraction=false a mouse drag keeps the selection and focus, a double-click selects no word and a right-click raises no ContextMenuOpening; on an identical TextBlock with the default the drag selects the dragged text and takes focus, the double-click selects 'three' and the right-click raises ContextMenuOpening once.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShiftClickExtendsSelectionFromCaret)
            TEST_METHOD_PROPERTY(L"Description", L"After a click puts the caret before 'beta' in a selectable TextBlock, Shift+click after 'gamma' selects exactly 'beta gamma', a second Shift+click before 'alpha' selects 'alpha ' from the same anchor, and a click without Shift collapses the selection at the click position.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMouseDragAcrossOverflowChainAndOutsideIt)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse drag that starts in a RichTextBlock linked to a RichTextBlockOverflow ends the selection at the position the overflow reports for a point over it, at the position the closest chain element reports for points above, below, between and diagonally outside the chain elements (the nearer edge decides), and at the end of the RichTextBlock text for a point over an empty linked overflow.")
        END_TEST_METHOD()
    };

} } } } } }
