// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DManip {

        // ScrollViewer DirectManipulation viewport lifecycle while an animated ChangeView is in flight: content shrink,
        // content replacement and move, removal and re-insertion in the tree, headers and secondary content
        // relationships added or removed, manipulability toggled by a zero width, and a relationship on a ScrollViewer out of the tree.
        class ScrollViewerViewportLifecycleInputCoverageIntegrationTests : public WEX::TestClass<ScrollViewerViewportLifecycleInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ScrollViewerViewportLifecycleInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a77e56a5-6336-4de8-840a-6750d0e0239c")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(SecondaryContentsFollowContentShrinkAndScrollViewerReAddDuringAnimatedChangeView)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that when the content shrinks during an animated ChangeView the view clamps to the new scrollable height with headers pinned and secondary content relationships following the offset, and that a ScrollViewer removed and re-added in the same dispatch during an animated ChangeView keeps the view it had when it left the tree (the animation neither completes nor resumes), keeps its headers pinned and scrolls normally afterwards.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PrimaryContentSwappedAndMovedToAnotherScrollViewerDuringAnimatedChangeView)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that replacing the content during an animated ChangeView clamps the view to the new extent, and that moving the content to a second ScrollViewer during an animated ChangeView leaves the first one empty at offset 0, the second one scrollable over that content and a third, unrelated ScrollViewer at its own offsets with no view change.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(HeadersAndRelationshipsAddedAndRemovedDuringAnimatedChangeView)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that headers and secondary content relationships added during an animated ChangeView follow the view once it completes, that a header and a relationship removed during the same animation are detached, and that removing a relationship whose secondary element no longer exists succeeds.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SecondaryContentsFollowViewAfterZeroWidthToggle)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that after a ScrollViewer with headers and secondary content relationships is collapsed to zero width and restored, an animated ChangeView reaches its target with headers pinned and relationships following the offsets.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(RelationshipAppliedToScrollViewerOutOfTreeHasNoEffect)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a secondary content relationship applied to a ScrollViewer that is not in the tree is accepted and has no effect: the secondary element's transform and dependency property holder keep their values while a ScrollViewer in the tree completes an animated ChangeView. The relationship is left pending until XAML shuts down.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }
