// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class SurfaceImageSourceDrawContractIntegrationTests : public WEX::TestClass<SurfaceImageSourceDrawContractIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(SurfaceImageSourceDrawContractIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"ArtifactUnderTest", L"sdk\\inc\\Microsoft.UI.Xaml.media.dxinterop.idl")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(DrawCallsBeforeSetDeviceOrWhileDrawingFail)
        TEST_METHOD_PROPERTY(L"Description", L"BeginDraw through ISurfaceImageSourceNative or ISurfaceImageSourceNativeWithD2D before SetDevice, and SetDevice through ISurfaceImageSourceNativeWithD2D between BeginDraw and EndDraw, fail with E_FAIL without handing out a surface; the surface still draws after the correct sequence.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(OpaqueAndVirtualSurfacesDrawThroughBothInterfaces)
        TEST_METHOD_PROPERTY(L"Description", L"An opaque SurfaceImageSource drawn with a half-transparent color is shown fully opaque through both native interfaces (the premultiplied color through ISurfaceImageSourceNative, the unscaled color through the alpha-ignoring device context of ISurfaceImageSourceNativeWithD2D), while a non-opaque one keeps the transparency; a VirtualSurfaceImageSource whose first update through ISurfaceImageSourceNativeWithD2D covers only its left half shows the drawn color there and stays transparent elsewhere.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(OversizedSurfaceImageSourceDrawsSubRect)
        TEST_METHOD_PROPERTY(L"Description", L"A SurfaceImageSource far wider than the maximum texture size accepts BeginDraw for its whole area; a 32 pixel wide part drawn at its origin is shown while the rest stays transparent.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(BackgroundThreadDrawWithD3DDeviceSuspendsAndResumes)
        TEST_METHOD_PROPERTY(L"Description", L"With a multithread-protected ID3D11Device set through ISurfaceImageSourceNativeWithD2D, BeginDraw, SuspendDraw and ResumeDraw succeed on a background thread while EndDraw there fails with RPC_E_WRONG_THREAD; EndDraw on the UI thread completes the update and the drawn color is shown. With a device that is not multithread protected BeginDraw off the UI thread fails with E_FAIL.")
    END_TEST_METHOD()
};

} } } } } }
