// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    // TextElement public API rules, TextPointer edges (PlainTextPosition) and Paragraph margin validation.
    class TextElementCoverageIntegrationTests : public WEX::TestClass<TextElementCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextElementCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyFindNameResolvesWithinNamescope)
            TEST_METHOD_PROPERTY(L"Description", L"TextElement.FindName resolves names in the element's own XAML namescope, returns null for unknown names and rejects an empty name.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAccessKeyScopeOwnerValidation)
            TEST_METHOD_PROPERTY(L"Description", L"TextElement.AccessKeyScopeOwner rejects non-UI owners and text elements that are not access key scopes, and accepts scopes and null.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyXamlRootAssignmentRules)
            TEST_METHOD_PROPERTY(L"Description", L"TextElement.XamlRoot can be assigned once (and re-assigned to the same value) but not cleared or changed afterwards.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextPointerParentAndNegativeOffsetsAtContentEdges)
            TEST_METHOD_PROPERTY(L"Description", L"TextPointer.Parent at TextBlock and empty-Paragraph edges, and GetPositionAtOffset with negative offsets up to and past the content start.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidParagraphMarginIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Paragraph.Margin rejects negative and NaN sides (one at a time) and keeps the previous value; zero is accepted.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyParagraphMarginFromMarkupOnBothParserRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"Paragraph.Margin from a markup string, a Thickness resource or a Thickness property element is applied exactly, and negative markup margins fail the load, on both parser routes.")
        END_TEST_METHOD()

    };

}}}}}}