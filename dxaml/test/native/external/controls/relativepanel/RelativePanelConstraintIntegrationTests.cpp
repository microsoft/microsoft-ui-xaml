// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RelativePanelConstraintIntegrationTests.h"

#include <DisableErrorReportingScopeGuard.h>
#include <ControlHelper.h>
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RelativePanel {

    namespace
    {
        Platform::String^ PanelMarkup(Platform::String^ panelAttributes, Platform::String^ children)
        {
            auto markup = ref new Platform::String(
                L"<RelativePanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' UseLayoutRounding='False' ");
            return markup + panelAttributes + L">" + children + L"</RelativePanel>";
        }

        // Name of the i-th child in VerifyEmptyStringConstraintsAreIgnored.
        Platform::String^ ChildName(unsigned int index)
        {
            auto name = ref new Platform::String(L"e");
            return name + index.ToString();
        }

        xaml_controls::RelativePanel^ LoadPanel(Platform::String^ panelAttributes, Platform::String^ children)
        {
            return safe_cast<xaml_controls::RelativePanel^>(xaml_markup::XamlReader::Load(PanelMarkup(panelAttributes, children)));
        }

        xaml_controls::RelativePanel^ LoadPanel(const wchar_t* panelAttributes, Platform::String^ children)
        {
            return LoadPanel(ref new Platform::String(panelAttributes), children);
        }

        xaml::FrameworkElement^ GetChild(xaml_controls::RelativePanel^ panel, Platform::String^ name)
        {
            auto element = safe_cast<xaml::FrameworkElement^>(panel->FindName(name));
            VERIFY_IS_NOT_NULL(element);
            return element;
        }

        // Verifies the element's offset relative to the panel and its rendered size.
        void VerifyBounds(xaml_controls::RelativePanel^ panel, Platform::String^ name, double x, double y, double width, double height)
        {
            auto element = GetChild(panel, name);
            const auto offset = element->TransformToVisual(panel)->TransformPoint(wf::Point(0, 0));
            LOG_OUTPUT(L"%s: (%.1f, %.1f) %.1fx%.1f, expected (%.1f, %.1f) %.1fx%.1f",
                name->Data(), offset.X, offset.Y, element->ActualWidth, element->ActualHeight, x, y, width, height);
            VERIFY_ARE_EQUAL(static_cast<float>(x), offset.X);
            VERIFY_ARE_EQUAL(static_cast<float>(y), offset.Y);
            VERIFY_ARE_EQUAL(width, element->ActualWidth);
            VERIFY_ARE_EQUAL(height, element->ActualHeight);
        }

        void ShowPanel(xaml_controls::RelativePanel^ panel)
        {
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = panel;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        const wchar_t* const c_fixedPanel = L"Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'";
        const wchar_t* const c_autoPanel = L"HorizontalAlignment='Left' VerticalAlignment='Top'";

        // Border 5,6,7,8 and padding 10,20,30,40: in a 400x300 panel the content rectangle is (15, 26) 348x226.
        const wchar_t* const c_chrome = L" BorderBrush='Black' BorderThickness='5,6,7,8' Padding='10,20,30,40'";

        Platform::String^ Concat(const wchar_t* first, const wchar_t* second)
        {
            auto result = ref new Platform::String(first);
            return result + ref new Platform::String(second);
        }

        // One sibling-reference attached property and where a 40x20 child lands when it references the
        // 100x60 anchor at (150, 120) in a 400x300 panel.
        struct SiblingConstraint
        {
            const wchar_t* name;
            xaml::DependencyProperty^ (*property)();
            double expectedX;
            double expectedY;
        };

        const SiblingConstraint c_siblingConstraints[] =
        {
            { L"LeftOf",                    []() { return xaml_controls::RelativePanel::LeftOfProperty; },                    110, 0 },
            { L"Above",                     []() { return xaml_controls::RelativePanel::AboveProperty; },                     0, 100 },
            { L"RightOf",                   []() { return xaml_controls::RelativePanel::RightOfProperty; },                   250, 0 },
            { L"Below",                     []() { return xaml_controls::RelativePanel::BelowProperty; },                     0, 180 },
            { L"AlignHorizontalCenterWith", []() { return xaml_controls::RelativePanel::AlignHorizontalCenterWithProperty; }, 180, 0 },
            { L"AlignVerticalCenterWith",   []() { return xaml_controls::RelativePanel::AlignVerticalCenterWithProperty; },   0, 140 },
            { L"AlignLeftWith",             []() { return xaml_controls::RelativePanel::AlignLeftWithProperty; },             150, 0 },
            { L"AlignTopWith",              []() { return xaml_controls::RelativePanel::AlignTopWithProperty; },              0, 120 },
            { L"AlignRightWith",            []() { return xaml_controls::RelativePanel::AlignRightWithProperty; },            210, 0 },
            { L"AlignBottomWith",           []() { return xaml_controls::RelativePanel::AlignBottomWithProperty; },           0, 160 },
        };

    }

    bool RelativePanelConstraintIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RelativePanelConstraintIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RelativePanelConstraintIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RelativePanelConstraintIntegrationTests::VerifyAlignEdgesWithSibling()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));

        xaml_controls::RelativePanel^ panel = nullptr;

        RunOnUIThread([&]()
        {
            // 'a' is anchored to the bottom-right corner and 'b' to the center, so every edge alignment
            // produces a position that differs from the unconstrained (0, 0).
            panel = LoadPanel(c_fixedPanel,
                L"<Rectangle x:Name='a' Width='100' Height='60' Fill='Red' RelativePanel.AlignRightWithPanel='True' RelativePanel.AlignBottomWithPanel='True'/>"
                L"<Rectangle x:Name='b' Width='80' Height='40' Fill='Green' RelativePanel.AlignHorizontalCenterWithPanel='True' RelativePanel.AlignVerticalCenterWithPanel='True'/>"
                L"<Rectangle x:Name='t1' Width='40' Height='20' Fill='Blue' RelativePanel.AlignLeftWith='a'/>"
                L"<Rectangle x:Name='t2' Width='40' Height='20' Fill='Blue' RelativePanel.AlignTopWith='a'/>"
                L"<Rectangle x:Name='t3' Width='40' Height='20' Fill='Blue' RelativePanel.AlignRightWith='a' RelativePanel.AlignBottomWith='a'/>"
                L"<Rectangle x:Name='t4' Height='20' Fill='Blue' RelativePanel.AlignLeftWith='a' RelativePanel.AlignRightWith='a'/>"
                L"<Rectangle x:Name='t5' Width='20' Fill='Blue' RelativePanel.AlignTopWith='a' RelativePanel.AlignBottomWith='a'/>");
        });
        ShowPanel(panel);

        LOG_OUTPUT(L"Constraints that reference 'a' by name.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"a", 300, 240, 100, 60);
            VerifyBounds(panel, L"b", 160, 130, 80, 40);
            VerifyBounds(panel, L"t1", 300, 0, 40, 20);
            VerifyBounds(panel, L"t2", 0, 240, 40, 20);
            VerifyBounds(panel, L"t3", 360, 280, 40, 20);
            VerifyBounds(panel, L"t4", 300, 0, 100, 20);
            VerifyBounds(panel, L"t5", 0, 240, 20, 60);

            auto b = GetChild(panel, L"b");
            xaml_controls::RelativePanel::SetAlignLeftWith(GetChild(panel, L"t1"), b);
            xaml_controls::RelativePanel::SetAlignTopWith(GetChild(panel, L"t2"), b);
            xaml_controls::RelativePanel::SetAlignRightWith(GetChild(panel, L"t3"), b);
            xaml_controls::RelativePanel::SetAlignBottomWith(GetChild(panel, L"t3"), b);
            xaml_controls::RelativePanel::SetAlignLeftWith(GetChild(panel, L"t4"), b);
            xaml_controls::RelativePanel::SetAlignRightWith(GetChild(panel, L"t4"), b);
            xaml_controls::RelativePanel::SetAlignTopWith(GetChild(panel, L"t5"), b);
            xaml_controls::RelativePanel::SetAlignBottomWith(GetChild(panel, L"t5"), b);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(b, xaml_controls::RelativePanel::GetAlignLeftWith(GetChild(panel, L"t1"))));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Constraints re-targeted to 'b' by element reference.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"t1", 160, 0, 40, 20);
            VerifyBounds(panel, L"t2", 0, 130, 40, 20);
            VerifyBounds(panel, L"t3", 200, 150, 40, 20);
            VerifyBounds(panel, L"t4", 160, 0, 80, 20);
            VerifyBounds(panel, L"t5", 0, 130, 20, 40);

            xaml_controls::RelativePanel::SetAlignLeftWith(GetChild(panel, L"t1"), nullptr);
            xaml_controls::RelativePanel::SetAlignTopWith(GetChild(panel, L"t2"), nullptr);
            // Only one edge of t3 remains constrained.
            xaml_controls::RelativePanel::SetAlignRightWith(GetChild(panel, L"t3"), nullptr);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Cleared constraints fall back to the panel's top-left corner.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"t1", 0, 0, 40, 20);
            VerifyBounds(panel, L"t2", 0, 0, 40, 20);
            VerifyBounds(panel, L"t3", 0, 150, 40, 20);
            VerifyBounds(panel, L"a", 300, 240, 100, 60);
            VERIFY_IS_NULL(xaml_controls::RelativePanel::GetAlignLeftWith(GetChild(panel, L"t1")));

            panel = LoadPanel(c_autoPanel,
                L"<Rectangle x:Name='a' Width='100' Height='60' Fill='Red'/>"
                L"<Rectangle x:Name='t' Width='40' Height='20' Fill='Blue' RelativePanel.AlignRightWith='a' RelativePanel.Below='a'/>"
                L"<Rectangle x:Name='u' Width='30' Height='30' Fill='Blue' RelativePanel.AlignBottomWith='a' RelativePanel.RightOf='a'/>"
                L"<Rectangle x:Name='v' Width='20' Height='10' Fill='Blue' RelativePanel.AlignLeftWith='u' RelativePanel.AlignTopWith='u'/>");
        });
        ShowPanel(panel);

        LOG_OUTPUT(L"An auto-sized panel sizes to the extent of the aligned children.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"a", 0, 0, 100, 60);
            VerifyBounds(panel, L"t", 60, 60, 40, 20);
            VerifyBounds(panel, L"u", 100, 30, 30, 30);
            VerifyBounds(panel, L"v", 100, 30, 20, 10);
            VERIFY_ARE_EQUAL(130.0f, panel->DesiredSize.Width);
            VERIFY_ARE_EQUAL(80.0f, panel->DesiredSize.Height);
            VERIFY_ARE_EQUAL(130.0, panel->ActualWidth);
            VERIFY_ARE_EQUAL(80.0, panel->ActualHeight);
        });
    }

    void RelativePanelConstraintIntegrationTests::VerifyAlignCentersWithSibling()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));

        xaml_controls::RelativePanel^ panel = nullptr;

        RunOnUIThread([&]()
        {
            panel = LoadPanel(c_fixedPanel,
                L"<Rectangle x:Name='a' Width='120' Height='80' Fill='Red' RelativePanel.AlignRightWithPanel='True' RelativePanel.AlignBottomWithPanel='True'/>"
                L"<Rectangle x:Name='b' Width='60' Height='100' Fill='Green'/>"
                L"<Rectangle x:Name='c1' Width='40' Height='20' Fill='Blue' RelativePanel.AlignHorizontalCenterWith='a'/>"
                L"<Rectangle x:Name='c2' Width='40' Height='20' Fill='Blue' RelativePanel.AlignVerticalCenterWith='a'/>"
                L"<Rectangle x:Name='c3' Width='40' Height='20' Fill='Blue' RelativePanel.AlignHorizontalCenterWith='a' RelativePanel.AlignVerticalCenterWith='a'/>"
                L"<Rectangle x:Name='c4' Width='40' Height='20' Fill='Blue' RelativePanel.AlignHorizontalCenterWith='a' RelativePanel.AlignLeftWithPanel='True'"
                L"           RelativePanel.AlignVerticalCenterWith='a' RelativePanel.AlignBottomWithPanel='True'/>");
        });
        ShowPanel(panel);

        LOG_OUTPUT(L"Centering on 'a' (120x80 at 280,220) by name.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"a", 280, 220, 120, 80);
            VerifyBounds(panel, L"b", 0, 0, 60, 100);
            VerifyBounds(panel, L"c1", 320, 0, 40, 20);
            VerifyBounds(panel, L"c2", 0, 250, 40, 20);
            VerifyBounds(panel, L"c3", 320, 250, 40, 20);
            // An edge alignment with the panel wins over the center alignment on the same axis.
            VerifyBounds(panel, L"c4", 0, 280, 40, 20);

            auto b = GetChild(panel, L"b");
            xaml_controls::RelativePanel::SetAlignHorizontalCenterWith(GetChild(panel, L"c1"), b);
            xaml_controls::RelativePanel::SetAlignVerticalCenterWith(GetChild(panel, L"c2"), b);
            xaml_controls::RelativePanel::SetAlignHorizontalCenterWith(GetChild(panel, L"c3"), b);
            xaml_controls::RelativePanel::SetAlignVerticalCenterWith(GetChild(panel, L"c3"), b);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(b, xaml_controls::RelativePanel::GetAlignVerticalCenterWith(GetChild(panel, L"c3"))));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Centering on 'b' (60x100 at 0,0) by element reference.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"c1", 10, 0, 40, 20);
            VerifyBounds(panel, L"c2", 0, 40, 40, 20);
            VerifyBounds(panel, L"c3", 10, 40, 40, 20);
            VerifyBounds(panel, L"c4", 0, 280, 40, 20);

            panel = LoadPanel(c_autoPanel,
                L"<Rectangle x:Name='a' Width='120' Height='80' Fill='Red'/>"
                L"<Rectangle x:Name='c' Width='40' Height='20' Fill='Blue' RelativePanel.AlignHorizontalCenterWith='a' RelativePanel.Below='a'/>"
                L"<Rectangle x:Name='d' Width='30' Height='40' Fill='Blue' RelativePanel.AlignVerticalCenterWith='a' RelativePanel.RightOf='a'/>");
        });
        ShowPanel(panel);

        LOG_OUTPUT(L"An auto-sized panel sizes to the extent of the centered children.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"a", 0, 0, 120, 80);
            VerifyBounds(panel, L"c", 40, 80, 40, 20);
            VerifyBounds(panel, L"d", 120, 20, 30, 40);
            VERIFY_ARE_EQUAL(150.0f, panel->DesiredSize.Width);
            VERIFY_ARE_EQUAL(100.0f, panel->DesiredSize.Height);
        });
    }

    void RelativePanelConstraintIntegrationTests::VerifyAlignWithPanelEdgesAndCenters()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));

        xaml_controls::RelativePanel^ panel = nullptr;

        RunOnUIThread([&]()
        {
            panel = LoadPanel(Concat(c_fixedPanel, c_chrome),
                L"<Rectangle x:Name='p1' Width='40' Height='20' Fill='Blue' RelativePanel.AlignLeftWithPanel='True' RelativePanel.AlignTopWithPanel='True'/>"
                L"<Rectangle x:Name='p2' Width='40' Height='20' Fill='Blue' RelativePanel.AlignBottomWithPanel='True'/>"
                L"<Rectangle x:Name='p3' Width='40' Height='20' Fill='Blue' RelativePanel.AlignHorizontalCenterWithPanel='True'/>"
                L"<Rectangle x:Name='p4' Width='40' Height='20' Fill='Blue' RelativePanel.AlignVerticalCenterWithPanel='True'/>"
                L"<Rectangle x:Name='p5' Height='20' Fill='Blue' RelativePanel.AlignLeftWithPanel='True' RelativePanel.AlignRightWithPanel='True'/>"
                L"<Rectangle x:Name='p6' Width='20' Fill='Blue' RelativePanel.AlignTopWithPanel='True' RelativePanel.AlignBottomWithPanel='True'/>"
                L"<Rectangle x:Name='p7' Width='40' Height='20' Fill='Blue' RelativePanel.AlignRightWithPanel='True' RelativePanel.AlignBottomWithPanel='True'/>"
                L"<Rectangle x:Name='p8' Width='40' Height='20' Fill='Blue' RelativePanel.AlignLeftWithPanel='False' RelativePanel.AlignTopWithPanel='False'"
                L"           RelativePanel.AlignHorizontalCenterWithPanel='False' RelativePanel.AlignVerticalCenterWithPanel='False'/>"
                L"<Rectangle x:Name='p9' Width='40' Height='20' Fill='Blue' RelativePanel.AlignHorizontalCenterWithPanel='True' RelativePanel.AlignVerticalCenterWithPanel='True'/>");
        });
        ShowPanel(panel);

        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"p1", 15, 26, 40, 20);
            VerifyBounds(panel, L"p2", 15, 232, 40, 20);
            VerifyBounds(panel, L"p3", 169, 26, 40, 20);
            VerifyBounds(panel, L"p4", 15, 129, 40, 20);
            VerifyBounds(panel, L"p5", 15, 26, 348, 20);
            VerifyBounds(panel, L"p6", 15, 26, 20, 226);
            VerifyBounds(panel, L"p7", 323, 232, 40, 20);
            VerifyBounds(panel, L"p8", 15, 26, 40, 20);
            VerifyBounds(panel, L"p9", 169, 129, 40, 20);

            VERIFY_IS_TRUE(xaml_controls::RelativePanel::GetAlignBottomWithPanel(GetChild(panel, L"p2")));
            VERIFY_IS_FALSE(xaml_controls::RelativePanel::GetAlignLeftWithPanel(GetChild(panel, L"p8")));

            xaml_controls::RelativePanel::SetAlignBottomWithPanel(GetChild(panel, L"p2"), false);
            xaml_controls::RelativePanel::SetAlignHorizontalCenterWithPanel(GetChild(panel, L"p3"), false);
            xaml_controls::RelativePanel::SetAlignVerticalCenterWithPanel(GetChild(panel, L"p9"), false);
            xaml_controls::RelativePanel::SetAlignLeftWithPanel(GetChild(panel, L"p5"), false);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Switching the alignments to False returns the children to the content origin.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"p2", 15, 26, 40, 20);
            VerifyBounds(panel, L"p3", 15, 26, 40, 20);
            VerifyBounds(panel, L"p9", 169, 26, 40, 20);
            // With only the right edge anchored, the auto-width rectangle collapses at the right edge.
            VerifyBounds(panel, L"p5", 363, 26, 0, 20);

            panel = LoadPanel(Concat(c_autoPanel, c_chrome),
                L"<Rectangle x:Name='q1' Width='40' Height='20' Fill='Blue' RelativePanel.AlignHorizontalCenterWithPanel='True' RelativePanel.AlignBottomWithPanel='True'/>");
        });
        ShowPanel(panel);

        LOG_OUTPUT(L"An auto-sized panel adds its border and padding to the children's extent.");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(92.0f, panel->DesiredSize.Width);
            VERIFY_ARE_EQUAL(94.0f, panel->DesiredSize.Height);
            VerifyBounds(panel, L"q1", 15, 26, 40, 20);
        });
    }

    void RelativePanelConstraintIntegrationTests::VerifyEmptyStringConstraintsAreIgnored()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));

        xaml_controls::RelativePanel^ panel = nullptr;
        const unsigned int constraintCount = ARRAYSIZE(c_siblingConstraints);

        RunOnUIThread([&]()
        {
            auto children = ref new Platform::String(
                L"<Rectangle x:Name='a' Width='100' Height='60' Fill='Red' RelativePanel.AlignHorizontalCenterWithPanel='True' RelativePanel.AlignVerticalCenterWithPanel='True'/>");
            for (unsigned int i = 0; i < constraintCount; ++i)
            {
                children = children + L"<Rectangle x:Name='";
                children = children + ChildName(i);
                children = children + L"' Width='40' Height='20' Fill='Blue' RelativePanel.";
                children = children + ref new Platform::String(c_siblingConstraints[i].name);
                children = children + L"=''/>";
            }
            panel = LoadPanel(c_fixedPanel, children);
        });
        ShowPanel(panel);

        LOG_OUTPUT(L"Empty names from markup leave every child unconstrained.");
        RunOnUIThread([&]()
        {
            VerifyBounds(panel, L"a", 150, 120, 100, 60);
            for (unsigned int i = 0; i < constraintCount; ++i)
            {
                LOG_OUTPUT(L"RelativePanel.%s=''", c_siblingConstraints[i].name);
                auto child = GetChild(panel, ChildName(i));
                VERIFY_IS_FALSE(ControlHelper::AreSameObject(xaml::DependencyProperty::UnsetValue, child->ReadLocalValue(c_siblingConstraints[i].property())));
                VerifyBounds(panel, ChildName(i), 0, 0, 40, 20);
            }

            auto a = GetChild(panel, L"a");
            for (unsigned int i = 0; i < constraintCount; ++i)
            {
                GetChild(panel, ChildName(i))->SetValue(c_siblingConstraints[i].property(), a);
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Referencing 'a' moves every child relative to it.");
        RunOnUIThread([&]()
        {
            for (unsigned int i = 0; i < constraintCount; ++i)
            {
                LOG_OUTPUT(L"RelativePanel.%s=a", c_siblingConstraints[i].name);
                VerifyBounds(panel, ChildName(i), c_siblingConstraints[i].expectedX, c_siblingConstraints[i].expectedY, 40, 20);
            }

            // A boxed empty string replaces the element reference.
            for (unsigned int i = 0; i < constraintCount; ++i)
            {
                GetChild(panel, ChildName(i))->SetValue(c_siblingConstraints[i].property(), ::Windows::Foundation::PropertyValue::CreateString(L""));
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Empty strings set in code leave every child unconstrained again.");
        RunOnUIThread([&]()
        {
            for (unsigned int i = 0; i < constraintCount; ++i)
            {
                LOG_OUTPUT(L"RelativePanel.%s=String.Empty", c_siblingConstraints[i].name);
                auto child = GetChild(panel, ChildName(i));
                VERIFY_IS_FALSE(ControlHelper::AreSameObject(xaml::DependencyProperty::UnsetValue, child->ReadLocalValue(c_siblingConstraints[i].property())));
                VerifyBounds(panel, ChildName(i), 0, 0, 40, 20);
            }
            VerifyBounds(panel, L"a", 150, 120, 100, 60);
        });

        LOG_OUTPUT(L"Unlike an empty string, an unknown name fails the measure pass.");
        {
            DisableErrorReportingScopeGuard disableErrors;

            RunOnUIThread([&]()
            {
                auto detached = LoadPanel(c_autoPanel,
                    L"<Rectangle x:Name='x0' Width='40' Height='20'/>"
                    L"<Rectangle x:Name='x1' Width='40' Height='20' RelativePanel.AlignLeftWith='missing'/>");

                VERIFY_THROWS_WINRT(detached->Measure(wf::Size(400, 400)), Platform::Exception^);
            });

            TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
        }
    }

    void RelativePanelConstraintIntegrationTests::VerifyAutoSizedPanelIncludesAlignedChildrenLargerThanAnchors()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));

        // Each panel has one anchor 'a' and one child 'c' that is aligned with it and extends beyond it. Nothing else
        // references 'a', so the panel's extent is determined by 'c'. A child is measured within the space its constraints
        // leave it (for example a child aligned with a's bottom cannot extend above the panel), so anchors that the larger
        // child extends past on their top or left side are aligned with the panel to leave that space.
        struct AlignedChildCase
        {
            const wchar_t* description;
            const wchar_t* children;
            float desiredWidth;
            float desiredHeight;
            double anchorX;
            double anchorY;
            double anchorWidth;
            double anchorHeight;
            double childX;
            double childY;
            double childWidth;
            double childHeight;
        };

        const AlignedChildCase cases[] =
        {
            // 'c' starts at a's left edge and is 50 wider than 'a'.
            { L"AlignLeftWith a wider child",
              L"<Rectangle x:Name='a' Width='100' Height='60' Fill='Red'/>"
              L"<Rectangle x:Name='c' Width='150' Height='20' Fill='Blue' RelativePanel.AlignLeftWith='a'/>",
              150.0f, 60.0f, 0, 0, 100, 60, 0, 0, 150, 20 },
            // 'c' starts at a's top edge and is 90 taller than 'a'.
            { L"AlignTopWith a taller child",
              L"<Rectangle x:Name='a' Width='100' Height='60' Fill='Red'/>"
              L"<Rectangle x:Name='c' Width='20' Height='150' Fill='Blue' RelativePanel.AlignTopWith='a'/>",
              100.0f, 150.0f, 0, 0, 100, 60, 0, 0, 20, 150 },
            // 'a' sits at the panel's bottom; 'c' ends at a's bottom edge and extends 90 above it.
            { L"AlignBottomWith a taller child",
              L"<Rectangle x:Name='a' Width='100' Height='60' Fill='Red' RelativePanel.AlignBottomWithPanel='True'/>"
              L"<Rectangle x:Name='c' Width='20' Height='150' Fill='Blue' RelativePanel.AlignBottomWith='a'/>",
              100.0f, 150.0f, 0, 90, 100, 60, 0, 0, 20, 150 },
            // 'a' is centered in the panel; 'c' is centered on 'a' and extends 20 beyond each side.
            { L"AlignHorizontalCenterWith a wider child",
              L"<Rectangle x:Name='a' Width='120' Height='40' Fill='Red' RelativePanel.AlignHorizontalCenterWithPanel='True'/>"
              L"<Rectangle x:Name='c' Width='160' Height='20' Fill='Blue' RelativePanel.AlignHorizontalCenterWith='a'/>",
              160.0f, 40.0f, 20, 0, 120, 40, 0, 0, 160, 20 },
            // 'a' is centered in the panel; 'c' is centered on 'a' and extends 20 beyond its top and bottom.
            { L"AlignVerticalCenterWith a taller child",
              L"<Rectangle x:Name='a' Width='40' Height='80' Fill='Red' RelativePanel.AlignVerticalCenterWithPanel='True'/>"
              L"<Rectangle x:Name='c' Width='20' Height='120' Fill='Blue' RelativePanel.AlignVerticalCenterWith='a'/>",
              40.0f, 120.0f, 0, 20, 40, 80, 0, 0, 20, 120 },
        };
        for (const auto& testCase : cases)
        {
            LOG_OUTPUT(L"%s", testCase.description);
            xaml_controls::RelativePanel^ panel = nullptr;

            RunOnUIThread([&]()
            {
                panel = LoadPanel(c_autoPanel, ref new Platform::String(testCase.children));
            });
            ShowPanel(panel);

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"DesiredSize %.1fx%.1f, expected %.1fx%.1f",
                    panel->DesiredSize.Width, panel->DesiredSize.Height, testCase.desiredWidth, testCase.desiredHeight);
                VERIFY_ARE_EQUAL(testCase.desiredWidth, panel->DesiredSize.Width);
                VERIFY_ARE_EQUAL(testCase.desiredHeight, panel->DesiredSize.Height);
                VERIFY_ARE_EQUAL(static_cast<double>(testCase.desiredWidth), panel->ActualWidth);
                VERIFY_ARE_EQUAL(static_cast<double>(testCase.desiredHeight), panel->ActualHeight);

                VerifyBounds(panel, L"a", testCase.anchorX, testCase.anchorY, testCase.anchorWidth, testCase.anchorHeight);
                VerifyBounds(panel, L"c", testCase.childX, testCase.childY, testCase.childWidth, testCase.childHeight);
            });
        }
    }

} } } } } }