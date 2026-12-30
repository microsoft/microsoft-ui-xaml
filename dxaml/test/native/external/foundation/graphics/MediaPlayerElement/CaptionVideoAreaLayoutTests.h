// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        class CaptionVideoAreaLayoutTests : public WEX::TestClass<CaptionVideoAreaLayoutTests>
        {
        public:
            BEGIN_TEST_CLASS(CaptionVideoAreaLayoutTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(CaptionAreaFollowsVideoRectangleForEachStretch)
                TEST_METHOD_PROPERTY(L"Description", L"The caption area covers the displayed video rectangle for Stretch None (element larger and smaller than the video), Fill, Uniform (letterboxed) and UniformToFill, a UniformToFill element narrower than the video shows source columns widened to even pixel edges (PlaybackSession.NormalizedSourceRect), and a resize or two Stretch changes in one UI-thread turn while a cue is shown redraw the line once.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CaptionAreaStaysAboveShownTransportControls)
                TEST_METHOD_PROPERTY(L"Description", L"With the transport controls shown, the caption area is the displayed video rectangle minus the part the control panel covers: all of the panel when the video fills the element, part of it with a narrow bottom bar, none when the panel lies in the bar.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CaptionsKeepRenderingAfterDeviceLost)
                TEST_METHOD_PROPERTY(L"Description", L"After the graphics device is lost, the shown caption stays rendered once and the next cue is rendered.")
            END_TEST_METHOD()
        };

    } } }
} } } }
