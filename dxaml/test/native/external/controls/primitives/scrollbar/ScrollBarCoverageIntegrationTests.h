// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace ScrollBar {

    // ScrollBar re-templating, horizontal thumb dragging, double-tap handling and its automation peer.
    class ScrollBarCoverageIntegrationTests : public WEX::TestClass<ScrollBarCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollBarCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ReappliedTemplateUsesNewPartsAndHorizontalThumbDrags)
            TEST_METHOD_PROPERTY(L"Description", L"After its template is removed and applied again, a horizontal ScrollBar scrolls through the new parts (one LargeIncrement per click) and dragging its thumb to the right raises ThumbTrack and increases Value within range.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DoubleTapIsHandledAndPeerReportsOrientation)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse double-click on a ScrollBar marks DoubleTapped handled; ScrollBarAutomationPeer reports the ScrollBar orientation; the Orientation and ViewportSize identifiers address the typed properties.")
        END_TEST_METHOD()
    };

} } } } } } }
