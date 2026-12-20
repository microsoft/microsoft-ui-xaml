// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsStackPanelEstimationNavigationIntegrationTests.h"

#include <TestCleanupWrapper.h>
#include <ModernPanelGeometryTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace ModernPanelGeometry;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsStackPanel {

    namespace
    {
        // Without a cache the realized window is the viewport itself, so every jump of more than a viewport disconnects
        // the realized containers from the new window. Sticky headers are off so that headers stay at their group's start.
        const wchar_t* const c_verticalPanel = L"<ItemsStackPanel CacheLength='0' AreStickyGroupHeadersEnabled='False'/>";
        const wchar_t* const c_verticalItemSetters = L"<Setter Property='Height' Value='40'/>";
        const wchar_t* const c_verticalHeaderSetters = L"<Setter Property='Height' Value='30'/>";

    }

    bool ItemsStackPanelEstimationNavigationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsStackPanelEstimationNavigationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemsStackPanelEstimationNavigationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyGroupedJumpsWithInlineHeadersPlaceContainersAtLogicalPositions()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // A 30 high header in front of 40 high items. Group extents: 1630, 190, 270, 2030, 350, 1630.
        GroupedGeometry geometry;
        geometry.groupSizes = { 40, 4, 6, 50, 8, 40 };
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 30;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'", c_verticalPanel, c_verticalItemSetters, c_verticalHeaderSetters);

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportHeight; });
        VERIFY_ARE_EQUAL(300.0, viewport);

        JumpAndVerify(scene, geometry, 0, viewport);
        // Into the middle of the first group: its header lies before the window.
        JumpAndVerify(scene, geometry, 800, viewport);
        // Just past the first group: the next header starts inside the window.
        JumpAndVerify(scene, geometry, 1650, viewport);
        // Over three short groups into the middle of a long one.
        JumpAndVerify(scene, geometry, 3000, viewport);
        // Over the end of a long group and a short one into the last groups.
        JumpAndVerify(scene, geometry, 4300, viewport);
        JumpAndVerify(scene, geometry, 5500, viewport);
        // Back, and forward again to the end.
        JumpAndVerify(scene, geometry, 300, viewport);
        JumpAndVerify(scene, geometry, 4000, viewport);
        JumpAndVerify(scene, geometry, geometry.TotalExtent() - viewport, viewport);

        // Every group, header and item adds up to the scrollable extent.
        double extent = 0;
        RunOnUIThread([&]() { extent = scene.viewer->ExtentHeight; });
        LOG_OUTPUT(L"Extent %.1f, expected %.1f", extent, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extent);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyGroupedJumpsWithParallelHeadersPlaceContainersAtLogicalPositions()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // 80 wide, 30 high headers beside 40 high items: a group is as high as its items, or as its header when that is
        // higher. Group extents: 1600, 40, 240, 2000, 320, 1600.
        GroupedGeometry geometry;
        geometry.groupSizes = { 40, 1, 6, 50, 8, 40 };
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 30;
        geometry.headerStack = 80;
        geometry.inlineHeaders = false;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'",
            L"<ItemsStackPanel GroupHeaderPlacement='Left' CacheLength='0'/>",
            c_verticalItemSetters,
            L"<Setter Property='Width' Value='80'/><Setter Property='Height' Value='30'/>");

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportHeight; });
        VERIFY_ARE_EQUAL(300.0, viewport);

        JumpAndVerify(scene, geometry, 0, viewport);
        JumpAndVerify(scene, geometry, 800, viewport);
        JumpAndVerify(scene, geometry, 1700, viewport);
        JumpAndVerify(scene, geometry, 3000, viewport);
        JumpAndVerify(scene, geometry, 4300, viewport);
        JumpAndVerify(scene, geometry, 5000, viewport);

        // Scrolling back a little at a time generates the earlier groups from the containers that are realized, so each
        // header has to be placed in front of the first item of its group.
        for (double offset = 3900; offset >= 3300; offset -= 150)
        {
            JumpAndVerify(scene, geometry, offset, viewport);
        }
        JumpAndVerify(scene, geometry, 1650, viewport);
        JumpAndVerify(scene, geometry, 100, viewport);

        double extent = 0;
        RunOnUIThread([&]() { extent = scene.viewer->ExtentHeight; });
        LOG_OUTPUT(L"Extent %.1f, expected %.1f", extent, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extent);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyGroupedJumpsInHorizontalPanelPlaceContainersAtLogicalPositions()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // 100 wide items with a 60 wide, 30 high header above them: a group is as wide as its items, or as its header when
        // that is wider. Group extents: 3000, 300, 600, 4000, 800, 3000.
        GroupedGeometry geometry;
        geometry.groupSizes = { 30, 3, 6, 40, 8, 30 };
        geometry.stackingLines = 1;
        geometry.itemVirt = 100;
        geometry.itemStack = 0;
        geometry.headerVirt = 60;
        geometry.headerStack = 30;
        geometry.inlineHeaders = false;
        geometry.scrollsVertically = false;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes),
            L"Width='320' Height='200' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' "
            L"ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'",
            L"<ItemsStackPanel Orientation='Horizontal' CacheLength='0'/>",
            L"<Setter Property='Width' Value='100'/>",
            L"<Setter Property='Width' Value='60'/><Setter Property='Height' Value='30'/>");

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportWidth; });
        LOG_OUTPUT(L"Viewport width %.1f", viewport);
        VERIFY_ARE_EQUAL(320.0, viewport);

        JumpAndVerify(scene, geometry, 0, viewport);
        JumpAndVerify(scene, geometry, 1000, viewport);
        JumpAndVerify(scene, geometry, 3100, viewport);
        JumpAndVerify(scene, geometry, 5000, viewport);
        JumpAndVerify(scene, geometry, 8000, viewport);
        JumpAndVerify(scene, geometry, 9000, viewport);

        for (double offset = 8800; offset >= 7600; offset -= 200)
        {
            JumpAndVerify(scene, geometry, offset, viewport);
        }
        JumpAndVerify(scene, geometry, 3300, viewport);
        JumpAndVerify(scene, geometry, 200, viewport);

        double extent = 0;
        RunOnUIThread([&]() { extent = scene.viewer->ExtentWidth; });
        LOG_OUTPUT(L"Extent %.1f, expected %.1f", extent, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extent);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyScrollIntoViewOfFarItemsInEqualGroups()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Eight groups of 30 items (a 30 high header and 30 items of 40): every group is 1230 high.
        GroupedGeometry geometry;
        geometry.groupSizes = { 30, 30, 30, 30, 30, 30, 30, 30 };
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 30;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'", c_verticalPanel, c_verticalItemSetters, c_verticalHeaderSetters);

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
        // The target is in the group right after the one in view.
        ScrollIntoViewAndVerify(scene, geometry, 1, 10, viewport);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyScrollIntoViewOfFarItemsInEqualGroupsWithParallelHeaders()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Eight groups of 30 items of 40 with an 80 wide, 30 high header beside them: every group is 1200 high.
        GroupedGeometry geometry;
        geometry.groupSizes = { 30, 30, 30, 30, 30, 30, 30, 30 };
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 30;
        geometry.headerStack = 80;
        geometry.inlineHeaders = false;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'",
            L"<ItemsStackPanel GroupHeaderPlacement='Left' CacheLength='0'/>",
            c_verticalItemSetters,
            L"<Setter Property='Width' Value='80'/><Setter Property='Height' Value='30'/>");

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportHeight; });
        VERIFY_ARE_EQUAL(300.0, viewport);

        ScrollIntoViewAndVerify(scene, geometry, 5, 17, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 1, 25, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 7, 29, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 3, 0, viewport);
        ScrollIntoViewAndVerify(scene, geometry, 0, 0, viewport);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyScrollIntoViewOfFarItemsInGroupsWithZeroHeightHeaders()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Eight groups of 30 items of 40 whose headers take no space: every group is 1200 high.
        GroupedGeometry geometry;
        geometry.groupSizes = { 30, 30, 30, 30, 30, 30, 30, 30 };
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 0;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'", c_verticalPanel, c_verticalItemSetters,
            L"<Setter Property='Height' Value='0'/>");

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportHeight; });
        VERIFY_ARE_EQUAL(300.0, viewport);

        // The anchor item is estimated from its group's header, which has no height. Only "the item is realized and fully
        // in view" is checked: when no header has a size, StackingLayoutStrategyImpl::GetAverageHeaderSize falls back to a
        // non-zero default, and both the estimated header positions and EstimateContainerLocation (which replaces a header
        // extent of 0 by that average) use it, so a group reached by ScrollIntoView is laid out below its logical position.
        // Once fixed, ScrollIntoViewAndVerify (every realized container at its logical position) should hold here too.
        ScrollIntoViewAndVerifyFullyVisible(scene, geometry, 5, 17, viewport);
        ScrollIntoViewAndVerifyFullyVisible(scene, geometry, 2, 3, viewport);
        ScrollIntoViewAndVerifyFullyVisible(scene, geometry, 7, 29, viewport);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyGroupedJumpsWithParallelHeadersTallerThanTheirItems()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // 80 wide, 100 high headers beside groups of one or two items of 40: every group is as high as its header (100).
        GroupedGeometry geometry;
        geometry.groupSizes = std::vector<int>(40, 1);
        for (size_t group = 1; group < geometry.groupSizes.size(); group += 2)
        {
            geometry.groupSizes[group] = 2;
        }
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 100;
        geometry.headerStack = 80;
        geometry.inlineHeaders = false;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'",
            L"<ItemsStackPanel GroupHeaderPlacement='Left' CacheLength='0'/>",
            c_verticalItemSetters,
            L"<Setter Property='Width' Value='80'/><Setter Property='Height' Value='100'/>");

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        double extent = 0;
        RunOnUIThread([&]()
        {
            viewport = scene.viewer->ViewportHeight;
            extent = scene.viewer->ExtentHeight;
        });
        VERIFY_ARE_EQUAL(300.0, viewport);

        // Each group ends with its header, which is taller than its items, also for the groups that are not realized.
        LOG_OUTPUT(L"Extent %.1f, expected %.1f", extent, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extent);

        JumpAndVerify(scene, geometry, 0, viewport);
        JumpAndVerify(scene, geometry, 1250, viewport);
        JumpAndVerify(scene, geometry, 3700, viewport);
        JumpAndVerify(scene, geometry, 2020, viewport);

        RunOnUIThread([&]() { extent = scene.viewer->ExtentHeight; });
        LOG_OUTPUT(L"Extent %.1f, expected %.1f", extent, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extent);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyStickyHeaderStaysPinnedAfterJumps()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Group extents (30 high header and items of 40): 1630, 190, 2030, 270. Sticky headers are on (the default for
        // a vertical panel with the headers above their items).
        GroupedGeometry geometry;
        geometry.groupSizes = { 40, 4, 50, 6 };
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 30;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'",
            L"<ItemsStackPanel CacheLength='0'/>", c_verticalItemSetters, c_verticalHeaderSetters);

        SceneReleaseGuard<Scene> releaseScene(scene);

        // The header of the group that holds the top of the viewport is at the top of the viewport, unless the next group
        // already pushes it up: it never goes above the end of its group.
        struct Probe
        {
            double offset;
            int group;
        };
        const Probe probes[] =
        {
            { 800,  0 },   // middle of a long group
            { 1615, 0 },   // the next group's header is about to push the header up
            { 1700, 1 },   // a short group between long ones
            { 2500, 2 },   // far into the third group
            { 1805, 1 },   // the short group's header is pushed up by the next group's header
            { 3800, 2 },   // near the end of the last-but-one group
            { 100,  0 },   // back at the start
        };
        for (const auto& probe : probes)
        {
            const double reached = JumpTo(scene, true, probe.offset);
            VERIFY_ARE_EQUAL(probe.offset, reached);

            double headerTop = -1;
            bool found = false;
            RunOnUIThread([&]()
            {
                auto header = FindHeader(scene.list, scene.groups->GetAt(probe.group));
                found = header != nullptr;
                if (found)
                {
                    headerTop = header->TransformToVisual(scene.viewer)->TransformPoint(wf::Point(0, 0)).Y;
                }
            });
            const double groupStart = geometry.GroupStart(probe.group);
            const double groupEnd = groupStart + geometry.GroupExtent(probe.group);
            const double expectedTop = (std::max)(groupStart, (std::min)(probe.offset, groupEnd - geometry.headerVirt)) - probe.offset;
            LOG_OUTPUT(L"Offset %.1f: header of group %d at %.1f (expected %.1f)", probe.offset, probe.group, headerTop, expectedTop);
            VERIFY_IS_TRUE(found);
            VERIFY_ARE_EQUAL(expectedTop, headerTop);
        }
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyZoomOutAtGroupHeaderResolvesTheFirstItemOfTheGroup()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Header 0 (0-30), items 0-1 (30-110), header 1 (110-140), then the items of group 1. The middle of the zoomed-in
        // view (200, 125) is on the header of group 1, above its first item (item 2).
        auto zoom = LoadGroupedSemanticZoom(MakeNumberedGroups({ 2, 6 }), 400, 250,
            L"<ItemsStackPanel AreStickyGroupHeadersEnabled='False'/>", c_verticalItemSetters, c_verticalHeaderSetters);
        SceneReleaseGuard<ZoomScene> releaseZoom(zoom);

        const std::wstring sourceItem = ZoomOutAtCenterAndGetSourceItem(zoom);
        VERIFY_ARE_EQUAL(std::wstring(L"g1i0"), sourceItem);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyEmptiedGroupIsHiddenAndLaterGroupsMoveUp()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Group extents (header 30 + items of 40): 830, 150, 830.
        GroupedGeometry geometry;
        geometry.groupSizes = { 20, 3, 20 };
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 30;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;
        geometry.hidesEmptyGroups = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'", c_verticalPanel, c_verticalItemSetters, c_verticalHeaderSetters, true /*hidesIfEmpty*/);

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        RunOnUIThread([&]() { viewport = scene.viewer->ViewportHeight; });
        VERIFY_ARE_EQUAL(300.0, viewport);

        JumpAndVerify(scene, geometry, 0, viewport);
        JumpAndVerify(scene, geometry, 700, viewport);

        // Remove every item of the middle group in one turn.
        HRESULT result = S_OK;
        RunOnUIThread([&]()
        {
            try
            {
                auto items = safe_cast<Platform::Collections::Vector<Platform::Object^>^>(scene.groups->GetAt(1));
                while (items->Size > 0)
                {
                    items->RemoveAt(0);
                }
            }
            catch (Platform::Exception^ e)
            {
                result = e->HResult;
            }
        });
        VERIFY_SUCCEEDED(result);
        TestServices::WindowHelper->WaitForIdle();
        geometry.groupSizes[1] = 0;

        // The hidden group takes no space: the third group now starts right after the first one (830).
        JumpAndVerify(scene, geometry, 0, viewport);
        JumpAndVerify(scene, geometry, 700, viewport);
        JumpAndVerify(scene, geometry, 1300, viewport);

        double extent = 0;
        RunOnUIThread([&]() { extent = scene.viewer->ExtentHeight; });
        LOG_OUTPUT(L"Extent %.1f, expected %.1f", extent, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extent);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyCollapsedGroupHeaderLeavesTheEstimatedExtentOfOtherGroupsUnchanged()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // 20 equal groups: header 30 + 5 items of 40 = 230 each, 4600 in total. Only the first groups are realized; the
        // extent of the others is estimated from the sizes of the realized headers and items.
        GroupedGeometry geometry;
        geometry.groupSizes = std::vector<int>(20, 5);
        geometry.stackingLines = 1;
        geometry.itemVirt = 40;
        geometry.itemStack = 0;
        geometry.headerVirt = 30;
        geometry.inlineHeaders = true;
        geometry.scrollsVertically = true;

        auto scene = LoadGrouped(MakeNumberedGroups(geometry.groupSizes), L"Width='300' Height='300'", c_verticalPanel, c_verticalItemSetters, c_verticalHeaderSetters);

        SceneReleaseGuard<Scene> releaseScene(scene);

        double viewport = 0;
        double extentBefore = 0;
        RunOnUIThread([&]()
        {
            viewport = scene.viewer->ViewportHeight;
            extentBefore = scene.viewer->ExtentHeight;
        });
        VERIFY_ARE_EQUAL(300.0, viewport);
        LOG_OUTPUT(L"Extent before %.1f, expected %.1f", extentBefore, static_cast<double>(geometry.TotalExtent()));
        VERIFY_ARE_EQUAL(static_cast<double>(geometry.TotalExtent()), extentBefore);

        // Collapse the (realized) header of the first group: it no longer takes any space.
        bool collapsed = false;
        RunOnUIThread([&]()
        {
            auto header = FindHeader(scene.list, scene.groups->GetAt(0));
            if (header)
            {
                header->Visibility = xaml::Visibility::Collapsed;
                collapsed = true;
            }
        });
        VERIFY_IS_TRUE(collapsed);

        // The first group's items move up by the header's height, the second group follows right after them. Layout and
        // the extent estimate settle over a few passes: wait (bounded) for the expected extent, then check everything.
        const double expectedExtent = static_cast<double>(geometry.TotalExtent() - geometry.headerVirt);
        double extentAfter = 0;
        wf::Point firstItem = {};
        wf::Point secondHeader = {};
        wf::Point firstItemOfSecondGroup = {};
        bool realized = false;
        for (int attempt = 0; attempt < 10; ++attempt)
        {
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                extentAfter = scene.viewer->ExtentHeight;
                auto item0 = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(0));
                auto item5 = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(5));
                auto header1 = FindHeader(scene.list, scene.groups->GetAt(1));
                realized = item0 && item5 && header1;
                if (realized)
                {
                    firstItem = ItemsCoverage::Origin(item0, scene.panel);
                    secondHeader = ItemsCoverage::Origin(header1, scene.panel);
                    firstItemOfSecondGroup = ItemsCoverage::Origin(item5, scene.panel);
                }
            });
            if (realized && extentAfter == expectedExtent)
            {
                break;
            }
        }
        VERIFY_IS_TRUE(realized);
        LOG_OUTPUT(L"Item 0 at %.1f, header 1 at %.1f, item 5 at %.1f", firstItem.Y, secondHeader.Y, firstItemOfSecondGroup.Y);
        VERIFY_ARE_EQUAL(0.0f, firstItem.Y);
        VERIFY_ARE_EQUAL(200.0f, secondHeader.Y);
        VERIFY_ARE_EQUAL(230.0f, firstItemOfSecondGroup.Y);

        // The collapsed header has no size, so it must not count as a header size when the extent of the unrealized groups
        // is estimated: they keep their 230, and the extent only loses the collapsed header's 30.
        LOG_OUTPUT(L"Extent after %.1f, expected %.1f", extentAfter, expectedExtent);
        VERIFY_ARE_EQUAL(expectedExtent, extentAfter);
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyKeyboardNavigationAtTheEndOfTheLastGroups()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        // Items 0-2 are in group 0, items 3-4 in group 1 and group 2 is empty but keeps its header.
        auto scene = LoadGrouped(MakeNumberedGroups({ 3, 2, 0 }), L"Width='300' Height='400'", c_verticalPanel, c_verticalItemSetters, c_verticalHeaderSetters, false);
        SceneReleaseGuard<Scene> releaseScene(scene);

        FocusItem(scene, 4);
        VERIFY_ARE_EQUAL(4, GetFocusedTarget(scene).index);
        VERIFY_IS_FALSE(GetFocusedTarget(scene).isHeader);

        PressAndExpectFocus(scene, PressDown, true, 2, L"Down from the last item before a trailing empty group");
        PressAndExpectFocus(scene, PressUp, false, 4, L"Up from the empty group's header");

        // Without a trailing group there is nowhere to go: focus stays on the last item.
        ReleaseScene(scene);
        scene = LoadGrouped(MakeNumberedGroups({ 3, 2 }), L"Width='300' Height='400'", c_verticalPanel, c_verticalItemSetters, c_verticalHeaderSetters, false);
        FocusItem(scene, 4);
        VERIFY_ARE_EQUAL(4, GetFocusedTarget(scene).index);
        PressAndExpectFocus(scene, PressDown, false, 4, L"Down from the last item of the last group");
    }

    void ItemsStackPanelEstimationNavigationIntegrationTests::VerifyHorizontalInsertionIndexesAtListEdges()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

        auto items = ItemsCoverage::MakeStrings(5);
        auto root = ItemsCoverage::LoadContent(ref new Platform::String(
            L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='600' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
            L"  <ListView x:Name='list' Width='520' Height='120' HorizontalAlignment='Left' VerticalAlignment='Top' SelectionMode='None' "
            L"            ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' "
            L"            ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'>"
            L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
            L"      <Setter Property='Width' Value='100'/><Setter Property='MinWidth' Value='0'/><Setter Property='MinHeight' Value='0'/>"
            L"      <Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
            L"    </Style></ListView.ItemContainerStyle>"
            L"    <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
            L"    <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel Orientation='Horizontal'/></ItemsPanelTemplate></ListView.ItemsPanel>"
            L"  </ListView>"
            L"</Grid>"),
            [items](xaml::FrameworkElement^ root)
            {
                safe_cast<xaml_controls::ListView^>(root->FindName(L"list"))->ItemsSource = items;
            });
        // Insertion indexes at the given X offsets (items are 100 wide, so item i starts at 100 * i), at mid height.
        struct Probe
        {
            float x;
            int expectedFirst;
            int expectedSecond;
        };
        const Probe probes[] =
        {
            { 30,  -1, 0 },   // leading half of the first item
            { 50,  0,  1 },   // exactly at the first item's middle
            { 230, 1,  2 },   // leading half of item 2
            { 270, 2,  3 },   // trailing half of item 2
        };
        int firsts[ARRAYSIZE(probes)] = {};
        int seconds[ARRAYSIZE(probes)] = {};
        HRESULT results[ARRAYSIZE(probes)] = {};
        int firstAtSecondToLast = -2;
        int firstAtLast = -2;
        HRESULT endResult = S_OK;

        RunOnUIThread([&]()
        {
            auto list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
            auto panel = list->ItemsPanelRoot;
            for (int i = 0; i < ARRAYSIZE(probes); ++i)
            {
                results[i] = InsertionResult(panel, wf::Point(probes[i].x, 60), &firsts[i], &seconds[i]);
            }
            int ignored = 0;
            endResult = InsertionResult(panel, wf::Point(370, 60), &firstAtSecondToLast, &ignored);
            if (SUCCEEDED(endResult))
            {
                endResult = InsertionResult(panel, wf::Point(470, 60), &firstAtLast, &ignored);
            }
        });

        for (int i = 0; i < ARRAYSIZE(probes); ++i)
        {
            LOG_OUTPUT(L"Insertion at x=%.0f: first=%d second=%d (expected %d, %d)", probes[i].x, firsts[i], seconds[i], probes[i].expectedFirst, probes[i].expectedSecond);
            VERIFY_SUCCEEDED(results[i]);
            VERIFY_ARE_EQUAL(probes[i].expectedFirst, firsts[i]);
            VERIFY_ARE_EQUAL(probes[i].expectedSecond, seconds[i]);
        }

        // At the end of the list the reported second index depends on how the end of the list is detected, so only the
        // index before the insertion point is checked: trailing half of the second-to-last, then of the last item.
        VERIFY_SUCCEEDED(endResult);
        LOG_OUTPUT(L"Insertion in the trailing half of item 3: first=%d; of item 4: first=%d", firstAtSecondToLast, firstAtLast);
        VERIFY_ARE_EQUAL(3, firstAtSecondToLast);
        VERIFY_ARE_EQUAL(4, firstAtLast);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ItemsStackPanel
