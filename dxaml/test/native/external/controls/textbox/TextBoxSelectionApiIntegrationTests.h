// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class TextBoxSelectionApiIntegrationTests : public WEX::TestClass<TextBoxSelectionApiIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBoxSelectionApiIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySelectRejectsNegativeArgumentsAndSelectedTextReplacesSelection)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that TextBox.Select throws E_INVALIDARG for a negative start or length and leaves the text and selection unchanged, accepts a zero start, a zero length and a start equal to the text length, and that assigning SelectedText replaces the selection or inserts at a caret leaving the new text selected, and an empty SelectedText deletes the selection leaving a caret at its start.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGetRectFromCharacterIndexRejectsOutOfRangeIndices)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that TextBox.GetRectFromCharacterIndex throws E_INVALIDARG for index -1, for an index equal to the text length (leading and trailing edge) and for index 0 of an empty TextBox, while for the last character both edges return zero-width rectangles with the same top and the same positive height and the trailing edge lies right of the leading edge, and a character's leading edge equals the previous character's trailing edge and lies left of the last character's leading edge.")
        END_TEST_METHOD()
    };

} } } } } }
