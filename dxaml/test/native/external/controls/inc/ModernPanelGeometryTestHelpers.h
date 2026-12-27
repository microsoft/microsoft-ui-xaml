// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Helpers shared by the ItemsWrapGrid / ItemsStackPanel estimation and navigation coverage tests: a grouped ListView
// scene, the logical geometry of uniform groups, and viewport checks derived from that geometry.
// Include after pch.h.

#include <ControlHelper.h>
#include <ItemsCoverageTestHelpers.h>
#include <TreeHelper.h>
#include <FocusTestHelper.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace ModernPanelGeometry
{
    using namespace Microsoft::UI::Xaml::Tests::Common;

    struct Scene
    {
        xaml::FrameworkElement^ root = nullptr;
        xaml_controls::ListView^ list = nullptr;
        xaml_controls::Panel^ panel = nullptr;
        xaml_controls::ScrollViewer^ viewer = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ groups = nullptr;
    };

    // Groups of numbered string items ("g<group>i<item>") for a CollectionViewSource with IsSourceGrouped=True.
    inline Platform::Collections::Vector<Platform::Object^>^ MakeNumberedGroups(const std::vector<int>& sizes)
    {
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        for (size_t group = 0; group < sizes.size(); ++group)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int item = 0; item < sizes[group]; ++item)
            {
                items->Append(ref new Platform::String((L"g" + std::to_wstring(group) + L"i" + std::to_wstring(item)).c_str()));
            }
            groups->Append(items);
        }
        return groups;
    }

    // Finds the list, its panel and its scroll viewer in loaded content whose ListView is named 'list'. A missing part fails the
    // test (VERIFY throws), so the returned scene is always complete.
    inline Scene FinishScene(xaml::FrameworkElement^ root, Platform::Collections::Vector<Platform::Object^>^ groups = nullptr)
    {
        Scene scene;
        scene.root = root;
        scene.groups = groups;
        RunOnUIThread([&]()
        {
            scene.list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
            scene.panel = scene.list->ItemsPanelRoot;
            scene.viewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.list);
        });
        VERIFY_IS_NOT_NULL(scene.panel);
        VERIFY_IS_NOT_NULL(scene.viewer);
        return scene;
    }

    // Must run on the test thread. Releases the scene's XAML objects on the UI thread.
    inline void ReleaseScene(Scene& scene)
    {
        RunOnUIThread([&]() { scene = Scene(); });
    }

    // Releases a scene's XAML objects on the UI thread when the test leaves the scope, also when it fails.
    template <typename TScene>
    class SceneReleaseGuard
    {
    public:
        explicit SceneReleaseGuard(TScene& scene) : m_scene(scene) {}
        ~SceneReleaseGuard()
        {
            try
            {
                ReleaseScene(m_scene);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the scene on the UI thread failed.");
            }
        }

        SceneReleaseGuard(const SceneReleaseGuard&) = delete;
        SceneReleaseGuard& operator=(const SceneReleaseGuard&) = delete;

    private:
        TScene& m_scene;
    };

    // A grouped ListView over a CollectionViewSource (set before the list enters the tree) with fixed-size headers
    // and item containers.
    inline Scene LoadGrouped(
        Platform::Collections::Vector<Platform::Object^>^ groups,
        const std::wstring& listAttributes,
        const std::wstring& panelMarkup,
        const std::wstring& itemSetters,
        const std::wstring& headerSetters,
        bool hidesIfEmpty = false)
    {
        auto root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
            L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='600' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
            L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
            L"  <ListView x:Name='list' HorizontalAlignment='Left' VerticalAlignment='Top' SelectionMode='None' ItemsSource='{Binding Source={StaticResource cvs}}' ") + listAttributes + L">"
            L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>" + itemSetters +
            L"      <Setter Property='MinHeight' Value='0'/><Setter Property='MinWidth' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
            L"    </Style></ListView.ItemContainerStyle>"
            L"    <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
            L"    <ListView.GroupStyle><GroupStyle HidesIfEmpty='" + (hidesIfEmpty ? L"True" : L"False") + L"'>"
            L"      <GroupStyle.HeaderContainerStyle><Style TargetType='ListViewHeaderItem'>" + headerSetters +
            L"        <Setter Property='MinHeight' Value='0'/><Setter Property='MinWidth' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
            L"      </Style></GroupStyle.HeaderContainerStyle>"
            L"      <GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='hdr'/></DataTemplate></GroupStyle.HeaderTemplate>"
            L"    </GroupStyle></ListView.GroupStyle>"
            L"    <ListView.ItemsPanel><ItemsPanelTemplate>" + panelMarkup + L"</ItemsPanelTemplate></ListView.ItemsPanel>"
            L"  </ListView>"
            L"</Grid>").c_str()),
            [groups](xaml::FrameworkElement^ root)
            {
                safe_cast<xaml_data::CollectionViewSource^>(root->FindName(L"cvs"))->Source = groups;
            });

        return FinishScene(root, groups);
    }

    // Must run on the UI thread. The header container showing the given source group, or null.
    inline xaml_controls::ListViewHeaderItem^ FindHeader(xaml_controls::ListView^ list, Platform::Object^ sourceGroup)
    {
        auto candidates = ref new Platform::Collections::Vector<xaml::FrameworkElement^>();
        TreeHelper::GetVisualChildrenByType<xaml::FrameworkElement>(list, candidates);
        for (xaml::FrameworkElement^ element : candidates)
        {
            auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(element);
            if (header && (ControlHelper::AreSameObject(header->Content, sourceGroup) || ItemsCoverage::IsGroupOf(header->Content, sourceGroup) ||
                ItemsCoverage::IsGroupOf(header->DataContext, sourceGroup) || ControlHelper::AreSameObject(header->DataContext, sourceGroup)))
            {
                return header;
            }
        }
        return nullptr;
    }

    // Must run on the UI thread. Insertion indexes at the point, or the failure HRESULT (the indexes are -2 then).
    inline HRESULT InsertionResult(xaml_controls::Panel^ panel, wf::Point point, int* first, int* second)
    {
        *first = -2;
        *second = -2;
        try
        {
            safe_cast<xaml_controls::IInsertionPanel^>(panel)->GetInsertionIndexes(point, first, second);
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
        return S_OK;
    }

    // The logical layout of uniform groups, derived from the documented layout rules of ItemsStackPanel and ItemsWrapGrid
    // (not from what the panel estimates). Coordinates are along the virtualizing direction ("virt": the scrolled axis)
    // and the stacking direction ("stack").
    //   Inline headers:   a header takes headerVirt in front of its items; the group's extent is that plus its item lines.
    //   Parallel headers: a header takes headerStack at the start of the stacking direction next to the first lines of
    //                     items; the group's extent is the larger of its item lines and the header.
    struct GroupedGeometry
    {
        std::vector<int> groupSizes;
        int stackingLines = 1;      // items per virtualizing line (1 for ItemsStackPanel).
        float itemVirt = 0;         // extent of an item cell in the virtualizing direction.
        float itemStack = 0;        // extent of an item cell in the stacking direction.
        float headerVirt = 0;
        float headerStack = 0;
        bool inlineHeaders = true;
        bool scrollsVertically = true;
        bool hidesEmptyGroups = false; // an empty group (header included) takes no space.

        int Lines(int group) const { return (groupSizes[group] + stackingLines - 1) / stackingLines; }

        float GroupExtent(int group) const
        {
            if (hidesEmptyGroups && groupSizes[group] == 0)
            {
                return 0;
            }
            const float items = Lines(group) * itemVirt;
            return inlineHeaders ? headerVirt + items : (std::max)(headerVirt, items);
        }

        float GroupStart(int group) const
        {
            float start = 0;
            for (int previous = 0; previous < group; ++previous)
            {
                start += GroupExtent(previous);
            }
            return start;
        }

        float TotalExtent() const { return GroupStart(static_cast<int>(groupSizes.size())); }

        int FirstItemIndex(int group) const
        {
            int index = 0;
            for (int previous = 0; previous < group; ++previous)
            {
                index += groupSizes[previous];
            }
            return index;
        }

        float ItemVirtStart(int group, int indexInGroup) const
        {
            return GroupStart(group) + (inlineHeaders ? headerVirt : 0.0f) + (indexInGroup / stackingLines) * itemVirt;
        }

        float ItemStackStart(int indexInGroup) const
        {
            return (inlineHeaders ? 0.0f : headerStack) + (indexInGroup % stackingLines) * itemStack;
        }

        wf::Point ToPoint(float virt, float stack) const
        {
            return scrollsVertically ? wf::Point(stack, virt) : wf::Point(virt, stack);
        }

        wf::Point ItemOrigin(int group, int indexInGroup) const
        {
            return ToPoint(ItemVirtStart(group, indexInGroup), ItemStackStart(indexInGroup));
        }

        wf::Point HeaderOrigin(int group) const
        {
            return ToPoint(GroupStart(group), 0.0f);
        }
    };

    // Must run on the UI thread.
    inline double Offset(xaml_controls::ScrollViewer^ viewer, bool vertical)
    {
        return vertical ? viewer->VerticalOffset : viewer->HorizontalOffset;
    }

    // Scrolls to the offset along the scrolled axis without animation and waits (bounded) until the viewer reports it.
    // Returns the offset that was reached.
    inline double JumpTo(const Scene& scene, bool vertical, double offset)
    {
        double reached = -1;
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            RunOnUIThread([&]()
            {
                scene.viewer->ChangeView(
                    vertical ? scene.viewer->HorizontalOffset : offset,
                    vertical ? offset : scene.viewer->VerticalOffset,
                    nullptr,
                    true /*disableAnimation*/);
            });
            test_infra::TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { reached = Offset(scene.viewer, vertical); });
            if (reached == offset)
            {
                break;
            }
        }
        return reached;
    }

    // Checks, for the current viewport, that every item and header whose cell intersects it is realized and sits at
    // its logical position in the panel. Collects the failures so the caller can VERIFY on the test thread.
    struct ViewportCheck
    {
        int itemsChecked = 0;
        int headersChecked = 0;
        std::vector<std::wstring> failures;
    };

    // Must run on the UI thread.
    inline ViewportCheck CheckViewport(const Scene& scene, const GroupedGeometry& geometry, double viewportStart, double viewportExtent)
    {
        ViewportCheck check;
        const double viewportEnd = viewportStart + viewportExtent;
        const double tolerance = 0.5;

        for (int group = 0; group < static_cast<int>(geometry.groupSizes.size()); ++group)
        {
            const double groupStart = geometry.GroupStart(group);
            const double groupEnd = groupStart + geometry.GroupExtent(group);
            if (groupEnd <= viewportStart || groupStart >= viewportEnd || (geometry.hidesEmptyGroups && geometry.groupSizes[group] == 0))
            {
                continue;
            }

            const double headerEnd = groupStart + geometry.headerVirt;
            if (headerEnd > viewportStart)
            {
                auto header = FindHeader(scene.list, scene.groups->GetAt(group));
                ++check.headersChecked;
                if (!header)
                {
                    check.failures.push_back(L"header of group " + std::to_wstring(group) + L" is not realized");
                }
                else
                {
                    const auto origin = ItemsCoverage::Origin(header, scene.panel);
                    const auto expected = geometry.HeaderOrigin(group);
                    if (std::abs(origin.X - expected.X) > tolerance || std::abs(origin.Y - expected.Y) > tolerance)
                    {
                        check.failures.push_back(L"header of group " + std::to_wstring(group) + L" is at (" + std::to_wstring(origin.X) + L", " + std::to_wstring(origin.Y) +
                            L") instead of (" + std::to_wstring(expected.X) + L", " + std::to_wstring(expected.Y) + L")");
                    }
                }
            }

            for (int item = 0; item < geometry.groupSizes[group]; ++item)
            {
                const double itemStart = geometry.ItemVirtStart(group, item);
                if (itemStart + geometry.itemVirt <= viewportStart || itemStart >= viewportEnd)
                {
                    continue;
                }

                const int globalIndex = geometry.FirstItemIndex(group) + item;
                auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(globalIndex));
                ++check.itemsChecked;
                if (!container)
                {
                    check.failures.push_back(L"item " + std::to_wstring(globalIndex) + L" (group " + std::to_wstring(group) + L", index " + std::to_wstring(item) + L") is not realized");
                    continue;
                }
                const auto origin = ItemsCoverage::Origin(container, scene.panel);
                const auto expected = geometry.ItemOrigin(group, item);
                if (std::abs(origin.X - expected.X) > tolerance || std::abs(origin.Y - expected.Y) > tolerance)
                {
                    check.failures.push_back(L"item " + std::to_wstring(globalIndex) + L" is at (" + std::to_wstring(origin.X) + L", " + std::to_wstring(origin.Y) +
                        L") instead of (" + std::to_wstring(expected.X) + L", " + std::to_wstring(expected.Y) + L")");
                }
            }
        }
        return check;
    }

    // Jumps to the offset and verifies the viewport on the test thread.
    inline void JumpAndVerify(const Scene& scene, const GroupedGeometry& geometry, double offset, double viewportExtent)
    {
        const bool vertical = geometry.scrollsVertically;
        const double reached = JumpTo(scene, vertical, offset);
        LOG_OUTPUT(L"Jumped to %.1f, viewer reports %.1f", offset, reached);
        VERIFY_ARE_EQUAL(offset, reached);

        ViewportCheck check;
        RunOnUIThread([&]() { check = CheckViewport(scene, geometry, offset, viewportExtent); });
        LOG_OUTPUT(L"Offset %.1f: %d items and %d headers checked, %d failures", offset, check.itemsChecked, check.headersChecked, static_cast<int>(check.failures.size()));
        for (const auto& failure : check.failures)
        {
            LOG_OUTPUT(L"  %s", failure.c_str());
        }
        VERIFY_IS_GREATER_THAN(check.itemsChecked, 0);
        VERIFY_ARE_EQUAL(0, static_cast<int>(check.failures.size()));
    }

    // Brings the item into view with ScrollIntoView and waits (bounded) for the scroll viewer to report a final view.
    inline void ScrollIntoViewAndWait(const Scene& scene, int globalIndex)
    {
        // ScrollIntoView animates: wait (bounded) for the scroll viewer to report a final view.
        auto settled = std::make_shared<Event>();
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        RunOnUIThread([&]()
        {
            viewChangedRegistration.Attach(scene.viewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [settled](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                {
                    if (!args->IsIntermediate)
                    {
                        settled->Set();
                    }
                }));
            scene.list->ScrollIntoView(scene.list->Items->GetAt(globalIndex));
        });
        const bool completed = settled->WaitForNoThrow(std::chrono::milliseconds(10000));
        LOG_OUTPUT(L"ScrollIntoView reported a final view: %s", completed ? L"yes" : L"no");
    }

    // Brings the item into view with ScrollIntoView and verifies that it is fully visible and, like everything else in the
    // viewport, at its logical position.
    inline void ScrollIntoViewAndVerify(const Scene& scene, const GroupedGeometry& geometry, int group, int indexInGroup, double viewportExtent)
    {
        const int globalIndex = geometry.FirstItemIndex(group) + indexInGroup;
        ScrollIntoViewAndWait(scene, globalIndex);

        // Realization may adjust the view a few more times: wait (bounded) until the item is fully inside the viewport.
        const double itemStart = geometry.ItemVirtStart(group, indexInGroup);
        double offset = 0;
        for (int attempt = 0; attempt < 20; ++attempt)
        {
            test_infra::TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { offset = Offset(scene.viewer, geometry.scrollsVertically); });
            if (itemStart >= offset - 0.5 && itemStart + geometry.itemVirt <= offset + viewportExtent + 0.5)
            {
                break;
            }
        }

        ViewportCheck check;
        RunOnUIThread([&]()
        {
            offset = Offset(scene.viewer, geometry.scrollsVertically);
            check = CheckViewport(scene, geometry, offset, viewportExtent);
        });
        LOG_OUTPUT(L"ScrollIntoView(item %d): offset %.1f, item spans %.1f - %.1f, viewport %.1f", globalIndex, offset, itemStart, itemStart + geometry.itemVirt, viewportExtent);
        for (const auto& failure : check.failures)
        {
            LOG_OUTPUT(L"  %s", failure.c_str());
        }
        VERIFY_IS_GREATER_THAN_OR_EQUAL(itemStart, offset - 0.5);
        VERIFY_IS_LESS_THAN_OR_EQUAL(itemStart + geometry.itemVirt, offset + viewportExtent + 0.5);
        VERIFY_IS_GREATER_THAN(check.itemsChecked, 0);
        VERIFY_ARE_EQUAL(0, static_cast<int>(check.failures.size()));
    }

    // Brings the item into view with ScrollIntoView and verifies that its container is realized and fully inside the
    // viewport (where the container actually is, not where the logical geometry puts it).
    inline void ScrollIntoViewAndVerifyFullyVisible(const Scene& scene, const GroupedGeometry& geometry, int group, int indexInGroup, double viewportExtent)
    {
        const int globalIndex = geometry.FirstItemIndex(group) + indexInGroup;
        const bool vertical = geometry.scrollsVertically;
        const double itemExtent = geometry.itemVirt;
        ScrollIntoViewAndWait(scene, globalIndex);

        bool realized = false;
        double offset = 0;
        double itemStart = 0;
        for (int attempt = 0; attempt < 20; ++attempt)
        {
            test_infra::TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                offset = Offset(scene.viewer, vertical);
                auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(globalIndex));
                realized = container != nullptr;
                if (realized)
                {
                    const auto origin = ItemsCoverage::Origin(container, scene.panel);
                    itemStart = vertical ? origin.Y : origin.X;
                }
            });
            if (realized && itemStart >= offset - 0.5 && itemStart + itemExtent <= offset + viewportExtent + 0.5)
            {
                break;
            }
        }
        LOG_OUTPUT(L"ScrollIntoView(item %d): realized %d, offset %.1f, container spans %.1f - %.1f, viewport %.1f", globalIndex, realized, offset, itemStart, itemStart + itemExtent, viewportExtent);
        VERIFY_IS_TRUE(realized);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(itemStart, offset - 0.5);
        VERIFY_IS_LESS_THAN_OR_EQUAL(itemStart + itemExtent, offset + viewportExtent + 0.5);
    }

    struct ZoomScene
    {
        Scene scene;                              // the zoomed-in view
        xaml_controls::SemanticZoom^ sezo = nullptr;
    };

    // A SemanticZoom whose zoomed-in view is a grouped ListView (as LoadGrouped) and whose zoomed-out view lists the groups.
    // The SemanticZoom is width x height and the list fills it. Mouse-wheel zooming is enabled on its scroll viewer.
    inline ZoomScene LoadGroupedSemanticZoom(
        Platform::Collections::Vector<Platform::Object^>^ groups,
        int width,
        int height,
        const std::wstring& panelMarkup,
        const std::wstring& itemSetters,
        const std::wstring& headerSetters)
    {
        const std::wstring size = L"Width='" + std::to_wstring(width) + L"' Height='" + std::to_wstring(height) + L"'";
        auto root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
            L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='600' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
            L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
            L"  <SemanticZoom x:Name='sezo' HorizontalAlignment='Left' VerticalAlignment='Top' ") + size + L">"
            L"    <SemanticZoom.ZoomedInView>"
            L"      <ListView x:Name='list' SelectionMode='None' ItemsSource='{Binding Source={StaticResource cvs}}' " + size + L">"
            L"        <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>" + itemSetters +
            L"          <Setter Property='MinHeight' Value='0'/><Setter Property='MinWidth' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
            L"        </Style></ListView.ItemContainerStyle>"
            L"        <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
            L"        <ListView.GroupStyle><GroupStyle HidesIfEmpty='False'>"
            L"          <GroupStyle.HeaderContainerStyle><Style TargetType='ListViewHeaderItem'>" + headerSetters +
            L"            <Setter Property='MinHeight' Value='0'/><Setter Property='MinWidth' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
            L"          </Style></GroupStyle.HeaderContainerStyle>"
            L"          <GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='hdr'/></DataTemplate></GroupStyle.HeaderTemplate>"
            L"        </GroupStyle></ListView.GroupStyle>"
            L"        <ListView.ItemsPanel><ItemsPanelTemplate>" + panelMarkup + L"</ItemsPanelTemplate></ListView.ItemsPanel>"
            L"      </ListView>"
            L"    </SemanticZoom.ZoomedInView>"
            L"    <SemanticZoom.ZoomedOutView>"
            L"      <ListView SelectionMode='None' ItemsSource='{Binding Source={StaticResource cvs}, Path=CollectionGroups}'>"
            L"        <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding Group}'/></DataTemplate></ListView.ItemTemplate>"
            L"      </ListView>"
            L"    </SemanticZoom.ZoomedOutView>"
            L"  </SemanticZoom>"
            L"</Grid>").c_str()),
            [groups](xaml::FrameworkElement^ root)
            {
                safe_cast<xaml_data::CollectionViewSource^>(root->FindName(L"cvs"))->Source = groups;
            });

        ZoomScene zoom;
        zoom.scene = FinishScene(root, groups);
        xaml_controls::ScrollViewer^ zoomViewer = nullptr;
        RunOnUIThread([&]()
        {
            zoom.sezo = safe_cast<xaml_controls::SemanticZoom^>(root->FindName(L"sezo"));
            zoomViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(zoom.sezo);
            // Ctrl+wheel zooming is only active when the SemanticZoom's own scroll viewer has zooming enabled.
            zoomViewer->ZoomMode = xaml_controls::ZoomMode::Enabled;
        });
        VERIFY_IS_NOT_NULL(zoomViewer);
        return zoom;
    }

    // Must run on the test thread. Releases the zoom scene's XAML objects on the UI thread.
    inline void ReleaseScene(ZoomScene& zoom)
    {
        RunOnUIThread([&]() { zoom = ZoomScene(); });
    }

    // Zooms out with Ctrl + mouse wheel over the center of the SemanticZoom and returns the text of the source item that
    // ViewChangeStarted reports (the item of the zoomed-in view that the zoom point resolved to), or an empty string when no
    // view change started within the bound.
    inline std::wstring ZoomOutAtCenterAndGetSourceItem(const ZoomScene& zoom)
    {
        struct State
        {
            std::wstring sourceItem;
            Event started;
        };
        auto state = std::make_shared<State>();
        auto startedRegistration = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        RunOnUIThread([&]()
        {
            startedRegistration.Attach(zoom.sezo, ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                [state](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^ args)
                {
                    if (args->SourceItem != nullptr)
                    {
                        state->sourceItem = ItemsCoverage::Text(args->SourceItem->Item);
                    }
                    state->started.Set();
                }));
        });

        // The release guard is armed before the press, so Ctrl is released even when the press itself throws.
        auto releaseCtrl = wil::scope_exit([&]()
        {
            try { test_infra::TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl"); } catch (...) {}
        });
        test_infra::TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
        test_infra::TestServices::WindowHelper->WaitForIdle();
        test_infra::TestServices::InputHelper->ScrollMouseWheel(zoom.sezo, -3);
        const bool started = state->started.WaitForNoThrow(std::chrono::milliseconds(10000));
        releaseCtrl.reset();
        test_infra::TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { startedRegistration.Detach(); });
        LOG_OUTPUT(L"ViewChangeStarted %s, source item '%s'", started ? L"fired" : L"did not fire", state->sourceItem.c_str());
        return state->sourceItem;
    }

    // Description of what has keyboard focus: "item <index>", "header <group index>" or "none".
    struct FocusTarget
    {
        bool isHeader = false;
        int index = -1;
    };

    // Must run on the UI thread.
    inline FocusTarget FocusedTarget(const Scene& scene)
    {
        FocusTarget target;
        auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(scene.list->XamlRoot));
        if (!focused)
        {
            return target;
        }
        const int itemIndex = scene.list->IndexFromContainer(focused);
        if (itemIndex >= 0)
        {
            target.index = itemIndex;
            return target;
        }
        auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(focused);
        if (header)
        {
            for (unsigned int group = 0; group < scene.groups->Size; ++group)
            {
                if (ControlHelper::AreSameObject(FindHeader(scene.list, scene.groups->GetAt(group)), header))
                {
                    target.isHeader = true;
                    target.index = static_cast<int>(group);
                    break;
                }
            }
        }
        return target;
    }

    inline FocusTarget GetFocusedTarget(const Scene& scene)
    {
        FocusTarget target;
        RunOnUIThread([&]() { target = FocusedTarget(scene); });
        return target;
    }

    // Brings the item into view and gives its container keyboard focus. Waits (bounded) for the container to be realized.
    inline void FocusItem(xaml_controls::ListView^ list, int index)
    {
        xaml_controls::Control^ container = nullptr;
        RunOnUIThread([&]()
        {
            list->ScrollIntoView(list->Items->GetAt(index));
        });
        for (int attempt = 0; attempt < 10 && !container; ++attempt)
        {
            test_infra::TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { container = dynamic_cast<xaml_controls::Control^>(list->ContainerFromIndex(index)); });
        }
        VERIFY_IS_NOT_NULL(container);
        FocusTestHelper::EnsureFocus(container, xaml::FocusState::Keyboard, 3);
        test_infra::TestServices::WindowHelper->WaitForIdle();
    }

    inline void FocusItem(const Scene& scene, int index)
    {
        FocusItem(scene.list, index);
    }

    // Presses a key, waits for idle and verifies on the test thread what has keyboard focus afterwards.
    inline void PressAndExpectFocus(const Scene& scene, void (*press)(), bool expectHeader, int expectedIndex, const wchar_t* description)
    {
        press();
        test_infra::TestServices::WindowHelper->WaitForIdle();
        const FocusTarget target = GetFocusedTarget(scene);
        LOG_OUTPUT(L"%s: focus is on %s %d (expected %s %d)", description, target.isHeader ? L"header" : L"item", target.index,
            expectHeader ? L"header" : L"item", expectedIndex);
        VERIFY_ARE_EQUAL(expectHeader, target.isHeader);
        VERIFY_ARE_EQUAL(expectedIndex, target.index);
    }

    inline void PressUp() { test_infra::TestServices::KeyboardHelper->Up(); }
    inline void PressDown() { test_infra::TestServices::KeyboardHelper->Down(); }
    inline void PressLeft() { test_infra::TestServices::KeyboardHelper->Left(); }
    inline void PressRight() { test_infra::TestServices::KeyboardHelper->Right(); }
}
