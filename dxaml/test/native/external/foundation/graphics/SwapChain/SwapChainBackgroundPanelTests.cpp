// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "SwapChainBackgroundPanelTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include "SCPTestHelper.h"
#include "../GraphicsCoverageTestHelpers.h"

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

// A SwapChainBackgroundPanel is only supported as the application's root visual or as the content of a Page. The
// desktop test hosts do not expose a CoreWindow root visual, so these tests use panels and pages that are not in the
// live tree: the parent validation, the Page property validation and ISwapChainBackgroundPanelNative::SetSwapChain do
// not depend on the live tree. What the panel does with a swap chain is observed through its reference on it: the
// panel holds exactly one reference to its current swap chain, and none to a rejected one.
namespace
{
    // A swap chain that implements IDXGISwapChain but not IDXGISwapChain1. Nothing but the interface identity is used.
    class LegacySwapChain final : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IDXGISwapChain>
    {
    public:
        IFACEMETHODIMP SetPrivateData(REFGUID, UINT, const void*) override { return E_NOTIMPL; }
        IFACEMETHODIMP SetPrivateDataInterface(REFGUID, const IUnknown*) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetPrivateData(REFGUID, UINT*, void*) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetParent(REFIID, void**) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetDevice(REFIID, void**) override { return E_NOTIMPL; }
        IFACEMETHODIMP Present(UINT, UINT) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetBuffer(UINT, REFIID, void**) override { return E_NOTIMPL; }
        IFACEMETHODIMP SetFullscreenState(BOOL, IDXGIOutput*) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetFullscreenState(BOOL*, IDXGIOutput**) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetDesc(DXGI_SWAP_CHAIN_DESC*) override { return E_NOTIMPL; }
        IFACEMETHODIMP ResizeBuffers(UINT, UINT, UINT, DXGI_FORMAT, UINT) override { return E_NOTIMPL; }
        IFACEMETHODIMP ResizeTarget(const DXGI_MODE_DESC*) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetContainingOutput(IDXGIOutput**) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetFrameStatistics(DXGI_FRAME_STATISTICS*) override { return E_NOTIMPL; }
        IFACEMETHODIMP GetLastPresentCount(UINT*) override { return E_NOTIMPL; }
    };

    // Creates composition swap chains with a requested alpha mode.
    class CompositionSwapChainSource
    {
    public:
        Microsoft::WRL::ComPtr<IDXGISwapChain1> Create(DXGI_ALPHA_MODE alphaMode)
        {
            Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain;
            LogThrow_IfFailed(TryCreate(alphaMode, &swapChain));
            return swapChain;
        }

        // A hardware D3D device is an environment precondition: when the machine has none the test is skipped, not failed.
        // Returns false (after logging Skipped) in that case; any other device creation failure fails the test.
        bool HasDeviceOrSkip()
        {
            if (m_d3dDevice == nullptr)
            {
                const HRESULT hr = D3D11CreateDevice(
                    nullptr,
                    D3D_DRIVER_TYPE_HARDWARE,
                    nullptr,
                    D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                    nullptr,
                    0,
                    D3D11_SDK_VERSION,
                    &m_d3dDevice,
                    nullptr,
                    nullptr);
                if (hr == DXGI_ERROR_UNSUPPORTED || hr == DXGI_ERROR_NOT_FOUND || hr == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE)
                {
                    LOG_OUTPUT(L"No hardware D3D11 device on this machine (0x%08x); skipping.", hr);
                    WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
                    return false;
                }
                LogThrow_IfFailed(hr);
            }
            return true;
        }

