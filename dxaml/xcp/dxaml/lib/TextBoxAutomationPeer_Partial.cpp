// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "TextBoxAutomationPeer.g.h"
#include "TextBox.g.h"
#include "AutomationProperties.h"
#include "VisualTreeHelper.h"
#include "TextBoxPlaceholderTextHelper.h"
#include "FrameworkElementAutomationPeer_partial.h"
#include "AutoSuggestBox.g.h"
#include "AutoSuggestBox_Partial.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

_Check_return_ HRESULT TextBoxAutomationPeerFactory::CreateInstanceWithOwnerImpl(
    _In_ xaml_controls::ITextBox* owner,
    _In_opt_ IInspectable* pOuter,
    _Outptr_ IInspectable** ppInner,
    _Outptr_ xaml_automation_peers::ITextBoxAutomationPeer** ppInstance)
{
    HRESULT hr = S_OK;
    xaml_automation_peers::ITextBoxAutomationPeer* pInstance = NULL;
    IInspectable* pInner = NULL;
    xaml::IUIElement* ownerAsUIE = NULL;

    IFCPTR(ppInstance);
    IFCEXPECT(pOuter == NULL || ppInner != NULL);
    IFCPTR(owner);
    IFC(ctl::do_query_interface(ownerAsUIE, owner));

    IFC(ActivateInstance(pOuter,
            static_cast<TextBox*>(owner)->GetHandle(),
            &pInner));
    IFC(ctl::do_query_interface(pInstance, pInner));
    IFC(static_cast<TextBoxAutomationPeer*>(pInstance)->put_Owner(ownerAsUIE));

    if (ppInner)
    {
        *ppInner = pInner;
        pInner = NULL;
    }

    *ppInstance = pInstance;
    pInstance = NULL;

Cleanup:
    ReleaseInterface(ownerAsUIE);
    ReleaseInterface(pInstance);
    ReleaseInterface(pInner);
    RRETURN(hr);
}

// Initializes a new instance of the TextBoxAutomationPeer class.
TextBoxAutomationPeer::TextBoxAutomationPeer()
{
}

// Deconstructor
TextBoxAutomationPeer::~TextBoxAutomationPeer()
{
}

IFACEMETHODIMP TextBoxAutomationPeer::GetClassNameCore(_Out_ HSTRING* returnValue)
{
    HRESULT hr = S_OK;

    IFC(wrl_wrappers::HStringReference(STR_LEN_PAIR(L"TextBox")).CopyTo(returnValue));

Cleanup:
    RRETURN(hr);
}

IFACEMETHODIMP TextBoxAutomationPeer::GetAutomationControlTypeCore(_Out_ xaml_automation_peers::AutomationControlType* returnValue)
{
    *returnValue = xaml_automation_peers::AutomationControlType_Edit;
    RRETURN(S_OK);
}

IFACEMETHODIMP TextBoxAutomationPeer::GetAccessKeyCore(_Out_ HSTRING* returnValue)
{
    // If the owning AutoSuggestBox's AccessKeyScopeOwner chain leads back to this
    // TextBox, asking the parent peer for its access key re-enters this method and
    // would recurse indefinitely. When already resolving, break the cycle by falling
    // back to the default implementation instead of delegating to the parent again.
    if (!m_isResolvingAccessKey)
    {
        ctl::ComPtr<IUIElement> owner;
        IFC_RETURN(get_Owner(owner.GetAddressOf()));

        auto textBox = owner.Cast<TextBox>();
        const auto automationAccessKeyProperty =
            MetadataAPI::GetDependencyPropertyByIndex(KnownPropertyIndex::AutomationProperties_AccessKey);
        const auto accessKeyProperty =
            MetadataAPI::GetDependencyPropertyByIndex(KnownPropertyIndex::UIElement_AccessKey);

        if (textBox->GetHandle()->IsPropertyDefault(automationAccessKeyProperty) &&
            textBox->GetHandle()->IsPropertyDefault(accessKeyProperty))
        {
            ctl::ComPtr<DependencyObject> templatedParent;
            IFC_RETURN(textBox->get_TemplatedParent(&templatedParent));

            auto autoSuggestBox = templatedParent.AsOrNull<xaml_controls::IAutoSuggestBox>();
            if (autoSuggestBox)
            {
                auto autoSuggestBoxImpl = autoSuggestBox.Cast<AutoSuggestBox>();
                if (autoSuggestBoxImpl->IsTextBoxPart(textBox))
                {
                    ctl::ComPtr<xaml_automation_peers::IAutomationPeer> autoSuggestBoxPeer;
                    IFC_RETURN(autoSuggestBoxImpl->GetOrCreateAutomationPeer(&autoSuggestBoxPeer));
                    if (autoSuggestBoxPeer)
                    {
                        m_isResolvingAccessKey = true;
                        auto resetGuard = wil::scope_exit([this]() { m_isResolvingAccessKey = false; });

                        return autoSuggestBoxPeer.Cast<AutomationPeer>()->GetAccessKey(returnValue);
                    }
                }
            }
        }
    }

    return FrameworkElementAutomationPeer::GetAccessKeyCore(returnValue);
}

_Check_return_ HRESULT TextBoxAutomationPeer::GetDescribedByCoreImpl(_Outptr_ wfc::IIterable<xaml_automation_peers::AutomationPeer*>** returnValue)
{
    ctl::ComPtr<IUIElement> spOwner;
    IFC_RETURN(get_Owner(spOwner.GetAddressOf()));

    IFC_RETURN(TextBoxPlaceholderTextHelper::SetupPlaceholderTextBlockDescribedBy(spOwner));

    IFC_RETURN(GetAutomationPeerCollection(UIAXcp::APDescribedByProperty, returnValue));
    return S_OK;
}

_Check_return_ HRESULT TextBoxAutomationPeer::GetFullDescriptionCoreImpl(_Out_ HSTRING* returnValue)
{
    IFC_RETURN(__super::GetFullDescriptionCoreImpl(returnValue));

    // Fall back to the Description shown below the text box when the app didn't supply one.
    if (WindowsGetStringLen(*returnValue) != 0)
    {
        return S_OK;
    }

    ctl::ComPtr<IUIElement> owner;
    IFC_RETURN(get_Owner(owner.GetAddressOf()));
    auto textBox = owner.Cast<TextBox>();

    ctl::ComPtr<IInspectable> description;
    IFC_RETURN(textBox->get_Description(&description));
    if (!description)
    {
        return S_OK;
    }

    bool isShown = false;
    IFC_RETURN(IsDescriptionPresenterShown(textBox, &isShown));
    if (!isShown)
    {
        return S_OK;
    }

    // AutoSuggestBox passes its Description on to its TextBox, so its FullDescription has to win here too.
    ctl::ComPtr<DependencyObject> templatedParent;
    IFC_RETURN(textBox->get_TemplatedParent(&templatedParent));
    auto autoSuggestBox = templatedParent.AsOrNull<xaml_controls::IAutoSuggestBox>();
    if (autoSuggestBox && autoSuggestBox.Cast<AutoSuggestBox>()->IsTextBoxPart(textBox))
    {
        IFC_RETURN(AutomationProperties::GetFullDescriptionStatic(autoSuggestBox.Cast<AutoSuggestBox>(), returnValue));
        if (WindowsGetStringLen(*returnValue) != 0)
        {
            return S_OK;
        }
    }

    if (auto element = description.AsOrNull<IUIElement>())
    {
        IFC_RETURN(GetVisibleDescriptionText(element.Get(), returnValue));
    }
    else
    {
        IFC_RETURN(FrameworkElement::GetStringFromObject(description.Get(), returnValue));
    }

    return S_OK;
}

