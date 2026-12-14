// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics {

        // Reveal focus visuals (Application.FocusVisualKind = Reveal) during keyboard navigation and key presses.
        // The Reveal lights themselves are not observable through public API; these tests assert only the focus, press and
        // click behavior that must keep working while the lights animate.
        class RevealFocusInputCoverageIntegrationTests : public WEX::TestClass<RevealFocusInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(RevealFocusInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"02f4717a-a120-494b-a28e-9a2cbd41ca58")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(RevealFocusFollowsArrowKeyNavigationInAllDirections)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that with Reveal focus visuals, arrow keys move keyboard focus around a 2x2 grid of large buttons in all four directions.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(RevealFocusedButtonPressAndReleaseWithSpace)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that with Reveal focus visuals, Space presses and releases the keyboard-focused button: pressed while held, one Click per release, focus retained.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } }
} } } }
