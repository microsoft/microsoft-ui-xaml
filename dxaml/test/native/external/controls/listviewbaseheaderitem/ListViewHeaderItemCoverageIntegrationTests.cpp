// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ListViewHeaderItemCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <ItemsCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseHeaderItem {

    namespace
    {
        struct Scene
        {
            xaml::FrameworkElement^ root = nullptr;
            xaml_controls::ListView^ list = nullptr;
            xaml_controls::Button^ other = nullptr;
        };

        // Grouped ListView (ItemsStackPanel, default template with its ScrollViewer): 30px headers whose template
        // exposes CommonStates and FocusStates, and 40px items.
        Scene LoadGroupedList(Platform::Collections::Vector<Platform::Object^>^ groups)
        {
            Scene scene;
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 600));
            scene.root = ItemsCoverage::LoadContent(ref new Platform::String(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>"
                L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
                L"  <StackPanel>"
                L"    <Button x:Name='other' Content='other' Height='40'/>"
                L"    <ListView x:Name='list' Width='300' Height='500' HorizontalAlignment='Left' SelectionMode='None' ItemsSource='{Binding Source={StaticResource cvs}}'>"
                L"      <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
                L"        <Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"      </Style></ListView.ItemContainerStyle>"
                L"      <ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
                L"      <ListView.GroupStyle><GroupStyle HidesIfEmpty='False'>"
                L"        <GroupStyle.HeaderContainerStyle><Style TargetType='ListViewHeaderItem'>"
                L"          <Setter Property='Height' Value='30'/><Setter Property='MinHeight' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"          <Setter Property='Template'><Setter.Value><ControlTemplate TargetType='ListViewHeaderItem'>"
                L"            <Grid Background='Transparent'>"
                L"              <VisualStateManager.VisualStateGroups>"
                L"                <VisualStateGroup x:Name='CommonStates'><VisualState x:Name='Normal'/><VisualState x:Name='PointerOver'/><VisualState x:Name='Pressed'/></VisualStateGroup>"
                L"                <VisualStateGroup x:Name='FocusStates'><VisualState x:Name='Focused'/><VisualState x:Name='PointerFocused'/><VisualState x:Name='Unfocused'/></VisualStateGroup>"
                L"              </VisualStateManager.VisualStateGroups>"
                L"              <ContentPresenter Content='{TemplateBinding Content}' ContentTemplate='{TemplateBinding ContentTemplate}' VerticalAlignment='Top'/>"
                L"            </Grid>"
                L"          </ControlTemplate></Setter.Value></Setter>"
                L"        </Style></GroupStyle.HeaderContainerStyle>"
                L"        <GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='header'/></DataTemplate></GroupStyle.HeaderTemplate>"
                L"      </GroupStyle></ListView.GroupStyle>"
                L"      <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"    </ListView>"
                L"  </StackPanel>"
                L"</Grid>"));
            if (!scene.root)
            {
                return scene;
            }
            RunOnUIThread([&]()
            {
                auto cvs = safe_cast<xaml_data::CollectionViewSource^>(scene.root->FindName(L"cvs"));
                cvs->Source = groups;
                scene.list = safe_cast<xaml_controls::ListView^>(scene.root->FindName(L"list"));
                scene.other = safe_cast<xaml_controls::Button^>(scene.root->FindName(L"other"));
            });
            TestServices::WindowHelper->WaitForIdle();
            return scene;
        }

        // Must run on the UI thread. Header of the group that contains the item at the given index.
        xaml_controls::ListViewHeaderItem^ HeaderOfItem(xaml_controls::ListView^ list, int itemIndex)
        {
            auto container = dynamic_cast<xaml::DependencyObject^>(list->ContainerFromIndex(itemIndex));
            return container ? dynamic_cast<xaml_controls::ListViewHeaderItem^>(list->GroupHeaderContainerFromItemContainer(container)) : nullptr;
        }

        // Must run on the UI thread.
        wf::Rect ItemRect(xaml_controls::ListView^ list, int itemIndex)
        {
            auto container = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(itemIndex));
            VERIFY_IS_NOT_NULL(container);
            if (!container)
            {
                return wf::Rect{};
            }
            return xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(container)->GetBoundingRectangle();
        }

        void LogRect(const wchar_t* label, const wf::Rect& rect)
        {
            LOG_OUTPUT(L"%s: (%.2f, %.2f, %.2f, %.2f)", label, rect.X, rect.Y, rect.Width, rect.Height);
        }

        // Must run on the UI thread. The group rectangle starts one header height above the group's first item,
        // ends at the bottom of its last item and has the width of the items.
        void VerifyGroupRect(xaml_controls::ListView^ list, int firstItem, int lastItem, int nextGroupFirstItem)
        {
            auto header = HeaderOfItem(list, firstItem);
            VERIFY_IS_NOT_NULL(header);
            if (!header)
            {
                return;
            }
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(header);
            VERIFY_IS_NOT_NULL(peer);
            if (!peer)
            {
                return;
            }
            const auto group = peer->GetBoundingRectangle();
            const auto first = ItemRect(list, firstItem);
            const auto last = ItemRect(list, lastItem);
            LogRect(L"Group", group);
            LogRect(L"First item", first);
            LogRect(L"Last item", last);

            // Item containers are 40px high and headers 30px; derive the physical scale from the first item.
            const float scale = first.Height / 40.0f;
            VERIFY_IS_GREATER_THAN(scale, 0.0f);
            const float tolerance = 1.0f;
            VERIFY_IS_LESS_THAN(std::abs(group.Y - (first.Y - 30.0f * scale)), tolerance);
            VERIFY_IS_LESS_THAN(std::abs((group.Y + group.Height) - (last.Y + last.Height)), tolerance);
            VERIFY_IS_LESS_THAN(std::abs(group.Height - (30.0f + 40.0f * (lastItem - firstItem + 1)) * scale), tolerance);
            VERIFY_IS_LESS_THAN(std::abs(group.X - first.X), tolerance);
            VERIFY_IS_LESS_THAN(std::abs(group.Width - first.Width), tolerance);

            if (nextGroupFirstItem >= 0)
            {
                // The next group's header (30px) separates this group from the next group's first item.
                const auto next = ItemRect(list, nextGroupFirstItem);
                LogRect(L"Next group first item", next);
                VERIFY_IS_LESS_THAN(std::abs(next.Y - (group.Y + group.Height) - 30.0f * scale), tolerance);
            }

            // A second query (no layout in between) reports the same rectangle.
            const auto again = peer->GetBoundingRectangle();
            VERIFY_ARE_EQUAL(group.Y, again.Y);
            VERIFY_ARE_EQUAL(group.Height, again.Height);
        }
    }

    bool ListViewHeaderItemCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ListViewHeaderItemCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ListViewHeaderItemCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ListViewHeaderItemCoverageIntegrationTests::HeaderPeerBoundingRectangleSpansItsGroup()
    {
        TestCleanupWrapper cleanup;
        // Items: a0..a2 = 0..2, b0..b1 = 3..4, c0 = 5.
        auto scene = LoadGroupedList(ItemsCoverage::MakeGroups({ { L"a0", L"a1", L"a2" }, { L"b0", L"b1" }, { L"c0" } }));
        if (!scene.list)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(scene.list->ItemsPanelRoot));
            VerifyGroupRect(scene.list, 0, 2, 3);
            VerifyGroupRect(scene.list, 3, 4, 5);
            VerifyGroupRect(scene.list, 5, 5, -1);
        });
    }

    void ListViewHeaderItemCoverageIntegrationTests::HeaderPointerCaptureLostLeavesPressedState()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadGroupedList(ItemsCoverage::MakeGroups({ { L"a0", L"a1" }, { L"b0" } }));
        if (!scene.list)
        {
            return;
        }

        xaml_controls::ListViewHeaderItem^ header = nullptr;
        auto captured = std::make_shared<bool>(false);
        auto captureLost = std::make_shared<int>(0);
        auto pressedHandler = ref new xaml_input::PointerEventHandler([captured](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
        {
            auto element = dynamic_cast<xaml::UIElement^>(sender);
            *captured = element && element->CapturePointer(args->Pointer);
        });
        auto captureLostRegistration = CreateSafeEventRegistration(xaml::UIElement, PointerCaptureLost);
        RunOnUIThread([&]()
        {
            header = HeaderOfItem(scene.list, 0);
            VERIFY_IS_NOT_NULL(header);
            if (header)
            {
                header->AddHandler(xaml::UIElement::PointerPressedEvent, pressedHandler, true);
                captureLostRegistration.Attach(header, ref new xaml_input::PointerEventHandler([captureLost](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
                {
                    ++(*captureLost);
                }));
            }
        });
        if (!header)
        {
            return;
        }

        bool buttonPressed = false;
        auto releaseButton = wil::scope_exit([&]()
        {
            if (buttonPressed)
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(header, 0, 0, MouseButton::Left);
                    TestServices::WindowHelper->WaitForIdle();
                }
                catch (...)
                {
                }
            }
        });
        buttonPressed = true;
        TestServices::InputHelper->MouseButtonDown(header, 0, 0, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(*captured);
            VERIFY_ARE_EQUAL(std::wstring(L"Pressed"), ItemsCoverage::CurrentState(header, L"CommonStates"));
            VERIFY_ARE_EQUAL(0, *captureLost);
            header->ReleasePointerCaptures();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Losing the capture clears both the pressed and the pointer-over state although the button is still down.
            VERIFY_ARE_EQUAL(1, *captureLost);
            VERIFY_ARE_EQUAL(std::wstring(L"Normal"), ItemsCoverage::CurrentState(header, L"CommonStates"));
            header->RemoveHandler(xaml::UIElement::PointerPressedEvent, pressedHandler);
        });
    }

    void ListViewHeaderItemCoverageIntegrationTests::HeaderFocusedByPointerUsesPointerFocusedState()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadGroupedList(ItemsCoverage::MakeGroups({ { L"a0", L"a1" }, { L"b0" } }));
        if (!scene.list)
        {
            return;
        }

        xaml_controls::ListViewHeaderItem^ header = nullptr;
        RunOnUIThread([&]()
        {
            header = HeaderOfItem(scene.list, 0);
            VERIFY_IS_NOT_NULL(header);
            if (header)
            {
                VERIFY_ARE_EQUAL(xaml::FocusState::Unfocused, header->FocusState);
                VERIFY_IS_TRUE(header->Focus(xaml::FocusState::Pointer));
            }
        });
        if (!header)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, header->FocusState);
            VERIFY_ARE_EQUAL(std::wstring(L"PointerFocused"), ItemsCoverage::CurrentState(header, L"FocusStates"));
            VERIFY_IS_TRUE(scene.other->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"Unfocused"), ItemsCoverage::CurrentState(header, L"FocusStates"));
            VERIFY_IS_TRUE(header->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, header->FocusState);
            VERIFY_ARE_EQUAL(std::wstring(L"Focused"), ItemsCoverage::CurrentState(header, L"FocusStates"));
        });
    }

} } } } } }
