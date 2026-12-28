// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "IconElement.g.h"
#include "IconSource.g.h"
#include "PropertyChangedParamsHelper.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

IFACEMETHODIMP IconSource::CreateIconElement(_Outptr_ ABI::Microsoft::UI::Xaml::Controls::IIconElement** returnValue)
{
    ctl::ComPtr<IIconElement> element;
    IFC_RETURN(IconSourceGenerated::CreateIconElement(&element));
    
    if (element)
    {
        ctl::ComPtr<IBrush> foreground;
        IFC_RETURN(get_Foreground(&foreground));
        
        // This check ensures that we are not forcing developers to provide a foreground, if no foreground is set, it picks the default foreground based on theme.
        if (foreground)
        {
            IFC_RETURN(element->put_Foreground(foreground.Get()));
        }
    }
    
    ctl::WeakRefPtr weakElement;
    IFC_RETURN(element.AsWeak(&weakElement));
    m_createdIconElements.push_back(weakElement);
    
    *returnValue = element.Detach();
    return S_OK;
}

_Check_return_ HRESULT IconSource::CreateIconElementCoreImpl(_Outptr_ ABI::Microsoft::UI::Xaml::Controls::IIconElement** returnValue)
{
    // This is an abstract base type, so this should never be called.
    return E_NOTIMPL;
}

_Check_return_ HRESULT IconSource::GetIconElementPropertyCoreImpl(_In_ ABI::Microsoft::UI::Xaml::IDependencyProperty* iconSourceProperty, _Outptr_ ABI::Microsoft::UI::Xaml::IDependencyProperty** returnValue)
{
    ctl::ComPtr<DependencyPropertyHandle> iconSourcePropertyHandle;
    IFC_RETURN(ctl::do_query_interface(iconSourcePropertyHandle, iconSourceProperty));
    
    switch (iconSourcePropertyHandle->GetDP()->GetIndex())
    {
    case KnownPropertyIndex::IconSource_Foreground:
        IFC_RETURN(MetadataAPI::GetIDependencyProperty(KnownPropertyIndex::IconElement_Foreground, returnValue));
        break;
    default:
        *returnValue = nullptr;
    }
    
    return S_OK;
}

_Check_return_ HRESULT IconSource::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    ctl::ComPtr<IDependencyProperty> iconSourceProperty;
    ctl::ComPtr<IDependencyProperty> iconElementProperty;
    
    IFC_RETURN(MetadataAPI::GetIDependencyProperty(args.m_pDP->GetIndex(), &iconSourceProperty));
    IFC_RETURN(GetIconElementPropertyCoreProtected(iconSourceProperty.Get(), &iconElementProperty));
    
    if (iconElementProperty)
    {
        ctl::ComPtr<IInspectable> oldValue;
        ctl::ComPtr<IInspectable> newValue;
        IFC_RETURN(PropertyChangedParamsHelper::GetObjects(args, &oldValue, &newValue));

        // Clear the element when the source value was cleared, so it falls back to its own inherited or default value.
        // An explicitly set value, including null, is pushed as is.
        const bool clearValue = GetHandle()->IsPropertyDefault(args.m_pDP);

        m_createdIconElements.erase(std::remove_if(m_createdIconElements.begin(), m_createdIconElements.end(),
            [iconElementProperty, newValue, clearValue](ctl::WeakRefPtr weakElement)
        {
            auto iconElement = weakElement.AsOrNull<IconElement>();
            
            if (iconElement)
            {
                if (clearValue)
                {
                    iconElement->ClearValue(iconElementProperty.Get());
                }
                else
                {
                    iconElement->SetValue(iconElementProperty.Get(), newValue.Get());
                }
            }
            
            return !iconElement;
        }), m_createdIconElements.end());
    }
    
    // The base class tells bindings about the change. Call it last: a binding can run app code that changes the property again,
    // and the icons above must not get the older value after that.
    // Custom properties are left out: DependencyObject::NotifyPropertyChanged tells bindings about them after this method.
    // A Foreground that becomes null is left out: the binding would give an IconSourceElement's icon the app theme's default
    // text color, which can be invisible there. The icon keeps its color instead.
    const bool isForegroundRemoved = args.m_pDP->GetIndex() == KnownPropertyIndex::IconSource_Foreground && args.m_pNewValue->IsNullOrUnset();
    if (!args.m_pDP->Is<CCustomDependencyProperty>() && !isForegroundRemoved)
    {
        IFC_RETURN(IconSourceGenerated::OnPropertyChanged2(args));
    }

    return S_OK;
}
