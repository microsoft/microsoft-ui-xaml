// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "TaskbarItemInfo.g.h"
#include "ThumbButtonInfo.g.h"
#include "DesktopWindowImpl.h"
#include <algorithm>
#include <cmath>

using namespace DirectUI;
using namespace DirectUISynonyms;

namespace
{
    bool IsValidProgressState(xaml::TaskbarItemProgressState value)
    {
        switch (value)
        {
            case xaml::TaskbarItemProgressState_None:
            case xaml::TaskbarItemProgressState_Indeterminate:
            case xaml::TaskbarItemProgressState_Normal:
            case xaml::TaskbarItemProgressState_Error:
            case xaml::TaskbarItemProgressState_Paused:
                return true;
            default:
                return false;
        }
    }

    bool IsValidThumbnailClipMargin(const xaml::Thickness& margin)
    {
        const double values[4] = { margin.Left, margin.Top, margin.Right, margin.Bottom };
        for (double v : values)
        {
            if (std::isnan(v) || std::isinf(v) || v < 0.0)
            {
                return false;
            }
        }
        return true;
    }

    class __declspec(novtable) TaskbarThumbButtonCollection
        : public ObservableTrackerCollection<xaml::ThumbButtonInfo*>
    {
    };
}

TaskbarItemInfo::~TaskbarItemInfo()
{
    ClearThumbButtonSubscriptions();
    DetachCollection();
    m_owners.clear();
}

_Check_return_ HRESULT TaskbarItemInfo::GetDefaultValue2(_In_ const CDependencyProperty* pDP, _Out_ CValue* pValue)
{
    if (pDP->GetIndex() == KnownPropertyIndex::TaskbarItemInfo_ThumbButtonInfos)
    {
        ctl::ComPtr<wfc::IObservableVector<xaml::ThumbButtonInfo*>> spValue;
        IFC_RETURN(get_ThumbButtonInfosImpl(spValue.ReleaseAndGetAddressOf()));
        pValue->SetIInspectableAddRef(spValue.Get());
        return S_OK;
    }

    IFC_RETURN(TaskbarItemInfoGenerated::GetDefaultValue2(pDP, pValue));
    return S_OK;
}

_Check_return_ HRESULT TaskbarItemInfo::get_ThumbButtonInfosImpl(
    _Outptr_result_maybenull_ wfc::IObservableVector<xaml::ThumbButtonInfo*>** ppValue)
{
    *ppValue = nullptr;

    if (!m_tpThumbButtonInfos && !m_thumbButtonInfosExplicitlySet)
    {
        ctl::ComPtr<TaskbarThumbButtonCollection> spCollection;
        IFC_RETURN(ctl::make(&spCollection));

        ctl::ComPtr<wfc::IObservableVector<xaml::ThumbButtonInfo*>> spObservable;
        IFC_RETURN(spCollection.As(&spObservable));

        IFC_RETURN(AttachCollection(spObservable.Get()));
    }

    IFC_RETURN(m_tpThumbButtonInfos.CopyTo(ppValue));
    return S_OK;
}

_Check_return_ HRESULT TaskbarItemInfo::put_ThumbButtonInfosImpl(
    _In_opt_ wfc::IObservableVector<xaml::ThumbButtonInfo*>* pValue)
{
    if (m_thumbButtonInfosExplicitlySet && ctl::are_equal(pValue, m_tpThumbButtonInfos.Get()))
    {
        return S_OK;
    }

    m_thumbButtonInfosExplicitlySet = true;
    DetachCollection();
    ClearThumbButtonSubscriptions();

    if (pValue)
    {
        IFC_RETURN(AttachCollection(pValue));
        IFC_RETURN(RefreshThumbButtonSubscriptions());
    }

    IFC_RETURN(NotifyOwners(KnownPropertyIndex::TaskbarItemInfo_ThumbButtonInfos));
    return S_OK;
}

_Check_return_ HRESULT TaskbarItemInfo::AttachCollection(
    _In_opt_ wfc::IObservableVector<xaml::ThumbButtonInfo*>* pCollection)
{
    if (!pCollection)
    {
        m_tpThumbButtonInfos.Clear();
        return S_OK;
    }

    SetPtrValue(m_tpThumbButtonInfos, pCollection);

    ctl::WeakRefPtr weakSelf;
    IFC_RETURN(ctl::AsWeak(this, &weakSelf));

    auto handler = wrl::Callback<wfc::VectorChangedEventHandler<xaml::ThumbButtonInfo*>>(
        [weakSelf](
            wfc::IObservableVector<xaml::ThumbButtonInfo*>* /*sender*/,
            wfc::IVectorChangedEventArgs* /*args*/) mutable -> HRESULT
        {
            ctl::ComPtr<TaskbarItemInfo> spSelf;
            if (SUCCEEDED(weakSelf.As(&spSelf)) && spSelf)
            {
                IFC_RETURN(spSelf->OnThumbButtonInfosVectorChanged());
            }
            return S_OK;
        });
    IFCPTR_RETURN(handler.Get());

    IFC_RETURN(pCollection->add_VectorChanged(handler.Get(), &m_vectorChangedToken));
    return S_OK;
}

void TaskbarItemInfo::DetachCollection()
{
    if (m_tpThumbButtonInfos && m_vectorChangedToken.value != 0)
    {
        IGNOREHR(m_tpThumbButtonInfos->remove_VectorChanged(m_vectorChangedToken));
    }
    m_vectorChangedToken.value = 0;
    m_tpThumbButtonInfos.Clear();
}

