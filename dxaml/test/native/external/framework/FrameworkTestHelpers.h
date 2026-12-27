// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <RuntimeEnabledFeatureOverride.h>
#include <type_traits>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Helpers {

    // XamlReader.Load reports every markup conversion or resource resolution failure as E_XAMLPARSEFAILED.
    const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

    // E_NER_INVALID_OPERATION, which the core originates for operations that are not valid in the object's current state.
    const HRESULT c_invalidOperation = static_cast<HRESULT>(0x800F1000);

    // Runs a public API call that may throw and returns its HRESULT (S_OK when it did not throw).
    template <typename TFunc>
    HRESULT CaptureHResult(TFunc&& func)
    {
        try
        {
            func();
            return S_OK;
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
    }

    // The test infrastructure converts text XAML to XBFv2 by default (EnforceXbfV2Stream); the product default
    // parses text directly through the ObjectWriter. Runs body once for each route; a body that takes a bool
    // receives the EnforceXbfV2Stream value.
    template <typename TBody>
    void ForEachParserRoute(TBody body)
    {
        for (bool enforceXbfV2Stream : { true, false })
        {
            Common::RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
            if constexpr (std::is_invocable_v<TBody, bool>)
            {
                body(enforceXbfV2Stream);
            }
            else
            {
                body();
            }
        }
    }

    // Compares COM identity (QueryInterface to IUnknown) of two WinRT objects; both must be non-null.
    inline bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
    {
        Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
        Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
        return first && second &&
            SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity))) &&
            SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity))) &&
            firstIdentity.Get() == secondIdentity.Get();
    }

} } } } } }
