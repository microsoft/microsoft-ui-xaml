// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RelativePanelGraphAccumulationIntegrationTests.h"

#include <ControlHelper.h>
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>

#include <map>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RelativePanel {

    namespace
    {
        // The relations are described once, along the "main" axis, and are mapped to the horizontal or to the vertical
        // attached properties, so every graph is verified along both axes with the same expected numbers.
        enum class Relation
        {
            NearOf,             // LeftOf / Above: this child lies before the target.
            FarOf,              // RightOf / Below: this child lies after the target.
            AlignNearWith,      // AlignLeftWith / AlignTopWith
            AlignFarWith,       // AlignRightWith / AlignBottomWith
            AlignCenterWith,    // AlignHorizontalCenterWith / AlignVerticalCenterWith
            NearWithPanel,      // AlignLeftWithPanel / AlignTopWithPanel
            FarWithPanel,       // AlignRightWithPanel / AlignBottomWithPanel
            CenterWithPanel,    // AlignHorizontalCenterWithPanel / AlignVerticalCenterWithPanel
        };

        struct Edge
        {
            Relation relation;
            const wchar_t* target; // nullptr for the "with panel" relations.
        };

        struct GraphChild
        {
            const wchar_t* name;
            int mainSize;
            std::vector<Edge> edges;
            double expectedOffset; // offset along the main axis within the panel.
            double expectedSize;   // arranged size along the main axis.
        };

        struct GraphCase
        {
            const wchar_t* description;
            std::vector<GraphChild> children;
            double expectedPanelMainSize;
        };

        constexpr int c_crossSize = 20;

        const wchar_t* AttributeName(Relation relation, bool vertical)
        {
            static const wchar_t* const horizontal[] =
            {
                L"RelativePanel.LeftOf", L"RelativePanel.RightOf", L"RelativePanel.AlignLeftWith", L"RelativePanel.AlignRightWith",
                L"RelativePanel.AlignHorizontalCenterWith", L"RelativePanel.AlignLeftWithPanel", L"RelativePanel.AlignRightWithPanel",
                L"RelativePanel.AlignHorizontalCenterWithPanel",
            };
            static const wchar_t* const vertical_[] =
            {
                L"RelativePanel.Above", L"RelativePanel.Below", L"RelativePanel.AlignTopWith", L"RelativePanel.AlignBottomWith",
                L"RelativePanel.AlignVerticalCenterWith", L"RelativePanel.AlignTopWithPanel", L"RelativePanel.AlignBottomWithPanel",
                L"RelativePanel.AlignVerticalCenterWithPanel",
            };
            return (vertical ? vertical_ : horizontal)[static_cast<int>(relation)];
        }

        Platform::String^ BuildMarkup(const GraphCase& graphCase, bool vertical)
        {
            std::wstring markup =
                L"<RelativePanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
                L"UseLayoutRounding='False' HorizontalAlignment='Left' VerticalAlignment='Top'>";
            for (const auto& child : graphCase.children)
            {
                markup += L"<Rectangle Fill='Red' x:Name='";
                markup += child.name;
                // The size along the main axis is a MinWidth/MinHeight (not a Width/Height) so that a child whose slot is
                // stretched between two anchors is rendered at the size of its slot instead of being centered in it.
                markup += vertical ? L"' Width='" : L"' MinWidth='";
                markup += std::to_wstring(vertical ? c_crossSize : child.mainSize);
                markup += vertical ? L"' MinHeight='" : L"' Height='";
                markup += std::to_wstring(vertical ? child.mainSize : c_crossSize);
                markup += L"'";
                for (const auto& edge : child.edges)
                {
                    markup += L" ";
                    markup += AttributeName(edge.relation, vertical);
                    markup += L"='";
                    markup += edge.target ? edge.target : L"True";
                    markup += L"'";
                }
                markup += L"/>";
            }
            markup += L"</RelativePanel>";
            return ref new Platform::String(markup.c_str());
        }

        struct ObservedBounds
        {
            double x;
            double y;
            double width;
            double height;
        };

        struct ObservedPanel
        {
            double desiredWidth;
            double desiredHeight;
            double actualWidth;
            double actualHeight;
            std::map<std::wstring, ObservedBounds> children;
        };

        // Loads the panel as the window content, waits for layout and reads everything back on the UI thread.
        // The caller verifies the returned values on the test thread.
        ObservedPanel LoadAndObserve(const GraphCase& graphCase, bool vertical)
        {
            xaml_controls::RelativePanel^ panel = nullptr;
            // Release the panel on the UI thread rather than when this function returns on the test thread.
            auto releasePanel = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { panel = nullptr; });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing the panel on the UI thread failed.");
                }
            });
            RunOnUIThread([&]()
            {
                panel = safe_cast<xaml_controls::RelativePanel^>(xaml_markup::XamlReader::Load(BuildMarkup(graphCase, vertical)));
                TestServices::WindowHelper->WindowContent = panel;
            });
            TestServices::WindowHelper->WaitForIdle();

            ObservedPanel observed = {};
            RunOnUIThread([&]()
            {
                observed.desiredWidth = panel->DesiredSize.Width;
                observed.desiredHeight = panel->DesiredSize.Height;
                observed.actualWidth = panel->ActualWidth;
                observed.actualHeight = panel->ActualHeight;
                for (const auto& child : graphCase.children)
                {
                    auto element = safe_cast<xaml::FrameworkElement^>(panel->FindName(ref new Platform::String(child.name)));
                    ObservedBounds bounds = {};
                    if (element != nullptr)
                    {
                        const auto offset = element->TransformToVisual(panel)->TransformPoint(wf::Point(0, 0));
                        bounds = { offset.X, offset.Y, element->ActualWidth, element->ActualHeight };
                    }
                    else
                    {
                        bounds = { -1, -1, -1, -1 };
                    }
                    observed.children[child.name] = bounds;
                }
            });
            return observed;
        }

        void VerifyGraphCases(const std::vector<GraphCase>& cases, bool vertical)
        {
            for (const auto& graphCase : cases)
            {
                LOG_OUTPUT(L"%s (%s)", graphCase.description, vertical ? L"vertical" : L"horizontal");
                const ObservedPanel observed = LoadAndObserve(graphCase, vertical);

                const double panelMain = vertical ? observed.desiredHeight : observed.desiredWidth;
                const double panelCross = vertical ? observed.desiredWidth : observed.desiredHeight;
                LOG_OUTPUT(L"panel desired main %.1f (expected %.1f), cross %.1f", panelMain, graphCase.expectedPanelMainSize, panelCross);
                VERIFY_ARE_EQUAL(graphCase.expectedPanelMainSize, panelMain);
                VERIFY_ARE_EQUAL(static_cast<double>(c_crossSize), panelCross);
                // The panel is not stretched, so it is arranged at its desired size.
                VERIFY_ARE_EQUAL(observed.desiredWidth, observed.actualWidth);
                VERIFY_ARE_EQUAL(observed.desiredHeight, observed.actualHeight);

                for (const auto& child : graphCase.children)
                {
                    const auto found = observed.children.find(child.name);
                    VERIFY_IS_TRUE(found != observed.children.end());
                    const ObservedBounds& bounds = found->second;
                    const double mainOffset = vertical ? bounds.y : bounds.x;
                    const double crossOffset = vertical ? bounds.x : bounds.y;
                    const double mainSize = vertical ? bounds.height : bounds.width;
                    const double crossSize = vertical ? bounds.width : bounds.height;
                    LOG_OUTPUT(L"%s: main offset %.1f size %.1f (expected %.1f, %.1f); cross offset %.1f size %.1f",
                        child.name, mainOffset, mainSize, child.expectedOffset, child.expectedSize, crossOffset, crossSize);
                    VERIFY_ARE_EQUAL(child.expectedOffset, mainOffset);
                    VERIFY_ARE_EQUAL(child.expectedSize, mainSize);
                    VERIFY_ARE_EQUAL(0.0, crossOffset);
                    VERIFY_ARE_EQUAL(static_cast<double>(c_crossSize), crossSize);
                }
            }
        }

        // Chains that are reached from their far side: the leaf of every chain is 'x' and the panel's extent is the
        // sum (or the maximum) of the lengths along the chain.
        const std::vector<GraphCase>& FarSideCases()
        {
            static const std::vector<GraphCase> cases =
            {
                // x lies before y; y's far edge is flush with z's far edge and z is at the far edge of the panel.
                // z (200) is longer than x + y (100), so z determines the extent.
                { L"Far edge of the middle child aligned with a longer child",
                  {
                      { L"x", 40,  { { Relation::NearOf, L"y" } },                 100, 40 },
                      { L"y", 60,  { { Relation::AlignFarWith, L"z" } },           140, 60 },
                      { L"z", 200, { { Relation::FarWithPanel, nullptr } },        0,   200 },
                  },
                  200 },
                // Same graph with a shorter z: x + y (100) is longer than z (50).
                { L"Far edge of the middle child aligned with a shorter child",
                  {
                      { L"x", 40,  { { Relation::NearOf, L"y" } },                 0,   40 },
                      { L"y", 60,  { { Relation::AlignFarWith, L"z" } },           40,  60 },
                      { L"z", 50,  { { Relation::FarWithPanel, nullptr } },        50,  50 },
                  },
                  100 },
                // x lies before y and y lies before z at the far edge of the panel: the lengths add up.
                { L"Chain of children that each lie before the next",
                  {
                      { L"x", 40,  { { Relation::NearOf, L"y" } },                 0,   40 },
                      { L"y", 30,  { { Relation::NearOf, L"z" } },                 40,  30 },
                      { L"z", 50,  { { Relation::FarWithPanel, nullptr } },        70,  50 },
                  },
                  120 },
                // x lies before y, y starts where w starts, and w is at the far edge of the panel.
                { L"Near edge of the middle child aligned with a child at the far edge",
                  {
                      { L"x", 40,  { { Relation::NearOf, L"y" } },                 0,   40 },
                      { L"y", 30,  { { Relation::AlignNearWith, L"w" } },          40,  30 },
                      { L"w", 80,  { { Relation::FarWithPanel, nullptr } },        40,  80 },
                  },
                  120 },
                // x lies before y and y lies after v; the longer of x and v precedes y.
                { L"Middle child that lies after a sibling and before the leaf",
                  {
                      { L"x", 40,  { { Relation::NearOf, L"y" } },                 30,  40 },
                      { L"y", 50,  { { Relation::FarOf, L"v" } },                  70,  50 },
                      { L"v", 70,  { },                                            0,   70 },
                  },
                  120 },
            };
            return cases;
        }

        // 'c' is centered on the panel; 'y' is centered on 'c' and 'x' lies before 'y'. The panel stays symmetric around
        // the centered sibling, so it is twice the distance from the center to the farthest edge.
        const std::vector<GraphCase>& CenteredNeighborCases()
        {
            static const std::vector<GraphCase> cases =
            {
                // Farthest edge: x's near edge, 30 + 40 = 70 before the center.
                { L"Child before a narrow child that is centered on a wide panel-centered sibling",
                  {
                      { L"x", 40,  { { Relation::NearOf, L"y" } },                 0,   40 },
                      { L"y", 60,  { { Relation::AlignCenterWith, L"c" } },        40,  60 },
                      { L"c", 100, { { Relation::CenterWithPanel, nullptr } },     20,  100 },
                  },
                  140 },
                // Farthest edge: y's far edge, 60 after the center (x ends 60 + 40 = 100 before the center).
                { L"Child before a wide child that is centered on a narrow panel-centered sibling",
                  {
                      { L"x", 40,  { { Relation::NearOf, L"y" } },                 0,   40 },
                      { L"y", 120, { { Relation::AlignCenterWith, L"c" } },        40,  120 },
                      { L"c", 60,  { { Relation::CenterWithPanel, nullptr } },     70,  60 },
                  },
                  200 },
            };
            return cases;
        }

        // A child that sets conflicting constraints on one sibling follows the documented precedence of constraints per direction
        // (AlignLeftWithPanel > AlignLeftWith > AlignHorizontalCenterWith > RightOf > AlignHorizontalCenterWithPanel, and the
        // vertical equivalent): see the precedence comments in RPGraph.cpp (AccumulatePositive/NegativeDesiredWidth/Height) and the
        // RelativePanel precedence unit tests (VerifyRightwardPrecedence and its siblings).
        const std::vector<GraphCase>& ConflictingConstraintCases()
        {
            static const std::vector<GraphCase> cases =
            {
                // 'c' both aligns its near edge with 'b' and centers on 'b': the near-edge alignment wins, so 'c' starts where 'b'
                // starts (nothing is centered) and the panel is as wide as the widest child.
                { L"Child that aligns its near edge with a sibling and also centers on it",
                  {
                      { L"a", 40,  { { Relation::AlignNearWith, L"c" } },                                         0, 40 },
                      { L"b", 100, { { Relation::FarWithPanel, nullptr } },                                       0, 100 },
                      { L"c", 30,  { { Relation::AlignNearWith, L"b" }, { Relation::AlignCenterWith, L"b" } },    0, 30 },
                  },
                  100 },
            };
            return cases;
        }

        // Several chains that are anchored to the same panel edge through siblings.
        const std::vector<GraphCase>& PanelEdgeCases()
        {
            static const std::vector<GraphCase> cases =
            {
                // 'a' starts where 'b' starts and both end at the far edge: 'a' is stretched to the width of the longer 'b'.
                { L"Child aligned with a sibling's near edge and with the far edge of the panel",
                  {
                      { L"a", 60,  { { Relation::AlignNearWith, L"b" }, { Relation::FarWithPanel, nullptr } },  0, 100 },
                      { L"b", 100, { { Relation::FarWithPanel, nullptr } },                                      0, 100 },
                  },
                  100 },
                // 'a' starts where 'b' starts and 'b' is at the near edge of the panel; 'a' is longer than 'b'.
                { L"Longer child aligned with the near edge of a sibling at the near edge of the panel",
                  {
                      { L"a", 100, { { Relation::AlignNearWith, L"b" } },          0, 100 },
                      { L"b", 60,  { { Relation::NearWithPanel, nullptr } },       0, 60 },
                  },
                  100 },
                // Same graph with a shorter 'a': 'b' determines the extent.
                { L"Shorter child aligned with the near edge of a sibling at the near edge of the panel",
                  {
                      { L"a", 40,  { { Relation::AlignNearWith, L"b" } },          0, 40 },
                      { L"b", 80,  { { Relation::NearWithPanel, nullptr } },       0, 80 },
                  },
                  80 },
                // 'a' is at the near edge and ends where 'b' ends; 'b' starts where 'w' starts and 'w' is at the near edge.
                { L"Two children anchored to the near edge of the panel, one through a sibling",
                  {
                      { L"a", 40,  { { Relation::NearWithPanel, nullptr }, { Relation::AlignFarWith, L"b" } },  0, 40 },
                      { L"b", 40,  { { Relation::AlignNearWith, L"w" } },                                        0, 40 },
                      { L"w", 70,  { { Relation::NearWithPanel, nullptr } },                                     0, 70 },
                  },
                  70 },
                // 'a' is at the near edge and ends where 'c' ends, so it spans c; 'b' starts where 'a' starts and is at the far
                // edge of the panel, so it spans the panel, which 'b' (100) makes wider than c (80).
                { L"Child at the near edge aligned with a sibling's far edge, and a child aligned with that child's near edge and the far panel edge",
                  {
                      { L"a", 40,  { { Relation::NearWithPanel, nullptr }, { Relation::AlignFarWith, L"c" } },   0, 80 },
                      { L"b", 100, { { Relation::AlignNearWith, L"a" }, { Relation::FarWithPanel, nullptr } },   0, 100 },
                      { L"c", 80,  { },                                                                           0, 80 },
                  },
                  100 },
                // 'c' spans the panel (both edges), 'a' spans from the near edge to c's far edge and 'b' from a's near edge to c's
                // far edge: all three span the panel, whose extent is the longest minimum size (b, 100).
                { L"Children spanning the panel through a sibling that is anchored to both panel edges",
                  {
                      { L"a", 60,  { { Relation::NearWithPanel, nullptr }, { Relation::AlignFarWith, L"c" } },   0, 100 },
                      { L"b", 100, { { Relation::AlignNearWith, L"a" }, { Relation::AlignFarWith, L"c" } },      0, 100 },
                      { L"c", 30,  { { Relation::NearWithPanel, nullptr }, { Relation::FarWithPanel, nullptr } }, 0, 100 },
                  },
                  100 },
            };
            return cases;
        }
    }

    bool RelativePanelGraphAccumulationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RelativePanelGraphAccumulationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RelativePanelGraphAccumulationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RelativePanelGraphAccumulationIntegrationTests::VerifyFarSideChainsSizeAutoPanelHorizontally()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
        VerifyGraphCases(FarSideCases(), false /* vertical */);
    }

    void RelativePanelGraphAccumulationIntegrationTests::VerifyFarSideChainsSizeAutoPanelVertically()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
        VerifyGraphCases(FarSideCases(), true /* vertical */);
    }

    void RelativePanelGraphAccumulationIntegrationTests::VerifyCenteredNeighborChainsSizeAutoPanelHorizontally()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
        VerifyGraphCases(CenteredNeighborCases(), false /* vertical */);
    }

    void RelativePanelGraphAccumulationIntegrationTests::VerifyCenteredNeighborChainsSizeAutoPanelVertically()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
        VerifyGraphCases(CenteredNeighborCases(), true /* vertical */);
    }

    void RelativePanelGraphAccumulationIntegrationTests::VerifyPanelEdgeAnchoredChainsSizeAutoPanelHorizontally()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
        VerifyGraphCases(PanelEdgeCases(), false /* vertical */);
    }

    void RelativePanelGraphAccumulationIntegrationTests::VerifyPanelEdgeAnchoredChainsSizeAutoPanelVertically()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
        VerifyGraphCases(PanelEdgeCases(), true /* vertical */);
    }

    void RelativePanelGraphAccumulationIntegrationTests::VerifyConflictingConstraintsFollowPrecedenceHorizontally()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
        VerifyGraphCases(ConflictingConstraintCases(), false /* vertical */);
    }

    void RelativePanelGraphAccumulationIntegrationTests::VerifyConflictingConstraintsFollowPrecedenceVertically()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
        VerifyGraphCases(ConflictingConstraintCases(), true /* vertical */);
    }

} } } } } }
