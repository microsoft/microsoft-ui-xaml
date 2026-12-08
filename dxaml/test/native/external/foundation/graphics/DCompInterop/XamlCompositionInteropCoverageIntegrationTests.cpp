// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlCompositionInteropCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <collection.h>
#include <algorithm>
#include <wrl/wrappers/corewrappers.h>

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>
#include <microsoft.ui.xaml.private.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Hosting;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

// XamlCompositionBrushBase subclass whose overrides call the base implementations.
ref class XcInteropBaseCallingBrush sealed : public XamlCompositionBrushBase
{
public:
    XcInteropBaseCallingBrush() {}

internal:
    int ConnectedCount() { return m_connectedCount; }
    int DisconnectedCount() { return m_disconnectedCount; }
    ::Microsoft::UI::Composition::CompositionBrush^ GetBrush() { return this->CompositionBrush; }
    void SetBrush(::Microsoft::UI::Composition::CompositionBrush^ brush) { this->CompositionBrush = brush; }

protected:
    void OnConnected() override
    {
        XamlCompositionBrushBase::OnConnected();
        ++m_connectedCount;
    }

    void OnDisconnected() override
    {
        XamlCompositionBrushBase::OnDisconnected();
        ++m_disconnectedCount;
    }

private:
    int m_connectedCount = 0;
    int m_disconnectedCount = 0;
};

// XamlLight subclass that keeps the base GetId/OnConnected/OnDisconnected.
ref class XcInteropDefaultLight sealed : public XamlLight
{
public:
    XcInteropDefaultLight() {}

internal:
    ::Microsoft::UI::Composition::CompositionLight^ GetLight() { return this->CompositionLight; }
    void SetLight(::Microsoft::UI::Composition::CompositionLight^ light) { this->CompositionLight = light; }
};

// XamlLight subclass with an id, used as the control light.
ref class XcInteropIdLight sealed : public XamlLight
{
public:
    XcInteropIdLight(::Microsoft::UI::Composition::SpotLight^ light)
    {
        this->CompositionLight = light;
    }

    Platform::String^ GetId() override
    {
        return L"CoverageLightId";
    }
};

namespace abi_comp = ::ABI::Microsoft::UI::Composition;
namespace abi_media = ::ABI::Microsoft::UI::Xaml::Media;
using ::Microsoft::WRL::ComPtr;

namespace
{
    const wchar_t c_lightId[] = L"CoverageLightId";

    // Not an object comparison: returns the IUnknown identity used as a non-owning key. OnElementConnected records
    // only this pointer (holding the element would create a cycle through its Background), so the recorded keys are
    // compared by pointer value instead of calling QueryInterface on them as ControlHelper::AreSameObject does.
    ComPtr<IUnknown> Identity(IUnknown* object)
    {
        ComPtr<IUnknown> identity;
        if (object != nullptr)
        {
            object->QueryInterface(IID_PPV_ARGS(&identity));
        }
        return identity;
    }

    IUnknown* AsUnknown(Platform::Object^ object)
    {
        return reinterpret_cast<IUnknown*>(object);
    }

