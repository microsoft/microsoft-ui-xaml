// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include "TestCleanupWrapper.h"
#include "MediaPlayerElementPeerAndPropertyTests.h"
#include "MediaTransportControlsTestHelpers.h"
#include <wil/resource.h>

#undef GetClassName // Conflicts with the automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        using namespace MediaTestHelpers;

        bool MediaPlayerElementPeerAndPropertyTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool MediaPlayerElementPeerAndPropertyTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool MediaPlayerElementPeerAndPropertyTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        namespace
        {
            std::wstring GetRuntimeClassName(Platform::Object^ object)
            {
                Microsoft::WRL::Wrappers::HString name;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetRuntimeClassName(name.GetAddressOf()));
                return name.GetRawBuffer(nullptr);
            }
        }

        //------------------------------------------------------------------------
        // Test case: MediaTransportControlsAutomationPeer created by the app
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::TransportControlsAutomationPeerReportsClassAndCustomType()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, true /*transportControls*/);

            RunOnUIThread([&]()
            {
                auto peer = ref new xaml_automation_peers::MediaTransportControlsAutomationPeer(scene.mtc);
                VerifyText(L"MediaTransportControls", peer->GetClassName(), L"Class name");
                VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Custom, peer->GetAutomationControlType(), L"Control type");
                VERIFY_IS_TRUE(IsSameObject(scene.mtc, peer->Owner), L"The peer is owned by the transport controls");
                VERIFY_IS_TRUE(GetRuntimeClassName(peer) == L"Microsoft.UI.Xaml.Automation.Peers.MediaTransportControlsAutomationPeer", L"Runtime class name");

                auto second = ref new xaml_automation_peers::MediaTransportControlsAutomationPeer(scene.mtc);
                VERIFY_IS_FALSE(IsSameObject(peer, second), L"Each construction creates a new peer");
                VERIFY_IS_TRUE(IsSameObject(scene.mtc, second->Owner), L"The second peer has the same owner");

                LOG_OUTPUT(L"A null owner is rejected.");
                HRESULT hr = S_OK;
                try
                {
                    auto invalid = ref new xaml_automation_peers::MediaTransportControlsAutomationPeer(nullptr);
                    (void)invalid;
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                VERIFY_ARE_EQUAL(E_INVALIDARG, hr, L"Creating the peer without an owner fails with E_INVALIDARG");
            });
        }

        //------------------------------------------------------------------------
        // Test case: MediaPlayerElementAutomationPeer class name
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::MediaPlayerElementPeerReportsClassName()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, false /*transportControls*/);

            RunOnUIThread([&]()
            {
                auto peer = ref new xaml_automation_peers::MediaPlayerElementAutomationPeer(scene.mpe);
                VerifyText(L"MediaPlayerElementAutomationPeer", peer->GetClassName(), L"Class name");
                VerifyText(L"media player", peer->GetLocalizedControlType(), L"Localized control type");
                VERIFY_IS_TRUE(IsSameObject(scene.mpe, peer->Owner), L"The peer is owned by the element");
                VERIFY_IS_TRUE(GetRuntimeClassName(peer) == L"Microsoft.UI.Xaml.Automation.Peers.MediaPlayerElementAutomationPeer", L"Runtime class name");

                LOG_OUTPUT(L"A null owner is rejected.");
                HRESULT hr = S_OK;
                try
                {
                    auto invalid = ref new xaml_automation_peers::MediaPlayerElementAutomationPeer(nullptr);
                    (void)invalid;
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                VERIFY_ARE_EQUAL(E_INVALIDARG, hr, L"Creating the peer without an owner fails with E_INVALIDARG");
            });
        }

        //------------------------------------------------------------------------
        // Test case: AutoPlay with and without a MediaPlayer
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::AutoPlayReadsStoreWithoutPlayerAndUpdatesExistingPlayer()
        {
            TestCleanupWrapper cleanup;

            LOG_OUTPUT(L"An element without a MediaPlayer reads AutoPlay from its property store (only reads: writing would create a player).");
            RunOnUIThread([&]()
            {
                auto detached = ref new xaml_controls::MediaPlayerElement();
                VERIFY_IS_NULL(detached->MediaPlayer, L"Precondition: no MediaPlayer yet");
                VERIFY_IS_FALSE(detached->AutoPlay, L"Default AutoPlay");
                VERIFY_IS_FALSE(safe_cast<Platform::IBox<bool>^>(detached->GetValue(xaml_controls::MediaPlayerElement::AutoPlayProperty))->Value, L"AutoPlay in the property store");
                VERIFY_IS_NULL(detached->PosterSource, L"Default PosterSource");
                VERIFY_IS_NULL(detached->MediaPlayer, L"Reading the properties does not create a MediaPlayer");
                detached = nullptr;
            });

            MediaScene scene;
            CreateMediaScene(scene, 640, 360, false /*transportControls*/);
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(IsSameObject(scene.player, scene.mpe->MediaPlayer), L"Precondition: the app MediaPlayer is set");
                VERIFY_IS_FALSE(scene.player->AutoPlay);
                VERIFY_IS_FALSE(scene.mpe->AutoPlay, L"AutoPlay reads the player's value");

                scene.mpe->AutoPlay = true;
                VERIFY_IS_TRUE(scene.player->AutoPlay, L"Setting AutoPlay updates the player");
                VERIFY_IS_TRUE(scene.mpe->AutoPlay);
                VERIFY_IS_TRUE(safe_cast<Platform::IBox<bool>^>(scene.mpe->GetValue(xaml_controls::MediaPlayerElement::AutoPlayProperty))->Value, L"AutoPlay in the property store");

                scene.mpe->AutoPlay = false;
                VERIFY_IS_FALSE(scene.player->AutoPlay, L"Clearing AutoPlay updates the player");
                VERIFY_IS_FALSE(scene.mpe->AutoPlay);
                VERIFY_IS_TRUE(IsSameObject(scene.player, scene.mpe->MediaPlayer), L"The element keeps the app MediaPlayer");
            });
        }

        //------------------------------------------------------------------------
        // Test case: pointer events with IsFullWindow set
        //------------------------------------------------------------------------
        void MediaPlayerElementPeerAndPropertyTests::InputEventsForwardOnceWithElementSenderWhileFullWindowIsSet()
        {
            TestCleanupWrapper cleanup;
            MediaScene scene;
            CreateMediaScene(scene, 640, 360, false /*transportControls*/);

            struct Presses
            {
                std::atomic<int> count{ 0 };
                std::atomic<bool> senderIsElement{ true };
                Event pressed;
            };
            auto presses = std::make_shared<Presses>();
            auto pressedRegistration = CreateSafeEventRegistration(xaml_controls::MediaPlayerElement, PointerPressed);
            auto restoreFullWindow = wil::scope_exit([&]()
            {
                try { RunOnUIThread([&]() { scene.mpe->IsFullWindow = false; }); }
                catch (...) { WEX::Logging::Log::Warning(L"Failed to reset IsFullWindow"); }
            });

            // Product bug: while IsFullWindow is true, adding a second input event handler to the element moves its new
            // event registrations onto the layout root over the ones already moved there (a debug assertion fails on
            // checked builds, and the earlier registrations are lost), so this test adds a single handler only.
            RunOnUIThread([&]()
            {
                scene.mpe->IsFullWindow = true;
                VERIFY_IS_TRUE(scene.mpe->IsFullWindow);
                auto element = scene.mpe;
                pressedRegistration.Attach(
                    scene.mpe,
                    ref new xaml_input::PointerEventHandler([presses, element](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^)
                {
                    if (!IsSameObject(sender, element))
                    {
                        presses->senderIsElement = false;
                    }
                    ++presses->count;
                    presses->pressed.Set();
                }));
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::InputHelper->LeftMouseClick(scene.mpe);
            presses->pressed.WaitFor(c_eventTimeout);
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, presses->count.load(), L"One click raises the handler once");
            VERIFY_IS_TRUE(presses->senderIsElement.load(), L"The handler gets the MediaPlayerElement as sender");

            RunOnUIThread([&]() { pressedRegistration.Detach(); });
            TestServices::InputHelper->LeftMouseClick(scene.mpe);
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, presses->count.load(), L"A removed handler is not called");
        }

    } } }
} } } }