        HRESULT TryCreate(DXGI_ALPHA_MODE alphaMode, IDXGISwapChain1** swapChain)
        {
            if (!m_d3dDevice)
            {
                return E_UNEXPECTED;
            }

            Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
            Microsoft::WRL::ComPtr<IDXGIAdapter> dxgiAdapter;
            Microsoft::WRL::ComPtr<IDXGIFactory2> dxgiFactory;
            LogThrow_IfFailed(m_d3dDevice.As(&dxgiDevice));
            LogThrow_IfFailed(dxgiDevice->GetAdapter(&dxgiAdapter));
            LogThrow_IfFailed(dxgiAdapter->GetParent(IID_PPV_ARGS(&dxgiFactory)));

            DXGI_SWAP_CHAIN_DESC1 desc = {};
            desc.Width = 200;
            desc.Height = 200;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 2;
            desc.Scaling = DXGI_SCALING_STRETCH;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            desc.AlphaMode = alphaMode;

            return dxgiFactory->CreateSwapChainForComposition(m_d3dDevice.Get(), &desc, nullptr, swapChain);
        }

    private:
        Microsoft::WRL::ComPtr<ID3D11Device> m_d3dDevice;
    };

    // The panel under test and its native interface. Both hold XAML references: release them on the UI thread.
    struct Scene
    {
        xaml_controls::SwapChainBackgroundPanel^ panel;
        Microsoft::WRL::ComPtr<ISwapChainBackgroundPanelNative> native;
        xaml_controls::Page^ page;

        void Release()
        {
            native.Reset();
            panel = nullptr;
            page = nullptr;
        }
    };

    // Runs action on the UI thread and returns the HRESULT of the WinRT exception it throws, or S_OK.
    template <typename TAction>
    HRESULT RunOnUIThreadCapturingHResult(TAction action)
    {
        HRESULT hr = S_OK;
        RunOnUIThread([&]()
        {
            try
            {
                action();
            }
            catch (Platform::Exception^ ex)
            {
                hr = ex->HResult;
            }
        });
        return hr;
    }

    void CreatePanel(Scene& scene)
    {
        RunOnUIThread([&]()
        {
            scene.panel = ref new xaml_controls::SwapChainBackgroundPanel();
            LogThrow_IfFailed(reinterpret_cast<IUnknown*>(scene.panel)->QueryInterface(IID_PPV_ARGS(&scene.native)));
        });
    }

    HRESULT SetSwapChain(const Scene& scene, IDXGISwapChain* swapChain)
    {
        HRESULT hr = E_PENDING;
        RunOnUIThread([&]()
        {
            hr = scene.native->SetSwapChain(swapChain);
        });
        LOG_OUTPUT(L"SetSwapChain(%p) returned 0x%08x", swapChain, hr);
        return hr;
    }

    // The number of references the swap chain currently has.
    ULONG ReferenceCount(IUnknown* object)
    {
        object->AddRef();
        return object->Release();
    }
}

bool SwapChainBackgroundPanelTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool SwapChainBackgroundPanelTests::ClassCleanup()
{
    return true;
}

bool SwapChainBackgroundPanelTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool SwapChainBackgroundPanelTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void SwapChainBackgroundPanelTests::SetSwapChainAttachesReplacesAndClearsSwapChain()
{
    TestCleanupWrapper cleanup;

    Scene scene;
    CompositionSwapChainSource source;
    if (!source.HasDeviceOrSkip())
    {
        return;
    }
    auto releaseObjects = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { scene.Release(); });
    });
    CreatePanel(scene);

    auto unspecifiedAlpha = source.Create(DXGI_ALPHA_MODE_UNSPECIFIED);
    auto ignoreAlpha = source.Create(DXGI_ALPHA_MODE_IGNORE);
    const ULONG unspecifiedBaseline = ReferenceCount(unspecifiedAlpha.Get());
    const ULONG ignoreBaseline = ReferenceCount(ignoreAlpha.Get());

    LOG_OUTPUT(L"Clearing a panel that has no swap chain succeeds.");
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, nullptr));

    LOG_OUTPUT(L"A swap chain with unspecified alpha is accepted and held by the panel.");
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, unspecifiedAlpha.Get()));
    VERIFY_ARE_EQUAL(unspecifiedBaseline + 1, ReferenceCount(unspecifiedAlpha.Get()));

    LOG_OUTPUT(L"Setting the same swap chain again does not take a second reference.");
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, unspecifiedAlpha.Get()));
    VERIFY_ARE_EQUAL(unspecifiedBaseline + 1, ReferenceCount(unspecifiedAlpha.Get()));

    LOG_OUTPUT(L"A swap chain with ignore alpha replaces the first one, which is released.");
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, ignoreAlpha.Get()));
    VERIFY_ARE_EQUAL(unspecifiedBaseline, ReferenceCount(unspecifiedAlpha.Get()));
    VERIFY_ARE_EQUAL(ignoreBaseline + 1, ReferenceCount(ignoreAlpha.Get()));

    LOG_OUTPUT(L"Passing null removes and releases the swap chain.");
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, nullptr));
    VERIFY_ARE_EQUAL(ignoreBaseline, ReferenceCount(ignoreAlpha.Get()));
    VERIFY_ARE_EQUAL(unspecifiedBaseline, ReferenceCount(unspecifiedAlpha.Get()));

    LOG_OUTPUT(L"A swap chain can be attached again after it was cleared.");
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, unspecifiedAlpha.Get()));
    VERIFY_ARE_EQUAL(unspecifiedBaseline + 1, ReferenceCount(unspecifiedAlpha.Get()));
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, nullptr));
    VERIFY_ARE_EQUAL(unspecifiedBaseline, ReferenceCount(unspecifiedAlpha.Get()));
}

void SwapChainBackgroundPanelTests::SetSwapChainRejectsUnsupportedSwapChains()
{
    TestCleanupWrapper cleanup;

    Scene scene;
    CompositionSwapChainSource source;
    if (!source.HasDeviceOrSkip())
    {
        return;
    }
    auto releaseObjects = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { scene.Release(); });
    });
    CreatePanel(scene);

    auto premultipliedAlpha = source.Create(DXGI_ALPHA_MODE_PREMULTIPLIED);
    // The product rejects every alpha mode other than unspecified/ignore (SwapChainBackgroundPanel_Partial.cpp), but only
    // premultiplied alpha is asserted here: DXGI refuses to create a straight-alpha composition swap chain, so the
    // straight-alpha case cannot reach the product.
    Microsoft::WRL::ComPtr<IDXGISwapChain1> straightAlpha;
    const HRESULT straightAlphaCreation = source.TryCreate(DXGI_ALPHA_MODE_STRAIGHT, &straightAlpha);
    LOG_OUTPUT(L"Creating a straight-alpha composition swap chain returned 0x%08x.", straightAlphaCreation);
    auto ignoreAlpha = source.Create(DXGI_ALPHA_MODE_IGNORE);
    auto legacy = Microsoft::WRL::Make<LegacySwapChain>();
    const ULONG premultipliedBaseline = ReferenceCount(premultipliedAlpha.Get());
    const ULONG ignoreBaseline = ReferenceCount(ignoreAlpha.Get());
    const ULONG legacyBaseline = ReferenceCount(legacy.Get());
    if (SUCCEEDED(straightAlphaCreation))
    {
        // Created on this machine after all: the product must reject it like premultiplied alpha.
        const ULONG straightBaseline = ReferenceCount(straightAlpha.Get());
        VERIFY_ARE_EQUAL(E_FAIL, SetSwapChain(scene, straightAlpha.Get()));
        VERIFY_ARE_EQUAL(straightBaseline, ReferenceCount(straightAlpha.Get()));
    }

    LOG_OUTPUT(L"Swap chains with premultiplied alpha or without IDXGISwapChain1 are rejected and not retained.");
    VERIFY_ARE_EQUAL(E_FAIL, SetSwapChain(scene, premultipliedAlpha.Get()));
    VERIFY_ARE_EQUAL(premultipliedBaseline, ReferenceCount(premultipliedAlpha.Get()));
    VERIFY_ARE_EQUAL(E_FAIL, SetSwapChain(scene, legacy.Get()));
    VERIFY_ARE_EQUAL(legacyBaseline, ReferenceCount(legacy.Get()));

    LOG_OUTPUT(L"Rejected swap chains neither replace nor clear the current swap chain.");
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, ignoreAlpha.Get()));
    VERIFY_ARE_EQUAL(ignoreBaseline + 1, ReferenceCount(ignoreAlpha.Get()));
    VERIFY_ARE_EQUAL(E_FAIL, SetSwapChain(scene, premultipliedAlpha.Get()));
    VERIFY_ARE_EQUAL(E_FAIL, SetSwapChain(scene, legacy.Get()));
    VERIFY_ARE_EQUAL(ignoreBaseline + 1, ReferenceCount(ignoreAlpha.Get()));
    VERIFY_ARE_EQUAL(premultipliedBaseline, ReferenceCount(premultipliedAlpha.Get()));
    VERIFY_ARE_EQUAL(legacyBaseline, ReferenceCount(legacy.Get()));

    LOG_OUTPUT(L"The panel keeps accepting valid swap chains, and null still clears it.");
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, nullptr));
    VERIFY_ARE_EQUAL(ignoreBaseline, ReferenceCount(ignoreAlpha.Get()));
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, ignoreAlpha.Get()));
    VERIFY_ARE_EQUAL(ignoreBaseline + 1, ReferenceCount(ignoreAlpha.Get()));
}

