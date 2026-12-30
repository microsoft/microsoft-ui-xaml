// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "TaskbarItemInfo.g.h"
#include "ThumbButtonInfo_Partial.h"
#include <utility>
#include <vector>

namespace DirectUI
{
    struct ITaskbarItemInfoOwner
    {
        virtual _Check_return_ HRESULT OnTaskbarItemInfoPropertyChanged(_In_ KnownPropertyIndex propertyIndex) = 0;
        virtual ~ITaskbarItemInfoOwner() = default;
    };

    PARTIAL_CLASS(TaskbarItemInfo),
        public IThumbButtonInfoOwner
    {
    public:
        TaskbarItemInfo() = default;
        ~TaskbarItemInfo() override;

        _Check_return_ HRESULT GetDefaultValue2(_In_ const CDependencyProperty* pDP, _Out_ CValue* pValue) override;

        void AddOwner(_In_ IInspectable* pOwnerIdentity, _In_ ITaskbarItemInfoOwner* pOwner);
        void RemoveOwner(_In_ ITaskbarItemInfoOwner* pOwner);

        _Check_return_ HRESULT OnThumbButtonInfosVectorChanged();
        _Check_return_ HRESULT OnThumbButtonChanged() override;

    protected:
        _Check_return_ HRESULT OnPropertyChanged2(_In_ const PropertyChangedParams& args) override;

    private:
        _Check_return_ HRESULT EnsureDefaultThumbButtonInfos(
            _Outptr_ wfc::IObservableVector<xaml::ThumbButtonInfo*>** ppValue);
        _Check_return_ HRESULT AttachCollection(_In_opt_ wfc::IObservableVector<xaml::ThumbButtonInfo*>* pCollection);
        void DetachCollection();
        _Check_return_ HRESULT RefreshThumbButtonSubscriptions();
        void ClearThumbButtonSubscriptions();
        _Check_return_ HRESULT NotifyOwners(_In_ KnownPropertyIndex propertyIndex);

        TrackerPtr<wfc::IObservableVector<xaml::ThumbButtonInfo*>> m_tpDefaultThumbButtonInfos;
        TrackerPtr<wfc::IObservableVector<xaml::ThumbButtonInfo*>> m_tpAttachedCollection;
        EventRegistrationToken m_vectorChangedToken{};
        std::vector<ctl::WeakRefPtr> m_subscribedButtons;
        std::vector<std::pair<IInspectable*, ITaskbarItemInfoOwner*>> m_owners;
        bool m_isCoercingProgressState = false;
        bool m_isCoercingProgressValue = false;
        bool m_isCoercingThumbnailClipMargin = false;
    };
}
