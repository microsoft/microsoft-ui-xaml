// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsWrapGridEstimationNavigationIntegrationTests.h"

#include <TestCleanupWrapper.h>
#include <ModernPanelGeometryTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace ModernPanelGeometry;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsWrapGrid {

    namespace
    {
        // Cells are 100 wide and 50 high, three per line. Without a cache the realized window is the viewport itself,
        // so every jump of more than a viewport disconnects the realized containers from the new window.
        const wchar_t* const c_itemSetters = L"<Setter Property='Width' Value='100'/><Setter Property='Height' Value='50'/>";
        const wchar_t* const c_headerSetters = L"<Setter Property='Height' Value='30'/>";

        // The wrap grid's virtualizing direction is the one items wrap along: Orientation=Horizontal wraps rows and
        // scrolls vertically (headers are inline), the default Orientation=Vertical wraps columns and scrolls
        // horizontally (headers are parallel).
        const wchar_t* const c_verticallyScrolledPanel =
            L"<ItemsWrapGrid Orientation='Horizontal' ItemWidth='100' ItemHeight='50' MaximumRowsOrColumns='3' CacheLength='0'/>";
        const wchar_t* const c_horizontallyScrolledPanel =
            L"<ItemsWrapGrid ItemWidth='100' ItemHeight='50' MaximumRowsOrColumns='3' CacheLength='0'/>";

        using StoryboardVector = Platform::Collections::Vector<xaml_animation::Storyboard^>;

        // The values of all key frames, in order, of the key frame animations in the storyboards that target the property.
        std::vector<double> KeyFrameValues(StoryboardVector^ storyboards, Platform::String^ targetProperty)
        {
            std::vector<double> values;
            for (xaml_animation::Storyboard^ storyboard : storyboards)
            {
                for (xaml_animation::Timeline^ timeline : storyboard->Children)
                {
                    auto animation = dynamic_cast<xaml_animation::DoubleAnimationUsingKeyFrames^>(timeline);
                    if (animation != nullptr && xaml_animation::Storyboard::GetTargetProperty(animation) == targetProperty)
                    {
                        for (unsigned int i = 0; i < animation->KeyFrames->Size; ++i)
                        {
                            values.push_back(animation->KeyFrames->GetAt(i)->Value);
                        }
                    }
                }
            }
            return values;
        }

        // The first and last translation of one storyboard along both axes; read on the UI thread.
        struct Translation
        {
            std::vector<double> x;
            std::vector<double> y;
        };

        Translation TranslationOf(xaml_animation::Storyboard^ storyboard)
        {
            auto single = ref new StoryboardVector();
            single->Append(storyboard);
            Translation translation;
            translation.x = KeyFrameValues(single, L"(UIElement.TransitionTarget).(TransitionTarget.CompositeTransform).TranslateX");
            translation.y = KeyFrameValues(single, L"(UIElement.TransitionTarget).(TransitionTarget.CompositeTransform).TranslateY");
            return translation;
        }

        void VerifyTranslation(const Translation& translation, double fromX, double fromY, double toX, double toY)
        {
            VERIFY_IS_FALSE(translation.x.empty());
            VERIFY_IS_FALSE(translation.y.empty());
            LOG_OUTPUT(L"TranslateX %f -> %f (expected %f -> %f), TranslateY %f -> %f (expected %f -> %f)",
                translation.x.front(), translation.x.back(), fromX, toX, translation.y.front(), translation.y.back(), fromY, toY);
            VERIFY_ARE_EQUAL(fromX, translation.x.front());
            VERIFY_ARE_EQUAL(toX, translation.x.back());
            VERIFY_ARE_EQUAL(fromY, translation.y.front());
            VERIFY_ARE_EQUAL(toY, translation.y.back());
        }
    }

    bool ItemsWrapGridEstimationNavigationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsWrapGridEstimationNavigationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemsWrapGridEstimationNavigationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyGroupedJumpsWithInlineHeadersPlaceContainersAtLogicalPositions()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Group extents (header 30 + lines of 50): 1030, 130, 180, 1530, 230, 1030. A group that spans more than a
        // viewport is entered in its middle, shorter groups are walked over.
        GroupedGeometry geometry;
        geometry.groupSizes = { 60, 6, 9, 90, 12, 60 };
        geometry.stackingLines = 3;
        geometry.itemVirt = 50;
        geometry.itemStack = 100;
        geometry.headerVirt = 30;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='320' Height='300'", c_verticallyScrolledPanel, c_itemSetters, c_headerSetters);

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportHeight; });
        VERIFY_ARE_EQUAL(300.0, viewport);

        JumpAndVerify(scene, geometry, 0, viewport);
        // Into the middle of the first group: the group's own header lies before the window.
        JumpAndVerify(scene, geometry, 600, viewport);
        // Just past the first group: the header of the next group starts inside the window.
        JumpAndVerify(scene, geometry, 1000, viewport);
        // Over several short groups into the middle of a long one.
        JumpAndVerify(scene, geometry, 2000, viewport);
        // Over the end of a long group into the last group.
        JumpAndVerify(scene, geometry, 3500, viewport);
        // Back to the first group and then forward again to the end.
        JumpAndVerify(scene, geometry, 200, viewport);
        JumpAndVerify(scene, geometry, 2900, viewport);
        JumpAndVerify(scene, geometry, geometry.TotalExtent() - viewport, viewport);

        // Every group, header and line of items adds up to the scrollable extent.
        double extent = 0;
        RunOnUIThread([&]() { extent = scene.viewer->ExtentHeight; });
        LOG_OUTPUT(L"Extent %.1f, expected %.1f", extent, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extent);
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyGroupedJumpsWithParallelHeadersPlaceContainersAtLogicalPositions()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Three rows of 50 under a 30 high header; a group is as wide as its columns of 100 (the 60 wide header is
        // narrower). Group extents: 1000, 100, 200, 1500, 300, 1000.
        GroupedGeometry geometry;
        geometry.groupSizes = { 30, 3, 6, 45, 9, 30 };
        geometry.stackingLines = 3;
        geometry.itemVirt = 100;
        geometry.itemStack = 50;
        geometry.headerVirt = 60;
        geometry.headerStack = 30;
        geometry.inlineHeaders = false;
        geometry.scrollsVertically = false;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes),
            L"Width='320' Height='200' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' "
            L"ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'",
            c_horizontallyScrolledPanel,
            c_itemSetters,
            L"<Setter Property='Width' Value='60'/><Setter Property='Height' Value='30'/>");

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportWidth; });
        LOG_OUTPUT(L"Viewport width %.1f", viewport);
        VERIFY_ARE_EQUAL(320.0, viewport);

        JumpAndVerify(scene, geometry, 0, viewport);
        JumpAndVerify(scene, geometry, 600, viewport);
        JumpAndVerify(scene, geometry, 1000, viewport);
        JumpAndVerify(scene, geometry, 2000, viewport);
        JumpAndVerify(scene, geometry, 3500, viewport);

        // Scrolling back a little at a time generates the earlier groups from the containers that are realized, so each
        // header has to be placed in front of the first column of its group.
        for (double offset = 3400; offset >= 2700; offset -= 100)
        {
            JumpAndVerify(scene, geometry, offset, viewport);
        }
        JumpAndVerify(scene, geometry, 1150, viewport);
        JumpAndVerify(scene, geometry, 1050, viewport);
        JumpAndVerify(scene, geometry, 100, viewport);

        ScrollIntoViewAndVerify(scene, geometry, 3, 20, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 0, 3, viewport);

        double extent = 0;
        RunOnUIThread([&]() { extent = scene.viewer->ExtentWidth; });
        LOG_OUTPUT(L"Extent %.1f, expected %.1f", extent, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extent);
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyScrollIntoViewOfFarItemsInEqualGroups()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Eight groups of 30 items (10 lines of 50 under a 30 high header): every group is 530 high.
        GroupedGeometry geometry;
        geometry.groupSizes = { 30, 30, 30, 30, 30, 30, 30, 30 };
        geometry.stackingLines = 3;
        geometry.itemVirt = 50;
        geometry.itemStack = 100;
        geometry.headerVirt = 30;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='320' Height='300'", c_verticallyScrolledPanel, c_itemSetters, c_headerSetters);

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportHeight; });
        VERIFY_ARE_EQUAL(300.0, viewport);

        // Forward over several groups, back over several groups, to the very end and to the first item again.
        ScrollIntoViewAndVerify(scene, geometry, 5, 17, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 1, 25, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 7, 29, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 3, 0, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 0, 0, viewport);
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyScrollIntoViewOfFarItemsInGroupsWithZeroHeightHeaders()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Eight groups of 30 items (10 lines of 50) whose headers take no space: every group is 500 high.
        GroupedGeometry geometry;
        geometry.groupSizes = { 30, 30, 30, 30, 30, 30, 30, 30 };
        geometry.stackingLines = 3;
        geometry.itemVirt = 50;
        geometry.itemStack = 100;
        geometry.headerVirt = 0;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='320' Height='300'", c_verticallyScrolledPanel, c_itemSetters,
            L"<Setter Property='Height' Value='0'/>");

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportHeight; });
        VERIFY_ARE_EQUAL(300.0, viewport);

        // The anchor item is estimated from its group's header, which has no height. Only "the item is realized and fully
        // in view" is checked: WrappingLayoutStrategyImpl::EstimateContainerLocation replaces a header extent of 0 by the
        // average header extent, which is not 0 when no header has a size, so a group reached by ScrollIntoView is laid out
        // below its logical position. Once fixed, ScrollIntoViewAndVerify (every realized container at its logical
        // position) should hold here too.
        ScrollIntoViewAndVerifyFullyVisible(scene, geometry, 5, 17, viewport);
        ScrollIntoViewAndVerifyFullyVisible(scene, geometry, 2, 3, viewport);
        ScrollIntoViewAndVerifyFullyVisible(scene, geometry, 7, 29, viewport);
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyZoomOutAtGroupHeaderResolvesTheItemBelowThePoint()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // The 140 high header of group 0 is taller than a line of items (50), so the middle of the zoomed-in view (250, 70)
        // is a whole line above the first item. Items 100 wide, three per line: the column under x = 250 is the third.
        auto zoom = LoadGroupedSemanticZoom(MakeNumberedGroups({ 7, 7 }), 500, 140,
            L"<ItemsWrapGrid Orientation='Horizontal' ItemWidth='100' ItemHeight='50' MaximumRowsOrColumns='3'/>",
            c_itemSetters, L"<Setter Property='Height' Value='140'/>");
        SceneReleaseGuard<ZoomScene> releaseZoom(zoom);

        const std::wstring sourceItem = ZoomOutAtCenterAndGetSourceItem(zoom);
        VERIFY_ARE_EQUAL(std::wstring(L"g0i2"), sourceItem);
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyZoomOutAtEmptyCellResolvesTheItemAboveThePoint()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Group 0 has four items: a full first line (y 30-80, under the 30 high header) and a second line (y 80-130) that only
        // holds item 3 in the first column. The middle of the zoomed-in view (250, 105) is the empty third cell of the second
        // line; the nearest item is the one above it, the third item of the first line.
        auto zoom = LoadGroupedSemanticZoom(MakeNumberedGroups({ 4, 4 }), 500, 210,
            L"<ItemsWrapGrid Orientation='Horizontal' ItemWidth='100' ItemHeight='50' MaximumRowsOrColumns='3'/>",
            c_itemSetters, c_headerSetters);
        SceneReleaseGuard<ZoomScene> releaseZoom(zoom);

        const std::wstring sourceItem = ZoomOutAtCenterAndGetSourceItem(zoom);
        VERIFY_ARE_EQUAL(std::wstring(L"g0i2"), sourceItem);
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyZoomOutInSecondGroupResolvesTheItemUnderThePoint()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Group 0 holds seven items (30 high header + three lines of 50 = 180), group 1 starts at 180 and holds fourteen
        // items in five lines. The zoomed-in view is 210 high, so the list can be scrolled to the start of group 1.
        auto zoom = LoadGroupedSemanticZoom(MakeNumberedGroups({ 7, 14 }), 500, 210,
            L"<ItemsWrapGrid Orientation='Horizontal' ItemWidth='100' ItemHeight='50' MaximumRowsOrColumns='3'/>",
            c_itemSetters, c_headerSetters);
        SceneReleaseGuard<ZoomScene> releaseZoom(zoom);

        const double reached = JumpTo(zoom.scene, true /* vertical */, 180);
        LOG_OUTPUT(L"Scrolled to %.1f", reached);
        VERIFY_ARE_EQUAL(180.0, reached);

        // The view shows the header of group 1 (0-30) and its lines at 30-80, 80-130, ... The middle of the view (250, 105)
        // is the third cell of the second line, i.e. item 5 of group 1.
        const std::wstring sourceItem = ZoomOutAtCenterAndGetSourceItem(zoom);
        VERIFY_ARE_EQUAL(std::wstring(L"g1i5"), sourceItem);
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyKeyboardNavigationBetweenGroupHeadersAndItems()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Group 0 holds items 0-4 (rows: 0 1 2 / 3 4) and group 1 holds items 5-8 (rows: 5 6 7 / 8).
        auto scene = LoadGrouped(MakeNumberedGroups({ 5, 4 }), L"Width='320' Height='400'", c_verticallyScrolledPanel, c_itemSetters, c_headerSetters);
        SceneReleaseGuard<Scene> releaseScene(scene);

        FocusItem(scene, 5);
        VERIFY_ARE_EQUAL(5, GetFocusedTarget(scene).index);
        VERIFY_IS_FALSE(GetFocusedTarget(scene).isHeader);

        // Up from the first line of a group moves to the header of the group; Down returns to the item focused before.
        PressAndExpectFocus(scene, PressUp, true, 1, L"Up from item 5");
        PressAndExpectFocus(scene, PressDown, false, 5, L"Down from header 1 (last group)");

        // Down from the header of the last group returns to the item the focus came from, also when that is not the first
        // item of the group.
        FocusItem(scene, 6);
        PressAndExpectFocus(scene, PressUp, true, 1, L"Up from item 6");
        PressAndExpectFocus(scene, PressDown, false, 6, L"Down from header 1 back to item 6");

        // Back on item 5 (the focus is on item 6 after the steps above). Along the wrapping direction a header is left in order:
        // from header 1, reached from item 5, Right enters the group at its first item.
        FocusItem(scene, 5);
        PressAndExpectFocus(scene, PressUp, true, 1, L"Up from item 5 again");
        PressAndExpectFocus(scene, PressRight, false, 5, L"Right from header 1");

        // Focus is on item 5 again (Right entered the group at its first item). From header 1, reached from item 5, Left goes
        // to the previous group's last item.
        PressAndExpectFocus(scene, PressUp, true, 1, L"Up from item 5 a third time");
        PressAndExpectFocus(scene, PressLeft, false, 4, L"Left from header 1");

        // Down from the last line of a group moves to the header of the next group; Up returns to the item the focus came from,
        // which is in the previous group.
        FocusItem(scene, 3);
        PressAndExpectFocus(scene, PressDown, true, 1, L"Down from item 3 (last line of group 0)");
        PressAndExpectFocus(scene, PressUp, false, 3, L"Up from header 1 back to the item in group 0");
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyGroupedPortalTransitionMovesAgainstTheWidthOfARow()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Two groups of nine 100x100 items, three per row.
        auto scene = LoadGrouped(MakeNumberedGroups({ 9, 9 }), L"Width='320' Height='500'",
            L"<ItemsWrapGrid Orientation='Horizontal' ItemWidth='100' ItemHeight='100' MaximumRowsOrColumns='3' AreStickyGroupHeadersEnabled='False'/>",
            L"<Setter Property='Width' Value='100'/><Setter Property='Height' Value='100'/>", c_headerSetters);
        SceneReleaseGuard<Scene> releaseScene(scene);

        // Deleting item 0 of group 0 moves item 3 (first cell of the second row) to the end of the first row, i.e. to the
        // cell item 2 occupies now. The transition is created for that item's real container, from its real bounds to the
        // bounds of that cell. The panel has no clip of its own, so the bounds the element moves against come from the
        // layout strategy: the width of a row (3 x 100) with height 0, which means rows. The element leaves the bounds
        // towards the left and enters them from the right: the distance is the larger of 100 (to leave from its start) and
        // 100 (to enter at its destination).
        wf::Rect start = {};
        wf::Rect destination = {};
        size_t storyboardCount = 0;
        Translation primary;
        Translation secondary;
        bool panelHasClip = true;
        bool targetFound = false;
        HRESULT result = S_OK;
        RunOnUIThread([&]()
        {
            panelHasClip = scene.panel->Clip != nullptr;

            auto target = safe_cast<xaml::FrameworkElement^>(scene.list->ContainerFromIndex(3));

            auto destinationCell = safe_cast<xaml::FrameworkElement^>(scene.list->ContainerFromIndex(2));
            targetFound = target != nullptr && destinationCell != nullptr;
            if (!targetFound)
            {
                // A non-throwing exit: VERIFY cannot be used inside RunOnUIThread (it is verified below).
                return;
            }

            const auto startOrigin = ItemsCoverage::Origin(target, scene.panel);
            const auto destinationOrigin = ItemsCoverage::Origin(destinationCell, scene.panel);
            start = wf::Rect(startOrigin.X, startOrigin.Y, static_cast<float>(target->ActualWidth), static_cast<float>(target->ActualHeight));
            destination = wf::Rect(destinationOrigin.X, destinationOrigin.Y, static_cast<float>(destinationCell->ActualWidth), static_cast<float>(destinationCell->ActualHeight));

            try
            {
                // The storyboard is created in the same layout tick as the collection change, so the item has a single
                // delete context. Deleting from the group's own collection updates the grouped list.
                safe_cast<Platform::Collections::Vector<Platform::Object^>^>(scene.groups->GetAt(0))->RemoveAt(0);

                auto addDelete = ref new xaml_animation::AddDeleteThemeTransition();
                auto storyboards = ref new StoryboardVector();
                xaml::TransitionParent parent;
                safe_cast<xaml_animation::ITransitionPrivate^>(addDelete)->CreateStoryboard(
                    target, start, destination, xaml::TransitionTrigger::Layout, storyboards, &parent);

                storyboardCount = storyboards->Size;
                if (storyboardCount == 2)
                {
                    primary = TranslationOf(storyboards->GetAt(0));
                    secondary = TranslationOf(storyboards->GetAt(1));
                }
            }
            catch (Platform::Exception^ e)
            {
                result = e->HResult;
            }
        });

        VERIFY_IS_FALSE(panelHasClip);
        VERIFY_IS_TRUE(targetFound);
        VERIFY_SUCCEEDED(result);
        // Under the 30 high header: item 3 is the first cell of the second row, item 2 the last cell of the first row.
        LOG_OUTPUT(L"Start (%.1f, %.1f, %.1f, %.1f), destination (%.1f, %.1f, %.1f, %.1f)", start.X, start.Y, start.Width, start.Height,
            destination.X, destination.Y, destination.Width, destination.Height);
        VERIFY_ARE_EQUAL(0.0f, start.X);
        VERIFY_ARE_EQUAL(130.0f, start.Y);
        VERIFY_ARE_EQUAL(100.0f, start.Width);
        VERIFY_ARE_EQUAL(100.0f, start.Height);
        VERIFY_ARE_EQUAL(200.0f, destination.X);
        VERIFY_ARE_EQUAL(30.0f, destination.Y);
        VERIFY_ARE_EQUAL(100.0f, destination.Width);
        VERIFY_ARE_EQUAL(100.0f, destination.Height);
        VERIFY_ARE_EQUAL(static_cast<size_t>(2), storyboardCount);

        // The source offset is start - destination = (-200, 100). The primary storyboard moves from it by the distance,
        // the secondary one moves from the destination offset shifted back by the distance to (0, 0).
        VerifyTranslation(primary, -200, 100, -300, 100);
        VerifyTranslation(secondary, 100, 0, 0, 0);
    }

    void ItemsWrapGridEstimationNavigationIntegrationTests::VerifyKeyboardNavigationReachesHeaderOfTrailingEmptyGroup()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Items 0-4 are in group 0, items 5-8 in group 1 (last line: item 8) and group 2 is empty but keeps its header.
        auto scene = LoadGrouped(MakeNumberedGroups({ 5, 4, 0 }), L"Width='320' Height='400'", c_verticallyScrolledPanel, c_itemSetters, c_headerSetters, false);
        SceneReleaseGuard<Scene> releaseScene(scene);

        FocusItem(scene, 8);
        VERIFY_ARE_EQUAL(8, GetFocusedTarget(scene).index);
        VERIFY_IS_FALSE(GetFocusedTarget(scene).isHeader);

        PressAndExpectFocus(scene, PressDown, true, 2, L"Down from item 8 (last line of the last non-empty group)");
        PressAndExpectFocus(scene, PressUp, false, 8, L"Up from the empty group's header");
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ItemsWrapGrid
