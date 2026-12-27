// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBlock {

    // Word navigation of the TextBlock text pattern (UI Automation TextUnit.Word).
    class TextBlockWordNavigationIntegrationTests : public WEX::TestClass<TextBlockWordNavigationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBlockWordNavigationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyUiaWordNavigationForNonSpacedLanguageAndPunctuation)
            TEST_METHOD_PROPERTY(L"Description", L"Walking the text pattern of a TextBlock by TextUnit.Word forward and backward visits the same words: in 'ab, cd' the comma is a word of its own (', ') for ja-JP, zh-CN, th-TH and ko and part of the first word ('ab, ') for en-US and kok; in 'x!' LF ' ?y' (en-US) the words are 'x!', the line break with the space, and '?y'.")
        END_TEST_METHOD()
    };

} } } } } }
