// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "Button.h"
#include <MenuFlyout.h>
#include "StableXbfIndexes.g.h"
#include <RuntimeProfiler.h>
#include "ContentRoot.h"
#include "visualtree.h"
#include "focusmgr.h"

bool CButton::IsDefault()
{
    if (IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_IsDefault)))
    {
        return false;
    }

    CValue value;
    if (FAILED(GetValueByIndex(KnownPropertyIndex::Button_IsDefault, &value)))
    {
        return false;
    }

    return value.AsBool();
}

bool CButton::IsCancel()
{
    if (IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_IsCancel)))
    {
        return false;
    }

    CValue value;
    if (FAILED(GetValueByIndex(KnownPropertyIndex::Button_IsCancel, &value)))
    {
        return false;
    }

    return value.AsBool();
}

_Check_return_ HRESULT CButton::SetIsDefaulted(_In_ bool isDefaulted)
{
    CValue currentValue;
    bool currentIsDefaulted = false;
    if (!IsPropertyDefault(GetPropertyByIndexInline(KnownPropertyIndex::Button_IsDefaulted)))
    {
        IFC_RETURN(GetValueByIndex(KnownPropertyIndex::Button_IsDefaulted, &currentValue));
        currentIsDefaulted = currentValue.AsBool();
    }

    if (currentIsDefaulted != isDefaulted)
    {
        IFC_RETURN(SetValueByKnownIndex(KnownPropertyIndex::Button_IsDefaulted, isDefaulted));
    }

    return S_OK;
}

_Check_return_ HRESULT CButton::OnIsDefaultChanged(_In_ bool isDefault)
{
    if (IsActive())
    {
        if (CContentRoot* contentRoot = VisualTree::GetContentRootForElement(this, LookupOptions::NoFallback))
        {
            if (isDefault)
            {
                contentRoot->RegisterDefaultButton(this);
            }
            else
            {
                contentRoot->UnregisterDefaultButton(this);
            }
        }
    }

    if (!isDefault)
    {
        IFC_RETURN(SetIsDefaulted(false));
    }

    IFC_RETURN(UpdateDefaultedState());
    return S_OK;
}

_Check_return_ HRESULT CButton::OnIsCancelChanged(_In_ bool isCancel)
{
    if (IsActive())
    {
        if (CContentRoot* contentRoot = VisualTree::GetContentRootForElement(this, LookupOptions::NoFallback))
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
    }

    return S_OK;
}

_Check_return_ HRESULT CButton::UpdateDefaultedState()
{
    if (CContentRoot* contentRoot = VisualTree::GetContentRootForElement(this, LookupOptions::NoFallback))
    {
        CFocusManager* focusManager = contentRoot->GetFocusManagerNoRef();
        CDependencyObject* focusedElement = focusManager ? focusManager->GetFocusedElementNoRef() : nullptr;
        IFC_RETURN(contentRoot->UpdateDefaultedButtons(focusedElement));
    }

    return S_OK;
}

_Check_return_ HRESULT CButton::EnterImpl(_In_ CDependencyObject *pNamescopeOwner, _In_ EnterParams params)
{
    CValue value;

    IFC_RETURN(__super::EnterImpl(pNamescopeOwner, params));

    if (params.fIsLive)
    {
        if (CContentRoot* contentRoot = VisualTree::GetContentRootForElement(this, LookupOptions::NoFallback))
        {
            const bool isDefault = IsDefault();
            if (isDefault)
            {
                contentRoot->RegisterDefaultButton(this);
            }

            if (IsCancel())
            {
                contentRoot->RegisterCancelButton(this);
            }

            if (isDefault)
            {
                CFocusManager* focusManager = contentRoot->GetFocusManagerNoRef();
                CDependencyObject* focusedElement = focusManager ? focusManager->GetFocusedElementNoRef() : nullptr;
                IFC_RETURN(contentRoot->UpdateDefaultedButtons(focusedElement));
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

    if (params.fIsLive)
    {
        if (CContentRoot* contentRoot = VisualTree::GetContentRootForElement(this, LookupOptions::NoFallback))
        {
            contentRoot->UnregisterDefaultButton(this);
            contentRoot->UnregisterCancelButton(this);
            IFC_RETURN(SetIsDefaulted(false));

            CFocusManager* focusManager = contentRoot->GetFocusManagerNoRef();
            CDependencyObject* focusedElement = focusManager ? focusManager->GetFocusedElementNoRef() : nullptr;
            IFC_RETURN(contentRoot->UpdateDefaultedButtons(focusedElement));
        }
    }

    IFC_RETURN(__super::LeaveImpl(pNamescopeOwner, params));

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