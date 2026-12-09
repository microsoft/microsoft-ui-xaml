// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Media {

        class ThumbnailRequestedArgsIdentityTests : public WEX::TestClass<ThumbnailRequestedArgsIdentityTests>
        {
        public:
            BEGIN_TEST_CLASS(ThumbnailRequestedArgsIdentityTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(ThumbnailRequestedArgsReportTheirRuntimeClassAndInterfaces)
                TEST_METHOD_PROPERTY(L"Description", L"The ThumbnailRequested event args raised by the transport controls report their runtime class name, list their public interface in GetIids, answer QueryInterface for every listed interface with the same object identity, and reject an interface they do not implement.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ThumbnailRequestedArgsRejectOtherThreadsAndTraceTheCalls)
                TEST_METHOD_PROPERTY(L"Description", L"While the Microsoft-Windows-XAML ETW provider is enabled, SetThumbnailImage (with a stream) and GetDeferral called on ThumbnailRequested event args from a thread other than the UI thread fail with RPC_E_WRONG_THREAD and each write a PublicApiCall stop event with that result.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } } }
} } } }
