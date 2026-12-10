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
                    L"is matched by at least as many GraphicsResourceCreated events, and reports no counters once the provider is disabled.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SnapshotTracksLiveAndDestroyedSurfaceWrappers)
                TEST_METHOD_PROPERTY(L"Description",
                    L"While the XAML profiler provider is enabled, showing images creates DComp surface wrappers that are counted as "
                    L"created and live, and releasing them counts them as destroyed and no longer live, with at least as many "
                    L"GraphicsResourceDestroyed events.")
            END_TEST_METHOD()
        };
    }
} } } } }
