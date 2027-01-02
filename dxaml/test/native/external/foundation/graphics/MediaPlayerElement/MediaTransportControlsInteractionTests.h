// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        class MediaTransportControlsInteractionTests : public WEX::TestClass<MediaTransportControlsInteractionTests>
        {
        public:
            BEGIN_TEST_CLASS(MediaTransportControlsInteractionTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(CommandsDropOutByDropoutOrderWhenNarrowAndReturnWhenWide)
                TEST_METHOD_PROPERTY(L"Description", L"When the transport controls get narrower than their command bar, the visible commands with the lowest DropoutOrder collapse first; widening restores them, highest order first.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CompactModeMovesPlayPauseLeftAndReordersTabs)
                TEST_METHOD_PROPERTY(L"Description", L"IsCompact moves the play/pause button to the left of the seek bar and sets the tab order of the compact layout; ShowAndHideAutomatically=false shows hidden controls.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PlaybackRateMenuListsRatesMarksCurrentAndSetsRate)
                TEST_METHOD_PROPERTY(L"Description", L"The playback rate button opens a menu of rates that marks the current rate (inserting a rate that is not in the list) and choosing an entry sets the playback rate.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PlaybackRateMenuOpensAtNegativeRate)
                TEST_METHOD_PROPERTY(L"Description", L"The playback rate menu opens while the playback rate is negative, lists that rate first and marks it, and choosing 1.00 returns to the normal rate.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(StopButtonReturnsToStartAndPauses)
                TEST_METHOD_PROPERTY(L"Description", L"The stop button pauses playback and moves the position back to the start.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(RepeatButtonCyclesRepeatModeForItemAndPlaybackList)
                TEST_METHOD_PROPERTY(L"Description", L"The repeat button toggles looping for a single item and cycles One/All/None for a MediaPlaybackList, and its name follows the repeat mode.")
                                TEST_METHOD_PROPERTY(L"TestPass:MinOSVer", WINDOWS_OS_VERSION_19H1) // RS5 rejects the repeat mode change request the button sends (E_INVALIDARG)
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VolumeSliderSetsVolumeMutesAtZeroAndFollowsMouseWheel)
                TEST_METHOD_PROPERTY(L"Description", L"The volume slider sets the player volume, mutes at zero and unmutes above zero, and the mouse wheel moves it in steps of two.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ControlPanelAutoHidesAndPointerInputKeepsItVisible)
                TEST_METHOD_PROPERTY(L"Description", L"While playing, the control panel hides after the pointer leaves, a pointer move shows it, a held mouse button keeps it visible, a press released over the panel or one of its commands keeps it visible, and a press released outside the panel lets it hide again.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(LeavingSeekBarFocusEngagementEndsScrubbing)
                TEST_METHOD_PROPERTY(L"Description", L"Moving the engaged seek bar while playing scrubs at rate 0; disengaging the seek bar ends scrubbing and restores the playback rate.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PlayPauseNameChangeIsReportedToAutomationClients)
                TEST_METHOD_PROPERTY(L"Description", L"When playback starts and pauses, the play/pause button's automation name change is raised to UI Automation clients.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PageUpAndPageDownOnSeekBarEndScrubbingAndRestorePlayback)
                TEST_METHOD_PROPERTY(L"Description", L"Pressing PageUp and PageDown on the focused MediaTransportControls seek bar ends scrubbing on KeyUp and restores normal playback rate.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(LosingSeekBarFocusWhileHoldingPageKeyEndsScrubbing)
                TEST_METHOD_PROPERTY(L"Description", L"Moving focus away from the seek bar while PageUp or PageDown is held restores the playback rate and hides the thumbnail.")
            END_TEST_METHOD()
        };

    } } }
} } } }
