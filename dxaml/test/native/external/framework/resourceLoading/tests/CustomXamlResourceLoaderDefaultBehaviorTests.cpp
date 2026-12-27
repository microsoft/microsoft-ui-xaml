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

    namespace
    {
        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }
    }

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

    void CustomXamlResourceLoaderDefaultBehaviorTests::CurrentReturnsAssignedLoaderAndNullAfterClearing()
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
            CustomXamlResourceLoader::Current = loader;

            auto currentLoader = CustomXamlResourceLoader::Current;
            VERIFY_IS_NOT_NULL(currentLoader);
            VERIFY_IS_TRUE(AreSameObject(loader, currentLoader));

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
                VERIFY_IS_NOT_NULL(restoredLoader);
                VERIFY_IS_TRUE(AreSameObject(originalLoader, restoredLoader));
            }
        });
    }

} } } } } }
