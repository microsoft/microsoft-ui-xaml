// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include "TestCleanupWrapper.h"
#include "CaptionVideoAreaLayoutTests.h"
#include "MediaTransportControlsTestHelpers.h"
#include <ETWWaiterProxy.h>
#include <MUX-ETWEvents.h>
#include <Collection.h>
#include <algorithm>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace Private::Infrastructure;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        using namespace MediaTestHelpers;

        bool CaptionVideoAreaLayoutTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool CaptionVideoAreaLayoutTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool CaptionVideoAreaLayoutTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        namespace
        {
            const INT64 c_hnsPerMs = 10000;

            wf::TimeSpan Milliseconds(INT64 ms)
            {
                wf::TimeSpan value;
                value.Duration = ms * c_hnsPerMs;
                return value;
            }

            wmcore::TimedTextCue^ CreateCue(INT64 startMs, INT64 durationMs, Platform::String^ text)
            {
                auto cue = ref new wmcore::TimedTextCue();
                cue->StartTime = Milliseconds(startMs);
                cue->Duration = Milliseconds(durationMs);
                auto line = ref new wmcore::TimedTextLine();
                line->Text = text;
                cue->Lines->Append(line);
                return cue;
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

            // Edge-effect outlines are drawn as copies of the caption text shifted by a few pixels; the line itself is not shifted.
            bool IsOffsetCopy(xaml_controls::TextBlock^ textBlock)
            {
                auto offset = dynamic_cast<xaml_media::TranslateTransform^>(textBlock->RenderTransform);
                return offset != nullptr && (offset->X != 0 || offset->Y != 0);
            }

            // Must be called on the UI thread: caption TextBlocks that render 'text' (edge-effect copies are excluded).
            std::vector<xaml_controls::TextBlock^> FindCaptionLines(xaml_controls::MediaPlayerElement^ mpe, const wchar_t* text)
            {
                std::vector<xaml_controls::TextBlock^> lines;
                auto textBlocks = ref new Platform::Collections::Vector<xaml_controls::TextBlock^>();
                TreeHelper::GetVisualChildrenByType<xaml_controls::TextBlock>(mpe, textBlocks);
                for (unsigned int i = 0; i < textBlocks->Size; i++)
                {
                    auto textBlock = textBlocks->GetAt(i);
                    if (!IsOffsetCopy(textBlock) && wcscmp(GetInlineText(textBlock)->Data(), text) == 0)
                    {
                        lines.push_back(textBlock);
                    }
                }
                return lines;
            }

            // Must be called off the UI thread. Waits until the cue 'text' is rendered exactly once and runs 'verify' on its
            // line in that same UI-thread turn: the renderer rebuilds its caption elements when the layout or the device
            // changes, so a line found in one turn can be momentarily gone in the next.
            void VerifyRenderedCaption(xaml_controls::MediaPlayerElement^ mpe, const wchar_t* text, const wchar_t* when, std::function<void(xaml_controls::TextBlock^)> verify)
            {
                bool verified = false;
                const auto deadline = std::chrono::steady_clock::now() + c_eventTimeout;
                while (true)
                {
                    RunOnUIThread([&]()
                    {
                        auto lines = FindCaptionLines(mpe, text);
                        if (lines.size() == 1)
                        {
                            // A failing check inside 'verify' already fails the test; stop polling either way.
                            verified = true;
                            verify(lines[0]);
                        }
                    });
                    if (verified || std::chrono::steady_clock::now() >= deadline)
                    {
                        break;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
                VERIFY_IS_TRUE(verified, WEX::Common::String().Format(L"The cue '%s' is rendered exactly once %s", text, when));
            }

            // Must be called on the UI thread: the caption layer, i.e. the element's TimedTextSourcePresenter template part
            // that hosts the rendered captions.
            xaml::FrameworkElement^ GetCaptionLayer(xaml_controls::MediaPlayerElement^ mpe)
            {
                return FindPart<xaml::FrameworkElement>(mpe, L"TimedTextSourcePresenter");
            }

            // Must be called on the UI thread: the caption area that contains a caption line, i.e. the child of the caption
            // layer that the line is rendered in (the renderer sizes, offsets and clips it to the displayed video).
            xaml::FrameworkElement^ GetCaptionArea(xaml_controls::MediaPlayerElement^ mpe, xaml_controls::TextBlock^ captionText)
            {
                auto layer = GetCaptionLayer(mpe);
                xaml::DependencyObject^ element = captionText;
                while (element != nullptr)
                {
                    auto parent = xaml_media::VisualTreeHelper::GetParent(element);
                    if (parent != nullptr && IsSameObject(parent, layer))
                    {
                        auto area = dynamic_cast<xaml::FrameworkElement^>(element);
                        VERIFY_IS_NOT_NULL(area, L"The caption area is a FrameworkElement");
                        return area;
                    }
                    element = parent;
                }
                VERIFY_FAIL(L"The caption line is rendered inside the caption layer");
                return nullptr;
            }

            void AddCaptionTrack(MediaScene& scene, wmpb::MediaPlaybackItem^ item, wmcore::TimedMetadataTrack^ track)
            {
                auto presented = std::make_shared<Event>();
                auto tracksChangedRegistration = CreateSafeEventRegistration(wmpb::MediaPlaybackItem, TimedMetadataTracksChanged);
                RunOnUIThread([&]()
                {
                    tracksChangedRegistration.Attach(
                        item,
                        ref new wf::TypedEventHandler<wmpb::MediaPlaybackItem^, wfc::IVectorChangedEventArgs^>([presented](wmpb::MediaPlaybackItem^ sender, wfc::IVectorChangedEventArgs^ args)
                    {
                        if (args->CollectionChange == wfc::CollectionChange::ItemInserted)
                        {
                            sender->TimedMetadataTracks->SetPresentationMode(args->Index, wmpb::TimedMetadataTrackPresentationMode::PlatformPresented);
                            presented->Set();
                        }
                    }));
                    item->Source->ExternalTimedMetadataTracks->Append(track);
                });
                presented->WaitFor(c_eventTimeout);
                TestServices::WindowHelper->WaitForIdle();
            }

            // Seeks into a cue and waits until the caption renderer finished building it.
            void SeekAndWaitForCueAdded(MediaScene& scene, INT64 positionMs)
            {
                ETWWaiterProxy cueAddedWaiter;
                cueAddedWaiter.Start(WINDOWS_UI_XAML_DIAG_ETW_PROVIDER, TimedTextCueEnd_value);
                SeekTo(scene.player, positionMs * c_hnsPerMs);
                cueAddedWaiter.WaitFor(10000);
                TestServices::WindowHelper->WaitForIdle();
            }

            struct VideoArea
            {
                double left = 0;
                double top = 0;
                double width = 0;
                double height = 0;
            };

            // Displayed video rectangle inside the element for a Stretch mode (the caption area without transport controls).
            VideoArea ExpectedVideoArea(xaml_media::Stretch stretch, double parentWidth, double parentHeight, double naturalWidth, double naturalHeight)
            {
                VideoArea area;
                switch (stretch)
                {
                case xaml_media::Stretch::None:
                    area.width = (std::min)(parentWidth, naturalWidth);
                    area.height = (std::min)(parentHeight, naturalHeight);
                    area.left = parentWidth > naturalWidth ? (parentWidth - naturalWidth) / 2 : 0;
                    area.top = parentHeight > naturalHeight ? (parentHeight - naturalHeight) / 2 : 0;
                    break;
                case xaml_media::Stretch::Uniform:
                    if (parentWidth / parentHeight < naturalWidth / naturalHeight)
                    {
                        area.width = parentWidth;
                        area.height = parentWidth * naturalHeight / naturalWidth;
                        area.top = (parentHeight - area.height) / 2;
                    }
                    else
                    {
                        area.height = parentHeight;
                        area.width = parentHeight * naturalWidth / naturalHeight;
                        area.left = (parentWidth - area.width) / 2;
                    }
                    break;
                default: // Fill and UniformToFill: the captions use the whole element.
                    area.width = parentWidth;
                    area.height = parentHeight;
                    break;
                }
                return area;
            }

            bool IsClose(double expected, double actual)
            {
                return std::abs(expected - actual) <= 0.5;
            }

            // Resizes the element with a new Stretch while the cue is shown and checks the caption area.
            void ResizeAndVerifyCaptionArea(MediaScene& scene, const wchar_t* text, xaml_media::Stretch stretch, double width, double height)
            {
                LOG_OUTPUT(L"Stretch %d, element %.0fx%.0f", static_cast<int>(stretch), width, height);
                RunOnUIThread([&]()
                {
                    scene.mpe->Stretch = stretch;
                    scene.mpe->Width = width;
                    scene.mpe->Height = height;
                });
                TestServices::WindowHelper->WaitForIdle();

                auto mpe = scene.mpe;
                auto player = scene.player;
                std::wstring line(text);
                auto computeExpected = [mpe, player, stretch]()
                {
                    auto layer = GetCaptionLayer(mpe);
                    return ExpectedVideoArea(stretch, layer->ActualWidth, layer->ActualHeight,
                        player->PlaybackSession->NaturalVideoWidth, player->PlaybackSession->NaturalVideoHeight);
                };
                WaitUntil([mpe, line, computeExpected]()
                {
                    auto lines = FindCaptionLines(mpe, line.c_str());
                    if (lines.size() != 1)
                    {
                        return false;
                    }
                    auto area = GetCaptionArea(mpe, lines[0]);
                    auto expected = computeExpected();
                    return IsClose(expected.width, area->Width) && IsClose(expected.height, area->Height);
                }, L"the caption area for the new size");

                VerifyRenderedCaption(mpe, text, L"after the resize", [&](xaml_controls::TextBlock^ captionLine)
                {
                    const std::vector<xaml_controls::TextBlock^> lines{ captionLine };
                    auto layer = GetCaptionLayer(mpe);
                    auto area = GetCaptionArea(mpe, lines[0]);
                    VERIFY_IS_TRUE(IsClose(width, layer->ActualWidth) && IsClose(height, layer->ActualHeight), L"Precondition: the caption layer has the element size");
                    auto expected = computeExpected();
                    LOG_OUTPUT(L"Natural %ux%u, expected area %.1f,%.1f %.1fx%.1f, caption area margin %.1f,%.1f size %.1fx%.1f",
                        player->PlaybackSession->NaturalVideoWidth, player->PlaybackSession->NaturalVideoHeight,
                        expected.left, expected.top, expected.width, expected.height,
                        area->Margin.Left, area->Margin.Top, area->Width, area->Height);
                    VERIFY_IS_TRUE(IsClose(expected.width, area->Width), L"Caption area width");
                    VERIFY_IS_TRUE(IsClose(expected.height, area->Height), L"Caption area height");
                    VERIFY_IS_TRUE(IsClose(expected.left, area->Margin.Left), L"Caption area left offset");
                    VERIFY_IS_TRUE(IsClose(expected.top, area->Margin.Top), L"Caption area top offset");
                    auto clip = dynamic_cast<xaml_media::RectangleGeometry^>(area->Clip);
                    VERIFY_IS_NOT_NULL(clip, L"The caption area is clipped to the video");
                    if (clip != nullptr)
                    {
                        VERIFY_IS_TRUE(IsClose(0, clip->Rect.X) && IsClose(0, clip->Rect.Y), L"Caption clip origin");
                        VERIFY_IS_TRUE(IsClose(expected.width, clip->Rect.Width) && IsClose(expected.height, clip->Rect.Height), L"Caption clip covers the video area");
                    }

                    // The rendered line itself lies inside the displayed video rectangle of the caption layer.
                    auto lineBounds = lines[0]->TransformToVisual(layer)->TransformBounds(
                        wf::Rect(0, 0, static_cast<float>(lines[0]->ActualWidth), static_cast<float>(lines[0]->ActualHeight)));
                    LOG_OUTPUT(L"Caption line bounds %.1f,%.1f %.1fx%.1f", lineBounds.X, lineBounds.Y, lineBounds.Width, lineBounds.Height);
                    VERIFY_IS_GREATER_THAN(lineBounds.Width, 0.0f, L"The caption line is laid out");
                    VERIFY_IS_TRUE(lineBounds.X >= expected.left - 0.5 && lineBounds.X + lineBounds.Width <= expected.left + expected.width + 0.5,
                        L"The caption line lies horizontally inside the video rectangle");
                    VERIFY_IS_TRUE(lineBounds.Y >= expected.top - 0.5 && lineBounds.Y + lineBounds.Height <= expected.top + expected.height + 0.5,
                        L"The caption line lies vertically inside the video rectangle");
                });
            }
        }

        //------------------------------------------------------------------------
        // Test case: the caption area follows the displayed video rectangle for each Stretch mode
        //------------------------------------------------------------------------
        void CaptionVideoAreaLayoutTests::CaptionAreaFollowsVideoRectangleForEachStretch()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 600, 300, false /*transportControls*/);
            wmpb::MediaPlaybackItem^ item = nullptr;
            OpenSource(scene, [&item]() { item = CreateMediaItem(L"blueframe_video.mp4"); return item; });

            auto track = ref new wmcore::TimedMetadataTrack(L"AreaCaptions", L"en", wmcore::TimedMetadataKind::Caption);
            track->AddCue(CreateCue(1000, 60000, L"Caption area"));
            AddCaptionTrack(scene, item, track);
            SeekAndWaitForCueAdded(scene, 2000);

            double naturalWidth = 0;
            double naturalHeight = 0;
            RunOnUIThread([&]()
            {
                naturalWidth = scene.player->PlaybackSession->NaturalVideoWidth;
                naturalHeight = scene.player->PlaybackSession->NaturalVideoHeight;
            });
            VerifyRenderedCaption(scene.mpe, L"Caption area", L"before the layout changes", [](xaml_controls::TextBlock^) {});
            VERIFY_IS_GREATER_THAN(naturalWidth, 0.0, L"Precondition: natural video size");
            VERIFY_IS_GREATER_THAN(naturalHeight, 0.0, L"Precondition: natural video size");

            LOG_OUTPUT(L"None: the natural size, centered where the element is larger.");
            ResizeAndVerifyCaptionArea(scene, L"Caption area", xaml_media::Stretch::None,
                (std::min)(naturalWidth + 120, 860.0), (std::min)(naturalHeight + 80, 560.0));

            LOG_OUTPUT(L"Fill: the whole element.");
            ResizeAndVerifyCaptionArea(scene, L"Caption area", xaml_media::Stretch::Fill, 500, 280);

            LOG_OUTPUT(L"Uniform in a tall element: full width, letterboxed vertically.");
            VERIFY_IS_LESS_THAN(300.0 / 520.0, naturalWidth / naturalHeight, L"Precondition: the element is narrower than the video aspect ratio");
            ResizeAndVerifyCaptionArea(scene, L"Caption area", xaml_media::Stretch::Uniform, 300, 520);

            LOG_OUTPUT(L"UniformToFill: the whole element.");
            ResizeAndVerifyCaptionArea(scene, L"Caption area", xaml_media::Stretch::UniformToFill, 640, 300);

            LOG_OUTPUT(L"None in an element smaller than the video: the video is cropped to the element, which the captions use whole.");
            VERIFY_IS_TRUE(naturalWidth > 400 && naturalHeight > 300, L"Precondition: the video is larger than 400x300");
            ResizeAndVerifyCaptionArea(scene, L"Caption area", xaml_media::Stretch::None, 400, 300);

            LOG_OUTPUT(L"UniformToFill in an element narrower than the video: the shown source columns are widened to even pixel edges.");
            {
                const double width = 200;
                const double height = 300;
                const double scale = (std::max)(width / naturalWidth, height / naturalHeight);
                const double shownWidth = width / scale;
                const double sourceLeft = (naturalWidth - shownWidth) / 2;
                const int left = static_cast<int>(std::floor(sourceLeft));
                const int right = static_cast<int>(std::ceil(sourceLeft + shownWidth));
                LOG_OUTPUT(L"Shown source columns %.2f..%.2f", sourceLeft, sourceLeft + shownWidth);
                VERIFY_IS_TRUE(left % 2 != 0 && right % 2 != 0, L"Precondition: both shown source edges fall on odd pixel columns");
                VERIFY_ARE_EQUAL(naturalHeight, height / scale, L"Precondition: the whole source height is shown");
                const double expectedX = (left - 1) / naturalWidth;
                const double expectedWidth = ((right + 1) - (left - 1)) / naturalWidth;
                ResizeAndVerifyCaptionArea(scene, L"Caption area", xaml_media::Stretch::UniformToFill, width, height);
                auto player = scene.player;
                wf::Rect sourceRect{};
                WaitUntil([player, &sourceRect, expectedX, expectedWidth]()
                {
                    sourceRect = player->PlaybackSession->NormalizedSourceRect;
                    return std::abs(sourceRect.X - expectedX) < 1e-4 && std::abs(sourceRect.Width - expectedWidth) < 1e-4;
                }, L"the normalized source rect of the cropped video");
                LOG_OUTPUT(L"NormalizedSourceRect %f,%f %fx%f, expected x %f width %f", sourceRect.X, sourceRect.Y, sourceRect.Width, sourceRect.Height, expectedX, expectedWidth);
                VERIFY_IS_TRUE(std::abs(sourceRect.X - expectedX) < 1e-4, L"The source rect starts at the even column left of the shown area");
                VERIFY_IS_TRUE(std::abs(sourceRect.Width - expectedWidth) < 1e-4, L"The source rect ends at the even column right of the shown area");
                VERIFY_IS_TRUE(std::abs(sourceRect.Y) < 1e-4 && std::abs(sourceRect.Height - 1) < 1e-4, L"The whole source height is shown");
            }

            LOG_OUTPUT(L"Two Stretch changes in one UI-thread turn: the shown cue is still drawn exactly once.");
            RunOnUIThread([&]()
            {
                scene.mpe->Stretch = xaml_media::Stretch::Fill;
                scene.mpe->Stretch = xaml_media::Stretch::UniformToFill;
            });
            TestServices::WindowHelper->WaitForIdle();
            VerifyRenderedCaption(scene.mpe, L"Caption area", L"after two Stretch changes in one turn", [](xaml_controls::TextBlock^ captionLine)
            {
                VERIFY_IS_GREATER_THAN(captionLine->ActualWidth, 0.0, L"The caption line is laid out");
            });
            RunOnUIThread([&]() { item = nullptr; });
        }

        //------------------------------------------------------------------------
        // Test case: captions stay above shown transport controls
        //------------------------------------------------------------------------
        void CaptionVideoAreaLayoutTests::CaptionAreaStaysAboveShownTransportControls()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 600, 300, true /*transportControls*/, [](MediaScene& s) { s.mtc->ShowAndHideAutomatically = false; });
            wmpb::MediaPlaybackItem^ item = nullptr;
            OpenSource(scene, [&item]() { item = CreateMediaItem(L"blueframe_video.mp4"); return item; });

            auto track = ref new wmcore::TimedMetadataTrack(L"OverlapCaptions", L"en", wmcore::TimedMetadataKind::Caption);
            track->AddCue(CreateCue(1000, 60000, L"Above the controls"));
            AddCaptionTrack(scene, item, track);
            SeekAndWaitForCueAdded(scene, 2000);

            double naturalWidth = 0;
            double naturalHeight = 0;
            double panelHeight = 0;
            RunOnUIThread([&]()
            {
                naturalWidth = scene.player->PlaybackSession->NaturalVideoWidth;
                naturalHeight = scene.player->PlaybackSession->NaturalVideoHeight;
                panelHeight = FindPart<xaml::FrameworkElement>(scene.mpe, L"ControlPanelGrid")->ActualHeight;
            });
            VERIFY_IS_GREATER_THAN(naturalWidth, 0.0, L"Precondition: natural video size");
            VERIFY_IS_GREATER_THAN(naturalHeight, 0.0, L"Precondition: natural video size");
            VERIFY_IS_GREATER_THAN(panelHeight, 2.0, L"Precondition: the control panel has a height");
            LOG_OUTPUT(L"Natural video %.0fx%.0f, control panel height %.1f", naturalWidth, naturalHeight, panelHeight);

            // Lays the element out with a Stretch and size, shows the controls and checks that the caption area is the
            // displayed video rectangle minus the part of it the control panel covers at the bottom.
            auto verifyArea = [&](xaml_media::Stretch stretch, double width, double height, const wchar_t* expectedOverlap)
            {
                LOG_OUTPUT(L"Stretch %d, element %.0fx%.0f (%s)", static_cast<int>(stretch), width, height, expectedOverlap);
                RunOnUIThread([&]()
                {
                    scene.mpe->Stretch = stretch;
                    scene.mpe->Width = width;
                    scene.mpe->Height = height;
                });
                TestServices::WindowHelper->WaitForIdle();
                // Showing the controls reports the control panel to the caption renderer for the current layout.
                RunOnUIThread([&]() { scene.mtc->Show(); });
                TestServices::WindowHelper->WaitForIdle();

                auto mpe = scene.mpe;
                auto player = scene.player;
                auto expectedFor = [mpe, player, stretch]()
                {
                    auto layer = GetCaptionLayer(mpe);
                    return ExpectedVideoArea(stretch, layer->ActualWidth, layer->ActualHeight,
                        player->PlaybackSession->NaturalVideoWidth, player->PlaybackSession->NaturalVideoHeight);
                };
                auto bottomBar = [](const VideoArea& area, double layerHeight) { return layerHeight - (area.top + area.height); };
                WaitUntil([mpe, expectedFor, bottomBar, panelHeight]()
                {
                    auto lines = FindCaptionLines(mpe, L"Above the controls");
                    if (lines.size() != 1)
                    {
                        return false;
                    }
                    auto expected = expectedFor();
                    const double overlap = (std::max)(0.0, panelHeight - bottomBar(expected, GetCaptionLayer(mpe)->ActualHeight));
                    auto area = GetCaptionArea(mpe, lines[0]);
                    return IsClose(expected.width, area->Width) && IsClose((std::max)(0.0, expected.height - overlap), area->Height);
                }, L"the caption area for the layout with the controls shown");

                VerifyRenderedCaption(scene.mpe, L"Above the controls", expectedOverlap, [&](xaml_controls::TextBlock^ captionLine)
                {
                    const std::vector<xaml_controls::TextBlock^> lines{ captionLine };
                    auto layer = GetCaptionLayer(scene.mpe);
                    auto expected = expectedFor();
                    const double bar = bottomBar(expected, layer->ActualHeight);
                    const double overlap = (std::max)(0.0, panelHeight - bar);
                    LOG_OUTPUT(L"Video %.1f,%.1f %.1fx%.1f, bottom bar %.1f, overlap %.1f", expected.left, expected.top, expected.width, expected.height, bar, overlap);
                    if (wcscmp(expectedOverlap, L"covered") == 0)
                    {
                        VERIFY_IS_TRUE(overlap >= panelHeight - 0.5, L"Precondition: the control panel lies entirely over the video");
                    }
                    else if (wcscmp(expectedOverlap, L"partly") == 0)
                    {
                        VERIFY_IS_TRUE(overlap > 0.5 && overlap < panelHeight - 0.5, L"Precondition: the control panel lies partly over the video");
                    }
                    else
                    {
                        VERIFY_IS_TRUE(overlap == 0, L"Precondition: the control panel lies entirely in the bar below the video");
                    }
                    auto area = GetCaptionArea(scene.mpe, lines[0]);
                    VERIFY_IS_TRUE(IsClose(expected.width, area->Width), L"Caption area width");
                    VERIFY_IS_TRUE(IsClose(expected.height - overlap, area->Height), L"Caption area height: the video above the control panel");
                    VERIFY_IS_TRUE(IsClose(expected.left, area->Margin.Left) && IsClose(expected.top, area->Margin.Top), L"Caption area offset");
                    auto clip = dynamic_cast<xaml_media::RectangleGeometry^>(area->Clip);
                    VERIFY_IS_NOT_NULL(clip, L"The caption area is clipped");
                    if (clip != nullptr)
                    {
                        VERIFY_IS_TRUE(IsClose(expected.width, clip->Rect.Width) && IsClose(expected.height - overlap, clip->Rect.Height), L"The clip ends at the control panel");
                    }
                    auto lineBounds = lines[0]->TransformToVisual(layer)->TransformBounds(
                        wf::Rect(0, 0, static_cast<float>(lines[0]->ActualWidth), static_cast<float>(lines[0]->ActualHeight)));
                    VERIFY_IS_TRUE(lineBounds.Y + lineBounds.Height <= expected.top + expected.height - overlap + 0.5, L"The caption line ends above the control panel");
                });
            };

            LOG_OUTPUT(L"Fill: the control panel covers the bottom of the video.");
            verifyArea(xaml_media::Stretch::Fill, 600, 300, L"covered");

            LOG_OUTPUT(L"Uniform with a bottom bar narrower than the control panel: only the rest of the panel covers the video.");
            const double videoHeight = std::floor(400 * naturalHeight / naturalWidth);
            const double halfPanel = std::floor(panelHeight / 2);
            verifyArea(xaml_media::Stretch::Uniform, 400, videoHeight + 2 * halfPanel, L"partly");

            LOG_OUTPUT(L"Uniform letterboxed with bars taller than the control panel: the captions use the whole video.");
            verifyArea(xaml_media::Stretch::Uniform, 400, videoHeight + 2 * std::ceil(panelHeight) + 40, L"none");
            RunOnUIThread([&]() { item = nullptr; });
        }

        //------------------------------------------------------------------------
        // Test case: captions after a device loss
        //------------------------------------------------------------------------
        void CaptionVideoAreaLayoutTests::CaptionsKeepRenderingAfterDeviceLost()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 600, 340, false /*transportControls*/);
            wmpb::MediaPlaybackItem^ item = nullptr;
            OpenSource(scene, [&item]() { item = CreateMediaItem(L"blueframe_video.mp4"); return item; });

            auto track = ref new wmcore::TimedMetadataTrack(L"DeviceLostCaptions", L"en", wmcore::TimedMetadataKind::Caption);
            track->AddCue(CreateCue(1000, 3000, L"Before device loss"));
            track->AddCue(CreateCue(6000, 3000, L"After device loss"));
            AddCaptionTrack(scene, item, track);
            SeekAndWaitForCueAdded(scene, 2000);
            VerifyRenderedCaption(scene.mpe, L"Before device loss", L"before the device loss", [](xaml_controls::TextBlock^) {});

            LOG_OUTPUT(L"Simulating device lost");
            TestServices::WindowHelper->SimulateDeviceLost();
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->WaitForIdle();

            auto mpe = scene.mpe;
            VerifyRenderedCaption(mpe, L"Before device loss", L"after the device loss", [](xaml_controls::TextBlock^ line)
            {
                VERIFY_IS_GREATER_THAN(line->ActualWidth, 0.0, L"The shown caption line is still laid out");
            });

            SeekAndWaitForCueAdded(scene, 7000);
            WaitUntil([mpe]() { return FindCaptionLines(mpe, L"Before device loss").empty(); }, L"the first cue to be removed");
            VerifyRenderedCaption(mpe, L"After device loss", L"after seeking to the next cue", [mpe](xaml_controls::TextBlock^ line)
            {
                VERIFY_IS_GREATER_THAN(line->ActualWidth, 0.0, L"The new caption line is laid out");
                VERIFY_IS_TRUE(FindCaptionLines(mpe, L"Before device loss").empty(), L"The first cue is no longer rendered");
            });
            RunOnUIThread([&]() { item = nullptr; });
        }

    } } }
} } } }
