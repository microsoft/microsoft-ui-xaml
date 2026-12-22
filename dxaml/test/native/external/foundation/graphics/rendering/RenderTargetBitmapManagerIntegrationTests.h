// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    // RenderTargetBitmap manager pickup refusals, cancellation on tree removal, device-lost recovery and re-requests in flight.
    class RenderTargetBitmapManagerIntegrationTests : public WEX::TestClass<RenderTargetBitmapManagerIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RenderTargetBitmapManagerIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRenderAsyncFailsForTargetsOutsideCapturableTree)
            TEST_METHOD_PROPERTY(L"Description", L"RenderAsync of an element that was never added to the tree, and of a live inline Popup, completes unsuccessfully without producing pixels, and the same RenderTargetBitmaps then capture a Border and the open Popup's child with the right size and color.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPendingRendersCancelledWhenTargetLeavesLiveTree)
            TEST_METHOD_PROPERTY(L"Description", L"Two pending renders of an element that is removed from the tree before the next frame are both cancelled as aborted operations (ErrorCode E_ABORT) without producing pixels, a pending render of a sibling in the same frame still succeeds, and the element renders normally after it is added back.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDeviceLostDropsBitmapContentAndRetriesPendingRender)
            TEST_METHOD_PROPERTY(L"Description", L"A device loss raises no SurfaceContentsLost while no RenderTargetBitmap holds content, also not when a render is pending during the loss (that render is retried and completes with the right content); a device loss while bitmaps hold completed content and nothing is pending raises SurfaceContentsLost, as does a loss with both a pending render and completed content, and re-rendering the dropped bitmap succeeds.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyReRequestWhileCaptureInFlightReportsLatestElement)
            TEST_METHOD_PROPERTY(L"Description", L"Right after the frame that hands two captures to composition, one RenderTargetBitmap is re-requested for a third element; the other capture still completes with its own element's size and color, and the re-requested bitmap completes with the third element's size and color.")
        END_TEST_METHOD()
    };

} } } } } }