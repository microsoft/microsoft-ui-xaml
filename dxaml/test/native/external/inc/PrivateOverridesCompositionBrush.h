// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <vector>
#include <algorithm>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <wrl/wrappers/corewrappers.h>
#include <wil/result.h>

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>
#include <microsoft.ui.xaml.private.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common {

// Outer object composed over XamlCompositionBrushBase that implements the private overrides. Its OnElementConnected
// records the element it is called with and returns the HRESULT chosen by the test (S_OK by default). Create it with
// Microsoft::WRL::MakeAndInitialize, then QueryInterface it for ABI::Microsoft::UI::Xaml::Media::IBrush. Use it on the
// UI thread only.
class PrivateOverridesCompositionBrush : public ::Microsoft::WRL::RuntimeClass<
    ::Microsoft::WRL::RuntimeClassFlags<::Microsoft::WRL::RuntimeClassType::WinRtClassicComMix | ::Microsoft::WRL::RuntimeClassType::InhibitWeakReference>,
    ::ABI::Microsoft::UI::Xaml::Media::IXamlCompositionBrushBaseOverridesPrivate,
    ::Microsoft::WRL::ComposableBase<::ABI::Microsoft::UI::Xaml::Media::IXamlCompositionBrushBaseFactory>>
{
    InspectableClass(L"Microsoft.UI.Xaml.Tests.Common.PrivateOverridesCompositionBrush", BaseTrust);

public:
    HRESULT RuntimeClassInitialize()
    {
        ::Microsoft::WRL::ComPtr<::ABI::Microsoft::UI::Xaml::Media::IXamlCompositionBrushBaseFactory> factory;
        RETURN_IF_FAILED(::RoGetActivationFactory(
            ::Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Media.XamlCompositionBrushBase").Get(),
            IID_PPV_ARGS(&factory)));

        ::Microsoft::WRL::ComPtr<IInspectable> inner;
        ::Microsoft::WRL::ComPtr<::ABI::Microsoft::UI::Xaml::Media::IXamlCompositionBrushBase> instance;
        RETURN_IF_FAILED(factory->CreateInstance(
            static_cast<::ABI::Microsoft::UI::Xaml::Media::IXamlCompositionBrushBaseOverridesPrivate*>(this),
            &inner,
            &instance));
        RETURN_IF_FAILED(SetComposableBasePointers(inner.Get(), factory.Get()));
        return S_OK;
    }

    IFACEMETHOD(OnElementConnected)(::ABI::Microsoft::UI::Xaml::IDependencyObject* element) override
    {
        // Only the identity pointer is recorded (compared by value): holding the element would create a cycle
        // through its Background.
        ::Microsoft::WRL::ComPtr<IUnknown> identity;
        if (element != nullptr)
        {
            element->QueryInterface(IID_PPV_ARGS(&identity));
        }
        m_connectedElements.push_back(identity.Get());
        return m_result;
    }

    void SetResult(HRESULT result) { m_result = result; }
    const std::vector<IUnknown*>& ConnectedElements() const { return m_connectedElements; }

    // How many times OnElementConnected was called with element (compared by object identity).
    int ConnectedCount(Platform::Object^ element) const
    {
        ::Microsoft::WRL::ComPtr<IUnknown> identity;
        reinterpret_cast<IUnknown*>(element)->QueryInterface(IID_PPV_ARGS(&identity));
        return static_cast<int>(std::count(m_connectedElements.begin(), m_connectedElements.end(), identity.Get()));
    }

private:
    HRESULT m_result = S_OK;
    std::vector<IUnknown*> m_connectedElements;
};

} } } } }
