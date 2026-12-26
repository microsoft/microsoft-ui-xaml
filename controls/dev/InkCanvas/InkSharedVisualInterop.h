// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <dcomp.h>
#include <wrl/client.h>
#include <wil/resource.h>
#include <wil/result.h>

namespace InkSharedVisualInterop
{
    // Keep the published ABI separate from SDK declarations until the build SDK contains these interfaces.
    MIDL_INTERFACE("1E4FCC3A-0E4E-4808-9ADC-5C532414D7B8")
    ICompositorSharedVisualInterop : public IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE OpenSharedVisualFromHandle(HANDLE handle, IUnknown** visual) = 0;
        virtual HRESULT STDMETHODCALLTYPE OpenSharedTargetFromHandle(HANDLE handle, IUnknown** target) = 0;
    };

    MIDL_INTERFACE("B16C8321-4866-4F48-9BE8-8EA87FF51BB8")
    IDCompositionDeviceSharedVisualInterop : public IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE OpenSharedVisualFromHandle(HANDLE handle, IDCompositionVisual** visual) = 0;
        virtual HRESULT STDMETHODCALLTYPE OpenSharedTargetFromHandle(HANDLE handle, IDCompositionTarget** target) = 0;
    };

    using CreateSharedVisualHandle = HRESULT(WINAPI*)(HANDLE*);

    struct Bridge
    {
        wil::unique_handle handle;
        Microsoft::WRL::ComPtr<IDCompositionTarget> target;
        Microsoft::WRL::ComPtr<IUnknown> visual;
    };

    inline HRESULT Create(
        CreateSharedVisualHandle createHandle,
        IUnknown* compositor,
        IUnknown* device,
        Bridge& result) noexcept
    {
        result = {};
        if (!createHandle)
        {
            return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
        }
        if (!compositor || !device)
        {
            return E_POINTER;
        }

        Microsoft::WRL::ComPtr<ICompositorSharedVisualInterop> compositorInterop;
        Microsoft::WRL::ComPtr<IDCompositionDeviceSharedVisualInterop> deviceInterop;
        RETURN_IF_FAILED(compositor->QueryInterface(IID_PPV_ARGS(&compositorInterop)));
        RETURN_IF_FAILED(device->QueryInterface(IID_PPV_ARGS(&deviceInterop)));

        Bridge candidate;
        RETURN_IF_FAILED(createHandle(candidate.handle.put()));
        RETURN_IF_FAILED(deviceInterop->OpenSharedTargetFromHandle(candidate.handle.get(), &candidate.target));
        RETURN_IF_FAILED(compositorInterop->OpenSharedVisualFromHandle(candidate.handle.get(), &candidate.visual));

        result = std::move(candidate);
        return S_OK;
    }
}
