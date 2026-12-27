// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerAnchorRatioCoverageIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <ScrollingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        const double NaN = std::numeric_limits<double>::quiet_NaN();

        const double Tolerance = 0.01;

        // 400x300 two-way scrolling ScrollViewer over a StackPanel of anchor candidate Borders of the given sizes, centered
        // across the stacking direction. The Borders are created in code: markup-created elements without a framework
        // peer yet are not registered as anchor candidates when they enter the tree.
        xaml_controls::ScrollViewer^ LoadAnchoringScene(bool vertical, const std::vector<wf::Size>& sizes)
        {
            xaml_controls::ScrollViewer^ sv = nullptr;
            RunOnUIThread([&]()
            {
                sv = ref new xaml_controls::ScrollViewer();
                sv->Width = 400;
                sv->Height = 300;
                sv->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                sv->VerticalAlignment = xaml::VerticalAlignment::Top;
                sv->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
                auto panel = ref new xaml_controls::StackPanel();
                panel->Orientation = vertical ? xaml_controls::Orientation::Vertical : xaml_controls::Orientation::Horizontal;
                for (const auto& size : sizes)
                {
                    auto item = ref new xaml_controls::Border();
                    item->Width = size.Width;
                    item->Height = size.Height;
                    item->HorizontalAlignment = xaml::HorizontalAlignment::Center;
                    item->VerticalAlignment = xaml::VerticalAlignment::Center;
                    item->CanBeScrollAnchor = true;
                    panel->Children->Append(item);
                }
                sv->Content = panel;
                TestServices::WindowHelper->WindowContent = sv;
            });
            TestServices::WindowHelper->WaitForIdle();
            return sv;
        }

        struct AnchorShift
        {
            bool isExpectedAnchor = false;
            wf::Point before{};
            wf::Point after{};
            ViewState view;
        };

        // Scrolls to (h, v), checks that children[anchorIndex] is the CurrentAnchor, applies the children change and
        // reports that child's position relative to the ScrollViewer before and after the change.
        AnchorShift ChangeChildren(xaml_controls::ScrollViewer^ sv, double h, double v, unsigned int anchorIndex, std::function<void(xaml_controls::UIElementCollection^)> change)
        {
            AnchorShift result;
            VERIFY_IS_TRUE(ChangeViewAndWait(sv, h, v, nullptr, true /*disableAnimation*/));
            xaml::UIElement^ anchor = nullptr;
            RunOnUIThread([&]()
            {
                auto children = safe_cast<xaml_controls::StackPanel^>(sv->Content)->Children;
                anchor = children->GetAt(anchorIndex);
                result.isExpectedAnchor = ControlHelper::AreSameObject(sv->CurrentAnchor, anchor);
                result.before = PositionIn(anchor, sv);
                change(children);
            });
            TestServices::WindowHelper->WaitForIdle();
            result.view = ReadView(sv);
            RunOnUIThread([&]() { result.after = PositionIn(anchor, sv); });
            LOG_OUTPUT(L"Anchor %u at (%.1f, %.1f) -> (%.1f, %.1f), offsets (%.1f, %.1f)", anchorIndex, result.before.X, result.before.Y,
                result.after.X, result.after.Y, result.view.horizontalOffset, result.view.verticalOffset);
            VERIFY_IS_TRUE(result.isExpectedAnchor);
            return result;
        }
    }

    bool ScrollViewerAnchorRatioCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerAnchorRatioCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerAnchorRatioCoverageIntegrationTests::NaNAnchorRatioAnchorsOnlyTheOtherDimension()
    {
        TestCleanupWrapper cleanup;

        // 40 candidates, 100px along the stacking direction and 600px across it (centered). Inserting a first child that is
        // 800px across moves every candidate by 100 along AND by 100 across (re-centering). Only the dimension with a
        // ratio of 0.5 compensates; anchorIndex is the candidate closest to that ratio's viewport point. The candidate before it
        // is only 100px across: it would be closer if the NaN dimension's distance (to the viewport's near edge) were counted.
        struct NaNCase { bool vertical; double h; double v; unsigned int anchorIndex; };
        for (const auto& testCase : { NaNCase{ true, 50, 400, 5 }, NaNCase{ false, 450, 50, 6 } })
        {
            const bool vertical = testCase.vertical;
            std::vector<wf::Size> candidates(40, vertical ? wf::Size(600, 100) : wf::Size(100, 600));
            candidates[testCase.anchorIndex - 1] = wf::Size(100, 100);
            auto sv = LoadAnchoringScene(vertical, candidates);
            VERIFY_IS_NOT_NULL(sv);
            if (!sv) return;
            RunOnUIThread([&]()
            {
                sv->HorizontalAnchorRatio = vertical ? NaN : 0.5;
                sv->VerticalAnchorRatio = vertical ? 0.5 : NaN;
            });

            const auto shift = ChangeChildren(sv, testCase.h, testCase.v, testCase.anchorIndex, [vertical](xaml_controls::UIElementCollection^ children)
            {
                auto first = ref new xaml_controls::Border();
                first->Width = vertical ? 800 : 100;
                first->Height = vertical ? 100 : 800;
                children->InsertAt(0, first);
            });
            if (vertical)
            {
                VerifyNear(testCase.v + 100, shift.view.verticalOffset, L"VerticalOffset (anchored)", Tolerance);
                VerifyNear(testCase.h, shift.view.horizontalOffset, L"HorizontalOffset (NaN ratio)", Tolerance);
                VerifyNear(shift.before.Y, shift.after.Y, L"Anchor Y", Tolerance);
                VerifyNear(shift.before.X + 100, shift.after.X, L"Anchor X", Tolerance);
            }
            else
            {
                VerifyNear(testCase.h + 100, shift.view.horizontalOffset, L"HorizontalOffset (anchored)", Tolerance);
                VerifyNear(testCase.v, shift.view.verticalOffset, L"VerticalOffset (NaN ratio)", Tolerance);
                VerifyNear(shift.before.X, shift.after.X, L"Anchor X", Tolerance);
                VerifyNear(shift.before.Y + 100, shift.after.Y, L"Anchor Y", Tolerance);
            }
        }

        // Removing a 300px first child before the anchor (child 2, closest to the viewport center 250+200) asks for a -300
        // shift at HorizontalOffset 250: the offset stops at 0 and the anchor moves by the remaining 50 only.
        std::vector<wf::Size> sizes(11, wf::Size(100, 200));
        sizes[0] = wf::Size(300, 200);
        auto sv = LoadAnchoringScene(false, sizes);
        VERIFY_IS_NOT_NULL(sv);
        if (!sv) return;
        RunOnUIThread([&]() { sv->HorizontalAnchorRatio = 0.5; });
        const auto shift = ChangeChildren(sv, 250, 0, 2, [](xaml_controls::UIElementCollection^ c) { c->RemoveAt(0); });
        VerifyNear(0, shift.view.horizontalOffset, L"HorizontalOffset (clamped)", Tolerance);
        VerifyNear(150, shift.before.X, L"Anchor X before", Tolerance);
        VerifyNear(100, shift.after.X, L"Anchor X after", Tolerance);
        VerifyNear(0, shift.view.verticalOffset, L"VerticalOffset", Tolerance);
    }

    void ScrollViewerAnchorRatioCoverageIntegrationTests::AnchorRequestedSelectionForEmptyAndSelfContent()
    {
        TestCleanupWrapper cleanup;

        struct AnchorRequests { int raised = 0; bool anchorNullOnEntry = true; unsigned int candidates = 0; };
        auto requests = std::make_shared<AnchorRequests>();
        auto registration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, AnchorRequested);

        auto sv = LoadContent<xaml_controls::ScrollViewer>(
            L"<ScrollViewer xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'/>");
        VERIFY_IS_NOT_NULL(sv);
        if (!sv) return;
        // The handler picks the ScrollViewer's own Content as the anchor.
        registration.Attach(sv, ref new wf::TypedEventHandler<xaml_controls::ScrollViewer^, xaml_controls::AnchorRequestedEventArgs^>(
            [requests](xaml_controls::ScrollViewer^ sender, xaml_controls::AnchorRequestedEventArgs^ args)
            {
                requests->raised++;
                requests->anchorNullOnEntry = requests->anchorNullOnEntry && args->Anchor == nullptr;
                requests->candidates = args->AnchorCandidates->Size;
                args->Anchor = dynamic_cast<xaml::UIElement^>(sender->Content);
            }));

        // No Content: no anchor, and no AnchorRequested although VerticalAnchorRatio 0.5 requests element anchoring.
        bool hasAnchor = true;
        int raised = -1;
        RunOnUIThread([&]()
        {
            sv->VerticalAnchorRatio = 0.5;
            hasAnchor = sv->CurrentAnchor != nullptr;
            raised = requests->raised;
        });
        VERIFY_IS_FALSE(hasAnchor);
        VERIFY_ARE_EQUAL(0, raised);

        xaml_controls::StackPanel^ panel = nullptr;
        RunOnUIThread([&]()
        {
            panel = ref new xaml_controls::StackPanel();
            for (int i = 0; i < 20; i++)
            {
                auto item = ref new xaml_controls::Border();
                item->Height = 100;
                item->CanBeScrollAnchor = true;
                panel->Children->Append(item);
            }
            sv->Content = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(ChangeViewAndWait(sv, nullptr, 300.0, nullptr, true /*disableAnimation*/));

        bool isContentAnchor = false;
        RunOnUIThread([&]()
        {
            isContentAnchor = ControlHelper::AreSameObject(sv->CurrentAnchor, panel);
            auto first = ref new xaml_controls::Border();
            first->Height = 100;
            panel->Children->InsertAt(0, first);
        });
        TestServices::WindowHelper->WaitForIdle();
        const auto view = ReadView(sv);
        bool anchorNullOnEntry = false;
        unsigned int candidates = 0;
        RunOnUIThread([&]()
        {
            raised = requests->raised;
            anchorNullOnEntry = requests->anchorNullOnEntry;
            candidates = requests->candidates;
        });
        VERIFY_IS_TRUE(isContentAnchor);
        VERIFY_IS_GREATER_THAN(raised, 0);
        VERIFY_IS_TRUE(anchorNullOnEntry);
        VERIFY_ARE_EQUAL(20u, candidates);
        // The content's anchor point (its vertical center) moves down by 50 when it grows by 100: the offset follows it.
        // An item anchor would give 400 and no anchoring 300.
        VerifyNear(350, view.verticalOffset, L"VerticalOffset", Tolerance);
        RunOnUIThread([&]() { registration.Detach(); });
    }

} } } } } }