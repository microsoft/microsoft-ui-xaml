// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include "TestCleanupWrapper.h"
#include "ImageCastingConnectionIntegrationTests.h"
#include <wrl/implements.h>
#include <CastingInterop.h>
#include <atomic>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Image {

        bool ImageCastingConnectionIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool ImageCastingConnectionIntegrationTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool ImageCastingConnectionIntegrationTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        namespace
        {
            // Counts every notification a casting consumer receives.
            class CastingNotificationCounter : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, ICastingEventHandler>
            {
            public:
                IFACEMETHODIMP OnStateChanged(CASTING_CONNECTION_STATE) override
                {
                    ++m_notifications;
                    return S_OK;
                }

                IFACEMETHODIMP OnError(CASTING_CONNECTION_ERROR_STATUS, LPCWSTR) override
                {
                    ++m_notifications;
                    return S_OK;
                }

                int Notifications() const
                {
                    return m_notifications;
                }

            private:
                std::atomic<int> m_notifications{ 0 };
            };

            // Must be called on the UI thread: puts an Image without a source in the tree and returns the HRESULT of
            // obtaining its casting controller.
            HRESULT AddImageAndGetCastingController(xaml_controls::Panel^ panel, xaml_controls::Image^& image, Microsoft::WRL::ComPtr<ICastingController>& controller)
            {
                image = ref new xaml_controls::Image();
                image->Width = 64;
                image->Height = 64;
                panel->Children->Append(image);

                auto castingSource = image->GetAsCastingSource();
                if (castingSource == nullptr)
                {
                    return E_POINTER;
                }

                Microsoft::WRL::ComPtr<ICastingSourceInfo> info;
                const HRESULT hr = reinterpret_cast<IInspectable*>(castingSource)->QueryInterface(IID_PPV_ARGS(&info));
                if (FAILED(hr))
                {
                    return hr;
                }
                return info->GetController(&controller);
            }

            // Results of controller calls made on the UI thread, verified on the test thread.
            struct ControllerCalls
            {
                std::vector<HRESULT> results;

                void Record(HRESULT hr)
                {
                    results.push_back(hr);
                }

                void VerifyAllSucceeded(size_t expectedCount)
                {
                    VERIFY_ARE_EQUAL(expectedCount, results.size(), L"Every controller call ran");
                    for (HRESULT hr : results)
                    {
                        VERIFY_SUCCEEDED(hr);
                    }
                    results.clear();
                }
            };
        }

        //------------------------------------------------------------------------
        // Test case: Connect/Disconnect of the casting controller of an Image
        //------------------------------------------------------------------------
        void ImageCastingConnectionIntegrationTests::ConnectAndDisconnectSucceedRepeatedlyWithoutNotifyingHandlers()
        {
            TestCleanupWrapper cleanup;
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

            xaml_controls::Grid^ root = nullptr;
            xaml_controls::Image^ image = nullptr;
            Microsoft::WRL::ComPtr<ICastingController> controller;
            xaml_controls::Image^ otherImage = nullptr;
            Microsoft::WRL::ComPtr<ICastingController> otherController;
            auto counter = Microsoft::WRL::Make<CastingNotificationCounter>();
            DWORD cookie = 0;
            HRESULT getControllerHr = E_FAIL;
            HRESULT getOtherControllerHr = E_FAIL;
            HRESULT adviseHr = E_FAIL;
            ControllerCalls calls;

            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::Grid();
                TestServices::WindowHelper->WindowContent = root;
                getControllerHr = AddImageAndGetCastingController(root, image, controller);
                // A second Image with its own casting controller, connected once; it is released while the first one is
                // still in use.
                getOtherControllerHr = AddImageAndGetCastingController(root, otherImage, otherController);
                if (SUCCEEDED(getOtherControllerHr))
                {
                    calls.Record(otherController->Connect());
                }
                if (SUCCEEDED(getControllerHr))
                {
                    adviseHr = controller->Advise(counter.Get(), &cookie);

                    // Two Connect calls in a row both succeed.
                    calls.Record(controller->Connect());
                    calls.Record(controller->Connect());
                }
            });
            VERIFY_SUCCEEDED(getControllerHr);
            VERIFY_IS_NOT_NULL(controller.Get());
            VERIFY_SUCCEEDED(getOtherControllerHr);
            VERIFY_IS_NOT_NULL(otherController.Get());
            VERIFY_SUCCEEDED(adviseHr);
            VERIFY_ARE_NOT_EQUAL(0u, static_cast<unsigned int>(cookie), L"Cookies are never 0");
            calls.VerifyAllSucceeded(3);
            TestServices::WindowHelper->WaitForIdle();

            // Releasing the second Image (and its controller) leaves the first one's controller working below.
            RunOnUIThread([&]()
            {
                otherController.Reset();
                root->Children->RemoveAt(1);
                otherImage = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();

            double actualWidth = 0;
            double actualHeight = 0;
            bool hasSource = true;
            RunOnUIThread([&]()
            {
                actualWidth = image->ActualWidth;
                actualHeight = image->ActualHeight;
                hasSource = image->Source != nullptr;

                // Disconnect, Connect and Disconnect in a row all succeed.
                calls.Record(controller->Disconnect());
                calls.Record(controller->Connect());
                calls.Record(controller->Disconnect());
            });
            VERIFY_ARE_EQUAL(64.0, actualWidth, L"The Image keeps its layout size while connected");
            VERIFY_ARE_EQUAL(64.0, actualHeight);
            VERIFY_IS_FALSE(hasSource, L"Connecting does not give the Image a source");
            calls.VerifyAllSucceeded(3);
            TestServices::WindowHelper->WaitForIdle();

            // The controller keeps accepting calls after the layout went idle.
            RunOnUIThread([&]()
            {
                calls.Record(controller->Disconnect());
                calls.Record(controller->Connect());
            });
            calls.VerifyAllSucceeded(2);
            TestServices::WindowHelper->WaitForIdle();

            HRESULT unadviseHr = E_FAIL;
            RunOnUIThread([&]()
            {
                actualWidth = image->ActualWidth;
                actualHeight = image->ActualHeight;
                hasSource = image->Source != nullptr;
                unadviseHr = controller->UnAdvise(cookie);

                controller.Reset();
                image = nullptr;
                root->Children->Clear();
                root = nullptr;
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            VERIFY_ARE_EQUAL(64.0, actualWidth, L"The Image is unchanged after the Connect and Disconnect calls");
            VERIFY_ARE_EQUAL(64.0, actualHeight);
            VERIFY_IS_FALSE(hasSource);
            VERIFY_SUCCEEDED(unadviseHr);
            VERIFY_ARE_EQUAL(0, counter->Notifications(), L"No remote renderer is attached, so no handler is notified");
            TestServices::WindowHelper->WaitForIdle();
        }

    } } }
} } } }
