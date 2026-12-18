// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GroupedItemsSourceIntegrationTests.h"
#include <SafeEventRegistration.h>
#include <XamlTailored.h>
#include <ControlHelper.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <collection.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace ItemsControl {

    namespace
    {
        using ObjectVector = Platform::Collections::Vector<Platform::Object^>;

        ObjectVector^ MakeGroup(std::initializer_list<const wchar_t*> items)
        {
            auto group = ref new ObjectVector();
            for (auto item : items)
            {
                group->Append(ref new Platform::String(item));
            }
            return group;
        }

        std::vector<xaml_controls::GroupItem^> GetGroupItems(xaml::FrameworkElement^ parent)
        {
            auto groupItems = ref new Platform::Collections::Vector<xaml_controls::GroupItem^>();
            TreeHelper::GetVisualChildrenByType<xaml_controls::GroupItem>(parent, groupItems);
            return std::vector<xaml_controls::GroupItem^>(begin(groupItems), end(groupItems));
        }

        xaml_controls::GroupItem^ FindGroupItem(xaml::FrameworkElement^ itemsControl, Platform::Object^ group)
        {
            for (auto groupItem : GetGroupItems(itemsControl))
            {
                if (ControlHelper::AreSameObject(groupItem->Content, group))
                {
                    return groupItem;
                }
            }
            return nullptr;
        }

        unsigned int CountTextBlocks(xaml::FrameworkElement^ parent, Platform::String^ text)
        {
            auto textBlocks = ref new Platform::Collections::Vector<xaml_controls::TextBlock^>();
            TreeHelper::GetVisualChildrenByType<xaml_controls::TextBlock>(parent, textBlocks);
            unsigned int count = 0;
            for (auto textBlock : textBlocks)
            {
                count += (textBlock->Text == text) ? 1 : 0;
            }
            return count;
        }

        Platform::String^ ItemText(xaml::DependencyObject^ container)
        {
            auto presenter = dynamic_cast<xaml_controls::ContentPresenter^>(container);
            return presenter ? dynamic_cast<Platform::String^>(presenter->Content) : nullptr;
        }

        // Loads the markup, assigns each named CollectionViewSource its grouped source and waits for layout.
        xaml::FrameworkElement^ LoadGroupedContent(
            Platform::String^ markup,
            std::initializer_list<std::pair<const wchar_t*, ObjectVector^>> sources)
        {
            xaml::FrameworkElement^ root = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);

            RunOnUIThread([&]()
            {
                root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(markup));
                loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                for (const auto& source : sources)
                {
                    auto cvs = safe_cast<xaml_data::CollectionViewSource^>(root->FindName(ref new Platform::String(source.first)));
                    cvs->Source = source.second;
                    cvs->IsSourceGrouped = true;
                }
                TestServices::WindowHelper->WindowContent = root;
            });

            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return root;
        }

        Platform::String^ GroupedItemsControlMarkup(const wchar_t* hidesIfEmpty)
        {
            return ref new Platform::String((std::wstring(
                L"<StackPanel " XAML_NAMESPACES L">"
                L"  <StackPanel.Resources><CollectionViewSource x:Name='cvs'/></StackPanel.Resources>"
                L"  <ItemsControl x:Name='itemsControl' ItemsSource='{Binding Source={StaticResource cvs}}'>"
                L"    <ItemsControl.GroupStyle><GroupStyle HidesIfEmpty='") + hidesIfEmpty + L"'/></ItemsControl.GroupStyle>"
                L"  </ItemsControl>"
                L"</StackPanel>").c_str());
        }

        void VerifyVisibility(xaml::Visibility expected, xaml_controls::GroupItem^ groupItem)
        {
            VERIFY_IS_NOT_NULL(groupItem);
            if (groupItem != nullptr)
            {
                VERIFY_ARE_EQUAL(expected, groupItem->Visibility);
            }
        }
    }

    //
    // Class & Test Setup
    //
    bool GroupedItemsSourceIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool GroupedItemsSourceIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool GroupedItemsSourceIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void GroupedItemsSourceIntegrationTests::ReplacingGroupRegeneratesGroupItem()
    {
        TestCleanupWrapper cleanup;

        auto first = MakeGroup({ L"a1", L"a2" });
        auto replacedGroup = MakeGroup({ L"b1" });
        auto last = MakeGroup({ L"c1" });
        auto groups = ref new ObjectVector();
        groups->Append(first);
        groups->Append(replacedGroup);
        groups->Append(last);
        auto emptyGroup = MakeGroup({});
        auto filledGroup = MakeGroup({ L"d1", L"d2" });

        auto root = LoadGroupedContent(GroupedItemsControlMarkup(L"True"), { { L"cvs", groups } });
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        // 'replacedGroupItem' leaves the tree; release it on the UI thread on every path.
        xaml_controls::GroupItem^ replacedGroupItem = nullptr;
        auto releaseReplacedGroupItem = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { replacedGroupItem = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            itemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"itemsControl"));
            replacedGroupItem = FindGroupItem(itemsControl, replacedGroup);
            VerifyVisibility(xaml::Visibility::Visible, replacedGroupItem);
            VERIFY_ARE_EQUAL(1u, CountTextBlocks(itemsControl, L"b1"));

            LOG_OUTPUT(L"Replacing group 1 with an empty group.");
            groups->SetAt(1, emptyGroup);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(GetGroupItems(itemsControl).size()));
            VerifyVisibility(xaml::Visibility::Collapsed, FindGroupItem(itemsControl, emptyGroup));
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(itemsControl, first));
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(itemsControl, last));
            VERIFY_IS_NULL(FindGroupItem(itemsControl, replacedGroup));
            VERIFY_IS_NOT_NULL(replacedGroupItem);
            if (replacedGroupItem == nullptr)
            {
                return;
            }
            VERIFY_IS_NULL(replacedGroupItem->Content);
            replacedGroupItem = nullptr;
            VERIFY_ARE_EQUAL(0u, CountTextBlocks(itemsControl, L"b1"));

            LOG_OUTPUT(L"Replacing the empty group with a filled group.");
            groups->SetAt(1, filledGroup);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(GetGroupItems(itemsControl).size()));
            VERIFY_IS_NULL(FindGroupItem(itemsControl, emptyGroup));
            auto filledGroupItem = FindGroupItem(itemsControl, filledGroup);
            VerifyVisibility(xaml::Visibility::Visible, filledGroupItem);
            if (filledGroupItem == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(1u, CountTextBlocks(filledGroupItem, L"d1"));
            VERIFY_ARE_EQUAL(1u, CountTextBlocks(filledGroupItem, L"d2"));

            // Replacing an item of the last group is reported at its flat index (a1, a2, d1, d2, c1).
            auto view = safe_cast<xaml_data::CollectionViewSource^>(root->FindName(L"cvs"))->View;
            auto changes = std::make_shared<std::vector<std::pair<wfc::CollectionChange, unsigned int>>>();
            auto token = view->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [changes](wfc::IObservableVector<Platform::Object^>^, wfc::IVectorChangedEventArgs^ args)
                {
                    changes->emplace_back(args->CollectionChange, args->Index);
                });
            auto removeHandler = wil::scope_exit([view, token]() { view->VectorChanged -= token; });

            last->SetAt(0, ref new Platform::String(L"new"));

            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(changes->size()));
            if (changes->size() == 1)
            {
                VERIFY_ARE_EQUAL(wfc::CollectionChange::ItemChanged, changes->at(0).first);
                VERIFY_ARE_EQUAL(4u, changes->at(0).second);
            }
            VERIFY_ARE_EQUAL(5u, view->Size);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"new"), safe_cast<Platform::String^>(view->GetAt(4)));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto lastGroupItem = FindGroupItem(itemsControl, last);
            VerifyVisibility(xaml::Visibility::Visible, lastGroupItem);
            if (lastGroupItem != nullptr)
            {
                VERIFY_ARE_EQUAL(1u, CountTextBlocks(lastGroupItem, L"new"));
            }
            VERIFY_ARE_EQUAL(0u, CountTextBlocks(itemsControl, L"c1"));
        });
    }

    void GroupedItemsSourceIntegrationTests::RemovingLastGroupItemHidesGroupWhenHidesIfEmpty()
    {
        TestCleanupWrapper cleanup;

        auto first = MakeGroup({ L"a1", L"a2" });
        auto emptied = MakeGroup({ L"b1" });
        auto last = MakeGroup({ L"c1" });
        auto groups = ref new ObjectVector();
        groups->Append(first);
        groups->Append(emptied);
        groups->Append(last);

        auto root = LoadGroupedContent(
            L"<StackPanel " XAML_NAMESPACES L">"
            L"  <StackPanel.Resources><CollectionViewSource x:Name='cvs'/></StackPanel.Resources>"
            L"  <ItemsControl x:Name='hiding' ItemsSource='{Binding Source={StaticResource cvs}}'>"
            L"    <ItemsControl.GroupStyle><GroupStyle HidesIfEmpty='True'/></ItemsControl.GroupStyle>"
            L"  </ItemsControl>"
            L"  <ItemsControl x:Name='showing' ItemsSource='{Binding Source={StaticResource cvs}}'>"
            L"    <ItemsControl.GroupStyle><GroupStyle HidesIfEmpty='False'/></ItemsControl.GroupStyle>"
            L"  </ItemsControl>"
            L"</StackPanel>",
            { { L"cvs", groups } });

        xaml::FrameworkElement^ hiding = nullptr;
        xaml::FrameworkElement^ showing = nullptr;

        RunOnUIThread([&]()
        {
            hiding = safe_cast<xaml::FrameworkElement^>(root->FindName(L"hiding"));
            showing = safe_cast<xaml::FrameworkElement^>(root->FindName(L"showing"));
            for (auto group : { first, emptied, last })
            {
                VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(hiding, group));
            }

            LOG_OUTPUT(L"Removing the only item of group 1 and one of the two items of group 0.");
            emptied->RemoveAt(0);
            first->RemoveAt(1);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyVisibility(xaml::Visibility::Collapsed, FindGroupItem(hiding, emptied));
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(hiding, first));
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(hiding, last));
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(showing, emptied));
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(showing, first));
            for (auto itemsControl : { hiding, showing })
            {
                VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(GetGroupItems(itemsControl).size()));
                VERIFY_ARE_EQUAL(0u, CountTextBlocks(itemsControl, L"b1"));
                VERIFY_ARE_EQUAL(0u, CountTextBlocks(itemsControl, L"a2"));
                VERIFY_ARE_EQUAL(1u, CountTextBlocks(itemsControl, L"a1"));
            }

            LOG_OUTPUT(L"Adding an item to the emptied group.");
            emptied->Append(ref new Platform::String(L"b2"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            for (auto itemsControl : { hiding, showing })
            {
                auto groupItem = FindGroupItem(itemsControl, emptied);
                VerifyVisibility(xaml::Visibility::Visible, groupItem);
                if (groupItem != nullptr)
                {
                    VERIFY_ARE_EQUAL(1u, CountTextBlocks(groupItem, L"b2"));
                }
            }
        });
    }

    void GroupedItemsSourceIntegrationTests::GroupStyleAndSourceChangesRefreshGenerator()
    {
        TestCleanupWrapper cleanup;

        // ItemsControl::AddContainers generates at most Items->Size containers for a non-virtualizing host, but a
        // grouped host needs one GroupItem per group, so with fewer items than groups the trailing GroupItems are
        // never generated. Keep at least as many items as groups; once fixed, a one-item first group should
        // still produce three GroupItems.
        auto first = MakeGroup({ L"a1", L"a2" });
        auto emptyGroup = MakeGroup({});
        auto last = MakeGroup({ L"c1" });
        auto groups = ref new ObjectVector();
        groups->Append(first);
        groups->Append(emptyGroup);
        groups->Append(last);

        auto root = LoadGroupedContent(GroupedItemsControlMarkup(L"False"), { { L"cvs", groups } });
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        // 'oldStyle', 'firstGroupItem' and 'currentGroupItem' may leave the tree; release them on the UI thread on every path.
        xaml_controls::GroupStyle^ oldStyle = nullptr;
        xaml_controls::GroupItem^ firstGroupItem = nullptr;
        xaml_controls::GroupItem^ currentGroupItem = nullptr;
        auto releaseDetached = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { oldStyle = nullptr; firstGroupItem = nullptr; currentGroupItem = nullptr; }); } catch (...) {}
        });
        auto otherGroups = ref new ObjectVector();
        otherGroups->Append(MakeGroup({ L"x1" }));
        otherGroups->Append(MakeGroup({ L"y1", L"y2" }));

        // Counts the generator's ItemsChanged notifications (a GroupStyle property change refreshes the generator).
        auto itemsChangedCount = std::make_shared<int>(0);
        auto itemsChangedRegistration = CreateSafeEventRegistration(xaml_controls::ItemContainerGenerator, ItemsChanged);
        xaml_controls::ItemContainerGenerator^ generator = nullptr;

        RunOnUIThread([&]()
        {
            itemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"itemsControl"));
            generator = itemsControl->ItemContainerGenerator;
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(itemsControl, emptyGroup));
        });
        itemsChangedRegistration.Attach(generator, ref new xaml_primitives::ItemsChangedEventHandler(
            [itemsChangedCount](Platform::Object^, xaml_primitives::ItemsChangedEventArgs^) { ++*itemsChangedCount; }));

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Setting HidesIfEmpty on the current GroupStyle.");
            VERIFY_ARE_EQUAL(1u, itemsControl->GroupStyle->Size);
            if (itemsControl->GroupStyle->Size != 1)
            {
                return;
            }
            oldStyle = itemsControl->GroupStyle->GetAt(0);
            oldStyle->HidesIfEmpty = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(*itemsChangedCount > 0);
            VerifyVisibility(xaml::Visibility::Collapsed, FindGroupItem(itemsControl, emptyGroup));
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(itemsControl, first));
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(itemsControl, last));

            LOG_OUTPUT(L"Replacing the GroupStyle.");
            auto newStyle = ref new xaml_controls::GroupStyle();
            newStyle->HeaderTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate " XAML_NAMESPACES L"><TextBlock Text='new header'/></DataTemplate>"));
            VERIFY_IS_FALSE(newStyle->HidesIfEmpty);
            itemsControl->GroupStyle->SetAt(0, newStyle);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(itemsControl, emptyGroup));
            VERIFY_ARE_EQUAL(3u, CountTextBlocks(itemsControl, L"new header"));
            firstGroupItem = FindGroupItem(itemsControl, first);
            VERIFY_IS_NOT_NULL(firstGroupItem);
            VERIFY_IS_NOT_NULL(oldStyle);
            if (oldStyle == nullptr)
            {
                return;
            }

            // Toggle HidesIfEmpty on the replaced style (false, then true); a style that is still observed would
            // refresh the generator.
            LOG_OUTPUT(L"Changing the replaced GroupStyle.");
            *itemsChangedCount = 0;
            oldStyle->HidesIfEmpty = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (oldStyle != nullptr)
            {
                oldStyle->HidesIfEmpty = true;
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The replaced style is no longer observed: no refresh, the empty group stays visible and the
            // GroupItems are not regenerated.
            VERIFY_ARE_EQUAL(0, *itemsChangedCount);
            VerifyVisibility(xaml::Visibility::Visible, FindGroupItem(itemsControl, emptyGroup));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(firstGroupItem, FindGroupItem(itemsControl, first)));
            VERIFY_ARE_EQUAL(3u, CountTextBlocks(itemsControl, L"new header"));
            oldStyle = nullptr;

            LOG_OUTPUT(L"Switching ItemsSource to another grouped source.");
            auto otherSource = ref new xaml_data::CollectionViewSource();
            otherSource->Source = otherGroups;
            otherSource->IsSourceGrouped = true;
            itemsControl->ItemsSource = otherSource->View;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(GetGroupItems(itemsControl).size()));
            VERIFY_IS_NOT_NULL(FindGroupItem(itemsControl, otherGroups->GetAt(0)));
            VERIFY_IS_NOT_NULL(FindGroupItem(itemsControl, otherGroups->GetAt(1)));
            VERIFY_IS_NULL(FindGroupItem(itemsControl, first));
            VERIFY_ARE_EQUAL(1u, CountTextBlocks(itemsControl, L"y2"));
            VERIFY_ARE_EQUAL(0u, CountTextBlocks(itemsControl, L"a1"));
            firstGroupItem = nullptr;

            LOG_OUTPUT(L"Changing the previous source.");
            groups->Append(MakeGroup({ L"z1" }));
            first->Append(ref new Platform::String(L"a9"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(GetGroupItems(itemsControl).size()));
            VERIFY_ARE_EQUAL(0u, CountTextBlocks(itemsControl, L"z1"));
            VERIFY_ARE_EQUAL(0u, CountTextBlocks(itemsControl, L"a9"));
            VERIFY_ARE_EQUAL(2u, CountTextBlocks(itemsControl, L"new header"));

            // A reset of the previous source must not refresh the generator either.
            LOG_OUTPUT(L"Clearing the previous source.");
            currentGroupItem = FindGroupItem(itemsControl, otherGroups->GetAt(1));
            VERIFY_IS_NOT_NULL(currentGroupItem);
            *itemsChangedCount = 0;
            groups->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, *itemsChangedCount);
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(GetGroupItems(itemsControl).size()));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(currentGroupItem, FindGroupItem(itemsControl, otherGroups->GetAt(1))));
            VERIFY_ARE_EQUAL(1u, CountTextBlocks(itemsControl, L"y2"));
            currentGroupItem = nullptr;
        });
    }

    void GroupedItemsSourceIntegrationTests::GroupedGeneratorApisAcrossBlocksAndRecycling()
    {
        TestCleanupWrapper cleanup;

        // An empty group followed by groups g1..g20 holding "gk" (the flat index of "gk" is k - 1); g20 also holds
        // "g20b" so that there are at least as many items as groups (see GroupStyleAndSourceChangesRefreshGenerator).
        auto groups = ref new ObjectVector();
        groups->Append(MakeGroup({}));
        for (int i = 1; i <= 20; ++i)
        {
            auto group = ref new ObjectVector();
            group->Append(ref new Platform::String((L"g" + std::to_wstring(i)).c_str()));
            groups->Append(group);
        }
        safe_cast<ObjectVector^>(groups->GetAt(20))->Append(ref new Platform::String(L"g20b"));

        auto root = LoadGroupedContent(
            L"<StackPanel " XAML_NAMESPACES L">"
            L"  <StackPanel.Resources>"
            L"    <CollectionViewSource x:Name='cvs'/>"
            L"    <CollectionViewSource x:Name='emptyCvs'/>"
            L"  </StackPanel.Resources>"
            L"  <ItemsControl x:Name='itemsControl' ItemsSource='{Binding Source={StaticResource cvs}}'>"
            L"    <ItemsControl.GroupStyle><GroupStyle HidesIfEmpty='True'/></ItemsControl.GroupStyle>"
            L"  </ItemsControl>"
            L"  <ItemsControl x:Name='emptyItemsControl' ItemsSource='{Binding Source={StaticResource emptyCvs}}'>"
            L"    <ItemsControl.GroupStyle><GroupStyle/></ItemsControl.GroupStyle>"
            L"  </ItemsControl>"
            L"</StackPanel>",
            { { L"cvs", groups }, { L"emptyCvs", ref new ObjectVector() } });

        xaml_controls::ItemsControl^ itemsControl = nullptr;
        xaml_controls::GroupItem^ emptyGroupItem = nullptr;
        xaml_controls::GroupItem^ firstItemGroupItem = nullptr;
        RunOnUIThread([&]()
        {
            itemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"itemsControl"));
            auto generator = itemsControl->ItemContainerGenerator;
            VERIFY_ARE_EQUAL(21u, static_cast<unsigned int>(GetGroupItems(itemsControl).size()));
            emptyGroupItem = FindGroupItem(itemsControl, groups->GetAt(0));
            firstItemGroupItem = FindGroupItem(itemsControl, groups->GetAt(1));
            VerifyVisibility(xaml::Visibility::Collapsed, emptyGroupItem);
            VerifyVisibility(xaml::Visibility::Visible, firstItemGroupItem);
            if (emptyGroupItem == nullptr || firstItemGroupItem == nullptr)
            {
                return;
            }

            // Flat item indexes span all groups.
            auto container18 = generator->ContainerFromIndex(18);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"g19"), ItemText(container18));
            VERIFY_ARE_EQUAL(18, generator->IndexFromContainer(container18));
            VERIFY_ARE_EQUAL(Platform::StringReference(L"g1"), ItemText(generator->ContainerFromIndex(0)));

            // Recycle the GroupItems of the empty group and of g1 (level-0 positions are group indexes).
            xaml_primitives::GeneratorPosition position = generator->GeneratorPositionFromIndex(0);
            VERIFY_ARE_EQUAL(0, position.Index);
            VERIFY_ARE_EQUAL(0, position.Offset);
            generator->Recycle(position, 2);

            position = generator->GeneratorPositionFromIndex(1);
            VERIFY_ARE_EQUAL(-1, position.Index);
            VERIFY_ARE_EQUAL(2, position.Offset);
            position = generator->GeneratorPositionFromIndex(2);
            VERIFY_ARE_EQUAL(0, position.Index);
            VERIFY_ARE_EQUAL(0, position.Offset);

            // The unrealized groups still count towards flat indexes.
            auto container5 = generator->ContainerFromItem(safe_cast<ObjectVector^>(groups->GetAt(5))->GetAt(0));
            VERIFY_ARE_EQUAL(Platform::StringReference(L"g5"), ItemText(container5));
            VERIFY_ARE_EQUAL(4, generator->IndexFromContainer(container5));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(container18, generator->ContainerFromIndex(18)));

            // Regenerating the two groups reuses the recycled GroupItems in order.
            generator->StartAt(generator->GeneratorPositionFromIndex(0), xaml_primitives::GeneratorDirection::Forward, true);
            auto stopGeneration = wil::scope_exit([generator]() { try { generator->Stop(); } catch (...) {} });
            bool isNewlyRealized = true;
            auto regenerated0 = generator->GenerateNext(&isNewlyRealized);
            VERIFY_IS_FALSE(isNewlyRealized);
            isNewlyRealized = true;
            auto regenerated1 = generator->GenerateNext(&isNewlyRealized);
            VERIFY_IS_FALSE(isNewlyRealized);
            stopGeneration.release();
            generator->Stop();
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(emptyGroupItem, regenerated0));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(firstItemGroupItem, regenerated1));
            generator->PrepareItemContainer(regenerated0);
            generator->PrepareItemContainer(regenerated1);

            VERIFY_IS_TRUE(ControlHelper::AreSameObject(groups->GetAt(0), emptyGroupItem->Content));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(groups->GetAt(1), firstItemGroupItem->Content));
            VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, emptyGroupItem->Visibility);
            VERIFY_ARE_EQUAL(xaml::Visibility::Visible, firstItemGroupItem->Visibility);
            auto group = dynamic_cast<xaml_data::ICollectionViewGroup^>(generator->ItemFromContainer(emptyGroupItem));
            VERIFY_IS_NOT_NULL(group);
            if (group != nullptr)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(groups->GetAt(0), group->Group));
            }
            position = generator->GeneratorPositionFromIndex(0);
            VERIFY_ARE_EQUAL(0, position.Index);
            VERIFY_ARE_EQUAL(0, position.Offset);

            // A grouped source without groups has no containers.
            auto emptyItemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"emptyItemsControl"));
            VERIFY_ARE_EQUAL(0u, emptyItemsControl->Items->Size);
            VERIFY_IS_NULL(emptyItemsControl->ItemContainerGenerator->ContainerFromIndex(0));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(21u, static_cast<unsigned int>(GetGroupItems(itemsControl).size()));
            VERIFY_IS_NOT_NULL(emptyGroupItem);
            VERIFY_IS_NOT_NULL(firstItemGroupItem);
            if (emptyGroupItem == nullptr || firstItemGroupItem == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, emptyGroupItem->Visibility);
            VERIFY_ARE_EQUAL(1u, CountTextBlocks(firstItemGroupItem, L"g1"));
            // After regeneration flat index 0 still maps to a container for "g1".
            VERIFY_ARE_EQUAL(Platform::StringReference(L"g1"), ItemText(itemsControl->ItemContainerGenerator->ContainerFromIndex(0)));
        });
    }

    void GroupedItemsSourceIntegrationTests::CollectionViewSourceViewsEnumerateSource()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        });
        TestServices::WindowHelper->WaitForIdle();

        // 'groupedView' is used off the UI thread below; release it on the UI thread on every path.
        xaml_data::ICollectionView^ groupedView = nullptr;
        auto releaseView = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { groupedView = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            auto toStrings = [](wfc::IIterable<Platform::Object^>^ iterable)
            {
                std::vector<std::wstring> result;
                auto it = iterable->First();
                VERIFY_IS_NOT_NULL(it);
                for (; it != nullptr && it->HasCurrent; it->MoveNext())
                {
                    result.push_back(safe_cast<Platform::String^>(it->Current)->Data());
                }
                return result;
            };

            auto lastGroup = MakeGroup({ L"c1", L"c2" });
            auto groups = ref new ObjectVector();
            groups->Append(MakeGroup({ L"a1", L"a2" }));
            groups->Append(MakeGroup({}));
            groups->Append(lastGroup);
            auto groupedSource = ref new xaml_data::CollectionViewSource();
            groupedSource->Source = groups;
            groupedSource->IsSourceGrouped = true;
            groupedView = groupedSource->View;
            const std::vector<std::wstring> flattened = { L"a1", L"a2", L"c1", L"c2" };

            auto groupedReadOnly = groupedView->GetView();
            VERIFY_IS_NOT_NULL(groupedReadOnly);
            if (groupedReadOnly == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(4u, groupedReadOnly->Size);
            VERIFY_IS_TRUE(flattened == toStrings(groupedReadOnly));
            VERIFY_IS_TRUE(flattened == toStrings(groupedView));
            unsigned int index = 0;
            VERIFY_IS_TRUE(groupedView->IndexOf(lastGroup->GetAt(1), &index));
            VERIFY_ARE_EQUAL(3u, index);
            VERIFY_IS_FALSE(groupedView->IndexOf(ref new Platform::String(L"missing"), &index));

            // The view of a grouped source follows later changes of the groups.
            lastGroup->Append(ref new Platform::String(L"c3"));
            groupedReadOnly = groupedView->GetView();
            VERIFY_IS_NOT_NULL(groupedReadOnly);
            if (groupedReadOnly == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(5u, groupedReadOnly->Size);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"c3"), safe_cast<Platform::String^>(groupedReadOnly->GetAt(4)));

            auto items = ref new ObjectVector();
            for (auto item : { L"v0", L"v1", L"v2" })
            {
                items->Append(ref new Platform::String(item));
            }
            auto readOnlyItems = items->GetView();
            auto flatSource = ref new xaml_data::CollectionViewSource();
            flatSource->Source = readOnlyItems;
            auto flatView = flatSource->View;

            const std::vector<std::wstring> flatItems = { L"v0", L"v1", L"v2" };
            auto flatReadOnly = flatView->GetView();
            VERIFY_IS_NOT_NULL(flatReadOnly);
            if (flatReadOnly == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(3u, flatReadOnly->Size);
            VERIFY_IS_TRUE(flatItems == toStrings(flatReadOnly));
            VERIFY_ARE_EQUAL(3u, flatView->Size);
            VERIFY_IS_TRUE(flatItems == toStrings(flatView));
            VERIFY_IS_TRUE(flatView->IndexOf(readOnlyItems->GetAt(2), &index));
            VERIFY_ARE_EQUAL(2u, index);
            VERIFY_IS_FALSE(flatView->IndexOf(ref new Platform::String(L"missing"), &index));
        });

        // The test body does not run on the UI thread; the view rejects calls from other threads.
        VERIFY_IS_NOT_NULL(groupedView);
        if (groupedView != nullptr)
        {
            DisableErrorReportingScopeGuard disableErrors;
            VERIFY_THROWS_SPECIFIC_WINRT((void)groupedView->GetView(), Platform::Exception^,
                [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
        }
    }

    void GroupedItemsSourceIntegrationTests::GroupedKeepLastItemInViewScrollsToLastElement()
    {
        TestCleanupWrapper cleanup;

        // Five groups of five items each, optionally followed by an empty group.
        auto makeGroups = [](bool endWithEmptyGroup)
        {
            auto groups = ref new ObjectVector();
            for (int g = 0; g < 5; ++g)
            {
                auto group = ref new ObjectVector();
                for (int i = 0; i < 5; ++i)
                {
                    group->Append(ref new Platform::String((L"item" + std::to_wstring(g) + L"_" + std::to_wstring(i)).c_str()));
                }
                groups->Append(group);
            }
            if (endWithEmptyGroup)
            {
                groups->Append(ref new ObjectVector());
            }
            return groups;
        };

        auto root = LoadGroupedContent(
            L"<Grid " XAML_NAMESPACES L">"
            L"  <Grid.Resources><CollectionViewSource x:Name='cvs'/></Grid.Resources>"
            L"  <ListView x:Name='listView' Width='200' Height='200' VerticalAlignment='Top' ItemsSource='{Binding Source={StaticResource cvs}}'>"
            L"    <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel ItemsUpdatingScrollMode='KeepLastItemInView'/></ItemsPanelTemplate></ListView.ItemsPanel>"
            L"    <ListView.GroupStyle>"
            L"      <GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='header' Height='40'/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle>"
            L"    </ListView.GroupStyle>"
            L"  </ListView>"
            L"</Grid>",
            { { L"cvs", makeGroups(false) } });

        xaml_controls::ListView^ listView = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        auto verifyScrolledToEnd = [&]()
        {
            LOG_OUTPUT(L"VerticalOffset=%f ScrollableHeight=%f", scrollViewer->VerticalOffset, scrollViewer->ScrollableHeight);
            VERIFY_IS_TRUE(scrollViewer->ScrollableHeight > 0);
            VERIFY_IS_TRUE(std::abs(scrollViewer->ScrollableHeight - scrollViewer->VerticalOffset) < 1.0);
        };

        RunOnUIThread([&]()
        {
            listView = safe_cast<xaml_controls::ListView^>(root->FindName(L"listView"));
            scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(listView);
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (scrollViewer == nullptr)
            {
                return;
            }
            verifyScrolledToEnd();
            VERIFY_IS_NOT_NULL(listView->ContainerFromIndex(24));

            LOG_OUTPUT(L"Switching to a grouped source whose last group is empty.");
            auto otherSource = ref new xaml_data::CollectionViewSource();
            otherSource->Source = makeGroups(true);
            otherSource->IsSourceGrouped = true;
            listView->ItemsSource = otherSource->View;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (scrollViewer == nullptr)
            {
                return;
            }
            verifyScrolledToEnd();
            VERIFY_IS_NOT_NULL(listView->ContainerFromIndex(24));
        });
    }

} } } } } }
