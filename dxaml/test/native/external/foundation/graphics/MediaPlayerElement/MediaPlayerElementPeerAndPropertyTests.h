// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        class MediaPlayerElementPeerAndPropertyTests : public WEX::TestClass<MediaPlayerElementPeerAndPropertyTests>
        {
        public:
            BEGIN_TEST_CLASS(MediaPlayerElementPeerAndPropertyTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(TransportControlsAutomationPeerReportsClassAndCustomType)
                TEST_METHOD_PROPERTY(L"Description", L"A MediaTransportControlsAutomationPeer created by the app reports its class name, the Custom control type, its owner and queryable interfaces, stores attached properties, and rejects a null owner.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(MediaPlayerElementPeerReportsClassName)
                TEST_METHOD_PROPERTY(L"Description", L"A MediaPlayerElementAutomationPeer created by the app reports its class name, localized control type, owner and queryable interfaces, stores attached properties, and rejects a null owner.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(NamedPlayerIsMediaPlayerForScreenReaders)
                TEST_METHOD_PROPERTY(L"Description", L"A MediaPlayerElement with a name, its own or that of a label, is a 'media player' in the control and content views of UI Automation. A role that the app chose keeps its word.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method") // Uses the in-proc UIA client.
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PlayerWithTransportControlsIsMediaPlayerAroundThem)
                TEST_METHOD_PROPERTY(L"Description", L"A MediaPlayerElement without a name but with transport controls is a 'media player', and its buttons are inside of it.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method") // Uses the in-proc UIA client.
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PlayerWithoutNameAndTransportControlsIsInNoView)
                TEST_METHOD_PROPERTY(L"Description", L"A MediaPlayerElement without a name and without transport controls may be decoration: no view of UI Automation has it, unless it is a landmark.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method") // Uses the in-proc UIA client.
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(AccessibilityViewOfTheAppWins)
                TEST_METHOD_PROPERTY(L"Description", L"AutomationProperties.AccessibilityView decides about a MediaPlayerElement: Raw takes out one with a name, Control and Content bring in one without a name and transport controls.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method") // Uses the in-proc UIA client.
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(PlayerIsMediaPlayerWhenNameOrTransportControlsComeLater)
                TEST_METHOD_PROPERTY(L"Description", L"A MediaPlayerElement that a UI Automation client did not find is a 'media player' the next time, after it got a name or transport controls.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method") // Uses the in-proc UIA client.
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DerivedPlayerIsMediaPlayerUnlessItHasItsOwnPeer)
                TEST_METHOD_PROPERTY(L"Description", L"A class of an app that derives from MediaPlayerElement is a 'media player' too, and the peer that such a class creates itself is used as it is.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(AutoPlayReadsStoreWithoutPlayerAndUpdatesExistingPlayer)
                TEST_METHOD_PROPERTY(L"Description", L"AutoPlay of an element without a MediaPlayer reads the property store; with a MediaPlayer, setting AutoPlay updates the player.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(InputEventsForwardOnceWithElementSenderWhileFullWindowIsSet)
                TEST_METHOD_PROPERTY(L"Description", L"With IsFullWindow set, a PointerPressed handler added to the element runs once per click with the element as sender, and not after it was removed.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(InputEventHandlersReceiveElementAsSenderUntilRemoved)
                TEST_METHOD_PROPERTY(L"Description", L"Handlers can be added to and removed from every input event of the element; mouse input raises the pointer, tap and wheel handlers with the element as sender, and removed handlers are not called.")
            END_TEST_METHOD()
        };

    } } }
} } } }
