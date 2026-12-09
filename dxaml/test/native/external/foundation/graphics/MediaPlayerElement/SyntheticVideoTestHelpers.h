// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

// Shared helpers for the media presenter, timed text and thumbnail tests: an in-memory video-only MediaStreamSource
// (the test VMs have no audio endpoint, so the source must carry video to open), media open/seek waits and
// IUnknown identity comparison.
namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media { namespace SyntheticVideo {

        namespace wmcore = ::Windows::Media::Core;
        namespace wmpb = ::Windows::Media::Playback;

        const INT64 c_hnsPerMs = 10000;
        const INT64 c_hnsPerSecond = 10000000;
        const std::chrono::milliseconds c_mediaTimeout(15000);
        const std::chrono::milliseconds c_pollInterval(100);

        inline wf::TimeSpan Milliseconds(INT64 ms)
        {
            wf::TimeSpan value;
            value.Duration = ms * c_hnsPerMs;
            return value;
        }

        inline Microsoft::WRL::ComPtr<IUnknown> GetIdentity(Platform::Object^ object)
        {
            Microsoft::WRL::ComPtr<IUnknown> identity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->QueryInterface(IID_PPV_ARGS(&identity)));
            return identity;
        }

        inline bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == second;
            }
            return GetIdentity(first).Get() == GetIdentity(second).Get();
        }

        // Polls (on the calling thread) until 'condition' holds or the timeout elapses; true if it held.
        inline bool WaitForCondition(std::function<bool()> condition, std::chrono::milliseconds timeout)
        {
            const auto deadline = std::chrono::steady_clock::now() + timeout;
            for (;;)
            {
                if (condition())
                {
                    return true;
                }
                if (std::chrono::steady_clock::now() >= deadline)
                {
                    return false;
                }
                std::this_thread::sleep_for(c_pollInterval);
            }
        }

        // Polls 'condition' on the UI thread until it holds or the timeout elapses; true if it held.
        inline bool WaitForUICondition(std::function<bool()> condition, std::chrono::milliseconds timeout)
        {
            return WaitForCondition([condition]()
            {
                bool satisfied = false;
                Common::RunOnUIThread([&]() { satisfied = condition(); });
                return satisfied;
            }, timeout);
        }

        // Must be called on the UI thread.
        template <typename T>
        T^ FindPart(xaml::FrameworkElement^ root, Platform::String^ name)
        {
            auto part = dynamic_cast<T^>(TreeHelper::GetVisualChildByName(root, name));
            VERIFY_IS_NOT_NULL(part, WEX::Common::String().Format(L"Template part '%s'", name->Data()));
            return part;
        }

        struct SyntheticVideoState
        {
            std::mutex lock;
            INT64 nextTimestamp = 0;
            INT64 duration = 0;
            unsigned int sampleBytes = 0;
        };

        // Holds back one sample of a CreateNv12Source stream: the first requested sample at or after 'atHns' is kept
        // pending with a deferral and reported through MediaStreamSourceSampleRequest.ReportSampleProgress, which puts
        // the playback session into buffering until Release provides the sample. Release is idempotent; call it on
        // failure paths too, before the player is released.
        struct SampleStall
        {
            explicit SampleStall(INT64 stallAtHns) : atHns(stallAtHns) {}

            void Release()
            {
                wmcore::MediaStreamSourceSampleRequest^ request = nullptr;
                wmcore::MediaStreamSourceSampleRequestDeferral^ deferral = nullptr;
                wmcore::MediaStreamSample^ sample = nullptr;
                {
                    std::lock_guard<std::mutex> guard(lock);
                    released = true;
                    request = heldRequest;
                    deferral = heldDeferral;
                    sample = heldSample;
                    heldRequest = nullptr;
                    heldDeferral = nullptr;
                    heldSample = nullptr;
                }
                if (deferral != nullptr)
                {
                    request->Sample = sample;
                    deferral->Complete();
                }
            }

            // Called from SampleRequested; returns true if this request is held back.
            bool TryHold(wmcore::MediaStreamSourceSampleRequest^ request, wmcore::MediaStreamSample^ sample, INT64 timestampHns)
            {
                std::lock_guard<std::mutex> guard(lock);
                if (triggered || released || timestampHns < atHns)
                {
                    return false;
                }
                triggered = true;
                heldRequest = request;
                heldDeferral = request->GetDeferral();
                heldSample = sample;
                request->ReportSampleProgress(0);
                held.Set();
                return true;
            }

            const INT64 atHns;
            Microsoft::UI::Xaml::Tests::Common::Event held;

        private:
            std::mutex lock;
            bool triggered = false;
            bool released = false;
            wmcore::MediaStreamSourceSampleRequest^ heldRequest = nullptr;
            wmcore::MediaStreamSourceSampleRequestDeferral^ heldDeferral = nullptr;
            wmcore::MediaStreamSample^ heldSample = nullptr;
        };

        // In-memory, seekable, video-only MediaStreamSource: uncompressed NV12 frames of width x height at 10 frames
        // per second (all bytes zero), durationHns long. With a 'stall', one sample is held back (see SampleStall).
        inline wmcore::MediaStreamSource^ CreateNv12Source(unsigned int width, unsigned int height, INT64 durationHns, std::shared_ptr<SampleStall> stall = nullptr)
        {
            const INT64 frameDuration = c_hnsPerSecond / 10;
            auto state = std::make_shared<SyntheticVideoState>();
            state->duration = durationHns;
            state->sampleBytes = width * height * 3 / 2;

            auto properties = ::Windows::Media::MediaProperties::VideoEncodingProperties::CreateUncompressed(
                ::Windows::Media::MediaProperties::MediaEncodingSubtypes::Nv12, width, height);
            properties->FrameRate->Numerator = 10;
            properties->FrameRate->Denominator = 1;
            auto source = ref new wmcore::MediaStreamSource(ref new wmcore::VideoStreamDescriptor(properties));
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
                    state->nextTimestamp = start.Duration;
                }
                request->SetActualStartPosition(start);
            });

            source->SampleRequested += ref new wf::TypedEventHandler<wmcore::MediaStreamSource^, wmcore::MediaStreamSourceSampleRequestedEventArgs^>(
                [state, frameDuration, stall](wmcore::MediaStreamSource^, wmcore::MediaStreamSourceSampleRequestedEventArgs^ args)
            {
                wf::TimeSpan timestamp;
                {
                    std::lock_guard<std::mutex> guard(state->lock);
                    if (state->nextTimestamp >= state->duration)
                    {
                        return; // No sample: end of stream.
                    }
                    timestamp.Duration = state->nextTimestamp;
                    state->nextTimestamp += frameDuration;
                }

                auto writer = ref new ::Windows::Storage::Streams::DataWriter();
                writer->WriteBytes(ref new Platform::Array<unsigned char>(state->sampleBytes));
                auto sample = wmcore::MediaStreamSample::CreateFromBuffer(writer->DetachBuffer(), timestamp);
                wf::TimeSpan sampleDuration;
                sampleDuration.Duration = frameDuration;
                sample->Duration = sampleDuration;
                if (stall != nullptr && stall->TryHold(args->Request, sample, timestamp.Duration))
                {
                    return;
                }
                args->Request->Sample = sample;
            });

            return source;
        }

        inline wmpb::MediaPlaybackItem^ CreateNv12Item(unsigned int width, unsigned int height, INT64 durationHns, std::shared_ptr<SampleStall> stall = nullptr)
        {
            return ref new wmpb::MediaPlaybackItem(wmcore::MediaSource::CreateFromMediaStreamSource(CreateNv12Source(width, height, durationHns, stall)));
        }

        // Runs assignSource on the UI thread (it must give 'player' a source) and waits until the player opened it.
        inline void OpenAndWait(wmpb::MediaPlayer^ player, std::function<void()> assignSource)
        {
            struct OpenResult
            {
                Microsoft::UI::Xaml::Tests::Common::Event done;
                std::atomic<bool> failed{ false };
                std::atomic<int> error{ 0 };
            };
            auto result = std::make_shared<OpenResult>();
            auto openedRegistration = CreateSafeEventRegistration(wmpb::MediaPlayer, MediaOpened);
            auto failedRegistration = CreateSafeEventRegistration(wmpb::MediaPlayer, MediaFailed);
            Common::RunOnUIThread([&]()
            {
                openedRegistration.Attach(
                    player,
                    ref new wf::TypedEventHandler<wmpb::MediaPlayer^, Platform::Object^>([result](wmpb::MediaPlayer^, Platform::Object^)
                {
                    result->done.Set();
                }));
                failedRegistration.Attach(
                    player,
                    ref new wf::TypedEventHandler<wmpb::MediaPlayer^, wmpb::MediaPlayerFailedEventArgs^>([result](wmpb::MediaPlayer^, wmpb::MediaPlayerFailedEventArgs^ args)
                {
                    result->error.store(static_cast<int>(args->Error));
                    result->failed.store(true);
                    result->done.Set();
                }));
                assignSource();
            });
            VERIFY_IS_TRUE(result->done.WaitForNoThrow(c_mediaTimeout), L"Precondition: the media opens or fails within the timeout");
            VERIFY_IS_FALSE(result->failed.load(), WEX::Common::String().Format(L"Precondition: the media opens (MediaPlayerError %d)", result->error.load()));
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }

        // Runs action on the UI thread and waits until the playback session reports 'state'.
        inline void DoAndWaitForPlaybackState(wmpb::MediaPlayer^ player, wmpb::MediaPlaybackState state, std::function<void()> action)
        {
            auto reached = std::make_shared<Microsoft::UI::Xaml::Tests::Common::Event>();
            auto registration = CreateSafeEventRegistration(wmpb::MediaPlaybackSession, PlaybackStateChanged);
            Common::RunOnUIThread([&]()
            {
                registration.Attach(
                    player->PlaybackSession,
                    ref new wf::TypedEventHandler<wmpb::MediaPlaybackSession^, Platform::Object^>([reached, state](wmpb::MediaPlaybackSession^ session, Platform::Object^)
                {
                    if (session->PlaybackState == state)
                    {
                        reached->Set();
                    }
                }));
                action();
                if (player->PlaybackSession->PlaybackState == state)
                {
                    reached->Set();
                }
            });
            VERIFY_IS_TRUE(reached->WaitForNoThrow(c_mediaTimeout), WEX::Common::String().Format(L"Playback state %d reached", static_cast<int>(state)));
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }

        // Seeks the player to positionMs and waits for SeekCompleted.
        inline void SeekAndWait(wmpb::MediaPlayer^ player, INT64 positionMs)
        {
            auto completed = std::make_shared<Microsoft::UI::Xaml::Tests::Common::Event>();
            auto registration = CreateSafeEventRegistration(wmpb::MediaPlaybackSession, SeekCompleted);
            Common::RunOnUIThread([&]()
            {
                registration.Attach(
                    player->PlaybackSession,
                    ref new wf::TypedEventHandler<wmpb::MediaPlaybackSession^, Platform::Object^>([completed](wmpb::MediaPlaybackSession^, Platform::Object^)
                {
                    completed->Set();
                }));
                player->PlaybackSession->Position = Milliseconds(positionMs);
            });
            VERIFY_IS_TRUE(completed->WaitForNoThrow(c_mediaTimeout), WEX::Common::String().Format(L"Seek to %lld ms completed", positionMs));
            test_infra::TestServices::WindowHelper->WaitForIdle();
        }

    } } } }
} } } }
