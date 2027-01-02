// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ContentControl.h"
#include "CButtonBase.g.h"

class CButton : public CButtonBase
{
protected:
    CButton(_In_ CCoreServices *pCore)
        : CButtonBase(pCore)
    {
        SetIsCustomType();
    }

    _Check_return_ HRESULT EnterImpl(_In_ CDependencyObject *pNamescopeOwner, _In_ EnterParams params) final;
    _Check_return_ HRESULT LeaveImpl(_In_ CDependencyObject *pNamescopeOwner, _In_ LeaveParams params) final;

    ~CButton() override
    {
    }

public:
    DECLARE_CREATE(CButton);

    KnownTypeIndex GetTypeIndex() const override
    {
        return KnownTypeIndex::Button;
    }

    XUINT32 ParticipatesInManagedTreeInternal() override
    {
        return PARTICIPATES_IN_MANAGED_TREE;
    }

    bool GetIsDefault() const;
    bool GetIsCancel() const;
    bool GetIsDefaulted() const;
    _Check_return_ HRESULT SetIsDefaulted(_In_ bool isDefaulted);
    _Check_return_ HRESULT OnIsDefaultChanged(_In_ bool isDefault);
    _Check_return_ HRESULT OnIsCancelChanged(_In_ bool isCancel);

private:
    bool m_isRegisteredAsDefault = false;
    bool m_isRegisteredAsCancel = false;
};
