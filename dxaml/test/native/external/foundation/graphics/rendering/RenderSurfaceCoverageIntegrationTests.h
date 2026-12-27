// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class RenderSurfaceCoverageIntegrationTests : public WEX::TestClass<RenderSurfaceCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(RenderSurfaceCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyPlaneProjectionSurvivesDeviceLost)
        TEST_METHOD_PROPERTY(L"Description", L"Renders a PlaneProjection rotated around both axes, simulates a device lost and verifies the projection still renders, hit tests and transforms the same way and picks up new RotationX and GlobalOffsetX values.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyVirtualSurfaceImageSourceTrimsFreedTiles)
        TEST_METHOD_PROPERTY(L"Description", L"Scrolls a VirtualSurfaceImageSource so drawn tiles leave the desired region; recently used tiles stay valid, tiles unused for over two seconds are freed and requested again, and the visible tiles stay drawn after the trim.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyVirtualSurfaceImageSourceOnImageReportsVisibleBounds)
        TEST_METHOD_PROPERTY(L"Description", L"A VirtualSurfaceImageSource shown by an Image that stretches it to half its pixel size reports the visible viewport of the Image, scaled into its own pixels, and follows ChangeView.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyDCompSurfaceTraceFeatureDumpsSurfaces)
        // The trace flags are read once per process, when the first DComp surface is created.
        TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        TEST_METHOD_PROPERTY(L"Description", L"With the DComp surface trace features enabled, drawing a SurfaceImageSource dumps the whole surface and each update rect to PNG files with the drawn content, and the text surface drawn in the same scene is dumped as well.")
    END_TEST_METHOD()
};

} } } } } }
