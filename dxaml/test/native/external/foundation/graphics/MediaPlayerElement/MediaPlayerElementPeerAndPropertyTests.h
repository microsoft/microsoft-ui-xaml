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
