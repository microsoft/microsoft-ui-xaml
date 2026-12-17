// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    // Desktop Window API surface that WindowIntegrationTests does not reach: Visible/Dispatcher, the private
    // IWindowPrivate members, the composition backdrop brush, the interface map, the ShrinkApplicationViewVisibleBounds
    // test feature and the public-API call telemetry.
    class WindowCoverageTests : public WEX::TestClass<WindowCoverageTests>
    {
    public:
        BEGIN_TEST_CLASS(WindowCoverageTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a62e3c8d-69d4-44de-95b5-a62be5062286")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VisibleAndDispatcherTrackWindowState)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Window.Visible is true only while the HWND is shown and not minimized, that Dispatcher is always null on desktop, and the getters' null-argument, cross-thread and after-Close contracts.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PrivateWindowApisReportNotImplementedOnDesktop)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the IWindowPrivate argument and thread checks, that every member reports E_NOTIMPL on a desktop Window, and that none of them changes the window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InterfaceSurfaceAnswersEveryReportedInterface)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that GetIids reports the public Window interfaces, that every reported interface can be queried with the Window's COM identity, and that the private and native interfaces queried from it share that identity.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PrivateMoveWindowRepositionsWithoutActivating)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that IWindowPrivate::MoveWindow places a background desktop Window at the requested physical bounds without activating it, and rejects calls from another thread.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CompositionBackdropBrushRoundTrips)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ICompositionSupportsSystemBackdrop on a desktop Window returns the brush that was set, replaces and clears it, rejects cross-thread calls (also after the Window is closed) and leaves Window.SystemBackdrop unset.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ShrinkFeatureOverrideInsetsNonIslandVisibleBounds)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the debug ShrinkApplicationViewVisibleBounds feature insets the Xaml core window's visible bounds to at least 100,40, restores them when turned off, and leaves the visible bounds of an element in a desktop Window's island at the island's area.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WindowApiCallsEmitPublicApiCallEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Window method calls emit PublicApiCall telemetry: a start event with HR 0 and, for a rejected Hide call on or off the UI thread, a stop event with the failing HRESULT; and that every other IWindowPrivate member (Show, SetAtlasSizeHint, ReleaseGraphicsDeviceOnSuspend, SetAtlasRequestCallback, GetWindowContentBoundsForElement, and MoveWindow from another thread) emits a stop event with the HRESULT it returns.")
        END_TEST_METHOD()
    };

} } } } } }