    ComPtr<abi_comp::ICompositionBrush> AsAbiCompositionBrush(Platform::Object^ brush)
    {
        ComPtr<abi_comp::ICompositionBrush> abiBrush;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(brush)->QueryInterface(IID_PPV_ARGS(&abiBrush)));
        return abiBrush;
    }

    ::Microsoft::UI::Composition::Compositor^ GetCompositor()
    {
        auto visual = ElementCompositionPreview::GetElementVisual(ref new Canvas());
        return safe_cast<::Microsoft::UI::Composition::ICompositionObject^>(visual)->Compositor;
    }

    Border^ MakeBorder(Brush^ background)
    {
        auto border = ref new Border();
        border->Width = 40;
        border->Height = 40;
        border->Background = background;
        return border;
    }

    // Outer object composed over XamlCompositionBrushBase that implements only the private overrides.
    class XcInteropPrivateOverridesBrush : public ::Microsoft::WRL::RuntimeClass<
        ::Microsoft::WRL::RuntimeClassFlags<::Microsoft::WRL::RuntimeClassType::WinRtClassicComMix | ::Microsoft::WRL::RuntimeClassType::InhibitWeakReference>,
        abi_media::IXamlCompositionBrushBaseOverridesPrivate,
        ::Microsoft::WRL::ComposableBase<abi_media::IXamlCompositionBrushBaseFactory>>
    {
        InspectableClass(L"Microsoft.UI.Xaml.Tests.Foundation.Graphics.XcInteropPrivateOverridesBrush", BaseTrust);

    public:
        HRESULT RuntimeClassInitialize()
        {
            ComPtr<abi_media::IXamlCompositionBrushBaseFactory> factory;
            RETURN_IF_FAILED(::RoGetActivationFactory(
                ::Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Media.XamlCompositionBrushBase").Get(),
                IID_PPV_ARGS(&factory)));

            ComPtr<IInspectable> inner;
            ComPtr<abi_media::IXamlCompositionBrushBase> instance;
            RETURN_IF_FAILED(factory->CreateInstance(
                static_cast<abi_media::IXamlCompositionBrushBaseOverridesPrivate*>(this),
                &inner,
                &instance));
            RETURN_IF_FAILED(SetComposableBasePointers(inner.Get(), factory.Get()));
            return S_OK;
        }

        IFACEMETHOD(OnElementConnected)(::ABI::Microsoft::UI::Xaml::IDependencyObject* element) override
        {
            // Only the identity is recorded; holding the element would create a cycle through its Background.
            m_connectedElements.push_back(Identity(element).Get());
            return S_OK;
        }

        const std::vector<IUnknown*>& ConnectedElements() const { return m_connectedElements; }

    private:
        std::vector<IUnknown*> m_connectedElements;
    };

    class XcInteropFakeAnimationPropertyInfo : public ::Microsoft::WRL::RuntimeClass<
        ::Microsoft::WRL::RuntimeClassFlags<::Microsoft::WRL::WinRtClassicComMix>,
        abi_comp::IAnimationPropertyInfo>
    {
        InspectableClass(L"Microsoft.UI.Xaml.Tests.Foundation.Graphics.XcInteropFakeAnimationPropertyInfo", BaseTrust);

    public:
        IFACEMETHOD(get_AccessMode)(abi_comp::AnimationPropertyAccessMode* value) override
        {
            *value = m_accessMode;
            return S_OK;
        }

        IFACEMETHOD(put_AccessMode)(abi_comp::AnimationPropertyAccessMode value) override
        {
            m_accessMode = value;
            ++m_putCount;
            return S_OK;
        }

        int PutCount() const { return m_putCount; }

    private:
        abi_comp::AnimationPropertyAccessMode m_accessMode{};
        int m_putCount = 0;
    };

    HRESULT CallPopulatePropertyInfo(Platform::Object^ brush, HSTRING propertyName, abi_comp::IAnimationPropertyInfo* info)
    {
        ComPtr<abi_comp::IAnimationObject> animationObject;
        const HRESULT hr = reinterpret_cast<IInspectable*>(brush)->QueryInterface(IID_PPV_ARGS(&animationObject));
        VERIFY_SUCCEEDED(hr);
        if (FAILED(hr))
        {
            return hr;
        }
        return animationObject->PopulatePropertyInfo(propertyName, info);
    }

    void VerifyLightTargets(XamlLight^ light, UIElement^ expectedTarget)
    {
        auto targets = ref new Platform::Collections::Vector<UIElement^>();
        TestServices::WindowHelper->GetElementsTargetedByLight(light, targets);
        if (expectedTarget == nullptr)
        {
            VERIFY_ARE_EQUAL(0u, targets->Size);
        }
        else
        {
            VERIFY_ARE_EQUAL(1u, targets->Size);
            if (targets->Size == 1)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(targets->GetAt(0), expectedTarget));
            }
        }
    }

    bool RemoveLight(UIElement^ owner, XamlLight^ light)
    {
        unsigned int index = 0;
        if (!owner->Lights->IndexOf(light, &index))
        {
            return false;
        }
        owner->Lights->RemoveAt(index);
        return true;
    }
}

