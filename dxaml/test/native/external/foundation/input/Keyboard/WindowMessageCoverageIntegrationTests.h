// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Keyboard {

        // Keyboard paths of the island window message handling: the F16/F17 copy/paste keys that are consumed before
        // routed key events, the Tab accelerator pass for a focused panel that does not host an HWND, and the extended-key status
        // that the island packs into character messages.
        class WindowMessageCoverageIntegrationTests : public WEX::TestClass<WindowMessageCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(WindowMessageCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"32301317-5c46-4350-8af6-a06552076e89;d04573b8-e899-4822-bb72-9f4743c89d36")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(FunctionKeysF16F17AreConsumedBeforeKeyEvents)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that F16 and F17 (the copy and paste keys) raise no PreviewKeyDown, KeyDown, PreviewKeyUp or KeyUp, even for handled-events listeners, while F15 is routed normally, and that the focused TextBox keeps keyboard focus.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(TabMovesFocusOutOfFocusableCustomPanel)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that Tab moves keyboard focus from a focused custom Panel that does not host an HWND to the next element, and Shift+Tab moves it back.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CharacterReceivedReportsExtendedKeyStatus)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that the numeric keypad divide key raises one CharacterReceived with KeyStatus.IsExtendedKey and types '/' into the focused TextBox, while an ordinary letter key raises one CharacterReceived without it.")
            END_TEST_METHOD()
        };

    } } }
} } } }
