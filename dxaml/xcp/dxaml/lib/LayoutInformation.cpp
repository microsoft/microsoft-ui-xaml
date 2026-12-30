// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "XamlTelemetry.h"
#include "LayoutInformation.h"
#include "FrameworkElement.g.h"

using namespace DirectUI;

LayoutInformation::LayoutInformation()
{
}

HRESULT LayoutInformation::QueryInterfaceImpl(_In_ REFIID riid, _Outptr_ void** ppObject)
{
    if (InlineIsEqualGUID(riid, __uuidof(xaml_primitives::ILayoutInformationStatics)))
    {
        *ppObject = static_cast<xaml_primitives::ILayoutInformationStatics*>(this);
    }
    else
    {
        return ctl::AbstractActivationFactory::QueryInterfaceImpl(riid, ppObject);
    }

    AddRefOuter();
    RRETURN(S_OK);
}

IFACEMETHODIMP
LayoutInformation::GetLayoutExceptionElement(
    _In_ IInspectable* pDispatcher,
    _Outptr_ xaml::IUIElement** ppElement)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    HRESULT hr = S_OK;
    CValue value;
    CDependencyObject* pCoreDO = NULL;
    DependencyObject* pDO = NULL;

    DXamlCore* pCore = DXamlCore::GetCurrent();
    IFCEXPECT(pCore);

    IFC(CoreImports::LayoutInformation_GetLayoutExceptionElement(
        pCore->GetHandle(),
        &value));

    pCoreDO = value.AsObject();
    if (pCoreDO != NULL)
    {
        IFC(pCore->GetPeer(pCoreDO, &pDO));
        IFC(ctl::do_query_interface(*ppElement, pDO));
    }
    else
    {
        *ppElement = NULL;
    }

Cleanup:
    ctl::release_interface(pDO);
    RRETURN(hr);

    });
}

IFACEMETHODIMP
LayoutInformation::GetLayoutSlot(
    _In_ xaml::IFrameworkElement* pElement,
    _Out_ wf::Rect* pSlot)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    IFCPTR_RETURN(pElement);
    IFCPTR_RETURN(pSlot);

    // Read the slot without allocating; ItemsRepeater asks for each child's slot on every arrange.
    *pSlot = { 0, 0, 0, 0 };
    if (const auto layoutStorage = static_cast<CFrameworkElement*>(static_cast<FrameworkElement*>(pElement)->GetHandle())->GetLayoutStorage())
    {
        const auto& finalRect = layoutStorage->m_finalRect;
        *pSlot = { finalRect.X, finalRect.Y, finalRect.Width, finalRect.Height };
    }

    return S_OK;

    });
}

IFACEMETHODIMP
LayoutInformation::GetAvailableSize(
    _In_ xaml::IUIElement* element,
    _Out_ wf::Size* availableSize)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    *availableSize = { 0, 0 };
    if (element)
    {
        auto uiElement = static_cast<UIElement*>(element);
        IFC_RETURN(uiElement->CheckThread());
        auto layoutStorage = static_cast<CUIElement*>(uiElement->GetHandle())->GetLayoutStorage();
        if (layoutStorage)
        {
            auto previousAvailableSize = layoutStorage->m_previousAvailableSize;
            *availableSize = { previousAvailableSize.width, previousAvailableSize.height };
        }
    }
    else
    {
        IFC_RETURN(E_INVALIDARG);
    }

    return S_OK;

    });
}

namespace DirectUI
{
    _Check_return_ IActivationFactory* CreateActivationFactory_LayoutInformation()
    {
        RRETURN(ctl::ActivationFactoryCreator<DirectUI::LayoutInformation>::CreateActivationFactory());
    }
}
