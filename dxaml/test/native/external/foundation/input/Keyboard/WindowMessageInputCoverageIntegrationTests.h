// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Keyboard {

        // Window messages that the hosting window forwards to XAML, injected through the test hook.
        class WindowMessageInputCoverageIntegrationTests : public WEX::TestClass<WindowMessageInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(WindowMessageInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"aa6364d2-41fe-4bec-a849-584f1f309baf")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(WindowMoveMessageExitsAccessKeyDisplayMode)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that moving the window (WM_MOVE) exits access key display mode and leaves the focused TextBox's text, selection and focus unchanged.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ContextMenuMessageRaisesRightTappedOnFocusedElement)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a WM_CONTEXTMENU window message (what a keyboard context menu request produces) raises one RightTapped on the focused element, positioned at its center, and is reported as handled by XAML whether or not the app handles the RightTapped event.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(InputLanguageChangeMessageSetsEmptyTextBoxDirection)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that XAML reports WM_INPUTLANGCHANGE as handled with a Button or a TextBox focused, that a digit typed into a focused, emptied TextBox with DetectFromContent alignment starts in the right half after switching to a right-to-left input language and in the left half after switching back, and that a language change leaves existing text, selection and focus unchanged.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }
