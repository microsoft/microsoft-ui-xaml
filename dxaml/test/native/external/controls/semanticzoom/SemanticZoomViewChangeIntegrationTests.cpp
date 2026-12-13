// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SemanticZoomViewChangeIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <BackButtonHelper.h>
#include <AutomationClient\AutomationClientManager.h>
#include <AutomationClient\AutomationEventHandler.h>

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SemanticZoom {

    namespace
    {
        const std::chrono::milliseconds c_viewChangeTimeout(10000);

        // Shared with event handlers through a shared_ptr so that a late event never touches the test stack.
        struct ViewChangeLog
        {
            int started = 0;
            int completed = 0;
            bool startedFromZoomedIn = false;
            Platform::Object^ sourceItem = nullptr;
            Platform::Object^ destinationItem = nullptr;
            wf::Rect sourceBounds{};
            std::shared_ptr<Event> completedEvent = std::make_shared<Event>();
        };

        xaml_controls::SemanticZoomViewChangedEventHandler^ StartedHandler(std::shared_ptr<ViewChangeLog> log)
        {
            return ref new xaml_controls::SemanticZoomViewChangedEventHandler([log](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^ args)
            {
                ++log->started;
                log->startedFromZoomedIn = args->IsSourceZoomedInView;
                log->sourceItem = args->SourceItem ? args->SourceItem->Item : nullptr;
                log->sourceBounds = args->SourceItem ? args->SourceItem->Bounds : wf::Rect{};
                log->destinationItem = args->DestinationItem ? args->DestinationItem->Item : nullptr;
            });
        }

        xaml_controls::SemanticZoomViewChangedEventHandler^ CompletedHandler(std::shared_ptr<ViewChangeLog> log)
        {
            return ref new xaml_controls::SemanticZoomViewChangedEventHandler([log](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^)
            {
                ++log->completed;
                log->completedEvent->Set();
            });
        }

        void WaitForViewChange(std::shared_ptr<ViewChangeLog> log)
        {
            VERIFY_IS_TRUE(log->completedEvent->WaitForNoThrow(c_viewChangeTimeout));
            log->completedEvent->Reset();
            TestServices::WindowHelper->WaitForIdle();
        }


        // True when the object is a CollectionViewGroup for the given source group.
        bool IsGroupOf(Platform::Object^ object, Platform::Object^ sourceGroup)
        {
            auto group = dynamic_cast<xaml_data::ICollectionViewGroup^>(object);
            return group && ControlHelper::AreSameObject(group->Group, sourceGroup);
        }

        Platform::Collections::Vector<Platform::Object^>^ MakeGroups(std::initializer_list<std::initializer_list<const wchar_t*>> content)
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            for (const auto& items : content)
            {
                auto group = ref new Platform::Collections::Vector<Platform::Object^>();
                for (auto item : items)
                {
                    group->Append(ref new Platform::String(item));
                }
                groups->Append(group);
            }
            return groups;
        }

        struct Scene
        {
            xaml::FrameworkElement^ root = nullptr;
            xaml_controls::SemanticZoom^ semanticZoom = nullptr;
            xaml_controls::ListView^ zoomedIn = nullptr;
            xaml_controls::ListView^ zoomedOut = nullptr;
        };

        // A grouped zoomed-in ListView (40px items under 20px group headers) and a zoomed-out ListView over its
        // groups. With noScrollViewer the zoomed-in ListView has no ScrollViewer, so nothing inside it consumes the
        // mouse wheel; the SemanticZoom ScrollViewer is then made zoomable so Ctrl+wheel switches views.
        Scene LoadGroupedScene(Platform::Collections::Vector<Platform::Object^>^ groups, const wchar_t* itemsPanel, const wchar_t* groupPanel, bool noScrollViewer)
        {
            Scene scene;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 500));
            const std::wstring markup = std::wstring(
                L"<Grid " XAML_NAMESPACES L" Width='400' Height='500' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
                L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
                L"  <SemanticZoom x:Name='sezo' Width='300' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"    <SemanticZoom.ZoomedInView>"
                L"      <ListView x:Name='zoomedIn' ItemsSource='{Binding Source={StaticResource cvs}}' SelectionMode='None'>")
                + (noScrollViewer ? L"<ListView.Template><ControlTemplate TargetType='ListView'><Border Background='Transparent'><ItemsPresenter/></Border></ControlTemplate></ListView.Template>" : L"")
                + L"        <ListView.ItemsPanel><ItemsPanelTemplate>" + itemsPanel + L"</ItemsPanelTemplate></ListView.ItemsPanel>"
                L"        <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
                L"          <Setter Property='Width' Value='200'/><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/><Setter Property='Padding' Value='0'/>"
                L"        </Style></ListView.ItemContainerStyle>"
                L"        <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"        <ListView.GroupStyle><GroupStyle HidesIfEmpty='False'>"
                L"          <GroupStyle.HeaderTemplate><DataTemplate><Border Height='20' Width='200' Background='Transparent'/></DataTemplate></GroupStyle.HeaderTemplate>"
                L"          <GroupStyle.Panel><ItemsPanelTemplate>" + groupPanel + L"</ItemsPanelTemplate></GroupStyle.Panel>"
                L"        </GroupStyle></ListView.GroupStyle>"
                L"      </ListView>"
                L"    </SemanticZoom.ZoomedInView>"
                L"    <SemanticZoom.ZoomedOutView><ListView x:Name='zoomedOut'/></SemanticZoom.ZoomedOutView>"
                L"  </SemanticZoom>"
                L"</Grid>";

            RunOnUIThread([&]()
            {
                try
                {
                    scene.root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                    auto cvs = safe_cast<xaml_data::CollectionViewSource^>(scene.root->FindName(L"cvs"));
                    cvs->Source = groups;
                    scene.semanticZoom = safe_cast<xaml_controls::SemanticZoom^>(scene.root->FindName(L"sezo"));
                    scene.zoomedIn = safe_cast<xaml_controls::ListView^>(scene.root->FindName(L"zoomedIn"));
                    scene.zoomedOut = safe_cast<xaml_controls::ListView^>(scene.root->FindName(L"zoomedOut"));
                    scene.zoomedOut->ItemsSource = cvs->View->CollectionGroups;
                    loadedRegistration.Attach(scene.root, [loadedEvent]() { loadedEvent->Set(); });
                    TestServices::WindowHelper->WindowContent = scene.root;
                }
                catch (Platform::Exception^ e)
                {
                    // A load failure must fail the test (the Loaded wait times out), not escape the UI-thread callback.
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                }
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            if (noScrollViewer)
            {
                RunOnUIThread([&]()
                {
                    // Mouse zooming requires a zoomable ScrollViewer in the SemanticZoom template.
                    auto templateRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(scene.semanticZoom, 0));
                    auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(templateRoot->FindName(L"ScrollViewer"));
                    VERIFY_IS_NOT_NULL(scrollViewer);
                    if (scrollViewer)
                    {
                        scrollViewer->ZoomMode = xaml_controls::ZoomMode::Enabled;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            return scene;
        }

        // Ctrl+wheel (zoom out) at the center of the element; Ctrl is released even if injection fails.
        // The wheel input is delivered asynchronously and SemanticZoom reads the live Ctrl state when it handles it,
        // so Ctrl stays down until the input has been processed.
        void CtrlWheelZoomOut(xaml::FrameworkElement^ target)
        {
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
            auto releaseControl = wil::scope_exit([]()
            {
                try
                {
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release the Ctrl key.");
                }
            });
            TestServices::InputHelper->ScrollMouseWheel(target, -1);
            TestServices::WindowHelper->WaitForIdle();
        }

        // Must run on the UI thread. The group header container (GroupItem or ListViewHeaderItem) showing the group.
        xaml::FrameworkElement^ FindGroupHeader(xaml_controls::ListView^ list, Platform::Object^ sourceGroup)
        {
            auto candidates = ref new Platform::Collections::Vector<xaml::FrameworkElement^>();
            TreeHelper::GetVisualChildrenByType<xaml::FrameworkElement>(list, candidates);
            for (xaml::FrameworkElement^ element : candidates)
            {
                if (dynamic_cast<xaml_controls::GroupItem^>(element) || dynamic_cast<xaml_controls::ListViewHeaderItem^>(element))
                {
                    auto content = safe_cast<xaml_controls::ContentControl^>(element)->Content;
                    if (ControlHelper::AreSameObject(content, sourceGroup) || IsGroupOf(content, sourceGroup) || IsGroupOf(element->DataContext, sourceGroup) || ControlHelper::AreSameObject(element->DataContext, sourceGroup))
                    {
                        return element;
                    }
                }
            }
            return nullptr;
        }

        // Plain SemanticZoom with string lists in both views.
        Scene LoadPlainScene(const wchar_t* semanticZoomAttributes = L"")
        {
            Scene scene;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 500));
            const std::wstring markup = std::wstring(
                L"<Grid " XAML_NAMESPACES L" Width='400' Height='500' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <SemanticZoom x:Name='sezo' Width='300' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top' ") + semanticZoomAttributes + L">"
                L"    <SemanticZoom.ZoomedInView><ListView x:Name='zoomedIn'><x:String>i0</x:String><x:String>i1</x:String><x:String>i2</x:String></ListView></SemanticZoom.ZoomedInView>"
                L"    <SemanticZoom.ZoomedOutView><ListView x:Name='zoomedOut'><x:String>o0</x:String><x:String>o1</x:String></ListView></SemanticZoom.ZoomedOutView>"
                L"  </SemanticZoom>"
                L"</Grid>";
            RunOnUIThread([&]()
            {
                try
                {
                    scene.root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                    scene.semanticZoom = safe_cast<xaml_controls::SemanticZoom^>(scene.root->FindName(L"sezo"));
                    scene.zoomedIn = safe_cast<xaml_controls::ListView^>(scene.root->FindName(L"zoomedIn"));
                    scene.zoomedOut = safe_cast<xaml_controls::ListView^>(scene.root->FindName(L"zoomedOut"));
                    loadedRegistration.Attach(scene.root, [loadedEvent]() { loadedEvent->Set(); });
                    TestServices::WindowHelper->WindowContent = scene.root;
                }
                catch (Platform::Exception^ e)
                {
                    // A load failure must fail the test (the Loaded wait times out), not escape the UI-thread callback.
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                }
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return scene;
        }

        // Must run on the UI thread.
        xaml::UIElement^ GetPeerOwner(xaml_automation_peers::AutomationPeer^ peer)
        {
            auto elementPeer = dynamic_cast<xaml_automation_peers::FrameworkElementAutomationPeer^>(peer);
            return elementPeer ? elementPeer->Owner : nullptr;
        }
    }

    bool SemanticZoomViewChangeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SemanticZoomViewChangeIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SemanticZoomViewChangeIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    namespace
    {
        // Ctrl+wheel (zoom out) over one element of a freshly loaded grouped scene; verifies the reported items.
        // itemIndex is the container to hover, or -1 to hover the header of group 'groupIndex'; a null
        // expectedItem means the source item is the group itself.
        void VerifyCtrlWheelSourceAndDestination(
            Platform::Collections::Vector<Platform::Object^>^ groups, const wchar_t* itemsPanel, const wchar_t* groupPanel,
            int itemIndex, unsigned int groupIndex, const wchar_t* expectedItem)
        {
            auto log = std::make_shared<ViewChangeLog>();
            auto started = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
            auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
            auto scene = LoadGroupedScene(groups, itemsPanel, groupPanel, true);
            xaml::FrameworkElement^ target = nullptr;
            wf::Rect expectedBounds{};
            RunOnUIThread([&]()
            {
                // The requested items panel is in use (markup "<Name .../>" -> Microsoft.UI.Xaml.Controls.Name).
                const std::wstring panelMarkup(itemsPanel);
                const std::wstring panelName = panelMarkup.substr(1, panelMarkup.find_first_of(L" /") - 1);
                auto panel = scene.zoomedIn->ItemsPanelRoot;
                VERIFY_IS_NOT_NULL(panel);
                if (panel)
                {
                    VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Controls.") + panelName, std::wstring(panel->GetType()->FullName->Data()));
                }
                if (itemIndex >= 0 && expectedItem)
                {
                    // The hovered container shows the expected item.
                    VERIFY_ARE_EQUAL(Platform::StringReference(expectedItem), dynamic_cast<Platform::String^>(scene.zoomedIn->Items->GetAt(itemIndex)));
                }
                started.Attach(scene.semanticZoom, StartedHandler(log));
                completed.Attach(scene.semanticZoom, CompletedHandler(log));
                target = itemIndex >= 0
                    ? dynamic_cast<xaml::FrameworkElement^>(scene.zoomedIn->ContainerFromIndex(itemIndex))
                    : FindGroupHeader(scene.zoomedIn, groups->GetAt(groupIndex));
                VERIFY_IS_NOT_NULL(target);
                if (target && itemIndex >= 0)
                {
                    // The hovered container's box in the zoomed-in ListView, for the reported source bounds.
                    const auto origin = target->TransformToVisual(scene.zoomedIn)->TransformPoint(wf::Point(0, 0));
                    expectedBounds = wf::Rect(origin.X, origin.Y, static_cast<float>(target->ActualWidth), static_cast<float>(target->ActualHeight));
                }
            });
            if (!target)
            {
                return;
            }
            CtrlWheelZoomOut(target);
            WaitForViewChange(log);

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, log->started);
                VERIFY_ARE_EQUAL(1, log->completed);
                VERIFY_IS_TRUE(log->startedFromZoomedIn);
                VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
                if (expectedItem)
                {
                    auto sourceText = dynamic_cast<Platform::String^>(log->sourceItem);
                    LOG_OUTPUT(L"Source item: %s", sourceText ? sourceText->Data() : L"<not a string>");
                    VERIFY_ARE_EQUAL(Platform::StringReference(expectedItem), sourceText);
                    if (itemIndex >= 0)
                    {
                        // The source bounds are the hovered (non-square, 200x40) container in ListView coordinates.
                        const auto& b = log->sourceBounds;
                        LOG_OUTPUT(L"Source bounds (%f, %f, %f, %f), container (%f, %f, %f, %f)", b.X, b.Y, b.Width, b.Height,
                            expectedBounds.X, expectedBounds.Y, expectedBounds.Width, expectedBounds.Height);
                        VERIFY_ARE_EQUAL(200.0f, expectedBounds.Width);
                        VERIFY_ARE_EQUAL(40.0f, expectedBounds.Height);
                        VERIFY_IS_LESS_THAN(std::abs(b.Width - expectedBounds.Width), 0.5f);
                        VERIFY_IS_LESS_THAN(std::abs(b.Height - expectedBounds.Height), 0.5f);
                        VERIFY_IS_LESS_THAN(std::abs(b.X - expectedBounds.X), 0.5f);
                        VERIFY_IS_LESS_THAN(std::abs(b.Y - expectedBounds.Y), 0.5f);
                    }
                }
                else
                {
                    VERIFY_IS_TRUE(IsGroupOf(log->sourceItem, groups->GetAt(groupIndex)));
                }
                VERIFY_IS_TRUE(IsGroupOf(log->destinationItem, groups->GetAt(groupIndex)));
            });
        }
    }

    void SemanticZoomViewChangeIntegrationTests::CtrlWheelOverVariableSizedWrapGridGroupItemReportsItem()
    {
        TestCleanupWrapper cleanup;
        VerifyCtrlWheelSourceAndDestination(MakeGroups({ { L"a0" }, { L"b0", L"b1" }, { L"c0", L"c1" } }),
            L"<StackPanel/>", L"<VariableSizedWrapGrid Orientation='Vertical'/>", 2, 1, L"b1");
    }

    void SemanticZoomViewChangeIntegrationTests::CtrlWheelOverEmptyGroupHeaderReportsGroup()
    {
        TestCleanupWrapper cleanup;
        VerifyCtrlWheelSourceAndDestination(MakeGroups({ { L"a0" }, {}, { L"c0" } }),
            L"<StackPanel/>", L"<StackPanel/>", -1, 1, nullptr);
    }

    void SemanticZoomViewChangeIntegrationTests::CtrlWheelOverFirstItemOfVariableSizedWrapGridGroupReportsItem()
    {
        TestCleanupWrapper cleanup;
        // b0 is collection index 1 and the first of three 200x40 items stacked in its group's VariableSizedWrapGrid.
        VerifyCtrlWheelSourceAndDestination(MakeGroups({ { L"a0" }, { L"b0", L"b1", L"b2" }, { L"c0", L"c1" } }),
            L"<StackPanel/>", L"<VariableSizedWrapGrid Orientation='Vertical'/>", 1, 1, L"b0");
    }

    void SemanticZoomViewChangeIntegrationTests::CtrlWheelOverLegacyGroupedListMiddleItemReportsItemAndGroup()
    {
        TestCleanupWrapper cleanup;
        // b1 is collection index 3, the middle item of group b.
        VerifyCtrlWheelSourceAndDestination(MakeGroups({ { L"a0", L"a1" }, { L"b0", L"b1", L"b2" }, { L"c0" } }),
            L"<StackPanel/>", L"<StackPanel/>", 3, 1, L"b1");
    }

    void SemanticZoomViewChangeIntegrationTests::CtrlWheelOverLegacyGroupedListLastItemOfGroupReportsItemAndGroup()
    {
        TestCleanupWrapper cleanup;
        // b2 is collection index 4, the last item of group b (next to group c's header).
        VerifyCtrlWheelSourceAndDestination(MakeGroups({ { L"a0", L"a1" }, { L"b0", L"b1", L"b2" }, { L"c0" } }),
            L"<StackPanel/>", L"<StackPanel/>", 4, 1, L"b2");
    }

    void SemanticZoomViewChangeIntegrationTests::HeaderEnterZoomsOutFromFirstItemAndItemEnterZoomsBackToGroup()
    {
        TestCleanupWrapper cleanup;
        // Groups 1 and 3 are empty.
        auto groups = MakeGroups({ { L"a0", L"a1" }, {}, { L"c0", L"c1" }, {} });
        auto scene = LoadGroupedScene(groups, L"<ItemsStackPanel AreStickyGroupHeadersEnabled='False'/>", L"<StackPanel/>", false);
        auto log = std::make_shared<ViewChangeLog>();
        auto started = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        xaml_controls::Control^ emptyGroupHeader = nullptr;
        xaml_automation_peers::AutomationPeer^ zoomedInPeer = nullptr;
        xaml_automation_peers::AutomationPeer^ zoomedOutPeer = nullptr;

        RunOnUIThread([&]()
        {
            started.Attach(scene.semanticZoom, StartedHandler(log));
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            emptyGroupHeader = dynamic_cast<xaml_controls::Control^>(FindGroupHeader(scene.zoomedIn, groups->GetAt(1)));
            VERIFY_IS_NOT_NULL(emptyGroupHeader);
            zoomedInPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.zoomedIn);
            zoomedOutPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.zoomedOut);
            VERIFY_IS_FALSE(zoomedInPeer->IsOffscreen());
            VERIFY_IS_TRUE(zoomedOutPeer->IsOffscreen());   // inactive view
        });
        if (!emptyGroupHeader)
        {
            return;
        }

        FocusTestHelper::EnsureFocus(emptyGroupHeader, xaml::FocusState::Keyboard, 3);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        WaitForViewChange(log);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->started);
            VERIFY_IS_TRUE(log->startedFromZoomedIn);
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            // The empty group has no item: the first item of the next non-empty group (index 2, after a0 and a1) is used.
            VERIFY_ARE_EQUAL(Platform::StringReference(L"c0"), dynamic_cast<Platform::String^>(log->sourceItem));
            VERIFY_IS_TRUE(IsGroupOf(log->destinationItem, groups->GetAt(2)));
            VERIFY_IS_TRUE(zoomedInPeer->IsOffscreen());
            VERIFY_IS_FALSE(zoomedOutPeer->IsOffscreen());
            VERIFY_ARE_EQUAL(4u, scene.zoomedOut->Items->Size);
        });

        // Zoom back in from the last (empty) group.
        xaml_controls::ListViewItem^ lastGroupTile = nullptr;
        RunOnUIThread([&]() { lastGroupTile = dynamic_cast<xaml_controls::ListViewItem^>(scene.zoomedOut->ContainerFromIndex(3)); });
        VERIFY_IS_NOT_NULL(lastGroupTile);
        if (!lastGroupTile)
        {
            return;
        }
        FocusTestHelper::EnsureFocus(lastGroupTile, xaml::FocusState::Keyboard, 3);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        WaitForViewChange(log);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->started);
            VERIFY_IS_FALSE(log->startedFromZoomedIn);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(IsGroupOf(log->sourceItem, groups->GetAt(3)));
            // The destination is the group object itself (not its CollectionViewGroup).
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(log->destinationItem, groups->GetAt(3)));
            // Group 3 and every later group are empty: focus goes to the first item of the nearest earlier non-empty group.
            auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(scene.root->XamlRoot));
            VERIFY_IS_NOT_NULL(focused);
            VERIFY_ARE_EQUAL(2, focused ? scene.zoomedIn->IndexFromContainer(focused) : -1);
            VERIFY_IS_FALSE(zoomedInPeer->IsOffscreen());
            VERIFY_IS_TRUE(zoomedOutPeer->IsOffscreen());
        });
    }

    void SemanticZoomViewChangeIntegrationTests::ZoomInToTrailingEmptyGroupFocusesFirstItemOfFirstGroup()
    {
        TestCleanupWrapper cleanup;
        // Only group 0 has items; groups 1 and 2 are empty.
        auto groups = MakeGroups({ { L"a0", L"a1" }, {}, {} });
        auto scene = LoadGroupedScene(groups, L"<ItemsStackPanel AreStickyGroupHeadersEnabled='False'/>", L"<StackPanel/>", false);
        auto log = std::make_shared<ViewChangeLog>();
        auto started = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        xaml_controls::ListViewItem^ secondItem = nullptr;
        RunOnUIThread([&]()
        {
            started.Attach(scene.semanticZoom, StartedHandler(log));
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            secondItem = dynamic_cast<xaml_controls::ListViewItem^>(scene.zoomedIn->ContainerFromIndex(1));
            VERIFY_IS_NOT_NULL(secondItem);
        });
        if (!secondItem)
        {
            return;
        }
        // The last focused item of the zoomed-in view is a1 (index 1): without a destination match the view would
        // return focus there, so focusing index 0 below can only come from the group search.
        FocusTestHelper::EnsureFocus(secondItem, xaml::FocusState::Keyboard, 3);
        RunOnUIThread([&]()
        {
            auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(scene.root->XamlRoot));
            VERIFY_ARE_EQUAL(1, focused ? scene.zoomedIn->IndexFromContainer(focused) : -1);
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);

        xaml_controls::ListViewItem^ lastGroupTile = nullptr;
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->started);
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_ARE_EQUAL(3u, scene.zoomedOut->Items->Size);
            lastGroupTile = dynamic_cast<xaml_controls::ListViewItem^>(scene.zoomedOut->ContainerFromIndex(2));
        });
        VERIFY_IS_NOT_NULL(lastGroupTile);
        if (!lastGroupTile)
        {
            return;
        }
        FocusTestHelper::EnsureFocus(lastGroupTile, xaml::FocusState::Keyboard, 3);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        WaitForViewChange(log);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->started);
            VERIFY_IS_FALSE(log->startedFromZoomedIn);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(log->destinationItem, groups->GetAt(2)));
            // Groups 2 and 1 are empty: the search goes back to group 0 and focuses its FIRST item (index 0), not the
            // previously focused a1.
            auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(scene.root->XamlRoot));
            VERIFY_IS_NOT_NULL(focused);
            VERIFY_ARE_EQUAL(0, focused ? scene.zoomedIn->IndexFromContainer(focused) : -1);
        });
    }

    void SemanticZoomViewChangeIntegrationTests::ResizeParentsAReplacedViewPeerToTheSemanticZoomPeer()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadPlainScene();
        xaml_automation_peers::AutomationPeer^ semanticZoomPeer = nullptr;
        xaml_controls::ListView^ newZoomedOut = nullptr;
        RunOnUIThread([&]()
        {
            semanticZoomPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.semanticZoom);
            VERIFY_IS_NOT_NULL(semanticZoomPeer);
            // A new zoomed-out view after the SemanticZoom peer exists.
            newZoomedOut = ref new xaml_controls::ListView();
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            items->Append(ref new Platform::String(L"z0"));
            newZoomedOut->ItemsSource = items;
            scene.semanticZoom->ZoomedOutView = newZoomedOut;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { scene.semanticZoom->Width = 260; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(260.0, scene.semanticZoom->ActualWidth);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            // After the resize both views' peers have the SemanticZoom peer as their parent, including the
            // inactive, newly assigned zoomed-out view.
            for (xaml::UIElement^ view : { static_cast<xaml::UIElement^>(newZoomedOut), static_cast<xaml::UIElement^>(scene.zoomedIn) })
            {
                auto viewPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(view);
                VERIFY_IS_NOT_NULL(viewPeer);
                if (viewPeer)
                {
                    auto parent = viewPeer->Navigate(xaml_automation_peers::AutomationNavigationDirection::Parent);
                    LOG_OUTPUT(L"Parent of the %s peer: %s", view == scene.zoomedIn ? L"zoomed-in" : L"new zoomed-out",
                        parent ? parent->GetType()->FullName->Data() : L"<null>");
                    VERIFY_IS_TRUE(ControlHelper::AreSameObject(semanticZoomPeer, parent));
                }
            }
        });
    }

    void SemanticZoomViewChangeIntegrationTests::AutomationPeerTogglePatternSwitchesViews()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadPlainScene();
        auto log = std::make_shared<ViewChangeLog>();
        auto started = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        Microsoft::UI::Xaml::Automation::Provider::IToggleProvider^ toggle = nullptr;

        RunOnUIThread([&]()
        {
            started.Attach(scene.semanticZoom, StartedHandler(log));
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            auto peer = dynamic_cast<xaml_automation_peers::SemanticZoomAutomationPeer^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.semanticZoom));
            VERIFY_IS_NOT_NULL(peer);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"SemanticZoom"), peer->GetClassName());
            VERIFY_IS_TRUE(peer->GetAutomationControlType() == xaml_automation_peers::AutomationControlType::SemanticZoom);
            VERIFY_IS_NULL(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            toggle = dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IToggleProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Toggle));
            VERIFY_IS_NOT_NULL(toggle);
            VERIFY_IS_TRUE(toggle->ToggleState == xaml_automation::ToggleState::On);

            // A directly activated peer for the same owner reports the same state.
            auto directPeer = ref new xaml_automation_peers::SemanticZoomAutomationPeer(scene.semanticZoom);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Microsoft.UI.Xaml.Automation.Peers.SemanticZoomAutomationPeer"), directPeer->GetType()->FullName);
            VERIFY_IS_TRUE(safe_cast<Microsoft::UI::Xaml::Automation::Provider::IToggleProvider^>(directPeer)->ToggleState == xaml_automation::ToggleState::On);
        });
        if (!toggle)
        {
            return;
        }

        RunOnUIThread([&]() { toggle->Toggle(); });
        WaitForViewChange(log);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->started);
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(toggle->ToggleState == xaml_automation::ToggleState::Off);

            // Toggling is ignored while CanChangeViews is false.
            scene.semanticZoom->CanChangeViews = false;
            toggle->Toggle();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->started);
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(toggle->ToggleState == xaml_automation::ToggleState::Off);
            scene.semanticZoom->CanChangeViews = true;

            // A disabled control cannot be toggled.
            scene.semanticZoom->IsEnabled = false;
            DisableErrorReportingScopeGuard errorGuard;
            HRESULT hr = S_OK;
            try
            {
                toggle->Toggle();
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            VERIFY_IS_TRUE(FAILED(hr));
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            scene.semanticZoom->IsEnabled = true;
            toggle->Toggle();
        });
        WaitForViewChange(log);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->started);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(toggle->ToggleState == xaml_automation::ToggleState::On);
        });
    }

    void SemanticZoomViewChangeIntegrationTests::UiaClientIsNotifiedWhenToggleStateChanges()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadPlainScene(L"AutomationProperties.Name='toggleSemanticZoom'");
        auto log = std::make_shared<ViewChangeLog>();
        auto started = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        Microsoft::UI::Xaml::Automation::Provider::IToggleProvider^ toggle = nullptr;
        namespace AC = Microsoft::UI::Xaml::Tests::Automation::AutomationClient;

        RunOnUIThread([&]()
        {
            started.Attach(scene.semanticZoom, StartedHandler(log));
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.semanticZoom);
            VERIFY_IS_NOT_NULL(peer);
            toggle = peer ? dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IToggleProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Toggle)) : nullptr;
            VERIFY_IS_NOT_NULL(toggle);
        });
        if (!toggle)
        {
            return;
        }

        auto toggleStateChanged = std::make_shared<Event>();
        wrl::ComPtr<AC::AutomationPropertyChangedHandler<1>> handler;
        std::shared_ptr<AC::AutomationClientManager> clientManager;
        AC::UIAElementInfo uiaInfo{};
        uiaInfo.m_Name = L"toggleSemanticZoom";
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            const std::array<PROPERTYID, 1> propertyIds = { UIA_ToggleToggleStatePropertyId };
            clientManager = AC::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            handler.Attach(new AC::AutomationPropertyChangedHandler<1>(clientManager, toggleStateChanged, TreeScope_Element, propertyIds));
            handler->AttachEventHandler();
        });
        // When the setup is dispatched to the UI thread, a failure there is logged and swallowed, so check what it produced.
        VERIFY_IS_NOT_NULL(clientManager.get());
        VERIFY_IS_NOT_NULL(handler.Get());
        if (!clientManager || !handler)
        {
            return;
        }
        auto removeHandler = wil::scope_exit([&]()
        {
            try
            {
                UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                {
                    if (handler)
                    {
                        handler->RemoveEventHandler();
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to remove the UIA property-changed handler.");
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        // Reads the ToggleState the UIA client sees for the SemanticZoom element.
        auto clientToggleState = [&]()
        {
            LONG state = -1;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                wrl::ComPtr<IUIAutomationElement> element;
                clientManager->GetCurrentUIAutomationElement(&element);
                VARIANT value;
                ::VariantInit(&value);
                if (element && SUCCEEDED(element->GetCurrentPropertyValue(UIA_ToggleToggleStatePropertyId, &value)) && value.vt == VT_I4)
                {
                    state = value.lVal;
                }
                ::VariantClear(&value);
            });
            return state;
        };

        for (int round = 1; round <= 2; ++round)
        {
            const bool expectZoomedIn = (round == 2);
            toggleStateChanged->Reset();
            RunOnUIThread([&]() { toggle->Toggle(); });
            WaitForViewChange(log);
            VERIFY_IS_TRUE(toggleStateChanged->WaitForNoThrow(std::chrono::milliseconds(10000)));
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(round, log->started);
                VERIFY_ARE_EQUAL(expectZoomedIn, scene.semanticZoom->IsZoomedInViewActive);
            });
            const LONG state = clientToggleState();
            LOG_OUTPUT(L"Round %d: client ToggleState %d", round, static_cast<int>(state));
            VERIFY_ARE_EQUAL(static_cast<LONG>(expectZoomedIn ? ::ToggleState_On : ::ToggleState_Off), state);
        }
    }

    void SemanticZoomViewChangeIntegrationTests::AutomationChildrenFollowActiveView()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]()
        {
            // Without a template there is no active presenter and so no children.
            auto detached = ref new xaml_controls::SemanticZoom();
            auto detachedPeer = ref new xaml_automation_peers::SemanticZoomAutomationPeer(detached);
            auto children = detachedPeer->GetChildren();
            VERIFY_IS_TRUE(!children || children->Size == 0u);
        });

        auto scene = LoadPlainScene();
        auto log = std::make_shared<ViewChangeLog>();
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        auto verifyOnlyChildOwnedBy = [&](xaml::UIElement^ expectedOwner)
        {
            auto children = peer->GetChildren();
            VERIFY_IS_NOT_NULL(children);
            VERIFY_ARE_EQUAL(1u, children ? children->Size : 0u);
            if (children && children->Size == 1)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(expectedOwner, GetPeerOwner(children->GetAt(0))));
            }
        };

        RunOnUIThread([&]()
        {
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.semanticZoom);
            verifyOnlyChildOwnedBy(scene.zoomedIn);
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);
        RunOnUIThread([&]()
        {
            verifyOnlyChildOwnedBy(scene.zoomedOut);
            // A resize resets the views and re-parents the presenters' peers.
            scene.semanticZoom->Width = 260;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(260.0, scene.semanticZoom->ActualWidth);
            verifyOnlyChildOwnedBy(scene.zoomedOut);
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);
        RunOnUIThread([&]() { verifyOnlyChildOwnedBy(scene.zoomedIn); });
    }

    void SemanticZoomViewChangeIntegrationTests::MouseMoveShowsZoomOutButtonAndClickZoomsOut()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadPlainScene();
        auto log = std::make_shared<ViewChangeLog>();
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);

        // Records the ZoomOutButtonStates transitions.
        struct StateLog
        {
            std::vector<std::wstring> states;
            std::shared_ptr<Event> hidden = std::make_shared<Event>();
            std::shared_ptr<Event> visible = std::make_shared<Event>();
        };
        auto stateLog = std::make_shared<StateLog>();
        xaml_controls::Button^ zoomOutButton = nullptr;
        xaml::VisualStateGroup^ buttonStates = nullptr;
        ::Windows::Foundation::EventRegistrationToken stateToken = {};

        RunOnUIThread([&]()
        {
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            auto templateRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(scene.semanticZoom, 0));
            zoomOutButton = dynamic_cast<xaml_controls::Button^>(templateRoot->FindName(L"ZoomOutButton"));
            VERIFY_IS_NOT_NULL(zoomOutButton);
            for (auto group : xaml::VisualStateManager::GetVisualStateGroups(templateRoot))
            {
                if (group->Name == L"ZoomOutButtonStates")
                {
                    buttonStates = group;
                }
            }
            VERIFY_IS_NOT_NULL(buttonStates);
            if (buttonStates)
            {
                stateToken = buttonStates->CurrentStateChanged += ref new xaml::VisualStateChangedEventHandler([stateLog](Platform::Object^, xaml::VisualStateChangedEventArgs^ args)
                {
                    const std::wstring name = args->NewState ? args->NewState->Name->Data() : L"";
                    stateLog->states.push_back(name);
                    (name == L"ZoomOutButtonHidden" ? stateLog->hidden : stateLog->visible)->Set();
                });
            }
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomOutButtonEnabled);   // default style
        });
        if (!zoomOutButton || !buttonStates)
        {
            return;
        }
        auto removeStateHandler = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { buttonStates->CurrentStateChanged -= stateToken; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to remove the visual state handler.");
            }
        });

        // Disabled: moving the mouse does not show the button.
        TestServices::InputHelper->MoveMouse(scene.zoomedIn);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(stateLog->states.size()));
            scene.semanticZoom->IsZoomOutButtonEnabled = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        stateLog->hidden->Reset();
        stateLog->visible->Reset();

        // Enabled: the button is shown on mouse movement and hides itself once its show animation completes.
        TestServices::InputHelper->MoveMouse(scene.zoomedIn, 10, 10);
        VERIFY_IS_TRUE(stateLog->visible->WaitForNoThrow(std::chrono::milliseconds(5000)));
        VERIFY_IS_TRUE(stateLog->hidden->WaitForNoThrow(std::chrono::milliseconds(10000)));
        RunOnUIThread([&]()
        {
            std::wstring sequence;
            for (const auto& state : stateLog->states)
            {
                sequence += state + L" ";
            }
            LOG_OUTPUT(L"ZoomOutButton states: %s", sequence.c_str());
            auto visibleAt = std::find(stateLog->states.begin(), stateLog->states.end(), std::wstring(L"ZoomOutButtonVisible"));
            VERIFY_IS_TRUE(visibleAt != stateLog->states.end());
            VERIFY_IS_TRUE(std::find(visibleAt, stateLog->states.end(), std::wstring(L"ZoomOutButtonHidden")) != stateLog->states.end());
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
        });

        // Clicking the (re-shown) button zooms out.
        TestServices::InputHelper->LeftMouseClick(zoomOutButton);
        WaitForViewChange(log);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->completed);
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            stateLog->states.clear();
        });

        // Zoomed out: mouse movement no longer shows the button.
        TestServices::InputHelper->MoveMouse(scene.zoomedOut, -10, -10);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(std::find(stateLog->states.begin(), stateLog->states.end(), std::wstring(L"ZoomOutButtonVisible")) == stateLog->states.end());
        });
    }

    void SemanticZoomViewChangeIntegrationTests::BackButtonCancelsJumpListWithoutSourceItem()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadPlainScene();
        auto log = std::make_shared<ViewChangeLog>();
        auto started = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);

        RunOnUIThread([&]()
        {
            started.Attach(scene.semanticZoom, StartedHandler(log));
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(BackButtonHelper::PressBackButton(scene.semanticZoom));
        });
        WaitForViewChange(log);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->started);
            VERIFY_IS_FALSE(log->startedFromZoomedIn);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            // Cancelling the jump list: the zoomed-out view provides no source item.
            VERIFY_IS_NULL(log->sourceItem);
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);

        // A regular toggle from the zoomed-out view does provide a source item (its focused or first item).
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(4, log->started);
            VERIFY_IS_FALSE(log->startedFromZoomedIn);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            auto source = dynamic_cast<Platform::String^>(log->sourceItem);
            VERIFY_IS_NOT_NULL(source);
            unsigned int index = 0;
            VERIFY_IS_TRUE(source && scene.zoomedOut->Items->IndexOf(source, &index));
        });
    }

    void SemanticZoomViewChangeIntegrationTests::RetemplatedSemanticZoomStillTogglesAndIdentifiersMatch()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadPlainScene();
        auto log = std::make_shared<ViewChangeLog>();
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);

        RunOnUIThread([&]()
        {
            typedef xaml_controls::SemanticZoom SZ;
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(scene.zoomedIn, scene.semanticZoom->GetValue(SZ::ZoomedInViewProperty)));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(scene.zoomedOut, scene.semanticZoom->GetValue(SZ::ZoomedOutViewProperty)));
            VERIFY_IS_TRUE(safe_cast<bool>(scene.semanticZoom->GetValue(SZ::IsZoomedInViewActiveProperty)));
            scene.semanticZoom->SetValue(SZ::CanChangeViewsProperty, false);
            VERIFY_IS_FALSE(scene.semanticZoom->CanChangeViews);
            scene.semanticZoom->SetValue(SZ::CanChangeViewsProperty, true);
            scene.semanticZoom->SetValue(SZ::IsZoomOutButtonEnabledProperty, true);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomOutButtonEnabled);
            VERIFY_IS_TRUE(scene.semanticZoom->CanChangeViews);

            auto oldRoot = xaml_media::VisualTreeHelper::GetChild(scene.semanticZoom, 0);
            scene.semanticZoom->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                L"<ControlTemplate " XAML_NAMESPACES L" TargetType='SemanticZoom'>"
                L"  <Grid x:Name='newRoot'>"
                L"    <ScrollViewer x:Name='ScrollViewer' HorizontalScrollMode='Disabled' VerticalScrollMode='Disabled' ZoomMode='Disabled'>"
                L"      <Grid>"
                L"        <ContentPresenter x:Name='ZoomedInPresenter' Content='{TemplateBinding ZoomedInView}'/>"
                L"        <ContentPresenter x:Name='ZoomedOutPresenter' Content='{TemplateBinding ZoomedOutView}'/>"
                L"      </Grid>"
                L"    </ScrollViewer>"
                L"    <Button x:Name='ZoomOutButton' Width='12' Height='12' HorizontalAlignment='Right' VerticalAlignment='Bottom'/>"
                L"  </Grid>"
                L"</ControlTemplate>"));
            scene.semanticZoom->UpdateLayout();
            auto newRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(scene.semanticZoom, 0));
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(oldRoot, newRoot));
            VERIFY_ARE_EQUAL(Platform::StringReference(L"newRoot"), newRoot->Name);
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->completed);
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            // The identifier reads the active-view state, which now differs from CanChangeViews (still true).
            VERIFY_IS_FALSE(safe_cast<bool>(scene.semanticZoom->GetValue(xaml_controls::SemanticZoom::IsZoomedInViewActiveProperty)));
            VERIFY_IS_TRUE(safe_cast<bool>(scene.semanticZoom->GetValue(xaml_controls::SemanticZoom::CanChangeViewsProperty)));
            VERIFY_IS_TRUE(scene.zoomedOut->IsActiveView);
            VERIFY_IS_FALSE(scene.zoomedIn->IsActiveView);
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->completed);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(scene.zoomedIn->IsActiveView);
        });
    }

    void SemanticZoomViewChangeIntegrationTests::ZoomInToViewWithOnlyEmptyGroupsCompletes()
    {
        TestCleanupWrapper cleanup;
        // Focus assertions require the test window to be the foreground window.
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
        auto groups = MakeGroups({ {}, {} });
        auto scene = LoadGroupedScene(groups, L"<ItemsStackPanel AreStickyGroupHeadersEnabled='False'/>", L"<StackPanel/>", false);
        auto log = std::make_shared<ViewChangeLog>();
        auto started = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        RunOnUIThread([&]()
        {
            started.Attach(scene.semanticZoom, StartedHandler(log));
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            VERIFY_ARE_EQUAL(0u, scene.zoomedIn->Items->Size);
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);

        xaml_controls::ListViewItem^ secondGroupTile = nullptr;
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_ARE_EQUAL(2u, scene.zoomedOut->Items->Size);
            secondGroupTile = dynamic_cast<xaml_controls::ListViewItem^>(scene.zoomedOut->ContainerFromIndex(1));
        });
        VERIFY_IS_NOT_NULL(secondGroupTile);
        if (!secondGroupTile)
        {
            return;
        }
        FocusTestHelper::EnsureFocus(secondGroupTile, xaml::FocusState::Keyboard, 3);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        WaitForViewChange(log);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->started);
            VERIFY_ARE_EQUAL(2, log->completed);
            VERIFY_IS_FALSE(log->startedFromZoomedIn);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(log->destinationItem, groups->GetAt(1)));
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(scene.zoomedIn->IsActiveView);
            auto focused = xaml_input::FocusManager::GetFocusedElement(scene.root->XamlRoot);
            LOG_OUTPUT(L"Focus after zooming in: %s", focused ? focused->GetType()->FullName->Data() : L"<none>");
        });
    }

    void SemanticZoomViewChangeIntegrationTests::ZoomInToViewWithEmptyListCompletes()
    {
        TestCleanupWrapper cleanup;
        // Focus assertions require the test window to be the foreground window.
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
        auto scene = LoadPlainScene();
        auto log = std::make_shared<ViewChangeLog>();
        auto started = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
        auto completed = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);
        RunOnUIThread([&]()
        {
            started.Attach(scene.semanticZoom, StartedHandler(log));
            completed.Attach(scene.semanticZoom, CompletedHandler(log));
            // The zoomed-in list has nothing that can take focus when the view change completes.
            scene.zoomedIn->Items->Clear();
            scene.semanticZoom->ToggleActiveView();
        });
        WaitForViewChange(log);

        xaml_controls::ListViewItem^ tile = nullptr;
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_ARE_EQUAL(0u, scene.zoomedIn->Items->Size);
            tile = dynamic_cast<xaml_controls::ListViewItem^>(scene.zoomedOut->ContainerFromIndex(1));
        });
        VERIFY_IS_NOT_NULL(tile);
        if (!tile)
        {
            return;
        }
        FocusTestHelper::EnsureFocus(tile, xaml::FocusState::Keyboard, 3);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        WaitForViewChange(log);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, log->started);
            VERIFY_ARE_EQUAL(2, log->completed);
            VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
            VERIFY_IS_TRUE(scene.zoomedIn->IsActiveView);
            auto focused = xaml_input::FocusManager::GetFocusedElement(scene.root->XamlRoot);
            LOG_OUTPUT(L"Focus after zooming in: %s", focused ? focused->GetType()->FullName->Data() : L"<none>");
        });
    }

} } } } } }
