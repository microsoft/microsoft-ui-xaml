// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerSnapPointsCoverageIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>
#include <collection.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    // Content whose only vertical snap points are app supplied child bottoms: {200, 250, LastSnapPoint}.
    ref class SnapPointsCoverageEdgePanel sealed : public xaml_controls::Panel, public xaml_primitives::IScrollSnapPointsInfo
    {
    public:
        // Raises VerticalSnapPointsChanged as the IScrollSnapPointsInfo contract requires when the points change.
        property float LastSnapPoint
        {
            float get() { return m_lastSnapPoint; }
            void set(float value) { m_lastSnapPoint = value; VerticalSnapPointsChanged(this, nullptr); }
        }
        virtual property bool AreHorizontalSnapPointsRegular { bool get() { return false; } }
        virtual property bool AreVerticalSnapPointsRegular { bool get() { return false; } }
        virtual wfc::IVectorView<float>^ GetIrregularSnapPoints(xaml_controls::Orientation orientation, xaml_primitives::SnapPointsAlignment)
        {
            auto points = ref new Platform::Collections::Vector<float>();
            if (orientation == xaml_controls::Orientation::Vertical)
            {
                points->Append(200.0f);
                points->Append(250.0f);
                points->Append(LastSnapPoint);
            }
            return points->GetView();
        }
        virtual float GetRegularSnapPoints(xaml_controls::Orientation, xaml_primitives::SnapPointsAlignment, float* offset)
        {
            *offset = 0.0f;
            return 0.0f;
        }
        virtual event wf::EventHandler<Platform::Object^>^ HorizontalSnapPointsChanged;
        virtual event wf::EventHandler<Platform::Object^>^ VerticalSnapPointsChanged;
    private:
        float m_lastSnapPoint = 0.0f;
    };

    namespace
    {
        using SnapType = xaml_controls::SnapPointsType;
        using SnapAlign = xaml_primitives::SnapPointsAlignment;

        struct SnapStep
        {
            SnapType type;
            SnapAlign alignment;
            double target;
            double expected;
        };

        const double Tolerance = 0.001;

        // 400-wide ScrollViewer over a vertical StackPanel of Borders with the given heights (horizontal: the mirrored scene).
        xaml_controls::ScrollViewer^ LoadStack(int svHeight, bool regular, const std::vector<int>& heights, const wchar_t* svAttributes = L"", bool horizontal = false)
        {
            const std::wstring along = horizontal ? L"Width='" : L"Height='";
            std::wstring markup = L"<ScrollViewer xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " + std::wstring(horizontal ? L"Height" : L"Width")
                + L"='400' " + along + std::to_wstring(svHeight) + L"' HorizontalAlignment='Left' VerticalAlignment='Top' " + svAttributes
                + L"><StackPanel Orientation='" + (horizontal ? L"Horizontal" : L"Vertical") + L"' AreScrollSnapPointsRegular='" + (regular ? L"True" : L"False") + L"'>";
            for (int height : heights)
            {
                markup += L"<Border " + along + std::to_wstring(height) + L"' Background='Gray'/>";
            }
            return LoadContent<xaml_controls::ScrollViewer>(ref new Platform::String((markup + L"</StackPanel></ScrollViewer>").c_str()));
        }

        void VerifyViewportAndExtent(xaml_controls::ScrollViewer^ sv, double viewportHeight, double extentHeight)
        {
            double viewport = 0, extent = 0;
            RunOnUIThread([&]() { viewport = sv->ViewportHeight; extent = sv->ExtentHeight; });
            VerifyNear(viewportHeight, viewport, L"ViewportHeight", Tolerance);
            VerifyNear(extentHeight, extent, L"ExtentHeight", Tolerance);
        }

        // For each step sets the vertical snap points type/alignment, then issues a non-animated vertical ChangeView.
        void RunVerticalSteps(xaml_controls::ScrollViewer^ sv, const std::vector<SnapStep>& steps, float zoomFactor = 1.0f)
        {
            for (const auto& step : steps)
            {
                const auto before = ReadView(sv);
                RunOnUIThread([&]()
                {
                    sv->VerticalSnapPointsType = step.type;
                    sv->VerticalSnapPointsAlignment = step.alignment;
                });
                TestServices::WindowHelper->WaitForIdle();
                LOG_OUTPUT(L"Type=%d Alignment=%d: ChangeView(null, %.6f, null, true) from %.3f", static_cast<int>(step.type), static_cast<int>(step.alignment), step.target, before.verticalOffset);
                const bool moves = std::abs(step.expected - before.verticalOffset) > 0.001;
                const bool accepted = ChangeViewAndWait(sv, nullptr, step.target, nullptr, true /*disableAnimation*/, moves);
                const auto after = ReadView(sv);
                VERIFY_ARE_EQUAL(moves, accepted);
                VerifyNear(step.expected, after.verticalOffset, L"VerticalOffset", Tolerance);
                VerifyNear(before.horizontalOffset, after.horizontalOffset, L"HorizontalOffset", Tolerance);
                VERIFY_ARE_EQUAL(zoomFactor, after.zoomFactor);
            }
        }
    }

    bool ScrollViewerSnapPointsCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerSnapPointsCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerSnapPointsCoverageIntegrationTests::RegularSnapPointAlignmentsAdjustNonAnimatedChangeView()
    {
        TestCleanupWrapper cleanup;
        // 20 x 100px items, viewport 330 => ScrollableHeight 1670 (not a multiple of the interval).
        auto sv = LoadStack(330, true, std::vector<int>(20, 100));
        VERIFY_IS_NOT_NULL(sv);
        if (!sv) return;
        VerifyViewportAndExtent(sv, 330, 2000);

        RunVerticalSteps(sv, {
            // Near: the last snap point 1600 is the closest reachable one (1700 > 1670 and 1670 is not a snap point).
            { SnapType::Mandatory, SnapAlign::Near, 10000, 1600 },
            { SnapType::Mandatory, SnapAlign::Near, 130, 100 },
            // Center: item 7's center (750) at the viewport center (585 + 165).
            { SnapType::Mandatory, SnapAlign::Center, 600, 585 },
            // Item 1's center would need -15: item 2's center (250) gives the first reachable Center snap point.
            { SnapType::Mandatory, SnapAlign::Center, 0, 85 },
            // Far: item 8's bottom (900) at the viewport bottom (570 + 330).
            { SnapType::Mandatory, SnapAlign::Far, 600, 570 },
            // Far: no far-aligned snap point exists before item 2's bottom is reachable (100 - 330 < 0); 0 is kept.
            { SnapType::Mandatory, SnapAlign::Far, 0, 0 },
            { SnapType::Mandatory, SnapAlign::Near, 300, 300 },
            // MandatorySingle: exactly one interval in the request direction, whatever the requested distance.
            { SnapType::MandatorySingle, SnapAlign::Near, 1000, 400 },
            { SnapType::MandatorySingle, SnapAlign::Near, 0, 300 },
        });

        // An animated view change lets DManip pick up the snap points; then resetting the type to None frees the offsets.
        RunOnUIThread([&]() { sv->VerticalSnapPointsType = SnapType::Mandatory; });
        VERIFY_IS_TRUE(ChangeViewAndWait(sv, nullptr, 900.0, nullptr, false /*disableAnimation*/));
        VerifyNear(900, ReadView(sv).verticalOffset, L"VerticalOffset after animated ChangeView", Tolerance);
        RunVerticalSteps(sv, {
            { SnapType::Mandatory, SnapAlign::Near, 130, 100 },
            { SnapType::None, SnapAlign::Near, 130, 130 },
            { SnapType::None, SnapAlign::Near, 1661, 1661 },
        });

        // Mirrored horizontal scene: an animated request 0.0004px away whose mandatory snap point (1600) is also within the
        // 0.001 rounding tolerance of the view jumps to that snap point without intermediate views.
        // ScrollViewer::ChangeViewInternal does not apply that snapped target to the vertical pixel offset (the vertical
        // request lands on 1600.0008): once fixed, the same check also holds vertically.
        sv = LoadStack(330, true, std::vector<int>(20, 100), L"HorizontalScrollBarVisibility='Auto'", true /*horizontal*/);
        VERIFY_IS_NOT_NULL(sv);
        if (!sv) return;
        VERIFY_IS_TRUE(ChangeViewAndWait(sv, 1600.0004, nullptr, nullptr, true /*disableAnimation*/));
        RunOnUIThread([&]() { sv->HorizontalSnapPointsType = SnapType::Mandatory; });
        TestServices::WindowHelper->WaitForIdle();
        VerifyNear(1600.0004, ReadView(sv).horizontalOffset, L"HorizontalOffset before the sub-tolerance request", 0.0001);
        auto intermediate = std::make_shared<int>(0);
        auto registration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        RunOnUIThread([&]()
        {
            registration.Attach(sv, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [intermediate](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args) { *intermediate += args->IsIntermediate ? 1 : 0; }));
        });
        VERIFY_IS_TRUE(ChangeViewAndWait(sv, 1600.0008, nullptr, nullptr, false /*disableAnimation*/));
        int intermediateCount = -1;
        RunOnUIThread([&]() { intermediateCount = *intermediate; registration.Detach(); });
        VERIFY_ARE_EQUAL(0, intermediateCount);
        VerifyNear(1600, ReadView(sv).horizontalOffset, L"HorizontalOffset after the sub-tolerance request", 0.0001);
    }

    void ScrollViewerSnapPointsCoverageIntegrationTests::IrregularSnapPointsSnapToChildEdges()
    {
        TestCleanupWrapper cleanup;
        // Tops: 0,80,200,260,460,560,650,800,910,980; extent 1110, viewport 330 => ScrollableHeight 780.
        auto sv = LoadStack(330, false, { 80, 120, 60, 200, 100, 90, 150, 110, 70, 130 });
        VERIFY_IS_NOT_NULL(sv);
        if (!sv) return;
        VerifyViewportAndExtent(sv, 330, 1110);

        RunVerticalSteps(sv, {
            // Near: closest child top within [0, 780].
            { SnapType::Mandatory, SnapAlign::Near, 300, 260 },
            { SnapType::Mandatory, SnapAlign::Near, 1000, 650 },
            // Center: child center - 165; item 5 (center 605) => 440 beats item 4 (center 510) => 345.
            { SnapType::Mandatory, SnapAlign::Center, 400, 440 },
            // Item 8's center (945) - 165 == 780 exactly: the far edge is a valid center snap point.
            { SnapType::Mandatory, SnapAlign::Center, 1000, 780 },
            // Items 0 and 1 cannot be centered (negative offsets): item 2 (center 230) => 65.
            { SnapType::Mandatory, SnapAlign::Center, 0, 65 },
            // Far: child bottom - 330; item 6 (bottom 800) => 470 beats item 5 (bottom 650) => 320.
            { SnapType::Mandatory, SnapAlign::Far, 400, 470 },
            { SnapType::Mandatory, SnapAlign::Near, 0, 0 },
            // MandatorySingle: next child top after the current offset in the request direction.
            { SnapType::MandatorySingle, SnapAlign::Near, 1000, 80 },
            { SnapType::MandatorySingle, SnapAlign::Near, 1000, 200 },
            { SnapType::MandatorySingle, SnapAlign::Near, 0, 80 },
            { SnapType::Mandatory, SnapAlign::Near, 1000, 650 },
            // No reachable top after 650: the view stays at the current snap point.
            { SnapType::MandatorySingle, SnapAlign::Near, 780, 650 },
            { SnapType::MandatorySingle, SnapAlign::Near, 0, 560 },
        });
    }

    void ScrollViewerSnapPointsCoverageIntegrationTests::DegenerateAndOversizedRegularSnapIntervals()
    {
        TestCleanupWrapper cleanup;
        {
            // The regular interval is the first child's size: a zero-height first child disables regular snapping.
            std::vector<int> heights(20, 100);
            heights[0] = 0;
            auto sv = LoadStack(330, true, heights);
            VERIFY_IS_NOT_NULL(sv);
            if (!sv) return;
            VerifyViewportAndExtent(sv, 330, 1900);
            RunVerticalSteps(sv, {
                { SnapType::Mandatory, SnapAlign::Center, 130, 130 },
                { SnapType::Mandatory, SnapAlign::Near, 170, 170 },
            });
        }
        {
            // 300px items in a 200px viewport: the item centers are still aligned with the viewport center.
            auto sv = LoadStack(200, true, std::vector<int>(10, 300));
            VERIFY_IS_NOT_NULL(sv);
            if (!sv) return;
            VerifyViewportAndExtent(sv, 200, 3000);
            RunVerticalSteps(sv, {
                { SnapType::Mandatory, SnapAlign::Center, 400, 350 },
                { SnapType::Mandatory, SnapAlign::Center, 1000, 950 },
            });
        }
    }

    void ScrollViewerSnapPointsCoverageIntegrationTests::ZoomSnapPointsAdjustNonAnimatedZoom()
    {
        TestCleanupWrapper cleanup;
        auto sv = LoadContent<xaml_controls::ScrollViewer>(
            L"<ScrollViewer xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'"
            L" ZoomMode='Enabled' MinZoomFactor='0.5' MaxZoomFactor='3' HorizontalScrollBarVisibility='Auto'>"
            L"<Border Width='400' Height='600' Background='Gray'/></ScrollViewer>");
        VERIFY_IS_NOT_NULL(sv);
        if (!sv) return;

        // 0.25 and 3.25 lie outside [MinZoomFactor, MaxZoomFactor] and must never be selected.
        RunOnUIThread([&]()
        {
            for (float point : { 0.25f, 1.0f, 2.0f, 3.25f })
            {
                sv->ZoomSnapPoints->Append(point);
            }
        });

        struct ZoomStep { SnapType type; float target; float expected; };
        const ZoomStep steps[] = {
            { SnapType::Mandatory, 1.6f, 2.0f },
            // 0.3 is clamped to 0.5: 1 is the closest point in range (0.25 is not).
            { SnapType::Mandatory, 0.3f, 1.0f },
            // 3.5 is clamped to 3: 2 is the closest point in range (3.25 is not).
            { SnapType::Mandatory, 3.5f, 2.0f },
            { SnapType::MandatorySingle, 1.2f, 1.0f },
            { SnapType::None, 1.6f, 1.6f },
        };
        for (const auto& step : steps)
        {
            RunOnUIThread([&]() { sv->ZoomSnapPointsType = step.type; });
            LOG_OUTPUT(L"ZoomSnapPointsType=%d: ChangeView(null, null, %.2f, true)", static_cast<int>(step.type), step.target);
            VERIFY_IS_TRUE(ChangeViewAndWait(sv, nullptr, nullptr, step.target, true /*disableAnimation*/));
            const auto view = ReadView(sv);
            VerifyNear(step.expected, view.zoomFactor, L"ZoomFactor", Tolerance);
            VerifyNear(0, view.horizontalOffset, L"HorizontalOffset", Tolerance);
            VerifyNear(0, view.verticalOffset, L"VerticalOffset", Tolerance);
        }

        // An animated request for the current view (zoom 1) that violates the mandatory zoom snap point {2} still changes the view.
        RunOnUIThread([&]() { sv->ZoomSnapPoints->Clear(); sv->ZoomSnapPoints->Append(2.0f); });
        VERIFY_IS_TRUE(ChangeViewAndWait(sv, nullptr, nullptr, 1.0f, true /*disableAnimation*/));
        VerifyNear(1, ReadView(sv).zoomFactor, L"ZoomFactor before the animated request", Tolerance);
        RunOnUIThread([&]() { sv->ZoomSnapPointsType = SnapType::Mandatory; });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(ChangeViewAndWait(sv, nullptr, nullptr, 1.0f, false /*disableAnimation*/));
        VerifyNear(2, ReadView(sv).zoomFactor, L"ZoomFactor after the animated request", Tolerance);
    }

    void ScrollViewerSnapPointsCoverageIntegrationTests::ZoomChangeRefreshesAlignedScrollSnapPoints()
    {
        TestCleanupWrapper cleanup;
        // Along: alignment for the stacking axis; cross: for the other axis (no snap points there).
        struct Pass { SnapAlign cross; SnapAlign along; float zoom; double afterZoom; double target; double expected; };
        const Pass passes[] = {
            // Center at zoom 2: item 2's zoomed center (500) - 165 => 335 (unzoomed points would give 385).
            // The zoom request itself keeps the view on a mandatory snap point: item 1 (zoomed center 300) => 135.
            { SnapAlign::Far, SnapAlign::Center, 2.0f, 135, 400, 335 },
            // Far at zoom 1.5: item 4's zoomed bottom (750) - 330 => 420 (unzoomed points would give 370).
            // From 335, item 3's zoomed bottom (600) => 270 is the closest Far snap point.
            { SnapAlign::Center, SnapAlign::Far, 1.5f, 270, 400, 420 },
        };
        // The vertical stack, then the mirrored horizontal stack: both axes refresh their snap points on zoom changes.
        for (bool horizontal : { false, true })
        {
            auto sv = LoadStack(330, false, std::vector<int>(20, 100),
                L"ZoomMode='Enabled' HorizontalScrollBarVisibility='Auto' HorizontalSnapPointsType='Mandatory' VerticalSnapPointsType='Mandatory'", horizontal);
            VERIFY_IS_NOT_NULL(sv);
            if (!sv) return;
            for (const auto& pass : passes)
            {
                RunOnUIThread([&]()
                {
                    sv->HorizontalSnapPointsAlignment = horizontal ? pass.along : pass.cross;
                    sv->VerticalSnapPointsAlignment = horizontal ? pass.cross : pass.along;
                });
                TestServices::WindowHelper->WaitForIdle();
                VERIFY_IS_TRUE(ChangeViewAndWait(sv, nullptr, nullptr, pass.zoom, true /*disableAnimation*/));
                auto view = ReadView(sv);
                LOG_OUTPUT(L"After zoom: (%.3f, %.3f, %.3f)", view.horizontalOffset, view.verticalOffset, view.zoomFactor);
                VERIFY_ARE_EQUAL(pass.zoom, view.zoomFactor);
                VerifyNear(pass.afterZoom, horizontal ? view.horizontalOffset : view.verticalOffset, L"Offset after the zoom change", Tolerance);

                Platform::IBox<double>^ target = pass.target;
                VERIFY_IS_TRUE(ChangeViewAndWait(sv, horizontal ? target : nullptr, horizontal ? nullptr : target, nullptr, false /*disableAnimation*/));
                view = ReadView(sv);
                LOG_OUTPUT(L"Animated: (%.3f, %.3f, %.3f)", view.horizontalOffset, view.verticalOffset, view.zoomFactor);
                VerifyNear(pass.expected, horizontal ? view.horizontalOffset : view.verticalOffset, L"Offset after animated ChangeView", Tolerance);
                VERIFY_ARE_EQUAL(pass.zoom, view.zoomFactor);
            }
        }
    }

    void ScrollViewerSnapPointsCoverageIntegrationTests::VirtualizedListLogicalOffsetSnapsToWholeItems()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ListBox^ listBox = nullptr;
        xaml_controls::ScrollViewer^ sv = nullptr;
        double earlyOffset = -1;
        RunOnUIThread([&]()
        {
            listBox = safe_cast<xaml_controls::ListBox^>(xaml_markup::XamlReader::Load(
                L"<ListBox xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='300' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<ListBox.ItemContainerStyle><Style TargetType='ListBoxItem'><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/>"
                L"<Setter Property='Padding' Value='0'/></Style></ListBox.ItemContainerStyle></ListBox>"));
            for (int i = 0; i < 100; i++)
            {
                listBox->Items->Append(ref new Platform::String(std::to_wstring(i).c_str()));
            }
            TestServices::WindowHelper->WindowContent = listBox;
            listBox->UpdateLayout();
            sv = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(listBox, L"ScrollViewer"));
            if (sv)
            {
                // Requested before the ScrollViewer looked up its snap points provider.
                sv->VerticalSnapPointsType = SnapType::Mandatory;
                sv->ChangeView(nullptr, 3.0, nullptr, true /*disableAnimation*/);
            }
        });
        VERIFY_IS_NOT_NULL(sv);
        if (!sv) return;
        TestServices::WindowHelper->WaitForIdle();
        earlyOffset = ReadView(sv).verticalOffset;
        VerifyNear(3, earlyOffset, L"VerticalOffset (items) after the early request", Tolerance);

        RunVerticalSteps(sv, {
            // Near: truncated to the item boundary.
            { SnapType::Mandatory, SnapAlign::Near, 7.6, 7 },
            // Within the 1e-5 rounding tolerance below item 5: not truncated to 4.
            { SnapType::Mandatory, SnapAlign::Near, 4.999995, 4.999995 },
            // Non-Near alignment: logical offsets are not adjusted.
            { SnapType::Mandatory, SnapAlign::Center, 3.6, 3.6 },
        });
    }

    void ScrollViewerSnapPointsCoverageIntegrationTests::SnapPointJustBeyondFarEdgeClampsToScrollableHeight()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ScrollViewer^ sv = nullptr;
        SnapPointsCoverageEdgePanel^ panel = nullptr;
        RunOnUIThread([&]()
        {
            sv = ref new xaml_controls::ScrollViewer();
            sv->Width = 400;
            sv->Height = 200;
            sv->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            sv->VerticalAlignment = xaml::VerticalAlignment::Top;
            sv->VerticalSnapPointsType = SnapType::Mandatory;
            panel = ref new SnapPointsCoverageEdgePanel();
            panel->Height = 300;
            // Far alignment: offset = point - viewport (200). The last point is ScrollableHeight (100) plus a float rounding error (< 1e-4).
            // Near alignment is not used: ScrollViewer::GetScrollSnapPoints passes a zero viewport size for Near, so the far-edge
            // tolerance compares against the extent and a Near point just beyond ScrollableHeight is dropped (lands on 50).
            // Once fixed, the same scenario with Near-aligned points {0, 50, 100.00005} should land on 100.
            panel->LastSnapPoint = 300.00005f;
            sv->Content = panel;
            TestServices::WindowHelper->WindowContent = sv;
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyViewportAndExtent(sv, 200, 300);

        RunVerticalSteps(sv, { { SnapType::Mandatory, SnapAlign::Far, 1000, 100 } });

        // A point clearly beyond the far edge is not reachable: 50 is the closest valid snap point.
        RunOnUIThread([&]() { panel->LastSnapPoint = 300.01f; });
        RunVerticalSteps(sv, { { SnapType::Mandatory, SnapAlign::Far, 1000, 50 } });
    }

} } } } } }