// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <memory>
#include <wrl\module.h>
#include <wil\resource.h>
#include "XamlOM.WinUI.h"
#include <TestCleanupWrapper.h>
#include "XamlDiagnosticsHelper.h"
#include "XamlDiagnosticsTestBase.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        class GraphicsResourceCountersIntegrationTests : public BaseTestClass<GraphicsResourceCountersIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(GraphicsResourceCountersIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"ArtifactUnderTest", L"sdk\\inc\\xamlom.idl")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
                TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_CLASS_CLEANUP(ClassCleanup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(SnapshotCountsCompositionResourcesCreatedWhileProfilerEnabled)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, GetResourceSnapShot reports growing creation counters for the "
                    L"composition visuals, brushes and visual surfaces that a drop shadow, a ScrollViewer with scrollable content and a "
                    L"RenderTargetBitmap capture create (adding the drop shadow creates a visual surface and at least as many surface brushes), "
                    L"never reports destroyed or live counts for kinds without a lifetime, "
                    L"is matched by at least as many GraphicsResourceCreated events, writes visual removal events when the ScrollViewer is "
                    L"removed, and reports no counters once the provider is disabled.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SnapshotTracksLiveAndDestroyedSurfaceWrappers)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, showing images creates DComp surface wrappers that are counted as "
                    L"created and live, and releasing them counts them as destroyed and no longer live, with at least as many "
                    L"GraphicsResourceDestroyed events.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SnapshotCountsSwapChainPanelSurfaceBrushWhileProfilerEnabled)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, giving a SwapChainPanel a composition swap chain shows it through a "
                    L"new surface brush: GetResourceSnapShot counts at least one more surface brush and no additional color brush.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SnapshotTracksD2DBrushWrappersOfAlphaMasks)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, Shape.GetAlphaMask rasterizes each shape's fill through Direct2D: "
                    L"GetResourceSnapShot counts a created D2D solid color, linear gradient and bitmap brush wrapper for shapes filled with "
                    L"a SolidColorBrush, a LinearGradientBrush and an ImageBrush, and counts them as destroyed (not live) once the "
                    L"shapes, brushes and masks are released.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SnapshotCountsD2DDeviceBrushRecreatedAfterDeviceLost)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, recovering from a device lost recreates the Direct2D device resources "
                    L"(GetResourceSnapShot counts at least one more D2D solid color brush) and the scene renders its colors again.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(AlphaMaskRasterizesAfterSuspendReleasedD2DResources)
                TEST_METHOD_PROPERTY(L"Description",
                    L"After the app was suspended long enough for XAML to release the Direct2D scratch resources and was resumed, "
                    L"Shape.GetAlphaMask still rasterizes the shape's fill through a new D2D solid color brush wrapper (counted by "
                    L"GetResourceSnapShot while the profiler provider is enabled), the shape renders its fill, and the returned mask "
                    L"holds the shape's coverage: a sprite visual that shows a blue brush through it renders opaque blue.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SnapshotCountsMediaPlayerElementVideoVisual)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, a MediaPlayerElement that plays a local video shows it through a "
                    L"sprite visual with a surface brush: GetResourceSnapShot counts at least one more of each.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ProfilerTracesRemovalOfAppChildVisual)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, removing an element that hosts an app child visual "
                    L"(ElementCompositionPreview.SetElementChildVisual) writes a WucVisualChildRemoved event for that visual.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ProfilerTracesCompNodeOfClosingPopupTransition)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, closing a Popup whose child plays a PopupThemeTransition inserts "
                    L"more comp nodes (CompNodeChildInserted) than closing an identical Popup without the transition, because the "
                    L"closing transition is positioned through a comp node; both popups are no longer listed among the open popups "
                    L"of their XamlRoot after closing.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ProfilerTracesCompNodesOfPopupOpenedUnderTransparentAncestor)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, opening a Popup inside two nested Grids that each need their own comp "
                    L"node (non-zero CenterPoint) but are not rendered because the outer Grid has Opacity 0 inserts more comp nodes "
                    L"(CompNodeChildInserted) than opening an identical Popup in an identical scene whose outer Grid has Opacity 1, "
                    L"because the popup is positioned through temporary comp nodes of the Grids that are removed again when the next "
                    L"frame renders; both popups are listed among the open popups of their XamlRoot.")
            END_TEST_METHOD()
        };
    }
} } } } }
