// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    // TextBox private interfaces, linguistic alternatives, header visibility, delete button input filtering and
    // manipulation events.
    class TextBoxCoverageIntegrationTests : public WEX::TestClass<TextBoxCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBoxCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPrivateInterfaceMembersRoundTrip)
            TEST_METHOD_PROPERTY(L"Description", L"The TextBox private members (desktop popup menu, prevent edit focus loss) and its input validation members (error template, validation kind, errors, events) return what is written, and ForceEditFocusLoss takes focus away from the TextBox without changing its text.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLinguisticAlternativesCompleteEmptyWithoutIme)
            TEST_METHOD_PROPERTY(L"Description", L"Without an IME composition, TextBox.GetLinguisticAlternativesAsync completes successfully with an empty list and leaves the text unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHeaderPresenterVisibilityForTemplateAndEmptyStringHeader)
            TEST_METHOD_PROPERTY(L"Description", L"The header presenter is visible for a HeaderTemplate without Header, collapsed for an empty-string Header and visible again for a non-empty Header.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyObjectHeaderShowsItsText)
            TEST_METHOD_PROPERTY(L"Description", L"An object as Header without a HeaderTemplate raises no exception and shows its text: on a TextBox that gets it before or after its template is applied, and on an AutoSuggestBox and an editable ComboBox, which hand their Header on to the TextBox in their template.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEmptyStringHeaderStaysHiddenAndNumberHeaderShows)
            TEST_METHOD_PROPERTY(L"Description", L"A TextBox that is loaded with an empty string as Header shows no header, and one that is loaded with a number shows the number.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDeleteButtonMouseClickClearsTextWithoutForwardingPointer)
            TEST_METHOD_PROPERTY(L"Description", L"Mouse input on the delete button is not treated as TextBox input: a right-click on it opens no context flyout and keeps the text, and a left click clears the text once while the TextBox keeps focus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEditHostPairsTextPressesReleasedOverDeleteButton)
            TEST_METHOD_PROPERTY(L"Description", L"With the edit host context menu (no ContextFlyout) and a delete button over the text, a right-click on the delete button raises no ContextMenuOpening, one on the text raises it once, and a right tap pressed on the text and released over the delete button still raises it: the release is paired with the forwarded press.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMouseDragRaisesManipulationEvents)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse drag on a TextBox with ManipulationMode=All raises ManipulationStarted once during the drag and ManipulationCompleted once after the release.")
        END_TEST_METHOD()
    };

}}}}}}