void SwapChainBackgroundPanelTests::SetSwapChainOffUIThreadFails()
{
    TestCleanupWrapper cleanup;

    Scene scene;
    CompositionSwapChainSource source;
    if (!source.HasDeviceOrSkip())
    {
        return;
    }
    auto releaseObjects = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { scene.Release(); });
    });
    CreatePanel(scene);

    auto swapChain = source.Create(DXGI_ALPHA_MODE_IGNORE);
    const ULONG baseline = ReferenceCount(swapChain.Get());
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, swapChain.Get()));
    VERIFY_ARE_EQUAL(baseline + 1, ReferenceCount(swapChain.Get()));

    // The work item owns everything it touches, so a late worker never references destroyed stack state.
    // The worker drops its reference to the panel before it signals. It is never the last reference: the scene keeps the
    // panel alive until it is released on the UI thread (only a late worker after a timed-out wait could drop the last one).
    struct OffThreadResult
    {
        Microsoft::WRL::ComPtr<ISwapChainBackgroundPanelNative> native;
        HRESULT callResult = E_PENDING;
    };
    auto result = std::make_shared<OffThreadResult>();
    auto completed = std::make_shared<Event>();
    result->native = scene.native;
    auto workItem = ref new ::Windows::System::Threading::WorkItemHandler([result, completed](::Windows::Foundation::IAsyncAction^)
    {
        // Clearing the swap chain from another thread must be refused.
        result->callResult = result->native->SetSwapChain(nullptr);
        result->native.Reset();
        completed->Set();
    });
    ::Windows::System::Threading::ThreadPool::RunAsync(workItem);
    completed->WaitForDefault();
    VERIFY_IS_NULL(result->native.Get());

    LOG_OUTPUT(L"Off-thread SetSwapChain(nullptr) returned 0x%08x", result->callResult);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, result->callResult);

    LOG_OUTPUT(L"The refused call left the swap chain attached; the same call on the UI thread clears it.");
    VERIFY_ARE_EQUAL(baseline + 1, ReferenceCount(swapChain.Get()));
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, nullptr));
    VERIFY_ARE_EQUAL(baseline, ReferenceCount(swapChain.Get()));
}