bool XamlCompositionInteropCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool XamlCompositionInteropCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool XamlCompositionInteropCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void XamlCompositionInteropCoverageIntegrationTests::VerifyXamlCompositionBrushBaseDefaultOverridesAndPerXamlRootBrushes()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    XcInteropBaseCallingBrush^ brush;
    Border^ border;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { brush = nullptr; border = nullptr; });
    });

    RunOnUIThread([&]()
    {
        brush = ref new XcInteropBaseCallingBrush();
        VERIFY_IS_NULL(brush->GetBrush());
        VERIFY_ARE_EQUAL(0, brush->ConnectedCount());

        border = MakeBorder(brush);
        auto panel = ref new StackPanel();
        panel->Children->Append(border);
        wh->WindowContent = panel;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(brush);

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Entering the live tree connects the brush once.");
        VERIFY_ARE_EQUAL(1, brush->ConnectedCount());
        VERIFY_ARE_EQUAL(0, brush->DisconnectedCount());

        auto compositor = GetCompositor();
        auto perRootColorBrush = compositor->CreateColorBrush();
        auto singletonColorBrush = compositor->CreateColorBrush();
        auto perRootBrush = AsAbiCompositionBrush(perRootColorBrush);

        ComPtr<abi_media::IXamlCompositionBrushBasePrivates> privates;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(brush)->QueryInterface(IID_PPV_ARGS(&privates)));
        auto xamlRoot = border->XamlRoot;
        VERIFY_IS_NOT_NULL(xamlRoot);
        if (!privates || !perRootBrush || xamlRoot == nullptr || xamlRoot->Content == nullptr)
        {
            VERIFY_FAIL(L"Missing private interface, composition brush or XamlRoot content.");
            return;
        }
        auto root = reinterpret_cast<IInspectable*>(xamlRoot);
        ComPtr<abi_comp::ICompositionBrush> result;

        LOG_OUTPUT(L"Empty map: Get returns null and Clear is a no-op.");
        VERIFY_SUCCEEDED(privates->GetBrushForXamlRoot(root, &result));
        VERIFY_IS_NULL(result.Get());
        VERIFY_SUCCEEDED(privates->ClearBrushForXamlRoot(root, perRootBrush.Get()));
        VERIFY_SUCCEEDED(privates->ClearCompositionBrushMap());
        VERIFY_SUCCEEDED(privates->GetBrushForXamlRoot(root, &result));
        VERIFY_IS_NULL(result.Get());

        LOG_OUTPUT(L"Set then Get returns the brush for that XamlRoot without changing CompositionBrush.");
        VERIFY_SUCCEEDED(privates->SetBrushForXamlRoot(root, perRootBrush.Get()));
        VERIFY_SUCCEEDED(privates->GetBrushForXamlRoot(root, &result));
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(result.Get(), perRootBrush.Get()));
        VERIFY_IS_NULL(brush->GetBrush());

        LOG_OUTPUT(L"ClearBrushForXamlRoot removes the brush.");
        VERIFY_SUCCEEDED(privates->ClearBrushForXamlRoot(root, perRootBrush.Get()));
        VERIFY_SUCCEEDED(privates->GetBrushForXamlRoot(root, &result));
        VERIFY_IS_NULL(result.Get());

        LOG_OUTPUT(L"ClearCompositionBrushMap removes the brush.");
        VERIFY_SUCCEEDED(privates->SetBrushForXamlRoot(root, perRootBrush.Get()));
        VERIFY_SUCCEEDED(privates->ClearCompositionBrushMap());
        VERIFY_SUCCEEDED(privates->GetBrushForXamlRoot(root, &result));
        VERIFY_IS_NULL(result.Get());

        LOG_OUTPUT(L"Null and non-XamlRoot arguments are rejected without changing the map.");
        {
            DisableErrorReportingScopeGuard disableErrors;
            auto notARoot = reinterpret_cast<IInspectable*>(border);
            VERIFY_ARE_EQUAL(E_INVALIDARG, privates->SetBrushForXamlRoot(nullptr, perRootBrush.Get()));
            VERIFY_ARE_EQUAL(E_INVALIDARG, privates->SetBrushForXamlRoot(root, nullptr));
            VERIFY_ARE_EQUAL(E_NOINTERFACE, privates->SetBrushForXamlRoot(notARoot, perRootBrush.Get()));
            VERIFY_ARE_EQUAL(E_INVALIDARG, privates->GetBrushForXamlRoot(nullptr, &result));
            VERIFY_ARE_EQUAL(E_INVALIDARG, privates->GetBrushForXamlRoot(root, nullptr));
            VERIFY_ARE_EQUAL(E_NOINTERFACE, privates->GetBrushForXamlRoot(notARoot, &result));
            VERIFY_ARE_EQUAL(E_INVALIDARG, privates->ClearBrushForXamlRoot(nullptr, perRootBrush.Get()));
            VERIFY_ARE_EQUAL(E_INVALIDARG, privates->ClearBrushForXamlRoot(root, nullptr));
            VERIFY_ARE_EQUAL(E_NOINTERFACE, privates->ClearBrushForXamlRoot(notARoot, perRootBrush.Get()));
        }
        VERIFY_SUCCEEDED(privates->GetBrushForXamlRoot(root, &result));
        VERIFY_IS_NULL(result.Get());

        LOG_OUTPUT(L"CompositionBrush round-trips and is independent of the per-XamlRoot map.");
        brush->SetBrush(singletonColorBrush);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(brush->GetBrush(), singletonColorBrush));
        VERIFY_SUCCEEDED(privates->GetBrushForXamlRoot(root, &result));
        VERIFY_IS_NULL(result.Get());
        brush->SetBrush(nullptr);
        VERIFY_IS_NULL(brush->GetBrush());
    });

    RunOnUIThread([&]()
    {
        wh->WindowContent = ref new Grid();
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Leaving the live tree disconnects the brush once.");
        VERIFY_ARE_EQUAL(1, brush->ConnectedCount());
        VERIFY_ARE_EQUAL(1, brush->DisconnectedCount());
    });
}

