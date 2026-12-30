// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ThumbButtonInfo.g.h"
#include <algorithm>

using namespace DirectUI;
using namespace DirectUISynonyms;

ThumbButtonInfo::~ThumbButtonInfo()
{
    if (m_epCanExecuteChangedHandler && m_weakAttachedCommand)
    {
        ctl::ComPtr<xaml_input::ICommand> spCommand;
        if (SUCCEEDED(m_weakAttachedCommand.As(&spCommand)) && spCommand)
        {
            IGNOREHR(m_epCanExecuteChangedHandler.DetachEventHandler(spCommand.Get()));
        }
    }
    m_weakAttachedCommand = nullptr;
    m_owners.clear();
}

_Check_return_ HRESULT ThumbButtonInfo::GetDefaultValue2(_In_ const CDependencyProperty* pDP, _Out_ CValue* pValue)
{
    switch (pDP->GetIndex())
    {
        case KnownPropertyIndex::ThumbButtonInfo_Visibility:
            pValue->SetEnum(static_cast<UINT32>(xaml::Visibility_Visible));
            return S_OK;

        case KnownPropertyIndex::ThumbButtonInfo_IsBackgroundVisible:
        case KnownPropertyIndex::ThumbButtonInfo_IsEnabled:
        case KnownPropertyIndex::ThumbButtonInfo_IsInteractive:
            pValue->SetBool(true);
            return S_OK;

        case KnownPropertyIndex::ThumbButtonInfo_DismissWhenClicked:
            pValue->SetBool(false);
            return S_OK;

        default:
            break;
    }

    IFC_RETURN(ThumbButtonInfoGenerated::GetDefaultValue2(pDP, pValue));
    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::GetValue(_In_ const CDependencyProperty* pProperty, _Out_ IInspectable** ppValue)
{
    if (pProperty->GetIndex() == KnownPropertyIndex::ThumbButtonInfo_IsEnabled)
    {
        BOOLEAN isEnabled = FALSE;
        IFC_RETURN(get_IsEnabled(&isEnabled));
        IFC_RETURN(PropertyValue::CreateFromBoolean(!!isEnabled, ppValue));
        return S_OK;
    }

    IFC_RETURN(ThumbButtonInfoGenerated::GetValue(pProperty, ppValue));
    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::get_IsEnabledImpl(_Out_ BOOLEAN* pValue)
{
    *pValue = FALSE;

    BOOLEAN rawIsEnabled = TRUE;
    IFC_RETURN(GetValueByKnownIndex(KnownPropertyIndex::ThumbButtonInfo_IsEnabled, &rawIsEnabled));
    *pValue = (rawIsEnabled && m_canExecute) ? TRUE : FALSE;
    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::put_IsEnabledImpl(BOOLEAN value)
{
    IFC_RETURN(SetValueByKnownIndex(KnownPropertyIndex::ThumbButtonInfo_IsEnabled, value));
    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(ThumbButtonInfoGenerated::OnPropertyChanged2(args));

    switch (args.m_pDP->GetIndex())
    {
        case KnownPropertyIndex::ThumbButtonInfo_Command:
        {
            // Detach using the old DP value first so commands without IWeakReferenceSource do not leak handlers.
            ctl::ComPtr<IInspectable> spOldValue;
            ctl::ComPtr<xaml_input::ICommand> spOldCommand;
            if (args.m_pOldValue &&
                SUCCEEDED(CValueBoxer::UnboxObjectValue(args.m_pOldValue, /* pTargetType */ nullptr, &spOldValue)) &&
                spOldValue)
            {
                IGNOREHR(spOldValue.As(&spOldCommand));
            }
            if (!spOldCommand && m_weakAttachedCommand)
            {
                IGNOREHR(m_weakAttachedCommand.As(&spOldCommand));
            }
            IFC_RETURN(DetachCommand(spOldCommand.Get()));

            ctl::ComPtr<xaml_input::ICommand> spNewCommand;
            IFC_RETURN(get_Command(spNewCommand.ReleaseAndGetAddressOf()));
            IFC_RETURN(AttachCommand(spNewCommand.Get()));
            IFC_RETURN(UpdateCanExecute());
            break;
        }

        case KnownPropertyIndex::ThumbButtonInfo_CommandParameter:
        {
            IFC_RETURN(UpdateCanExecute());
            break;
        }

        case KnownPropertyIndex::ThumbButtonInfo_Description:
        case KnownPropertyIndex::ThumbButtonInfo_Visibility:
        case KnownPropertyIndex::ThumbButtonInfo_DismissWhenClicked:
        case KnownPropertyIndex::ThumbButtonInfo_ImageSource:
        case KnownPropertyIndex::ThumbButtonInfo_IsBackgroundVisible:
        case KnownPropertyIndex::ThumbButtonInfo_IsEnabled:
        case KnownPropertyIndex::ThumbButtonInfo_IsInteractive:
        {
            IFC_RETURN(NotifyOwners());
            break;
        }

        default:
            break;
    }

    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::AttachCommand(_In_opt_ xaml_input::ICommand* pCommand)
{
    m_weakAttachedCommand = nullptr;

    if (!pCommand)
    {
        return S_OK;
    }

    ctl::ComPtr<IInspectable> spSelf;
    IFC_RETURN(ctl::do_query_interface(spSelf, this));

    IFC_RETURN(m_epCanExecuteChangedHandler.AttachEventHandler(
        spSelf.Get(),
        pCommand,
        [this](IInspectable* /*pSender*/, IInspectable* /*pArgs*/) -> HRESULT
        {
            IFC_RETURN(UpdateCanExecute());
            return S_OK;
        }));

    IGNOREHR(ctl::AsWeak(pCommand, &m_weakAttachedCommand));
    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::DetachCommand(_In_opt_ xaml_input::ICommand* pCommand)
{
    if (m_epCanExecuteChangedHandler && pCommand)
    {
        IGNOREHR(m_epCanExecuteChangedHandler.DetachEventHandler(pCommand));
    }
    m_weakAttachedCommand = nullptr;
    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::UpdateCanExecute()
{
    const UINT64 generation = ++m_canExecuteGeneration;
    bool newCanExecute = true;

    ctl::ComPtr<xaml_input::ICommand> spCommand;
    IFC_RETURN(get_Command(spCommand.ReleaseAndGetAddressOf()));

    if (spCommand)
    {
        ctl::ComPtr<IInspectable> spParameter;
        IFC_RETURN(get_CommandParameter(spParameter.ReleaseAndGetAddressOf()));

        BOOLEAN canExecute = FALSE;
        IFC_RETURN(spCommand->CanExecute(spParameter.Get(), &canExecute));
        if (generation != m_canExecuteGeneration)
        {
            // A re-entrant Command or CommandParameter change already evaluated a newer state.
            return S_OK;
        }
        newCanExecute = !!canExecute;
    }

    if (m_canExecute != newCanExecute)
    {
        const bool oldCanExecute = m_canExecute;
        m_canExecute = newCanExecute;

        BOOLEAN rawIsEnabled = TRUE;
        IFC_RETURN(GetValueByKnownIndex(KnownPropertyIndex::ThumbButtonInfo_IsEnabled, &rawIsEnabled));
        if (rawIsEnabled)
        {
            // Effective IsEnabled changed without mutating the local DP value (preserving bindings and explicit false).
            CValue oldVal;
            oldVal.SetBool(oldCanExecute);
            CValue newVal;
            newVal.SetBool(newCanExecute);
            const CDependencyProperty* pIsEnabledDP = MetadataAPI::GetDependencyPropertyByIndex(KnownPropertyIndex::ThumbButtonInfo_IsEnabled);
            IFC_RETURN(DependencyObject::NotifyPropertyChanged(GetHandle(), PropertyChangedParams(pIsEnabledDP, oldVal, newVal)));
        }
    }

    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::IsEffectivelyEnabled(_Out_ bool* pEnabled)
{
    *pEnabled = false;

    BOOLEAN isEnabled = TRUE;
    IFC_RETURN(get_IsEnabled(&isEnabled));
    *pEnabled = !!isEnabled;
    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::InvokeClick()
{
    xaml::Visibility visibility = xaml::Visibility_Visible;
    IFC_RETURN(get_Visibility(&visibility));
    if (visibility != xaml::Visibility_Visible)
    {
        return S_OK;
    }

    bool effectivelyEnabled = false;
    IFC_RETURN(IsEffectivelyEnabled(&effectivelyEnabled));
    if (!effectivelyEnabled)
    {
        return S_OK;
    }

    BOOLEAN isInteractive = TRUE;
    IFC_RETURN(get_IsInteractive(&isInteractive));
    if (!isInteractive)
    {
        return S_OK;
    }

    ClickEventSourceType* pEventSource = nullptr;
    IFC_RETURN(GetClickEventSourceNoRef(&pEventSource));
    if (pEventSource)
    {
        ctl::ComPtr<xaml::IThumbButtonInfo> spThis;
        IFC_RETURN(ctl::do_query_interface(spThis, this));
        IFC_RETURN(pEventSource->Raise(spThis.Get(), nullptr));
    }

    ctl::ComPtr<xaml_input::ICommand> spCommand;
    IFC_RETURN(get_Command(spCommand.ReleaseAndGetAddressOf()));
    if (spCommand)
    {
        ctl::ComPtr<IInspectable> spParameter;
        IFC_RETURN(get_CommandParameter(spParameter.ReleaseAndGetAddressOf()));

        BOOLEAN canExecute = FALSE;
        IFC_RETURN(spCommand->CanExecute(spParameter.Get(), &canExecute));
        if (canExecute)
        {
            IFC_RETURN(spCommand->Execute(spParameter.Get()));
        }
    }

    return S_OK;
}

void ThumbButtonInfo::AddOwner(_In_ IInspectable* pOwnerIdentity, _In_ IThumbButtonInfoOwner* pOwner)
{
    if (!pOwnerIdentity || !pOwner)
    {
        return;
    }

    const auto it = std::find_if(
        m_owners.begin(),
        m_owners.end(),
        [pOwner](const auto& entry) { return entry.second == pOwner; });
    if (it == m_owners.end())
    {
        m_owners.emplace_back(pOwnerIdentity, pOwner);
    }
}

void ThumbButtonInfo::RemoveOwner(_In_ IThumbButtonInfoOwner* pOwner)
{
    m_owners.erase(
        std::remove_if(
            m_owners.begin(),
            m_owners.end(),
            [pOwner](const auto& entry) { return entry.second == pOwner; }),
        m_owners.end());
}

_Check_return_ HRESULT ThumbButtonInfo::NotifyOwners()
{
    std::vector<std::pair<ctl::ComPtr<IInspectable>, IThumbButtonInfoOwner*>> ownersCopy;
    ownersCopy.reserve(m_owners.size());
    for (const auto& entry : m_owners)
    {
        if (entry.first && entry.second)
        {
            ownersCopy.emplace_back(entry.first, entry.second);
        }
    }

    for (const auto& entry : ownersCopy)
    {
        const bool stillRegistered = std::any_of(
            m_owners.begin(),
            m_owners.end(),
            [pOwner = entry.second](const auto& current) { return current.second == pOwner; });
        if (stillRegistered)
        {
            IFC_RETURN(entry.second->OnThumbButtonChanged());
        }
    }

    return S_OK;
}
