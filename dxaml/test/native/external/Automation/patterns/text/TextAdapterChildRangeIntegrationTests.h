// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Text {

    // Tests for the UIA Text pattern of TextBlock, RichTextBlock and RichTextBlockOverflow: ranges of child elements,
    // visible ranges, selection and paragraph moves.
    class TextAdapterChildRangeIntegrationTests : public WEX::TestClass<TextAdapterChildRangeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextAdapterChildRangeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRangeFromChildForHyperlink)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that RangeFromChild of a Hyperlink returns the range of the link text in a TextBlock and a RichTextBlock, and no range for an element that is not a child.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRangeFromChildForInlineUIContainerContent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that RangeFromChild of an element in an InlineUIContainer returns a degenerate range exactly at the container's position, which one character extends over the container.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyVisibleRangesForEmptyLineAndBidiText)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that text with an empty line has one visible range per line in document order, the empty line's range holding no text, and that right-to-left text, in a right-to-left or a left-to-right TextBlock, has one ordered visible range.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectionOutsideOwnerPartIsClampedToOwnerRange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a RichTextBlock whose selection lies in its overflow part reports no selected overflow text and only ranges inside its own document range, and likewise for a first overflow whose selection lies in a second overflow.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRangeFromChildForHyperlinkTruncatedByMaxLines)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that RangeFromChild of a Hyperlink that MaxLines keeps out of the laid-out text returns no range, while a Hyperlink on the visible line returns its text.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCollapsedSelectionIsReportedAsDegenerateRange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a collapsed selection in a TextBlock and a RichTextBlock is reported as one degenerate range at the selection position.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyParagraphMovesOnRichTextBlockOverflowRange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates moving a range endpoint by paragraph in the text of a RichTextBlockOverflow.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRangeFromChildForHyperlinkOnRichTextBlockOverflow)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that RangeFromChild on the Text pattern of a RichTextBlockOverflow returns the range of the link text for a Hyperlink that flowed into the overflow.")
        END_TEST_METHOD()
    };

} } } } } }
