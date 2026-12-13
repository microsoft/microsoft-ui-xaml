// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GroupedListViewNavigationIntegrationTests.h"
#include <SafeEventRegistration.h>
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace ItemsControl {

    namespace
    {
        // Every item container is 100x40 and every group header 20 high, so rows line up across groups.
        Platform::String^ LegacyGroupedListMarkup(const wchar_t* outerOrientation, const wchar_t* flowDirection, const wchar_t* groupPanelOrientation = L"Vertical")
        {
            return ref new Platform::String((std::wstring(
                L"<Grid " XAML_NAMESPACES L" Width='480' Height='640' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <Grid.Resources><CollectionViewSource x:Name='cvs'/></Grid.Resources>"
                L"  <ListView x:Name='list' ItemsSource='{Binding Source={StaticResource cvs}}' Width='400' Height='600'"
                L"            HorizontalAlignment='Left' VerticalAlignment='Top' SelectionMode='None' FlowDirection='") + flowDirection + L"'>"
                L"    <ListView.ItemsPanel><ItemsPanelTemplate><StackPanel Orientation='" + outerOrientation + L"'/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"    <ListView.ItemContainerStyle>"
                L"      <Style TargetType='ListViewItem'>"
                L"        <Setter Property='Width' Value='100'/><Setter Property='Height' Value='40'/>"
                L"        <Setter Property='MinWidth' Value='0'/><Setter Property='MinHeight' Value='0'/>"
                L"        <Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"      </Style>"
                L"    </ListView.ItemContainerStyle>"
                L"    <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"    <ListView.GroupStyle>"
                L"      <GroupStyle HidesIfEmpty='False'>"
                L"        <GroupStyle.HeaderTemplate><DataTemplate><Border Height='20'/></DataTemplate></GroupStyle.HeaderTemplate>"
                L"        <GroupStyle.Panel><ItemsPanelTemplate><StackPanel Orientation='" + groupPanelOrientation + L"'/></ItemsPanelTemplate></GroupStyle.Panel>"
                L"      </GroupStyle>"
                L"    </ListView.GroupStyle>"
                L"  </ListView>"
                L"</Grid>").c_str());
        }

        Platform::Collections::Vector<Platform::Object^>^ MakeGroup(std::initializer_list<const wchar_t*> items)
        {
            auto group = ref new Platform::Collections::Vector<Platform::Object^>();
            for (auto item : items)
            {
                group->Append(ref new Platform::String(item));
            }
            return group;
        }

        // Must run on the UI thread. Returns the collection index of the focused item container, or -1.
        int GetFocusedIndex(xaml_controls::ListView^ list)
        {
            auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(list->XamlRoot));
            return focused ? list->IndexFromContainer(focused) : -1;
        }

        void FocusItem(xaml_controls::ListView^ list, int index)
        {
            xaml_controls::ListViewItem^ container = nullptr;
            RunOnUIThread([&]()
            {
                container = dynamic_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(index));
            });
            VERIFY_IS_NOT_NULL(container);
            if (!container)
            {
                return;
            }
            FocusTestHelper::EnsureFocus(container, xaml::FocusState::Keyboard, 3);
            RunOnUIThread([&]() { VERIFY_ARE_EQUAL(index, GetFocusedIndex(list)); });
        }

        void PressAndVerifyFocus(xaml_controls::ListView^ list, const wchar_t* key, int expectedIndex)
        {
            const std::wstring sequence = std::wstring(L"$d$_") + key + L"#$u$_" + key;
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(sequence.c_str()));
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                const int focusedIndex = GetFocusedIndex(list);
                LOG_OUTPUT(L"After '%s': focused item %d (expected %d).", key, focusedIndex, expectedIndex);
                VERIFY_ARE_EQUAL(expectedIndex, focusedIndex);
            });
        }

        // A grouped ListView with an ItemsStackPanel (no sticky headers), 40px items and 20px group headers, between
        // a Button before it and a Button after it.
        Platform::String^ ModernGroupedListMarkup(const wchar_t* listAttributes)
        {
            return ref new Platform::String((std::wstring(
                L"<Grid " XAML_NAMESPACES L" Width='480' Height='640' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <Grid.Resources><CollectionViewSource x:Name='cvs'/></Grid.Resources>"
                L"  <StackPanel>"
                L"    <Button x:Name='before' Content='before'/>"
                L"    <ListView x:Name='list' ItemsSource='{Binding Source={StaticResource cvs}}' Width='400' SelectionMode='None' ") + listAttributes + L">"
                L"      <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel AreStickyGroupHeadersEnabled='False'/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"      <ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/></Style></ListView.ItemContainerStyle>"
                L"      <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"      <ListView.GroupStyle>"
                L"        <GroupStyle HidesIfEmpty='False'>"
                L"          <GroupStyle.HeaderTemplate><DataTemplate><Border Height='20'/></DataTemplate></GroupStyle.HeaderTemplate>"
                L"        </GroupStyle>"
                L"      </ListView.GroupStyle>"
                L"    </ListView>"
                L"    <Button x:Name='after' Content='after'/>"
                L"  </StackPanel>"
                L"</Grid>").c_str());
        }

        // Must run on the UI thread. Describes the focused element ("item N", "header N" for a group header, or its type).
        std::wstring DescribeFocus(xaml_controls::ListView^ list, Platform::Collections::Vector<Platform::Object^>^ groups)
        {
            auto focused = xaml_input::FocusManager::GetFocusedElement(list->XamlRoot);
            if (!focused)
            {
                return L"<none>";
            }
            if (auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(focused))
            {
                // The header shows its group: the CollectionViewGroup (or the source group itself).
                auto content = header->Content;
                auto viewGroup = dynamic_cast<xaml_data::ICollectionViewGroup^>(content);
                for (unsigned int i = 0; i < groups->Size; ++i)
                {
                    if (ControlHelper::AreSameObject(groups->GetAt(i), viewGroup ? viewGroup->Group : content))
                    {
                        return L"header " + std::to_wstring(i);
                    }
                }
                return L"header ?";
            }
            const int index = list->IndexFromContainer(safe_cast<xaml::DependencyObject^>(focused));
            if (index >= 0)
            {
                return L"item " + std::to_wstring(index);
            }
            auto element = dynamic_cast<xaml::FrameworkElement^>(focused);
            return element && element->Name && !element->Name->IsEmpty() ? std::wstring(element->Name->Data()) : std::wstring(focused->GetType()->FullName->Data());
        }

        void PressAndVerifyFocusDescription(xaml_controls::ListView^ list, Platform::Collections::Vector<Platform::Object^>^ groups, const wchar_t* sequence, const wchar_t* expected)
        {
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(sequence));
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                const std::wstring actual = DescribeFocus(list, groups);
                LOG_OUTPUT(L"After '%s': focus on %s (expected %s).", sequence, actual.c_str(), expected);
                VERIFY_ARE_EQUAL(std::wstring(expected), actual);
            });
        }

        // Must run on the UI thread. Position of the item container in the coordinates of the ListView.
        wf::Point GetItemOffset(xaml_controls::ListView^ list, int index)
        {
            auto container = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(index));
            return container->TransformToVisual(list)->TransformPoint(wf::Point(0, 0));
        }
    }

    bool GroupedListViewNavigationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool GroupedListViewNavigationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool GroupedListViewNavigationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    xaml_controls::ListView^ GroupedListViewNavigationIntegrationTests::LoadGroupedList(
        Platform::String^ xamlString,
        Platform::Collections::Vector<Platform::Object^>^ groups)
    {
        xaml_controls::ListView^ list = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 660));

        RunOnUIThread([&]()
        {
            try
            {
                auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(xamlString));
                auto cvs = safe_cast<xaml_data::CollectionViewSource^>(root->FindName(L"cvs"));
                cvs->Source = groups;
                cvs->IsSourceGrouped = true;
                list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
                loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                TestServices::WindowHelper->WindowContent = root;
            }
            catch (Platform::Exception^ e)
            {
                // A load failure must fail the test (the Loaded wait times out), not escape the UI-thread callback.
                LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
            }
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        return list;
    }

    void GroupedListViewNavigationIntegrationTests::RightLeftBetweenHorizontalGroupsKeepRow()
    {
        TestCleanupWrapper cleanup;
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        groups->Append(MakeGroup({ L"a0", L"a1", L"a2" }));  // indices 0-2
        groups->Append(MakeGroup({ L"b0", L"b1" }));         // indices 3-4
        groups->Append(MakeGroup({ L"c0", L"c1", L"c2" }));  // indices 5-7
        auto list = LoadGroupedList(LegacyGroupedListMarkup(L"Horizontal", L"LeftToRight"), groups);

        RunOnUIThread([&]()
        {
            // Layout preconditions: groups side by side, rows aligned.
            VERIFY_ARE_EQUAL(8u, list->Items->Size);
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::StackPanel^>(list->ItemsPanelRoot));
            const auto a1 = GetItemOffset(list, 1);
            const auto b1 = GetItemOffset(list, 4);
            const auto c1 = GetItemOffset(list, 6);
            VERIFY_ARE_EQUAL(a1.Y, b1.Y);
            VERIFY_ARE_EQUAL(b1.Y, c1.Y);
            VERIFY_IS_LESS_THAN(a1.X, b1.X);
            VERIFY_IS_LESS_THAN(b1.X, c1.X);
        });

        FocusItem(list, 1);
        PressAndVerifyFocus(list, L"right", 4);  // a1 -> b1 (same row)
        PressAndVerifyFocus(list, L"right", 6);  // b1 -> c1
        PressAndVerifyFocus(list, L"right", 6);  // last group: no group to the right
        PressAndVerifyFocus(list, L"left", 4);   // c1 -> b1
        PressAndVerifyFocus(list, L"left", 1);   // b1 -> a1
        PressAndVerifyFocus(list, L"left", 1);   // first group: no group to the left

        FocusItem(list, 2);
        PressAndVerifyFocus(list, L"right", 4);  // a2 -> b1: the shorter group has no third row, its last item is closest
        PressAndVerifyFocus(list, L"up", 3);     // inside the group
        PressAndVerifyFocus(list, L"down", 4);   // inside the group
        PressAndVerifyFocus(list, L"down", 5);   // last item of b -> first item of c (next item across the boundary)
        PressAndVerifyFocus(list, L"up", 4);     // first item of c -> last item of b
        PressAndVerifyFocus(list, L"right", 6);  // b1 -> c1

        FocusItem(list, 7);
        PressAndVerifyFocus(list, L"down", 7);   // last item of the list
        FocusItem(list, 0);
        PressAndVerifyFocus(list, L"up", 0);     // first item of the list
    }

    void GroupedListViewNavigationIntegrationTests::RightToLeftFlowInvertsHorizontalGroupNavigation()
    {
        TestCleanupWrapper cleanup;
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        groups->Append(MakeGroup({ L"a0", L"a1" }));         // indices 0-1
        groups->Append(MakeGroup({ L"b0", L"b1" }));         // indices 2-3
        groups->Append(MakeGroup({ L"c0", L"c1" }));         // indices 4-5
        auto list = LoadGroupedList(LegacyGroupedListMarkup(L"Horizontal", L"RightToLeft"), groups);

        RunOnUIThread([&]()
        {
            // Right to left: the second group is laid out to the left of the first one (in window coordinates).
            auto root = safe_cast<xaml::UIElement^>(TestServices::WindowHelper->WindowContent);
            const auto a1 = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(1))->TransformToVisual(root)->TransformPoint(wf::Point(0, 0));
            const auto b1 = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(3))->TransformToVisual(root)->TransformPoint(wf::Point(0, 0));
            VERIFY_IS_GREATER_THAN(a1.X, b1.X);
            VERIFY_ARE_EQUAL(a1.Y, b1.Y);
        });

        FocusItem(list, 1);
        PressAndVerifyFocus(list, L"left", 3);   // visually left = next group
        PressAndVerifyFocus(list, L"left", 5);
        PressAndVerifyFocus(list, L"left", 5);   // no group after the last one
        PressAndVerifyFocus(list, L"right", 3);  // visually right = previous group
        PressAndVerifyFocus(list, L"right", 1);
        PressAndVerifyFocus(list, L"right", 1);
        FocusItem(list, 2);
        PressAndVerifyFocus(list, L"right", 0);  // b0 -> a0 keeps the first row
    }

    void GroupedListViewNavigationIntegrationTests::DownUpMoveWithinAndAcrossVerticalGroups()
    {
        TestCleanupWrapper cleanup;
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        groups->Append(MakeGroup({ L"a0", L"a1", L"a2" }));  // indices 0-2
        groups->Append(MakeGroup({ L"b0", L"b1", L"b2" }));  // indices 3-5
        groups->Append(MakeGroup({ L"c0" }));                // index 6
        auto list = LoadGroupedList(LegacyGroupedListMarkup(L"Vertical", L"LeftToRight"), groups);

        RunOnUIThread([&]()
        {
            const auto a2 = GetItemOffset(list, 2);
            const auto b0 = GetItemOffset(list, 3);
            VERIFY_ARE_EQUAL(a2.X, b0.X);
            VERIFY_IS_GREATER_THAN(b0.Y, a2.Y + 40.0f);  // the group header sits between the groups
        });

        FocusItem(list, 0);
        PressAndVerifyFocus(list, L"up", 0);     // first item of the list
        PressAndVerifyFocus(list, L"down", 1);
        PressAndVerifyFocus(list, L"down", 2);
        PressAndVerifyFocus(list, L"down", 3);   // bottom of a2 is closest to the top item of the next group
        PressAndVerifyFocus(list, L"down", 4);
        PressAndVerifyFocus(list, L"up", 3);
        PressAndVerifyFocus(list, L"up", 2);     // top of b0 is closest to the bottom item of the previous group
        PressAndVerifyFocus(list, L"left", 2);   // no horizontal neighbour in a vertical layout
        PressAndVerifyFocus(list, L"right", 2);
        FocusItem(list, 5);
        PressAndVerifyFocus(list, L"down", 6);   // into the single-item last group
        PressAndVerifyFocus(list, L"down", 6);   // last item of the list
        PressAndVerifyFocus(list, L"up", 5);
    }

    void GroupedListViewNavigationIntegrationTests::DownSkipsEmptyAndDisabledGroupsAndUnfocusableItems()
    {
        TestCleanupWrapper cleanup;
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        groups->Append(MakeGroup({ L"a0", L"a1", L"a2" }));  // indices 0-2
        groups->Append(MakeGroup({}));                       // empty group
        groups->Append(MakeGroup({ L"b0", L"b1" }));         // indices 3-4, GroupItem disabled below
        groups->Append(MakeGroup({ L"c0", L"c1", L"c2" }));  // indices 5-7, c0 disabled below
        auto list = LoadGroupedList(LegacyGroupedListMarkup(L"Vertical", L"LeftToRight"), groups);

        RunOnUIThread([&]()
        {
            auto groupItems = ref new Platform::Collections::Vector<xaml_controls::GroupItem^>();
            TreeHelper::GetVisualChildrenByType<xaml_controls::GroupItem>(list, groupItems);
            VERIFY_ARE_EQUAL(4u, groupItems->Size);
            if (groupItems->Size != 4)
            {
                return;
            }
            VERIFY_IS_TRUE(groupItems->GetAt(1)->Visibility == xaml::Visibility::Visible);  // HidesIfEmpty=False
            groupItems->GetAt(2)->IsEnabled = false;
            safe_cast<xaml_controls::Control^>(list->ContainerFromIndex(5))->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The items of the disabled group are disabled too.
            VERIFY_IS_FALSE(safe_cast<xaml_controls::Control^>(list->ContainerFromIndex(3))->IsEnabled);
            VERIFY_IS_TRUE(safe_cast<xaml_controls::Control^>(list->ContainerFromIndex(6))->IsEnabled);
        });

        FocusItem(list, 2);
        // a2 -> (empty group: nothing to focus) -> (disabled group: skipped) -> c0 is closest but disabled -> c1.
        PressAndVerifyFocus(list, L"down", 6);
        PressAndVerifyFocus(list, L"down", 7);
        PressAndVerifyFocus(list, L"up", 6);
        // c1 -> c0 is disabled, b* are disabled and the empty group has no item -> back to a2.
        PressAndVerifyFocus(list, L"up", 2);
    }

    void GroupedListViewNavigationIntegrationTests::TabVisitsLeadingEmptyGroupHeaderBeforeItems()
    {
        TestCleanupWrapper cleanup;
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        groups->Append(MakeGroup({}));                       // leading empty group
        groups->Append(MakeGroup({ L"x0", L"x1" }));         // indices 0-1

        auto list = LoadGroupedList(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='480' Height='640' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Grid.Resources><CollectionViewSource x:Name='cvs'/></Grid.Resources>"
            L"  <StackPanel>"
            L"    <Button x:Name='before' Content='before'/>"
            L"    <ListView x:Name='list' ItemsSource='{Binding Source={StaticResource cvs}}' Width='400' Height='400' SelectionMode='None'>"
            L"      <ListView.Header><Button x:Name='headerButton' Content='header'/></ListView.Header>"
            L"      <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
            L"      <ListView.GroupStyle>"
            L"        <GroupStyle HidesIfEmpty='False'>"
            L"          <GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='group'/></DataTemplate></GroupStyle.HeaderTemplate>"
            L"        </GroupStyle>"
            L"      </ListView.GroupStyle>"
            L"    </ListView>"
            L"  </StackPanel>"
            L"</Grid>"), groups);

        xaml_controls::Button^ headerButton = nullptr;
        xaml_controls::Button^ beforeButton = nullptr;
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(list->ItemsPanelRoot));
            headerButton = safe_cast<xaml_controls::Button^>(list->Header);
            beforeButton = dynamic_cast<xaml_controls::Button^>(list->FindName(L"before"));
        });
        VERIFY_IS_NOT_NULL(beforeButton);
        if (!beforeButton)
        {
            return;
        }
        FocusTestHelper::EnsureFocus(headerButton, xaml::FocusState::Keyboard, 3);

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_tab#$u$_tab");
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto focused = xaml_input::FocusManager::GetFocusedElement(list->XamlRoot);
            auto headerItem = dynamic_cast<xaml_controls::ListViewHeaderItem^>(focused);
            LOG_OUTPUT(L"Focused after Tab: %s", focused ? focused->GetType()->FullName->Data() : L"<null>");
            VERIFY_IS_NOT_NULL(headerItem);
            VERIFY_ARE_EQUAL(-1, GetFocusedIndex(list));
            if (headerItem)
            {
                // The focused group header is the one of the empty first group: it is laid out above the first item.
                const float headerY = headerItem->TransformToVisual(list)->TransformPoint(wf::Point(0, 0)).Y;
                const float firstItemY = GetItemOffset(list, 0).Y;
                VERIFY_IS_LESS_THAN(headerY, firstItemY);
                auto secondGroupHeader = list->GroupHeaderContainerFromItemContainer(list->ContainerFromIndex(0));
                VERIFY_IS_NOT_NULL(secondGroupHeader);
                VERIFY_IS_FALSE(ControlHelper::AreSameObject(secondGroupHeader, headerItem));
            }
        });

        // Shift+Tab goes back to the header button.
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_shift#$d$_tab#$u$_tab#$u$_shift");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(headerButton, xaml_input::FocusManager::GetFocusedElement(list->XamlRoot)));
        });

        // A further Shift+Tab leaves the ListView for the Button that precedes it.
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_shift#$d$_tab#$u$_tab#$u$_shift");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(beforeButton, xaml_input::FocusManager::GetFocusedElement(list->XamlRoot)));
        });
    }

    void GroupedListViewNavigationIntegrationTests::HomeAndEndMoveToFirstAndLastItemAcrossGroups()
    {
        TestCleanupWrapper cleanup;
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        groups->Append(MakeGroup({ L"a0", L"a1" }));         // indices 0-1
        groups->Append(MakeGroup({ L"b0", L"b1", L"b2" }));  // indices 2-4
        groups->Append(MakeGroup({ L"c0" }));                // index 5
        auto list = LoadGroupedList(LegacyGroupedListMarkup(L"Vertical", L"LeftToRight"), groups);

        // Home/End ignore the groups: they go to the first and last item of the whole list.
        FocusItem(list, 3);
        PressAndVerifyFocus(list, L"end", 5);
        PressAndVerifyFocus(list, L"end", 5);
        PressAndVerifyFocus(list, L"home", 0);
        PressAndVerifyFocus(list, L"home", 0);
        PressAndVerifyFocus(list, L"down", 1);
        PressAndVerifyFocus(list, L"end", 5);
    }

    void GroupedListViewNavigationIntegrationTests::LocalTabNavigationVisitsEmptyGroupHeaders()
    {
        TestCleanupWrapper cleanup;
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        groups->Append(MakeGroup({}));                       // leading empty group
        groups->Append(MakeGroup({ L"x0", L"x1" }));         // indices 0-1
        groups->Append(MakeGroup({}));                       // trailing empty group
        auto list = LoadGroupedList(ModernGroupedListMarkup(L"Height='400' TabNavigation='Local'"), groups);

        xaml_controls::Button^ before = nullptr;
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(list->ItemsPanelRoot));
            before = dynamic_cast<xaml_controls::Button^>(list->FindName(L"before"));
        });
        VERIFY_IS_NOT_NULL(before);
        if (!before)
        {
            return;
        }
        FocusTestHelper::EnsureFocus(before, xaml::FocusState::Keyboard, 3);

        // Every group header and item is a tab stop; entering the list visits the leading empty group header first.
        PressAndVerifyFocusDescription(list, groups, L"$d$_tab#$u$_tab", L"header 0");
        PressAndVerifyFocusDescription(list, groups, L"$d$_tab#$u$_tab", L"header 1");
        PressAndVerifyFocusDescription(list, groups, L"$d$_tab#$u$_tab", L"item 0");
        PressAndVerifyFocusDescription(list, groups, L"$d$_tab#$u$_tab", L"item 1");
        PressAndVerifyFocusDescription(list, groups, L"$d$_tab#$u$_tab", L"header 2");
        PressAndVerifyFocusDescription(list, groups, L"$d$_tab#$u$_tab", L"after");
        // Backward entry tries items first: the last item, not the trailing group header.
        PressAndVerifyFocusDescription(list, groups, L"$d$_shift#$d$_tab#$u$_tab#$u$_shift", L"item 1");
    }

    namespace
    {
        // Must run on the UI thread. The realized header container showing the given source group, or null.
        xaml_controls::ListViewHeaderItem^ FindModernHeader(xaml_controls::ListView^ list, Platform::Object^ sourceGroup)
        {
            auto candidates = ref new Platform::Collections::Vector<xaml::FrameworkElement^>();
            TreeHelper::GetVisualChildrenByType<xaml::FrameworkElement>(list, candidates);
            for (xaml::FrameworkElement^ element : candidates)
            {
                auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(element);
                if (header)
                {
                    auto viewGroup = dynamic_cast<xaml_data::ICollectionViewGroup^>(header->Content);
                    if (ControlHelper::AreSameObject(viewGroup ? viewGroup->Group : header->Content, sourceGroup))
                    {
                        return header;
                    }
                }
            }
            return nullptr;
        }

        void FocusModernHeader(xaml_controls::ListView^ list, Platform::Collections::Vector<Platform::Object^>^ groups, unsigned int groupIndex)
        {
            xaml_controls::ListViewHeaderItem^ header = nullptr;
            RunOnUIThread([&]() { header = FindModernHeader(list, groups->GetAt(groupIndex)); });
            VERIFY_IS_NOT_NULL(header);
            if (header)
            {
                FocusTestHelper::EnsureFocus(header, xaml::FocusState::Keyboard, 3);
            }
        }

        std::wstring PressAndDescribeFocus(xaml_controls::ListView^ list, Platform::Collections::Vector<Platform::Object^>^ groups, const wchar_t* sequence)
        {
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(sequence));
            TestServices::WindowHelper->WaitForIdle();
            std::wstring focus;
            RunOnUIThread([&]() { focus = DescribeFocus(list, groups); });
            LOG_OUTPUT(L"After '%s': focus on %s.", sequence, focus.c_str());
            return focus;
        }
    }

    void GroupedListViewNavigationIntegrationTests::LeftRightMoveWithinHorizontalGroupPanel()
    {
        TestCleanupWrapper cleanup;
        for (const wchar_t* flowDirection : { L"LeftToRight", L"RightToLeft" })
        {
            const bool rightToLeft = (std::wstring(flowDirection) == L"RightToLeft");
            LOG_OUTPUT(L"FlowDirection=%s", flowDirection);
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(MakeGroup({ L"a0", L"a1", L"a2" }));  // indices 0-2
            groups->Append(MakeGroup({ L"b0", L"b1" }));         // indices 3-4
            auto list = LoadGroupedList(LegacyGroupedListMarkup(L"Vertical", flowDirection, L"Horizontal"), groups);

            RunOnUIThread([&]()
            {
                // Layout precondition: the items of a group are side by side.
                VERIFY_ARE_EQUAL(5u, list->Items->Size);
                const auto a0 = GetItemOffset(list, 0);
                const auto a1 = GetItemOffset(list, 1);
                VERIFY_ARE_EQUAL(a0.Y, a1.Y);
                VERIFY_ARE_NOT_EQUAL(a0.X, a1.X);
            });

            FocusItem(list, 1);
            PressAndVerifyFocus(list, rightToLeft ? L"left" : L"right", 2);  // next item of the group
            PressAndVerifyFocus(list, rightToLeft ? L"right" : L"left", 1);  // previous item of the group
        }

        LOG_OUTPUT(L"Up from the first item of a group whose previous group is empty (vertical group panels).");
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(MakeGroup({}));
            groups->Append(MakeGroup({ L"b0", L"b1" }));
            auto list = LoadGroupedList(LegacyGroupedListMarkup(L"Vertical", L"LeftToRight"), groups);
            FocusItem(list, 0);
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_up#$u$_up");
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto focused = xaml_input::FocusManager::GetFocusedElement(list->XamlRoot);
                LOG_OUTPUT(L"After 'up': focused item %d", GetFocusedIndex(list));
                VERIFY_IS_NOT_NULL(focused);
                VERIFY_ARE_NOT_EQUAL(1, GetFocusedIndex(list));
            });
        }
    }

    void GroupedListViewNavigationIntegrationTests::FocusedGroupHeaderKeysAndListFocus()
    {
        TestCleanupWrapper cleanup;
        // Focus assertions require the test window to be the foreground window.
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }

        LOG_OUTPUT(L"Down from an empty group's header, then Focus() on the ListView while a group header has focus.");
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(MakeGroup({}));
            groups->Append(MakeGroup({}));
            groups->Append(MakeGroup({ L"c0", L"c1" }));
            auto list = LoadGroupedList(ModernGroupedListMarkup(L"Height='400'"), groups);
            FocusModernHeader(list, groups, 0);
            const auto afterDown = PressAndDescribeFocus(list, groups, L"$d$_down#$u$_down");
            VERIFY_ARE_NOT_EQUAL(std::wstring(L"header 0"), afterDown);
            VERIFY_IS_TRUE(afterDown.rfind(L"header", 0) == 0 || afterDown.rfind(L"item", 0) == 0);

            FocusModernHeader(list, groups, 1);
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(list->IsTabStop);
                const bool focused = list->Focus(xaml::FocusState::Keyboard);
                const auto focus = DescribeFocus(list, groups);
                LOG_OUTPUT(L"ListView.Focus: %d, focus on %s.", focused, focus.c_str());
                VERIFY_IS_TRUE(focused);
                VERIFY_ARE_EQUAL(std::wstring(L"header 1"), focus);
            });
        }

        LOG_OUTPUT(L"Home and End from a group header when every item is disabled.");
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(MakeGroup({ L"a0", L"a1" }));
            groups->Append(MakeGroup({ L"b0", L"b1" }));
            auto list = LoadGroupedList(ModernGroupedListMarkup(L"Height='400'"), groups);
            RunOnUIThread([&]()
            {
                for (unsigned int i = 0; i < list->Items->Size; ++i)
                {
                    auto container = dynamic_cast<xaml_controls::Control^>(list->ContainerFromIndex(i));
                    VERIFY_IS_NOT_NULL(container);
                    if (container)
                    {
                        container->IsEnabled = false;
                    }
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            FocusModernHeader(list, groups, 0);
            for (const wchar_t* sequence : { L"$d$_end#$u$_end", L"$d$_home#$u$_home" })
            {
                const auto focus = PressAndDescribeFocus(list, groups, sequence);
                VERIFY_IS_TRUE(focus.rfind(L"header", 0) == 0);
            }
        }

        LOG_OUTPUT(L"End from a group header when the list has a single, disabled item.");
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(MakeGroup({ L"a0" }));
            groups->Append(MakeGroup({}));
            auto list = LoadGroupedList(ModernGroupedListMarkup(L"Height='400'"), groups);
            RunOnUIThread([&]()
            {
                auto container = dynamic_cast<xaml_controls::Control^>(list->ContainerFromIndex(0));
                VERIFY_IS_NOT_NULL(container);
                if (container)
                {
                    container->IsEnabled = false;
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            FocusModernHeader(list, groups, 0);
            const auto focus = PressAndDescribeFocus(list, groups, L"$d$_end#$u$_end");
            VERIFY_IS_TRUE(focus.rfind(L"header", 0) == 0);
        }

        LOG_OUTPUT(L"Tab back into the list after its last focused item (the last of its group) was disabled.");
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(MakeGroup({ L"a0", L"a1" }));
            groups->Append(MakeGroup({ L"b0", L"b1" }));
            auto list = LoadGroupedList(ModernGroupedListMarkup(L"Height='400'"), groups);
            xaml_controls::Control^ lastItemOfFirstGroup = nullptr;
            xaml_controls::Button^ before = nullptr;
            RunOnUIThread([&]()
            {
                lastItemOfFirstGroup = dynamic_cast<xaml_controls::Control^>(list->ContainerFromIndex(1));
                before = safe_cast<xaml_controls::Button^>(list->FindName(L"before"));
            });
            VERIFY_IS_NOT_NULL(lastItemOfFirstGroup);
            if (lastItemOfFirstGroup)
            {
                FocusTestHelper::EnsureFocus(lastItemOfFirstGroup, xaml::FocusState::Keyboard, 3);
                FocusTestHelper::EnsureFocus(before, xaml::FocusState::Keyboard, 3);
                RunOnUIThread([&]() { lastItemOfFirstGroup->IsEnabled = false; });
                TestServices::WindowHelper->WaitForIdle();
                const auto focus = PressAndDescribeFocus(list, groups, L"$d$_tab#$u$_tab");
                VERIFY_IS_TRUE(focus.rfind(L"header", 0) == 0 || focus.rfind(L"item", 0) == 0);
            }
        }

        LOG_OUTPUT(L"Focus a tab-stop ListView after the groups before its focused header were removed.");
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(MakeGroup({ L"a0" }));
            groups->Append(MakeGroup({ L"b0" }));
            groups->Append(MakeGroup({ L"c0" }));
            groups->Append(MakeGroup({ L"d0" }));
            auto list = LoadGroupedList(ModernGroupedListMarkup(L"Height='400' IsTabStop='True'"), groups);
            FocusModernHeader(list, groups, 2);
            RunOnUIThread([&]() { groups->RemoveAt(0); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                const bool focused = list->Focus(xaml::FocusState::Keyboard);
                LOG_OUTPUT(L"ListView.Focus: %d", focused);
                VERIFY_IS_TRUE(focused);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                const auto focus = DescribeFocus(list, groups);
                LOG_OUTPUT(L"Focus on %s; list FocusState %d.", focus.c_str(), static_cast<int>(list->FocusState));
                VERIFY_IS_TRUE(list->FocusState != xaml::FocusState::Unfocused || focus.rfind(L"item", 0) == 0);
            });
        }
    }

} } } } } }