void SwapChainBackgroundPanelTests::AcceptsPageWithoutParentAsParent()
{
    TestCleanupWrapper cleanup;

    Scene scene;
    CompositionSwapChainSource source;
    if (!source.HasDeviceOrSkip())
    {
        return;
    }
    xaml_controls::Page^ secondPage;
    auto releaseObjects = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            scene.Release();
            secondPage = nullptr;
        });
    });
    CreatePanel(scene);

    LOG_OUTPUT(L"A Page that has no parent accepts the panel as its content.");
    RunOnUIThread([&]()
    {
        scene.page = ref new xaml_controls::Page();
        secondPage = ref new xaml_controls::Page();
    });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadCapturingHResult([&]() { scene.page->Content = scene.panel; }));

    bool panelIsPageContent = false;
    RunOnUIThread([&]()
    {
        panelIsPageContent = Common::ControlHelper::AreSameObject(scene.page->Content, scene.panel);
    });
    VERIFY_IS_TRUE(panelIsPageContent);

    LOG_OUTPUT(L"The panel keeps working as the content of the Page.");
    auto swapChain = source.Create(DXGI_ALPHA_MODE_IGNORE);
    const ULONG baseline = ReferenceCount(swapChain.Get());
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, swapChain.Get()));
    VERIFY_ARE_EQUAL(baseline + 1, ReferenceCount(swapChain.Get()));

    LOG_OUTPUT(L"Removing the panel from the Page and adding it to another Page succeeds.");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadCapturingHResult([&]() { scene.page->Content = nullptr; }));
    bool pageIsEmpty = false;
    RunOnUIThread([&]() { pageIsEmpty = (scene.page->Content == nullptr); });
    VERIFY_IS_TRUE(pageIsEmpty);
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadCapturingHResult([&]() { secondPage->Content = scene.panel; }));
    RunOnUIThread([&]()
    {
        panelIsPageContent = Common::ControlHelper::AreSameObject(secondPage->Content, scene.panel);
    });
    VERIFY_IS_TRUE(panelIsPageContent);

    LOG_OUTPUT(L"Moving the panel between pages does not change its swap chain.");
    VERIFY_ARE_EQUAL(baseline + 1, ReferenceCount(swapChain.Get()));
    VERIFY_ARE_EQUAL(S_OK, SetSwapChain(scene, nullptr));
    VERIFY_ARE_EQUAL(baseline, ReferenceCount(swapChain.Get()));
}

void SwapChainBackgroundPanelTests::RejectsNonPageParents()
{
    TestCleanupWrapper cleanup;

    Scene scene;
    xaml_controls::StackPanel^ stackPanel;
    xaml_controls::Border^ border;
    xaml_controls::Border^ pageHost;
    xaml_controls::Page^ nestedPage;
    xaml_controls::Page^ rootPage;
    xaml_controls::Grid^ root;
    auto releaseObjects = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            scene.Release();
            stackPanel = nullptr;
            border = nullptr;
            pageHost = nullptr;
            nestedPage = nullptr;
            rootPage = nullptr;
            root = nullptr;
        });
    });

    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(::Windows::Foundation::Size(400, 400), 1.0f);
    CreatePanel(scene);
    RunOnUIThread([&]()
    {
        stackPanel = ref new xaml_controls::StackPanel();
        border = ref new xaml_controls::Border();
        pageHost = ref new xaml_controls::Border();
        nestedPage = ref new xaml_controls::Page();
        rootPage = ref new xaml_controls::Page();
        pageHost->Child = nestedPage;
        root = ref new xaml_controls::Grid();
        root->Children->Append(stackPanel);
        root->Children->Append(border);
        root->Children->Append(pageHost);
        TestServices::WindowHelper->WindowContent = root;
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"A panel cannot be the child of another panel.");
    VERIFY_ARE_EQUAL(E_FAIL, RunOnUIThreadCapturingHResult([&]() { stackPanel->Children->Append(scene.panel); }));
    unsigned int stackPanelChildCount = 1;
    RunOnUIThread([&]() { stackPanelChildCount = stackPanel->Children->Size; });
    VERIFY_ARE_EQUAL(0u, stackPanelChildCount);

    LOG_OUTPUT(L"A panel cannot be the child of a Border.");
    VERIFY_ARE_EQUAL(E_FAIL, RunOnUIThreadCapturingHResult([&]() { border->Child = scene.panel; }));
    bool borderHasChild = true;
    RunOnUIThread([&]() { borderHasChild = (border->Child != nullptr); });
    VERIFY_IS_FALSE(borderHasChild);

    LOG_OUTPUT(L"A panel cannot be the content of a Page that is itself a child of another element.");
    VERIFY_ARE_EQUAL(E_FAIL, RunOnUIThreadCapturingHResult([&]() { nestedPage->Content = scene.panel; }));
    bool nestedPageHasContent = true;
    RunOnUIThread([&]() { nestedPageHasContent = (nestedPage->Content != nullptr); });
    VERIFY_IS_FALSE(nestedPageHasContent);

    LOG_OUTPUT(L"The rejections left the panel usable: a Page without a parent accepts it.");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadCapturingHResult([&]() { rootPage->Content = scene.panel; }));
    bool panelIsPageContent = false;
    RunOnUIThread([&]() { panelIsPageContent = Common::ControlHelper::AreSameObject(rootPage->Content, scene.panel); });
    VERIFY_IS_TRUE(panelIsPageContent);
}

