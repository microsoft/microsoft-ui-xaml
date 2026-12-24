// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ThumbButtonInfo.g.h"
#include "TaskbarItemInfo.g.h"
#include <algorithm>

using namespace DirectUI;
using namespace DirectUISynonyms;

namespace
{
    // THUMBBUTTON::szTip has a fixed buffer size of 260 WCHARs (259 characters + NUL terminator).
    constexpr UINT32 c_maxThumbButtonDescriptionLength = 259;
}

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

_Check_return_ HRESULT ThumbButtonInfo::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(ThumbButtonInfoGenerated::OnPropertyChanged2(args));

    switch (args.m_pDP->GetIndex())
    {
        case KnownPropertyIndex::ThumbButtonInfo_Description:
        {
            if (m_isCoercing)
            {
                return S_OK;
            }

            wrl_wrappers::HString description;
            IFC_RETURN(get_Description(description.GetAddressOf()));

            UINT32 length = 0;
            const WCHAR* raw = description.GetRawBuffer(&length);
            if (raw && length > c_maxThumbButtonDescriptionLength)
            {
                wrl_wrappers::HString truncated;
                IFC_RETURN(truncated.Set(raw, c_maxThumbButtonDescriptionLength));

                m_isCoercing = true;
                auto resetGuard = wil::scope_exit([this]() { m_isCoercing = false; });
                IFC_RETURN(put_Description(truncated.Get()));
            }

            IFC_RETURN(NotifyOwners());
            break;
        }

        case KnownPropertyIndex::ThumbButtonInfo_Command:
        {
            ctl::ComPtr<xaml_input::ICommand> spOldCommand;
            if (m_weakAttachedCommand)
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
    bool newCanExecute = true;

    ctl::ComPtr<xaml_input::ICommand> spCommand;
    IFC_RETURN(get_Command(spCommand.ReleaseAndGetAddressOf()));

    if (spCommand)
    {
        ctl::ComPtr<IInspectable> spParameter;
        IFC_RETURN(get_CommandParameter(spParameter.ReleaseAndGetAddressOf()));

        BOOLEAN canExecute = FALSE;
        IFC_RETURN(spCommand->CanExecute(spParameter.Get(), &canExecute));
        newCanExecute = !!canExecute;
    }

    if (m_canExecute != newCanExecute)
    {
        m_canExecute = newCanExecute;
        IFC_RETURN(NotifyOwners());
    }

    return S_OK;
}

_Check_return_ HRESULT ThumbButtonInfo::IsEffectivelyEnabled(_Out_ bool* pEnabled)
{
    *pEnabled = false;

    BOOLEAN isEnabled = TRUE;
    IFC_RETURN(get_IsEnabled(&isEnabled));
    *pEnabled = (!!isEnabled) && m_canExecute;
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

void ThumbButtonInfo::AddOwner(_In_ TaskbarItemInfo* pOwner)
{
    if (pOwner && std::find(m_owners.begin(), m_owners.end(), pOwner) == m_owners.end())
    {
        m_owners.push_back(pOwner);
    }
}

void ThumbButtonInfo::RemoveOwner(_In_ TaskbarItemInfo* pOwner)
{
    m_owners.erase(std::remove(m_owners.begin(), m_owners.end(), pOwner), m_owners.end());
}

_Check_return_ HRESULT ThumbButtonInfo::NotifyOwners()
{
    auto ownersCopy = m_owners;
    for (TaskbarItemInfo* pOwner : ownersCopy)
    {
        if (pOwner)
        {
            IFC_RETURN(pOwner->OnThumbButtonChanged());
        }
    }
    return S_OK;
}
