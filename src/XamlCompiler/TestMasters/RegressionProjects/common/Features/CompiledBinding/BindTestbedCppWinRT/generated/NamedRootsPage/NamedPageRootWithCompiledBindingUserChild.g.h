// WARNING: Please don't edit this file...

#pragma once
#ifdef WINRT_IMPORT_MODULE
#include "winrt/base_macros.h"
import winrt.BindTestbed.NamedRootsPage;
import winrt.Microsoft.UI.Composition;
import winrt.Microsoft.UI.Xaml;
import winrt.Microsoft.UI.Xaml.Controls;
#else // WINRT_IMPORT_MODULE
#include "winrt/BindTestbed.NamedRootsPage.h"
#include "winrt/Microsoft.UI.Composition.h"
#include "winrt/Microsoft.UI.Xaml.h"
#include "winrt/Microsoft.UI.Xaml.Controls.h"
#endif // WINRT_IMPORT_MODULE
namespace winrt::BindTestbed::NamedRootsPage::implementation
{
    template <typename D, typename... I>
    struct WINRT_IMPL_EMPTY_BASES NamedPageRootWithCompiledBindingUserChild_base : implements<D, BindTestbed::NamedRootsPage::NamedPageRootWithCompiledBindingUserChild, composing, winrt::Microsoft::UI::Xaml::Controls::IPageOverrides, winrt::Microsoft::UI::Xaml::Controls::IControlOverrides, winrt::Microsoft::UI::Xaml::IFrameworkElementOverrides, winrt::Microsoft::UI::Xaml::IUIElementOverrides, I...>,
        impl::require<D, winrt::Microsoft::UI::Xaml::Controls::IPage, winrt::Microsoft::UI::Xaml::Controls::IUserControl, winrt::Microsoft::UI::Xaml::Controls::IControl, winrt::Microsoft::UI::Xaml::IFrameworkElement, winrt::Microsoft::UI::Xaml::IFrameworkElementFeature_ExperimentalApi, winrt::Microsoft::UI::Xaml::IUIElement, winrt::Microsoft::UI::Composition::IAnimationObject, winrt::Microsoft::UI::Composition::IVisualElement, winrt::Microsoft::UI::Composition::IVisualElement2, winrt::Microsoft::UI::Xaml::IDependencyObject>,
        protected impl::require<D, winrt::Microsoft::UI::Xaml::Controls::IControlProtected, winrt::Microsoft::UI::Xaml::IFrameworkElementProtected, winrt::Microsoft::UI::Xaml::IUIElementProtected>,
        impl::base<D, winrt::Microsoft::UI::Xaml::Controls::Page, winrt::Microsoft::UI::Xaml::Controls::UserControl, winrt::Microsoft::UI::Xaml::Controls::Control, winrt::Microsoft::UI::Xaml::FrameworkElement, winrt::Microsoft::UI::Xaml::UIElement, winrt::Microsoft::UI::Xaml::DependencyObject>,
        winrt::Microsoft::UI::Xaml::Controls::IPageOverridesT<D>, winrt::Microsoft::UI::Xaml::Controls::IControlOverridesT<D>, winrt::Microsoft::UI::Xaml::IFrameworkElementOverridesT<D>, winrt::Microsoft::UI::Xaml::IUIElementOverridesT<D>
    {
        using base_type = NamedPageRootWithCompiledBindingUserChild_base;
        using class_type = BindTestbed::NamedRootsPage::NamedPageRootWithCompiledBindingUserChild;
        using implements_type = typename NamedPageRootWithCompiledBindingUserChild_base::implements_type;
        using implements_type::implements_type;
        using composable_base = winrt::Microsoft::UI::Xaml::Controls::Page;
        friend impl::consume_t<D, winrt::Microsoft::UI::Xaml::Controls::IControlProtected>;
        friend impl::require_one<D, winrt::Microsoft::UI::Xaml::Controls::IControlProtected>;
        friend impl::consume_t<D, winrt::Microsoft::UI::Xaml::IFrameworkElementProtected>;
        friend impl::require_one<D, winrt::Microsoft::UI::Xaml::IFrameworkElementProtected>;
        friend impl::consume_t<D, winrt::Microsoft::UI::Xaml::IUIElementProtected>;
        friend impl::require_one<D, winrt::Microsoft::UI::Xaml::IUIElementProtected>;
        hstring GetRuntimeClassName() const override
        {
            return L"BindTestbed.NamedRootsPage.NamedPageRootWithCompiledBindingUserChild";
        }
        NamedPageRootWithCompiledBindingUserChild_base()
        {
            impl::call_factory<winrt::Microsoft::UI::Xaml::Controls::Page, winrt::Microsoft::UI::Xaml::Controls::IPageFactory>([&](winrt::Microsoft::UI::Xaml::Controls::IPageFactory const& f) { [[maybe_unused]] auto winrt_impl_discarded = f.CreateInstance(*this, this->m_inner); });
        }
    };
}
namespace winrt::BindTestbed::NamedRootsPage::factory_implementation
{
    template <typename D, typename T, typename... I>
    struct WINRT_IMPL_EMPTY_BASES NamedPageRootWithCompiledBindingUserChildT : implements<D, winrt::Windows::Foundation::IActivationFactory, I...>
    {
        using instance_type = BindTestbed::NamedRootsPage::NamedPageRootWithCompiledBindingUserChild;

        hstring GetRuntimeClassName() const
        {
            return L"BindTestbed.NamedRootsPage.NamedPageRootWithCompiledBindingUserChild";
        }
        auto ActivateInstance() const
        {
            return make<T>();
        }
    };
}

#if defined(WINRT_FORCE_INCLUDE_NAMEDPAGEROOTWITHCOMPILEDBINDINGUSERCHILD_XAML_G_H) || __has_include("NamedRootsPage/NamedPageRootWithCompiledBindingUserChild.xaml.g.h")

#include "NamedRootsPage/NamedPageRootWithCompiledBindingUserChild.xaml.g.h"

#else

namespace winrt::BindTestbed::NamedRootsPage::implementation
{
    template <typename D, typename... I>
    using NamedPageRootWithCompiledBindingUserChildT = NamedPageRootWithCompiledBindingUserChild_base<D, I...>;
}

#endif
