// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class HyperlinkCaretFocusIntegrationTests : public WEX::TestClass<HyperlinkCaretFocusIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(HyperlinkCaretFocusIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyCaretBrowsingFocusMovesCaretToHyperlink)
            TEST_METHOD_PROPERTY(L"Description", L"Validates, for a hyperlink in a selectable TextBlock, a RichTextBlock and a RichTextBlockOverflow (whose RichTextBlock owns the selection), that with caret browsing on, keyboard focus on the hyperlink collapses a selection that starts or ends outside the hyperlink to the hyperlink's ContentStart, keeps a caret inside the hyperlink or at its ContentEnd, and that neither focusing the hyperlink with caret browsing off nor moving focus away from it moves the caret.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHyperlinkAddedDuringAccessKeyModeIsInvokable)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a hyperlink with an AccessKey that enters the tree while access key display mode is active raises AccessKeyDisplayRequested and is clicked by its access key, and that a hyperlink added after the mode ended raises no AccessKeyDisplayRequested.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHyperlinkInlinesSetterRejectsNullAndNonEmptyCollections)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that setting Hyperlink.Inlines to null or to a collection that already has an inline fails with E_DO_INVALID_CONTENT (0x800F0904) and keeps the hyperlink's Run, while assigning its own empty collection succeeds.")
        END_TEST_METHOD()
    };

} } } } } }
