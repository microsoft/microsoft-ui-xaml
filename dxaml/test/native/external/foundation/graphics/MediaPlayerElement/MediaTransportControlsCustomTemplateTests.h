// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        class MediaTransportControlsCustomTemplateTests : public WEX::TestClass<MediaTransportControlsCustomTemplateTests>
        {
        public:
            BEGIN_TEST_CLASS(MediaTransportControlsCustomTemplateTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(LegacyVolumePartsAreNamedAndDriveMuteAndVolume)
                TEST_METHOD_PROPERTY(L"Description", L"A template with the VolumeButton toggle and vertical/horizontal volume sliders gets named parts; the volume button shows the vertical volume or mutes, focus shows it, and the vertical slider sets the volume.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(LegacyTimeBufferingAndDownloadPartsFollowPlayback)
                TEST_METHOD_PROPERTY(L"Description", L"A template with button time elements, a slider buffering bar, an audio selection button and a seek bar with download and preview parts shows times, download progress and the preview time.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(LegacyAudioSelectionButtonListsTracksAndSelectsOne)
                TEST_METHOD_PROPERTY(L"Description", L"In a template with the legacy AudioSelectionButton, the button opens the audio track menu listing every track with the selected one marked, and choosing an entry selects that track.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(TemplateWithoutCommandBarFollowsExternalVisibilityStates)
                TEST_METHOD_PROPERTY(L"Description", L"Without a command bar the transport controls follow ControlPanelFadeIn/FadeOut states set by the app, so Show and Hide still change the panel afterwards.")
            END_TEST_METHOD()
        };

    } } }
} } } }
