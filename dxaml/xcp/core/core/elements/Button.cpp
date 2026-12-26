// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "Button.h"
#include <MenuFlyout.h>
#include "StableXbfIndexes.g.h"
#include <RuntimeProfiler.h>
#include "ContentRoot.h"
#include "VisualTree.h"

_Check_return_ HRESULT CButton::EnterImpl(_In_ CDependencyObject *pNamescopeOwner, _In_ EnterParams params)
{
    CValue value;

    IFC_RETURN(__super::EnterImpl(pNamescopeOwner, params));

    if (params.fIsLive)
    {
        const bool hasDefault = !IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_IsDefault)) && GetIsDefault();
        const bool hasCancel = !IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_IsCancel)) && GetIsCancel();

        if (hasDefault || hasCancel)
        {
            if (auto contentRoot = VisualTree::GetContentRootForElement(this))
            {
                if (hasDefault)
                {
                    contentRoot->RegisterDefaultButton(this);
                    IFC_RETURN(contentRoot->UpdateDefaultButtonsIsDefaulted());
                }
                if (hasCancel)
                {
                    contentRoot->RegisterCancelButton(this);
                }
            }
        }
    }

    if (IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_Flyout)))
    {
        return S_OK;
    }
    IFC_RETURN(GetValueByIndex(KnownPropertyIndex::Button_Flyout, &value));
    CFlyoutBase *pFlyoutBase = do_pointer_cast<CFlyoutBase>(value.AsObject());
    if (pFlyoutBase)
    {
        
        IFC_RETURN(pFlyoutBase->Enter(pNamescopeOwner, params));
    }
    return S_OK;
}

_Check_return_ HRESULT CButton::LeaveImpl(_In_ CDependencyObject *pNamescopeOwner, _In_ LeaveParams params)
{
    CValue value;

    CContentRoot* contentRoot = params.fIsLive ? VisualTree::GetContentRootForElement(this) : nullptr;

    IFC_RETURN(__super::LeaveImpl(pNamescopeOwner, params));

    if (params.fIsLive)
    {
        const bool hasDefault = !IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_IsDefault)) && GetIsDefault();
        const bool hasCancel = !IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_IsCancel)) && GetIsCancel();

        if (hasDefault)
        {
            if (contentRoot)
            {
                contentRoot->UnregisterDefaultButton(this);
            }
            IFC_RETURN(SetIsDefaulted(false));
            if (contentRoot)
            {
                IFC_RETURN(contentRoot->UpdateDefaultButtonsIsDefaulted());
            }
        }
        if (hasCancel && contentRoot)
        {
            contentRoot->UnregisterCancelButton(this);
        }
    }

    if (IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_Flyout)))
    {
        return S_OK;
    }
    IFC_RETURN(GetValueByIndex(KnownPropertyIndex::Button_Flyout, &value));
    CFlyoutBase *pFlyoutBase = do_pointer_cast<CFlyoutBase>(value.AsObject());
    if (pFlyoutBase)
    {
        
        IFC_RETURN(pFlyoutBase->Leave(pNamescopeOwner, params));
    }
    return S_OK;
}

bool CButton::GetIsDefault() const
{
    CValue value;
    if (SUCCEEDED(const_cast<CButton*>(this)->GetValueByIndex(KnownPropertyIndex::Button_IsDefault, &value)))
    {
        return !!value.AsBool();
    }
    return false;
}

bool CButton::GetIsCancel() const
{
    CValue value;
    if (SUCCEEDED(const_cast<CButton*>(this)->GetValueByIndex(KnownPropertyIndex::Button_IsCancel, &value)))
    {
        return !!value.AsBool();
    }
    return false;
}

bool CButton::GetIsDefaulted() const
{
    CValue value;
    if (SUCCEEDED(const_cast<CButton*>(this)->GetValueByIndex(KnownPropertyIndex::Button_IsDefaulted, &value)))
    {
        return !!value.AsBool();
    }
    return false;
}

_Check_return_ HRESULT CButton::SetIsDefaulted(_In_ bool isDefaulted)
{
    if (GetIsDefaulted() != isDefaulted)
    {
        IFC_RETURN(SetValueByKnownIndex(KnownPropertyIndex::Button_IsDefaulted, isDefaulted));
    }
    return S_OK;
}

_Check_return_ HRESULT CButton::OnIsDefaultChanged(_In_ bool isDefault)
{
    if (!IsActive())
    {
        if (!isDefault)
        {
            IFC_RETURN(SetIsDefaulted(false));
        }
        return S_OK;
    }

    if (auto contentRoot = VisualTree::GetContentRootForElement(this))
    {
        if (isDefault)
        {
            contentRoot->RegisterDefaultButton(this);
        }
        else
        {
            contentRoot->UnregisterDefaultButton(this);
            IFC_RETURN(SetIsDefaulted(false));
        }
        IFC_RETURN(contentRoot->UpdateDefaultButtonsIsDefaulted());
    }
    return S_OK;
}

_Check_return_ HRESULT CButton::OnIsCancelChanged(_In_ bool isCancel)
{
    if (!IsActive())
    {
        return S_OK;
    }

    if (auto contentRoot = VisualTree::GetContentRootForElement(this))
    {
        if (isCancel)
        {
            contentRoot->RegisterCancelButton(this);
        }
        else
        {
            contentRoot->UnregisterCancelButton(this);
        }
    }
    return S_OK;
}