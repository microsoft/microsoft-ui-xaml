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
#include <algorithm>
#include <string>
#include <vector>
#include <GeneratedClassProbe.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        namespace
        {
            namespace wmpb = ::Windows::Media::Playback;
            namespace wmcore = ::Windows::Media::Core;
            using namespace SyntheticVideo;

            // Only used on the UI thread. The args are kept together with their deferral: an app that answers the
            // request later keeps both alive until it completes the deferral.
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

            using XamlApiTesting::ToString;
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

            auto state = std::make_shared<ThumbnailRequestState>();
            auto thumbnailRegistration = CreateSafeEventRegistration(xaml_controls::MediaTransportControls, ThumbnailRequested);
            // On failure paths too: complete the deferral before the args are released, on the UI thread.
            auto completeRequest = wil::scope_exit([state]()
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

            const GUID publicIid = __uuidof(ABI::Microsoft::UI::Xaml::Media::IMediaTransportControlsThumbnailRequestedEventArgs);
            std::wstring runtimeClassName;
            std::vector<GUID> iids;
            std::vector<HRESULT> iidQueryResults;
            std::vector<bool> iidSameIdentity;
            HRESULT publicQueryResult = E_FAIL;
            bool publicSameIdentity = false;
            HRESULT closableQueryResult = S_OK;
            int requests = 0;

            RunOnUIThread([&]()
            {
                thumbnailRegistration.Attach(
                    scene.mtc,
                    ref new wf::TypedEventHandler<xaml_controls::MediaTransportControls^, xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^>(
                        [state](xaml_controls::MediaTransportControls^, xaml_media::MediaTransportControlsThumbnailRequestedEventArgs^ args)
                {
                    ++state->requests;
                    if (state->args == nullptr)
                    {
                        // Internal class IID of the generated MediaTransportControlsThumbnailRequestedEventArgs class (.g.h).
                        ProbeGeneratedClass(args, L"{86b3a048-0b08-43e6-877f-c58a29ba7d30}");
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

            RunOnUIThread([&]()
            {
                auto slider = FindPart<xaml_controls::Slider>(scene.mpe, L"ProgressSlider");
                LOG_OUTPUT(L"Move the seek bar: the transport controls raise ThumbnailRequested synchronously.");
                slider->Value = slider->Minimum + (slider->Maximum - slider->Minimum) / 2;
                requests = state->requests;
                VERIFY_IS_NOT_NULL(state->args, L"The handler received the event args");
                VERIFY_IS_NOT_NULL(state->deferral, L"GetDeferral returns a deferral");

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

    } } }
} } } }
