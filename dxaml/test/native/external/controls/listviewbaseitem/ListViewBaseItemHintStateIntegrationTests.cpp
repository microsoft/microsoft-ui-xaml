// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ListViewBaseItemHintStateIntegrationTests.h"

#include <XamlTailored.h>
#include <ControlHelper.h>
#include <ItemsPanelTestHelpers.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <Collection.h>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Controls::ItemsPanelTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseItem {

    namespace
    {
        // App-set z-order that the hint-state completion handlers must leave alone.
        const int c_appZIndex = 7;

        xaml_animation::Storyboard^ FindStateStoryboard(xaml::FrameworkElement^ templateRoot, Platform::String^ stateName)
        {
            auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
            for (unsigned int i = 0; i < groups->Size; ++i)
            {
                auto states = groups->GetAt(i)->States;
                for (unsigned int j = 0; j < states->Size; ++j)
                {
                    if (states->GetAt(j)->Name == stateName)
                    {
                        return states->GetAt(j)->Storyboard;
                    }
                }
            }
            return nullptr;
        }

        wf::Point OriginIn(xaml::UIElement^ element, xaml::UIElement^ relativeTo)
        {
            return element->TransformToVisual(relativeTo)->TransformPoint(wf::Point(0.0f, 0.0f));
        }
    }

    bool ListViewBaseItemHintStateIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ListViewBaseItemHintStateIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ListViewBaseItemHintStateIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ListViewBaseItemHintStateIntegrationTests::NoHintStoryboardsCompleteWithoutRaisingZIndex()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ListView^ listView = nullptr;
        xaml_controls::ListViewItem^ container = nullptr;
        xaml::FrameworkElement^ templateRoot = nullptr;

        // The custom template declares the two hint states (each in its own group) with short Opacity animations.
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <ListView x:Name='listView' Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"    <ListView.ItemContainerStyle>"
                L"      <Style TargetType='ListViewItem'>"
                L"        <Setter Property='Template'>"
                L"          <Setter.Value>"
                L"            <ControlTemplate TargetType='ListViewItem'>"
                L"              <Grid Background='Transparent' Height='40'>"
                L"                <VisualStateManager.VisualStateGroups>"
                L"                  <VisualStateGroup x:Name='SelectionHintTestStates'>"
                L"                    <VisualState x:Name='SelectionHintTestRest'/>"
                L"                    <VisualState x:Name='NoSelectionHint'>"
                L"                      <Storyboard><DoubleAnimation Storyboard.TargetName='SelectionMarker' Storyboard.TargetProperty='Opacity' To='0' Duration='0:0:0.1'/></Storyboard>"
                L"                    </VisualState>"
                L"                  </VisualStateGroup>"
                L"                  <VisualStateGroup x:Name='ReorderHintTestStates'>"
                L"                    <VisualState x:Name='ReorderHintTestRest'/>"
                L"                    <VisualState x:Name='NoReorderHint'>"
                L"                      <Storyboard><DoubleAnimation Storyboard.TargetName='ReorderMarker' Storyboard.TargetProperty='Opacity' To='0' Duration='0:0:0.1'/></Storyboard>"
                L"                    </VisualState>"
                L"                  </VisualStateGroup>"
                L"                </VisualStateManager.VisualStateGroups>"
                L"                <Rectangle x:Name='SelectionMarker' Width='10' Height='10' Fill='Red' HorizontalAlignment='Left'/>"
                L"                <Rectangle x:Name='ReorderMarker' Width='10' Height='10' Fill='Blue' HorizontalAlignment='Right'/>"
                L"                <ContentPresenter Margin='20,0'/>"
                L"              </Grid>"
                L"            </ControlTemplate>"
                L"          </Setter.Value>"
                L"        </Setter>"
                L"      </Style>"
                L"    </ListView.ItemContainerStyle>"
                L"  </ListView>"
                L"</Grid>"));
            listView = safe_cast<xaml_controls::ListView^>(root->FindName(L"listView"));
            for (int i = 0; i < 3; ++i)
            {
                listView->Items->Append(i);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            container = dynamic_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(1));
            VERIFY_IS_NOT_NULL(container);
            if (!container) return;
            VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(container));
            templateRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(container, 0));
            xaml_controls::Canvas::SetZIndex(container, c_appZIndex);
        });
        VERIFY_IS_NOT_NULL(templateRoot);
        if (!templateRoot) return;
        TestServices::WindowHelper->WaitForIdle();

        // The item's own visual-state logic also enters NoReorderHint, so each run starts from the group's rest state.
        auto runHintState = [&](Platform::String^ restState, Platform::String^ stateName, Platform::String^ animatedMarker)
        {
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(container, restState, false /* useTransitions */));
            });
            TestServices::WindowHelper->WaitForIdle();

            auto completedEvent = std::make_shared<Event>();
            auto completedRegistration = CreateSafeEventRegistration(xaml_animation::Timeline, Completed);
            xaml_animation::Storyboard^ storyboard = nullptr;
            RunOnUIThread([&]()
            {
                storyboard = FindStateStoryboard(templateRoot, stateName);
            });
            VERIFY_IS_NOT_NULL(storyboard);
            if (!storyboard) return;
            completedRegistration.Attach(storyboard, ref new wf::EventHandler<Platform::Object^>([completedEvent](Platform::Object^, Platform::Object^)
            {
                completedEvent->Set();
            }));

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(c_appZIndex, xaml_controls::Canvas::GetZIndex(container));
                VERIFY_ARE_EQUAL(1.0, safe_cast<xaml::UIElement^>(templateRoot->FindName(animatedMarker))->Opacity);
                VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(container, stateName, true /* useTransitions */));
            });

            // The state storyboard completes asynchronously; the item's own completion handler runs with ours.
            completedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"%s completed: ZIndex %d", stateName->Data(), xaml_controls::Canvas::GetZIndex(container));
                VERIFY_ARE_EQUAL(0.0, safe_cast<xaml::UIElement^>(templateRoot->FindName(animatedMarker))->Opacity);
                VERIFY_ARE_EQUAL(c_appZIndex, xaml_controls::Canvas::GetZIndex(container));
            });
            completedRegistration.Detach();
        };

        runHintState(L"SelectionHintTestRest", L"NoSelectionHint", L"SelectionMarker");
        runHintState(L"ReorderHintTestRest", L"NoReorderHint", L"ReorderMarker");

        // Neighbouring items keep the default z-order.
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, xaml_controls::Canvas::GetZIndex(safe_cast<xaml::UIElement^>(listView->ContainerFromIndex(0))));
            VERIFY_ARE_EQUAL(0, xaml_controls::Canvas::GetZIndex(safe_cast<xaml::UIElement^>(listView->ContainerFromIndex(2))));
        });
    }

    void ListViewBaseItemHintStateIntegrationTests::RuntimeBorderThicknessAndStandaloneContentTransition()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ListView^ listView = nullptr;
        xaml_controls::StackPanel^ host = nullptr;
        xaml_controls::ItemsControl^ owner = nullptr;
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ListView x:Name='listView' Width='200' Height='300' HorizontalAlignment='Left'>"
                L"    <ListView.ItemContainerStyle>"
                L"      <Style TargetType='ListViewItem'>"
                L"        <Setter Property='HorizontalContentAlignment' Value='Left'/>"
                L"        <Setter Property='VerticalContentAlignment' Value='Top'/>"
                L"      </Style>"
                L"    </ListView.ItemContainerStyle>"
                L"  </ListView>"
                L"  <StackPanel x:Name='host' Width='400' HorizontalAlignment='Left'/>"
                L"  <ItemsControl x:Name='owner' Width='400' HorizontalAlignment='Left'/>"
                L"</StackPanel>"));
            listView = safe_cast<xaml_controls::ListView^>(root->FindName(L"listView"));
            host = safe_cast<xaml_controls::StackPanel^>(root->FindName(L"host"));
            owner = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"owner"));
            for (int i = 0; i < 3; ++i)
            {
                auto border = ref new xaml_controls::Border();
                border->Width = 50;
                border->Height = 60;
                listView->Items->Append(border);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Part 1: runtime BorderThickness on a realized item with the default (chrome) template.
        xaml::Thickness oldThickness = {};
        double oldHeight = 0.0;
        wf::Point oldContentOrigin = {};
        RunOnUIThread([&]()
        {
            auto container = safe_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(0));
            auto content = safe_cast<xaml::UIElement^>(listView->Items->GetAt(0));
            oldThickness = container->BorderThickness;
            oldHeight = container->ActualHeight;
            oldContentOrigin = OriginIn(content, container);
            LOG_OUTPUT(L"before: thickness (%f, %f, %f, %f) height %f content at (%f, %f)",
                oldThickness.Left, oldThickness.Top, oldThickness.Right, oldThickness.Bottom, oldHeight, oldContentOrigin.X, oldContentOrigin.Y);
            container->BorderThickness = xaml::ThicknessHelper::FromLengths(3, 5, 7, 2);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto container = safe_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(0));
            auto content = safe_cast<xaml::UIElement^>(listView->Items->GetAt(0));
            const auto contentOrigin = OriginIn(content, container);
            const double scale = container->XamlRoot->RasterizationScale;
            LOG_OUTPUT(L"after: height %f content at (%f, %f), scale %f", container->ActualHeight, contentOrigin.X, contentOrigin.Y, scale);
            VerifyLayoutValue(oldHeight + (5 + 2) - (oldThickness.Top + oldThickness.Bottom), container->ActualHeight, scale);
            VerifyLayoutValue(oldContentOrigin.X + (3 - oldThickness.Left), contentOrigin.X, scale);
            VerifyLayoutValue(oldContentOrigin.Y + (5 - oldThickness.Top), contentOrigin.Y, scale);

            // The other items are untouched.
            VERIFY_ARE_EQUAL(oldHeight, safe_cast<xaml::FrameworkElement^>(listView->ContainerFromIndex(1))->ActualHeight);
        });

        // Part 2: a ContentThemeTransition creates load storyboards for a ListViewItem outside any ItemsControl (the
        // item reports a content transition), but none for a ListViewItem hosted by an idle ItemsControl.
        xaml_controls::ListViewItem^ standaloneItem = nullptr;
        xaml_controls::ListViewItem^ ownedItem = nullptr;
        RunOnUIThread([&]()
        {
            standaloneItem = ref new xaml_controls::ListViewItem();
            standaloneItem->Content = ref new Platform::String(L"standalone");
            host->Children->Append(standaloneItem);
            ownedItem = ref new xaml_controls::ListViewItem();
            ownedItem->Content = ref new Platform::String(L"owned");
            owner->Items->Append(ownedItem);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(xaml_controls::ItemsControl::ItemsControlFromItemContainer(standaloneItem));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_controls::ItemsControl::ItemsControlFromItemContainer(ownedItem), owner));

            auto transition = ref new xaml_animation::ContentThemeTransition();
            transition->HorizontalOffset = 200;
            auto createLoadStoryboards = [&](xaml::FrameworkElement^ target)
            {
                auto storyboards = ref new Platform::Collections::Vector<xaml_animation::Storyboard^>();
                xaml::TransitionParent parent{};
                const wf::Rect slot = xaml_primitives::LayoutInformation::GetLayoutSlot(target);
                safe_cast<xaml_animation::ITransitionPrivate^>(transition)->CreateStoryboard(
                    target, slot, slot, xaml::TransitionTrigger::Load, storyboards, &parent);
                return storyboards;
            };

            const unsigned int standaloneCount = createLoadStoryboards(standaloneItem)->Size;
            const unsigned int ownedCount = createLoadStoryboards(ownedItem)->Size;
            LOG_OUTPUT(L"ContentThemeTransition load storyboards: standalone %u, owned %u", standaloneCount, ownedCount);
            VERIFY_IS_GREATER_THAN(standaloneCount, 0u);
            VERIFY_ARE_EQUAL(0u, ownedCount);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ListViewBaseItem
