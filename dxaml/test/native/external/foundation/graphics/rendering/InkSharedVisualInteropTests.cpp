// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "..\..\..\..\..\..\..\controls\dev\InkCanvas\InkSharedVisualInterop.h"

namespace
{
    using namespace Microsoft::WRL;

    class TestTarget : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IDCompositionTarget>
    {
    public:
        IFACEMETHODIMP SetRoot(IDCompositionVisual*) override { return S_OK; }
    };

    class TestCompositor : public RuntimeClass<RuntimeClassFlags<ClassicCom>, InkSharedVisualInterop::ICompositorSharedVisualInterop>
    {
    public:
        HRESULT openResult = S_OK;
        IFACEMETHODIMP OpenSharedVisualFromHandle(HANDLE, IUnknown** visual) override
        {
            *visual = nullptr;
            if (FAILED(openResult)) { return openResult; }
            return QueryInterface(IID_PPV_ARGS(visual));
        }
        IFACEMETHODIMP OpenSharedTargetFromHandle(HANDLE, IUnknown**) override { return E_NOTIMPL; }
    };

    class TestDevice : public RuntimeClass<RuntimeClassFlags<ClassicCom>, InkSharedVisualInterop::IDCompositionDeviceSharedVisualInterop>
    {
    public:
        HRESULT openResult = S_OK;
        ComPtr<TestTarget> target = Make<TestTarget>();
        IFACEMETHODIMP OpenSharedVisualFromHandle(HANDLE, IDCompositionVisual**) override { return E_NOTIMPL; }
        IFACEMETHODIMP OpenSharedTargetFromHandle(HANDLE, IDCompositionTarget** value) override
        {
            *value = nullptr;
            if (FAILED(openResult)) { return openResult; }
            return target.CopyTo(value);
        }
    };

    thread_local HANDLE lastCreatedHandle = nullptr;

    HRESULT WINAPI CreateTestHandle(HANDLE* handle)
    {
        *handle = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        lastCreatedHandle = *handle;
        return *handle ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }

    HRESULT WINAPI FailToCreateHandle(HANDLE* handle)
    {
        *handle = nullptr;
        return E_OUTOFMEMORY;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class InkSharedVisualInteropTests : public WEX::TestClass<InkSharedVisualInteropTests>
{
public:
    BEGIN_TEST_CLASS(InkSharedVisualInteropTests)
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_METHOD(MissingExportAndInterfacesLeaveBridgeEmpty)
    TEST_METHOD(DisabledApiReleasesPartialBridge)
    TEST_METHOD(SuccessOwnsBothRolesUntilReset)
};

void InkSharedVisualInteropTests::MissingExportAndInterfacesLeaveBridgeEmpty()
{
    auto compositor = Make<TestCompositor>();
    auto device = Make<TestDevice>();
    auto unsupported = Make<TestTarget>();
    InkSharedVisualInterop::Bridge bridge;
    lastCreatedHandle = nullptr;

    VERIFY_ARE_EQUAL(HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND),
        InkSharedVisualInterop::Create(nullptr, compositor.Get(), device.Get(), bridge));
    VERIFY_ARE_EQUAL(E_NOINTERFACE,
        InkSharedVisualInterop::Create(CreateTestHandle, unsupported.Get(), device.Get(), bridge));
    VERIFY_ARE_EQUAL(E_NOINTERFACE,
        InkSharedVisualInterop::Create(CreateTestHandle, compositor.Get(), unsupported.Get(), bridge));
    VERIFY_IS_NULL(lastCreatedHandle);
    VERIFY_IS_NULL(bridge.handle.get());
    VERIFY_IS_NULL(bridge.target.Get());
    VERIFY_IS_NULL(bridge.visual.Get());
}

void InkSharedVisualInteropTests::DisabledApiReleasesPartialBridge()
{
    auto compositor = Make<TestCompositor>();
    auto device = Make<TestDevice>();
    InkSharedVisualInterop::Bridge bridge;
    VERIFY_ARE_EQUAL(E_OUTOFMEMORY,
        InkSharedVisualInterop::Create(FailToCreateHandle, compositor.Get(), device.Get(), bridge));

    for (bool failTarget : {true, false})
    {
        device->openResult = failTarget ? E_NOTIMPL : S_OK;
        compositor->openResult = failTarget ? S_OK : E_NOTIMPL;
        const auto hr = InkSharedVisualInterop::Create(CreateTestHandle, compositor.Get(), device.Get(), bridge);
        DWORD flags = 0;
        const bool handleStillOpen = GetHandleInformation(lastCreatedHandle, &flags) != FALSE;

        VERIFY_ARE_EQUAL(E_NOTIMPL, hr);
        VERIFY_IS_FALSE(handleStillOpen);
        VERIFY_IS_NULL(bridge.handle.get());
        VERIFY_IS_NULL(bridge.target.Get());
        VERIFY_IS_NULL(bridge.visual.Get());
    }
}

void InkSharedVisualInteropTests::SuccessOwnsBothRolesUntilReset()
{
    auto compositor = Make<TestCompositor>();
    auto device = Make<TestDevice>();
    InkSharedVisualInterop::Bridge bridge;
    VERIFY_SUCCEEDED(InkSharedVisualInterop::Create(CreateTestHandle, compositor.Get(), device.Get(), bridge));
    VERIFY_IS_NOT_NULL(bridge.target.Get());
    VERIFY_IS_NOT_NULL(bridge.visual.Get());
    DWORD flags = 0;
    VERIFY_IS_TRUE(GetHandleInformation(bridge.handle.get(), &flags) != FALSE);

    const HANDLE handle = bridge.handle.get();
    bridge = {};
    const bool handleStillOpen = GetHandleInformation(handle, &flags) != FALSE;
    VERIFY_IS_FALSE(handleStillOpen);
}

} } } } } }
