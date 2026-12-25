// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "TextBoxAutomationPeer.g.h"

namespace DirectUI
{
    // Represents the TextBoxAutomationPeer
    PARTIAL_CLASS(TextBoxAutomationPeer)
    {
        public:
            // Initializes a new instance of the TextBoxAutomationPeer class.
            TextBoxAutomationPeer();
            ~TextBoxAutomationPeer() override;

            IFACEMETHOD(GetClassNameCore)(_Out_ HSTRING* returnValue);
            IFACEMETHOD(GetAutomationControlTypeCore)(_Out_ xaml_automation_peers::AutomationControlType* returnValue);
            IFACEMETHOD(GetAccessKeyCore)(_Out_ HSTRING* returnValue);
            IFACEMETHOD(GetLabeledByCore)(_Outptr_ xaml_automation_peers::IAutomationPeer** returnValue) override;
            _Check_return_ HRESULT GetDescribedByCoreImpl(_Outptr_ wfc::IIterable<xaml_automation_peers::AutomationPeer*>** returnValue) final;

        private:
            // Guards against AccessKeyScopeOwner cycles that could otherwise make
            // GetAccessKeyCore recurse into itself via the owning AutoSuggestBox peer.
            bool m_isResolvingAccessKey = false;
    };
}
