// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <RuntimeEnabledFeatureOverride.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ParserRouteTestHelpers {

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
    // parses text directly through the ObjectWriter. Runs body(enforceXbfV2Stream) once for each route.
    template <typename TBody>
    void ForEachParserRoute(TBody body)
    {
        for (bool enforceXbfV2Stream : { true, false })
        {
            Common::RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
            body(enforceXbfV2Stream);
        }
    }

} } } } } }
