// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ThumbnailRequestedArgsIdentityTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include "TestCleanupWrapper.h"
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <MediaHelperMPE.h>
#include <Microsoft.UI.Xaml.h>
#include "SyntheticVideoTestHelpers.h"
#include "..\PublicApiCallTraceWaiter.h"
#include <algorithm>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        namespace
        {
            namespace wmpb = ::Windows::Media::Playback;
            namespace wmcore = ::Windows::Media::Core;
            using namespace SyntheticVideo;

            // Written and released on the UI thread. The args are kept together with their deferral: an app that answers
            // the request later keeps both alive until it completes the deferral.
            struct ThumbnailRequestState
            {
                int requests = 0;
                xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^ args = nullptr;
                wf::Deferral^ deferral = nullptr;
            };

            struct TransportControlsScene
            {
                xaml_controls::Grid^ root = nullptr;
                xaml_controls::MediaPlayerElement^ mpe = nullptr;
                wmpb::MediaPlayer^ player = nullptr;
                xaml_controls::MediaTransportControls^ mtc = nullptr;

                ~TransportControlsScene()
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
                            mtc = nullptr;
                            mpe = nullptr;
                            root = nullptr;
                            player = nullptr;
                        });
                    }
                    catch (...)
                    {
                        WEX::Logging::Log::Warning(L"Failed to release the transport controls scene on the UI thread");
                    }
                }
            };

            std::wstring ToString(const GUID& guid)
            {
                wchar_t buffer[64] = {};
                ::StringFromGUID2(guid, buffer, ARRAYSIZE(buffer));
                return buffer;
            }

            // Opens blueframe_video.mp4 in a MediaPlayerElement with transport controls, shows them and moves the seek
            // bar once, which raises ThumbnailRequested synchronously; 'state' keeps the first args with their deferral.
            // Returns the number of requests the move raised.
            int RequestThumbnail(
                TransportControlsScene& scene,
                const std::shared_ptr<ThumbnailRequestState>& state,
                SafeEventRegistrationType(xaml_controls::MediaTransportControls, ThumbnailRequested)& registration)
            {
                TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(1000, 500));
                RunOnUIThread([&]()
                {
                    scene.root = ref new xaml_controls::Grid();
                    scene.player = ref new wmpb::MediaPlayer();
                    scene.player->AutoPlay = false;
                    scene.mpe = ref new xaml_controls::MediaPlayerElement();
                    scene.mpe->SetMediaPlayer(scene.player);
                    scene.mpe->AreTransportControlsEnabled = true;
                    scene.mtc = scene.mpe->TransportControls;
                    scene.root->Children->Append(scene.mpe);
                    TestServices::WindowHelper->WindowContent = scene.root;
                });
                TestServices::WindowHelper->WaitForIdle();
                OpenAndWait(scene.player, [&]()
                {
                    auto uri = ref new wf::Uri(MediaHelperMPE::GetDefaultResourcePath() + L"blueframe_video.mp4");
                    scene.mpe->Source = ref new wmpb::MediaPlaybackItem(wmcore::MediaSource::CreateFromUri(uri));
                });

                RunOnUIThread([&]()
                {
                    registration.Attach(
                        scene.mtc,
                        ref new wf::TypedEventHandler<xaml_controls::MediaTransportControls^, xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^>(
                            [state](xaml_controls::MediaTransportControls^, xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^ args)
                    {
                        ++state->requests;
                        if (state->args == nullptr)
                        {
                            state->args = args;
                            state->deferral = args->GetDeferral();
                        }
                    }));
                    scene.mtc->Show();
                });
                TestServices::WindowHelper->WaitForIdle();
                // The seek bar gets the media duration from a playback notification that reaches the UI thread asynchronously.
                VERIFY_IS_TRUE(WaitForUICondition([&]()
                {
                    auto slider = FindPart<xaml_controls::Slider>(scene.mpe, L"ProgressSlider");
                    return slider->Maximum > slider->Minimum;
                }, c_mediaTimeout), L"Precondition: the seek bar has a non-empty range");

                int requests = 0;
                bool hasArgs = false;
                bool hasDeferral = false;
                RunOnUIThread([&]()
                {
                    auto slider = FindPart<xaml_controls::Slider>(scene.mpe, L"ProgressSlider");
                    LOG_OUTPUT(L"Move the seek bar: the transport controls raise ThumbnailRequested synchronously.");
                    slider->Value = slider->Minimum + (slider->Maximum - slider->Minimum) / 2;
                    requests = state->requests;
                    hasArgs = (state->args != nullptr);
                    hasDeferral = (state->deferral != nullptr);
                });
                VERIFY_IS_TRUE(hasArgs, L"The handler received the event args");
                VERIFY_IS_TRUE(hasDeferral, L"GetDeferral returns a deferral");
                return requests;
            }

            // Completes the request's deferral and releases the args on the UI thread (also on failure paths).
            auto CompleteRequestOnExit(const std::shared_ptr<ThumbnailRequestState>& state)
            {
                return wil::scope_exit([state]()
                {
                    try
                    {
                        RunOnUIThread([state]()
                        {
                            if (state->deferral != nullptr)
                            {
                                state->deferral->Complete();
                            }
                            state->deferral = nullptr;
                            state->args = nullptr;
                        });
                    }
                    catch (...)
                    {
                        WEX::Logging::Log::Warning(L"Failed to complete the thumbnail request");
                    }
                });
            }

            using PublicApiTracing::CallAndGetHResult;
        }

        bool ThumbnailRequestedArgsIdentityTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool ThumbnailRequestedArgsIdentityTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool ThumbnailRequestedArgsIdentityTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        //------------------------------------------------------------------------
        // Test case: the ThumbnailRequested args report their runtime class and interfaces
        //------------------------------------------------------------------------
        void ThumbnailRequestedArgsIdentityTests::ThumbnailRequestedArgsReportTheirRuntimeClassAndInterfaces()
        {
            TestCleanupWrapper cleanup;
            TransportControlsScene scene;
            auto state = std::make_shared<ThumbnailRequestState>();
            auto thumbnailRegistration = CreateSafeEventRegistration(xaml_controls::MediaTransportControls, ThumbnailRequested);
            auto completeRequest = CompleteRequestOnExit(state);
            const int requests = RequestThumbnail(scene, state, thumbnailRegistration);

            const GUID publicIid = __uuidof(ABI::Microsoft::UI::Xaml::Media::IMediaTransportControlsThumbnailRequestedEventArgs);
            std::wstring runtimeClassName;
            std::vector<GUID> iids;
            std::vector<HRESULT> iidQueryResults;
            std::vector<bool> iidSameIdentity;
            HRESULT publicQueryResult = E_FAIL;
            bool publicSameIdentity = false;
            HRESULT closableQueryResult = S_OK;

            RunOnUIThread([&]()
            {
                IInspectable* inspectable = reinterpret_cast<IInspectable*>(state->args);
                Microsoft::WRL::Wrappers::HString className;
                VERIFY_SUCCEEDED(inspectable->GetRuntimeClassName(className.GetAddressOf()));
                runtimeClassName = std::wstring(className.GetRawBuffer(nullptr));

                ULONG count = 0;
                IID* rawIids = nullptr;
                VERIFY_SUCCEEDED(inspectable->GetIids(&count, &rawIids));
                auto freeIids = wil::scope_exit([&]() { ::CoTaskMemFree(rawIids); });
                const auto identity = GetIdentity(state->args);
                for (ULONG i = 0; i < count; i++)
                {
                    iids.push_back(rawIids[i]);
                    Microsoft::WRL::ComPtr<IUnknown> queried;
                    const HRESULT hr = inspectable->QueryInterface(rawIids[i], reinterpret_cast<void**>(queried.GetAddressOf()));
                    iidQueryResults.push_back(hr);
                    Microsoft::WRL::ComPtr<IUnknown> queriedIdentity;
                    iidSameIdentity.push_back(SUCCEEDED(hr) && SUCCEEDED(queried.As(&queriedIdentity)) && queriedIdentity.Get() == identity.Get());
                }

                Microsoft::WRL::ComPtr<IUnknown> publicInterface;
                publicQueryResult = inspectable->QueryInterface(publicIid, reinterpret_cast<void**>(publicInterface.GetAddressOf()));
                Microsoft::WRL::ComPtr<IUnknown> publicIdentity;
                publicSameIdentity = SUCCEEDED(publicQueryResult) && SUCCEEDED(publicInterface.As(&publicIdentity)) && publicIdentity.Get() == identity.Get();

                Microsoft::WRL::ComPtr<IUnknown> closable;
                closableQueryResult = inspectable->QueryInterface(__uuidof(ABI::Windows::Foundation::IClosable), reinterpret_cast<void**>(closable.GetAddressOf()));
            });

            VERIFY_ARE_EQUAL(1, requests, L"One seek bar move raises one ThumbnailRequested");
            VERIFY_IS_TRUE(runtimeClassName == L"Microsoft.UI.Xaml.Media.MediaTransportControlsThumbnailRequestedEventArgs",
                WEX::Common::String().Format(L"Runtime class name: '%s'", runtimeClassName.c_str()));

            VERIFY_IS_TRUE(std::find(iids.begin(), iids.end(), publicIid) != iids.end(), L"GetIids lists IMediaTransportControlsThumbnailRequestedEventArgs");
            for (size_t i = 0; i < iids.size(); i++)
            {
                VERIFY_SUCCEEDED(iidQueryResults[i], WEX::Common::String().Format(L"QueryInterface for listed interface %s", ToString(iids[i]).c_str()));
                VERIFY_IS_TRUE(iidSameIdentity[i], WEX::Common::String().Format(L"Listed interface %s has the args' IUnknown identity", ToString(iids[i]).c_str()));
            }

            VERIFY_SUCCEEDED(publicQueryResult, L"QueryInterface for IMediaTransportControlsThumbnailRequestedEventArgs");
            VERIFY_IS_TRUE(publicSameIdentity, L"The public interface has the args' IUnknown identity");
            VERIFY_ARE_EQUAL(E_NOINTERFACE, closableQueryResult, L"The args do not implement IClosable");
        }

        //------------------------------------------------------------------------
        // Test case: the ThumbnailRequested args reject calls from another thread and trace them
        //------------------------------------------------------------------------
        void ThumbnailRequestedArgsIdentityTests::ThumbnailRequestedArgsRejectOtherThreadsAndTraceTheCalls()
        {
            TestCleanupWrapper cleanup;
            using PublicApiTracing::CallAndWaitForPublicApiCallStop;
            TransportControlsScene scene;
            auto state = std::make_shared<ThumbnailRequestState>();
            auto thumbnailRegistration = CreateSafeEventRegistration(xaml_controls::MediaTransportControls, ThumbnailRequested);
            auto completeRequest = CompleteRequestOnExit(state);
            VERIFY_ARE_EQUAL(1, RequestThumbnail(scene, state, thumbnailRegistration), L"Precondition: one seek bar move raises one ThumbnailRequested");

            // The args stay alive (deferral pending) until completeRequest releases them on the UI thread. The calls below
            // run on the test thread, where the args reject every method after validating its arguments.
            auto stream = ref new ::Windows::Storage::Streams::InMemoryRandomAccessStream();
            HRESULT setImageHr = S_OK;
            const bool setImageTraced = CallAndWaitForPublicApiCallStop(L"MediaTransportControlsThumbnailRequestedEventArgs_SetThumbnailImage", RPC_E_WRONG_THREAD, [&]()
            {
                setImageHr = CallAndGetHResult([&]() { state->args->SetThumbnailImage(stream); });
            });
            HRESULT deferralHr = S_OK;
            const bool deferralTraced = CallAndWaitForPublicApiCallStop(L"MediaTransportControlsThumbnailRequestedEventArgs_GetDeferral", RPC_E_WRONG_THREAD, [&]()
            {
                deferralHr = CallAndGetHResult([&]() { state->args->GetDeferral(); });
            });

            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, setImageHr, L"SetThumbnailImage off the UI thread");
            VERIFY_IS_TRUE(setImageTraced, L"SetThumbnailImage wrote a stop event with RPC_E_WRONG_THREAD");
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, deferralHr, L"GetDeferral off the UI thread");
            VERIFY_IS_TRUE(deferralTraced, L"GetDeferral wrote a stop event with RPC_E_WRONG_THREAD");
        }

    } } }
} } } }
