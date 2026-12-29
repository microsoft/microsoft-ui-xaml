// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Text {

    class TextIntegrationTests : public WEX::TestClass<TextIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") //DCPP: Crash in Microsoft.UI.Input.dll!UIAutomationIslandForwarder::EnsureAutomationHostProvider(HWND__ * hwnd)
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRangeFromPoint)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies end to end scenario for RangeFromPoint API")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRangeFromPointWithHiDPI)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that RangeFromPoint takes the DPI setting into account.")
            TEST_METHOD_PROPERTY(L"Ignore", L"TRUE")    // [DCPPTest] Xaml tests are failing because Xaml no longer applies the plateau scale
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGetCaretRange)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that we can call GetCaretRange correctly.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextRangeCompareAndCompareEndpoints)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies Compare and CompareEndpoints on TextBlock text ranges, including ranges from another TextBlock.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyParagraphPageAndDocumentUnits)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies expanding and moving RichTextBlock and TextBlock text ranges by paragraph, page and document.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFormatUnitBoundaries)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies expanding and moving text ranges by format units across bold, italic and nested inlines.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextAttributeValuesFromElements)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies the UIA text attribute values reported for formatted RichTextBlock and TextBlock text.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGetBoundingRectangles)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies the bounding rectangles reported for wrapped TextBlock text ranges.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextRangeScrollIntoView)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that ScrollIntoView on a TextBlock text range scrolls the containing ScrollViewer.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextRangeSelectAndSelectionModes)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies Select, AddToSelection and RemoveFromSelection on TextBlock text ranges.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMoveEndpointByRangeAndClamping)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MoveEndpointByRange and that character moves stop at the start and end of the document.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHyperlinkChildrenAndEnclosingElement)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies GetChildren and GetEnclosingElement for TextBlock text ranges with and without a Hyperlink.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRichTextBlockOverflowRangesAndClamping)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies text ranges of a RichTextBlock whose content overflows into a RichTextBlockOverflow: clamping to the end of the RichTextBlock's part, and GetChildren and Select on the overflow's ranges.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEndpointMovesAtDocumentEdgesAndCrossing)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies endpoint moves by line, paragraph and format at the start and end of a RichTextBlock document, and moving the end back across the start.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRichTextBlockInlineUIContainerAndLinkChildren)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that the children of a RichTextBlock text range are the element in an InlineUIContainer and the Hyperlink, in document order.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTrimmedTextCharacterNavigationWithClusters)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that UIA character navigation over trimmed RichTextBlock and inline TextBlock text containing multi-character clusters succeeds and matches untrimmed text.")
        END_TEST_METHOD()
    };

} } } } } }