_Check_return_ HRESULT TaskbarItemInfo::RefreshThumbButtonSubscriptions()
{
    ClearThumbButtonSubscriptions();

    if (!m_tpThumbButtonInfos)
    {
        return S_OK;
    }

    ctl::ComPtr<wfc::IVector<xaml::ThumbButtonInfo*>> spVector;
    IFC_RETURN(m_tpThumbButtonInfos.As(&spVector));

    UINT count = 0;
    IFC_RETURN(spVector->get_Size(&count));

    for (UINT i = 0; i < count; ++i)
    {
        ctl::ComPtr<xaml::IThumbButtonInfo> spItem;
        IFC_RETURN(spVector->GetAt(i, spItem.ReleaseAndGetAddressOf()));
        if (spItem)
        {
            ctl::ComPtr<ThumbButtonInfo> spButton;
            IFC_RETURN(ctl::do_query_interface(spButton, spItem.Get()));
            if (spButton)
            {
                spButton->AddOwner(this);

                ctl::WeakRefPtr weakButton;
                if (SUCCEEDED(ctl::AsWeak(spButton.Get(), &weakButton)))
                {
                    m_subscribedButtons.push_back(std::move(weakButton));
                }
            }
        }
    }

    return S_OK;
}

void TaskbarItemInfo::ClearThumbButtonSubscriptions()
{
    for (auto& weakButton : m_subscribedButtons)
    {
        ctl::ComPtr<ThumbButtonInfo> spButton;
        if (SUCCEEDED(weakButton.As(&spButton)) && spButton)
        {
            spButton->RemoveOwner(this);
        }
    }
    m_subscribedButtons.clear();
}

_Check_return_ HRESULT TaskbarItemInfo::OnThumbButtonInfosVectorChanged()
{
    IFC_RETURN(RefreshThumbButtonSubscriptions());
    IFC_RETURN(NotifyOwners(KnownPropertyIndex::TaskbarItemInfo_ThumbButtonInfos));
    return S_OK;
}

_Check_return_ HRESULT TaskbarItemInfo::OnThumbButtonChanged()
{
    IFC_RETURN(NotifyOwners(KnownPropertyIndex::TaskbarItemInfo_ThumbButtonInfos));
    return S_OK;
}

_Check_return_ HRESULT TaskbarItemInfo::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(TaskbarItemInfoGenerated::OnPropertyChanged2(args));

    const KnownPropertyIndex propIndex = args.m_pDP->GetIndex();
    switch (propIndex)
    {
        case KnownPropertyIndex::TaskbarItemInfo_ProgressState:
        {
            if (m_isCoercing)
            {
                return S_OK;
            }

            xaml::TaskbarItemProgressState state = xaml::TaskbarItemProgressState_None;
            IFC_RETURN(get_ProgressState(&state));
            if (!IsValidProgressState(state))
            {
                m_isCoercing = true;
                auto resetGuard = wil::scope_exit([this]() { m_isCoercing = false; });
                IFC_RETURN(put_ProgressState(xaml::TaskbarItemProgressState_None));
            }

            IFC_RETURN(NotifyOwners(propIndex));
            break;
        }

        case KnownPropertyIndex::TaskbarItemInfo_ProgressValue:
        {
            if (m_isCoercing)
            {
                return S_OK;
            }

            DOUBLE value = 0.0;
            IFC_RETURN(get_ProgressValue(&value));

            DOUBLE coerced = value;
            if (std::isnan(coerced))
            {
                coerced = 0.0;
            }
            else if (coerced < 0.0)
            {
                coerced = 0.0;
            }
            else if (coerced > 1.0)
            {
                coerced = 1.0;
            }

            if (std::isnan(value) || coerced != value)
            {
                m_isCoercing = true;
                auto resetGuard = wil::scope_exit([this]() { m_isCoercing = false; });
                IFC_RETURN(put_ProgressValue(coerced));
            }

            IFC_RETURN(NotifyOwners(propIndex));
            break;
        }

        case KnownPropertyIndex::TaskbarItemInfo_ThumbnailClipMargin:
        {
            if (m_isCoercing)
            {
                return S_OK;
            }

            xaml::Thickness margin{};
            IFC_RETURN(get_ThumbnailClipMargin(&margin));
            if (!IsValidThumbnailClipMargin(margin))
            {
                const xaml::Thickness emptyMargin{ 0.0, 0.0, 0.0, 0.0 };
                m_isCoercing = true;
                auto resetGuard = wil::scope_exit([this]() { m_isCoercing = false; });
                IFC_RETURN(put_ThumbnailClipMargin(emptyMargin));
            }

            IFC_RETURN(NotifyOwners(propIndex));
            break;
        }

        case KnownPropertyIndex::TaskbarItemInfo_Overlay:
        case KnownPropertyIndex::TaskbarItemInfo_Description:
        {
            IFC_RETURN(NotifyOwners(propIndex));
            break;
        }

        default:
            break;
    }

    return S_OK;
}

void TaskbarItemInfo::AddOwner(_In_ DesktopWindowImpl* pOwner)
{
    if (pOwner && std::find(m_owners.begin(), m_owners.end(), pOwner) == m_owners.end())
    {
        m_owners.push_back(pOwner);
    }
}

void TaskbarItemInfo::RemoveOwner(_In_ DesktopWindowImpl* pOwner)
{
    m_owners.erase(std::remove(m_owners.begin(), m_owners.end(), pOwner), m_owners.end());
}

_Check_return_ HRESULT TaskbarItemInfo::NotifyOwners(_In_ KnownPropertyIndex propertyIndex)
{
    auto ownersCopy = m_owners;
    for (DesktopWindowImpl* pOwner : ownersCopy)
    {
        if (pOwner)
        {
            IFC_RETURN(pOwner->OnTaskbarItemInfoPropertyChanged(propertyIndex));
        }
    }
    return S_OK;
}
