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

    BEGIN_TEST_METHOD(RenderAsyncIncludesLiftedChildren)
        TEST_METHOD_PROPERTY(L"Description", L"A 2x2 Grid without a background whose four children all have a Translation with Z is captured at its full size with every child in place, not as an empty bitmap (GitHub issue 10978).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncIncludesLiftedRow)
        TEST_METHOD_PROPERTY(L"Description", L"A 2x2 Grid without a background whose bottom row has a Translation with a negative Z is captured with both rows, not cut to the row without a Translation (GitHub issue 10978).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncIncludesLiftedChildOutsideItsLiftedParent)
        TEST_METHOD_PROPERTY(L"Description", L"A child with a Translation with X, Y and Z that sticks out to the left of and above its parent, which also has a Translation with Z, is part of the capture, and the capture starts at the child's corner.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncClipsScaledLiftedChildToItsParentsClip)
        TEST_METHOD_PROPERTY(L"Description", L"A child with Scale 2 and a Translation with Z inside a Canvas with a smaller Clip makes the capture as large as the Clip: larger than the unscaled child and smaller than the scaled one.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncClipsLiftedPanelToItsLayoutSlot)
        TEST_METHOD_PROPERTY(L"Description", L"A panel with a Translation with Z that is wider than its layout slot makes the capture as large as the slot, which is where the panel is clipped.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncIgnoresLiftedChildrenThatAreNotDrawn)
        TEST_METHOD_PROPERTY(L"Description", L"Next to a plain child, these do not change the size of the capture: a child with a Translation with Z in a parent that is collapsed after layout, and an open Popup whose plain child has such a child.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncLeavesOutBoundsOfLiftedChildBelowPerspective)
        TEST_METHOD_PROPERTY(L"Description", L"A child with a Translation with Z below a PerspectiveTransform3D is drawn smaller on top of a plain sibling. It is in the picture, but only the sibling sets the size of the capture.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncLeavesOutBoundsBelowPerspectiveBeforeItsFirstFrame)
        TEST_METHOD_PROPERTY(L"Description", L"The same when the panel with the PerspectiveTransform3D is added right before RenderAsync, so it was never rendered.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncIncludesLiftedChildWithZScale)
        TEST_METHOD_PROPERTY(L"Description", L"A child with a Translation with Z and the same Scale for X, Y and Z, as in a hover effect, is captured at its scaled size.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncIncludesLiftedChildOutsideRightToLeftParent)
        TEST_METHOD_PROPERTY(L"Description", L"A right-to-left Canvas with a child that has a Translation with Z and sticks out on the right is captured whole, with the child in place.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncIncludesPlainChildOutsideRightToLeftParent)
        TEST_METHOD_PROPERTY(L"Description", L"The same without a Translation: the picture is not shifted (GitHub issue 13602).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncScalesRightToLeftElementToRequestedWidth)
        TEST_METHOD_PROPERTY(L"Description", L"A right-to-left Canvas captured at twice its width fills the bitmap, which is not empty (GitHub issue 13603).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncIgnoresOwnTranslation)
        TEST_METHOD_PROPERTY(L"Description", L"The captured element has a Translation with X and Y, once with Scale and Rotation and once with FlowDirection RightToLeft. The picture is not shifted by it (GitHub issue 13601).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncIgnoresOwnTranslationOfZoomedContent)
        TEST_METHOD_PROPERTY(L"Description", L"The same for the content of a ScrollViewer that is zoomed to 0.5.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RenderAsyncOfOpenAppBarWithTranslationIsNotShifted)
        TEST_METHOD_PROPERTY(L"Description", L"An open AppBar is captured through its layout transition element, whose offset includes the Translation of the AppBar. The picture is not shifted by it.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(PixelBufferRejectsLengthChangeAndUnrenderedBitmapHasNoSize)
        TEST_METHOD_PROPERTY(L"Description", L"An Image showing a RenderTargetBitmap that was never rendered has no size; after a render it takes the rendered size, which the bitmap reports as its pixel size. The GetPixelsAsync operation returns the Completed handler it was given, and its pixel buffer accepts its own Length, rejects any other Length with E_FAIL and lists IBuffer and IBufferByteAccess in GetIids.")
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
