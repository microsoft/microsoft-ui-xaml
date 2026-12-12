// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "VirtualizingStackPanelSnapPointNotificationIntegrationTests.h"

#include <XamlTailored.h>
#include <ControlHelper.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <DisableErrorReportingScopeGuard.h>
#include <ItemsPanelTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ItemsPanelTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace VirtualizingStackPanel {

    namespace
    {
        const xaml_controls::Orientation c_horizontal = xaml_controls::Orientation::Horizontal;
        const xaml_controls::Orientation c_vertical = xaml_controls::Orientation::Vertical;

        // A ListBox whose items host is a horizontal VirtualizingStackPanel, with Border items of the given widths.
        // bareTemplate replaces the ListBox template (and its ScrollViewer) with a bare ItemsPresenter.
        xaml_controls::ListBox^ LoadListBox(std::initializer_list<int> itemWidths, bool bareTemplate)
        {
            const std::wstring markup =
                std::wstring(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <ListBox x:Name='listBox' Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'"
                    L"      ScrollViewer.HorizontalScrollBarVisibility='Auto' ScrollViewer.HorizontalScrollMode='Enabled'"
                    L"      ScrollViewer.VerticalScrollBarVisibility='Auto' ScrollViewer.VerticalScrollMode='Enabled'>") +
                (bareTemplate ? L"    <ListBox.Template><ControlTemplate TargetType='ListBox'><ItemsPresenter/></ControlTemplate></ListBox.Template>" : L"") +
                L"    <ListBox.ItemsPanel>"
                L"      <ItemsPanelTemplate><VirtualizingStackPanel Orientation='Horizontal'/></ItemsPanelTemplate>"
                L"    </ListBox.ItemsPanel>"
                L"    <ListBox.ItemContainerStyle>"
                L"      <Style TargetType='ListBoxItem'>"
                L"        <Setter Property='Padding' Value='0'/>"
                L"        <Setter Property='MinWidth' Value='0'/>"
                L"        <Setter Property='MinHeight' Value='0'/>"
                L"        <Setter Property='HorizontalContentAlignment' Value='Left'/>"
                L"        <Setter Property='VerticalContentAlignment' Value='Top'/>"
                L"      </Style>"
                L"    </ListBox.ItemContainerStyle>"
                L"  </ListBox>"
                L"</Grid>";

            xaml_controls::ListBox^ listBox = nullptr;
            RunOnUIThread([&]()
            {
                auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                listBox = safe_cast<xaml_controls::ListBox^>(root->FindName(L"listBox"));
                for (int width : itemWidths)
                {
                    auto border = ref new xaml_controls::Border();
                    border->Width = width;
                    border->Height = 40;
                    listBox->Items->Append(border);
                }
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return listBox;
        }

        xaml_controls::VirtualizingStackPanel^ GetPanel(xaml_controls::ListBox^ listBox)
        {
            auto panel = dynamic_cast<xaml_controls::VirtualizingStackPanel^>(listBox->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(panel);
            return panel;
        }

        // Near edge and extent of every item container along the stacking direction, relative to the panel.
        bool GetItemExtents(xaml_controls::ListBox^ listBox, xaml::UIElement^ panel, bool horizontal, std::vector<float>& starts, std::vector<float>& sizes)
        {
            starts.clear();
            sizes.clear();
            for (unsigned int i = 0; i < listBox->Items->Size; ++i)
            {
                auto container = dynamic_cast<xaml::FrameworkElement^>(listBox->ContainerFromIndex(i));
                VERIFY_IS_NOT_NULL(container);
                if (!container) return false;
                const auto origin = container->TransformToVisual(panel)->TransformPoint(wf::Point(0.0f, 0.0f));
                starts.push_back(horizontal ? origin.X : origin.Y);
                sizes.push_back(static_cast<float>(horizontal ? container->ActualWidth : container->ActualHeight));
            }
            return true;
        }

        float FirstItemSize(xaml_controls::ListBox^ listBox, xaml::UIElement^ panel, bool horizontal)
        {
            std::vector<float> starts;
            std::vector<float> sizes;
            GetItemExtents(listBox, panel, horizontal, starts, sizes);
            VERIFY_IS_FALSE(sizes.empty());
            return sizes.empty() ? -1.0f : sizes[0];
        }

        // Irregular Near snap points of a margin-less panel are the items' near edges.
        void VerifyNearPointsMatchItems(xaml_controls::ListBox^ listBox, xaml_controls::VirtualizingStackPanel^ panel, bool horizontal)
        {
            std::vector<float> starts;
            std::vector<float> sizes;
            if (!GetItemExtents(listBox, panel, horizontal, starts, sizes)) return;
            const double scale = LayoutScaleOf(panel);
            auto points = panel->GetIrregularSnapPoints(horizontal ? c_horizontal : c_vertical, xaml_primitives::SnapPointsAlignment::Near);
            VERIFY_IS_NOT_NULL(points);
            if (!points) return;
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(starts.size()), points->Size);
            for (unsigned int i = 0; i < points->Size && i < starts.size(); ++i)
            {
                VerifyLayoutValue(starts[i], points->GetAt(i), scale, 2);
            }
        }

        void VerifyNoIrregularSnapPoints(xaml_controls::VirtualizingStackPanel^ panel, xaml_controls::Orientation orientation)
        {
            auto points = panel->GetIrregularSnapPoints(orientation, xaml_primitives::SnapPointsAlignment::Near);
            VERIFY_IS_TRUE(points == nullptr || points->Size == 0);
        }
    }

    bool VirtualizingStackPanelSnapPointNotificationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool VirtualizingStackPanelSnapPointNotificationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool VirtualizingStackPanelSnapPointNotificationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void VirtualizingStackPanelSnapPointNotificationIntegrationTests::IrregularSnapPointsAlignmentAndRegularGuard()
    {
        TestCleanupWrapper cleanup;

        const float leadingMargin = 7.0f;
        const unsigned int itemCount = 5;
        const float itemStarts[itemCount] = { 0.0f, 30.0f, 80.0f, 150.0f, 190.0f };
        const float itemSizes[itemCount] = { 30.0f, 50.0f, 70.0f, 40.0f, 60.0f };
        auto listBox = LoadListBox({ 30, 50, 70, 40, 60 }, false /* bareTemplate */);
        xaml_controls::VirtualizingStackPanel^ panel = nullptr;
        RunOnUIThread([&]()
        {
            panel = GetPanel(listBox);
            if (panel)
            {
                panel->Margin = xaml::ThicknessHelper::FromLengths(leadingMargin, 0, 3, 0);
            }
        });
        if (!panel) return;
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            std::vector<float> starts;
            std::vector<float> sizes;
            if (!GetItemExtents(listBox, panel, true /* horizontal */, starts, sizes)) return;
            const double scale = LayoutScaleOf(panel);
            VERIFY_ARE_EQUAL(itemCount, static_cast<unsigned int>(starts.size()));
            if (starts.size() != itemCount) return;
            for (unsigned int i = 0; i < itemCount; ++i)
            {
                // Item i's start accumulates the rounded widths of the i items before it.
                VerifyLayoutValue(itemStarts[i], starts[i], scale, static_cast<int>(i));
                VerifyLayoutValue(itemSizes[i], sizes[i], scale);
            }

            auto nearPoints = panel->GetIrregularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Near);
            auto centerPoints = panel->GetIrregularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Center);
            auto farPoints = panel->GetIrregularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Far);
            VERIFY_IS_NOT_NULL(nearPoints);
            VERIFY_IS_NOT_NULL(centerPoints);
            VERIFY_IS_NOT_NULL(farPoints);
            if (!nearPoints || !centerPoints || !farPoints) return;
            VERIFY_ARE_EQUAL(itemCount, nearPoints->Size);
            VERIFY_ARE_EQUAL(itemCount, centerPoints->Size);
            VERIFY_ARE_EQUAL(itemCount, farPoints->Size);
            if (nearPoints->Size != itemCount || centerPoints->Size != itemCount || farPoints->Size != itemCount) return;

            for (unsigned int i = 0; i < itemCount; ++i)
            {
                LOG_OUTPUT(L"item %u: start %f size %f -> near %f center %f far %f", i, starts[i], sizes[i], nearPoints->GetAt(i), centerPoints->GetAt(i), farPoints->GetAt(i));
                // Points are in the scroll owner's space (item edge + leading margin), derived from the independently
                // checked item geometry. The first Near point stays at 0 so that the leading margin itself can be
                // scrolled into view.
                VerifyLayoutValue(i == 0 ? 0.0f : leadingMargin + starts[i], nearPoints->GetAt(i), scale, 2);
                VerifyLayoutValue(leadingMargin + starts[i] + sizes[i] / 2, centerPoints->GetAt(i), scale, 2);
                VerifyLayoutValue(leadingMargin + starts[i] + sizes[i], farPoints->GetAt(i), scale, 2);
            }

            // No snap points in the non-stacking orientation.
            VerifyNoIrregularSnapPoints(panel, c_vertical);
            VERIFY_IS_FALSE(panel->AreHorizontalSnapPointsRegular);
            VERIFY_IS_FALSE(panel->AreVerticalSnapPointsRegular);

            panel->AreScrollSnapPointsRegular = true;
            VERIFY_IS_TRUE(panel->AreHorizontalSnapPointsRegular);
            VERIFY_IS_FALSE(panel->AreVerticalSnapPointsRegular);
            {
                DisableErrorReportingScopeGuard disableErrorReporting;
                // VirtualizingStackPanel::GetIrregularSnapPoints fails with E_FAIL while AreScrollSnapPointsRegular is set.
                VERIFY_THROWS_SPECIFIC_WINRT(panel->GetIrregularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Center), Platform::COMException^,
                    [](Platform::COMException^ e) { return e->HResult == E_FAIL; });
            }

            // Regular snap points use the first item's size as the interval.
            float offset = -1.0f;
            VerifyLayoutValue(itemSizes[0], panel->GetRegularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Near, &offset), scale);
            VerifyLayoutValue(leadingMargin, offset, scale);
            VerifyLayoutValue(itemSizes[0], panel->GetRegularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Center, &offset), scale);
            VerifyLayoutValue(leadingMargin + itemSizes[0] / 2, offset, scale, 2);
        });
    }

    void VirtualizingStackPanelSnapPointNotificationIntegrationTests::SnapPointsChangedOnRegularityToggleAndResize()
    {
        TestCleanupWrapper cleanup;

        // No ScrollViewer in the template: only the subscription below computes the panel's snap-point keys.
        auto listBox = LoadListBox({ 30, 50, 70 }, true /* bareTemplate */);
        xaml_controls::VirtualizingStackPanel^ panel = nullptr;
        auto log = std::make_shared<SnapEventLog>();
        RunOnUIThread([&]()
        {
            panel = GetPanel(listBox);
            log->expectedSender = Platform::WeakReference(panel);
        });
        if (!panel) return;

        auto horizontalRegistration = CreateSafeEventRegistration(xaml_controls::VirtualizingStackPanel, HorizontalSnapPointsChanged);
        auto secondHorizontalRegistration = CreateSafeEventRegistration(xaml_controls::VirtualizingStackPanel, HorizontalSnapPointsChanged);
        auto verticalRegistration = CreateSafeEventRegistration(xaml_controls::VirtualizingStackPanel, VerticalSnapPointsChanged);
        horizontalRegistration.Attach(panel, MakeSnapEventCounter<xaml_controls::VirtualizingStackPanel>(log, &SnapEventLog::horizontal));
        verticalRegistration.Attach(panel, MakeSnapEventCounter<xaml_controls::VirtualizingStackPanel>(log, &SnapEventLog::vertical));

        auto itemAt = [&](unsigned int index)
        {
            return safe_cast<xaml_controls::Border^>(listBox->Items->GetAt(index));
        };

        // Subscribing captures the current keys: a layout pass without a change raises nothing, and the first
        // resize raises an event.
        VerifySnapEventStep(log, L"arrange without change", [&]() { panel->InvalidateArrange(); }, false, false);

        // Horizontal, irregular: a resized item, then an added item.
        VerifySnapEventStep(log, L"resize item 1", [&]() { itemAt(1)->Width = 80; }, true, false);
        RunOnUIThread([&]() { VerifyNearPointsMatchItems(listBox, panel, true); });
        VerifySnapEventStep(log, L"append item", [&]()
        {
            auto border = ref new xaml_controls::Border();
            border->Width = 20;
            border->Height = 40;
            listBox->Items->Append(border);
        }, true, false);
        RunOnUIThread([&]() { VerifyNearPointsMatchItems(listBox, panel, true); });

        // Regularity toggles notify synchronously.
        VerifySnapEventStep(log, L"regular on", [&]() { panel->AreScrollSnapPointsRegular = true; }, true, false);
        RunOnUIThread([&]()
        {
            float offset = -1.0f;
            VerifyLayoutValue(30.0, FirstItemSize(listBox, panel, true), LayoutScaleOf(panel));
            VerifyLayoutValue(30.0, panel->GetRegularSnapPoints(c_horizontal, xaml_primitives::SnapPointsAlignment::Near, &offset), LayoutScaleOf(panel));
            VerifyLayoutValue(0.0, offset, LayoutScaleOf(panel));
        });
        VerifySnapEventStep(log, L"regular off", [&]() { panel->AreScrollSnapPointsRegular = false; }, true, false);
        RunOnUIThread([&]() { VerifyNearPointsMatchItems(listBox, panel, true); });

        // Orientation flip: the old (horizontal) orientation's snap points are gone.
        VerifySnapEventStep(log, L"flip to vertical", [&]() { panel->Orientation = c_vertical; }, true, false);
        RunOnUIThread([&]()
        {
            VerifyNoIrregularSnapPoints(panel, c_horizontal);
            VerifyNearPointsMatchItems(listBox, panel, false);
        });

        // Vertical: regularity toggles and resizes.
        VerifySnapEventStep(log, L"vertical regular on", [&]() { panel->AreScrollSnapPointsRegular = true; }, false, true);
        RunOnUIThread([&]()
        {
            float offset = -1.0f;
            VerifyLayoutValue(40.0, FirstItemSize(listBox, panel, false), LayoutScaleOf(panel));
            VerifyLayoutValue(40.0, panel->GetRegularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Near, &offset), LayoutScaleOf(panel));
        });
        VerifySnapEventStep(log, L"resize all items", [&]()
        {
            for (unsigned int i = 0; i < listBox->Items->Size; ++i)
            {
                itemAt(i)->Height = 55;
            }
        }, false, true);
        RunOnUIThread([&]()
        {
            float offset = -1.0f;
            VerifyLayoutValue(55.0, FirstItemSize(listBox, panel, false), LayoutScaleOf(panel));
            VerifyLayoutValue(55.0, panel->GetRegularSnapPoints(c_vertical, xaml_primitives::SnapPointsAlignment::Near, &offset), LayoutScaleOf(panel));
        });
        VerifySnapEventStep(log, L"vertical regular off", [&]() { panel->AreScrollSnapPointsRegular = false; }, false, true);
        RunOnUIThread([&]() { VerifyNearPointsMatchItems(listBox, panel, false); });
        VerifySnapEventStep(log, L"resize item 2 vertically", [&]() { itemAt(2)->Height = 25; }, false, true);
        RunOnUIThread([&]() { VerifyNearPointsMatchItems(listBox, panel, false); });

        // Flip back: the vertical snap points are gone.
        VerifySnapEventStep(log, L"flip to horizontal", [&]() { panel->Orientation = c_horizontal; }, false, true);
        RunOnUIThread([&]()
        {
            VerifyNoIrregularSnapPoints(panel, c_vertical);
            VerifyNearPointsMatchItems(listBox, panel, true);
        });

        // Positive control with the handlers attached (re-armed by the query above).
        VerifySnapEventStep(log, L"resize item 0 (handlers attached)", [&]() { itemAt(0)->Width = 45; }, true, false);
        RunOnUIThread([&]() { VerifyNearPointsMatchItems(listBox, panel, true); });

        // Removing one of two handlers keeps the notifications flowing to the remaining one.
        secondHorizontalRegistration.Attach(panel, MakeSnapEventCounter<xaml_controls::VirtualizingStackPanel>(log, &SnapEventLog::secondaryHorizontal));
        horizontalRegistration.Detach();
        RunOnUIThread([&]() { VerifyNearPointsMatchItems(listBox, panel, true); });
        VerifySnapEventStep(log, L"resize item 0 (second handler only)", [&]() { itemAt(0)->Width = 35; }, false, false, true);

        // No events once all handlers are removed (re-armed first, so the step would notify a listener).
        secondHorizontalRegistration.Detach();
        verticalRegistration.Detach();
        RunOnUIThread([&]() { VerifyNearPointsMatchItems(listBox, panel, true); });
        VerifySnapEventStep(log, L"resize after detach", [&]() { itemAt(0)->Width = 25; }, false, false);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::VirtualizingStackPanel
