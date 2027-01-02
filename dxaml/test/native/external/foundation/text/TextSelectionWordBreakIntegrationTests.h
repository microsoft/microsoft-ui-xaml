// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    // Word selection by mouse double-click in selectable TextBlock and RichTextBlock elements.
    class TextSelectionWordBreakIntegrationTests : public WEX::TestClass<TextSelectionWordBreakIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextSelectionWordBreakIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyDoubleClickSelectsPunctuationRunsAndLastWord)
            TEST_METHOD_PROPERTY(L"Description", L"A double-click on any character of a run of punctuation selects exactly that run, without the following space, whether the run is in the middle, at the start or at the end of the text or is a single character; a double-click on a letter selects the word with its trailing space; a double-click on the last word of a TextBlock whose last Run is nested in Bold and Italic, or of a RichTextBlock paragraph that is followed by another one, selects exactly that word; so does a double-click on the latter half of the last character of a Run.")
        END_TEST_METHOD()
    };

} } } } } }
