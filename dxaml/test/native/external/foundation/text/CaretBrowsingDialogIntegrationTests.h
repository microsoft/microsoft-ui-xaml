// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    // F7 caret-browsing dialog (CaretBrowsingDialog.cpp). Caret-browsing state is process-global; every method resets it.
    class CaretBrowsingDialogIntegrationTests : public WEX::TestClass<CaretBrowsingDialogIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CaretBrowsingDialogIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyF7TurnOnThenTurnOffDialogTogglesCaretBrowsing)
            TEST_METHOD_PROPERTY(L"Description", L"F7 shows the turn-on dialog (ignored while open), Yes enables caret browsing, the next F7 shows the turn-off dialog and Yes disables it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyF7DialogNoWithDoNotAskAgainDisablesF7)
            TEST_METHOD_PROPERTY(L"Description", L"No with 'do not ask again' checked keeps caret browsing off and makes later F7 presses do nothing.")
        END_TEST_METHOD()


        BEGIN_TEST_METHOD(VerifyF7DialogDoNotAskAgainWithYesTogglesWithoutDialog)
            TEST_METHOD_PROPERTY(L"Description", L"No without the checkbox asks again on the next F7; Yes with the checkbox enables caret browsing and later F7 presses toggle it without a dialog.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyF7WithoutSelectableTextShowsNoDialog)
            TEST_METHOD_PROPERTY(L"Description", L"F7 shows no dialog when no TextBlock in the content allows text selection, and shows it once a nested TextBlock does.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyF7WithUnlinkedRichTextBlockOverflowShowsDialog)
            TEST_METHOD_PROPERTY(L"Description", L"F7 does not crash on a RichTextBlockOverflow that no RichTextBlock links to, and still finds the selectable TextBlock after it.")
        END_TEST_METHOD()
    };

}}}}}}