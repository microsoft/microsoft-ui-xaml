// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class ImageDecodeCoverageIntegrationTests : public WEX::TestClass<ImageDecodeCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(ImageDecodeCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyIcoBitmapImageDecodesClosestFrame)
        TEST_METHOD_PROPERTY(L"Description", L"Decodes multi-size .ico files at sizes around each contained image and verifies the closest image is shown (scaling down preferred, the first image kept on an equal distance), and that an undecodable closest image falls back to the default one, and an unreadable image entry is skipped for the closest readable one.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyAnimatedGifStopReturnsToFirstFrame)
        TEST_METHOD_PROPERTY(L"Description", L"Stops animated GIFs before playing, mid-animation, twice in a row and while a frame present is held up by suspended decoding; each time the first frame is shown and stays, and Play resumes the animation.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyAnimatedGifDeviceLostWithPendingFrame)
        TEST_METHOD_PROPERTY(L"Description", L"Simulates a device lost right after an animated GIF frame was presented, while the next frame waits to be shown; the image keeps showing a frame and IsPlaying stays true.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyStretchNoneImageWithoutLayoutUsesNaturalSize)
        TEST_METHOD_PROPERTY(L"Description", L"Images that are never measured (under a collapsed panel) with only Height or only Width set report the natural size for the other dimension with Stretch=None, and the aspect-ratio size with Stretch=Uniform.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyImageHitTestingIncludesAllElements)
        TEST_METHOD_PROPERTY(L"Description", L"FindElementsInHostCoordinates with includeAllElements finds an Image with a source for an overlapping rect and not for a disjoint one, and skips an Image without a source (point and rect) while finding its parent, until the Image gets a source.")
    END_TEST_METHOD()
};

} } } } } }
