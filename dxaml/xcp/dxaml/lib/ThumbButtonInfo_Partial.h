// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "ThumbButtonInfo.g.h"
#include "EventCallbacks.h"
#include <vector>

namespace DirectUI
{
    class TaskbarItemInfo;

    PARTIAL_CLASS(ThumbButtonInfo)
    {
    public:
        ThumbButtonInfo() = default;
        ~ThumbButtonInfo() override;

        _Check_return_ HRESULT GetDefaultValue2(_In_ const CDependencyProperty* pDP, _Out_ CValue* pValue) override;

        // Returns true when IsEnabled is true and (Command is null or Command.CanExecute returns true).
        _Check_return_ HRESULT IsEffectivelyEnabled(_Out_ bool* pEnabled);

        // Raises Click and executes Command if the button is visible, effectively enabled, and interactive.
        _Check_return_ HRESULT InvokeClick();

        void AddOwner(_In_ TaskbarItemInfo* pOwner);
        void RemoveOwner(_In_ TaskbarItemInfo* pOwner);

    protected:
        _Check_return_ HRESULT OnPropertyChanged2(_In_ const PropertyChangedParams& args) override;

    private:
        _Check_return_ HRESULT AttachCommand(_In_opt_ xaml_input::ICommand* pCommand);
        _Check_return_ HRESULT DetachCommand(_In_opt_ xaml_input::ICommand* pCommand);
        _Check_return_ HRESULT UpdateCanExecute();
        _Check_return_ HRESULT NotifyOwners();

        ctl::WeakEventPtr<CommandCanExecuteChangedCallback> m_epCanExecuteChangedHandler;
        ctl::WeakRefPtr m_weakAttachedCommand;
        std::vector<TaskbarItemInfo*> m_owners;
        bool m_canExecute = true;
        bool m_isCoercing = false;
    };
}
