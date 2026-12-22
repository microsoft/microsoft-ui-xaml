// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class TextContextMenuSpellCheckIntegrationTests : public WEX::TestClass<TextContextMenuSpellCheckIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextContextMenuSpellCheckIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyProofingMenuIgnoreAllClearsMisspelling)
            TEST_METHOD_PROPERTY(L"Description", L"Clicking Ignore in the proofing menu of a misspelled word leaves the text unchanged and stops flagging every occurrence of that word, while a different unknown word stays flagged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyProofingMenuIgnoreOnceKeepsRepeatedWord)
            TEST_METHOD_PROPERTY(L"Description", L"Clicking Ignore in the proofing menu of a repeated word raises the item's Click, keeps the text unchanged (the repetition is not deleted) and leaves the later repetition of the same word and the repetition of another word flagged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyStaleProofingMenuItemsAreNoOps)
            TEST_METHOD_PROPERTY(L"Description", L"Proofing menu items clicked after the selection changed since the menu was built do nothing: Add to dictionary leaves the word flagged and unknown to a new spell checker, and Stop correcting keeps the autocorrected text and its Stop correcting entry. The same items clicked while current (on another unknown word, and on a fresh autocorrection in a new TextBox) take effect: Add to dictionary stops offering the word as misspelled and a new spell checker accepts it, and Stop correcting restores the typed word and removes the entry.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLegacyContextMenuOpeningForTextOwnersWithoutFlyout)
            TEST_METHOD_PROPERTY(L"Description", L"Without a ContextFlyout, the Apps key raises an unhandled ContextMenuOpening exactly once from a selected TextBlock/RichTextBlock (at the owner top-left; not for an empty TextBlock selection), from a RichEditBox and a PasswordBox with content (inside the owner), and from a read-only TextBox only when it has a selection.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
