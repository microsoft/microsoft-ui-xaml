// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

//  Abstract:
//      Experimental shaping (sort, filter, group) for CollectionViewSource: its rules are copied into View, a
//      VectorCollectionView that owns the engine (VectorCollectionView_Shaping.cpp), or an ICollectionViewFactory's
//      view that implements ICollectionViewShaping.
//      See docs\design-notes\CollectionViewSourceShaping.md.

#include "precomp.h"
#include "CollectionViewSource.g.h"
#include "SortDescription.g.h"
#include "PropertyGroupDescription.g.h"
#include "GroupDescription.g.h"
#include "VectorCollectionView.g.h"
#include "FilterEventArgs.g.h"
#include "PropertyChangedEventArgs.g.h"
#include "CollectionViewManager.h"
#include "CollectionViewRefreshDeferral.h"
#include "CollectionViewLiveShapingProperties.h"
#include "DebugOutput.h"
#include <XStringUtils.h>

using namespace DirectUI;

namespace
{
    enum class DescriptionsKind { SortDescriptions, GroupDescriptions, GroupNames };

    // A descriptor collection whose owner hears its changes. One description can be in several collections; a
    // SortDescriptions collection seals the descriptions it holds.
    template <typename T>
    class __declspec(novtable) ShapingDescriptionCollection : public ObservableTrackerCollection<T>
    {
    public:
        _Check_return_ HRESULT SetOwner(_In_ CollectionViewSource* pOwner)
        {
            m_ownerKind = OwnerKind::Source;
            return ctl::AsWeak(pOwner, &m_ownerRef);
        }

        _Check_return_ HRESULT SetOwner(_In_ VectorCollectionView* pOwner)
        {
            m_ownerKind = OwnerKind::View;
            return ctl::AsWeak(pOwner, &m_ownerRef);
        }

        _Check_return_ HRESULT SetOwner(_In_ GroupDescription* pOwner)
        {
            m_ownerKind = OwnerKind::GroupDescription;
            return ctl::AsWeak(pOwner, &m_ownerRef);
        }

        void SetKind(DescriptionsKind kind)
        {
            m_kind = kind;
        }

    protected:
        ShapingDescriptionCollection() = default;

        // The owner hears the change before the app's handlers, so they see the owner (a view's output) up to date;
        // a handler that fails does not stop the owner, and the first failure is returned.
        _Check_return_ HRESULT RaiseVectorChanged(_In_ wfc::CollectionChange action, UINT index) override
        {
            if (m_kind == DescriptionsKind::SortDescriptions)
            {
                IFC_RETURN(SealSortDescriptions(action, index));
            }

            const HRESULT hrOwner = NotifyOwner();
            const HRESULT hrRaise = ObservableTrackerCollection<T>::RaiseVectorChanged(action, index);
            IFC_RETURN(hrOwner);
            IFC_RETURN(hrRaise);
            return S_OK;
        }

    private:
        enum class OwnerKind { Source, View, GroupDescription };

        _Check_return_ HRESULT NotifyOwner()
        {
            if (!m_ownerRef)
            {
                return S_OK;
            }

            const bool isSortDescriptions = m_kind == DescriptionsKind::SortDescriptions;
            if (m_ownerKind == OwnerKind::GroupDescription)
            {
                ctl::ComPtr<GroupDescription> spOwner;
                IFC_RETURN(m_ownerRef.As(&spOwner));
                if (spOwner)
                {
                    IFC_RETURN(isSortDescriptions ? spOwner->OnSortDescriptionsChanged() : spOwner->OnGroupNamesChanged());
                }
            }
            else if (m_ownerKind == OwnerKind::View)
            {
                ctl::ComPtr<xaml_data::ICollectionView> spView;
                IFC_RETURN(m_ownerRef.As(&spView));
                if (spView)
                {
                    auto pView = static_cast<VectorCollectionView*>(static_cast<CollectionView*>(spView.Get()));
                    IFC_RETURN(isSortDescriptions ? pView->OnSortDescriptionsChanged() : pView->OnShapingRulesChanged());
                }
            }
            else
            {
                ctl::ComPtr<xaml_data::ICollectionViewSource> spOwner;
                IFC_RETURN(m_ownerRef.As(&spOwner));
                if (spOwner)
                {
                    auto pOwner = spOwner.Cast<CollectionViewSource>();
                    IFC_RETURN(isSortDescriptions ? pOwner->OnSortDescriptionsChanged() : pOwner->OnShapingDescriptionsChanged());
                }
            }

            return S_OK;
        }

        _Check_return_ HRESULT SealSortDescriptions(_In_ wfc::CollectionChange action, UINT index)
        {
            UINT first = index;
            UINT last = index + 1;

            if (action == wfc::CollectionChange_Reset)
            {
                first = 0;
                IFC_RETURN(this->get_Size(&last));
            }
            else if (action != wfc::CollectionChange_ItemInserted && action != wfc::CollectionChange_ItemChanged)
            {
                return S_OK;
            }

            for (UINT i = first; i < last; ++i)
            {
                ctl::ComPtr<IInspectable> spItem;
                IFC_RETURN(this->UntypedGetAt(i, spItem.ReleaseAndGetAddressOf()));
                auto spDescription = ctl::query_interface_cast<SortDescription>(spItem.Get());
                if (spDescription)
                {
                    spDescription->Seal();
                }
            }
            return S_OK;
        }

        ctl::WeakRefPtr m_ownerRef;
        OwnerKind m_ownerKind = OwnerKind::Source;
        DescriptionsKind m_kind = DescriptionsKind::GroupDescriptions;
    };

    template <typename T, typename TOwner>
    _Check_return_ HRESULT CreateShapingDescriptionCollection(_In_ TOwner* pOwner, DescriptionsKind kind, _Outptr_ wfc::IVector<T>** ppCollection)
    {
        ctl::ComPtr<ShapingDescriptionCollection<T>> spCollection;
        IFC_RETURN(ctl::ComObject<ShapingDescriptionCollection<T>>::CreateInstance(spCollection.ReleaseAndGetAddressOf()));
        spCollection->SetKind(kind);
        IFC_RETURN(spCollection->SetOwner(pOwner));
        *ppCollection = spCollection.Detach();
        return S_OK;
    }

    bool IsValidStringComparison(xaml_data::CollectionViewStringComparison value)
    {
        return value >= xaml_data::CollectionViewStringComparison_CurrentCulture && value <= xaml_data::CollectionViewStringComparison_OrdinalIgnoreCase;
    }

    bool IsValidSortDirection(xaml_data::CollectionViewSortDirection value)
    {
        return value == xaml_data::CollectionViewSortDirection_Ascending || value == xaml_data::CollectionViewSortDirection_Descending;
    }

    // Undoes a rejected change. Only the effective value is restored, so a binding or style that produced it stays.
    _Check_return_ HRESULT RestorePreviousValue(_In_ DependencyObject* pOwner, _In_ const PropertyChangedParams& args, _Inout_ bool* pIsRestoring, _In_z_ const WCHAR* pMessage)
    {
        // The old value is never unset here; ClearValue (which drops a binding) is only a fallback.
        ASSERT(!args.m_pOldValue->IsUnset());
        *pIsRestoring = true;
        const HRESULT hr = args.m_pOldValue->IsUnset()
            ? pOwner->ClearValue(args.m_pDP)
            : pOwner->SetValueCore(SetValueParams(args.m_pDP, *args.m_pOldValue), true /* fSetEffectiveValueOnly */);
        *pIsRestoring = false;
        IFC_RETURN(hr);

        if (DebugOutput::IsLoggingForBindingEnabled())
        {
            DebugOutput::LogBindingErrorMessage(StringCchPrintfWWrapper(L"%s\n", pMessage));
        }
        return S_OK;
    }

    // Replaces the contents of a view's descriptor collection with the CollectionViewSource's. A handler of the view's
    // VectorChanged can change pFrom: the copy stops if it shrinks, ignores what it adds, and the change is copied in
    // another pass.
    template <typename TAbi, typename T>
    _Check_return_ HRESULT CopyDescriptions(_In_ wfc::IVector<T>* pFrom, _In_ wfc::IVector<T>* pTo)
    {
        UINT count = 0;

        IFC_RETURN(pTo->get_Size(&count));
        if (count > 0)
        {
            IFC_RETURN(pTo->Clear());
        }

        UINT initialCount = 0;
        IFC_RETURN(pFrom->get_Size(&initialCount));
        for (UINT i = 0; i < initialCount; ++i)
        {
            IFC_RETURN(pFrom->get_Size(&count));
            if (i >= count)
            {
                break;
            }

            ctl::ComPtr<TAbi> spDescription;
            IFC_RETURN(pFrom->GetAt(i, spDescription.ReleaseAndGetAddressOf()));
            IFC_RETURN(pTo->Append(spDescription.Get()));
        }
        return S_OK;
    }

    // Whether pTo holds pFrom's descriptions, the same instances in the same order.
    template <typename TAbi, typename T>
    _Check_return_ HRESULT AreSameDescriptions(_In_ wfc::IVector<T>* pFrom, _In_ wfc::IVector<T>* pTo, _Out_ bool* pIsSame)
    {
        UINT fromCount = 0;
        UINT toCount = 0;

        *pIsSame = false;
        IFC_RETURN(pFrom->get_Size(&fromCount));
        IFC_RETURN(pTo->get_Size(&toCount));
        if (fromCount != toCount)
        {
            return S_OK;
        }

        for (UINT i = 0; i < fromCount; ++i)
        {
            ctl::ComPtr<TAbi> spFrom;
            ctl::ComPtr<TAbi> spTo;
            IFC_RETURN(pFrom->GetAt(i, spFrom.ReleaseAndGetAddressOf()));
            IFC_RETURN(pTo->GetAt(i, spTo.ReleaseAndGetAddressOf()));
            if (!ctl::are_equal(spFrom.Get(), spTo.Get()))
            {
                return S_OK;
            }
        }
        *pIsSame = true;
        return S_OK;
    }

    // Only for a ShapingTargetKind::Framework view.
    VectorCollectionView* AsFrameworkView(_In_ xaml_data::ICollectionView* pView)
    {
        return static_cast<VectorCollectionView*>(static_cast<CollectionView*>(pView));
    }

    // COM identity: an app view may return a delegate through another interface pointer.
    _Check_return_ HRESULT IsSameObject(_In_opt_ IUnknown* pLeft, _In_opt_ IUnknown* pRight, _Out_ bool* pIsSame)
    {
        ctl::ComPtr<IUnknown> spLeft;
        ctl::ComPtr<IUnknown> spRight;

        *pIsSame = pLeft == pRight;
        if (*pIsSame || !pLeft || !pRight)
        {
            return S_OK;
        }

        IFC_RETURN(pLeft->QueryInterface(__uuidof(IUnknown), reinterpret_cast<void**>(spLeft.ReleaseAndGetAddressOf())));
        IFC_RETURN(pRight->QueryInterface(__uuidof(IUnknown), reinterpret_cast<void**>(spRight.ReleaseAndGetAddressOf())));
        *pIsSame = spLeft.Get() == spRight.Get();
        return S_OK;
    }

    // WPF: the live shaping part of CollectionViewSource.ApplyPropertiesToView, for one feature.
    template <typename TCanChange, typename TPutIsLive, typename TGetProperties>
    _Check_return_ HRESULT CopyLiveFeature(
        _In_ xaml_data::ICollectionViewLiveShaping* pLive,
        TCanChange canChange,
        TPutIsLive putIsLive,
        TGetProperties getProperties,
        bool isRequested,
        _In_opt_ wfc::IObservableVector<HSTRING>* pFrom)
    {
        BOOLEAN canChangeLive = FALSE;
        ctl::ComPtr<IInspectable> spBoxed;
        ctl::ComPtr<wf::IReference<bool>> spIsLive;
        ctl::ComPtr<wfc::IObservableVector<HSTRING>> spProperties;
        ctl::ComPtr<wfc::IVector<HSTRING>> spPropertyList;
        UINT count = 0;

        IFC_RETURN((pLive->*canChange)(&canChangeLive));
        if (!canChangeLive)
        {
            return S_OK;
        }

        IFC_RETURN(PropertyValue::CreateFromBoolean(isRequested, &spBoxed));
        IFC_RETURN(spBoxed.As(&spIsLive));
        IFC_RETURN((pLive->*putIsLive)(spIsLive.Get()));

        IFC_RETURN((pLive->*getProperties)(spProperties.ReleaseAndGetAddressOf()));
        IFCEXPECT_RETURN(spProperties);
        IFC_RETURN(spProperties.As(&spPropertyList));
        IFC_RETURN(spPropertyList->Clear());

        if (isRequested && pFrom)
        {
            // A handler of the view's list can change pFrom: the copy stops if it shrinks (as CopyDescriptions).
            ctl::ComPtr<wfc::IVector<HSTRING>> spFromList;
            UINT initialCount = 0;
            IFC_RETURN(ctl::do_query_interface(spFromList, pFrom));
            IFC_RETURN(spFromList->get_Size(&initialCount));
            for (UINT i = 0; i < initialCount; ++i)
            {
                IFC_RETURN(spFromList->get_Size(&count));
                if (i >= count)
                {
                    break;
                }

                wrl_wrappers::HString path;
                IFC_RETURN(spFromList->GetAt(i, path.GetAddressOf()));
                IFC_RETURN(spPropertyList->Append(path.Get()));
            }
        }
        return S_OK;
    }
}

_Check_return_ HRESULT SortDescriptionFactory::CreateInstanceWithPropertyNameAndDirectionImpl(
    _In_opt_ HSTRING propertyName,
    xaml_data::CollectionViewSortDirection direction,
    _Outptr_ xaml_data::ISortDescription** ppInstance)
{
    ctl::ComPtr<SortDescription> spDescription;

    IFCEXPECTRC_RETURN(IsValidSortDirection(direction), E_INVALIDARG);

    IFC_RETURN(ctl::make(&spDescription));
    IFC_RETURN(spDescription->put_PropertyName(propertyName));
    IFC_RETURN(spDescription->put_Direction(direction));
    IFC_RETURN(spDescription.CopyTo(ppInstance));
    return S_OK;
}

_Check_return_ HRESULT SortDescription::CheckNotSealed()
{
    if (m_isSealed)
    {
        static constexpr WCHAR c_message[] = L"A SortDescription cannot be changed once a SortDescriptions collection holds it.";
        IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_message) - 1, c_message));
    }
    return S_OK;
}

_Check_return_ HRESULT SortDescription::get_PropertyNameImpl(_Out_ HSTRING* pValue)
{
    IFC_RETURN(GetValueByKnownIndex(KnownPropertyIndex::SortDescription_PropertyName, pValue));
    return S_OK;
}

_Check_return_ HRESULT SortDescription::put_PropertyNameImpl(_In_opt_ HSTRING value)
{
    IFC_RETURN(CheckNotSealed());
    IFC_RETURN(SetValueByKnownIndex(KnownPropertyIndex::SortDescription_PropertyName, value));
    return S_OK;
}

_Check_return_ HRESULT SortDescription::get_DirectionImpl(_Out_ xaml_data::CollectionViewSortDirection* pValue)
{
    IFC_RETURN(GetValueByKnownIndex(KnownPropertyIndex::SortDescription_Direction, pValue));
    return S_OK;
}

_Check_return_ HRESULT SortDescription::put_DirectionImpl(xaml_data::CollectionViewSortDirection value)
{
    IFCEXPECTRC_RETURN(IsValidSortDirection(value), E_INVALIDARG);
    IFC_RETURN(CheckNotSealed());
    IFC_RETURN(SetValueByKnownIndex(KnownPropertyIndex::SortDescription_Direction, value));
    return S_OK;
}

_Check_return_ HRESULT SortDescription::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(SortDescriptionGenerated::OnPropertyChanged2(args));

    const auto index = args.m_pDP->GetIndex();
    if (m_isRestoringValue || (index != KnownPropertyIndex::SortDescription_PropertyName && index != KnownPropertyIndex::SortDescription_Direction))
    {
        return S_OK;
    }

    bool isValid = true;
    if (index == KnownPropertyIndex::SortDescription_Direction)
    {
        xaml_data::CollectionViewSortDirection direction = xaml_data::CollectionViewSortDirection_Ascending;
        IFC_RETURN(get_Direction(&direction));
        isValid = IsValidSortDirection(direction);
    }

    if (!m_isSealed && isValid)
    {
        return S_OK;
    }

    // Only markup, a binding or a style reaches here (the setters check first): undo rather than fail the binding. A
    // property changed callback of the restore can set the property again, unseen above: that is undone too.
    const WCHAR* pMessage = isValid
        ? L"A SortDescription cannot be changed once a SortDescriptions collection holds it; the change was undone."
        : L"SortDescription.Direction must be Ascending or Descending; the change was undone.";
    constexpr UINT c_maxRestores = 8;
    for (UINT pass = 0; pass < c_maxRestores; ++pass)
    {
        bool isRejected = false;
        IFC_RETURN(RestorePreviousValue(this, args, &m_isRestoringValue, pMessage));

        if (index == KnownPropertyIndex::SortDescription_Direction)
        {
            xaml_data::CollectionViewSortDirection direction = xaml_data::CollectionViewSortDirection_Ascending;
            uint32_t previous = 0;
            IFC_RETURN(get_Direction(&direction));
            isRejected = !IsValidSortDirection(direction) ||
                (m_isSealed && SUCCEEDED(args.m_pOldValue->GetEnum(previous)) && static_cast<uint32_t>(direction) != previous);
        }
        else if (m_isSealed)
        {
            wrl_wrappers::HString name;
            wrl_wrappers::HString previous;
            IFC_RETURN(get_PropertyName(name.GetAddressOf()));
            if (SUCCEEDED(CValueBoxer::UnboxValue(args.m_pOldValue, previous.GetAddressOf())))
            {
                INT32 comparison = 0;
                IFC_RETURN(WindowsCompareStringOrdinal(name.Get(), previous.Get(), &comparison));
                isRejected = (comparison != 0);
            }
        }

        if (!isRejected)
        {
            break;
        }
    }
    return S_OK;
}

_Check_return_ HRESULT PropertyGroupDescriptionFactory::CreateInstanceWithPropertyNameImpl(
    _In_opt_ HSTRING propertyName,
    _Outptr_ xaml_data::IPropertyGroupDescription** ppInstance)
{
    IFC_RETURN(CreateInstanceWithConverterAndStringComparisonImpl(propertyName, nullptr /* pConverter */, xaml_data::CollectionViewStringComparison_Ordinal, ppInstance));
    return S_OK;
}

_Check_return_ HRESULT PropertyGroupDescriptionFactory::CreateInstanceWithConverterImpl(
    _In_opt_ HSTRING propertyName,
    _In_opt_ xaml_data::IValueConverter* pConverter,
    _Outptr_ xaml_data::IPropertyGroupDescription** ppInstance)
{
    IFC_RETURN(CreateInstanceWithConverterAndStringComparisonImpl(propertyName, pConverter, xaml_data::CollectionViewStringComparison_Ordinal, ppInstance));
    return S_OK;
}

_Check_return_ HRESULT PropertyGroupDescriptionFactory::CreateInstanceWithConverterAndStringComparisonImpl(
    _In_opt_ HSTRING propertyName,
    _In_opt_ xaml_data::IValueConverter* pConverter,
    xaml_data::CollectionViewStringComparison stringComparison,
    _Outptr_ xaml_data::IPropertyGroupDescription** ppInstance)
{
    ctl::ComPtr<PropertyGroupDescription> spDescription;

    IFCEXPECTRC_RETURN(IsValidStringComparison(stringComparison), E_INVALIDARG);

    IFC_RETURN(ctl::make(&spDescription));
    IFC_RETURN(spDescription->put_PropertyName(propertyName));
    IFC_RETURN(spDescription->put_Converter(pConverter));
    IFC_RETURN(spDescription->put_StringComparison(stringComparison));
    IFC_RETURN(spDescription.CopyTo(ppInstance));
    return S_OK;
}

// A change to PropertyName, Converter or StringComparison regroups.
_Check_return_ HRESULT PropertyGroupDescription::get_StringComparisonImpl(_Out_ xaml_data::CollectionViewStringComparison* pValue)
{
    IFC_RETURN(GetValueByKnownIndex(KnownPropertyIndex::PropertyGroupDescription_StringComparison, pValue));
    return S_OK;
}

_Check_return_ HRESULT PropertyGroupDescription::put_StringComparisonImpl(xaml_data::CollectionViewStringComparison value)
{
    IFCEXPECTRC_RETURN(IsValidStringComparison(value), E_INVALIDARG);
    IFC_RETURN(SetValueByKnownIndex(KnownPropertyIndex::PropertyGroupDescription_StringComparison, value));
    return S_OK;
}

_Check_return_ HRESULT PropertyGroupDescription::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(PropertyGroupDescriptionGenerated::OnPropertyChanged2(args));

    switch (args.m_pDP->GetIndex())
    {
    case KnownPropertyIndex::PropertyGroupDescription_StringComparison:
        {
            if (m_isRestoringValue)
            {
                return S_OK;
            }

            xaml_data::CollectionViewStringComparison value = xaml_data::CollectionViewStringComparison_Ordinal;
            IFC_RETURN(get_StringComparison(&value));
            if (!IsValidStringComparison(value))
            {
                uint32_t previous = 0;
                const bool hasPrevious = SUCCEEDED(args.m_pOldValue->GetEnum(previous));
                IFC_RETURN(RestorePreviousValue(this, args, &m_isRestoringValue,
                    L"PropertyGroupDescription.StringComparison is not a CollectionViewStringComparison; the change was undone."));

                // A property changed callback of the restore can set a valid value, unseen above: it is applied.
                IFC_RETURN(get_StringComparison(&value));
                if ((hasPrevious && static_cast<uint32_t>(value) == previous) || !IsValidStringComparison(value))
                {
                    return S_OK;
                }
            }
            IFC_RETURN(OnPropertiesChanged({ L"StringComparison" }));
        }
        break;

    case KnownPropertyIndex::PropertyGroupDescription_PropertyName:
        IFC_RETURN(OnPropertiesChanged({ L"PropertyName" }));
        break;

    case KnownPropertyIndex::PropertyGroupDescription_Converter:
        IFC_RETURN(OnPropertiesChanged({ L"Converter" }));
        break;

    default:
        break;
    }

    return S_OK;
}

