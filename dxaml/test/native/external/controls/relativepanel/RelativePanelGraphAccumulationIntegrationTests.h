// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RelativePanel {

    class RelativePanelGraphAccumulationIntegrationTests : public WEX::TestClass<RelativePanelGraphAccumulationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RelativePanelGraphAccumulationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyFarSideChainsSizeAutoPanelHorizontally)
            TEST_METHOD_PROPERTY(L"Description", L"An auto-sized RelativePanel desires the extent of chains whose far-side neighbours are aligned left/right with a sibling, to the right of a sibling or to the left of a sibling (horizontal axis).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFarSideChainsSizeAutoPanelVertically)
            TEST_METHOD_PROPERTY(L"Description", L"An auto-sized RelativePanel desires the extent of chains whose far-side neighbours are aligned top/bottom with a sibling, below a sibling or above a sibling (vertical axis).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCenteredNeighborChainsSizeAutoPanelHorizontally)
            TEST_METHOD_PROPERTY(L"Description", L"An auto-sized RelativePanel is symmetric around a panel-centered sibling and also covers the siblings placed beside a child that is centered on it (horizontal axis).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCenteredNeighborChainsSizeAutoPanelVertically)
            TEST_METHOD_PROPERTY(L"Description", L"An auto-sized RelativePanel is symmetric around a panel-centered sibling and also covers the siblings placed beside a child that is centered on it (vertical axis).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPanelEdgeAnchoredChainsSizeAutoPanelHorizontally)
            TEST_METHOD_PROPERTY(L"Description", L"An auto-sized RelativePanel desires the larger extent when several chains are anchored to the same panel edge (left or right) through siblings (horizontal axis).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPanelEdgeAnchoredChainsSizeAutoPanelVertically)
            TEST_METHOD_PROPERTY(L"Description", L"An auto-sized RelativePanel desires the larger extent when several chains are anchored to the same panel edge (top or bottom) through siblings (vertical axis).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyConflictingConstraintsFollowPrecedenceHorizontally)
            TEST_METHOD_PROPERTY(L"Description", L"A child that aligns its near edge with a sibling and also centers on it follows the documented constraint precedence (near-edge alignment before centering): it starts where the sibling starts and the auto-sized panel is the widest child (horizontal axis).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyConflictingConstraintsFollowPrecedenceVertically)
            TEST_METHOD_PROPERTY(L"Description", L"A child that aligns its top edge with a sibling and also centers on it follows the documented constraint precedence (edge alignment before centering): it starts where the sibling starts and the auto-sized panel is the tallest child (vertical axis).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
