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
                TEST_METHOD_PROPERTY(L"TestPass:MinOSVer", WINDOWS_OS_VERSION_24H2) // Before 24H2 a MediaStreamSource with BufferTime 0 does not enter buffering when the app holds back a sample (ReportSampleProgress)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(FullWindowPowerRequestIsHeldWhileSampleIsWithheld)
                TEST_METHOD_PROPERTY(L"Description", L"A full-window MediaPlayerPresenter that plays local video from a source that buffers by itself (nonzero BufferTime) keeps the display and system required (flags another process already holds are not observed) while the source holds back a sample (the playback session reports Playing or Buffering, depending on the OS) and after BufferingEnded when playback continues past it; pausing releases it.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(NormalizedSourceRectPreservedBeforeOpenAndResetAfterUniformToFill)
                TEST_METHOD_PROPERTY(L"Description", L"A MediaPlayerPresenter with Stretch=Uniform preserves a NormalizedSourceRect configured before media opens, still crops and uncrops when toggling UniformToFill, and resets a prior UniformToFill crop when the same MediaPlayer switches to an uncropped source.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(MovingLoadedPlayerBetweenPresentersRestoresOnlyOwnedCrop)
                TEST_METHOD_PROPERTY(L"Description", L"Moving a loaded MediaPlayer from a UniformToFill presenter to a Uniform presenter restores the old presenter's owned crop to full frame (both on detach-before-attach and attach-before-detach), while preserving a caller-configured NormalizedSourceRect that replaced the presenter's crop.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(OverlappingHandoffBetweenSameSizeUniformToFillPresentersPreservesCrop)
                TEST_METHOD_PROPERTY(L"Description", L"When a loaded MediaPlayer is attached to a second same-size UniformToFill presenter before detaching the first, detaching the first presenter does not clear the second presenter's identical crop; detaching the owning presenter while another UniformToFill presenter remains attached lets the remaining presenter reapply its crop; detaching the final presenter restores full frame.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DifferentAspectRatioUniformToFillPresentersDoNotFightOverCrop)
                TEST_METHOD_PROPERTY(L"Description", L"Two live UniformToFill presenters of different aspect ratios attached to the same MediaPlayer do not rewrite NormalizedSourceRect on every frame while another presenter owns the session; transitioning the live owner to Uniform or full-frame UniformToFill retains uncropped ownership across ticks until it leaves or detaches, at which point the remaining presenter reclaims and applies its crop.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(UniformPresenterResetsCropFromStillAttachedUniformToFillPresenter)
                TEST_METHOD_PROPERTY(L"Description", L"A Uniform presenter attached to a MediaPlayer still held by an off-tree (cached page) or live UniformToFill presenter resets that presenter's applied crop to full frame while preserving an app-configured NormalizedSourceRect; returning to the cached UniformToFill presenter reapplies its crop.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ReturningToCachedCroppedPresenterTransfersOwnershipAndReappliesCrop)
                TEST_METHOD_PROPERTY(L"Description", L"Navigating from a cached UniformToFill presenter A to another cached UniformToFill presenter B (different or equal size) and back to A while keeping both bound off-tree reconciles the foreign owner once on live re-entry: A reapplies its own crop for different sizes, and for equal sizes takes ownership so detaching B does not clear A's crop.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(UniformToFillSourceChangeCropsPrerollBreakSession)
                TEST_METHOD_PROPERTY(L"Description", L"When a MediaPlayer attached to a UniformToFill presenter switches to a new Source that starts a preroll MediaBreak requiring the same crop, the presenter revalidates the active playback session and crops the break session; switching to Uniform restores both the break and main sessions.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } } }
} } } }
