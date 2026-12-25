// WARNING: Please don't edit this file...

#pragma once
#ifdef WINRT_IMPORT_MODULE
#include "winrt/base_macros.h"
import winrt.Microsoft.UI.Xaml.Markup;
import winrt.StaticLibInRuntimeComponent;
#else // WINRT_IMPORT_MODULE
#include "winrt/Microsoft.UI.Xaml.Markup.h"
#include "winrt/StaticLibInRuntimeComponent.h"
#endif // WINRT_IMPORT_MODULE
namespace winrt::StaticLibInRuntimeComponent::implementation
{
    template <typename D, typename... I>
    struct WINRT_IMPL_EMPTY_BASES XamlMetaDataProvider_base : implements<D, StaticLibInRuntimeComponent::XamlMetaDataProvider, I...>
    {
        using base_type = XamlMetaDataProvider_base;
        using class_type = StaticLibInRuntimeComponent::XamlMetaDataProvider;
        using implements_type = typename XamlMetaDataProvider_base::implements_type;
        using implements_type::implements_type;
        
        hstring GetRuntimeClassName() const override
        {
            return L"StaticLibInRuntimeComponent.XamlMetaDataProvider";
        }
    };
}
namespace winrt::StaticLibInRuntimeComponent::factory_implementation
{
    template <typename D, typename T, typename... I>
    struct WINRT_IMPL_EMPTY_BASES XamlMetaDataProviderT : implements<D, winrt::Windows::Foundation::IActivationFactory, I...>
    {
        using instance_type = StaticLibInRuntimeComponent::XamlMetaDataProvider;

        hstring GetRuntimeClassName() const
        {
            return L"StaticLibInRuntimeComponent.XamlMetaDataProvider";
        }
        auto ActivateInstance() const
        {
            return make<T>();
        }
    };
}

#if defined(WINRT_FORCE_INCLUDE_XAMLMETADATAPROVIDER_XAML_G_H) || __has_include("XamlMetaDataProvider.xaml.g.h")

#include "XamlMetaDataProvider.xaml.g.h"

#else

namespace winrt::StaticLibInRuntimeComponent::implementation
{
    template <typename D, typename... I>
    using XamlMetaDataProviderT = XamlMetaDataProvider_base<D, I...>;
}

#endif