void XamlCompositionInteropCoverageIntegrationTests::VerifyXamlCompositionBrushBasePrivateElementConnected()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    ComPtr<XcInteropPrivateOverridesBrush> outer;
    Border^ first;
    Border^ second;
    StackPanel^ panel;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { first = second = nullptr; panel = nullptr; outer.Reset(); });
    });

    RunOnUIThread([&]()
    {
        VERIFY_SUCCEEDED(::Microsoft::WRL::MakeAndInitialize<XcInteropPrivateOverridesBrush>(&outer));
        ComPtr<abi_media::IBrush> abiBrush;
        if (outer)
        {
            VERIFY_SUCCEEDED(outer.As(&abiBrush));
        }
        if (!abiBrush)
        {
            outer.Reset();
            return;
        }
        auto brush = reinterpret_cast<Brush^>(abiBrush.Get());
        first = MakeBorder(brush);
        second = MakeBorder(brush);
        panel = ref new StackPanel();
        panel->Children->Append(first);
        panel->Children->Append(second);
        wh->WindowContent = panel;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(outer.Get());
    VERIFY_IS_NOT_NULL(panel);

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Both parents were reported once.");
        const auto& connected = outer->ConnectedElements();
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(connected.size()));
        VERIFY_ARE_EQUAL(1, static_cast<int>(std::count(connected.begin(), connected.end(), Identity(AsUnknown(first)).Get())));
        VERIFY_ARE_EQUAL(1, static_cast<int>(std::count(connected.begin(), connected.end(), Identity(AsUnknown(second)).Get())));
    });

    RunOnUIThread([&]() { panel->Children->RemoveAt(1); });
    wh->WaitForIdle();
    RunOnUIThread([&]() { panel->Children->Append(second); });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Re-adding a parent while the brush stayed connected is not reported again.");
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(outer->ConnectedElements().size()));
    });

    RunOnUIThread([&]() { panel->Children->Clear(); });
    wh->WaitForIdle();
    RunOnUIThread([&]() { panel->Children->Append(first); });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"After the brush was disconnected, a parent is reported again.");
        const auto& connected = outer->ConnectedElements();
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(connected.size()));
        if (connected.size() == 3)
        {
            VERIFY_IS_TRUE(connected[2] == Identity(AsUnknown(first)).Get());
        }
    });
}

