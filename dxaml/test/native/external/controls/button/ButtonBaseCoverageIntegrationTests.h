// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Button {

    class ButtonBaseCoverageIntegrationTests : public WEX::TestClass<ButtonBaseCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ButtonBaseCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(HoverClickModeIgnoresPointerPressAndRelease)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Button whose ClickMode is set to Hover through ButtonBase.ClickModeProperty clicks when the mouse enters it, leaves mouse presses and releases on it unhandled without clicking, and clicks again on the next entry; after switching to Release, presses and releases are handled and click.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OtherKeyCancelsSpacePress)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that pressing another key while Space is held on a focused Button releases its pressed state, so releasing Space does not click; a plain Space press still clicks.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }
