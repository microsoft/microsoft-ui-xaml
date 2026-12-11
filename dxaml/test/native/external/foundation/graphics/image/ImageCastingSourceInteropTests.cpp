// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include "TestCleanupWrapper.h"
#include "ImageCastingSourceInteropTests.h"
#include <wrl/implements.h>
#include <propsys.h>
#include <CastingInterop.h>
#include <algorithm>
#include <mutex>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Image {

        bool ImageCastingSourceInteropTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool ImageCastingSourceInteropTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool ImageCastingSourceInteropTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        namespace
        {
            namespace wmcast = ::Windows::Media::Casting;

            // Casting consumer side: records the connection states and errors reported to it.
            class CastingStateRecorder : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, ICastingEventHandler>
            {
            public:
                IFACEMETHODIMP OnStateChanged(CASTING_CONNECTION_STATE newState) override
                {
                    std::lock_guard<std::mutex> lock(m_lock);
                    m_states.push_back(newState);
                    return S_OK;
                }

                IFACEMETHODIMP OnError(CASTING_CONNECTION_ERROR_STATUS, LPCWSTR) override
                {
                    std::lock_guard<std::mutex> lock(m_lock);
                    ++m_errors;
                    return S_OK;
                }

                std::vector<CASTING_CONNECTION_STATE> States()
                {
                    std::lock_guard<std::mutex> lock(m_lock);
                    return m_states;
                }

                int Errors()
                {
                    std::lock_guard<std::mutex> lock(m_lock);
                    return m_errors;
                }

            private:
                std::mutex m_lock;
                std::vector<CASTING_CONNECTION_STATE> m_states;
                int m_errors = 0;
            };

            // Must be called on the UI thread: an Image with a software bitmap in the tree, and its casting source.
            wmcast::CastingSource^ CreateImageCastingSource(xaml_controls::Image^& image)
            {
                auto root = ref new xaml_controls::Grid();
                image = ref new xaml_controls::Image();
                image->Width = 64;
                image->Height = 64;
                image->Source = ref new xaml_imaging::WriteableBitmap(16, 16);
                root->Children->Append(image);
                TestServices::WindowHelper->WindowContent = root;
                auto castingSource = image->GetAsCastingSource();
                VERIFY_IS_NOT_NULL(castingSource);
                return castingSource;
            }

            template <typename T>
            Microsoft::WRL::ComPtr<T> QueryCastingInterface(wmcast::CastingSource^ castingSource)
            {
                Microsoft::WRL::ComPtr<T> result;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(castingSource)->QueryInterface(IID_PPV_ARGS(&result)));
                return result;
            }

            struct CastingProperties
            {
                bool hasScheme = false;
                std::wstring scheme;
                UINT32 castingTypes = 0;
                bool protectedMedia = true;
            };

            CastingProperties ReadCastingProperties(ICastingSourceInfo* info)
            {
                Microsoft::WRL::ComPtr<INamedPropertyStore> store;
                VERIFY_SUCCEEDED(info->GetProperties(&store));
                VERIFY_IS_NOT_NULL(store.Get());

                CastingProperties properties;

                PROPVARIANT value;
                PropVariantInit(&value);
                VERIFY_SUCCEEDED(store->GetNamedValue(CastingSourceInfo_Property_CastingTypes, &value));
                VERIFY_ARE_EQUAL(VT_UI4, value.vt, L"CastingTypes is a UINT32");
                properties.castingTypes = value.ulVal;
                PropVariantClear(&value);

                VERIFY_SUCCEEDED(store->GetNamedValue(CastingSourceInfo_Property_ProtectedMedia, &value));
                VERIFY_ARE_EQUAL(VT_BOOL, value.vt, L"ProtectedMedia is a BOOL");
                properties.protectedMedia = value.boolVal != VARIANT_FALSE;
                PropVariantClear(&value);

                if (SUCCEEDED(store->GetNamedValue(CastingSourceInfo_Property_PreferredSourceUriScheme, &value)) && value.vt == VT_LPWSTR)
                {
                    properties.hasScheme = true;
                    properties.scheme = value.pwszVal;
                }
                PropVariantClear(&value);
                return properties;
            }
        }

        //------------------------------------------------------------------------
        // Test case: PreferredSourceUri and the properties reported through ICastingSourceInfo
        //------------------------------------------------------------------------
        void ImageCastingSourceInteropTests::CastingSourcePreferredUriAndCastingProperties()
        {
            TestCleanupWrapper cleanup;
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

            RunOnUIThread([&]()
            {
                xaml_controls::Image^ image = nullptr;
                auto castingSource = CreateImageCastingSource(image);
                const UINT32 picture = static_cast<UINT32>(wmcast::CastingPlaybackTypes::Picture);

                VERIFY_IS_NULL(castingSource->PreferredSourceUri, L"No preferred source URI by default");
                {
                    auto info = QueryCastingInterface<ICastingSourceInfo>(castingSource);
                    auto properties = ReadCastingProperties(info.Get());
                    VERIFY_ARE_EQUAL(picture, properties.castingTypes, L"An Image casts as a picture");
                    VERIFY_IS_FALSE(properties.protectedMedia, L"Image content is not protected");
                    VERIFY_IS_FALSE(properties.hasScheme, L"No preferred URI scheme without a preferred URI");

                    Microsoft::WRL::ComPtr<ICastingController> controller;
                    VERIFY_SUCCEEDED(info->GetController(&controller), L"The casting source info hands out its casting controller");
                    VERIFY_IS_NOT_NULL(controller.Get(), L"A casting controller is returned");
                }

                LOG_OUTPUT(L"A preferred source URI is kept and its scheme is reported.");
                castingSource->PreferredSourceUri = ref new wf::Uri(L"http://contoso.test/pictures/unit20.png");
                VERIFY_IS_NOT_NULL(castingSource->PreferredSourceUri);
                VERIFY_IS_TRUE(wcscmp(L"http://contoso.test/pictures/unit20.png", castingSource->PreferredSourceUri->AbsoluteUri->Data()) == 0, L"The preferred source URI reads back");
                {
                    auto info = QueryCastingInterface<ICastingSourceInfo>(castingSource);
                    auto properties = ReadCastingProperties(info.Get());
                    VERIFY_IS_TRUE(properties.hasScheme && properties.scheme == L"http", L"Preferred URI scheme 'http'");
                    VERIFY_ARE_EQUAL(picture, properties.castingTypes);
                    VERIFY_IS_FALSE(properties.protectedMedia);
                }

                castingSource->PreferredSourceUri = ref new wf::Uri(L"https://contoso.test/pictures/unit20.png");
                {
                    auto properties = ReadCastingProperties(QueryCastingInterface<ICastingSourceInfo>(castingSource).Get());
                    VERIFY_IS_TRUE(properties.hasScheme && properties.scheme == L"https", L"Preferred URI scheme follows the new URI");
                }

                LOG_OUTPUT(L"Clearing the preferred source URI removes the scheme again.");
                castingSource->PreferredSourceUri = nullptr;
                VERIFY_IS_NULL(castingSource->PreferredSourceUri);
                {
                    auto properties = ReadCastingProperties(QueryCastingInterface<ICastingSourceInfo>(castingSource).Get());
                    VERIFY_IS_FALSE(properties.hasScheme, L"No preferred URI scheme after clearing the preferred URI");
                    VERIFY_ARE_EQUAL(picture, properties.castingTypes);
                    VERIFY_IS_FALSE(properties.protectedMedia);
                }

                castingSource = nullptr;
                image = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        //------------------------------------------------------------------------
        // Test case: Advise/UnAdvise of casting event handlers on the casting controller
        //------------------------------------------------------------------------
        void ImageCastingSourceInteropTests::CastingControllerAdvisesAndUnadvisesEventHandlers()
        {
            TestCleanupWrapper cleanup;
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

            RunOnUIThread([&]()
            {
                xaml_controls::Image^ image = nullptr;
                auto castingSource = CreateImageCastingSource(image);
                {
                    Microsoft::WRL::ComPtr<ICastingController> controller;
                    VERIFY_SUCCEEDED(QueryCastingInterface<ICastingSourceInfo>(castingSource)->GetController(&controller));
                    VERIFY_IS_NOT_NULL(controller.Get());

                    auto first = Microsoft::WRL::Make<CastingStateRecorder>();
                    auto second = Microsoft::WRL::Make<CastingStateRecorder>();
                    auto third = Microsoft::WRL::Make<CastingStateRecorder>();

                    LOG_OUTPUT(L"Each advised handler gets its own non-zero cookie.");
                    DWORD firstCookie = 0;
                    DWORD secondCookie = 0;
                    VERIFY_SUCCEEDED(controller->Advise(first.Get(), &firstCookie));
                    VERIFY_SUCCEEDED(controller->Advise(second.Get(), &secondCookie));
                    VERIFY_ARE_NOT_EQUAL(0u, static_cast<unsigned int>(firstCookie), L"Cookies are never 0");
                    VERIFY_ARE_NOT_EQUAL(0u, static_cast<unsigned int>(secondCookie), L"Cookies are never 0");
                    VERIFY_ARE_NOT_EQUAL(firstCookie, secondCookie, L"Each handler gets a distinct cookie");

                    LOG_OUTPUT(L"After an unadvise another handler can be advised; the cookies in use stay distinct.");
                    VERIFY_SUCCEEDED(controller->UnAdvise(firstCookie));
                    DWORD thirdCookie = 0;
                    VERIFY_SUCCEEDED(controller->Advise(third.Get(), &thirdCookie));
                    VERIFY_ARE_NOT_EQUAL(0u, static_cast<unsigned int>(thirdCookie), L"Cookies are never 0");
                    VERIFY_ARE_NOT_EQUAL(secondCookie, thirdCookie, L"A new cookie differs from the cookies in use");

                    LOG_OUTPUT(L"Unknown cookies and a null handler are rejected.");
                    const DWORD unknownCookie = (std::max)(secondCookie, thirdCookie) + 1000;
                    VERIFY_IS_TRUE(FAILED(controller->UnAdvise(unknownCookie)), L"A cookie that was never handed out");
                    VERIFY_IS_TRUE(FAILED(controller->UnAdvise(0)), L"Cookie 0 is never valid");
                    DWORD nullCookie = 0;
                    VERIFY_IS_TRUE(FAILED(controller->Advise(nullptr, &nullCookie)), L"A null handler is rejected");

                    VERIFY_SUCCEEDED(controller->UnAdvise(secondCookie));
                    VERIFY_SUCCEEDED(controller->UnAdvise(thirdCookie));

                    LOG_OUTPUT(L"Without a casting connection no handler is notified.");
                    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(first->States().size() + second->States().size() + third->States().size()), L"No state notifications without a connection");
                    VERIFY_ARE_EQUAL(0, first->Errors() + second->Errors() + third->Errors(), L"No errors without a connection");
                }
                castingSource = nullptr;
                image = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

    } } }
} } } }
