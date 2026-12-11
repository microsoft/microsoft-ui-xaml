// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <Microsoft.UI.Xaml.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include "CustomXamlResourceLoaderDefaultBehaviorTests.h"
#include "CustomResourceLoader.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml::Resources;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ResourceLoading {

    bool CustomXamlResourceLoaderDefaultBehaviorTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CustomXamlResourceLoaderDefaultBehaviorTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CustomXamlResourceLoaderDefaultBehaviorTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CustomXamlResourceLoaderDefaultBehaviorTests::DefaultGetResourceReturnsNotImplemented()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto loader = ref new CustomXamlResourceLoader();
            VERIFY_IS_NOT_NULL(loader);

            HRESULT result = S_OK;
            try
            {
                loader->GetResource(
                    L"unit36a-default-loader-resource",
                    L"Microsoft.UI.Xaml.Controls.TextBlock",
                    L"Text",
                    L"String");
            }
            catch (Exception^ exception)
            {
                result = static_cast<HRESULT>(exception->HResult);
            }

            VERIFY_ARE_EQUAL(static_cast<HRESULT>(0x80004001), result);
        });
    }

    void CustomXamlResourceLoaderDefaultBehaviorTests::CurrentReturnsAssignedLoaderAndRestoresPrevious()
    {
        TestCleanupWrapper cleanup;
        CustomXamlResourceLoader^ originalLoader = nullptr;

        RunOnUIThread([&]()
        {
            originalLoader = CustomXamlResourceLoader::Current;
        });

        auto restoreCurrent = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    CustomXamlResourceLoader::Current = originalLoader;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            auto loader = ref new CustomResourceLoader();
            auto currentLoader = CustomXamlResourceLoader::Current;
            if (loader == nullptr || currentLoader == nullptr)
            {
                VERIFY_IS_NOT_NULL(loader);
                VERIFY_IS_NOT_NULL(currentLoader);
                return;
            }

            Microsoft::WRL::ComPtr<IUnknown> loaderIdentity;
            Microsoft::WRL::ComPtr<IUnknown> currentIdentity;
            Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::Resources::ICustomXamlResourceLoader> loaderInterface;
            Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::Resources::ICustomXamlResourceLoader> currentInterface;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(loader)->QueryInterface(IID_PPV_ARGS(&loaderIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(currentLoader)->QueryInterface(IID_PPV_ARGS(&currentIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(loader)->QueryInterface(IID_PPV_ARGS(&loaderInterface)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(currentLoader)->QueryInterface(IID_PPV_ARGS(&currentInterface)));
            if (loaderIdentity.Get() == nullptr || currentIdentity.Get() == nullptr ||
                loaderInterface.Get() == nullptr || currentInterface.Get() == nullptr)
            {
                VERIFY_IS_NOT_NULL(loaderIdentity.Get());
                VERIFY_IS_NOT_NULL(currentIdentity.Get());
                VERIFY_IS_NOT_NULL(loaderInterface.Get());
                VERIFY_IS_NOT_NULL(currentInterface.Get());
                return;
            }
            VERIFY_IS_TRUE(loaderIdentity.Get() == currentIdentity.Get());
            VERIFY_IS_TRUE(loaderIdentity.Get() == reinterpret_cast<IUnknown*>(loaderInterface.Get()));
            VERIFY_IS_TRUE(currentIdentity.Get() == reinterpret_cast<IUnknown*>(currentInterface.Get()));

            CustomXamlResourceLoader::Current = nullptr;
            VERIFY_IS_NULL(CustomXamlResourceLoader::Current);

            CustomXamlResourceLoader::Current = originalLoader;
            auto restoredLoader = CustomXamlResourceLoader::Current;
            if (originalLoader == nullptr)
            {
                VERIFY_IS_NULL(restoredLoader);
            }
            else
            {
                if (restoredLoader == nullptr)
                {
                    VERIFY_IS_NOT_NULL(restoredLoader);
                    return;
                }
                Microsoft::WRL::ComPtr<IUnknown> originalIdentity;
                Microsoft::WRL::ComPtr<IUnknown> restoredIdentity;
                VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(originalLoader)->QueryInterface(IID_PPV_ARGS(&originalIdentity)));
                VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(restoredLoader)->QueryInterface(IID_PPV_ARGS(&restoredIdentity)));
                if (originalIdentity.Get() == nullptr || restoredIdentity.Get() == nullptr)
                {
                    VERIFY_IS_NOT_NULL(originalIdentity.Get());
                    VERIFY_IS_NOT_NULL(restoredIdentity.Get());
                    return;
                }
                VERIFY_IS_TRUE(originalIdentity.Get() == restoredIdentity.Get());
            }
        });
    }

} } } } } }
