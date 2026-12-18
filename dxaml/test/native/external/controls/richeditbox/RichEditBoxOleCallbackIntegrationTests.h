// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichEditBox {

    class RichEditBoxOleCallbackIntegrationTests : public WEX::TestClass<RichEditBoxOleCallbackIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichEditBoxOleCallbackIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPastedBitmapObjectCanBeDeletedAndRestored)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that in a RichEditBox whose default (non-null) ContextFlyout is replaced by null, Ctrl+V of a clipboard bitmap between two characters raises Paste once and inserts exactly one object placeholder (U+FFFC) at the caret, that Delete in front of and Backspace behind the object each remove only that object, and that Undo (CanUndo true) restores it and Redo (CanRedo true) removes it again.")
        END_TEST_METHOD()
    };

} } } } } }
