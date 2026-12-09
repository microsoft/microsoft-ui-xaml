// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        class MediaPresenterLayoutAndPowerTests : public WEX::TestClass<MediaPresenterLayoutAndPowerTests>
        {
        public:
            BEGIN_TEST_CLASS(MediaPresenterLayoutAndPowerTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(StandalonePresenterMeasureFillsFiniteDimensionAndInfersOther)
                TEST_METHOD_PROPERTY(L"Description", L"A standalone MediaPlayerPresenter (Stretch=Uniform, 128x64 video, no explicit size) measured with one finite available dimension fills it and infers the other from the natural aspect ratio, with both infinite uses the natural size and with both finite uses the available size; every measure succeeds with a finite desired size.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PresenterMeasureInfersMissingDimensionFromVideo)
                TEST_METHOD_PROPERTY(L"Description", L"A MediaPlayerElement with only a Width, only a Height, Stretch=None, or (Stretch=Uniform) a finite available width, both dimensions infinite or a finite available height sizes its presenter from the explicit or available dimension and the natural video aspect ratio (0 for the inferred dimension before media opens, the natural size when nothing is finite); an explicit Width or Height of 0 gives 0x0 even when the other dimension is available.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(FullWindowPlaybackPowerRequestFollowsSuspendAndResume)
                TEST_METHOD_PROPERTY(L"Description", L"A full-window MediaPlayerPresenter that plays local video keeps the display and system required (system execution state; flags another process already holds are not observed); suspending releases that, resuming restores it, and pausing or leaving full window releases it.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(FullWindowPowerRequestIsHeldThroughBufferingStall)
                TEST_METHOD_PROPERTY(L"Description", L"A full-window MediaPlayerPresenter that plays local video keeps the display and system required (flags another process already holds are not observed) while playback stalls in the buffering state because the source holds back a sample, and after BufferingEnded when playback continues; pausing releases it.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } } }
} } } }