void SwapChainBackgroundPanelTests::PageWithLayoutPropertiesRejectsSwapChainBackgroundPanelChild()
{
    TestCleanupWrapper cleanup;

    Scene scene;
    auto releaseObjects = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { scene.Release(); });
    });

    CreatePanel(scene);
    RunOnUIThread([&]()
    {
        scene.page = ref new xaml_controls::Page();
        scene.page->Margin = xaml::Thickness({10, 10, 10, 10});
    });

    LOG_OUTPUT(L"A Page with a Margin set cannot host a SwapChainBackgroundPanel; the unsupported property is reset.");
    VERIFY_ARE_EQUAL(E_FAIL, RunOnUIThreadCapturingHResult([&]() { scene.page->Content = scene.panel; }));
    bool pageHasContent = true;
    xaml::Thickness marginAfterRejection = { 1, 1, 1, 1 };
    RunOnUIThread([&]()
    {
        pageHasContent = (scene.page->Content != nullptr);
        marginAfterRejection = scene.page->Margin;
    });
    VERIFY_IS_FALSE(pageHasContent);
    VERIFY_ARE_EQUAL(0.0, marginAfterRejection.Left);
    VERIFY_ARE_EQUAL(0.0, marginAfterRejection.Top);
    VERIFY_ARE_EQUAL(0.0, marginAfterRejection.Right);
    VERIFY_ARE_EQUAL(0.0, marginAfterRejection.Bottom);

    LOG_OUTPUT(L"With the property reset the panel is accepted.");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadCapturingHResult([&]() { scene.page->Content = scene.panel; }));

    LOG_OUTPUT(L"With the panel as its content the Page rejects the layout properties again.");
    VERIFY_ARE_EQUAL(E_FAIL, RunOnUIThreadCapturingHResult([&]() { scene.page->Margin = xaml::Thickness({5, 5, 5, 5}); }));
    VERIFY_ARE_EQUAL(E_FAIL, RunOnUIThreadCapturingHResult([&]() { scene.page->Opacity = 0.5; }));
    VERIFY_ARE_EQUAL(E_FAIL, RunOnUIThreadCapturingHResult([&]() { scene.page->Width = 100; }));

    double opacityAfterRejection = 0.0;
    RunOnUIThread([&]() { opacityAfterRejection = scene.page->Opacity; });
    VERIFY_ARE_EQUAL(1.0, opacityAfterRejection);

    LOG_OUTPUT(L"Properties the panel supports on its Page are still accepted.");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadCapturingHResult([&]() { scene.page->Padding = xaml::Thickness({3, 3, 3, 3}); }));
}

} } } } } }
