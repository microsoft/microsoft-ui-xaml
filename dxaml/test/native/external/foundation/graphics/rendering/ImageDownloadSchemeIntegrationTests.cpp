// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ImageDownloadSchemeIntegrationTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include "TestCleanupWrapper.h"
#include <atomic>
#include <memory>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics {

        bool ImageDownloadSchemeIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool ImageDownloadSchemeIntegrationTests::TestSetup()
        {
            test_infra::TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool ImageDownloadSchemeIntegrationTests::TestCleanup()
        {
            test_infra::TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        namespace
        {
            // Owned by the event handlers (captured by value) so it outlives the test if an event arrives late.
            struct ImageLoadState
            {
                std::shared_ptr<Event> failedEvent = std::make_shared<Event>();
                std::atomic<int> bitmapFailedCount{ 0 };
                std::atomic<int> bitmapOpenedCount{ 0 };
                std::atomic<int> imageFailedCount{ 0 };
                std::wstring errorMessage;
            };
        }

        void ImageDownloadSchemeIntegrationTests::BitmapImageWithUnreachableHttpUriRaisesImageFailed()
        {
            TestCleanupWrapper cleanup;

            // An http URI is not a package resource (ms-appx/ms-appdata/ms-resource), so it goes through the downloader's
            // scheme check (CDownloader::CheckUri) and then to the network stack, where it fails without leaving the
            // machine: port 1 on the loopback address refuses the connection.
            struct Case { const wchar_t* uri; const wchar_t* scheme; };
            const Case cases[] =
            {
                { L"http://127.0.0.1:1/missing.png", L"http" },
            };
            const size_t caseCount = ARRAYSIZE(cases);

            std::vector<std::shared_ptr<ImageLoadState>> states;
            for (size_t i = 0; i < caseCount; ++i)
            {
                states.push_back(std::make_shared<ImageLoadState>());
            }

            std::vector<BitmapImage^> bitmaps(caseCount);
            bool setupSucceeded = false;

            // Put the Images in the live tree first: URI-based BitmapImages only load while they are in the live tree.
            RunOnUIThread([&]()
            {
                auto panel = ref new StackPanel();
                panel->Orientation = Orientation::Horizontal;

                for (size_t i = 0; i < caseCount; ++i)
                {
                    auto state = states[i];
                    auto bitmap = ref new BitmapImage();
                    bitmap->ImageFailed += ref new ExceptionRoutedEventHandler([state](Platform::Object^, ExceptionRoutedEventArgs^ args)
                    {
                        Platform::String^ message = args ? args->ErrorMessage : nullptr;
                        state->errorMessage = message ? message->Data() : L"";
                        ++state->bitmapFailedCount;
                        state->failedEvent->Set();
                    });
                    bitmap->ImageOpened += ref new RoutedEventHandler([state](Platform::Object^, RoutedEventArgs^)
                    {
                        ++state->bitmapOpenedCount;
                        // Unblock the wait so the test reports the unexpected success instead of timing out.
                        state->failedEvent->Set();
                    });

                    auto image = ref new Image();
                    image->Width = 20;
                    image->Height = 20;
                    image->ImageFailed += ref new ExceptionRoutedEventHandler([state](Platform::Object^, ExceptionRoutedEventArgs^)
                    {
                        ++state->imageFailedCount;
                    });
                    image->Source = bitmap;

                    panel->Children->Append(image);
                    bitmaps[i] = bitmap;
                }

                TestServices::WindowHelper->WindowContent = panel;
                setupSucceeded = true;
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(setupSucceeded);

            RunOnUIThread([&]()
            {
                for (size_t i = 0; i < caseCount; ++i)
                {
                    bitmaps[i]->UriSource = ref new ::Windows::Foundation::Uri(Platform::StringReference(cases[i].uri));
                }
            });

            for (size_t i = 0; i < caseCount; ++i)
            {
                LOG_OUTPUT(L"Waiting for the load result of %s", cases[i].uri);
                VERIFY_IS_TRUE(states[i]->failedEvent->WaitForNoThrow(std::chrono::seconds(60)), cases[i].uri);
            }

            // Let any duplicate or late event arrive before counting.
            TestServices::WindowHelper->WaitForIdle();

            for (size_t i = 0; i < caseCount; ++i)
            {
                LOG_OUTPUT(L"Verifying %s: ImageFailed=%d ImageOpened=%d Image.ImageFailed=%d message='%s'",
                    cases[i].uri,
                    states[i]->bitmapFailedCount.load(),
                    states[i]->bitmapOpenedCount.load(),
                    states[i]->imageFailedCount.load(),
                    states[i]->errorMessage.c_str());
                VERIFY_ARE_EQUAL(1, states[i]->bitmapFailedCount.load(), cases[i].uri);
                VERIFY_ARE_EQUAL(0, states[i]->bitmapOpenedCount.load(), cases[i].uri);
                VERIFY_ARE_EQUAL(1, states[i]->imageFailedCount.load(), cases[i].uri);
                VERIFY_IS_FALSE(states[i]->errorMessage.empty(), cases[i].uri);
            }

            RunOnUIThread([&]()
            {
                for (size_t i = 0; i < caseCount; ++i)
                {
                    VERIFY_ARE_EQUAL(0, bitmaps[i]->PixelWidth, cases[i].uri);
                    VERIFY_ARE_EQUAL(0, bitmaps[i]->PixelHeight, cases[i].uri);

                    // The failed load leaves the source URI in place.
                    auto uriSource = bitmaps[i]->UriSource;
                    VERIFY_IS_NOT_NULL(uriSource);
                    if (uriSource)
                    {
                        VERIFY_ARE_EQUAL(std::wstring(cases[i].scheme), std::wstring(uriSource->SchemeName->Data()), cases[i].uri);
                    }
                }

                bitmaps.clear();
            });
        }

    } }
} } } }