void XamlCompositionInteropCoverageIntegrationTests::VerifyXamlLightBaseImplementations()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    Canvas^ root;
    Canvas^ target;
    XamlLight^ plainLight;
    XcInteropDefaultLight^ defaultLight;
    XcInteropIdLight^ idLight;
    ::Microsoft::UI::Composition::SpotLight^ defaultSpotLight;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            root = target = nullptr;
            plainLight = nullptr;
            defaultLight = nullptr;
            idLight = nullptr;
            defaultSpotLight = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        auto compositor = GetCompositor();
        root = ref new Canvas();
        target = ref new Canvas();
        target->Width = 25;
        target->Height = 25;
        target->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
        XamlLight::AddTargetElement(ref new Platform::String(c_lightId), target);
        root->Children->Append(target);

        plainLight = ref new XamlLight();

        defaultLight = ref new XcInteropDefaultLight();
        LOG_OUTPUT(L"CompositionLight is null until set.");
        VERIFY_IS_NULL(defaultLight->GetLight());
        defaultSpotLight = compositor->CreateSpotLight();
        defaultLight->SetLight(defaultSpotLight);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(defaultLight->GetLight(), defaultSpotLight));

        idLight = ref new XcInteropIdLight(compositor->CreateSpotLight());

        root->Lights->Append(plainLight);
        root->Lights->Append(defaultLight);
        root->Lights->Append(idLight);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(idLight);

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Only the light with a matching id targets the element.");
        VERIFY_ARE_EQUAL(3u, root->Lights->Size);
        VerifyLightTargets(idLight, target);
        VerifyLightTargets(defaultLight, nullptr);
        VerifyLightTargets(plainLight, nullptr);

        auto lights = ref new Platform::Collections::Vector<XamlLight^>();
        wh->GetLightsTargetingElement(target, lights);
        VERIFY_ARE_EQUAL(1u, lights->Size);
        if (lights->Size == 1)
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(lights->GetAt(0), idLight));
        }
    });

    bool removed = false;
    RunOnUIThread([&]()
    {
        removed = RemoveLight(root, plainLight) && RemoveLight(root, defaultLight);
    });
    wh->WaitForIdle();
    VERIFY_IS_TRUE(removed);

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(1u, root->Lights->Size);
        VerifyLightTargets(idLight, target);
    });

    LOG_OUTPUT(L"Re-adding the light without an id still targets nothing.");
    RunOnUIThread([&]() { root->Lights->Append(defaultLight); });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(2u, root->Lights->Size);
        VerifyLightTargets(defaultLight, nullptr);
        VerifyLightTargets(idLight, target);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(defaultLight->GetLight(), defaultSpotLight));
    });

    LOG_OUTPUT(L"Replacing the window content while the lights are attached.");
    RunOnUIThread([&]() { wh->WindowContent = ref new Grid(); });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(2u, root->Lights->Size);
        VerifyLightTargets(idLight, nullptr);
        VerifyLightTargets(defaultLight, nullptr);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(defaultLight->GetLight(), defaultSpotLight));
    });
}

void XamlCompositionInteropCoverageIntegrationTests::VerifyBrushAnimationObjectPopulatePropertyInfo()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([&]()
    {
        DisableErrorReportingScopeGuard disableErrors;
        auto info = ::Microsoft::WRL::Make<XcInteropFakeAnimationPropertyInfo>();
        ::Microsoft::WRL::Wrappers::HStringReference opacity(L"Opacity");

        LOG_OUTPUT(L"Built-in brush: not implemented for valid arguments, invalid argument for a null name or info.");
        auto builtIn = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
        VERIFY_ARE_EQUAL(E_NOTIMPL, CallPopulatePropertyInfo(builtIn, opacity.Get(), info.Get()));
        VERIFY_ARE_EQUAL(E_INVALIDARG, CallPopulatePropertyInfo(builtIn, nullptr, info.Get()));
        VERIFY_ARE_EQUAL(E_INVALIDARG, CallPopulatePropertyInfo(builtIn, opacity.Get(), nullptr));

        LOG_OUTPUT(L"Built-in brush with Transform in use: access denied until Transform is cleared.");
        auto transformed = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
        transformed->Transform = ref new TranslateTransform();
        VERIFY_ARE_EQUAL(E_ACCESSDENIED, CallPopulatePropertyInfo(transformed, opacity.Get(), info.Get()));
        transformed->ClearValue(Brush::TransformProperty);
        VERIFY_ARE_EQUAL(E_NOTIMPL, CallPopulatePropertyInfo(transformed, opacity.Get(), info.Get()));

        LOG_OUTPUT(L"No call populated the property info.");
        VERIFY_ARE_EQUAL(0, info->PutCount());
    });
}

} } } } } }
