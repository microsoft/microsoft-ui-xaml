// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Focus {

        // Drives DesktopWindowXamlSource.NavigateFocus on a second XAML island (a child window of the test window, on
        // the same UI thread), which is how a host moves keyboard focus into an island.
        class IslandFocusNavigationInputCoverageIntegrationTests : public WEX::TestClass<IslandFocusNavigationInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(IslandFocusNavigationInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a77e56a5-6336-4de8-840a-6750d0e0239c")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(DirectionalNavigateFocusUsesHintRect)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that NavigateFocus with Left/Right/Up/Down focuses the element nearest to the host's hint rectangle in that direction.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DirectionalNavigateFocusWithoutCandidateDepartsWithProjectedOrigin)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that directional NavigateFocus into an island without a candidate returns focus to the host with the hint rectangle projected across the island.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ProgrammaticAndRestoreNavigateFocus)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that Programmatic NavigateFocus focuses the first focusable element when nothing is focused, and that Programmatic and Restore keep an existing focused element.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(NavigateFocusIntoIslandWithoutFocusableContent)
                TEST_METHOD_PROPERTY(L"Description", L"Validates NavigateFocus into islands that have no content or no focusable content: no content element is focused.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }
