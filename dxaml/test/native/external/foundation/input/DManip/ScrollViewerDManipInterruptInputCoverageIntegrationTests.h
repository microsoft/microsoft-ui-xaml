// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DManip {

        // ScrollViewer and ListView view changes interrupted or modified by input, content changes, overpan mode changes
        // and programmatic view changes while a DirectManipulation viewport is active.
        class ScrollViewerDManipInterruptInputCoverageIntegrationTests : public WEX::TestClass<ScrollViewerDManipInterruptInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ScrollViewerDManipInterruptInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a77e56a5-6336-4de8-840a-6750d0e0239c")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(MouseWheelOverContentCollapsedDuringAnimatedBringIntoViewIsNotHandled)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse wheel notch received during an animated StartBringIntoView is handled by the ScrollViewer, but is left unhandled when the content collapses itself in its own PointerWheelChanged handler.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(MouseWheelScrollsDraggableScrollViewerWithoutStartingDrag)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse wheel notch scrolls a ScrollViewer with CanDrag set by the same distance as without CanDrag, and does not start a drag.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(NonAnimatedZoomDuringMouseWheelScrollIsApplied)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a non-animated zoom ChangeView issued while a mouse wheel scroll is in progress is accepted and applied, and that the mouse wheel keeps scrolling afterwards.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

#ifdef DBG
            BEGIN_TEST_METHOD(ListViewArrowKeyDuringAnimatedScrollCompletesTheScroll)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that, with animated ListView keyboard navigation turned on, an arrow key pressed during an animated ChangeView of the ListView's ScrollViewer completes the scroll at its target and moves focus to the next item.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
#endif

            BEGIN_TEST_METHOD(OverpanModesChangedDuringAnimatedChangeViewKeepHeadersPinned)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that, on a ScrollViewer with headers, disabling overpan while the ScrollViewer is idle and enabling it again from the first intermediate view change of an animated ChangeView, while the view is between its start and its target, does not keep that ChangeView, the one before it or a later one from reaching their targets, and that the headers keep following the content only along their scrolling axis.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CenteredContentResizedDuringAnimatedChangeViewStaysAligned)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that centered content narrower or shorter than the viewport, resized during an animated ChangeView along the other axis, ends centered when still smaller than the viewport and aligned with the viewport origin when larger, while the ChangeView reaches its target.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }
