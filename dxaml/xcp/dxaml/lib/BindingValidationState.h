// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      What a BindingExpression needs to remember about validation. Created only once the source implements
//      INotifyDataErrorInfo or the binding has an error, so that other bindings do not pay for it.

#pragma once

#include <atomic>
#include "ValidationError_Partial.h"

namespace DirectUI
{
    class BindingExpression;

    // Listens to INotifyDataErrorInfo.ErrorsChanged, which models can raise on any thread. The expression is only touched
    // on its own thread.
    class DataErrorsChangedHandler : public ctl::implements<wf::IEventHandler<xaml_data::DataErrorsChangedEventArgs*>>
    {
    public:
        // With a null propertyName every change is reported, otherwise only changes to exactly that property.
        static _Check_return_ HRESULT Create(
            _In_ BindingExpression* expression,
            _In_opt_ const std::wstring* propertyName,
            _Outptr_ DataErrorsChangedHandler** handler);

        IFACEMETHODIMP Invoke(_In_ IInspectable* sender, _In_ xaml_data::IDataErrorsChangedEventArgs* args) override;

    private:
        _Check_return_ HRESULT NotifyExpression();

        ctl::WeakRefPtr m_expression;
        ctl::ComPtr<IDispatcher> m_dispatcher;
        std::wstring m_propertyName;
        bool m_matchesAnyProperty = false;
        std::atomic<bool> m_isNotificationPending = false;
    };

    class __declspec(novtable) BindingValidationState : public ctl::WeakReferenceSource
    {
    public:
        // An object whose errors the binding reports, and the subscription to its changes.
        struct DataErrorSource
        {
            TrackerPtr<xaml_data::INotifyDataErrorInfo> strongRef;
            ctl::WeakRefPtr weakRef;
            ctl::ComPtr<DataErrorsChangedHandler> handler;
            EventRegistrationToken token = {};
            UINT32 revision = 0; // Changes with each call to Connect

            ctl::ComPtr<xaml_data::INotifyDataErrorInfo> Get();
        };

        _Check_return_ HRESULT Connect(
            _Inout_ DataErrorSource& source,
            _In_opt_ xaml_data::INotifyDataErrorInfo* errorInfo,
            _In_opt_ DataErrorsChangedHandler* handler);

        // The object that has the bound property, and the bound property's value.
        DataErrorSource m_source;
        DataErrorSource m_value;
        std::wstring m_propertyName;

        // The error from updating the source, and those from INotifyDataErrorInfo.
        TrackerPtr<ValidationError> m_tpUpdateError;
        TrackerPtrVector<ValidationError> m_dataErrors;

        // Changes each time that the data errors are read.
        UINT32 m_dataErrorsRevision = 0;

        void SetUpdateError(_In_opt_ ValidationError* error)
        {
            SetPtrValue(m_tpUpdateError, error);
        }

    protected:
        BindingValidationState() = default;
        ~BindingValidationState() override;

        void OnReferenceTrackerWalk(INT walkType) override
        {
            m_dataErrors.ReferenceTrackerWalk(static_cast<EReferenceTrackerWalkType>(walkType));
            ctl::WeakReferenceSource::OnReferenceTrackerWalk(walkType);
        }
    };
}