_Check_return_ HRESULT PropertyGroupDescription::GroupNameFromItemCoreImpl(_In_opt_ IInspectable* pItem, INT level, _In_opt_ HSTRING culture, _Outptr_result_maybenull_ IInspectable** ppResult)
{
    wrl_wrappers::HString propertyName;
    ctl::ComPtr<xaml_data::IValueConverter> spConverter;

    IFC_RETURN(get_PropertyName(propertyName.GetAddressOf()));
    IFC_RETURN(get_Converter(spConverter.ReleaseAndGetAddressOf()));
    IFC_RETURN(ShapingGroupNameFromProperty(propertyName.Get(), spConverter.Get(), pItem, level, culture, ppResult));
    return S_OK;
}

_Check_return_ HRESULT PropertyGroupDescription::NamesMatchCoreImpl(_In_opt_ IInspectable* pGroupName, _In_opt_ IInspectable* pItemName, _Out_ BOOLEAN* pResult)
{
    xaml_data::CollectionViewStringComparison comparison = xaml_data::CollectionViewStringComparison_Ordinal;
    bool isMatch = false;

    IFC_RETURN(get_StringComparison(&comparison));
    IFC_RETURN(ShapingNamesMatch(comparison, pGroupName, pItemName, &isMatch));
    *pResult = isMatch;
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::GetDefaultValue2(_In_ const CDependencyProperty* pDP, _Out_ CValue* pValue)
{
    if (pDP->GetIndex() == KnownPropertyIndex::GroupDescription_SortDescriptions)
    {
        ctl::ComPtr<wfc::IObservableVector<xaml_data::SortDescription*>> spValue;
        IFC_RETURN(get_SortDescriptionsImpl(spValue.ReleaseAndGetAddressOf()));
        pValue->SetIInspectableAddRef(spValue.Get());
        return S_OK;
    }

    if (pDP->GetIndex() == KnownPropertyIndex::GroupDescription_GroupNames)
    {
        ctl::ComPtr<wfc::IObservableVector<IInspectable*>> spValue;
        IFC_RETURN(get_GroupNamesImpl(spValue.ReleaseAndGetAddressOf()));
        pValue->SetIInspectableAddRef(spValue.Get());
        return S_OK;
    }

    IFC_RETURN(GroupDescriptionGenerated::GetDefaultValue2(pDP, pValue));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::get_GroupNamesImpl(_Outptr_ wfc::IObservableVector<IInspectable*>** ppValue)
{
    if (!m_tpGroupNames)
    {
        ctl::ComPtr<wfc::IVector<IInspectable*>> spCollection;
        IFC_RETURN(CreateShapingDescriptionCollection<IInspectable*>(this, DescriptionsKind::GroupNames, spCollection.ReleaseAndGetAddressOf()));
        SetPtrValue(m_tpGroupNames, spCollection.Get());
    }

    IFC_RETURN(m_tpGroupNames.CopyTo(ppValue));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::get_SortDescriptionsImpl(_Outptr_ wfc::IObservableVector<xaml_data::SortDescription*>** ppValue)
{
    if (!m_tpSortDescriptions)
    {
        ctl::ComPtr<wfc::IVector<xaml_data::SortDescription*>> spCollection;
        IFC_RETURN(CreateShapingDescriptionCollection<xaml_data::SortDescription*>(this, DescriptionsKind::SortDescriptions, spCollection.ReleaseAndGetAddressOf()));
        SetPtrValue(m_tpSortDescriptions, spCollection.Get());
    }

    IFC_RETURN(m_tpSortDescriptions.CopyTo(ppValue));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::get_CustomSortImpl(_Outptr_result_maybenull_ xaml_data::ICollectionViewComparer** ppValue)
{
    IFC_RETURN(m_tpCustomSort.CopyTo(ppValue));
    return S_OK;
}

// A CustomSort replaces the SortDescriptions, and adding a SortDescription drops the CustomSort (as in WPF).
_Check_return_ HRESULT GroupDescription::put_CustomSortImpl(_In_opt_ xaml_data::ICollectionViewComparer* pValue)
{
    UINT sortCount = 0;

    if (m_tpSortDescriptions)
    {
        IFC_RETURN(m_tpSortDescriptions->get_Size(&sortCount));
    }

    // Setting the same CustomSort with no SortDescriptions to clear is not a change.
    bool isSame = false;
    IFC_RETURN(IsSameObject(pValue, m_tpCustomSort.Get(), &isSame));
    if (isSame && sortCount == 0)
    {
        return S_OK;
    }

    SetPtrValue(m_tpCustomSort, pValue);

    if (sortCount > 0)
    {
        m_isApplyingCustomSort = true;
        HRESULT hr = m_tpSortDescriptions->Clear();
        m_isApplyingCustomSort = false;
        IFC_RETURN(hr);
        IFC_RETURN(OnPropertiesChanged({ L"SortDescriptions", L"CustomSort" }));
        return S_OK;
    }

    IFC_RETURN(OnPropertiesChanged({ L"CustomSort" }));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::GroupNameFromItemImpl(_In_opt_ IInspectable* pItem, INT level, _In_opt_ HSTRING culture, _Outptr_result_maybenull_ IInspectable** ppResult)
{
    IFC_RETURN(GroupNameFromItemCoreProtected(pItem, level, culture, ppResult));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::NamesMatchImpl(_In_opt_ IInspectable* pGroupName, _In_opt_ IInspectable* pItemName, _Out_ BOOLEAN* pResult)
{
    IFC_RETURN(NamesMatchCoreProtected(pGroupName, pItemName, pResult));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::GroupNameFromItemCoreImpl(_In_opt_ IInspectable* pItem, INT level, _In_opt_ HSTRING culture, _Outptr_result_maybenull_ IInspectable** ppResult)
{
    *ppResult = nullptr;
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::NamesMatchCoreImpl(_In_opt_ IInspectable* pGroupName, _In_opt_ IInspectable* pItemName, _Out_ BOOLEAN* pResult)
{
    bool isMatch = false;
    IFC_RETURN(ShapingNamesMatch(xaml_data::CollectionViewStringComparison_Ordinal, pGroupName, pItemName, &isMatch));
    *pResult = isMatch;
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::OnSortDescriptionsChanged()
{
    UINT sortCount = 0;

    if (m_isApplyingCustomSort)
    {
        return S_OK;
    }

    IFC_RETURN(m_tpSortDescriptions->get_Size(&sortCount));
    if (sortCount > 0 && m_tpCustomSort)
    {
        m_tpCustomSort.Clear();
        IFC_RETURN(OnPropertiesChanged({ L"CustomSort", L"SortDescriptions" }));
        return S_OK;
    }

    IFC_RETURN(OnPropertiesChanged({ L"SortDescriptions" }));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::OnGroupNamesChanged()
{
    IFC_RETURN(OnPropertiesChanged({ L"GroupNames" }));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::AddOwner(_In_ VectorCollectionView* pView)
{
    bool isOwner = false;

    m_owners.erase(std::remove_if(m_owners.begin(), m_owners.end(), [pView, &isOwner](ctl::WeakRefPtr& ownerRef)
    {
        ctl::ComPtr<xaml_data::ICollectionView> spOwner;
        if (FAILED(ownerRef.As(&spOwner)) || !spOwner)
        {
            return true;
        }
        isOwner = isOwner || (static_cast<CollectionView*>(spOwner.Get()) == static_cast<CollectionView*>(pView));
        return false;
    }), m_owners.end());

    if (!isOwner)
    {
        ctl::WeakRefPtr ownerRef;
        IFC_RETURN(ctl::AsWeak(static_cast<CollectionView*>(pView), &ownerRef));
        m_owners.push_back(std::move(ownerRef));
    }

    return S_OK;
}

// WPF: GroupDescription.OnPropertyChanged, which a derived class calls when its grouping changes. The views that group
// by this regroup, then PropertyChanged is raised, which an app's own view can follow.
_Check_return_ HRESULT GroupDescription::OnPropertyChangedImpl(_In_opt_ xaml_data::IPropertyChangedEventArgs* pArgs)
{
    IFC_RETURN(NotifyOwners());
    IFC_RETURN(RaisePropertyChangedEvent(pArgs));
    return S_OK;
}

// The views are told once for the change, however many properties it changed.
_Check_return_ HRESULT GroupDescription::OnPropertiesChanged(std::initializer_list<const WCHAR*> names)
{
    IFC_RETURN(NotifyOwners());
    for (const WCHAR* pName : names)
    {
        ctl::ComPtr<PropertyChangedEventArgs> spArgs;
        wrl_wrappers::HString propertyName;
        IFC_RETURN(ctl::make(&spArgs));
        IFC_RETURN(propertyName.Set(pName));
        IFC_RETURN(spArgs->put_PropertyName(propertyName.Get()));
        IFC_RETURN(RaisePropertyChangedEvent(spArgs.Get()));
    }
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::RaisePropertyChangedEvent(_In_opt_ xaml_data::IPropertyChangedEventArgs* pArgs)
{
    PropertyChangedEventSourceType* pEventSource = nullptr;
    IFC_RETURN(GetPropertyChangedEventSourceNoRef(&pEventSource));
    IFC_RETURN(pEventSource->Raise(ctl::as_iinspectable(this), pArgs));
    return S_OK;
}

_Check_return_ HRESULT GroupDescription::NotifyOwners()
{
    std::vector<ctl::ComPtr<xaml_data::ICollectionView>> owners;

    for (auto& ownerRef : m_owners)
    {
        ctl::ComPtr<xaml_data::ICollectionView> spOwner;
        IFC_RETURN(ownerRef.As(&spOwner));
        if (spOwner)
        {
            owners.push_back(std::move(spOwner));
        }
    }

    for (const auto& spOwner : owners)
    {
        IFC_RETURN(static_cast<VectorCollectionView*>(static_cast<CollectionView*>(spOwner.Get()))->OnGroupDescriptionChanged(this));
    }

    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::EnsureShapingDescriptions()
{
    if (!m_tpSortDescriptions)
    {
        ctl::ComPtr<wfc::IVector<xaml_data::SortDescription*>> spCollection;
        IFC_RETURN(CreateShapingDescriptionCollection<xaml_data::SortDescription*>(this, DescriptionsKind::SortDescriptions, spCollection.ReleaseAndGetAddressOf()));
        SetPtrValue(m_tpSortDescriptions, spCollection.Get());
    }

    if (!m_tpGroupDescriptions)
    {
        ctl::ComPtr<wfc::IVector<xaml_data::GroupDescription*>> spCollection;
        IFC_RETURN(CreateShapingDescriptionCollection<xaml_data::GroupDescription*>(this, DescriptionsKind::GroupDescriptions, spCollection.ReleaseAndGetAddressOf()));
        SetPtrValue(m_tpGroupDescriptions, spCollection.Get());
    }

    return S_OK;
}

// Creates the read-only descriptor collections (which markup can fill) the first time they are read.
_Check_return_ HRESULT CollectionViewSource::GetDefaultValue2(_In_ const CDependencyProperty* pDP, _Out_ CValue* pValue)
{
    ctl::ComPtr<IInspectable> spValue;

    switch (pDP->GetIndex())
    {
    case KnownPropertyIndex::CollectionViewSource_SortDescriptions:
        {
            ctl::ComPtr<wfc::IObservableVector<xaml_data::SortDescription*>> spCollection;
            IFC_RETURN(get_SortDescriptionsImpl(spCollection.ReleaseAndGetAddressOf()));
            IFC_RETURN(spCollection.As(&spValue));
        }
        break;

    case KnownPropertyIndex::CollectionViewSource_GroupDescriptions:
        {
            ctl::ComPtr<wfc::IObservableVector<xaml_data::GroupDescription*>> spCollection;
            IFC_RETURN(get_GroupDescriptionsImpl(spCollection.ReleaseAndGetAddressOf()));
            IFC_RETURN(spCollection.As(&spValue));
        }
        break;

    case KnownPropertyIndex::CollectionViewSource_LiveSortingProperties:
    case KnownPropertyIndex::CollectionViewSource_LiveFilteringProperties:
    case KnownPropertyIndex::CollectionViewSource_LiveGroupingProperties:
        {
            IFC_RETURN(EnsureLiveShapingProperties());
            auto pIndex = pDP->GetIndex();
            auto& spCollection = (pIndex == KnownPropertyIndex::CollectionViewSource_LiveSortingProperties) ? m_spLiveSortingProperties
                : (pIndex == KnownPropertyIndex::CollectionViewSource_LiveFilteringProperties) ? m_spLiveFilteringProperties : m_spLiveGroupingProperties;
            IFC_RETURN(spCollection.As(&spValue));
        }
        break;

    default:
        IFC_RETURN(CollectionViewSourceGenerated::GetDefaultValue2(pDP, pValue));
        return S_OK;
    }

    pValue->SetIInspectableAddRef(spValue.Get());
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::GetLiveShapingRequests(_Out_ bool* pIsLiveSorting, _Out_ bool* pIsLiveFiltering, _Out_ bool* pIsLiveGrouping)
{
    BOOLEAN isLiveSorting = FALSE;
    BOOLEAN isLiveFiltering = FALSE;
    BOOLEAN isLiveGrouping = FALSE;

    IFC_RETURN(get_IsLiveSortingRequested(&isLiveSorting));
    IFC_RETURN(get_IsLiveFilteringRequested(&isLiveFiltering));
    IFC_RETURN(get_IsLiveGroupingRequested(&isLiveGrouping));
    *pIsLiveSorting = !!isLiveSorting;
    *pIsLiveFiltering = !!isLiveFiltering;
    *pIsLiveGrouping = !!isLiveGrouping;
    return S_OK;
}

// WPF: ApplyPropertiesToView. The rules are copied into the view's own collections, and again whenever they change
// here; changes made on the view do not flow back. An app view is reached through ICollectionViewShaping and
// ICollectionViewLiveShaping only.
_Check_return_ HRESULT CollectionViewSource::ApplyPropertiesToView(_In_ xaml_data::ICollectionView* pView, ShapingTargetKind kind)
{
    ctl::ComPtr<xaml_data::ICollectionViewShaping> spShaping;

    IFC_RETURN(EnsureShapingDescriptions());
    SetPtrValue(m_tpShapingView, pView);
    m_shapingTargetKind = kind;
    m_tpForwardedCustomSort.Clear();
    m_forwardedCulture.Release();
    m_isRefreshPending = false;

    if (kind == ShapingTargetKind::Framework)
    {
        IFC_RETURN(AsFrameworkView(pView)->EnableShaping());
    }

    // A deferral app code opened while the view was created defers the view too. A factory's view runs app code in
    // DeferRefresh: its deferral is kept only while this still shapes that view and holds none, else it is closed.
    if (m_deferRefreshLevel > 0)
    {
        Microsoft::WRL::ComPtr<wf::IClosable> spViewDeferral;
        IFC_RETURN(ctl::do_query_interface(spShaping, pView));
        IFC_RETURN(spShaping->DeferRefresh(spViewDeferral.ReleaseAndGetAddressOf()));
        const bool isTarget = m_tpShapingView.Get() == pView;
        if (isTarget && m_deferRefreshLevel > 0 && !m_spViewDeferral)
        {
            m_spViewDeferral = std::move(spViewDeferral);
        }
        else if (spViewDeferral)
        {
            IFC_RETURN(spViewDeferral->Close());
        }
        if (!isTarget)
        {
            return S_OK;
        }
    }

    // A copy still running into a replaced view must not hold this one back.
    const bool wasApplyingToView = std::exchange(m_isApplyingToView, false);
    auto restore = wil::scope_exit([this, wasApplyingToView]() noexcept { m_isApplyingToView = wasApplyingToView; });
    m_isCopyPending = true;
    m_isFilterStale = true;
    IFC_RETURN(FlushPendingRules(true /* isNewView */));
    return S_OK;
}

// A replaced view keeps the rules it has, including its Filter from here (WPF).
_Check_return_ HRESULT CollectionViewSource::DetachShapingView()
{
    m_tpLiveShapingView.Clear();
    m_isLiveShapingPending = false;

    if (!m_tpShapingView)
    {
        return S_OK;
    }

    m_tpShapingView.Clear();
    m_shapingTargetKind = ShapingTargetKind::None;
    m_tpForwardedCustomSort.Clear();
    m_forwardedCulture.Release();
    m_isCopyPending = false;

    if (auto spViewDeferral = std::move(m_spViewDeferral))
    {
        IFC_RETURN(spViewDeferral->Close());
    }
    return S_OK;
}

// Raises the Filter event of the CollectionViewSource, while it lives and has handlers; otherwise accepts the item.
_Check_return_ HRESULT CollectionViewSource::EnsureFilterWrapper()
{
    if (m_spFilterWrapper)
    {
        return S_OK;
    }

    ctl::WeakRefPtr weakThis;
    IFC_RETURN(ctl::AsWeak(this, &weakThis));
    auto spWrapper = wrl::Callback<wrl::Implements<wrl::RuntimeClassFlags<wrl::ClassicCom>, xaml_data::ICollectionViewFilter, wrl::FtmBase>>(
        [weakThis](_In_opt_ IInspectable* pItem, _Out_ boolean* pIsAccepted) mutable -> HRESULT
        {
            *pIsAccepted = TRUE;
            ctl::ComPtr<xaml_data::ICollectionViewSource> spThis;
            IFC_RETURN(weakThis.As(&spThis));
            if (!spThis)
            {
                return S_OK;
            }

            auto pThis = spThis.Cast<CollectionViewSource>();
            IFC_RETURN(pThis->CheckThread());
            if (IFilterEventSource* pEvents = pThis->GetFilterEventsIfHandled())
            {
                ctl::ComPtr<IFilterEventSource> spEvents(pEvents);
                bool isAccepted = true;
                IFC_RETURN(RaiseFilterEvent(spEvents.Get(), ctl::as_iinspectable(pThis), pItem, &isAccepted));
                *pIsAccepted = isAccepted;
            }
            return S_OK;
        });
    IFCOOMFAILFAST(spWrapper.Get());
    IFC_RETURN(spWrapper.CopyTo(m_spFilterWrapper.ReleaseAndGetAddressOf()));
    return S_OK;
}

// Copies the rules into View or, while there is none, creates a View that can shape if needed.
_Check_return_ HRESULT CollectionViewSource::OnRulesChanged(UINT rules)
{
#ifdef MUX_PRERELEASE
    ctl::ComPtr<IInspectable> spSource;
    bool isShapingRequested = false;

    if (rules & c_filterRules)
    {
        m_isFilterStale = true;
    }

    if (m_tpShapingView)
    {
        IFC_RETURN(ForwardRulesToView());
        return S_OK;
    }

    if ((rules & c_liveRules) != 0 && m_tpLiveShapingView)
    {
        m_isLiveShapingPending = true;
        if (m_deferRefreshLevel == 0 && !m_isApplyingLiveShaping)
        {
            IFC_RETURN(FlushPendingLiveShaping());
        }
        return S_OK;
    }

    // Culture and live shaping alone shape nothing.
    if ((rules & (c_sortRules | c_groupRules | c_filterRules)) == 0)
    {
        return S_OK;
    }

    if (m_deferRefreshLevel > 0)
    {
        m_isRefreshPending = true;
        return S_OK;
    }

    // A View over an IIterable or IVectorView source cannot shape; it is replaced by one that can.
    IFC_RETURN(get_Source(spSource.ReleaseAndGetAddressOf()));
    if (!spSource)
    {
        return S_OK;
    }

    // A factory's view that was not published (a rule it cannot apply, or its creation failed) is created again, and
    // the view's own Can* decide the rules; with no rule left it is published.
    if (m_isFactoryViewPending && ctl::is<xaml_data::ICollectionViewFactory>(spSource.Get()))
    {
        IFC_RETURN(EnsureView(spSource.Get()));
        return S_OK;
    }

    IFC_RETURN(CheckShapingSupported(spSource.Get()));
    IFC_RETURN(IsShapingRequested(spSource.Get(), &isShapingRequested));
    if (!isShapingRequested)
    {
        return S_OK;
    }

    IFC_RETURN(EnsureView(spSource.Get()));
#else
    UNREFERENCED_PARAMETER(rules);
#endif
    return S_OK;
}

// WPF: OnForwardedPropertyChanged. Every rule is copied, so a sort, group, Filter or Culture set on the view itself is
// replaced by this one's. While deferred or while a copy runs app code, the copy waits.
_Check_return_ HRESULT CollectionViewSource::ForwardRulesToView()
{
    m_isCopyPending = true;
    if (m_deferRefreshLevel > 0 || m_isApplyingToView)
    {
        return S_OK;
    }

    IFC_RETURN(FlushPendingRules());
    return S_OK;
}

// pIsRecomputed: a copy wrote a rule into an app view under its deferral, whose close recomputed it.
_Check_return_ HRESULT CollectionViewSource::FlushPendingRules(bool isNewView, _Out_opt_ bool* pIsRecomputed)
{
    // Bounds a handler that changes the rules on every copy.
    constexpr UINT c_maxPasses = 8;

    if (pIsRecomputed)
    {
        *pIsRecomputed = false;
    }

    if (m_isApplyingToView)
    {
        return S_OK;
    }

    m_isApplyingToView = true;
    auto done = wil::scope_exit([this]() noexcept { m_isApplyingToView = false; });
    for (UINT pass = 0; m_isCopyPending && (m_deferRefreshLevel == 0 || isNewView); ++pass)
    {
        ctl::ComPtr<xaml_data::ICollectionView> spView = m_tpShapingView.Get();
        const ShapingTargetKind kind = m_shapingTargetKind;
        m_isCopyPending = false;
        if (!spView)
        {
            break;
        }

        if (pass == c_maxPasses)
        {
            m_isCopyPending = true;
            static constexpr WCHAR c_message[] = L"A handler changed the CollectionViewSource's rules each time they were copied to its View, so the copying stopped.";
            IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_message) - 1, c_message));
        }

        bool isRuleWritten = false;
        const HRESULT hr = CopyRulesToView(spView.Get(), kind, &isRuleWritten);
        // A failed copy is made again, unless a newer view already got every rule.
        if (FAILED(hr) && m_tpShapingView.Get() == spView.Get())
        {
            m_isCopyPending = true;
        }
        IFC_RETURN(hr);
        if (pIsRecomputed && isRuleWritten && kind == ShapingTargetKind::App)
        {
            *pIsRecomputed = true;
        }
    }
    return S_OK;
}

// WPF: ApplyPropertiesToView, under one deferral of the view so it recomputes once. A rule the view already has is not
// written again, and a view that has them all is not deferred, so it does not recompute; a VectorCollectionView then
// catches up on live shaping incrementally, and an app view is deferred only while it can change a live feature. A rule
// the view cannot apply is an error (WPF: CannotSortView, CannotGroupView, CannotFilterView); a live feature it cannot
// change is skipped. pIsRuleWritten: a culture, sort, group or Filter was written into the view under its deferral.
_Check_return_ HRESULT CollectionViewSource::CopyRulesToView(_In_ xaml_data::ICollectionView* pView, ShapingTargetKind kind, _Out_ bool* pIsRuleWritten)
{
    ctl::ComPtr<xaml_data::ICollectionViewShaping> spShaping;
    ctl::ComPtr<wf::IClosable> spDeferral;
    const bool isFrameworkView = kind == ShapingTargetKind::Framework;

    *pIsRuleWritten = false;
    IFC_RETURN(ctl::do_query_interface(spShaping, pView));

    const HRESULT hr = [&]() -> HRESULT
    {
        // App code run here may replace View, which then has every rule; the rest of this copy is dropped.
        auto isReplaced = [&]() { return m_tpShapingView.Get() != pView; };

        // Defers the view before its first write.
        auto beginWrite = [&]() -> HRESULT
        {
            if (!spDeferral)
            {
                IFC_RETURN(spShaping->DeferRefresh(spDeferral.ReleaseAndGetAddressOf()));
                IFCPTR_RETURN(spDeferral);
            }
            return S_OK;
        };

        // Culture. As in WPF, an unset Culture leaves the view's own, unless the view still has the one from here.
        {
            wrl_wrappers::HString culture;
            wrl_wrappers::HString viewCulture;
            INT32 comparison = 0;
            IFC_RETURN(get_Culture(culture.GetAddressOf()));
            IFC_RETURN(spShaping->get_Culture(viewCulture.GetAddressOf()));
            if (isReplaced())
            {
                return S_OK;
            }
            if (!WindowsIsStringEmpty(culture.Get()))
            {
                IFC_RETURN(WindowsCompareStringOrdinal(viewCulture.Get(), culture.Get(), &comparison));
                if (comparison != 0)
                {
                    IFC_RETURN(beginWrite());
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                    IFC_RETURN(spShaping->put_Culture(culture.Get()));
                    *pIsRuleWritten = true;
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                }
                IFC_RETURN(m_forwardedCulture.Set(culture.Get()));
            }
            else if (!WindowsIsStringEmpty(m_forwardedCulture.Get()))
            {
                IFC_RETURN(WindowsCompareStringOrdinal(viewCulture.Get(), m_forwardedCulture.Get(), &comparison));
                if (comparison == 0)
                {
                    IFC_RETURN(beginWrite());
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                    IFC_RETURN(spShaping->put_Culture(nullptr));
                    *pIsRuleWritten = true;
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                }
                m_forwardedCulture.Release();
            }
        }

        // Sort.
        {
            BOOLEAN canSort = FALSE;
            IFC_RETURN(spShaping->get_CanSort(&canSort));
            if (isReplaced())
            {
                return S_OK;
            }
            if (canSort)
            {
                ctl::ComPtr<wfc::IObservableVector<xaml_data::SortDescription*>> spViewSorts;
                ctl::ComPtr<wfc::IVector<xaml_data::SortDescription*>> spViewSortList;
                bool isSame = false;
                IFC_RETURN(spShaping->get_SortDescriptions(spViewSorts.ReleaseAndGetAddressOf()));
                IFC_RETURN(spViewSorts.As(&spViewSortList));
                IFC_RETURN((AreSameDescriptions<xaml_data::ISortDescription>(m_tpSortDescriptions.Get(), spViewSortList.Get(), &isSame)));
                if (isReplaced())
                {
                    return S_OK;
                }
                if (!isSame)
                {
                    IFC_RETURN(beginWrite());
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                    // A sealed SortDescription cannot change, so the view holds the same instances.
                    IFC_RETURN((CopyDescriptions<xaml_data::ISortDescription>(m_tpSortDescriptions.Get(), spViewSortList.Get())));
                    *pIsRuleWritten = true;
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                }

                // Clearing CustomSort here clears the view's only if it came from here.
                ctl::ComPtr<xaml_data::ICollectionViewComparer> spCustomSort = m_tpCustomSort.Get();
                ctl::ComPtr<xaml_data::ICollectionViewComparer> spForwarded = m_tpForwardedCustomSort.Get();
                if (spCustomSort || spForwarded)
                {
                    ctl::ComPtr<xaml_data::ICollectionViewComparer> spViewCustomSort;
                    bool isViewCustomSort = false;
                    IFC_RETURN(spShaping->get_CustomSort(spViewCustomSort.ReleaseAndGetAddressOf()));
                    IFC_RETURN(IsSameObject(spViewCustomSort.Get(), spCustomSort ? spCustomSort.Get() : spForwarded.Get(), &isViewCustomSort));
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                    if (spCustomSort ? !isViewCustomSort : isViewCustomSort)
                    {
                        IFC_RETURN(beginWrite());
                        if (isReplaced())
                        {
                            return S_OK;
                        }
                        IFC_RETURN(spShaping->put_CustomSort(spCustomSort.Get()));
                        *pIsRuleWritten = true;
                        if (isReplaced())
                        {
                            return S_OK;
                        }
                    }
                }
                SetPtrValue(m_tpForwardedCustomSort, spCustomSort.Get());
            }
            else
            {
                UINT sortCount = 0;
                IFC_RETURN(m_tpSortDescriptions->get_Size(&sortCount));
                if (sortCount > 0 || m_tpCustomSort)
                {
                    static constexpr WCHAR c_message[] = L"The CollectionViewSource's View cannot sort (CanSort is false), so its SortDescriptions must be empty and its CustomSort null.";
                    IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_message) - 1, c_message));
                }
                m_tpForwardedCustomSort.Clear();
            }
        }

        // Filter: the Filter event's wrapper, or null without handlers, replacing a Filter set on the view. A handler
        // change writes the wrapper again so the view filters again.
        {
            BOOLEAN canFilter = FALSE;
            ctl::ComPtr<xaml_data::ICollectionViewFilter> spViewFilter;
            bool isForwarded = false;
            IFC_RETURN(spShaping->get_CanFilter(&canFilter));
            if (canFilter)
            {
                IFC_RETURN(spShaping->get_Filter(spViewFilter.ReleaseAndGetAddressOf()));
                IFC_RETURN(IsSameObject(spViewFilter.Get(), m_spFilterWrapper.Get(), &isForwarded));
            }
            if (isReplaced())
            {
                return S_OK;
            }
            const bool hasHandlers = HasFilterEventHandlers();
            if (canFilter && (hasHandlers ? (m_isFilterStale || !isForwarded) : !!spViewFilter))
            {
                IFC_RETURN(beginWrite());
                if (isReplaced())
                {
                    return S_OK;
                }
                if (hasHandlers)
                {
                    IFC_RETURN(EnsureFilterWrapper());
                }
                IFC_RETURN(spShaping->put_Filter(hasHandlers ? m_spFilterWrapper.Get() : nullptr));
                *pIsRuleWritten = true;
                if (isReplaced())
                {
                    return S_OK;
                }
            }
            else if (!canFilter && hasHandlers)
            {
                static constexpr WCHAR c_message[] = L"The CollectionViewSource's View cannot filter (CanFilter is false), so its Filter event must have no handlers.";
                IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_message) - 1, c_message));
            }
        }
        m_isFilterStale = false;

        // Group.
        {
            BOOLEAN canGroup = FALSE;
            IFC_RETURN(spShaping->get_CanGroup(&canGroup));
            if (isReplaced())
            {
                return S_OK;
            }
            if (canGroup)
            {
                ctl::ComPtr<wfc::IObservableVector<xaml_data::GroupDescription*>> spViewGroups;
                ctl::ComPtr<wfc::IVector<xaml_data::GroupDescription*>> spViewGroupList;
                bool isSame = false;
                IFC_RETURN(spShaping->get_GroupDescriptions(spViewGroups.ReleaseAndGetAddressOf()));
                IFC_RETURN(spViewGroups.As(&spViewGroupList));
                IFC_RETURN((AreSameDescriptions<xaml_data::IGroupDescription>(m_tpGroupDescriptions.Get(), spViewGroupList.Get(), &isSame)));
                if (isReplaced())
                {
                    return S_OK;
                }
                if (!isSame)
                {
                    IFC_RETURN(beginWrite());
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                    IFC_RETURN((CopyDescriptions<xaml_data::IGroupDescription>(m_tpGroupDescriptions.Get(), spViewGroupList.Get())));
                    *pIsRuleWritten = true;
                    if (isReplaced())
                    {
                        return S_OK;
                    }
                }
            }
            else
            {
                UINT groupCount = 0;
                IFC_RETURN(m_tpGroupDescriptions->get_Size(&groupCount));
                if (groupCount > 0)
                {
                    static constexpr WCHAR c_message[] = L"The CollectionViewSource's View cannot group (CanGroup is false), so its GroupDescriptions must be empty.";
                    IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_message) - 1, c_message));
                }
            }
        }

        // Live shaping. Under the deferral, the recompute at its close covers the live catch-up as well.
        if (isFrameworkView)
        {
            bool isLiveSorting = false;
            bool isLiveFiltering = false;
            bool isLiveGrouping = false;
            IFC_RETURN(GetLiveShapingRequests(&isLiveSorting, &isLiveFiltering, &isLiveGrouping));
            IFC_RETURN(AsFrameworkView(pView)->ApplyLiveShaping(isLiveSorting, isLiveFiltering, isLiveGrouping,
                m_spLiveSortingProperties.Get(), m_spLiveFilteringProperties.Get(), m_spLiveGroupingProperties.Get()));
            if (isReplaced())
            {
                return S_OK;
            }
            IFC_RETURN(UpdateLiveShapingMirrorProperties(pView));
        }
        else
        {
            bool canChangeLive = !!spDeferral;
            if (!canChangeLive)
            {
                IFC_RETURN(CanChangeAnyLiveShaping(pView, &canChangeLive));
            }
            if (canChangeLive)
            {
                IFC_RETURN(beginWrite());
                if (isReplaced())
                {
                    return S_OK;
                }
                IFC_RETURN(CopyLiveShapingToAppView(pView));
                if (isReplaced())
                {
                    return S_OK;
                }
            }
            IFC_RETURN(UpdateLiveShapingMirrorProperties(pView));
        }
        return S_OK;
    }();

    const HRESULT hrClose = spDeferral ? spDeferral->Close() : S_OK;
    IFC_RETURN(hr);
    IFC_RETURN(hrClose);
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::CanChangeAnyLiveShaping(_In_ xaml_data::ICollectionView* pView, _Out_ bool* pCanChange)
{
    BOOLEAN canChangeSorting = FALSE;
    BOOLEAN canChangeFiltering = FALSE;
    BOOLEAN canChangeGrouping = FALSE;

    *pCanChange = false;
    auto spLive = ctl::query_interface_cast<xaml_data::ICollectionViewLiveShaping>(pView);
    if (!spLive)
    {
        return S_OK;
    }

    IFC_RETURN(spLive->get_CanChangeLiveSorting(&canChangeSorting));
    IFC_RETURN(spLive->get_CanChangeLiveFiltering(&canChangeFiltering));
    IFC_RETURN(spLive->get_CanChangeLiveGrouping(&canChangeGrouping));
    *pCanChange = canChangeSorting || canChangeFiltering || canChangeGrouping;
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::AttachLiveShapingView(_In_ xaml_data::ICollectionView* pView)
{
    SetPtrValue(m_tpLiveShapingView, pView);

    // A copy still running into a replaced view must not hold this one back.
    const bool wasApplyingLiveShaping = std::exchange(m_isApplyingLiveShaping, false);
    auto restore = wil::scope_exit([this, wasApplyingLiveShaping]() noexcept { m_isApplyingLiveShaping = wasApplyingLiveShaping; });
    m_isLiveShapingPending = true;
    IFC_RETURN(FlushPendingLiveShaping(true /* isNewView */));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::FlushPendingLiveShaping(bool isNewView)
{
    // Bounds a handler that changes live-shaping requests on every copy.
    constexpr UINT c_maxPasses = 8;

    if (m_isApplyingLiveShaping)
    {
        return S_OK;
    }

    m_isApplyingLiveShaping = true;
    auto done = wil::scope_exit([this]() noexcept { m_isApplyingLiveShaping = false; });
    for (UINT pass = 0; m_isLiveShapingPending && (m_deferRefreshLevel == 0 || isNewView); ++pass)
    {
        ctl::ComPtr<xaml_data::ICollectionView> spView = m_tpLiveShapingView.Get();
        m_isLiveShapingPending = false;
        if (!spView)
        {
            break;
        }

        if (pass == c_maxPasses)
        {
            m_isLiveShapingPending = true;
            static constexpr WCHAR c_message[] = L"A handler changed the CollectionViewSource's rules each time they were copied to its View, so the copying stopped.";
            IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_message) - 1, c_message));
        }

        const HRESULT hr = [&]() -> HRESULT
        {
            IFC_RETURN(CopyLiveShapingToAppView(spView.Get()));
            if (m_tpLiveShapingView.Get() != spView.Get())
            {
                return S_OK;
            }
            if (m_isLiveShapingPending && (m_deferRefreshLevel == 0 || isNewView))
            {
                return S_OK;
            }
            IFC_RETURN(UpdateLiveShapingMirrorProperties(spView.Get()));
            return S_OK;
        }();
        if (FAILED(hr) && m_tpLiveShapingView.Get() == spView.Get())
        {
            m_isLiveShapingPending = true;
        }
        IFC_RETURN(hr);
    }
    return S_OK;
}

// WPF: each live feature is copied only where CanChangeLive* is true; a view without ICollectionViewLiveShaping is
// left alone.
_Check_return_ HRESULT CollectionViewSource::CopyLiveShapingToAppView(_In_ xaml_data::ICollectionView* pView)
{
    using ILive = xaml_data::ICollectionViewLiveShaping;
    bool isLiveSorting = false;
    bool isLiveFiltering = false;
    bool isLiveGrouping = false;

    auto spLive = ctl::query_interface_cast<ILive>(pView);
    if (!spLive)
    {
        return S_OK;
    }

    auto isReplaced = [&]()
    {
        return m_tpShapingView.Get() != pView && m_tpLiveShapingView.Get() != pView;
    };

    IFC_RETURN(GetLiveShapingRequests(&isLiveSorting, &isLiveFiltering, &isLiveGrouping));
    IFC_RETURN(CopyLiveFeature(spLive.Get(), &ILive::get_CanChangeLiveSorting, &ILive::put_IsLiveSorting, &ILive::get_LiveSortingProperties,
        isLiveSorting, m_spLiveSortingProperties.Get()));
    if (isReplaced())
    {
        return S_OK;
    }
    IFC_RETURN(CopyLiveFeature(spLive.Get(), &ILive::get_CanChangeLiveFiltering, &ILive::put_IsLiveFiltering, &ILive::get_LiveFilteringProperties,
        isLiveFiltering, m_spLiveFilteringProperties.Get()));
    if (isReplaced())
    {
        return S_OK;
    }
    IFC_RETURN(CopyLiveFeature(spLive.Get(), &ILive::get_CanChangeLiveGrouping, &ILive::put_IsLiveGrouping, &ILive::get_LiveGroupingProperties,
        isLiveGrouping, m_spLiveGroupingProperties.Get()));
    return S_OK;
}

// WPF: CollectionViewSource.ApplyPropertiesToView mirrors CanChangeLive* and IsLive* from ICollectionViewLiveShaping,
// or resets them to false / null when there is no live-shaping view.
_Check_return_ HRESULT CollectionViewSource::UpdateLiveShapingMirrorProperties(_In_opt_ xaml_data::ICollectionView* pView)
{
    const UINT viewGeneration = m_viewGeneration;
    const bool isActiveTarget = pView && (m_tpShapingView.Get() == pView || m_tpLiveShapingView.Get() == pView);
    auto isViewSuperseded = [&]()
    {
        if (viewGeneration != m_viewGeneration)
        {
            return true;
        }
        return isActiveTarget && m_tpShapingView.Get() != pView && m_tpLiveShapingView.Get() != pView;
    };

    auto spLive = pView ? ctl::query_interface_cast<xaml_data::ICollectionViewLiveShaping>(pView) : nullptr;
    if (!spLive)
    {
        if (!m_hasLiveShapingMirrorValues)
        {
            return S_OK;
        }

        const UINT mirrorGeneration = ++m_liveShapingMirrorGeneration;
        auto isSuperseded = [&]()
        {
            return viewGeneration != m_viewGeneration || mirrorGeneration != m_liveShapingMirrorGeneration;
        };

        auto resetProperty = [&](KnownPropertyIndex propertyIndex, auto value) -> HRESULT
        {
            if (isSuperseded())
            {
                return S_OK;
            }
            IFC_RETURN(SetValueByKnownIndex(propertyIndex, value));
            return S_OK;
        };

        IFC_RETURN(resetProperty(KnownPropertyIndex::CollectionViewSource_CanChangeLiveSorting, static_cast<BOOLEAN>(FALSE)));
        IFC_RETURN(resetProperty(KnownPropertyIndex::CollectionViewSource_IsLiveSorting, static_cast<IInspectable*>(nullptr)));
        IFC_RETURN(resetProperty(KnownPropertyIndex::CollectionViewSource_CanChangeLiveFiltering, static_cast<BOOLEAN>(FALSE)));
        IFC_RETURN(resetProperty(KnownPropertyIndex::CollectionViewSource_IsLiveFiltering, static_cast<IInspectable*>(nullptr)));
        IFC_RETURN(resetProperty(KnownPropertyIndex::CollectionViewSource_CanChangeLiveGrouping, static_cast<BOOLEAN>(FALSE)));
        IFC_RETURN(resetProperty(KnownPropertyIndex::CollectionViewSource_IsLiveGrouping, static_cast<IInspectable*>(nullptr)));

        if (!isSuperseded())
        {
            m_hasLiveShapingMirrorValues = false;
        }
        return S_OK;
    }

    BOOLEAN canChangeSorting = FALSE;
    BOOLEAN canChangeFiltering = FALSE;
    BOOLEAN canChangeGrouping = FALSE;
    ctl::ComPtr<wf::IReference<bool>> spIsLiveSorting;
    ctl::ComPtr<wf::IReference<bool>> spIsLiveFiltering;
    ctl::ComPtr<wf::IReference<bool>> spIsLiveGrouping;

    IFC_RETURN(spLive->get_CanChangeLiveSorting(&canChangeSorting));
    IFC_RETURN(spLive->get_IsLiveSorting(spIsLiveSorting.ReleaseAndGetAddressOf()));
    IFC_RETURN(spLive->get_CanChangeLiveFiltering(&canChangeFiltering));
    IFC_RETURN(spLive->get_IsLiveFiltering(spIsLiveFiltering.ReleaseAndGetAddressOf()));
    IFC_RETURN(spLive->get_CanChangeLiveGrouping(&canChangeGrouping));
    IFC_RETURN(spLive->get_IsLiveGrouping(spIsLiveGrouping.ReleaseAndGetAddressOf()));

    if (isViewSuperseded())
    {
        return S_OK;
    }

    const bool hasAnyNonDefault =
        !!canChangeSorting || !!spIsLiveSorting ||
        !!canChangeFiltering || !!spIsLiveFiltering ||
        !!canChangeGrouping || !!spIsLiveGrouping;
    if (!hasAnyNonDefault && !m_hasLiveShapingMirrorValues)
    {
        return S_OK;
    }

    const UINT mirrorGeneration = ++m_liveShapingMirrorGeneration;
    auto isSuperseded = [&]()
    {
        return isViewSuperseded() || mirrorGeneration != m_liveShapingMirrorGeneration;
    };

    if (hasAnyNonDefault)
    {
        m_hasLiveShapingMirrorValues = true;
    }

    auto setProperty = [&](KnownPropertyIndex propertyIndex, auto value) -> HRESULT
    {
        if (isSuperseded())
        {
            return S_OK;
        }
        IFC_RETURN(SetValueByKnownIndex(propertyIndex, value));
        return S_OK;
    };

    IFC_RETURN(setProperty(KnownPropertyIndex::CollectionViewSource_CanChangeLiveSorting, canChangeSorting));
    IFC_RETURN(setProperty(KnownPropertyIndex::CollectionViewSource_IsLiveSorting, spIsLiveSorting.Get()));
    IFC_RETURN(setProperty(KnownPropertyIndex::CollectionViewSource_CanChangeLiveFiltering, canChangeFiltering));
    IFC_RETURN(setProperty(KnownPropertyIndex::CollectionViewSource_IsLiveFiltering, spIsLiveFiltering.Get()));
    IFC_RETURN(setProperty(KnownPropertyIndex::CollectionViewSource_CanChangeLiveGrouping, canChangeGrouping));
    IFC_RETURN(setProperty(KnownPropertyIndex::CollectionViewSource_IsLiveGrouping, spIsLiveGrouping.Get()));

    if (!isSuperseded())
    {
        m_hasLiveShapingMirrorValues = hasAnyNonDefault;
    }
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::get_SortDescriptionsImpl(_Outptr_ wfc::IObservableVector<xaml_data::SortDescription*>** ppValue)
{
    IFC_RETURN(EnsureShapingDescriptions());
    IFC_RETURN(m_tpSortDescriptions.CopyTo(ppValue));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::get_GroupDescriptionsImpl(_Outptr_ wfc::IObservableVector<xaml_data::GroupDescription*>** ppValue)
{
    IFC_RETURN(EnsureShapingDescriptions());
    IFC_RETURN(m_tpGroupDescriptions.CopyTo(ppValue));
    return S_OK;
}

// A CustomSort set on View is the view's own.
_Check_return_ HRESULT CollectionViewSource::get_CustomSortImpl(_Outptr_result_maybenull_ xaml_data::ICollectionViewComparer** ppValue)
{
    IFC_RETURN(m_tpCustomSort.CopyTo(ppValue));
    return S_OK;
}

// A CustomSort replaces the SortDescriptions, and adding a SortDescription drops the CustomSort (as in WPF).
_Check_return_ HRESULT CollectionViewSource::put_CustomSortImpl(_In_opt_ xaml_data::ICollectionViewComparer* pValue)
{
    UINT sortCount = 0;

    if (pValue && m_tpSortDescriptions)
    {
        IFC_RETURN(m_tpSortDescriptions->get_Size(&sortCount));
    }

    // Setting the same CustomSort is not a change, as for a dependency property.
    bool isSame = false;
    IFC_RETURN(IsSameObject(pValue, m_tpCustomSort.Get(), &isSame));
    if (isSame && sortCount == 0)
    {
        return S_OK;
    }

    SetPtrValue(m_tpCustomSort, pValue);

    if (sortCount > 0)
    {
        m_isApplyingCustomSort = true;
        HRESULT hr = m_tpSortDescriptions->Clear();
        m_isApplyingCustomSort = false;
        IFC_RETURN(hr);
    }

    IFC_RETURN(OnRulesChanged(c_sortRules));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::get_CultureImpl(_Out_ HSTRING* pValue)
{
    IFC_RETURN(GetValueByKnownIndex(KnownPropertyIndex::CollectionViewSource_Culture, pValue));
    return S_OK;
}

// Copied into each view this creates and into View whenever a rule here changes; while unset, the view keeps its own.
_Check_return_ HRESULT CollectionViewSource::put_CultureImpl(_In_opt_ HSTRING value)
{
    IFC_RETURN(VectorCollectionView::ValidateCulture(value));
    IFC_RETURN(SetValueByKnownIndex(KnownPropertyIndex::CollectionViewSource_Culture, value));
    return S_OK;
}

// Markup and bindings reach Culture without the setter: an invalid tag is undone there.
_Check_return_ HRESULT CollectionViewSource::OnCultureChanged(_In_ const PropertyChangedParams& args)
{
    wrl_wrappers::HString culture;

    if (m_isRestoringCulture)
    {
        return S_OK;
    }

    IFC_RETURN(get_Culture(culture.GetAddressOf()));
    if (FAILED(VectorCollectionView::ValidateCulture(culture.Get())))
    {
        wrl_wrappers::HString previous;
        INT32 comparison = 0;
        if (FAILED(CValueBoxer::UnboxValue(args.m_pOldValue, previous.GetAddressOf())))
        {
            previous.Release();
        }
        IFC_RETURN(RestorePreviousValue(this, args, &m_isRestoringCulture, L"CollectionViewSource.Culture must be a BCP-47 language tag; the change was undone."));

        // A property changed callback of the restore can set a valid Culture, unseen above: it is applied.
        wrl_wrappers::HString restored;
        IFC_RETURN(get_Culture(restored.GetAddressOf()));
        IFC_RETURN(WindowsCompareStringOrdinal(restored.Get(), previous.Get(), &comparison));
        if (comparison == 0 || FAILED(VectorCollectionView::ValidateCulture(restored.Get())))
        {
            return S_OK;
        }
    }

    IFC_RETURN(OnRulesChanged(c_cultureRules));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::get_LiveSortingPropertiesImpl(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue)
{
    IFC_RETURN(EnsureLiveShapingProperties());
    IFC_RETURN(m_spLiveSortingProperties.CopyTo(ppValue));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::get_LiveFilteringPropertiesImpl(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue)
{
    IFC_RETURN(EnsureLiveShapingProperties());
    IFC_RETURN(m_spLiveFilteringProperties.CopyTo(ppValue));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::get_LiveGroupingPropertiesImpl(_Outptr_ wfc::IObservableVector<HSTRING>** ppValue)
{
    IFC_RETURN(EnsureLiveShapingProperties());
    IFC_RETURN(m_spLiveGroupingProperties.CopyTo(ppValue));
    return S_OK;
}

// A change to a property list is applied to View.
_Check_return_ HRESULT CollectionViewSource::EnsureLiveShapingProperties()
{
    if (m_spLiveSortingProperties)
    {
        return S_OK;
    }

    ctl::WeakRefPtr weakThis;
    IFC_RETURN(ctl::AsWeak(this, &weakThis));
    auto onChanged = [weakThis]() mutable -> HRESULT
    {
        ctl::ComPtr<xaml_data::ICollectionViewSource> spThis;
        IFC_RETURN(weakThis.As(&spThis));
        if (spThis)
        {
            IFC_RETURN(spThis.Cast<CollectionViewSource>()->ApplyLiveShapingToView());
        }
        return S_OK;
    };

    for (auto* pspProperties : { std::addressof(m_spLiveSortingProperties), std::addressof(m_spLiveFilteringProperties), std::addressof(m_spLiveGroupingProperties) })
    {
        wrl::ComPtr<LiveShapingPropertyCollection> spCollection;
        IFC_RETURN(wrl::MakeAndInitialize<LiveShapingPropertyCollection>(&spCollection));
        spCollection->SetChangedCallback(onChanged);
        // The reference tracker walk reads it.
        AutoReentrantReferenceLock lock(DXamlServices::GetPeerTableHost());
        IFC_RETURN(spCollection.CopyTo(pspProperties->ReleaseAndGetAddressOf()));
    }

    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::ApplyLiveShapingToView()
{
    IFC_RETURN(OnRulesChanged(c_liveRules));
    return S_OK;
}

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
_Check_return_ HRESULT STDMETHODCALLTYPE CollectionViewSourceGenerated::add_Filter(_In_ xaml_data::IFilterEventHandler* pValue, _Out_ EventRegistrationToken* pToken)
{
    // Shaping is compiled only with MUX_PRERELEASE; elsewhere a handler would never be raised.
#ifdef MUX_PRERELEASE
    IFC_RETURN(CheckThread());
    IFC_RETURN(static_cast<CollectionViewSource*>(this)->AddFilterEventHandler(pValue, pToken));
    return S_OK;
#else
    UNREFERENCED_PARAMETER(pValue);
    ARG_VALIDRETURNPOINTER(pToken);
    *pToken = {};
    static constexpr WCHAR c_message[] = L"CollectionViewSource.Filter is an experimental API that this build does not include.";
    return ErrorHelper::OriginateError(E_NOTIMPL, ARRAYSIZE(c_message) - 1, c_message);
#endif
}

_Check_return_ HRESULT STDMETHODCALLTYPE CollectionViewSourceGenerated::remove_Filter(EventRegistrationToken token)
{
    IFC_RETURN(CheckThread());
    IFC_RETURN(static_cast<CollectionViewSource*>(this)->RemoveFilterEventHandler(token));
    return S_OK;
}
#endif

// Adding or removing a handler refilters the view.
_Check_return_ HRESULT CollectionViewSource::AddFilterEventHandler(_In_ xaml_data::IFilterEventHandler* pHandler, _Out_ EventRegistrationToken* pToken)
{
    ARG_NOTNULL_RETURN(pHandler, "value");
    ARG_VALIDRETURNPOINTER(pToken);

    if (!m_spFilterEventSource)
    {
        // The reference tracker walk reads it.
        ctl::ComPtr<FilterEventSource> spEvents;
        IFC_RETURN(ctl::ComObject<FilterEventSource>::CreateInstance(spEvents.ReleaseAndGetAddressOf()));
        AutoReentrantReferenceLock lock(DXamlServices::GetPeerTableHost());
        m_spFilterEventSource = std::move(spEvents);
    }

    IFC_RETURN(m_spFilterEventSource->AddHandler(pHandler));

    // The caller gets no token when this fails, so it could not remove the handler: it is removed here. (WPF keeps it,
    // but .NET can remove a delegate without a token.)
    const HRESULT hr = OnFilterEventHandlersChanged();
    if (FAILED(hr))
    {
        Microsoft::WRL::ComPtr<IRestrictedErrorInfo> spErrorInfo;
        IGNOREHR(::GetRestrictedErrorInfo(&spErrorInfo));
        IGNOREHR(m_spFilterEventSource->RemoveHandler(pHandler));
        IGNOREHR(OnFilterEventHandlersChanged());
        if (spErrorInfo)
        {
            IGNOREHR(::SetRestrictedErrorInfo(spErrorInfo.Get()));
        }
        return hr;
    }

    pToken->value = reinterpret_cast<INT64>(pHandler);
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::RemoveFilterEventHandler(EventRegistrationToken token)
{
    auto pHandler = reinterpret_cast<xaml_data::IFilterEventHandler*>(token.value);

    // With no handler to remove, the rules are still copied (WPF), but the view is not filtered again.
    if (!m_spFilterEventSource || !pHandler)
    {
        IFC_RETURN(OnRulesChanged(0));
        return S_OK;
    }

    IFC_RETURN(m_spFilterEventSource->RemoveHandler(pHandler));
    IFC_RETURN(OnFilterEventHandlersChanged());
    return S_OK;
}

// View's Filter is the wrapper, which refers to this weakly (so the two form no cycle) and accepts every item once this
// is gone.
_Check_return_ HRESULT CollectionViewSource::OnFilterEventHandlersChanged()
{
    IFC_RETURN(OnRulesChanged(c_filterRules));
    return S_OK;
}

bool CollectionViewSource::HasFilterEventHandlers() const
{
    return m_spFilterEventSource && m_spFilterEventSource->HasHandlers();
}

IFilterEventSource* CollectionViewSource::GetFilterEventsIfHandled() const
{
    return HasFilterEventHandlers() ? m_spFilterEventSource.Get() : nullptr;
}

// Accepted starts true; each handler may change it.
_Check_return_ HRESULT CollectionViewSource::RaiseFilterEvent(_In_ IFilterEventSource* pEvents, _In_opt_ IInspectable* pSender, _In_opt_ IInspectable* pItem, _Out_ bool* pIsAccepted)
{
    auto pSource = static_cast<FilterEventSource*>(pEvents);
    ctl::ComPtr<FilterEventArgs> spArgs;
    BOOLEAN isAccepted = TRUE;

    *pIsAccepted = true;
    if (!pSource->HasHandlers())
    {
        return S_OK;
    }

    IFC_RETURN(ctl::make(&spArgs));
    IFC_RETURN(spArgs->put_Item(pItem));
    IFC_RETURN(spArgs->put_Accepted(TRUE));
    IFC_RETURN(pSource->Raise(pSender, ctl::interface_cast<xaml_data::IFilterEventArgs>(spArgs.Get())));
    IFC_RETURN(spArgs->get_Accepted(&isAccepted));
    *pIsAccepted = !!isAccepted;
    return S_OK;
}

// The view's own descriptor collections; the publishing CollectionViewSource copies its rules into them.
_Check_return_ HRESULT VectorCollectionView::CreateShapingDescriptions(
    _Outptr_ wfc::IVector<xaml_data::SortDescription*>** ppSortDescriptions,
    _Outptr_ wfc::IVector<xaml_data::GroupDescription*>** ppGroupDescriptions)
{
    ctl::ComPtr<wfc::IVector<xaml_data::SortDescription*>> spSortDescriptions;
    ctl::ComPtr<wfc::IVector<xaml_data::GroupDescription*>> spGroupDescriptions;

    IFC_RETURN(CreateShapingDescriptionCollection<xaml_data::SortDescription*>(this, DescriptionsKind::SortDescriptions, spSortDescriptions.ReleaseAndGetAddressOf()));
    IFC_RETURN(CreateShapingDescriptionCollection<xaml_data::GroupDescription*>(this, DescriptionsKind::GroupDescriptions, spGroupDescriptions.ReleaseAndGetAddressOf()));

    *ppSortDescriptions = spSortDescriptions.Detach();
    *ppGroupDescriptions = spGroupDescriptions.Detach();
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::OnSortDescriptionsChanged()
{
    if (m_isApplyingCustomSort)
    {
        return S_OK;
    }

    if (m_tpCustomSort)
    {
        UINT sortCount = 0;
        IFC_RETURN(m_tpSortDescriptions->get_Size(&sortCount));
        if (sortCount > 0)
        {
            m_tpCustomSort.Clear();
        }
    }

    IFC_RETURN(OnRulesChanged(c_sortRules));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::OnShapingDescriptionsChanged()
{
    IFC_RETURN(OnRulesChanged(c_groupRules));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::RefreshImpl()
{
    // Rules a failed copy left pending. An app view that got a rule recomputed when the copy's deferral closed; a
    // VectorCollectionView is refreshed regardless, which also re-reads its source.
    bool isRecomputed = false;
    IFC_RETURN(FlushPendingRules(false /* isNewView */, &isRecomputed));
    if (isRecomputed)
    {
        return S_OK;
    }

    if (m_isLiveShapingPending && m_tpLiveShapingView)
    {
        IFC_RETURN(FlushPendingLiveShaping());
    }

    // Held: app code (a Filter) can clear Source, which releases View. Likewise in the other forwards to View.
    if (ctl::ComPtr<xaml_data::ICollectionView> spView = m_tpShapingView.Get())
    {
        ctl::ComPtr<xaml_data::ICollectionViewShaping> spShaping;
        IFC_RETURN(ctl::do_query_interface(spShaping, spView.Get()));
        IFC_RETURN(spShaping->Refresh());
    }

    return S_OK;
}

// Deferrals taken here and on View share one level: the first one also defers View. A factory's view runs app code in
// DeferRefresh: its deferral is kept only while this still shapes that view and holds none, else it is closed, and a
// view that replaced it meanwhile is deferred instead (a bounded number of times).
_Check_return_ HRESULT CollectionViewSource::DeferRefreshImpl(_Outptr_ wf::IClosable** ppReturnValue)
{
    constexpr UINT c_maxViewDeferrals = 8;
    Microsoft::WRL::ComPtr<CollectionViewRefreshDeferral<CollectionViewSource>> spDeferral;
    IFC_RETURN(wrl::MakeAndInitialize<CollectionViewRefreshDeferral<CollectionViewSource>>(&spDeferral, this));

    for (UINT pass = 0; pass < c_maxViewDeferrals && m_deferRefreshLevel == 0 && m_tpShapingView && !m_spViewDeferral; ++pass)
    {
        ctl::ComPtr<xaml_data::ICollectionView> spView = m_tpShapingView.Get();
        ctl::ComPtr<xaml_data::ICollectionViewShaping> spShaping;
        Microsoft::WRL::ComPtr<wf::IClosable> spViewDeferral;
        IFC_RETURN(ctl::do_query_interface(spShaping, spView.Get()));
        IFC_RETURN(spShaping->DeferRefresh(spViewDeferral.ReleaseAndGetAddressOf()));
        if (m_tpShapingView.Get() == spView.Get())
        {
            if (m_deferRefreshLevel == 0 && !m_spViewDeferral)
            {
                m_spViewDeferral = std::move(spViewDeferral);
            }
            else if (spViewDeferral)
            {
                IFC_RETURN(spViewDeferral->Close());
            }
            break;
        }
        if (spViewDeferral)
        {
            IFC_RETURN(spViewDeferral->Close());
        }
    }

    ++m_deferRefreshLevel;
    *ppReturnValue = spDeferral.Detach();
    return S_OK;
}

// Pending rules are copied while the view is still deferred, so it recomputes once, when its deferral closes. A View
// asked for while deferred (WPF: EnsureView) is created now, with every rule, and published once.
_Check_return_ HRESULT CollectionViewSource::EndDeferRefresh()
{
    ASSERT(m_deferRefreshLevel > 0);
    if (m_deferRefreshLevel == 0 || --m_deferRefreshLevel > 0)
    {
        return S_OK;
    }

    if (m_isViewPending)
    {
        ctl::ComPtr<IInspectable> spSource;
        m_isViewPending = false;
        m_isRefreshPending = false;
        m_isLiveShapingPending = false;
        IFC_RETURN(get_Source(spSource.ReleaseAndGetAddressOf()));
        IFC_RETURN(EnsureView(spSource.Get()));
        return S_OK;
    }

    auto spViewDeferral = std::move(m_spViewDeferral);
    HRESULT hr = FlushPendingRules();
    if (spViewDeferral)
    {
        const HRESULT hrClose = spViewDeferral->Close();
        hr = FAILED(hr) ? hr : hrClose;
    }
    IFC_RETURN(hr);

    if (m_isLiveShapingPending)
    {
        if (m_tpLiveShapingView)
        {
            IFC_RETURN(FlushPendingLiveShaping());
        }
        else
        {
            m_isLiveShapingPending = false;
        }
    }

    if (!m_isRefreshPending)
    {
        return S_OK;
    }

    m_isRefreshPending = false;
    IFC_RETURN(OnRulesChanged(c_sortRules | c_groupRules | c_filterRules));
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::HasShapingRules(_Out_ bool* pHasRules)
{
    UINT sortCount = 0;
    UINT groupCount = 0;

    if (m_tpSortDescriptions)
    {
        IFC_RETURN(m_tpSortDescriptions->get_Size(&sortCount));
    }

    if (m_tpGroupDescriptions)
    {
        IFC_RETURN(m_tpGroupDescriptions->get_Size(&groupCount));
    }

    *pHasRules = sortCount > 0 || groupCount > 0 || m_tpCustomSort || HasFilterEventHandlers();
    return S_OK;
}

// A factory's view that implements ICollectionViewShaping is shaped from its creation (EnsureView), through that
// interface and its CanSort, CanFilter and CanGroup (WPF: ApplyPropertiesToView), whatever IsSourceGrouped, as in
// GetViewRecord; so while there is no shaping view, a factory source is not shapeable here. Another source is not
// shapeable with IsSourceGrouped.
_Check_return_ HRESULT CollectionViewSource::IsShapeableSource(_In_ IInspectable* pSource, _Out_ bool* pIsShapeable)
{
    BOOLEAN isSourceGrouped = FALSE;
    *pIsShapeable = false;
    if (ctl::is<xaml_data::ICollectionViewFactory>(pSource))
    {
        return S_OK;
    }

    IFC_RETURN(get_IsSourceGrouped(&isSourceGrouped));
    *pIsShapeable = !isSourceGrouped;
    return S_OK;
}

_Check_return_ HRESULT CollectionViewSource::IsShapingRequested(_In_ IInspectable* pSource, _Out_ bool* pIsRequested)
{
    bool hasRules = false;

    *pIsRequested = false;
    IFC_RETURN(HasShapingRules(&hasRules));
    if (hasRules)
    {
        IFC_RETURN(IsShapeableSource(pSource, pIsRequested));
    }
    return S_OK;
}

// A rule the view cannot apply is an error, not ignored (WPF: CannotSortView, CannotGroupView, CannotFilterView).
_Check_return_ HRESULT CollectionViewSource::CheckShapingSupported(_In_ IInspectable* pSource)
{
    bool hasRules = false;
    bool isShapeable = true;

    IFC_RETURN(HasShapingRules(&hasRules));
    if (hasRules)
    {
        IFC_RETURN(IsShapeableSource(pSource, &isShapeable));
    }

    if (!isShapeable)
    {
        if (ctl::is<xaml_data::ICollectionViewFactory>(pSource))
        {
            static constexpr WCHAR c_factoryMessage[] = L"A CollectionViewSource over an ICollectionViewFactory whose view does not implement ICollectionViewShaping cannot sort, filter or group its View.";
            IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_factoryMessage) - 1, c_factoryMessage));
        }
        static constexpr WCHAR c_message[] = L"A CollectionViewSource with IsSourceGrouped set cannot sort, filter or group its View.";
        IFC_RETURN(ErrorHelper::OriginateError(E_ILLEGAL_METHOD_CALL, ARRAYSIZE(c_message) - 1, c_message));
    }
    return S_OK;
}
