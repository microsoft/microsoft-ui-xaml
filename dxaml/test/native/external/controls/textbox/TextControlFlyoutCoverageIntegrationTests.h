// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class TextControlFlyoutCoverageIntegrationTests : public WEX::TestClass<TextControlFlyoutCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextControlFlyoutCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyUnhandledKeyDismissesTransientContextFlyoutForEachTextOwner)
            TEST_METHOD_PROPERTY(L"Description", L"For a TextBox, TextBlock, RichTextBlock and RichTextBlockOverflow, an unmodified key that nothing in the flyout handles closes a transient ContextFlyout opened by right-click and is not delivered as input; a standard ContextFlyout stays open.")
        END_TEST_METHOD()
    };

}}}}}}
