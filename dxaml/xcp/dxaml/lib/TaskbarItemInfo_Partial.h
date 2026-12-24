// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "TaskbarItemInfo.g.h"
#include <vector>

namespace DirectUI
{
    class DesktopWindowImpl;

    PARTIAL_CLASS(TaskbarItemInfo)
    {
    public:
        TaskbarItemInfo() = default;
        ~TaskbarItemInfo() override;

        _Check_return_ HRESULT GetDefaultValue2(_In_ const CDependencyProperty* pDP, _Out_ CValue* pValue) override;

        _Check_return_ HRESULT get_ThumbButtonInfosImpl(
            _Outptr_result_maybenull_ wfc::IObservableVector<xaml::ThumbButtonInfo*>** ppValue);
        _Check_return_ HRESULT put_ThumbButtonInfosImpl(
            _In_opt_ wfc::IObservableVector<xaml::ThumbButtonInfo*>* pValue);

        void AddOwner(_In_ DesktopWindowImpl* pOwner);
        void RemoveOwner(_In_ DesktopWindowImpl* pOwner);

        _Check_return_ HRESULT OnThumbButtonInfosVectorChanged();
        _Check_return_ HRESULT OnThumbButtonChanged();

    protected:
        _Check_return_ HRESULT OnPropertyChanged2(_In_ const PropertyChangedParams& args) override;

    private:
        _Check_return_ HRESULT AttachCollection(_In_opt_ wfc::IObservableVector<xaml::ThumbButtonInfo*>* pCollection);
        void DetachCollection();
        _Check_return_ HRESULT RefreshThumbButtonSubscriptions();
        void ClearThumbButtonSubscriptions();
        _Check_return_ HRESULT NotifyOwners(_In_ KnownPropertyIndex propertyIndex);

        TrackerPtr<wfc::IObservableVector<xaml::ThumbButtonInfo*>> m_tpThumbButtonInfos;
        EventRegistrationToken m_vectorChangedToken{};
        std::vector<ctl::WeakRefPtr> m_subscribedButtons;
        std::vector<DesktopWindowImpl*> m_owners;
        bool m_thumbButtonInfosExplicitlySet = false;
        bool m_isCoercing = false;
    };
}
