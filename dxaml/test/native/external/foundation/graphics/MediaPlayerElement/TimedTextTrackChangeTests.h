// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        class TimedTextTrackChangeTests : public WEX::TestClass<TimedTextTrackChangeTests>
        {
        public:
            BEGIN_TEST_CLASS(TimedTextTrackChangeTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(RemovingExternalCaptionTrackKeepsOtherTrackRendering)
                TEST_METHOD_PROPERTY(L"Description", L"After the first of two presented external caption tracks is removed from the media source of the current playback item, the remaining track still renders both of its cues (including the one active together with the removed track's cue) and the removed track's cue is no longer rendered.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(RemovingMiddleCaptionTrackKeepsOuterTracksRendering)
                TEST_METHOD_PROPERTY(L"Description", L"After the middle one of three presented external caption tracks with simultaneous cues is removed from the media source of the current playback item, the first and the third track (now at index 1) still render their cues once each and the removed track's cue is no longer rendered.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(IgnoredAlphaImageCueIsNotRenderedWhenItEnters)
                TEST_METHOD_PROPERTY(L"Description", L"In a presented image subtitle track, an image cue whose bitmap alpha is premultiplied renders in a region with its extent, while a later-entered image cue whose bitmap alpha is ignored is not rendered.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } } }
} } } }
