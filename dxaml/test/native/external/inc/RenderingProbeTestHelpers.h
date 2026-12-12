// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Small helpers shared by the rendering and imaging integration tests (UI-thread probes, IBuffer bytes, GetIids).

#include <robuffer.h>
#include <XamlTailored.h>
#include "HostingCoverageTestHelpers.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common { namespace RenderingProbe {

    // Runs call on the UI thread and returns S_OK, or the HRESULT of the Platform::Exception it threw, so that a throwing
    // product call fails the test on the test thread (VERIFY the result there) instead of escaping the UI callback.
    inline HRESULT RunOnUIThreadAndGetHResult(const std::function<void()>& call)
    {
        HRESULT hr = E_PENDING;
        RunOnUIThread([&]()
        {
            hr = HostingCoverage::CallAndGetHResult(call);
        });
        return hr;
    }

    // The bytes of an IBuffer through IBufferByteAccess, or nullptr if they are not accessible.
    inline BYTE* GetBufferBytes(wsts::IBuffer^ buffer)
    {
        Microsoft::WRL::ComPtr<::Windows::Storage::Streams::IBufferByteAccess> byteAccess;
        BYTE* bytes = nullptr;
        if (buffer == nullptr ||
            FAILED(reinterpret_cast<IUnknown*>(buffer)->QueryInterface(IID_PPV_ARGS(&byteAccess))) ||
            FAILED(byteAccess->Buffer(&bytes)))
        {
            return nullptr;
        }
        return bytes;
    }

    // Whether IInspectable::GetIids of object lists iid; false if GetIids fails.
    inline bool ListsIid(IInspectable* object, REFIID iid)
    {
        ULONG count = 0;
        IID* iids = nullptr;
        if (object == nullptr || FAILED(object->GetIids(&count, &iids)))
        {
            return false;
        }
        bool found = false;
        for (ULONG i = 0; i < count; ++i)
        {
            found = found || InlineIsEqualGUID(iids[i], iid);
        }
        CoTaskMemFree(iids);
        return found;
    }

} } } } } }
