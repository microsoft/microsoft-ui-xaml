// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class RenderTargetBitmapSizingIntegrationTests : public WEX::TestClass<RenderTargetBitmapSizingIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(RenderTargetBitmapSizingIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(RenderAsyncClampsOversizedElementToMaxTextureSize)
        TEST_METHOD_PROPERTY(L"Description", L"A RenderTargetBitmap of an element wider, taller, or both wider and taller than 4096 pixels is scaled down uniformly so its larger side is 4096 pixels (the other side within a pixel of the same scale), its pixel buffer has exactly that size, and the element's color fills it.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncOfElementWithDepthUsesItsLayoutSize)
        TEST_METHOD_PROPERTY(L"Description", L"A Canvas whose child overflows it is captured with the overflow, but with a 3D Transform3D on the Canvas the capture has exactly the Canvas' layout size.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(PixelBufferRejectsLengthChangeAndUnrenderedBitmapHasNoSize)
        TEST_METHOD_PROPERTY(L"Description", L"A RenderTargetBitmap that was never rendered reports a pixel size of 0 x 0, and an Image showing it has no size; after a render the Image takes the rendered size, which the bitmap reports as its pixel size. The GetPixelsAsync operation returns the Completed handler it was given, and its pixel buffer accepts its own Length, rejects any other Length with E_FAIL and lists IBuffer and IBufferByteAccess in GetIids.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(GetPixelsAfterDeviceLostFailsUntilRerendered)
        TEST_METHOD_PROPERTY(L"Description", L"GetPixelsAsync on a rendered RenderTargetBitmap whose content was dropped by a device lost does not return the old pixels; after RenderAsync again the pixels are those of the element.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(PublicApiCallEventsReportImagingApiResults)
        TEST_METHOD_PROPERTY(L"Description", L"With the Xaml ETW provider enabled, RenderTargetBitmap.RenderAsync, RenderAsync with a size, GetPixelsAsync and WriteableBitmap.Invalidate write PublicApiCall stop events with their method names and S_OK, and Invalidate from a thread without XAML fails with RPC_E_WRONG_THREAD.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncFailsWhenElementCollapsesBeforeItRenders)
        TEST_METHOD_PROPERTY(L"Description", L"RenderAsync of a visible element, requested from a SizeChanged handler that also begins a storyboard collapsing that element, fails with E_FAIL because the element is no longer rendered in that frame; once the storyboard is stopped the element is visible again and RenderAsync captures it.")
    END_TEST_METHOD()
};

} } } } } }
