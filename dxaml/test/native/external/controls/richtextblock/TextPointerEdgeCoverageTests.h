// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    class TextPointerEdgeCoverageTests : public WEX::TestClass<TextPointerEdgeCoverageTests>
    {
    public:
        BEGIN_TEST_CLASS(TextPointerEdgeCoverageTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRichTextBlockOverflowPositionFromPointAndEmptyTextPattern)
            TEST_METHOD_PROPERTY(L"Description", L"RichTextBlockOverflow.GetPositionFromPoint maps a point to the overflowed text of its master (start and end of its first line), and returns null for an overflow without overflowed content, an overflow without a master and a RichTextBlock that was never laid out (non-null once it is). The Text pattern of an empty linked overflow has a null DocumentRange, while a filled one covers only its own part.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextBlockSelectionEdgesFollowSelectionEnabled)
            TEST_METHOD_PROPERTY(L"Description", L"TextBlock.SelectionStart/SelectionEnd return pointers into that TextBlock at exactly the edges of a programmatic selection (and SelectedText matches) while text selection is enabled; they are null on a TextBlock with selection disabled and after selection is disabled.")
        END_TEST_METHOD()
    };

} } } } } }
