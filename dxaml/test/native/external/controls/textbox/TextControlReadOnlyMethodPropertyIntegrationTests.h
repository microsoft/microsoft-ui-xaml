// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class TextControlReadOnlyMethodPropertyIntegrationTests : public WEX::TestClass<TextControlReadOnlyMethodPropertyIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextControlReadOnlyMethodPropertyIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyStyleSettersCannotOverrideReadOnlyEditState)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that Style setters assigning True to the read-only TextBox.CanUndo, CanRedo and CanPasteClipboardContent and PasswordBox.CanPasteClipboardContent do not stop the styles from loading and applying their later Tag setter, and are ignored: the properties report false on fresh controls with an empty clipboard and then follow the real state (CanUndo after typing, CanRedo after Ctrl+Z, CanPasteClipboardContent when the clipboard holds text and again false when it is cleared).")
        END_TEST_METHOD()
    };

} } } } } }
