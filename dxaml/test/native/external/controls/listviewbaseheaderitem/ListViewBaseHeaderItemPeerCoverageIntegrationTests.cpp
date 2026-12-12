// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ListViewBaseHeaderItemPeerCoverageIntegrationTests.h"

#include <collection.h>
#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

#undef GetClassName // Conflicts with the automation peer method of the same name.

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using xaml_automation_peers::FrameworkElementAutomationPeer;
using xaml_automation_peers::PatternInterface;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseHeaderItem {

    // An app peer derived from the unsealed base header peer that overrides nothing.
    ref class AppHeaderItemPeer sealed : public xaml_automation_peers::ListViewBaseHeaderItemAutomationPeer
    {
    internal:
        AppHeaderItemPeer(xaml_controls::ListViewBaseHeaderItem^ owner) : ListViewBaseHeaderItemAutomationPeer(owner) {}
    };

    namespace
    {
        std::wstring ItemName(int group, int item)
        {
            return L"g" + std::to_wstring(group) + L"i" + std::to_wstring(item);
        }

        // A grouped ListView (3 groups of 4 string items "g<group>i<item>", text headers); all items are realized.
        xaml_controls::ListView^ LoadGroupedList()
        {
            xaml_controls::ListView^ list = nullptr;
            RunOnUIThread([&]()
            {
                list = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(
                    L"<ListView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='300' Height='400'>"
                    L"<ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                    L"<ListView.GroupStyle><GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='Header'/></DataTemplate>"
                    L"</GroupStyle.HeaderTemplate></GroupStyle></ListView.GroupStyle></ListView>"));
                auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int g = 0; g < 3; ++g)
                {
                    auto group = ref new Platform::Collections::Vector<Platform::Object^>();
                    for (int i = 0; i < 4; ++i)
                    {
                        group->Append(ref new Platform::String(ItemName(g, i).c_str()));
                    }
                    groups->Append(group);
                }
                auto cvs = ref new xaml_data::CollectionViewSource();
                cvs->IsSourceGrouped = true;
                cvs->Source = groups;
                list->ItemsSource = cvs->View;
                TestServices::WindowHelper->WindowContent = list;
            });
            TestServices::WindowHelper->WaitForIdle();
            return list;
        }

        // Must run on the UI thread: the header container of the second group (flat items 4..7).
        xaml_controls::ListViewBaseHeaderItem^ SecondGroupHeader(xaml_controls::ListView^ list)
        {
            auto item = list->ContainerFromIndex(4);
            return item ? dynamic_cast<xaml_controls::ListViewBaseHeaderItem^>(list->GroupHeaderContainerFromItemContainer(item)) : nullptr;
        }
    }

    bool ListViewBaseHeaderItemPeerCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ListViewBaseHeaderItemPeerCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ListViewBaseHeaderItemPeerCoverageIntegrationTests::AppDerivedHeaderItemPeerUsesBaseBehavior()
    {
        TestCleanupWrapper cleanup;
        auto list = LoadGroupedList();
        VERIFY_IS_NOT_NULL(list);
        if (!list)
        {
            return;
        }

        bool headerFound = false, ownerKept = false, selectionNull = false, invokeNull = false, builtInSelectionNull = false;
        bool loneOwnerKept = false, nullOwnerThrew = false;
        std::wstring className, loneClassName;
        auto controlType = xaml_automation_peers::AutomationControlType::Custom;
        int position = 0, size = 0, level = 0;
        unsigned int loneChildren = 99;
        wf::Rect appBounds = {}, builtInBounds = {};
        RunOnUIThread([&]()
        {
            auto header = SecondGroupHeader(list);
            auto builtIn = header ? FrameworkElementAutomationPeer::CreatePeerForElement(header) : nullptr;
            headerFound = builtIn != nullptr;
            if (!builtIn)
            {
                return;
            }
            auto peer = ref new AppHeaderItemPeer(header);
            ownerKept = ControlHelper::AreSameObject(peer->Owner, header);
            className = peer->GetClassName()->Data();
            controlType = peer->GetAutomationControlType();
            position = peer->GetPositionInSet();
            size = peer->GetSizeOfSet();
            level = peer->GetLevel();
            appBounds = peer->GetBoundingRectangle();
            builtInBounds = builtIn->GetBoundingRectangle();
            selectionNull = peer->GetPattern(PatternInterface::Selection) == nullptr;
            invokeNull = peer->GetPattern(PatternInterface::Invoke) == nullptr;
            builtInSelectionNull = builtIn->GetPattern(PatternInterface::Selection) == nullptr;

            // A header that belongs to no list.
            auto lone = ref new xaml_controls::ListViewHeaderItem();
            auto lonePeer = ref new AppHeaderItemPeer(lone);
            loneOwnerKept = ControlHelper::AreSameObject(lonePeer->Owner, lone);
            loneClassName = lonePeer->GetClassName()->Data();
            auto loneChildPeers = lonePeer->GetChildren();
            loneChildren = loneChildPeers ? loneChildPeers->Size : 0;
            try
            {
                auto invalid = ref new AppHeaderItemPeer(nullptr);
                (void)invalid;
            }
            catch (Platform::Exception^)
            {
                nullOwnerThrew = true;
            }
        });

        VERIFY_IS_TRUE(headerFound);
        VERIFY_IS_TRUE(ownerKept);
        VERIFY_ARE_EQUAL(std::wstring(L"ListViewBaseHeaderItem"), className);
        VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Group, controlType);
        // Second of three group headers, first level.
        VERIFY_ARE_EQUAL(2, position);
        VERIFY_ARE_EQUAL(3, size);
        VERIFY_ARE_EQUAL(1, level);
        LOG_OUTPUT(L"Bounds: app (%.1f,%.1f %.1fx%.1f), built-in (%.1f,%.1f %.1fx%.1f)", appBounds.X, appBounds.Y, appBounds.Width, appBounds.Height,
            builtInBounds.X, builtInBounds.Y, builtInBounds.Width, builtInBounds.Height);
        VERIFY_IS_GREATER_THAN(appBounds.Width, 0.0f);
        VERIFY_IS_GREATER_THAN(appBounds.Height, 0.0f);
        VERIFY_IS_TRUE(builtInBounds.X == appBounds.X && builtInBounds.Y == appBounds.Y && builtInBounds.Width == appBounds.Width && builtInBounds.Height == appBounds.Height);
        VERIFY_IS_TRUE(selectionNull);
        VERIFY_IS_TRUE(builtInSelectionNull);
        // Invoke is only offered in a SemanticZoom's zoomed-in view.
        VERIFY_IS_TRUE(invokeNull);
        VERIFY_IS_TRUE(loneOwnerKept);
        VERIFY_ARE_EQUAL(std::wstring(L"ListViewBaseHeaderItem"), loneClassName);
        VERIFY_ARE_EQUAL(0u, loneChildren);
        VERIFY_IS_TRUE(nullOwnerThrew);
    }

    void ListViewBaseHeaderItemPeerCoverageIntegrationTests::HeaderPeerChildrenRequestedBeforeListPeerCreatesItemPeers()
    {
        TestCleanupWrapper cleanup;
        auto list = LoadGroupedList();
        VERIFY_IS_NOT_NULL(list);
        if (!list)
        {
            return;
        }

        std::vector<std::wstring> classes, names;
        bool headerInListChildren = false, samePeers = true;
        unsigned int secondCount = 0;
        RunOnUIThread([&]()
        {
            auto header = SecondGroupHeader(list);
            auto headerPeer = header ? FrameworkElementAutomationPeer::CreatePeerForElement(header) : nullptr;
            if (!headerPeer)
            {
                return;
            }
            // No list-peer children query has run yet, so the header peer creates the group's item peers itself.
            auto first = headerPeer->GetChildren();
            if (!first)
            {
                return;
            }
            for (unsigned int i = 0; i < first->Size; ++i)
            {
                auto child = first->GetAt(i);
                classes.push_back(child->GetClassName()->Data());
                names.push_back(child->GetName()->Data());
            }

            auto listPeer = FrameworkElementAutomationPeer::CreatePeerForElement(list);
            auto listChildren = listPeer ? listPeer->GetChildren() : nullptr;
            for (unsigned int i = 0; listChildren && i < listChildren->Size; ++i)
            {
                headerInListChildren = headerInListChildren || ControlHelper::AreSameObject(listChildren->GetAt(i), headerPeer);
            }

            auto second = headerPeer->GetChildren();
            secondCount = second ? second->Size : 0;
            for (unsigned int i = 0; i < first->Size && i < secondCount; ++i)
            {
                samePeers = samePeers && ControlHelper::AreSameObject(first->GetAt(i), second->GetAt(i));
            }
        });

        // The header's own content (its TextBlock), then the four items of the second group in order.
        VERIFY_ARE_EQUAL(5u, static_cast<unsigned int>(classes.size()));
        if (classes.size() != 5)
        {
            return;
        }
        VERIFY_ARE_EQUAL(std::wstring(L"TextBlock"), classes[0]);
        VERIFY_ARE_EQUAL(std::wstring(L"Header"), names[0]);
        for (int i = 0; i < 4; ++i)
        {
            VERIFY_ARE_EQUAL(std::wstring(L"ListViewItem"), classes[i + 1]);
            VERIFY_ARE_EQUAL(ItemName(1, i), names[i + 1]);
        }
        VERIFY_IS_TRUE(headerInListChildren);
        VERIFY_ARE_EQUAL(5u, secondCount);
        VERIFY_IS_TRUE(samePeers);
    }

} } } } } }