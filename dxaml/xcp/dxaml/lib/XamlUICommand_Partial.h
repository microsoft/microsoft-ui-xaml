// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Derivation of ICommand that relays Execute and CanExecute
//      to provided events, or to a child ICommand.

#pragma once

#include "XamlUICommand.g.h"
#include "CommandingContainer.g.h"

namespace DirectUI
{
    PARTIAL_CLASS(XamlUICommand)
    {
        friend class XamlUICommandChildCanExecuteChangedHandler;

        public:
            _Check_return_ HRESULT CanExecuteImpl(_In_opt_ IInspectable* parameter, _Out_ BOOLEAN* returnValue);
            _Check_return_ HRESULT ExecuteImpl(_In_opt_ IInspectable* parameter);
            _Check_return_ HRESULT NotifyCanExecuteChangedImpl();

        protected:
            ~XamlUICommand() override;

            _Check_return_ HRESULT OnPropertyChanged2(_In_ const PropertyChangedParams& args) override;

        private:
            _Check_return_ HRESULT GetFocusedCommandingContainer(_Outptr_result_maybenull_ CommandingContainer** commandingContainer);
            _Check_return_ HRESULT UpdateChildCommandSubscription();
            _Check_return_ HRESULT OnChildCanExecuteChanged();
            _Check_return_ HRESULT IsInChildCommandCycle(_Out_ bool* isInCycle);

            // The child Command this command listens to, and the registration, so the handler can always be
            // removed from the command it was added to (also from the destructor).
            TrackerPtr<xaml_input::ICommand> m_tpSubscribedChildCommand;
            EventRegistrationToken m_childCanExecuteChangedToken = {};
            ctl::ComPtr<wf::IEventHandler<IInspectable*>> m_spChildCanExecuteChangedHandler;

            // The child's add/remove accessors are app code and can set Command again while the subscription is changing.
            bool m_isUpdatingChildCommandSubscription = false;
            bool m_isChildCommandSubscriptionUpdatePending = false;

            // Set while CanExecuteChanged is being raised; used to stop a notification that comes back around a cycle
            // of child commands.
            bool m_isRaisingCanExecuteChanged = false;
    };
}