// The template shows the Description if the presenter is there and nothing up to the text box is collapsed.
_Check_return_ HRESULT TextBoxAutomationPeer::IsDescriptionPresenterShown(_In_ TextBox* textBox, _Out_ bool* isShown)
{
    *isShown = false;

    // An unloaded presenter shows nothing, and looking it up would load it.
    if (DXamlCore::GetCurrent()->GetHandle()->GetDeferredElementIfExists(
        XSTRING_PTR_EPHEMERAL(L"DescriptionPresenter"), textBox->GetHandle(), Jupiter::NameScoping::NameScopeType::TemplateNameScope))
    {
        return S_OK;
    }

    ctl::ComPtr<IUIElement> presenter;
    IFC_RETURN(textBox->GetTemplatePart<IUIElement>(STR_LEN_PAIR(L"DescriptionPresenter"), presenter.ReleaseAndGetAddressOf()));
    if (!presenter)
    {
        // Without an applied template there is nothing to check yet.
        INT childCount = 0;
        IFC_RETURN(VisualTreeHelper::GetChildrenCountStatic(textBox, &childCount));
        *isShown = childCount == 0;
        return S_OK;
    }

    ctl::ComPtr<IDependencyObject> current;
    IFC_RETURN(presenter.As(&current));
    while (current && current.Cast<DependencyObject>()->GetHandle() != textBox->GetHandle())
    {
        xaml::Visibility visibility = xaml::Visibility_Visible;
        IFC_RETURN(current.Cast<UIElement>()->get_Visibility(&visibility));
        if (visibility == xaml::Visibility_Collapsed)
        {
            return S_OK;
        }

        ctl::ComPtr<IDependencyObject> parent;
        IFC_RETURN(VisualTreeHelper::GetParentStatic(current.Get(), &parent));
        current = parent;
    }

    *isShown = current != nullptr;
    return S_OK;
}

// The name of a Description element, or of the visible elements in it when it has none, such as a panel.
_Check_return_ HRESULT TextBoxAutomationPeer::GetVisibleDescriptionText(_In_ IUIElement* element, _Out_ HSTRING* returnValue)
{
    *returnValue = nullptr;

    BOOLEAN isVisible = FALSE;
    IFC_RETURN(ChildIsAcceptable(element, &isVisible));
    if (!isVisible)
    {
        return S_OK;
    }

    std::wstring text;
    ctl::ComPtr<xaml_automation_peers::IAutomationPeer> peer;
    IFC_RETURN(static_cast<UIElement*>(element)->GetOrCreateAutomationPeer(&peer));
    if (peer)
    {
        IFC_RETURN(AppendAutomationText(peer.Get(), text));
    }
    else
    {
        wrl_wrappers::HString name;
        IFC_RETURN(AutomationProperties::GetNameStatic(static_cast<UIElement*>(element), name.GetAddressOf()));
        if (WindowsGetStringLen(name.Get()) != 0)
        {
            return name.CopyTo(returnValue);
        }

        ctl::ComPtr<TrackerCollection<xaml_automation_peers::AutomationPeer*>> children;
        IFC_RETURN(ctl::make(&children));
        IFC_RETURN(GetAutomationPeerChildren(element, children.Get()));

        UINT count = 0;
        IFC_RETURN(children->get_Size(&count));
        for (UINT i = 0; i < count; ++i)
        {
            ctl::ComPtr<xaml_automation_peers::IAutomationPeer> child;
            IFC_RETURN(children->GetAt(i, &child));
            IFC_RETURN(AppendAutomationText(child.Get(), text));
        }
    }

    return WindowsCreateString(text.c_str(), static_cast<UINT32>(text.size()), returnValue);
}

_Check_return_ HRESULT TextBoxAutomationPeer::AppendAutomationText(_In_ xaml_automation_peers::IAutomationPeer* peer, _Inout_ std::wstring& text)
{
    // Elements that are not in the content view, such as icon glyphs, don't contribute their own name.
    BOOLEAN isContent = FALSE;
    IFC_RETURN(peer->IsContentElement(&isContent));
    if (isContent)
    {
        wrl_wrappers::HString name;
        IFC_RETURN(peer->GetName(name.GetAddressOf()));
        if (WindowsGetStringLen(name.Get()) != 0)
        {
            if (!text.empty())
            {
                text += L' ';
            }
            text += name.GetRawBuffer(nullptr);
            return S_OK;
        }
    }

    ctl::ComPtr<wfc::IVector<xaml_automation_peers::AutomationPeer*>> children;
    IFC_RETURN(peer->GetChildren(&children));
    if (children)
    {
        UINT count = 0;
        IFC_RETURN(children->get_Size(&count));
        for (UINT i = 0; i < count; ++i)
        {
            ctl::ComPtr<xaml_automation_peers::IAutomationPeer> child;
            IFC_RETURN(children->GetAt(i, &child));
            IFC_RETURN(AppendAutomationText(child.Get(), text));
        }
    }

    return S_OK;
}