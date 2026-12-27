// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DManip {

        // ScrollViewer view changes driven by ChangeView and the mouse wheel while a DirectManipulation viewport is
        // active, including header (secondary) content, content replacement and removal from the tree.
        class ScrollViewerDManipInputCoverageIntegrationTests : public WEX::TestClass<ScrollViewerDManipInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ScrollViewerDManipInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"32301317-5c46-4350-8af6-a06552076e89")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(HeadersStayPinnedDuringAnimatedChangeViewAndMouseWheel)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that ScrollViewer top, left and top-left headers follow the content only along their scrolling axis during an animated ChangeView and mouse wheel scrolling.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(HeaderRemovalAndContentSwapWhileViewportActive)
                TEST_METHOD_PROPERTY(L"Description", L"Validates removing a header during an animated ChangeView, replacing the content with a smaller one (offsets clamp to the new extent) and adding the header back.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(AnimatedChangeViewRedirectedBySecondChangeView)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a second animated ChangeView issued during an animated ChangeView wins, and that CancelDirectManipulations during an animated ChangeView succeeds and leaves a stable view on the path, short of the target.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ZoomFactorFollowsZoomLimitChangesAfterAnimatedZoom)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that after an animated zoom, lowering MaxZoomFactor and raising MinZoomFactor clamp the ZoomFactor of the active viewport.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ScrollViewerRemovedDuringAnimatedChangeView)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a ScrollViewer removed from the tree during an animated ChangeView raises no further view changes, keeps its original view and scrolls normally after it is added back.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(MouseWheelDuringAnimatedBringIntoViewScrollsFromItsTarget)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse wheel notch received during an animated StartBringIntoView is not lost: the view ends one wheel notch beyond the bring-into-view target without first coming to rest at the target, as an uninterrupted bring-into-view does.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }
