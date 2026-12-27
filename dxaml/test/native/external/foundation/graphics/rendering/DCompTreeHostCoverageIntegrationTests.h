// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    // DCompTreeHost keep-alive/keep-visible tracking, secondary surface factories and pointer-source reuse.
    class DCompTreeHostCoverageIntegrationTests : public WEX::TestClass<DCompTreeHostCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(DCompTreeHostCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyKeepAliveRetainsRemovedAndCollapsedElementsUntilReleased)
            TEST_METHOD_PROPERTY(L"Description", L"Only an element with an implicit Hide animation is tracked for effective visibility; a kept-alive element removed from its panel stays kept visible across frames and is unloaded only after its keep-alive is released, while an element removed with it unloads at once; collapsing an ancestor of a kept-alive element keeps only that ancestor visible until release, and a collapsed sibling that is not an ancestor of the kept-alive element is not kept visible.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySurfaceImageSourceDeviceRejectedWithoutBgraAndOfferedWhileSuspended)
            TEST_METHOD_PROPERTY(L"Description", L"SurfaceImageSource.SetDevice rejects a D3D device created without BGRA support and then accepts a BGRA device on the same source, whose content drawn while the app is active is presented (a RenderTargetBitmap capture of its Image shows the drawn red), and a separate source using ISurfaceImageSourceNativeWithD2D on that device can BeginDraw/EndDraw while the app is active; while the app is suspended with offered resources a new BGRA device is accepted, and after resume both sources can draw.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPointerPositionPropertySetRepeatedRequestsAreIndependent)
            TEST_METHOD_PROPERTY(L"Description", L"Repeated GetPointerPositionPropertySet calls for one element return distinct property sets with Position initialized to zero; values inserted into one set are not visible in the other, and closing one set leaves the other and later requests for the same element working.")
        END_TEST_METHOD()
    };

} } } } } }
