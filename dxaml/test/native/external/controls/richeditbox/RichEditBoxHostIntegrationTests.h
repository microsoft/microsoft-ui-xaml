// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichEditBox {

    class RichEditBoxHostIntegrationTests : public WEX::TestClass<RichEditBoxHostIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichEditBoxHostIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyTextChangeRaisesUiaTextChangedAndCreatesPeer)
            TEST_METHOD_PROPERTY(L"Description", L"A RichEditBox text change creates no automation peer without a UIA TextChanged listener; with a listener on the window it creates the peer of a RichEditBox that had none and raises TextChanged only from that RichEditBox.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHyperlinkCursorFollowsReadOnlyAndCtrlState)
            TEST_METHOD_PROPERTY(L"Description", L"Over a RichEditBox hyperlink the island cursor is the I-beam in an editable box without Ctrl and the arrow when the pointer enters the link with Ctrl held or Ctrl is pressed over it; it returns to the I-beam when Ctrl is released or the pointer leaves the link, after which Ctrl over plain text keeps the I-beam. In a read-only box the link shows the arrow without Ctrl and keeps it when Ctrl is released.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFileSchemeLinkActivationIsNotLaunched)
            TEST_METHOD_PROPERTY(L"Description", L"Activating a file: hyperlink in a RichEditBox (plain click and Ctrl+click in an editable box, Enter with the caret in the link, click in a read-only box) never launches it: the test window stays in the foreground, the box keeps focus and the document text is unchanged (Enter in the link activates it instead of inserting a paragraph); a plain click in the editable box places the caret inside the link.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
