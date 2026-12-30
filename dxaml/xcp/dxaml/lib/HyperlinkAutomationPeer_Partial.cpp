// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "XamlTelemetry.h"
#include "Hyperlink.h"
#include "HyperlinkAutomationPeer.g.h"
#include "HyperLink.g.h"
#include "AutomationProperties.h"
#include "AccessKeyStringBuilder.h"
#include <XamlOneCoreTransforms.h>
#include "RootScale.h"
#include "TextAdapter.h"
#include "UIElement.g.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

IFACEMETHODIMP HyperlinkAutomationPeer::GetPatternCore(_In_ xaml_automation_peers::PatternInterface patternInterface, _Outptr_ IInspectable** ppReturnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    *ppReturnValue = nullptr;

    if (patternInterface == xaml_automation_peers::PatternInterface_Invoke)
    {
        *ppReturnValue = ctl::as_iinspectable(this);
        ctl::addref_interface(this);
    }
    else
    {
        IFC_RETURN(HyperlinkAutomationPeerGenerated::GetPatternCore(patternInterface, ppReturnValue));
    }

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetClassNameCore(_Out_ HSTRING* pReturnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {


    return (wrl_wrappers::HStringReference(STR_LEN_PAIR(L"Hyperlink")).CopyTo(pReturnValue));

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetAutomationControlTypeCore(_Out_ xaml_automation_peers::AutomationControlType* pReturnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    *pReturnValue = xaml_automation_peers::AutomationControlType_Hyperlink;

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::IsContentElementCore(_Out_ BOOLEAN* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    xaml_automation_peers::AccessibilityView accessibilityView = xaml_automation_peers::AccessibilityView_Content;
    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(AutomationProperties::GetAccessibilityViewStatic(spOwner.Cast<Hyperlink>(), &accessibilityView));

    *returnValue = accessibilityView == xaml_automation_peers::AccessibilityView_Content;

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::IsControlElementCore(_Out_ BOOLEAN* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    *returnValue = TRUE;

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetNameCore(_Out_ HSTRING* pReturnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    XUINT32 length = 0;
    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    ctl::ComPtr<wf::IUriRuntimeClass> spUri;

    IFCPTR_RETURN(pReturnValue);
    *pReturnValue = nullptr;

    IFC_RETURN(get_Owner(&spOwner));

    // P1: Get AutomationProperties.Name
    IFC_RETURN(AutomationProperties::GetNameStatic(spOwner.Cast<Hyperlink>(), pReturnValue));

    length = (pReturnValue != nullptr) ? WindowsGetStringLen(*pReturnValue) : 0;

    // P2: Get Hyperlink Content
    if (length == 0)
    {
        CHyperlink *cCore = static_cast<CHyperlink*>(spOwner.Cast<Hyperlink>()->GetHandle());
        IFCPTR_RETURN(cCore);
        IFC_RETURN(cCore->GetContentText(pReturnValue));
        IFCPTR_RETURN(pReturnValue);
    }

    length = (pReturnValue != nullptr) ? WindowsGetStringLen(*pReturnValue) : 0;

    // P3: Get URI
    if(length == 0)
    {
        DELETE_STRING(*pReturnValue);
        *pReturnValue = nullptr;

        IFC_RETURN(spOwner.Cast<Hyperlink>()->get_NavigateUri(&spUri));
        if (spUri)
        {
            IFC_RETURN(spUri->get_DisplayUri(pReturnValue));
        }
    }

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::IsEnabledCore(_Out_ BOOLEAN* pReturnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    *pReturnValue = TRUE;
    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetAcceleratorKeyCore(_Out_ HSTRING* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(AutomationProperties::GetAcceleratorKeyStatic(spOwner.Cast<Hyperlink>(), returnValue));
    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetAccessKeyCore(_Out_ HSTRING* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<IInspectable> value;
    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    xaml::IDependencyProperty* prop = nullptr;
    BOOLEAN isUnset = FALSE;

    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    //Check to see if the value is unset
    MetadataAPI::GetIDependencyProperty(KnownPropertyIndex::AutomationProperties_AccessKey, &prop);
    IFC_RETURN(spOwner.Cast<Hyperlink>()->ReadLocalValue(prop, &value));
    IFC_RETURN(DependencyPropertyFactory::IsUnsetValue(value.Get(), isUnset));

    //If value is unset, then fallback to the AccessKey property on TextElement
    if (isUnset)
    {
        ctl::ComPtr<DependencyObject> spOwnerAsDO(spOwner.Cast<Hyperlink>());
        IFC_RETURN(AccessKeyStringBuilder::GetAccessKeyMessageFromElement(spOwnerAsDO, returnValue));
    }
    else
    {
        //Find the value normally
        IFC_RETURN(AutomationProperties::GetAccessKeyStatic(spOwner.Cast<Hyperlink>(), returnValue));
    }

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetAutomationIdCore(_Out_ HSTRING* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(AutomationProperties::GetAutomationIdStatic(spOwner.Cast<Hyperlink>(), returnValue));

    XUINT32 length = WindowsGetStringLen(*returnValue);
    if (length == 0)
    {
        xstring_ptr strAutomationId;
        xruntime_string_ptr strAutomationIdRuntime;
        IFC_RETURN(static_cast<CAutomationPeer*>(GetHandle())->GetAutomationIdHelper(&strAutomationId));

        IFC_RETURN(strAutomationId.Promote(&strAutomationIdRuntime));
        *returnValue = strAutomationIdRuntime.DetachHSTRING();
    }

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetHelpTextCore(_Out_ HSTRING* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(AutomationProperties::GetHelpTextStatic(spOwner.Cast<Hyperlink>(), returnValue));

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetItemStatusCore(_Out_ HSTRING* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(AutomationProperties::GetItemStatusStatic(spOwner.Cast<Hyperlink>(), returnValue));

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetItemTypeCore(_Out_ HSTRING* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(AutomationProperties::GetItemTypeStatic(spOwner.Cast<Hyperlink>(), returnValue));

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetLabeledByCore(_Outptr_ xaml_automation_peers::IAutomationPeer** returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    ctl::ComPtr<IUIElement> spLabeledByUie;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(AutomationProperties::GetLabeledByStatic(spOwner.Cast<Hyperlink>(), &spLabeledByUie));
    if (spLabeledByUie)
    {
        IFC_RETURN(spLabeledByUie.Cast<UIElement>()->GetOrCreateAutomationPeer(returnValue));
    }

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetLiveSettingCore(_Out_ xaml_automation_peers::AutomationLiveSetting* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(AutomationProperties::GetLiveSettingStatic(spOwner.Cast<Hyperlink>(), returnValue));

    return S_OK;

    });
}


// Set the owner of AutomationPeer
_Check_return_ HRESULT HyperlinkAutomationPeer::put_Owner(
    _In_ xaml_docs::IHyperlink* pOwner)
{
    return ctl::AsWeak(pOwner, &m_wpOwner);
}

_Check_return_ HRESULT HyperlinkAutomationPeer::get_Owner(
    _Outptr_ xaml_docs::IHyperlink** pValue)
{
    auto spOwner = m_wpOwner.AsOrNull<xaml_docs::IHyperlink>();

    IFCPTR_RETURN(pValue);
    *pValue = nullptr;

    if (!spOwner)
    {
        IFC_RETURN(static_cast<HRESULT>(UIA_E_ELEMENTNOTAVAILABLE));
    }

    *pValue = spOwner.Detach();
    return S_OK;
}

// Support the IInvokeProvider interface.
_Check_return_ HRESULT HyperlinkAutomationPeer::InvokeImpl()
{
    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;

    IFC_RETURN(get_Owner(&spOwner));
    IFC_RETURN(spOwner.Cast<Hyperlink>()->AutomationHyperlinkClick());

    return S_OK;
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetBoundingRectangleCore(_Out_ wf::Rect* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    CCoreServices *pCore = static_cast<CCoreServices*>(DXamlCore::GetCurrent()->GetHandle());
    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    XRECTF rect = {};
    IFC_RETURN(pCore->GetTextElementBoundingRect(spOwner.Cast<Hyperlink>()->GetHandle(), &rect));

    if (XamlOneCoreTransforms::IsEnabled())
    {
        // In OneCoreTransforms mode, GetTextElementBoundingRect returns logical pixels so we must convert to RasterizedClient
        const float scale = RootScale::GetRasterizationScaleForElement(static_cast<CAutomationPeer*>(GetHandle())->GetRootNoRef());
        const auto logicalRect = rect;
        const auto physicalRect = logicalRect * scale;
        rect = physicalRect;
    }

    returnValue->X = rect.X;
    returnValue->Y = rect.Y;
    returnValue->Width = rect.Width;
    returnValue->Height = rect.Height;

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::IsKeyboardFocusableCore(_Out_ BOOLEAN* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    *returnValue = TRUE;
    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::GetClickablePointCore(_Out_ wf::Point* pReturnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;

    IFC_RETURN(get_Owner(&spOwner));
    CHyperlink *hyperlink = static_cast<CHyperlink*>(spOwner.Cast<Hyperlink>()->GetHandle());
    CFrameworkElement *element = hyperlink->GetContainingFrameworkElement();

    ITextView* textView = CTextAdapter::GetTextView(element);

    if (textView != nullptr)
    {
        xref_ptr<CTextPointerWrapper> contentStart;
        xref_ptr<CTextPointerWrapper> contentEnd;
        int contentStartOffset = 0;
        int contentEndOffset = 0;
        uint32_t cBoundRects = 0;
        XRECTF *pBoundRects = nullptr;
        auto scopeExit = wil::scope_exit([&]
        {
            delete pBoundRects;
            pBoundRects = nullptr;
        });

        IFC_RETURN(hyperlink->GetTextContentStart(contentStart.ReleaseAndGetAddressOf()));
        IFC_RETURN(hyperlink->GetTextContentEnd(contentEnd.ReleaseAndGetAddressOf()));
        if (contentStart == nullptr || contentEnd == nullptr)
        {
            return S_OK;
        }
        IFC_RETURN(contentStart->GetOffset(&contentStartOffset));
        IFC_RETURN(contentEnd->GetOffset(&contentEndOffset));

        textView->TextRangeToTextBounds(contentStartOffset, contentEndOffset, &cBoundRects, &pBoundRects);

        if (cBoundRects > 0)
        {
            // We're looking for a point on the first line of the link, so we only care about the first rectangle
            XRECTF pRectBound = pBoundRects[0];

            const XRECTF_RB localBounds = ToXRectFRB(pRectBound);
            XRECTF_RB rtGlobalBounds = {};
            IFC_RETURN(element->TransformToWorldSpace(&localBounds, &rtGlobalBounds, false /*ignoreClip*/, false /* ignoreClippingOnScrollContentPresenters */, false /* useTargetInformation */));
            pRectBound = ToXRectF(rtGlobalBounds);

            // Use the center of the first rectangle. It stays on the link's first line (the center of the union can be
            // whitespace for a wrapped link), and it is away from the leading edge, which hit-tests to the preceding
            // text when the link starts mid-line. UIAWrapper truncates the point to whole pixels, so keep it at or
            // past the rectangle's first whole pixel.
            pReturnValue->X = std::max(std::ceil(pRectBound.X), pRectBound.X + (pRectBound.Width / 2));
            pReturnValue->Y = std::max(std::ceil(pRectBound.Y), pRectBound.Y + (pRectBound.Height / 2));
        }
    }

    return S_OK;

    });
}

IFACEMETHODIMP HyperlinkAutomationPeer::IsOffscreenCore(_Out_ BOOLEAN* returnValue)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    // IsOffscreen for a hyperlink should match the value of its containing text element
    ctl::ComPtr<xaml_docs::IHyperlink> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));
    CHyperlink *pHyperlink = static_cast<CHyperlink*>(spOwner.Cast<Hyperlink>()->GetHandle());
    CFrameworkElement *pContainingTextElement = pHyperlink->GetContainingFrameworkElement();

    if (pContainingTextElement)
    {
        CAutomationPeer* pContainerAP = pContainingTextElement->OnCreateAutomationPeer();
        IFC_RETURN(static_cast<CFrameworkElementAutomationPeer*>(pContainerAP)->IsOffscreenHelper(false /* ignoreClippingOnScrollContentPresenters */, returnValue));

        // Even when the containing text element is on-screen, the inline hyperlink range itself may be
        // clipped out of view (e.g. scrolled below a ScrollViewer's viewport). In that case the hyperlink's
        // clipped bounding rectangle collapses to an empty rect, which matches what GetBoundingRectangleCore
        // reports. Reporting IsOffscreen=false while the bounding rectangle is empty produces an inconsistent
        // state that fails accessibility validation ("An on-screen element must not have a null
        // BoundingRectangle property."), so treat an empty clipped bounds as off-screen.
        if (!(*returnValue))
        {
            CCoreServices *pCore = static_cast<CCoreServices*>(DXamlCore::GetCurrent()->GetHandle());
            XRECTF rect = {};
            IFC_RETURN(pCore->GetTextElementBoundingRect(pHyperlink, &rect, false /* ignoreClip */));

            const bool hasEmptyBounds = (rect.Width <= 0.0f || rect.Height <= 0.0f);
            if (hasEmptyBounds)
            {
                *returnValue = TRUE;
            }
        }
    }
    else
    {
        *returnValue = TRUE;
    }

    return S_OK;

    });
}
