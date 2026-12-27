// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DManip {

        // Edge auto-scrolling of a grouped ListView (sticky group headers) whose ScrollViewer has top, left and
        // top-left headers, driven by a mouse drag of one of its items held over the ListView's edges.
        class ListViewAutoScrollInputCoverageIntegrationTests : public WEX::TestClass<ListViewAutoScrollInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ListViewAutoScrollInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a77e56a5-6336-4de8-840a-6750d0e0239c")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(EdgeAutoScrollKeepsScrollViewerHeadersAndStickyGroupHeaderInPlace)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that holding a dragged ListView item over the bottom edge of a grouped ListView auto-scrolls it to the end of its content, while the ScrollViewer top and top-left headers stay in place, the left header follows the content vertically only, and the header of the group at the top of the viewport stays visible there.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(EdgeAutoScrollReversesWhenDragMovesToOppositeEdge)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that moving a dragged ListView item from the bottom edge, where the ListView auto-scrolls down, to its top edge makes the ListView auto-scroll back up to the start of its content.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ChangeViewDuringEdgeAutoScrollReachesTargetAndAutoScrollContinues)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that offset-only ChangeView calls, one without and one with animation, issued while a ListView auto-scrolls because a dragged item is held over its bottom edge, are accepted and that the view reaches each requested offset before the auto-scroll reaches the end of the content and in less than half the time the auto-scroll alone, at the rate measured just before the request, would take to cover the same distance, after which the auto-scroll continues, never scrolling back up, until it comes to rest at the end of the content (within a few pixels, animations being enabled).")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }
