// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "TextBoxAutomationPeer.g.h"

namespace DirectUI
{
    class TextBox;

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
            _Check_return_ HRESULT GetDescribedByCoreImpl(_Outptr_ wfc::IIterable<xaml_automation_peers::AutomationPeer*>** returnValue) final;
            _Check_return_ HRESULT GetFullDescriptionCoreImpl(_Out_ HSTRING* returnValue) final;

        private:
            static _Check_return_ HRESULT IsDescriptionPresenterShown(_In_ TextBox* textBox, _Out_ bool* isShown);
            _Check_return_ HRESULT GetVisibleDescriptionText(_In_ xaml::IUIElement* element, _Out_ HSTRING* returnValue);
            static _Check_return_ HRESULT AppendAutomationText(_In_ xaml_automation_peers::IAutomationPeer* peer, _Inout_ std::wstring& text);

            // Guards against AccessKeyScopeOwner cycles that could otherwise make
            // GetAccessKeyCore recurse into itself via the owning AutoSuggestBox peer.
            bool m_isResolvingAccessKey = false;
    };
}
