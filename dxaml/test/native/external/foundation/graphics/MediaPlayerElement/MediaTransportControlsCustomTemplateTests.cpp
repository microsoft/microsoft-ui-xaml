// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include "TestCleanupWrapper.h"
#include "MediaTransportControlsCustomTemplateTests.h"
#include "MediaTransportControlsTestHelpers.h"
#include <wil/resource.h>
#include <mutex>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        using namespace MediaTestHelpers;

        bool MediaTransportControlsCustomTemplateTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool MediaTransportControlsCustomTemplateTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool MediaTransportControlsCustomTemplateTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        namespace
        {
            namespace uia_provider = Microsoft::UI::Xaml::Automation::Provider;

            // Must be called on the UI thread: transport controls with an app template (the ControlTemplate content).
            xaml_controls::MediaTransportControls^ LoadTransportControls(const wchar_t* templateContent)
            {
                std::wstring markup =
                    L"<MediaTransportControls xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <MediaTransportControls.Template>"
                    L"    <ControlTemplate TargetType='MediaTransportControls'>";
                markup += templateContent;
                markup +=
                    L"    </ControlTemplate>"
                    L"  </MediaTransportControls.Template>"
                    L"</MediaTransportControls>";
                return safe_cast<xaml_controls::MediaTransportControls^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            }

            void UseTransportControls(MediaScene& scene, const wchar_t* templateContent)
            {
                scene.mtc = LoadTransportControls(templateContent);
                scene.mpe->TransportControls = scene.mtc;
            }

            // The 24-hour system time format the transport controls use for time texts (no AM/PM marker).
            std::wstring FormatTime(INT64 totalSeconds)
            {
                SYSTEMTIME time = {};
                time.wHour = static_cast<WORD>(totalSeconds / 3600);
                time.wMinute = static_cast<WORD>((totalSeconds % 3600) / 60);
                time.wSecond = static_cast<WORD>(totalSeconds % 60);
                wchar_t buffer[32] = {};
                VERIFY_IS_TRUE(GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOTIMEMARKER | TIME_FORCE24HOURFORMAT, &time, nullptr, buffer, ARRAYSIZE(buffer)) > 0);
                return buffer;
            }

            void SetRangeValue(xaml_controls::Slider^ slider, double value)
            {
                RunOnUIThread([&]()
                {
                    LOG_OUTPUT(L"%s value %.0f", slider->Name->Data(), value);
                    auto provider = safe_cast<uia_provider::IRangeValueProvider^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(slider));
                    provider->SetValue(value);
                });
                TestServices::WindowHelper->WaitForIdle();
            }

            const wchar_t* c_volumeTemplate =
                L"<Grid x:Name='RootGrid' Background='Transparent'>"
                L"  <VisualStateManager.VisualStateGroups>"
                L"    <VisualStateGroup x:Name='ControlPanelVisibilityStates'>"
                L"      <VisualState x:Name='ControlPanelFadeIn'><VisualState.Setters><Setter Target='ControlPanelGrid.Opacity' Value='1' /></VisualState.Setters></VisualState>"
                L"      <VisualState x:Name='ControlPanelFadeOut'><VisualState.Setters><Setter Target='ControlPanelGrid.Opacity' Value='0' /></VisualState.Setters></VisualState>"
                L"    </VisualStateGroup>"
                L"  </VisualStateManager.VisualStateGroups>"
                L"  <Grid x:Name='ControlPanelGrid' VerticalAlignment='Bottom' Background='Black'>"
                L"    <StackPanel Orientation='Horizontal'>"
                L"      <CommandBar x:Name='MediaControlsCommandBar' IsDynamicOverflowEnabled='False'>"
                L"        <CommandBar.PrimaryCommands><AppBarButton x:Name='PlayPauseButton' Width='40' /></CommandBar.PrimaryCommands>"
                L"      </CommandBar>"
                L"      <ToggleButton x:Name='VolumeButton' Content='Vol' />"
                L"      <Slider x:Name='VerticalVolumeSlider' Orientation='Vertical' Height='90' Minimum='0' Maximum='100' />"
                L"      <Slider x:Name='HorizontalVolumeSlider' Width='80' Minimum='0' Maximum='100' />"
                L"      <Slider x:Name='VolumeSlider' Width='80' Minimum='0' Maximum='100' />"
                L"      <Slider x:Name='ProgressSlider' Width='160' />"
                L"    </StackPanel>"
                L"  </Grid>"
                L"</Grid>";

            const wchar_t* c_timeTemplate =
                L"<Grid x:Name='RootGrid' Background='Transparent'>"
                L"  <Grid x:Name='ControlPanelGrid' VerticalAlignment='Bottom' Background='Black'>"
                L"    <StackPanel Orientation='Horizontal'>"
                L"      <CommandBar x:Name='MediaControlsCommandBar' IsDynamicOverflowEnabled='False'>"
                L"        <CommandBar.PrimaryCommands><AppBarButton x:Name='PlayPauseButton' Width='40' /></CommandBar.PrimaryCommands>"
                L"      </CommandBar>"
                L"      <Button x:Name='AudioSelectionButton' Content='Audio' />"
                L"      <Border x:Name='AvailableAudioTracksMenuFlyoutTarget' Width='8' Height='8'>"
                L"        <FlyoutBase.AttachedFlyout><MenuFlyout x:Name='AvailableAudioTracksMenuFlyout' ShouldConstrainToRootBounds='False' /></FlyoutBase.AttachedFlyout>"
                L"      </Border>"
                L"      <Slider x:Name='BufferingProgressBar' Width='40' />"
                L"      <Button x:Name='TimeElapsedElement' />"
                L"      <Button x:Name='TimeRemainingElement' />"
                L"      <Slider x:Name='ProgressSlider' Width='200'>"
                L"        <Slider.Template>"
                L"          <ControlTemplate TargetType='Slider'>"
                L"            <StackPanel>"
                L"              <Slider x:Name='DownloadProgressIndicator' Width='200' Minimum='0' Maximum='100' />"
                L"              <TextBlock x:Name='TimeElapsedPreview' />"
                L"            </StackPanel>"
                L"          </ControlTemplate>"
                L"        </Slider.Template>"
                L"      </Slider>"
                L"    </StackPanel>"
                L"  </Grid>"
                L"</Grid>";

            // In-memory MediaStreamSource with a small uncompressed (NV12) video stream and one silent 16-bit stereo PCM
            // stream per audio descriptor. The video stream keeps the source playable on machines without an audio device.
            struct SyntheticStream
            {
                Microsoft::WRL::ComPtr<IUnknown> identity;
                INT64 nextTimestamp = 0;
                INT64 sampleDuration = 0;
                unsigned int sampleBytes = 0;
            };

            struct SyntheticSourceState
            {
                std::mutex lock;
                std::vector<SyntheticStream> streams;
                INT64 duration = 0;
            };

            const unsigned int c_sampleRate = 48000;
            const unsigned int c_audioSampleBytes = c_sampleRate / 50 * 2 /*channels*/ * 2 /*bytes per sample*/; // 20 ms
            const INT64 c_audioSampleDuration = c_hnsPerSecond / 50;
            const unsigned int c_videoWidth = 64;
            const unsigned int c_videoHeight = 64;
            const unsigned int c_videoSampleBytes = c_videoWidth * c_videoHeight * 3 / 2; // NV12
            const INT64 c_videoSampleDuration = c_hnsPerSecond / 10; // 10 frames per second

            Microsoft::WRL::ComPtr<IUnknown> GetIdentity(Platform::Object^ object)
            {
                Microsoft::WRL::ComPtr<IUnknown> identity;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->QueryInterface(IID_PPV_ARGS(&identity)));
                return identity;
            }

            wmcore::AudioStreamDescriptor^ CreateNamedPcmDescriptor(Platform::String^ name)
            {
                auto descriptor = ref new wmcore::AudioStreamDescriptor(::Windows::Media::MediaProperties::AudioEncodingProperties::CreatePcm(c_sampleRate, 2, 16));
                descriptor->Name = name;
                return descriptor;
            }

            wmcore::MediaStreamSource^ CreateSyntheticSource(const std::vector<wmcore::AudioStreamDescriptor^>& audioDescriptors, INT64 durationHns)
            {
                auto state = std::make_shared<SyntheticSourceState>();
                state->duration = durationHns;

                auto videoProperties = ::Windows::Media::MediaProperties::VideoEncodingProperties::CreateUncompressed(
                    ::Windows::Media::MediaProperties::MediaEncodingSubtypes::Nv12, c_videoWidth, c_videoHeight);
                videoProperties->FrameRate->Numerator = 10;
                videoProperties->FrameRate->Denominator = 1;
                auto videoDescriptor = ref new wmcore::VideoStreamDescriptor(videoProperties);

                SyntheticStream video;
                video.identity = GetIdentity(videoDescriptor);
                video.sampleDuration = c_videoSampleDuration;
                video.sampleBytes = c_videoSampleBytes;
                state->streams.push_back(video);

                auto source = ref new wmcore::MediaStreamSource(videoDescriptor);
                for (auto descriptor : audioDescriptors)
                {
                    SyntheticStream audio;
                    audio.identity = GetIdentity(descriptor);
                    audio.sampleDuration = c_audioSampleDuration;
                    audio.sampleBytes = c_audioSampleBytes;
                    state->streams.push_back(audio);
                    source->AddStreamDescriptor(descriptor);
                }
                wf::TimeSpan duration;
                duration.Duration = durationHns;
                source->Duration = duration;
                source->CanSeek = true;
                wf::TimeSpan noBuffering;
                noBuffering.Duration = 0;
                source->BufferTime = noBuffering;

                source->Starting += ref new wf::TypedEventHandler<wmcore::MediaStreamSource^, wmcore::MediaStreamSourceStartingEventArgs^>(
                    [state](wmcore::MediaStreamSource^, wmcore::MediaStreamSourceStartingEventArgs^ args)
                {
                    auto request = args->Request;
                    wf::TimeSpan start;
                    start.Duration = (request->StartPosition != nullptr) ? request->StartPosition->Value.Duration : 0;
                    {
                        std::lock_guard<std::mutex> guard(state->lock);
                        for (auto& stream : state->streams)
                        {
                            stream.nextTimestamp = start.Duration;
                        }
                    }
                    request->SetActualStartPosition(start);
                });

                source->SampleRequested += ref new wf::TypedEventHandler<wmcore::MediaStreamSource^, wmcore::MediaStreamSourceSampleRequestedEventArgs^>(
                    [state](wmcore::MediaStreamSource^, wmcore::MediaStreamSourceSampleRequestedEventArgs^ args)
                {
                    auto request = args->Request;
                    Microsoft::WRL::ComPtr<IUnknown> identity;
                    if (FAILED(reinterpret_cast<IInspectable*>(request->StreamDescriptor)->QueryInterface(IID_PPV_ARGS(&identity))))
                    {
                        return; // No sample: end of stream.
                    }

                    wf::TimeSpan timestamp;
                    wf::TimeSpan sampleDuration;
                    unsigned int sampleBytes = 0;
                    {
                        std::lock_guard<std::mutex> guard(state->lock);
                        SyntheticStream* stream = nullptr;
                        for (auto& candidate : state->streams)
                        {
                            if (candidate.identity.Get() == identity.Get())
                            {
                                stream = &candidate;
                            }
                        }
                        if (stream == nullptr || stream->nextTimestamp >= state->duration)
                        {
                            return; // No sample: end of stream.
                        }
                        timestamp.Duration = stream->nextTimestamp;
                        sampleDuration.Duration = stream->sampleDuration;
                        sampleBytes = stream->sampleBytes;
                        stream->nextTimestamp += stream->sampleDuration;
                    }

                    auto writer = ref new ::Windows::Storage::Streams::DataWriter();
                    writer->WriteBytes(ref new Platform::Array<unsigned char>(sampleBytes));
                    auto sample = wmcore::MediaStreamSample::CreateFromBuffer(writer->DetachBuffer(), timestamp);
                    sample->Duration = sampleDuration;
                    request->Sample = sample;
                });

                return source;
            }

            const wchar_t* c_noCommandBarTemplate =
                L"<Grid x:Name='RootGrid' Background='Transparent'>"
                L"  <VisualStateManager.VisualStateGroups>"
                L"    <VisualStateGroup x:Name='ControlPanelVisibilityStates'>"
                L"      <VisualState x:Name='ControlPanelFadeIn'><VisualState.Setters><Setter Target='ControlPanelGrid.Opacity' Value='1' /></VisualState.Setters></VisualState>"
                L"      <VisualState x:Name='ControlPanelFadeOut'><VisualState.Setters><Setter Target='ControlPanelGrid.Opacity' Value='0' /></VisualState.Setters></VisualState>"
                L"    </VisualStateGroup>"
                L"  </VisualStateManager.VisualStateGroups>"
                L"  <Grid x:Name='ControlPanelGrid' VerticalAlignment='Bottom' Height='48' Background='Black'>"
                L"    <Slider x:Name='ProgressSlider' />"
                L"  </Grid>"
                L"</Grid>";
        }

        //------------------------------------------------------------------------
        // Test case: legacy volume parts
        //------------------------------------------------------------------------
        void MediaTransportControlsCustomTemplateTests::LegacyVolumePartsAreNamedAndDriveMuteAndVolume()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            xaml_controls::Button^ outsideButton = nullptr;
            CreateMediaScene(scene, 860, 360, true /*transportControls*/, [&outsideButton](MediaScene& s)
            {
                UseTransportControls(s, c_volumeTemplate);
                s.player->IsLoopingEnabled = true;
                // A focusable element outside the media element to move keyboard focus out of the controls.
                outsideButton = ref new xaml_controls::Button();
                outsideButton->Content = L"Outside";
                s.outside->Child = outsideButton;
            });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });

            xaml_primitives::ToggleButton^ volumeButton = nullptr;
            xaml_controls::Slider^ verticalSlider = nullptr;
            RunOnUIThread([&]()
            {
                volumeButton = FindPart<xaml_primitives::ToggleButton>(scene.mpe, L"VolumeButton");
                verticalSlider = FindPart<xaml_controls::Slider>(scene.mpe, L"VerticalVolumeSlider");
                VerifyNameAndToolTip(volumeButton, L"Volume", L"VolumeButton");
                VerifyNameAndToolTip(verticalSlider, L"Volume", L"VerticalVolumeSlider");
                VerifyNameAndToolTip(FindPart<xaml_controls::Slider>(scene.mpe, L"HorizontalVolumeSlider"), L"Volume", L"HorizontalVolumeSlider");
                VerifyNameAndToolTip(FindPart<xaml_controls::Slider>(scene.mpe, L"VolumeSlider"), L"Volume", L"VolumeSlider");
                scene.player->IsMuted = true;
            });

            auto player = scene.player;
            // The volume button is a two-state ToggleButton (IsThreeState is false): every click leaves IsChecked set and
            // flips it.
            RunOnUIThread([&]() { VERIFY_IS_FALSE(volumeButton->IsThreeState, L"Precondition: the volume button is a two-state toggle button"); });
            auto clickVolumeButton = [&](const wchar_t* step)
            {
                bool before = false;
                RunOnUIThread([&]()
                {
                    auto isChecked = volumeButton->IsChecked;
                    VERIFY_IS_NOT_NULL(isChecked, WEX::Common::String().Format(L"%s: the volume button has a checked state before the click", step));
                    before = isChecked != nullptr && isChecked->Value;
                });
                InvokeButton(volumeButton);
                RunOnUIThread([&]()
                {
                    auto isChecked = volumeButton->IsChecked;
                    VERIFY_IS_NOT_NULL(isChecked, WEX::Common::String().Format(L"%s: the volume button has a checked state after the click", step));
                    if (isChecked != nullptr)
                    {
                        VERIFY_ARE_EQUAL(!before, isChecked->Value, WEX::Common::String().Format(L"%s: the click flips the volume button", step));
                    }
                });
            };
            LOG_OUTPUT(L"First click shows the vertical volume and unmutes, the second hides it and mutes.");
            clickVolumeButton(L"Volume click 1");
            WaitUntil([player]() { return !player->IsMuted; }, L"unmuted by showing the vertical volume");
            clickVolumeButton(L"Volume click 2");
            WaitUntil([player]() { return player->IsMuted; }, L"muted by hiding the vertical volume");

            LOG_OUTPUT(L"Keyboard focus moving through the vertical slider to the volume button shows the vertical volume again.");
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(verticalSlider->Focus(xaml::FocusState::Keyboard), L"Focus the vertical volume slider");
                VERIFY_IS_TRUE(IsSameObject(verticalSlider, xaml_input::FocusManager::GetFocusedElement(scene.mpe->XamlRoot)), L"The vertical slider has focus");
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(volumeButton->Focus(xaml::FocusState::Keyboard), L"Focus the volume button");
                VERIFY_IS_TRUE(IsSameObject(volumeButton, xaml_input::FocusManager::GetFocusedElement(scene.mpe->XamlRoot)), L"The volume button has focus");
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"With the vertical volume already shown by focus, a click mutes and hides it; the next click unmutes.");
            clickVolumeButton(L"Volume click 3");
            RunOnUIThread([&]() { VERIFY_IS_TRUE(scene.player->IsMuted, L"The click hides the focus-shown vertical volume and keeps the player muted"); });
            clickVolumeButton(L"Volume click 4");
            WaitUntil([player]() { return !player->IsMuted; }, L"unmuted by showing the vertical volume again");

            LOG_OUTPUT(L"The vertical slider drives the player volume over the volume slider range.");
            SetRangeValue(verticalSlider, 40);
            WaitUntil([player]() { return std::abs(player->Volume - 0.40) < 0.001 && !player->IsMuted; }, L"volume 0.40");
            SetRangeValue(verticalSlider, 0);
            WaitUntil([player]() { return player->Volume == 0.0 && player->IsMuted; }, L"volume 0 mutes");

            const wchar_t* group = L"ControlPanelVisibilityStates";
            const std::chrono::milliseconds hideTimeout(20000);
            LOG_OUTPUT(L"Playing with keyboard focus and the pointer outside the element, the panel hides on its own.");
            PlayAndWait(scene);
            RunOnUIThread([&]() { VERIFY_IS_TRUE(outsideButton->Focus(xaml::FocusState::Keyboard), L"Focus the button outside the element"); });
            TestServices::InputHelper->MoveMouse(outsideButton);
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeOut", hideTimeout);

            LOG_OUTPUT(L"With keyboard focus on the vertical slider, a click on the volume button mutes and hides the vertical volume; the next click unmutes.");
            SetRangeValue(verticalSlider, 40);
            WaitUntil([player]() { return std::abs(player->Volume - 0.40) < 0.001 && !player->IsMuted; }, L"volume 0.40 and unmuted");
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(verticalSlider->Focus(xaml::FocusState::Keyboard), L"Focus the vertical volume slider");
                VERIFY_IS_TRUE(IsSameObject(verticalSlider, xaml_input::FocusManager::GetFocusedElement(scene.mpe->XamlRoot)), L"The vertical slider has focus");
            });
            TestServices::WindowHelper->WaitForIdle();
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeIn");
            // Hiding the control panel also hid the vertical volume, so the first click shows it again and keeps the sound on.
            clickVolumeButton(L"Volume click 5");
            RunOnUIThread([&]() { VERIFY_IS_FALSE(scene.player->IsMuted, L"The first click after the panel was hidden shows the vertical volume and does not mute"); });
            clickVolumeButton(L"Volume click 6");
            WaitUntil([player]() { return player->IsMuted; }, L"muted by hiding the vertical volume while its slider has focus");
            RunOnUIThread([&]() { VERIFY_IS_TRUE(IsSameObject(verticalSlider, xaml_input::FocusManager::GetFocusedElement(scene.mpe->XamlRoot)), L"Precondition: the vertical slider kept focus"); });
            clickVolumeButton(L"Volume click 7");
            WaitUntil([player]() { return !player->IsMuted; }, L"unmuted: the previous click hid the vertical volume");

            LOG_OUTPUT(L"Keyboard focus leaving the vertical slider for an element outside: the panel hides on its own again.");
            RunOnUIThread([&]() { VERIFY_IS_TRUE(outsideButton->Focus(xaml::FocusState::Keyboard), L"Focus the button outside the element"); });
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeOut", hideTimeout);
        }

        //------------------------------------------------------------------------
        // Test case: legacy time, buffering and download parts
        //------------------------------------------------------------------------
        void MediaTransportControlsCustomTemplateTests::LegacyTimeBufferingAndDownloadPartsFollowPlayback()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 900, 360, true /*transportControls*/, [](MediaScene& s) { UseTransportControls(s, c_timeTemplate); });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });

            xaml_controls::Button^ elapsed = nullptr;
            xaml_controls::Button^ remaining = nullptr;
            xaml_controls::Slider^ seekBar = nullptr;
            RunOnUIThread([&]()
            {
                VerifyNameAndToolTip(FindPart<xaml_controls::Button>(scene.mpe, L"AudioSelectionButton"), L"Show audio selection menu", L"AudioSelectionButton");
                auto audioMenu = safe_cast<xaml_controls::MenuFlyout^>(xaml_primitives::FlyoutBase::GetAttachedFlyout(
                    FindPart<xaml::FrameworkElement>(scene.mpe, L"AvailableAudioTracksMenuFlyoutTarget")));
                VERIFY_IS_TRUE(audioMenu->ShouldConstrainToRootBounds, L"The transport controls constrain the audio track menu to the root bounds (the template sets False)");
                VerifyText(L"Buffering Progress", xaml_automation::AutomationProperties::GetName(FindPart<xaml_controls::Slider>(scene.mpe, L"BufferingProgressBar")),
                    L"Buffering bar automation name");
                elapsed = FindPart<xaml_controls::Button>(scene.mpe, L"TimeElapsedElement");
                remaining = FindPart<xaml_controls::Button>(scene.mpe, L"TimeRemainingElement");
                seekBar = FindPart<xaml_controls::Slider>(scene.mpe, L"ProgressSlider");
            });

            LOG_OUTPUT(L"The seek bar template's download indicator shows the download progress in percent.");
            xaml_controls::Slider^ download = nullptr;
            WaitUntil([&download, seekBar]()
            {
                download = dynamic_cast<xaml_controls::Slider^>(TreeHelper::GetVisualChildByName(seekBar, L"DownloadProgressIndicator"));
                return download != nullptr && xaml_automation::AutomationProperties::GetName(download)->Length() > 0;
            }, L"the download indicator to be named");
            auto player = scene.player;
            WaitUntil([download, player]() { return download->Value == player->PlaybackSession->DownloadProgress * 100.0; }, L"download indicator value");
            RunOnUIThread([&]()
            {
                VerifyText(L"Download Progress", xaml_automation::AutomationProperties::GetName(download), L"Download indicator name");
                LOG_OUTPUT(L"DownloadProgress %f -> indicator %f", scene.player->PlaybackSession->DownloadProgress, download->Value);
            });

            LOG_OUTPUT(L"Button time elements show the elapsed and remaining time as their content.");
            SeekTo(scene.player, 25 * c_hnsPerSecond / 10);
            INT64 durationSeconds = 0;
            RunOnUIThread([&]() { durationSeconds = scene.player->PlaybackSession->NaturalDuration.Duration / c_hnsPerSecond; });
            VERIFY_IS_GREATER_THAN(durationSeconds, 3LL, L"Precondition: the media is longer than three seconds");
            const std::wstring expectedElapsed = FormatTime(2);
            const std::wstring expectedRemaining = FormatTime(durationSeconds - 2);
            WaitUntil([elapsed, remaining, expectedElapsed, expectedRemaining]()
            {
                auto elapsedText = dynamic_cast<Platform::String^>(elapsed->Content);
                auto remainingText = dynamic_cast<Platform::String^>(remaining->Content);
                return elapsedText != nullptr && remainingText != nullptr &&
                    expectedElapsed == elapsedText->Data() && expectedRemaining == remainingText->Data();
            }, WEX::Common::String().Format(L"time buttons '%s' / '%s'", expectedElapsed.c_str(), expectedRemaining.c_str()));

            LOG_OUTPUT(L"With a ThumbnailRequested handler, moving the seek bar fills the preview time text of the seek bar template.");
            auto requests = std::make_shared<std::atomic<int>>(0);
            auto thumbnailRegistration = CreateSafeEventRegistration(xaml_controls::MediaTransportControls, ThumbnailRequested);
            RunOnUIThread([&]()
            {
                thumbnailRegistration.Attach(
                    scene.mtc,
                    ref new wf::TypedEventHandler<xaml_controls::MediaTransportControls^, xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^>(
                        [requests](xaml_controls::MediaTransportControls^, xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^) { ++(*requests); }));
            });
            DoAndWaitForSeekCompleted(scene.player, [&]()
            {
                RunOnUIThread([&]() { seekBar->Value = seekBar->Minimum + (seekBar->Maximum - seekBar->Minimum) * 0.5; });
            });
            VERIFY_IS_GREATER_THAN_OR_EQUAL(requests->load(), 1, L"Moving the seek bar requested a thumbnail");
            xaml_controls::TextBlock^ preview = nullptr;
            RunOnUIThread([&]() { preview = FindPart<xaml_controls::TextBlock>(seekBar, L"TimeElapsedPreview"); });
            WaitUntil([preview, elapsed]()
            {
                auto elapsedText = dynamic_cast<Platform::String^>(elapsed->Content);
                return elapsedText != nullptr && preview->Text->Length() > 0 && wcscmp(preview->Text->Data(), elapsedText->Data()) == 0;
            }, L"the preview time to match the elapsed time");
        }

        //------------------------------------------------------------------------
        // Test case: legacy audio selection button
        //------------------------------------------------------------------------
        void MediaTransportControlsCustomTemplateTests::LegacyAudioSelectionButtonListsTracksAndSelectsOne()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 900, 360, true /*transportControls*/, [](MediaScene& s) { UseTransportControls(s, c_timeTemplate); });
            wmpb::MediaPlaybackItem^ item = nullptr;
            OpenSource(scene, [&item]()
            {
                std::vector<wmcore::AudioStreamDescriptor^> descriptors = { CreateNamedPcmDescriptor(L"Main"), CreateNamedPcmDescriptor(L"Commentary") };
                item = ref new wmpb::MediaPlaybackItem(wmcore::MediaSource::CreateFromMediaStreamSource(CreateSyntheticSource(descriptors, 60 * c_hnsPerSecond)));
                return item;
            });

            xaml_controls::Button^ audioButton = nullptr;
            xaml_controls::MenuFlyout^ menu = nullptr;
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(2u, item->AudioTracks->Size, L"Precondition: one audio track per audio stream");
                VERIFY_ARE_EQUAL(0, item->AudioTracks->SelectedIndex, L"Precondition: the first audio track is selected");
                // The menu names a track by its label first. Stream descriptor names do not reliably reach the audio
                // tracks on every OS (RS5 drops the first one), so the app labels the tracks.
                item->AudioTracks->GetAt(0)->Label = L"Main";
                item->AudioTracks->GetAt(1)->Label = L"Commentary";
                audioButton = FindPart<xaml_controls::Button>(scene.mpe, L"AudioSelectionButton");
                menu = safe_cast<xaml_controls::MenuFlyout^>(xaml_primitives::FlyoutBase::GetAttachedFlyout(
                    FindPart<xaml::FrameworkElement>(scene.mpe, L"AvailableAudioTracksMenuFlyoutTarget")));
                VERIFY_IS_FALSE(menu->IsOpen, L"Precondition: the audio track menu is closed");
            });

            auto openMenu = [&]()
            {
                InvokeButton(audioButton);
                auto audioMenu = menu;
                WaitUntil([audioMenu]() { return audioMenu->IsOpen; }, L"the audio track menu to open");
            };
            // Runs 'action' on the UI thread and waits until the menu raised Closed (it can only be shown again after that).
            auto doAndWaitForMenuClosed = [&](std::function<void()> action)
            {
                auto closed = std::make_shared<Event>();
                auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
                RunOnUIThread([&]()
                {
                    closedRegistration.Attach(menu, ref new wf::EventHandler<Platform::Object^>([closed](Platform::Object^, Platform::Object^) { closed->Set(); }));
                    action();
                });
                closed->WaitFor(c_eventTimeout);
                TestServices::WindowHelper->WaitForIdle();
            };

            LOG_OUTPUT(L"The audio selection button opens the track menu: one entry per track, the selected one marked.");
            openMenu();
            RunOnUIThread([&]() { VerifyMenuItemTexts({ L"Main (On)", L"Commentary" }, GetMenuItemTexts(menu)); });

            LOG_OUTPUT(L"Choosing the second entry selects the second audio track.");
            doAndWaitForMenuClosed([&]()
            {
                safe_cast<xaml_automation_peers::MenuFlyoutItemAutomationPeer^>(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(menu->Items->GetAt(1)))->Invoke();
            });
            auto playbackItem = item;
            WaitUntil([playbackItem]() { return playbackItem->AudioTracks->SelectedIndex == 1; }, L"the second audio track to be selected");

            LOG_OUTPUT(L"Reopening marks the newly selected track.");
            openMenu();
            RunOnUIThread([&]() { VerifyMenuItemTexts({ L"Main", L"Commentary (On)" }, GetMenuItemTexts(menu)); });
            doAndWaitForMenuClosed([&]() { menu->Hide(); });
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(menu->IsOpen, L"The audio track menu is closed");
                VERIFY_ARE_EQUAL(1, item->AudioTracks->SelectedIndex, L"Closing the menu keeps the selection");
                item = nullptr;
            });
        }

        //------------------------------------------------------------------------
        // Test case: a template without a command bar follows visibility states set by the app
        //------------------------------------------------------------------------
        void MediaTransportControlsCustomTemplateTests::TemplateWithoutCommandBarFollowsExternalVisibilityStates()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 860, 360, true /*transportControls*/, [](MediaScene& s) { UseTransportControls(s, c_noCommandBarTemplate); });

            const wchar_t* group = L"ControlPanelVisibilityStates";
            xaml::UIElement^ panel = nullptr;
            RunOnUIThread([&]()
            {
                panel = FindPart<xaml::UIElement>(scene.mpe, L"ControlPanelGrid");
                // The controls start shown; the template may not have entered a state of the group yet.
                auto initialState = GetCurrentStateName(scene.mtc, group);
                LOG_OUTPUT(L"Initial panel state: %s", initialState == nullptr ? L"<none>" : initialState->Data());
                VERIFY_IS_TRUE(initialState == nullptr || wcscmp(initialState->Data(), L"ControlPanelFadeOut") != 0, L"The panel does not start faded out");
                VERIFY_ARE_EQUAL(1.0, panel->Opacity, L"The panel starts visible");

                LOG_OUTPUT(L"The app fades the panel out; Show() then brings it back.");
                VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(scene.mtc, L"ControlPanelFadeOut", false));
                VERIFY_ARE_EQUAL(0.0, panel->Opacity);
            });
            // The controls learn about a state the app entered from the group's CurrentStateChanged event, which is
            // raised asynchronously, so let it arrive before calling Show()/Hide().
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VerifyText(L"ControlPanelFadeOut", GetCurrentStateName(scene.mtc, group), L"App fade-out");
                scene.mtc->Show();
                VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, group), L"Show() after an app fade-out");
                VERIFY_ARE_EQUAL(1.0, panel->Opacity);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Hide() hides it; the app fades it in; Hide() then hides it again.");
                scene.mtc->Hide();
                VerifyText(L"ControlPanelFadeOut", GetCurrentStateName(scene.mtc, group), L"Hide()");
                VERIFY_ARE_EQUAL(0.0, panel->Opacity);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(scene.mtc, L"ControlPanelFadeIn", false));
                VERIFY_ARE_EQUAL(1.0, panel->Opacity);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, group), L"App fade-in");
                scene.mtc->Hide();
                VerifyText(L"ControlPanelFadeOut", GetCurrentStateName(scene.mtc, group), L"Hide() after an app fade-in");
                VERIFY_ARE_EQUAL(0.0, panel->Opacity);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Show() after Hide() shows it once more.");
                scene.mtc->Show();
                VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, group), L"Show() after Hide()");
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, group), L"The panel stays shown once the state change was processed");
                VERIFY_ARE_EQUAL(1.0, panel->Opacity);
            });

            LOG_OUTPUT(L"While playing with the pointer outside, a panel the app fades in is faded out again by the controls after their timeout.");
            RunOnUIThread([&]() { scene.player->IsLoopingEnabled = true; });
            OpenSource(scene, []() { return CreateMediaItem(L"blueframe_video.mp4"); });
            PlayAndWait(scene);
            TestServices::InputHelper->MoveMouse(scene.outside);
            RunOnUIThread([&]() { scene.mtc->Hide(); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VerifyText(L"ControlPanelFadeOut", GetCurrentStateName(scene.mtc, group), L"Hidden before the app fade-in"); });
            RunOnUIThread([&]() { VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(scene.mtc, L"ControlPanelFadeIn", false)); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VerifyText(L"ControlPanelFadeIn", GetCurrentStateName(scene.mtc, group), L"App fade-in while playing"); });
            WaitForVisualState(scene.mtc, group, L"ControlPanelFadeOut", std::chrono::milliseconds(20000));
            RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0.0, panel->Opacity, L"The controls faded the panel out"); });
        }

    } } }
} } } }
