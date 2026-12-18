// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TimedTextTrackChangeTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include "TestCleanupWrapper.h"
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <MediaHelperMPE.h>
#include "SyntheticVideoTestHelpers.h"
#include <atomic>
#include <thread>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        namespace
        {
            namespace wmpb = ::Windows::Media::Playback;
            namespace wmcore = ::Windows::Media::Core;
            namespace wgri = ::Windows::Graphics::Imaging;
            using namespace SyntheticVideo;

            const std::chrono::milliseconds c_renderTimeout(10000);
            const std::chrono::milliseconds c_settleTime(500);

            // Releases the scene on the UI thread (also on failure paths).
            struct CaptionScene
            {
                xaml_controls::Grid^ root = nullptr;
                xaml_controls::MediaPlayerElement^ mpe = nullptr;
                wmpb::MediaPlayer^ player = nullptr;
                wmpb::MediaPlaybackItem^ item = nullptr;

                ~CaptionScene()
                {
                    try
                    {
                        RunOnUIThread([this]()
                        {
                            if (player != nullptr)
                            {
                                try
                                {
                                    player->Pause();
                                }
                                catch (Platform::Exception^)
                                {
                                    WEX::Logging::Log::Warning(L"Failed to pause the player");
                                }
                            }
                            item = nullptr;
                            mpe = nullptr;
                            root = nullptr;
                            player = nullptr;
                        });
                    }
                    catch (...)
                    {
                        WEX::Logging::Log::Warning(L"Failed to release the caption scene on the UI thread");
                    }
                }
            };

            // Track list changes reported to the app by TimedMetadataTracksChanged (raised on a media thread); read after
            // the events below fired.
            struct TrackChanges
            {
                std::atomic<unsigned int> inserted{ 0 };
                std::atomic<unsigned int> removed{ 0 };
                std::atomic<int> removedIndex{ -1 };
                unsigned int expectedInserted = 0;
                Event allInserted;
                Event anyRemoved;
            };

            // Opens blueframe_video.mp4 (7 s, paused, no transport controls) in a 500x500 window.
            void CreateCaptionScene(CaptionScene& scene)
            {
                TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));
                RunOnUIThread([&]()
                {
                    scene.root = ref new xaml_controls::Grid();
                    scene.player = ref new wmpb::MediaPlayer();
                    scene.player->AutoPlay = false;
                    scene.mpe = ref new xaml_controls::MediaPlayerElement();
                    scene.mpe->AreTransportControlsEnabled = false;
                    scene.mpe->SetMediaPlayer(scene.player);
                    scene.root->Children->Append(scene.mpe);
                    TestServices::WindowHelper->WindowContent = scene.root;
                });
                TestServices::WindowHelper->WaitForIdle();

                OpenAndWait(scene.player, [&]()
                {
                    auto uri = ref new wf::Uri(MediaHelperMPE::GetDefaultResourcePath() + L"blueframe_video.mp4");
                    scene.item = ref new wmpb::MediaPlaybackItem(wmcore::MediaSource::CreateFromUri(uri));
                    scene.mpe->Source = scene.item;
                });
            }

            // Appends the tracks to the source's external timed metadata tracks and presents each one as soon as the
            // playback item reports it. 'registration' observes the item's track list for the rest of the test.
            void AddPresentedTracks(
                CaptionScene& scene,
                const std::vector<wmcore::TimedMetadataTrack^>& tracks,
                const std::shared_ptr<TrackChanges>& changes,
                SafeEventRegistrationType(wmpb::MediaPlaybackItem, TimedMetadataTracksChanged)& registration)
            {
                changes->expectedInserted = static_cast<unsigned int>(tracks.size());
                RunOnUIThread([&]()
                {
                    registration.Attach(
                        scene.item,
                        ref new wf::TypedEventHandler<wmpb::MediaPlaybackItem^, wfc::IVectorChangedEventArgs^>(
                            [changes](wmpb::MediaPlaybackItem^ sender, wfc::IVectorChangedEventArgs^ args)
                    {
                        if (args->CollectionChange == wfc::CollectionChange::ItemInserted)
                        {
                            sender->TimedMetadataTracks->SetPresentationMode(args->Index, wmpb::TimedMetadataTrackPresentationMode::PlatformPresented);
                            if (++changes->inserted == changes->expectedInserted)
                            {
                                changes->allInserted.Set();
                            }
                        }
                        else if (args->CollectionChange == wfc::CollectionChange::ItemRemoved)
                        {
                            changes->removedIndex.store(static_cast<int>(args->Index));
                            ++changes->removed;
                            changes->anyRemoved.Set();
                        }
                    }));

                    for (auto track : tracks)
                    {
                        scene.item->Source->ExternalTimedMetadataTracks->Append(track);
                    }
                });
                VERIFY_IS_TRUE(changes->allInserted.WaitForNoThrow(c_mediaTimeout), L"Precondition: the playback item reports every added track");
                TestServices::WindowHelper->WaitForIdle();
            }

            wmcore::TimedTextCue^ CreateTextCue(INT64 startMs, INT64 durationMs, Platform::String^ text)
            {
                auto cue = ref new wmcore::TimedTextCue();
                cue->StartTime = Milliseconds(startMs);
                cue->Duration = Milliseconds(durationMs);
                auto line = ref new wmcore::TimedTextLine();
                line->Text = text;
                cue->Lines->Append(line);
                return cue;
            }

            wmcore::TimedMetadataTrack^ CreateCaptionTrack(Platform::String^ id, INT64 startMs, INT64 durationMs, Platform::String^ text)
            {
                auto track = ref new wmcore::TimedMetadataTrack(id, L"en", wmcore::TimedMetadataKind::Caption);
                track->AddCue(CreateTextCue(startMs, durationMs, text));
                return track;
            }

            Platform::String^ GetInlineText(xaml_controls::TextBlock^ textBlock)
            {
                std::wstring text;
                for (unsigned int i = 0; i < textBlock->Inlines->Size; i++)
                {
                    if (auto run = dynamic_cast<xaml_docs::Run^>(textBlock->Inlines->GetAt(i)))
                    {
                        text += run->Text->Data();
                    }
                }
                return ref new Platform::String(text.c_str());
            }

            // Caption TextBlocks (not the offset outline copies) that render 'text'. Must be called on the UI thread.
            std::vector<xaml_controls::TextBlock^> FindCaptionLines(xaml_controls::MediaPlayerElement^ mpe, Platform::String^ text)
            {
                auto textBlocks = ref new Platform::Collections::Vector<xaml_controls::TextBlock^>();
                TreeHelper::GetVisualChildrenByType<xaml_controls::TextBlock>(mpe, textBlocks);
                std::vector<xaml_controls::TextBlock^> lines;
                for (unsigned int i = 0; i < textBlocks->Size; i++)
                {
                    auto textBlock = textBlocks->GetAt(i);
                    if (dynamic_cast<xaml_media::TranslateTransform^>(textBlock->RenderTransform) == nullptr &&
                        Platform::String::CompareOrdinal(GetInlineText(textBlock), text) == 0)
                    {
                        lines.push_back(textBlock);
                    }
                }
                return lines;
            }

            unsigned int CountCaptionLines(xaml_controls::MediaPlayerElement^ mpe, Platform::String^ text)
            {
                return static_cast<unsigned int>(FindCaptionLines(mpe, text).size());
            }

            // Must be called on the UI thread.
            bool HasCaptionLines(xaml_controls::MediaPlayerElement^ mpe, unsigned int alpha, unsigned int bravoEarly, unsigned int bravo)
            {
                return CountCaptionLines(mpe, L"Alpha caption") == alpha &&
                    CountCaptionLines(mpe, L"Bravo early caption") == bravoEarly &&
                    CountCaptionLines(mpe, L"Bravo caption") == bravo;
            }

            // Images that render image cues (their source is the cue's bitmap). Must be called on the UI thread.
            std::vector<xaml_controls::Image^> FindCueImages(xaml_controls::MediaPlayerElement^ mpe)
            {
                auto images = ref new Platform::Collections::Vector<xaml_controls::Image^>();
                TreeHelper::GetVisualChildrenByType<xaml_controls::Image>(mpe, images);
                std::vector<xaml_controls::Image^> cueImages;
                for (unsigned int i = 0; i < images->Size; i++)
                {
                    auto image = images->GetAt(i);
                    if (dynamic_cast<xaml_media::Imaging::SoftwareBitmapSource^>(image->Source) != nullptr)
                    {
                        cueImages.push_back(image);
                    }
                }
                return cueImages;
            }

            // An image cue at the top left of the video with a 16x16 BGRA bitmap and a pixel extent.
            wmcore::ImageCue^ CreateImageCue(INT64 startMs, INT64 durationMs, double width, double height, wgri::BitmapAlphaMode alphaMode)
            {
                auto cue = ref new wmcore::ImageCue();
                cue->StartTime = Milliseconds(startMs);
                cue->Duration = Milliseconds(durationMs);
                cue->SoftwareBitmap = ref new wgri::SoftwareBitmap(wgri::BitmapPixelFormat::Bgra8, 16, 16, alphaMode);
                wmcore::TimedTextPoint position;
                position.Unit = wmcore::TimedTextUnit::Pixels;
                position.X = 10;
                position.Y = 10;
                cue->Position = position;
                wmcore::TimedTextSize extent;
                extent.Unit = wmcore::TimedTextUnit::Pixels;
                extent.Width = width;
                extent.Height = height;
                cue->Extent = extent;
                return cue;
            }

            // The region panel (StackPanel) that hosts a rendered caption line. Must be called on the UI thread.
            xaml_controls::StackPanel^ FindRegionPanel(xaml::DependencyObject^ element)
            {
                for (auto current = xaml_media::VisualTreeHelper::GetParent(element); current != nullptr; current = xaml_media::VisualTreeHelper::GetParent(current))
                {
                    if (auto panel = dynamic_cast<xaml_controls::StackPanel^>(current))
                    {
                        return panel;
                    }
                }
                return nullptr;
            }
        }

        bool TimedTextTrackChangeTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool TimedTextTrackChangeTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool TimedTextTrackChangeTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        //------------------------------------------------------------------------
        // Test case: removing one external caption track while the item is current
        //------------------------------------------------------------------------
        void TimedTextTrackChangeTests::RemovingExternalCaptionTrackKeepsOtherTrackRendering()
        {
            TestCleanupWrapper cleanup;
            CaptionScene scene;
            CreateCaptionScene(scene);

            wmcore::TimedMetadataTrack^ alphaTrack = nullptr;
            wmcore::TimedMetadataTrack^ bravoTrack = nullptr;
            auto releaseTracks = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { alphaTrack = nullptr; bravoTrack = nullptr; });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to release the caption tracks on the UI thread");
                }
            });
            RunOnUIThread([&]()
            {
                // Alpha: 1-2.5 s. Bravo: 1-2.5 s ("Bravo early caption", active together with Alpha) and 4-5.5 s.
                alphaTrack = CreateCaptionTrack(L"AlphaTrack", 1000, 1500, L"Alpha caption");
                bravoTrack = CreateCaptionTrack(L"BravoTrack", 4000, 1500, L"Bravo caption");
                bravoTrack->AddCue(CreateTextCue(1000, 1500, L"Bravo early caption"));
            });

            auto changes = std::make_shared<TrackChanges>();
            auto tracksChanged = CreateSafeEventRegistration(wmpb::MediaPlaybackItem, TimedMetadataTracksChanged);
            AddPresentedTracks(scene, { alphaTrack, bravoTrack }, changes, tracksChanged);

            LOG_OUTPUT(L"Precondition: both tracks render their cues.");
            SeekAndWait(scene.player, 1500);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return HasCaptionLines(scene.mpe, 1, 1, 0); }, c_renderTimeout), L"Precondition: at 1.5 s both tracks render their cue (Alpha and Bravo early), once each");
            SeekAndWait(scene.player, 4500);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return HasCaptionLines(scene.mpe, 0, 0, 1); }, c_renderTimeout), L"Precondition: at 4.5 s only the second track's later cue renders");
            SeekAndWait(scene.player, 3000);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return HasCaptionLines(scene.mpe, 0, 0, 0); }, c_renderTimeout), L"Precondition: no cue is rendered between the cues");

            LOG_OUTPUT(L"Remove the first external track.");
            RunOnUIThread([&]() { scene.item->Source->ExternalTimedMetadataTracks->RemoveAt(0); });
            VERIFY_IS_TRUE(changes->anyRemoved.WaitForNoThrow(c_mediaTimeout), L"The playback item reports the removed track");
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1u, changes->removed.load(), L"One track was removed");
            VERIFY_ARE_EQUAL(0, changes->removedIndex.load(), L"The removed track was at index 0");
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1u, scene.item->TimedMetadataTracks->Size, L"One track is left");
                VERIFY_IS_TRUE(IsSameObject(bravoTrack, scene.item->TimedMetadataTracks->GetAt(0)), L"The second track is left");
                VERIFY_ARE_EQUAL(wmpb::TimedMetadataTrackPresentationMode::PlatformPresented, scene.item->TimedMetadataTracks->GetPresentationMode(0), L"The remaining track is still presented");
            });

            LOG_OUTPUT(L"The remaining track still renders its cue.");
            SeekAndWait(scene.player, 4500);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return HasCaptionLines(scene.mpe, 0, 0, 1); }, c_renderTimeout), L"The remaining track's cue renders once after the other track was removed");

            LOG_OUTPUT(L"Back in the removed track's cue window: the remaining track's cue that is active there renders, the removed track's cue does not.");
            SeekAndWait(scene.player, 1500);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return CountCaptionLines(scene.mpe, L"Bravo early caption") == 1 && CountCaptionLines(scene.mpe, L"Bravo caption") == 0; }, c_renderTimeout),
                L"The cues at 1.5 s were evaluated: the remaining track's early cue renders and its later cue exited");
            std::this_thread::sleep_for(c_settleTime);
            TestServices::WindowHelper->WaitForIdle();
            unsigned int alphaLines = 1;
            unsigned int bravoEarlyLines = 0;
            RunOnUIThread([&]()
            {
                alphaLines = CountCaptionLines(scene.mpe, L"Alpha caption");
                bravoEarlyLines = CountCaptionLines(scene.mpe, L"Bravo early caption");
            });
            VERIFY_ARE_EQUAL(0u, alphaLines, L"The removed track's cue is not rendered");
            VERIFY_ARE_EQUAL(1u, bravoEarlyLines, L"The remaining track's early cue is still rendered once");
        }

        //------------------------------------------------------------------------
        // Test case: removing the middle one of three external caption tracks
        //------------------------------------------------------------------------
        void TimedTextTrackChangeTests::RemovingMiddleCaptionTrackKeepsOuterTracksRendering()
        {
            TestCleanupWrapper cleanup;
            CaptionScene scene;
            CreateCaptionScene(scene);

            wmcore::TimedMetadataTrack^ alphaTrack = nullptr;
            wmcore::TimedMetadataTrack^ bravoTrack = nullptr;
            wmcore::TimedMetadataTrack^ charlieTrack = nullptr;
            auto releaseTracks = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { alphaTrack = nullptr; bravoTrack = nullptr; charlieTrack = nullptr; });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to release the caption tracks on the UI thread");
                }
            });
            RunOnUIThread([&]()
            {
                // One cue per track, all active at 1-2.5 s.
                alphaTrack = CreateCaptionTrack(L"AlphaTrack", 1000, 1500, L"Alpha caption");
                bravoTrack = CreateCaptionTrack(L"BravoTrack", 1000, 1500, L"Bravo caption");
                charlieTrack = CreateCaptionTrack(L"CharlieTrack", 1000, 1500, L"Charlie caption");
            });

            auto changes = std::make_shared<TrackChanges>();
            auto tracksChanged = CreateSafeEventRegistration(wmpb::MediaPlaybackItem, TimedMetadataTracksChanged);
            AddPresentedTracks(scene, { alphaTrack, bravoTrack, charlieTrack }, changes, tracksChanged);

            // Must be called on the UI thread.
            const auto hasLines = [&](unsigned int alpha, unsigned int bravo, unsigned int charlie)
            {
                return CountCaptionLines(scene.mpe, L"Alpha caption") == alpha &&
                    CountCaptionLines(scene.mpe, L"Bravo caption") == bravo &&
                    CountCaptionLines(scene.mpe, L"Charlie caption") == charlie;
            };

            LOG_OUTPUT(L"Precondition: every track renders its cue.");
            SeekAndWait(scene.player, 1500);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return hasLines(1, 1, 1); }, c_renderTimeout), L"Precondition: at 1.5 s each of the three tracks renders its cue once");
            SeekAndWait(scene.player, 3000);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return hasLines(0, 0, 0); }, c_renderTimeout), L"Precondition: no cue is rendered after the cues ended");

            LOG_OUTPUT(L"Remove the middle external track.");
            RunOnUIThread([&]() { scene.item->Source->ExternalTimedMetadataTracks->RemoveAt(1); });
            VERIFY_IS_TRUE(changes->anyRemoved.WaitForNoThrow(c_mediaTimeout), L"The playback item reports the removed track");
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1u, changes->removed.load(), L"One track was removed");
            VERIFY_ARE_EQUAL(1, changes->removedIndex.load(), L"The removed track was at index 1");
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(2u, scene.item->TimedMetadataTracks->Size, L"Two tracks are left");
                VERIFY_IS_TRUE(IsSameObject(alphaTrack, scene.item->TimedMetadataTracks->GetAt(0)), L"The first track stays at index 0");
                VERIFY_IS_TRUE(IsSameObject(charlieTrack, scene.item->TimedMetadataTracks->GetAt(1)), L"The third track moved to index 1");
                VERIFY_ARE_EQUAL(wmpb::TimedMetadataTrackPresentationMode::PlatformPresented, scene.item->TimedMetadataTracks->GetPresentationMode(0), L"The first track is still presented");
                VERIFY_ARE_EQUAL(wmpb::TimedMetadataTrackPresentationMode::PlatformPresented, scene.item->TimedMetadataTracks->GetPresentationMode(1), L"The third track is still presented");
            });

            LOG_OUTPUT(L"Back in the cue window: the outer tracks render their cues, the removed track's cue does not.");
            SeekAndWait(scene.player, 1500);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return CountCaptionLines(scene.mpe, L"Alpha caption") == 1 && CountCaptionLines(scene.mpe, L"Charlie caption") == 1; }, c_renderTimeout),
                L"The cues at 1.5 s were evaluated: the first and the third track render their cue");
            std::this_thread::sleep_for(c_settleTime);
            TestServices::WindowHelper->WaitForIdle();
            unsigned int alphaLines = 0;
            unsigned int bravoLines = 1;
            unsigned int charlieLines = 0;
            RunOnUIThread([&]()
            {
                alphaLines = CountCaptionLines(scene.mpe, L"Alpha caption");
                bravoLines = CountCaptionLines(scene.mpe, L"Bravo caption");
                charlieLines = CountCaptionLines(scene.mpe, L"Charlie caption");
            });
            VERIFY_ARE_EQUAL(1u, alphaLines, L"The first track's cue is rendered once");
            VERIFY_ARE_EQUAL(0u, bravoLines, L"The removed track's cue is not rendered");
            VERIFY_ARE_EQUAL(1u, charlieLines, L"The third track's cue is rendered once");
        }

        //------------------------------------------------------------------------
        // Test case: an image cue whose bitmap alpha is not premultiplied is not rendered when it enters
        //------------------------------------------------------------------------
        void TimedTextTrackChangeTests::IgnoredAlphaImageCueIsNotRenderedWhenItEnters()
        {
            TestCleanupWrapper cleanup;
            CaptionScene scene;
            CreateCaptionScene(scene);

            wmcore::TimedMetadataTrack^ track = nullptr;
            wmcore::ImageCue^ ignoredAlphaCue = nullptr;
            auto releaseTrack = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { ignoredAlphaCue = nullptr; track = nullptr; });
                }
                catch (...)
                {
                    WEX::Logging::Log::Warning(L"Failed to release the image subtitle track on the UI thread");
                }
            });
            RunOnUIThread([&]()
            {
                // 1-3 s: a bitmap with ignored alpha (ImageCue rejects straight alpha). 4-6 s: a premultiplied bitmap.
                track = ref new wmcore::TimedMetadataTrack(L"ImageTrack", L"", wmcore::TimedMetadataKind::ImageSubtitle);
                ignoredAlphaCue = CreateImageCue(1000, 2000, 90, 60, wgri::BitmapAlphaMode::Ignore);
                track->AddCue(ignoredAlphaCue);
                track->AddCue(CreateImageCue(4000, 2000, 40, 20, wgri::BitmapAlphaMode::Premultiplied));
            });

            auto changes = std::make_shared<TrackChanges>();
            auto tracksChanged = CreateSafeEventRegistration(wmpb::MediaPlaybackItem, TimedMetadataTracksChanged);
            AddPresentedTracks(scene, { track }, changes, tracksChanged);

            LOG_OUTPUT(L"Precondition: the premultiplied image cue renders, in a region with its extent.");
            SeekAndWait(scene.player, 5000);
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return FindCueImages(scene.mpe).size() == 1; }, c_renderTimeout), L"Precondition: the premultiplied image cue renders");
            double regionWidth = 0.0;
            double regionHeight = 0.0;
            RunOnUIThread([&]()
            {
                auto images = FindCueImages(scene.mpe);
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(images.size()), L"Precondition: one image cue is rendered");
                auto regionPanel = FindRegionPanel(images[0]);
                VERIFY_IS_NOT_NULL(regionPanel, L"Precondition: the image cue is hosted in a region panel");
                auto regionBorder = safe_cast<xaml_controls::Border^>(xaml_media::VisualTreeHelper::GetParent(regionPanel));
                regionWidth = regionBorder->Width;
                regionHeight = regionBorder->Height;
            });
            VERIFY_ARE_EQUAL(40.0, regionWidth, L"Precondition: the region has the premultiplied cue's extent width");
            VERIFY_ARE_EQUAL(20.0, regionHeight, L"Precondition: the region has the premultiplied cue's extent height");

            LOG_OUTPUT(L"Seek into the ignored-alpha cue: the premultiplied cue exits and the entering cue is not rendered.");
            // Proves that the ignored-alpha cue entered (so the renderer was offered it) before its absence is checked.
            auto ignoredCueEntered = std::make_shared<Event>();
            auto cueEntered = CreateSafeEventRegistration(wmcore::TimedMetadataTrack, CueEntered);
            const INT64 ignoredCueStart = Milliseconds(1000).Duration;
            RunOnUIThread([&]()
            {
                cueEntered.Attach(
                    track,
                    ref new wf::TypedEventHandler<wmcore::TimedMetadataTrack^, wmcore::MediaCueEventArgs^>([ignoredCueEntered, ignoredCueStart](wmcore::TimedMetadataTrack^, wmcore::MediaCueEventArgs^ args)
                {
                    if (args->Cue->StartTime.Duration == ignoredCueStart)
                    {
                        ignoredCueEntered->Set();
                    }
                }));
            });
            SeekAndWait(scene.player, 2000);
            VERIFY_IS_TRUE(ignoredCueEntered->WaitForNoThrow(c_mediaTimeout), L"The ignored-alpha cue entered");
            VERIFY_IS_TRUE(WaitForUICondition([&]()
            {
                auto activeCues = track->ActiveCues;
                return activeCues->Size == 1 && IsSameObject(activeCues->GetAt(0), ignoredAlphaCue);
            }, c_renderTimeout), L"The ignored-alpha cue is the track's only active cue");
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return FindCueImages(scene.mpe).empty(); }, c_renderTimeout), L"The premultiplied image cue is removed when it exits");
            std::this_thread::sleep_for(c_settleTime);
            TestServices::WindowHelper->WaitForIdle();
            unsigned int renderedImages = 0;
            RunOnUIThread([&]() { renderedImages = static_cast<unsigned int>(FindCueImages(scene.mpe).size()); });
            VERIFY_ARE_EQUAL(0u, renderedImages, L"The image cue whose bitmap alpha is not premultiplied is not rendered");
        }

    } } }
} } } }
