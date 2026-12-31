// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "ToolTipService.g.h"
#include "PropertyMetadata.g.h"
#include "ToolTip.g.h"
#include "DispatcherTimer.g.h"
#include "Window.g.h"
#include "PointerRoutedEventArgs.g.h"
#include "PointerEventArgs.h"
#include "RoutedEventArgs.h"
#include "focusmgr.h"
#include "InputServices.h"
#include "XboxUtility.h"
#include <CStaticLock.h>
#include <algorithm>
#include "UIElement.g.h"
#include "TextElement.g.h"
#include <XamlOneCoreTransforms.h>
#include <powrprof.h>
#include <WRLHelper.h>
#include "VisualTreeHelper.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

ToolTipServiceMetadata::ToolTipServiceMetadata()
{
    m_nestedOwners = NULL;

    DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS notification = {};
    notification.Callback = DisplayStateNotification;
    notification.Context = this;
    IGNOREHR(HRESULT_FROM_WIN32(PowerSettingRegisterNotification(
        &GUID_SESSION_DISPLAY_STATUS, DEVICE_NOTIFY_CALLBACK,
        &notification, &m_displayStateHandle)));
}

_Check_return_ HRESULT  ToolTipServiceMetadata::EnsureNestedOwnersInstance()
{
    if (!m_nestedOwners)
    {
        m_nestedOwners = new std::list<ctl::WeakRefPtr>();
    }
    return m_nestedOwners != NULL ? S_OK : E_OUTOFMEMORY;
}

_Check_return_ HRESULT  ToolTipServiceMetadata::DeleteElementFromNestedOwners(_Inout_ std::list<ctl::WeakRefPtr>::iterator &it)
{
    HRESULT hr = S_OK;
    if (m_isErasingNestedOwners)
    {
        // nested erase is detected and we don't expect it. so throw E_UNEXPECTED exception
        IFCEXPECT(false);
    }
    else
    {
        m_isErasingNestedOwners = true;
        it = m_nestedOwners->erase(it);
        m_isErasingNestedOwners = false;
    }

Cleanup:
    return hr;
}

ToolTipServiceMetadata::~ToolTipServiceMetadata()
{
    if (m_displayStateHandle != nullptr)
    {
        PowerSettingUnregisterNotification(m_displayStateHandle);
        m_displayStateHandle = nullptr;
    }

    m_tpOwner.Clear();
    m_tpContainer.Clear();
    m_tpCurrentPopup.Clear();
    m_tpOpenTimer.Clear();
    m_tpCloseTimer.Clear();
    m_tpSafeZoneCheckTimer.Clear();
    m_showOnDisabledOwners.clear();
    m_showOnDisabledRoots.clear();

    // avoid nested destroy if deleting m_nestedOwners trig another ToolTipService call.
    std::list<ctl::WeakRefPtr>* nestedOwners = m_nestedOwners;
    m_nestedOwners = nullptr;
    delete nestedOwners;
}

_Use_decl_annotations_
ULONG CALLBACK ToolTipServiceMetadata::DisplayStateNotification(PVOID pvContext, ULONG, PVOID pvSetting)
{
    ToolTipServiceMetadata* pThis = reinterpret_cast<ToolTipServiceMetadata*>(pvContext);

    POWERBROADCAST_SETTING* powerSetting = reinterpret_cast<POWERBROADCAST_SETTING*>(pvSetting);
    DWORD* pValue = reinterpret_cast<DWORD*>(powerSetting->Data);

    // Non-zero value indicates the display is on.
    pThis->m_displayOn = (*pValue != 0);

    return S_OK;
}

BOOLEAN ToolTipService::s_bOpeningAutomaticToolTip = FALSE;
AutomaticToolTipInputMode ToolTipService::s_lastEnterInputMode = AutomaticToolTipInputMode::None;
wf::Point ToolTipService::s_lastPointerEnteredPoint = {};
POINT ToolTipService::s_pointerPointWhenSafeZoneTimerStart = {};
ULONGLONG ToolTipService::s_lastToolTipClosedTime = 0;
INT32 ToolTipService::s_lastBetweenShowDelayMs = BETWEEN_SHOW_DELAY_MS;
bool ToolTipService::s_lastBetweenShowDelayWasExplicit = false;


_Check_return_
HRESULT
ToolTipService::RegisterToolTip(
    _In_ xaml::IDependencyObject* pOwner,
    _In_ xaml::IFrameworkElement* pContainer,
    _In_ IInspectable* pToolTipAsIInspectable,
    _In_ const bool isKeyboardAcceleratorToolTip)
{
    ASSERT(pOwner != NULL, L"ToolTip must have an owner");
    ASSERT(pContainer != NULL, L"ToolTip must have an container");
    ASSERT(pToolTipAsIInspectable != NULL, L"ToolTip can not be null");

    ctl::ComPtr<IToolTip> spToolTipObject;
    ctl::ComPtr<IToolTip> spIToolTip;
    ctl::ComPtr<IPointerEventHandler> spPointerEnteredHandler;
    ctl::ComPtr<IPointerEventHandler> spPointerExitedHandler;
    ctl::ComPtr<IPointerEventHandler> spPointerCaptureLostHandler;
    ctl::ComPtr<IPointerEventHandler> spPointerCanceledHandler;
    ctl::ComPtr<xaml::IRoutedEventHandler> spGotFocusHandler;
    ctl::ComPtr<xaml::IRoutedEventHandler> spLostFocusHandler;
    bool inputEventsAlreadyHookedUp = false;

    ToolTip* pToolTipNoRef;

    if (isKeyboardAcceleratorToolTip)
    {
        IFC_RETURN(ToolTipServiceFactory::GetKeyboardAcceleratorToolTipObjectStatic(pOwner, &spToolTipObject));
    }
    else
    {
        IFC_RETURN(ToolTipServiceFactory::GetToolTipObjectStatic(pOwner, &spToolTipObject));
    }

    if (spToolTipObject)
    {
        inputEventsAlreadyHookedUp = spToolTipObject.Cast<ToolTip>()->m_bInputEventsHookedUp;
    }

    // Set the tooltip before applying the delegates, otherwise the owner
    // will try to call into the tool tip services.
    IFC_RETURN(ConvertToToolTip(pToolTipAsIInspectable, &spIToolTip));

    pToolTipNoRef = spIToolTip.Cast<ToolTip>();
    IFC_RETURN(pToolTipNoRef->SetOwner(pOwner));
    IFC_RETURN(pToolTipNoRef->SetContainer(pContainer));

    if (isKeyboardAcceleratorToolTip)
    {
        IFC_RETURN(ToolTipServiceFactory::SetKeyboardAcceleratorToolTipObjectStatic(pOwner, pToolTipNoRef));
    }
    else
    {
        IFC_RETURN(ToolTipServiceFactory::SetToolTipObjectStatic(pOwner, pToolTipNoRef));
    }

    // If the owner is also the container, then we'll want to attach pointer events,
    // since nothing will be already listening to pointer events for us.
    if (ctl::are_equal(pOwner, pContainer) && !inputEventsAlreadyHookedUp)
    {
        ctl::ComPtr<IFrameworkElement> ownerAsFE;

        IFC_RETURN(ctl::do_query_interface(ownerAsFE, pOwner));

        FrameworkElement* pOwnerAsFENoRef = static_cast<FrameworkElement*>(ownerAsFE.Get());

        spPointerEnteredHandler.Attach(
            new StaticMemberEventHandler<
                IPointerEventHandler,
                IInspectable,
                IPointerRoutedEventArgs>(&ToolTipService::OnOwnerPointerEntered));
        IFC_RETURN(pOwnerAsFENoRef->add_PointerEntered(spPointerEnteredHandler.Get(), &pToolTipNoRef->m_ownerPointerEnteredToken));

        spPointerExitedHandler.Attach(
            new StaticMemberEventHandler<
                IPointerEventHandler,
                IInspectable,
                IPointerRoutedEventArgs>(&ToolTipService::OnOwnerPointerExitedOrLostOrCanceled));
        IFC_RETURN(pOwnerAsFENoRef->add_PointerExited(spPointerExitedHandler.Get(), &pToolTipNoRef->m_ownerPointerExitedToken));

        spPointerCaptureLostHandler.Attach(
            new StaticMemberEventHandler<
                IPointerEventHandler,
                IInspectable,
                IPointerRoutedEventArgs>(&ToolTipService::OnOwnerPointerExitedOrLostOrCanceled));
        IFC_RETURN(pOwnerAsFENoRef->add_PointerCaptureLost(spPointerCaptureLostHandler.Get(), &pToolTipNoRef->m_ownerPointerCaptureLostToken));

        spPointerCanceledHandler.Attach(
            new StaticMemberEventHandler<
                IPointerEventHandler,
                IInspectable,
                IPointerRoutedEventArgs>(&ToolTipService::OnOwnerPointerExitedOrLostOrCanceled));
        IFC_RETURN(pOwnerAsFENoRef->add_PointerCanceled(spPointerCanceledHandler.Get(), &pToolTipNoRef->m_ownerPointerCanceledToken));

        spGotFocusHandler.Attach(
            new StaticMemberEventHandler<
                xaml::IRoutedEventHandler,
                IInspectable,
                IRoutedEventArgs>(&ToolTipService::OnOwnerGotFocus));
        IFC_RETURN(pOwnerAsFENoRef->add_GotFocus(spGotFocusHandler.Get(), &pToolTipNoRef->m_ownerGotFocusToken));

        spLostFocusHandler.Attach(
            new StaticMemberEventHandler<
                xaml::IRoutedEventHandler,
                IInspectable,
                IRoutedEventArgs>(&ToolTipService::OnOwnerLostFocus));
        IFC_RETURN(pOwnerAsFENoRef->add_LostFocus(spLostFocusHandler.Get(), &pToolTipNoRef->m_ownerLostFocusToken));

        pToolTipNoRef->m_bInputEventsHookedUp = TRUE;
    }

    BOOLEAN showOnDisabled = FALSE;
    IFC_RETURN(ToolTipServiceFactory::GetShowOnDisabledStatic(pOwner, &showOnDisabled));
    if (showOnDisabled)
    {
        IFC_RETURN(RegisterShowOnDisabledOwner(pOwner));
    }

    return S_OK;
}

_Check_return_
HRESULT
ToolTipService::RegisterToolTipFromCore(
    _In_ CDependencyObject* owner,
    _In_ CFrameworkElement* container)
{
    ctl::ComPtr<DependencyObject> ownerPeer;
    ctl::ComPtr<DependencyObject> containerPeer;
    CValue toolTipValue;
    ctl::ComPtr<IInspectable> toolTip;

    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(owner, &ownerPeer));

    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(container, &containerPeer));
    IFC_RETURN(owner->GetValue(owner->GetPropertyByIndexInline(KnownPropertyIndex::ToolTipService_ToolTip), &toolTipValue));
    IFC_RETURN(CValueBoxer::UnboxObjectValue(&toolTipValue, /* pTargetType */ nullptr, &toolTip));

    if (ownerPeer && containerPeer && toolTip)
    {
        ctl::ComPtr<xaml::IFrameworkElement> containerPeerAsFE;

        IFC_RETURN(containerPeer.As(&containerPeerAsFE));
        IFC_RETURN(RegisterToolTip(ownerPeer.Get(), containerPeerAsFE.Get(), toolTip.Get(), false /*isKeyboardAcceleratorToolTip*/));
    }

    return S_OK;
}

_Check_return_
HRESULT
ToolTipService::UnregisterToolTip(
    _In_ xaml::IDependencyObject* pOwner,
    _In_ xaml::IFrameworkElement* pContainer,
    _In_ const bool isKeyboardAcceleratorToolTip)
{
    ASSERT(pOwner, L"owner element is required");
    ASSERT(pContainer, L"container element is required");

    ctl::ComPtr<DependencyObject> spOwnerConcrete = static_cast<DependencyObject*>(pOwner);
    ctl::ComPtr<FrameworkElement> spContainerConcrete = static_cast<FrameworkElement*>(pContainer);
    ctl::ComPtr<IToolTip> spToolTipObject;
    ctl::ComPtr<ToolTip> spToolTipObjectConcrete;

    if (isKeyboardAcceleratorToolTip)
    {
        IFC_RETURN(ToolTipServiceFactory::GetKeyboardAcceleratorToolTipObjectStatic(pOwner, &spToolTipObject));
    }
    else
    {
        IFC_RETURN(ToolTipServiceFactory::GetToolTipObjectStatic(pOwner, &spToolTipObject));
    }

    // The tooltip was never registered, e.g. it was set on a Hyperlink before the Hyperlink
    // had a containing element. There is nothing to unregister.
    if (!spToolTipObject)
    {
        return S_OK;
    }

    spToolTipObjectConcrete = spToolTipObject.Cast<ToolTip>();
    ASSERT(spToolTipObjectConcrete);

    if (spToolTipObjectConcrete->m_bInputEventsHookedUp)
    {
        IFC_RETURN(spContainerConcrete->remove_PointerEntered(spToolTipObjectConcrete->m_ownerPointerEnteredToken));
        IFC_RETURN(spContainerConcrete->remove_PointerExited(spToolTipObjectConcrete->m_ownerPointerExitedToken));
        IFC_RETURN(spContainerConcrete->remove_PointerCaptureLost(spToolTipObjectConcrete->m_ownerPointerCaptureLostToken));
        IFC_RETURN(spContainerConcrete->remove_PointerCanceled(spToolTipObjectConcrete->m_ownerPointerCanceledToken));
        IFC_RETURN(spContainerConcrete->remove_GotFocus(spToolTipObjectConcrete->m_ownerGotFocusToken));
        IFC_RETURN(spContainerConcrete->remove_LostFocus(spToolTipObjectConcrete->m_ownerLostFocusToken));
    }

    IFC_RETURN(spToolTipObjectConcrete->SetOwner(NULL));
    IFC_RETURN(spToolTipObjectConcrete->SetContainer(NULL));

    // Close the ToolTip if it's open, or cancel it from opening if it's in the process of opening
    IFC_RETURN(OnOwnerLeaveInternal(pOwner));

    KnownPropertyIndex toolTipPropertyIndex = isKeyboardAcceleratorToolTip ? KnownPropertyIndex::ToolTipService_KeyboardAcceleratorToolTipObject :
                                                                             KnownPropertyIndex::ToolTipService_ToolTipObject;
    IFC_RETURN(spOwnerConcrete->ClearValue(
        MetadataAPI::GetDependencyPropertyByIndex(toolTipPropertyIndex)));

    ctl::ComPtr<IToolTip> remainingToolTip;
    ToolTipService::GetActualToolTipObjectStatic(pOwner, &remainingToolTip);
    if (!remainingToolTip)
    {
        IFC_RETURN(UnregisterShowOnDisabledOwner(pOwner));
    }

    return S_OK;
}

void ToolTipService::GetActualToolTipObjectStatic(
    _In_ xaml::IDependencyObject* pElement,
    _Outptr_result_maybenull_ xaml_controls::IToolTip** ppValue)
{
    // Try to get the actual public tooltip object
    IFCFAILFAST(DependencyObject::GetAttachedValueByKnownIndex(
        static_cast<DirectUI::DependencyObject*>(pElement),
        KnownPropertyIndex::ToolTipService_ToolTipObject,
        ppValue));

    // If public tooltip doesn't exist, then look for keyboard accelerator tooltip.
    if (*ppValue == nullptr)
    {
        IFCFAILFAST(DependencyObject::GetAttachedValueByKnownIndex(
            static_cast<DirectUI::DependencyObject*>(pElement),
            KnownPropertyIndex::ToolTipService_KeyboardAcceleratorToolTipObject,
            ppValue));
    }
}

_Check_return_
HRESULT
ToolTipService::UnregisterToolTipFromCore(
    _In_ CDependencyObject* owner,
    _In_ CFrameworkElement* container)
{
    ctl::ComPtr<DependencyObject> ownerPeer;
    ctl::ComPtr<DependencyObject> containerPeer;

    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(owner, &ownerPeer));
    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(container, &containerPeer));

    if (ownerPeer && containerPeer)
    {
        ctl::ComPtr<xaml::IFrameworkElement> containerPeerAsFE;

        IFC_RETURN(containerPeer.As(&containerPeerAsFE));
        IFC_RETURN(UnregisterToolTip(ownerPeer.Get(), containerPeerAsFE.Get(),false  /*isKeyboardAcceleratorToolTip*/));
    }

    return S_OK;
}

// ToolTip will not be closed until Pointer moves out of safe zone
// A timer is started when ToolTip is open, and then check if pointer is in the safe zone periodically.
// Because Keyboard also opens ToolTip, s_pointerPointWhenSafeZoneTimerStart is used to determine if pointer is moved or not after.
_Check_return_ HRESULT
ToolTipService::OnSafeZoneCheck()
{

    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;
    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    // When screen is off, stop the scheduled timer to avoid battery drain like BUG 1735672 and BUG 1735672
    if (!pToolTipServiceMetadataNoRef->m_displayOn && pToolTipServiceMetadataNoRef->m_tpSafeZoneCheckTimer)
    {
        pToolTipServiceMetadataNoRef->m_tpSafeZoneCheckTimer->Stop();
        IFC_RETURN(ToolTipService::CancelAutomaticToolTip());
        return S_OK;
    }

    if (auto tooltip = static_cast<ToolTip*>(pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.Get()))
    {
        // We don't not use PointerPointStatic get_Position here, since it is based on the current window.
        // This prevents us from getting the right position in out of window ToolTip cases.
        // We call GetCursorPos() to get the screen based position instead of each window based position.
        POINT pointerPosition;
        if (GetCursorPos(&pointerPosition))
        {
            auto startPosition = ToolTipService::s_pointerPointWhenSafeZoneTimerStart;
            if (fabs(startPosition.x - pointerPosition.x) < 0.1 && fabs(startPosition.y - pointerPosition.y) < 0.1)
            {
                // Pointer not moved, avoid to dismiss keyboard opened ToolTip
                return S_OK;
            }
            IFC_RETURN(tooltip->HandlePointInSafeZone(pointerPosition));
        }
    }
    return S_OK;
}

_Check_return_ HRESULT
ToolTipService::StartSafeZoneCheckTimer(
    _In_ ToolTipServiceMetadata* pToolTipServiceMetadataNoRef)
{
    if (!pToolTipServiceMetadataNoRef->m_tpSafeZoneCheckTimer.Get())
    {
        wf::TimeSpan interval;
        interval.Duration = s_safeZoneCheckTimerDuration;

        ctl::ComPtr<msy::IDispatcherQueue> dispatcherQueue;
        ctl::ComPtr<msy::IDispatcherQueueTimer> dispatcherQueueTimer;

        IFC_RETURN(GetDispatcherQueueForCurrentThread(&dispatcherQueue));

        IFC_RETURN(dispatcherQueue->CreateTimer(&dispatcherQueueTimer));

        EventRegistrationToken token;

        IFC_RETURN(dispatcherQueueTimer->add_Tick(
            WRLHelper::MakeAgileCallback<wf::ITypedEventHandler<msy::DispatcherQueueTimer*, IInspectable*>>(
                [](msy::IDispatcherQueueTimer* sender, IInspectable* args) -> HRESULT
                {
                    IFC_RETURN(OnSafeZoneCheck());
                    return S_OK;
                }).Get(), &token));

        IFC_RETURN(dispatcherQueueTimer->put_Interval(interval));

        pToolTipServiceMetadataNoRef->SetSafeZoneTimer(dispatcherQueueTimer.Get());
    }

    IFC_RETURN(pToolTipServiceMetadataNoRef->m_tpSafeZoneCheckTimer->Start());

    GetCursorPos(&ToolTipService::s_pointerPointWhenSafeZoneTimerStart);

    return S_OK;
}

_Check_return_
HRESULT
ToolTipService::OpenAutomaticToolTip(
    _In_opt_ IInspectable* pUnused1,
    _In_opt_ IInspectable* pUnused2)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<IToolTip> spToolTipObject;
    ctl::ComPtr<xaml::IDependencyObject> spOwner;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (pToolTipServiceMetadataNoRef->m_tpOpenTimer)
    {
        IFC(pToolTipServiceMetadataNoRef->m_tpOpenTimer->Stop());
    }

    ASSERT(pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.Get() == NULL);

    // ToolTipService does not open ToolTips automatically on Xbox.
    if (XboxUtility::IsOnXbox())
    {
        goto Cleanup;
    }

    {
        CStaticLock lock;

        // If m_tpOwner or m_tpContainer is null, we received a Tick when the timer was already stopped.
        // Can't just check if timer was stopped because we sometimes call this directly.
        if (!pToolTipServiceMetadataNoRef->m_tpOwner || !pToolTipServiceMetadataNoRef->m_tpContainer)
        {
            goto Cleanup;
        }

        if (!static_cast<FrameworkElement*>(pToolTipServiceMetadataNoRef->m_tpContainer.Get())->IsInLiveTree())
        {
            goto Cleanup;
        }

        spOwner = pToolTipServiceMetadataNoRef->m_tpOwner.Get();

        bool isToolTipEnabled = true;
        IFC(IsToolTipEnabled(spOwner.Get(), &isToolTipEnabled));
        if (!isToolTipEnabled)
        {
            goto Cleanup;
        }

        if (pToolTipServiceMetadataNoRef->m_isCurrentOwnerDisabled)
        {
            BOOLEAN showOnDisabled = FALSE;
            IFC(ToolTipServiceFactory::GetShowOnDisabledStatic(spOwner.Get(), &showOnDisabled));
            if (!showOnDisabled)
            {
                goto Cleanup;
            }
        }

        ToolTipService::GetActualToolTipObjectStatic(spOwner.Get(), &spToolTipObject);
        ASSERT(spToolTipObject.Get(), L"ToolTip must have been registered");
        IFCPTR(spToolTipObject);

        spToolTipObject.Cast<ToolTip>()->m_inputMode = s_lastEnterInputMode;

        s_bOpeningAutomaticToolTip = TRUE;
        hr = spToolTipObject->put_IsOpen(TRUE);
        s_bOpeningAutomaticToolTip = FALSE;
        IFC(hr);
    }

    IFC(StartSafeZoneCheckTimer(pToolTipServiceMetadataNoRef));

    if (spOwner && IsAttachedPropertySet(spOwner.Get(), KnownPropertyIndex::ToolTipService_ShowDuration))
    {
        INT32 showDurationMs = INT_MAX;
        IFC(ToolTipServiceFactory::GetShowDurationStatic(spOwner.Get(), &showDurationMs));
        if (showDurationMs < INT_MAX)
        {
            if (pToolTipServiceMetadataNoRef->m_tpCloseTimer.Get() == nullptr)
            {
                ctl::ComPtr<DispatcherTimer> spNewCloseTimer;
                ctl::ComPtr<wf::IEventHandler<IInspectable*>> spCloseTimerTickEventHandler;
                EventRegistrationToken closeTimerTickToken;

                IFC(ctl::make<DispatcherTimer>(&spNewCloseTimer));
                pToolTipServiceMetadataNoRef->SetCloseTimer(spNewCloseTimer.Get());

                spCloseTimerTickEventHandler.Attach(
                    new StaticMemberEventHandler<
                        wf::IEventHandler<IInspectable*>,
                        IInspectable,
                        IInspectable>(&ToolTipService::OnCloseTimerTick));
                IFC(pToolTipServiceMetadataNoRef->m_tpCloseTimer->add_Tick(spCloseTimerTickEventHandler.Get(), &closeTimerTickToken));
            }

            wf::TimeSpan showDurationTimeSpan = {};
            showDurationTimeSpan.Duration = static_cast<INT64>(showDurationMs) * TICKS_PER_MILLISECOND;
            IFC(pToolTipServiceMetadataNoRef->m_tpCloseTimer->put_Interval(showDurationTimeSpan));
            IFC(pToolTipServiceMetadataNoRef->m_tpCloseTimer->Start());
        }
    }

Cleanup:
    RRETURN(hr);
}

_Check_return_
HRESULT
ToolTipService::CloseAutomaticToolTip(
    _In_opt_ IInspectable* pUnused1,
    _In_opt_ IInspectable* pUnused2)
{
    HRESULT hr = S_OK;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (pToolTipServiceMetadataNoRef->m_tpCloseTimer.Get() != nullptr)
    {
        IFC(pToolTipServiceMetadataNoRef->m_tpCloseTimer->Stop());
    }

    if (pToolTipServiceMetadataNoRef->m_tpSafeZoneCheckTimer)
    {
        IFC(pToolTipServiceMetadataNoRef->m_tpSafeZoneCheckTimer->Stop());
    }

    if (pToolTipServiceMetadataNoRef->m_tpCurrentToolTip)
    {
        ASSERT(pToolTipServiceMetadataNoRef->m_tpCurrentPopup != nullptr);

        s_lastBetweenShowDelayMs = BETWEEN_SHOW_DELAY_MS;
        s_lastBetweenShowDelayWasExplicit = false;
        if (pToolTipServiceMetadataNoRef->m_tpOwner &&
            IsAttachedPropertySet(pToolTipServiceMetadataNoRef->m_tpOwner.Get(), KnownPropertyIndex::ToolTipService_BetweenShowDelay))
        {
            INT32 betweenShowDelayMs = BETWEEN_SHOW_DELAY_MS;
            if (SUCCEEDED(ToolTipServiceFactory::GetBetweenShowDelayStatic(pToolTipServiceMetadataNoRef->m_tpOwner.Get(), &betweenShowDelayMs)))
            {
                s_lastBetweenShowDelayMs = betweenShowDelayMs;
                s_lastBetweenShowDelayWasExplicit = true;
            }
        }

        pToolTipServiceMetadataNoRef->m_tpCurrentToolTip->put_IsOpen(FALSE);

        s_lastToolTipClosedTime = GetTickCount64();
    }

    if (pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone)
    {
        ctl::ComPtr<xaml::IDependencyObject> owner;
        IFC(pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone.As(&owner));
        pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone = nullptr;
        IFC(ToolTipService::RemoveFromNestedOwners(owner.Get()));
    }

Cleanup:
    RRETURN(hr);
}

_Check_return_
HRESULT
ToolTipService::OnCloseTimerTick(
    _In_opt_ IInspectable* /*pUnused1*/,
    _In_opt_ IInspectable* /*pUnused2*/)
{
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    // If the pointer already exited the owner and the tooltip was only kept open by the safe zone
    // (for example, resting on the tooltip itself), cancel owner state so the next hover over the
    // same owner reopens the tooltip cleanly. Otherwise keep owner state so the tooltip does not
    // immediately reopen while the pointer remains over the owner.
    if (pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone)
    {
        IFC_RETURN(CancelAutomaticToolTip());
    }
    else
    {
        IFC_RETURN(CloseAutomaticToolTip(nullptr, nullptr));
    }

    return S_OK;
}

_Check_return_
HRESULT
ToolTipService::ConvertToToolTip(
    _In_ IInspectable* pObjectIn,
    _Outptr_ IToolTip** ppReturnValue)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<IToolTip> spIToolTip;
    ctl::ComPtr<xaml::IDependencyObject> spObjectInParent;

    IFCPTR(ppReturnValue);
    *ppReturnValue = NULL;

    spIToolTip = ctl::query_interface_cast<IToolTip>(pObjectIn);
    if (!spIToolTip)
    {
        ctl::ComPtr<IFrameworkElement> spObjectInAsIFE;
        ctl::ComPtr<ToolTip> spNewToolTip;

        if (SUCCEEDED(ctl::do_query_interface(spObjectInAsIFE, pObjectIn)))
        {
            IFC(spObjectInAsIFE->get_Parent(&spObjectInParent));
            if (spObjectInParent)
            {
                ctl::ComPtr<IToolTip> spObjectInParentAsIToolTip;
                spObjectInParentAsIToolTip = spObjectInParent.AsOrNull<IToolTip>();
                if (spObjectInParentAsIToolTip)
                {
                    IFC(spObjectInParentAsIToolTip.MoveTo(ppReturnValue));
                    goto Cleanup;
                }
            }
        }

        IFC(ctl::make<ToolTip>(&spNewToolTip));

        IFC(spNewToolTip->put_Content(pObjectIn));
        spIToolTip = spNewToolTip;
    }

    IFC(spIToolTip.MoveTo(ppReturnValue));

Cleanup:
    RRETURN(hr);
}

_Check_return_
HRESULT
ToolTipService::OnOwnerEnterInternal(
    _In_ IInspectable* pSender,
    _In_ IInspectable* pSource,
    _In_ AutomaticToolTipInputMode mode,
    _In_ bool isDisabledOwner)
{
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;

    EventRegistrationToken openTimerTickToken;
    wf::TimeSpan initialShowDelayTimeSpan = {};
    bool isSenderLastEnterSource = false;

    ctl::ComPtr<xaml::IDependencyObject> spSenderAsDO;
    IFC_RETURN(ctl::do_query_interface(spSenderAsDO, pSender));

    bool isToolTipEnabled = true;
    IFC_RETURN(IsToolTipEnabled(spSenderAsDO.Get(), &isToolTipEnabled));
    if (!isToolTipEnabled)
    {
        return S_OK;
    }

    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    IFC_RETURN(ctl::are_equal(pToolTipServiceMetadataNoRef->m_tpLastEnterSource.Get(), pSource, &isSenderLastEnterSource));
    if (pToolTipServiceMetadataNoRef->m_tpLastEnterSource &&
        isSenderLastEnterSource)
    {
        // ToolTipService had processed this event once before, when it fired on the child
        // skip it now
        return S_OK;
    }

    if (pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.Get() != nullptr)
    {
        ctl::ComPtr<IToolTip> spToolTipObject;

        ToolTipService::GetActualToolTipObjectStatic(spSenderAsDO.Get(), &spToolTipObject);

        if (spToolTipObject.Get() != pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.Get())
        {
            // first close the previous ToolTip if entering nested elements with tooltips
            IFC_RETURN(CloseAutomaticToolTip(nullptr, nullptr));
        }
        else
        {
            // reentering the same element
            return S_OK;
        }
    }

    {
        CStaticLock lock;
        ctl::ComPtr<xaml::IFrameworkElement> spContainer;

        IFC_RETURN(GetContainerFromOwner(spSenderAsDO.Get(), &spContainer));

        pToolTipServiceMetadataNoRef->SetOwner(spSenderAsDO.Get());
        pToolTipServiceMetadataNoRef->SetContainer(spContainer.Get());
        pToolTipServiceMetadataNoRef->SetLastEnterSource(pSource);
        pToolTipServiceMetadataNoRef->m_isCurrentOwnerDisabled = isDisabledOwner;
    }

    ASSERT(pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.Get() == nullptr);

    // open the ToolTip after the InitialShowDelay interval expires
    if (pToolTipServiceMetadataNoRef->m_tpOpenTimer.Get() == nullptr)
    {
        ctl::ComPtr<DispatcherTimer> spNewDispatcherTimer;
        ctl::ComPtr<wf::IEventHandler<IInspectable*>> spOpenTimerTickEventHandler;

        IFC_RETURN(ctl::make<DispatcherTimer>(&spNewDispatcherTimer));
        pToolTipServiceMetadataNoRef->SetOpenTimer(spNewDispatcherTimer.Get());

        spOpenTimerTickEventHandler.Attach(
            new StaticMemberEventHandler<
                wf::IEventHandler<IInspectable*>,
                IInspectable,
                IInspectable>(&ToolTipService::OpenAutomaticToolTip));
        IFC_RETURN(pToolTipServiceMetadataNoRef->m_tpOpenTimer->add_Tick(spOpenTimerTickEventHandler.Get(), &openTimerTickToken));
    }

    s_lastEnterInputMode = mode;

    const ULONGLONG now = GetTickCount64();
    const BOOLEAN useReshowTimer =
        (s_lastToolTipClosedTime != 0) &&
        (s_lastBetweenShowDelayMs > 0) &&
        ((now - s_lastToolTipClosedTime) < static_cast<ULONGLONG>(s_lastBetweenShowDelayMs));
    IFC_RETURN(GetInitialShowDelay(spSenderAsDO.Get(), mode, useReshowTimer, &initialShowDelayTimeSpan));
    IFC_RETURN(pToolTipServiceMetadataNoRef->m_tpOpenTimer->put_Interval(initialShowDelayTimeSpan));
    IFC_RETURN(pToolTipServiceMetadataNoRef->m_tpOpenTimer->Start());

    return S_OK;
}

// Used to handle MouseLeave on a ToolTip's owner FrameworkElement.
_Check_return_
HRESULT
ToolTipService::OnOwnerLeaveInternal(
    _In_ IInspectable* pSender)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<xaml::IDependencyObject> spSenderAsDO;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;
    bool areEqual = false;

    IFC(ctl::do_query_interface(spSenderAsDO, pSender));
    ASSERT(spSenderAsDO.Get());
    IFCPTR(spSenderAsDO);

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    IFC(ctl::are_equal(spSenderAsDO.Get(), pToolTipServiceMetadataNoRef->m_tpOwner.Get(), &areEqual));
    if (areEqual)
    {
        // No need to call RemoveFromNestedOwners() since CancelAutomaticToolTip calls it.
        IFC(CancelAutomaticToolTip());
    }
    else
    {
        IFC(RemoveFromNestedOwners(spSenderAsDO.Get()));
    }

Cleanup:
    RRETURN(hr);
}

// If there is an automatic ToolTip in the process of opening, stop it from opening.
// If one is already open, close it.
// Clear any state associated with the current automatic ToolTip and its owner.
_Check_return_ HRESULT
ToolTipService::CancelAutomaticToolTip()
{
    HRESULT hr = S_OK;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (!pToolTipServiceMetadataNoRef->m_tpCurrentToolTip)
    {
        // ToolTip had not been opened yet

        // There are some strange cases where the owner will get a leave but not an enter.
        // The _openTimer is initialized in the enter, so we need to make sure it is there
        // before we try to stop it.

        if (pToolTipServiceMetadataNoRef->m_tpOpenTimer)
        {
            IFC(pToolTipServiceMetadataNoRef->m_tpOpenTimer->Stop());
        }
    }
    else
    {
        IFC(CloseAutomaticToolTip(NULL, NULL));
    }

    {
        CStaticLock lock;

        if (pToolTipServiceMetadataNoRef->m_tpOwner)
        {
            IFC(RemoveFromNestedOwners(pToolTipServiceMetadataNoRef->m_tpOwner.Get()));
            pToolTipServiceMetadataNoRef->m_tpOwner.Clear();
        }
        pToolTipServiceMetadataNoRef->m_tpContainer.Clear();
        pToolTipServiceMetadataNoRef->m_tpLastEnterSource.Clear();
        pToolTipServiceMetadataNoRef->m_isCurrentOwnerDisabled = false;
    }

Cleanup:
    RRETURN(hr);
}

/* static */ _Check_return_ HRESULT ToolTipService::EnsureHandlersAttachedToRootElement(_In_ VisualTree* visualTree)
{
    ToolTipServiceMetadata* toolTipServiceMetadataNoRef = nullptr;

    CUIElement* coreRootElement = visualTree->GetPublicRootVisual();

    DependencyObject* rootElementDO = coreRootElement->GetDXamlPeer();
    ASSERT(ctl::is<IUIElement>(rootElementDO));
    IUIElement* rootElement = static_cast<DirectUI::UIElement*>(rootElementDO);

    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(toolTipServiceMetadataNoRef));

    if (std::find(
        toolTipServiceMetadataNoRef->m_rootElementsWithHandlersNoRef.begin(),
        toolTipServiceMetadataNoRef->m_rootElementsWithHandlersNoRef.end(),
        rootElement) == toolTipServiceMetadataNoRef->m_rootElementsWithHandlersNoRef.end())
    {
        // These event handlers are never detached, but they will not leak the root element. They take references on the core
        // CUIElement. The DXaml layer's peer DirectUI::UIElement has a separate ref count, and when the DXaml peer is released,
        // it calls into the core to detach all event handlers. See DirectUI::DependencyObject::DisconnectFrameworkPeerCore's
        // loop over its m_pEventMap.

        ctl::ComPtr<IPointerEventHandler> spRootVisualPointerMovedHandler;
        EventRegistrationToken pointerMoveToken;
        spRootVisualPointerMovedHandler.Attach(
            new StaticMemberEventHandler<
                IPointerEventHandler,
                IInspectable,
                IPointerRoutedEventArgs>(&ToolTipService::OnRootVisualPointerMoved));

        IFC_RETURN(rootElement->add_PointerMoved(spRootVisualPointerMovedHandler.Get(), &pointerMoveToken));

        ctl::ComPtr<xaml::ISizeChangedEventHandler> spRootVisualSizeChangedHandler;
        EventRegistrationToken sizeChangedToken;
        spRootVisualSizeChangedHandler.Attach(
            new StaticMemberEventHandler<
                xaml::ISizeChangedEventHandler,
                IInspectable,
                ISizeChangedEventArgs>(&ToolTipService::OnRootVisualSizeChanged));

        ASSERT(ctl::is<IFrameworkElement>(rootElement));
        IFrameworkElement* rootFrameworkElement = static_cast<DirectUI::FrameworkElement*>(rootElement);
        IFC_RETURN(rootFrameworkElement->add_SizeChanged(spRootVisualSizeChangedHandler.Get(), &sizeChangedToken));

        toolTipServiceMetadataNoRef->m_rootElementsWithHandlersNoRef.emplace_back(rootElement);
    }

    return S_OK;
}

/* static */ void ToolTipService::OnPublicRootRemoved(_In_ CUIElement* publicRoot)
{
    // This function can be called in a shutdown path after the ToolTipService has already been destroyed.
    // No need to (re)create the ToolTipService here since we only get it to remove handlers.
    ToolTipServiceMetadata* toolTipServiceMetadataNoRef = nullptr;
    IFCFAILFAST(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(
        toolTipServiceMetadataNoRef,
        false /*createIfNeeded*/));

    if (toolTipServiceMetadataNoRef)
    {
        IUIElement* rootElement = static_cast<DirectUI::UIElement*>(publicRoot->GetDXamlPeer());

        if (rootElement != nullptr)
        {
            toolTipServiceMetadataNoRef->m_rootElementsWithHandlersNoRef.erase(
                std::remove(
                    toolTipServiceMetadataNoRef->m_rootElementsWithHandlersNoRef.begin(),
                    toolTipServiceMetadataNoRef->m_rootElementsWithHandlersNoRef.end(),
                    rootElement),
                toolTipServiceMetadataNoRef->m_rootElementsWithHandlersNoRef.end());
        }

        // Teardown delivers no pointer exit/lost/canceled event, and the safe-zone timer treats a
        // stationary cursor as intentional, so cancel any open pointer ToolTip in the removed tree here.
        if (toolTipServiceMetadataNoRef->m_tpCurrentToolTip)
        {
            // Default to cancelling: a current ToolTip with a null owner is anomalous, so cancel defensively.
            bool ownerInRemovedTree = true;

            if (auto owner = toolTipServiceMetadataNoRef->m_tpOwner.Get())
            {
                // Only cancel if the ToolTip's owner lives in the removed tree, sparing other islands.
                ownerInRemovedTree = false;
                ctl::ComPtr<xaml::IDependencyObject> ownerDO(owner);
                if (CDependencyObject* ownerHandle = ownerDO.Cast<DependencyObject>()->GetHandle())
                {
                    VisualTree* ownerVisualTree = VisualTree::GetForElementNoRef(ownerHandle);
                    if (ownerVisualTree != nullptr && ownerVisualTree->GetPublicRootVisual() == publicRoot)
                    {
                        ownerInRemovedTree = true;
                    }
                }
            }

            if (ownerInRemovedTree)
            {
                // Best-effort teardown path (callers ignore failures); Stop()/CancelAutomaticToolTip()
                // may fail benignly on a draining dispatcher or already-removed popup root, so don't crash.
                if (toolTipServiceMetadataNoRef->m_tpSafeZoneCheckTimer)
                {
                    IGNOREHR(toolTipServiceMetadataNoRef->m_tpSafeZoneCheckTimer->Stop());
                }

                // Clear the cached safe-zone start point so a pending timer tick can't early-return.
                ToolTipService::s_pointerPointWhenSafeZoneTimerStart = {};

                // CancelAutomaticToolTip() can bail early via IFC; trace the swallowed failure and then
                // unconditionally clear the tracked state so nothing outlives the destroyed root.
                const HRESULT cancelHr = ToolTipService::CancelAutomaticToolTip();
                if (FAILED(cancelHr))
                {
                    TRACE(TraceAlways, L"ToolTipService::OnPublicRootRemoved: CancelAutomaticToolTip failed with 0x%08X during teardown; clearing ToolTip state unconditionally.", cancelHr);

                    CStaticLock lock;
                    toolTipServiceMetadataNoRef->m_tpCurrentToolTip.Clear();
                    toolTipServiceMetadataNoRef->m_tpCurrentPopup.Clear();
                    toolTipServiceMetadataNoRef->m_tpOwner.Clear();
                    toolTipServiceMetadataNoRef->m_tpContainer.Clear();
                    toolTipServiceMetadataNoRef->m_tpLastEnterSource.Clear();
                    toolTipServiceMetadataNoRef->m_isCurrentOwnerDisabled = false;
                }
            }
        }
    }
}

_Check_return_ HRESULT
ToolTipService::GetToolTipOwnersBoundary(
    _In_ ctl::ComPtr<xaml::IDependencyObject> const& ownerDO, _Out_ XRECTF_RB *ownerBounds)
{
    XRECTF_RB bounds;
    auto owner = ownerDO.AsOrNull<xaml::IUIElement>();
    if (owner)
    {
        IFC_RETURN(ToolTipService::GetGlobalBoundsLogical(owner, &bounds));
    }
    else
    {
        ctl::ComPtr<xaml::Documents::ITextElement> ownerAsTextElement = ownerDO.AsOrNull<xaml::Documents::ITextElement>();

        if (ownerAsTextElement)
        {
            CCoreServices *pCore = static_cast<CCoreServices*>(DXamlCore::GetCurrent()->GetHandle());

            XRECTF boundingRect;
            IFC_RETURN(pCore->GetTextElementBoundingRect(ownerAsTextElement.Cast<TextElement>()->GetHandle(), &boundingRect));
            bounds = ToXRectFRB(boundingRect);
        }
        else
        {
            return E_FAIL;
        }
    }

    if (DoubleUtil::IsInfinity(bounds.left) || DoubleUtil::IsNaN(bounds.left) ||
        DoubleUtil::IsInfinity(bounds.top) || DoubleUtil::IsNaN(bounds.top) ||
        DoubleUtil::IsInfinity(bounds.right) || DoubleUtil::IsNaN(bounds.right) ||
        DoubleUtil::IsInfinity(bounds.bottom) || DoubleUtil::IsNaN(bounds.bottom))
    {
        *ownerBounds = {};
    }
    else
    {
        *ownerBounds = bounds;
    }
    return S_OK;
}

_Check_return_ HRESULT
ToolTipService::HandleToolTipSafeZone(
    _In_ wf::Point point,
    _In_ ctl::ComPtr<xaml::IUIElement> const& toolTip,
    _In_ ctl::ComPtr<xaml::IDependencyObject> const& ownerDO)
{
    // On WindowsCore, because message event queue, even if ToolTip is unhooked from CoreWindow during the same PointerMove event handling,
    // CoreWindows.PointerMove event is still be received by ToolTip, and it makes the current ToolTip doesn't match with ToolTip from the event.
    // so we should only handle the tooltip if it's the current ToolTip.
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    auto current = pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.Get();
    if (!current || !ctl::are_equal(ctl::iinspectable_cast(current), ctl::iinspectable_cast(toolTip.Get())))
    {
        return S_OK;
    }

    // owner bounds in global space
    XRECTF_RB ownerBounds = {};
    IFC_RETURN(GetToolTipOwnersBoundary(ownerDO, &ownerBounds));

    // tooltip bounds in global space
    XRECTF_RB toolTipBounds = {};
    IFC_RETURN(ToolTipService::GetGlobalBoundsLogical(toolTip, &toolTipBounds));

    // outside of safe zone, close ToolTip
    if (!ToolTipService::IsToolTipInSafeZone(point, ownerBounds, toolTipBounds))
    {
        IFC_RETURN(ToolTipService::CancelAutomaticToolTip());
    }
    return S_OK;
}

_Check_return_
HRESULT
ToolTipService::CloseToolTipInternal(
    _In_opt_ IKeyRoutedEventArgs* pIKeyRoutedEventArgs)
{
    HRESULT hr = S_OK;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;
    wsy::VirtualKey key = wsy::VirtualKey_None;

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (pToolTipServiceMetadataNoRef->m_tpOpenTimer.Get() == NULL)
    {
        goto Cleanup;
    }

    // close the opened ToolTip or cancel mouse hover
    if (pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.Get() == NULL)
    {
        pToolTipServiceMetadataNoRef->m_tpOpenTimer.Get()->Stop();
        goto Cleanup;
    }

    if (pIKeyRoutedEventArgs != NULL)
    {
        IFC(pIKeyRoutedEventArgs->get_Key(&key));
        if (IsSpecialKey(key))
        {
            goto Cleanup;
        }
    }

    IFC(CloseAutomaticToolTip(NULL, NULL));

Cleanup:
    RRETURN(hr);
}

BOOLEAN
ToolTipService::IsSpecialKey(
    _In_ wsy::VirtualKey key)
{
    switch (key)
    {
        case wsy::VirtualKey_Menu:
        case wsy::VirtualKey_Back:
        case wsy::VirtualKey_Delete:
        case wsy::VirtualKey_Down:
        case wsy::VirtualKey_End:
        case wsy::VirtualKey_Home:
        case wsy::VirtualKey_Insert:
        case wsy::VirtualKey_Left:
        case wsy::VirtualKey_PageDown:
        case wsy::VirtualKey_PageUp:
        case wsy::VirtualKey_Right:
        case wsy::VirtualKey_Space:
        case wsy::VirtualKey_Up:
            return TRUE;
        default:
            return FALSE;
    }
}

_Check_return_
HRESULT
ToolTipService::GetOwner(
    _Outptr_ xaml::IDependencyObject** ppOwner)
{
    HRESULT hr = S_OK;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;

    IFCPTR(ppOwner);
    *ppOwner = NULL;

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    IFC(pToolTipServiceMetadataNoRef->m_tpOwner.CopyTo(ppOwner));

Cleanup:
    RRETURN(hr);
}

_Check_return_
HRESULT
ToolTipService::AddToNestedOwners(
    _In_ xaml::IDependencyObject* pOwner)
{
    HRESULT hr = S_OK;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;
    std::list<ctl::WeakRefPtr>::iterator it;
    std::list<ctl::WeakRefPtr>::iterator insertionIndex;
    BOOLEAN bIsAncestor = FALSE;
    ctl::WeakRefPtr wrNewWeakRef;

    IFCPTR(pOwner);

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (pToolTipServiceMetadataNoRef->m_isRemovingFromNestedOwners ||
        pToolTipServiceMetadataNoRef->m_isPurgingInvalidNestedOwners)
    {
        IFC(ctl::AsWeak(pOwner, &wrNewWeakRef));
        pToolTipServiceMetadataNoRef->m_objectsToAdd.push_back(wrNewWeakRef);
        goto Cleanup;
    }

    pToolTipServiceMetadataNoRef->m_isAddingToNestedOwners = true;
    IFC(pToolTipServiceMetadataNoRef->EnsureNestedOwnersInstance());

    insertionIndex = pToolTipServiceMetadataNoRef->m_nestedOwners->begin();

    // Don't add if already in the list
    for (it = pToolTipServiceMetadataNoRef->m_nestedOwners->begin(); it != pToolTipServiceMetadataNoRef->m_nestedOwners->end(); ++it)
    {
        ctl::ComPtr<xaml::IDependencyObject> spCurrentDO;
        ctl::WeakRefPtr wrCurrent = *it;
        bool areEqual = false;

        IFC(wrCurrent.As(&spCurrentDO));
        IFC(ctl::are_equal(pOwner, spCurrentDO.Get(), &areEqual));
        if (areEqual)
        {
            goto Cleanup;
        }
    }

    // Add to list, which is increasingly sorted by ancestry
    for (it = pToolTipServiceMetadataNoRef->m_nestedOwners->begin(); it != pToolTipServiceMetadataNoRef->m_nestedOwners->end(); ++it)
    {
        ctl::ComPtr<xaml::IDependencyObject> spCurrentDO;
        ctl::WeakRefPtr wrCurrent = *it;

        IFC(wrCurrent.As(&spCurrentDO));
        if (spCurrentDO)
        {
            ctl::ComPtr<xaml::IFrameworkElement> spContainer;
            ctl::ComPtr<xaml::IFrameworkElement> spCurrentContainer;

            IFC(GetContainerFromOwner(pOwner, &spContainer));
            IFC(GetContainerFromOwner(spCurrentDO.Get(), &spCurrentContainer));

            IFC(spCurrentContainer.Cast<FrameworkElement>()->IsAncestorOf(static_cast<FrameworkElement*>(spContainer.Get()), &bIsAncestor));
            if (bIsAncestor)
            {
                // Found insertion point
                insertionIndex = it;
                break;
            }
        }
    }

    IFC(ctl::AsWeak(pOwner, &wrNewWeakRef));
    pToolTipServiceMetadataNoRef->m_nestedOwners->insert(insertionIndex, wrNewWeakRef);
    pToolTipServiceMetadataNoRef->m_isAddingToNestedOwners = false;
    IFC(RunPendingOwnerListOperations(pToolTipServiceMetadataNoRef));

Cleanup:
    if (pToolTipServiceMetadataNoRef)
    {
        pToolTipServiceMetadataNoRef->m_isAddingToNestedOwners = false;
    }

    RRETURN(hr);
}

// The point is in safe zone if the point is in bounds of owner or tooltip, or if it's within the bounds of the convex
// hull created by the bounds of the owner plus tooltip.
bool ToolTipService::IsToolTipInSafeZone(
    _In_ wf::Point const& point,
    _In_ XRECTF_RB const& ownerBounds,
    _In_ XRECTF_RB const& toolTipBounds)
{
    if (ToolTipService::IsPointInRect(point, ownerBounds) || ToolTipService::IsPointInRect(point, toolTipBounds))
    {
        return true;
    }

    XPOINTF polygonPoints[] = {
        {ownerBounds.left, ownerBounds.top},
        {ownerBounds.left, ownerBounds.bottom},
        {ownerBounds.right, ownerBounds.bottom},
        {ownerBounds.right, ownerBounds.top},
        {toolTipBounds.left, toolTipBounds.top},
        {toolTipBounds.left, toolTipBounds.bottom},
        {toolTipBounds.right, toolTipBounds.bottom},
        {toolTipBounds.right, toolTipBounds.top}
    };

    XUINT32 numHullPoints {};

    // It's ok to pass in the same point buffer for input and output, the function will update the buffer in place.
    ComputeConvexHull<XPOINTF>(
        ARRAYSIZE(polygonPoints),
        polygonPoints,
        &numHullPoints,
        polygonPoints);

    const XPOINTF testPoint {point.X, point.Y};
    const bool isPointInsideConvexHull = IsPointInsidePolygon(
        testPoint,
        numHullPoints,
        polygonPoints);

    return isPointInsideConvexHull;
}

bool ToolTipService::IsPointInRect(
    _In_ wf::Point const& point,
    _In_ XRECTF_RB const& rect)
{
    return (point.Y >= rect.top && point.Y <= rect.bottom && point.X >= rect.left && point.X <= rect.right);
}

_Check_return_ HRESULT ToolTipService::GetGlobalBoundsLogical(
    _In_ ctl::ComPtr<xaml::IUIElement> const& element,
    _Out_ XRECTF_RB* bounds)
{
    return (static_cast<CUIElement*>(element.Cast<UIElement>()->GetHandle()))->GetGlobalBoundsLogical(bounds);
}

_Check_return_ HRESULT
ToolTipService::RemoveFromNestedOwners(
    _In_ xaml::IDependencyObject* pOwner)
{
    HRESULT hr = S_OK;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;

    ASSERT(pOwner);

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (pToolTipServiceMetadataNoRef->m_isAddingToNestedOwners ||
        pToolTipServiceMetadataNoRef->m_isPurgingInvalidNestedOwners)
    {
        ctl::WeakRefPtr weakRef;
        IFC(ctl::AsWeak(pOwner, &weakRef));
        pToolTipServiceMetadataNoRef->m_objectsToRemove.push_back(weakRef);
        goto Cleanup;
    }

    pToolTipServiceMetadataNoRef->m_isRemovingFromNestedOwners = true;

    // Remove from list of nested owners
    if (pToolTipServiceMetadataNoRef->m_nestedOwners != NULL)
    {
        std::list<ctl::WeakRefPtr>::iterator it = pToolTipServiceMetadataNoRef->m_nestedOwners->begin();
        while (it != pToolTipServiceMetadataNoRef->m_nestedOwners->end())
        {
            ctl::ComPtr<xaml::IDependencyObject> spCurrentDO;
            ctl::WeakRefPtr wrCurrent = *it;

            IFC(wrCurrent.As(&spCurrentDO));
            if (spCurrentDO)
            {
                bool areEqual = false;

                IFC(ctl::are_equal(pOwner, spCurrentDO.Get(), &areEqual));
                if (areEqual)
                {
                    IFC(pToolTipServiceMetadataNoRef->DeleteElementFromNestedOwners(it));
                    break;
                }
            }

            ++it;
        }
    }

    pToolTipServiceMetadataNoRef->m_isRemovingFromNestedOwners = false;
    IFC(RunPendingOwnerListOperations(pToolTipServiceMetadataNoRef));

Cleanup:
    if (pToolTipServiceMetadataNoRef)
    {
        pToolTipServiceMetadataNoRef->m_isRemovingFromNestedOwners = false;
    }

    RRETURN(hr);
}

_Check_return_
HRESULT
ToolTipService::PurgeInvalidNestedOwners()
{
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
    std::list<ctl::WeakRefPtr>::iterator it;
    BOOLEAN bIsHitTestVisible = FALSE;

    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    auto guard = wil::scope_exit([&pToolTipServiceMetadataNoRef]()
    {
        if (pToolTipServiceMetadataNoRef)
        {
            pToolTipServiceMetadataNoRef->m_isPurgingInvalidNestedOwners = false;
        }
    });

    const bool isListOperationInProgress =
        pToolTipServiceMetadataNoRef->m_isAddingToNestedOwners ||
        pToolTipServiceMetadataNoRef->m_isRemovingFromNestedOwners;

    pToolTipServiceMetadataNoRef->m_isPurgingInvalidNestedOwners = true;

    if (pToolTipServiceMetadataNoRef->m_nestedOwners == nullptr)
    {
        return S_OK;
    }

    it = pToolTipServiceMetadataNoRef->m_nestedOwners->begin();
    while (it != pToolTipServiceMetadataNoRef->m_nestedOwners->end())
    {
        ctl::ComPtr<xaml::IDependencyObject> spCurrentDO;
        ctl::WeakRefPtr wrCurrent = *it;

        BOOLEAN shouldErase = FALSE;

        IFC_RETURN(wrCurrent.As(&spCurrentDO));

        if (!spCurrentDO)
        {
            shouldErase = TRUE;
        }
        else
        {
            ctl::ComPtr<xaml::IFrameworkElement> spCurrentContainer;

            IFC_RETURN(GetContainerFromOwner(spCurrentDO.Get(), &spCurrentContainer));
            IFC_RETURN(spCurrentContainer.Cast<FrameworkElement>()->get_IsHitTestVisible(&bIsHitTestVisible));

            shouldErase = !bIsHitTestVisible || !spCurrentContainer.Cast<FrameworkElement>()->IsInLiveTree();
        }

        if (shouldErase)
        {
            if (isListOperationInProgress)
            {
                pToolTipServiceMetadataNoRef->m_objectsToRemove.push_back(*it);
            }
            else
            {
                IFC_RETURN(pToolTipServiceMetadataNoRef->DeleteElementFromNestedOwners(it));
            }
        }
        else
        {
            ++it;
        }
    }

    if (!isListOperationInProgress)
    {
        pToolTipServiceMetadataNoRef->m_isPurgingInvalidNestedOwners = false;
        IFC_RETURN(RunPendingOwnerListOperations(pToolTipServiceMetadataNoRef));
    }

    return S_OK;
}

_Check_return_ HRESULT
ToolTipService::RunPendingOwnerListOperations(
    _In_ ToolTipServiceMetadata* pToolTipServiceMetadataNoRef)
{
    const static std::size_t weakRefPtrArenaSize = 16 * sizeof(ctl::WeakRefPtr);
    Jupiter::arena<weakRefPtrArenaSize> arena;
    typedef Jupiter::stack_allocator<ctl::WeakRefPtr, weakRefPtrArenaSize> Alloc;

    while (!pToolTipServiceMetadataNoRef->m_objectsToAdd.empty())
    {
        // Cache the list so we don't modify it while iterating over it.
        std::vector<ctl::WeakRefPtr, Alloc> objectsToAdd{ Alloc(arena) };
        objectsToAdd.reserve(pToolTipServiceMetadataNoRef->m_objectsToAdd.size());

        for (const auto& objectToAdd : pToolTipServiceMetadataNoRef->m_objectsToAdd)
        {
            objectsToAdd.push_back(std::move(objectToAdd));
        }

        pToolTipServiceMetadataNoRef->m_objectsToAdd.clear();

        for (auto& objectToAdd : objectsToAdd)
        {
            ctl::ComPtr<xaml::IDependencyObject> objectToAddDO;
            IFC_RETURN(objectToAdd.As(&objectToAddDO));

            if (objectToAddDO)
            {
                IFC_RETURN(AddToNestedOwners(objectToAddDO.Get()));
            }
        }
    }

    while (!pToolTipServiceMetadataNoRef->m_objectsToRemove.empty())
    {
        // Cache the list so we don't modify it while iterating over it.
        std::vector<ctl::WeakRefPtr, Alloc> objectsToRemove{ Alloc(arena) };
        objectsToRemove.reserve(pToolTipServiceMetadataNoRef->m_objectsToRemove.size());

        for (const auto& objectToRemove : pToolTipServiceMetadataNoRef->m_objectsToRemove)
        {
            objectsToRemove.push_back(std::move(objectToRemove));
        }

        pToolTipServiceMetadataNoRef->m_objectsToRemove.clear();

        for (auto& objectToRemove : objectsToRemove)
        {
            ctl::ComPtr<xaml::IDependencyObject> objectToRemoveDO;
            IFC_RETURN(objectToRemove.As(&objectToRemoveDO));

            if (objectToRemoveDO)
            {
                IFC_RETURN(RemoveFromNestedOwners(objectToRemoveDO.Get()));
            }
        }
    }

    return S_OK;
}

_Check_return_
HRESULT
ToolTipService::GetFirstNestedOwner(
    _Outptr_ xaml::IDependencyObject** ppFirstNestedOwner)
{
    HRESULT hr = S_OK;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;

    IFCPTR(ppFirstNestedOwner);
    *ppFirstNestedOwner = NULL;

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (pToolTipServiceMetadataNoRef->m_nestedOwners != NULL)
    {
        std::list<ctl::WeakRefPtr>::iterator it = pToolTipServiceMetadataNoRef->m_nestedOwners->begin();
        while (it != pToolTipServiceMetadataNoRef->m_nestedOwners->end())
        {
            ctl::ComPtr<xaml::IDependencyObject> spCurrentAsDO;
            ctl::WeakRefPtr wrCurrent = *it;

            IFC(wrCurrent.As(&spCurrentAsDO));
            if (spCurrentAsDO)
            {
                IFC(spCurrentAsDO.MoveTo(ppFirstNestedOwner));
                break;
            }

            ++it;
        }
    }

Cleanup:
    RRETURN(hr);
}

// Used to handle PointerEntered on a ToolTip's owner FrameworkElement.
_Check_return_
HRESULT
ToolTipService::OnOwnerPointerEntered(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<xaml::IDependencyObject> spSenderAsDO;
    ctl::ComPtr<IToolTip> spToolTipObject;
    mui::PointerDeviceType pointerDeviceType = mui::PointerDeviceType_Touch;
    BOOLEAN isInPointerMode = FALSE;
    BOOLEAN isAlreadyOpen = FALSE;

    IFC(ctl::do_query_interface(spSenderAsDO, pSender));

    bool isToolTipEnabled = true;
    IFC(IsToolTipEnabled(spSenderAsDO.Get(), &isToolTipEnabled));
    if (!isToolTipEnabled)
    {
        goto Cleanup;
    }

    ToolTipService::GetActualToolTipObjectStatic(spSenderAsDO.Get(), &spToolTipObject);
    IFCEXPECT(spToolTipObject);
    IFC(spToolTipObject->get_IsOpen(&isAlreadyOpen));

    if (!isAlreadyOpen)
    {
        ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
        ctl::ComPtr<IInspectable> spOriginalSource;

        IFC(pArgs->GetCurrentPoint(NULL, &spPointerPoint));
        IFCPTR(spPointerPoint);
        IFC(spPointerPoint->get_PointerDeviceType(&pointerDeviceType));
        isInPointerMode = pointerDeviceType == mui::PointerDeviceType_Touch;

        IFC(spPointerPoint->get_Position(&s_lastPointerEnteredPoint));

        // Add to list of nested owners
        IFC(ToolTipService::AddToNestedOwners(spSenderAsDO.Get()));
        IFC(static_cast<PointerRoutedEventArgs*>(pArgs)->get_OriginalSource(&spOriginalSource));

        IFC(ToolTipService::OnOwnerEnterInternal(
                spSenderAsDO.Get(),
                spOriginalSource.Get(),
                isInPointerMode ? AutomaticToolTipInputMode::Touch : AutomaticToolTipInputMode::Mouse));
    }
    else
    {
        ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
        IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));
        if (pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone)
        {
            ctl::ComPtr<xaml::IDependencyObject> safeZoneOwner;
            IFC(pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone.As(&safeZoneOwner));
            if (safeZoneOwner)
            {
                bool areEqual = false;
                IFC(ctl::are_equal(spSenderAsDO.Get(), safeZoneOwner.Get(), &areEqual));
                if (areEqual)
                {
                    pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone = nullptr;
                }
            }
        }
    }

Cleanup:
    RRETURN(hr);
}


_Check_return_
HRESULT
ToolTipService::OnOwnerPointerEnteredFromCore(
    _In_ CDependencyObject* sender,
    _In_ CPointerEventArgs* args)
{
    ctl::ComPtr<DependencyObject> senderPeer;
    ctl::ComPtr<IInspectable> argsPeer;

    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(sender, &senderPeer));
    IFC_RETURN(args->CreateFrameworkPeer(&argsPeer));

    if (senderPeer && argsPeer)
    {
        ctl::ComPtr<xaml_input::IPointerRoutedEventArgs> argsPeerAsPointerRoutedEventArgs;

        IFC_RETURN(argsPeer.As(&argsPeerAsPointerRoutedEventArgs));
        IFC_RETURN(OnOwnerPointerEntered(senderPeer.Cast<xaml::IDependencyObject>(), argsPeerAsPointerRoutedEventArgs.Get()));
    }

    return S_OK;
}

// Used to handle PointerExited, PointerCaptureLost, and PointerCanceled on a ToolTip's owner FrameworkElement.
_Check_return_
HRESULT
ToolTipService::OnOwnerPointerExitedOrLostOrCanceled(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;

    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    // Opened ToolTip will be kept and will be closed when Pointer is out side of safe zone
    // Not opened ToolTip will be cancelled
    if (!pToolTipServiceMetadataNoRef->m_tpCurrentToolTip)
    {
        // Cancel the ToolTip if it had not been opened yet
        if (pToolTipServiceMetadataNoRef->m_tpOpenTimer)
        {
            IFC(ToolTipService::CancelAutomaticToolTip());
        }
    }
    else
    {
        ctl::ComPtr<xaml::IDependencyObject> owner;
        IFC(ctl::do_query_interface(owner, pSender));

        if (owner)
        {
            pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone = nullptr;
            IFC(ctl::AsWeak(owner.Get(), &pToolTipServiceMetadataNoRef->m_lastToolTipOwnerInSafeZone));
        }
    }

Cleanup:
    RRETURN(hr);
}

_Check_return_
HRESULT
ToolTipService::OnOwnerPointerExitedOrLostOrCanceledFromCore(
    _In_ CDependencyObject* sender,
    _In_ CPointerEventArgs* args)
{
    ctl::ComPtr<DependencyObject> senderPeer;
    ctl::ComPtr<IInspectable> argsPeer;

    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(sender, &senderPeer));
    IFC_RETURN(args->CreateFrameworkPeer(&argsPeer));

    if (senderPeer && argsPeer)
    {
        ctl::ComPtr<xaml_input::IPointerRoutedEventArgs> argsPeerAsPointerRoutedEventArgs;

        IFC_RETURN(argsPeer.As(&argsPeerAsPointerRoutedEventArgs));
        IFC_RETURN(OnOwnerPointerExitedOrLostOrCanceled(senderPeer.Cast<xaml::IDependencyObject>(), argsPeerAsPointerRoutedEventArgs.Get()));
    }

    return S_OK;
}

// Used to handle PointerMoved on the application root visual FrameworkElement.
_Check_return_ HRESULT ToolTipService::OnRootVisualPointerMoved(
    _In_ IInspectable* pSender,
    _In_ IPointerRoutedEventArgs* pArgs)
{
    ctl::ComPtr<xaml::IDependencyObject> spOwner;
    BOOLEAN isInPointerMode = FALSE;
    mui::PointerDeviceType pointerDeviceType = mui::PointerDeviceType_Touch;

    // If the pointer is over a nested owner, and there is no current
    // owner, notify the next nested owner that it is current owner.
    // This supports the pointer coming back to an ancestor after
    // it enters and leaves a nested descendant element. Although
    // the pointer never left the ancestor in this scenario, the ancestor
    // needs to re-open its tooltip, because the pointer came back to the
    // ancestor from the nested descendant.
    IFC_RETURN(ToolTipService::GetOwner(&spOwner));
    if (!spOwner)
    {
        ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
        wf::Point position{};

        IFC_RETURN(pArgs->GetCurrentPoint(NULL, &spPointerPoint));
        IFCPTR_RETURN(spPointerPoint);
        IFC_RETURN(spPointerPoint->get_Position(&position));

        ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
        IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

        ctl::ComPtr<xaml::IUIElement> rootElement;
        if (SUCCEEDED(ctl::do_query_interface(rootElement, pSender)))
        {
            ctl::ComPtr<wfc::IIterable<xaml::UIElement*> > elementsAtPosition;

            IFC_RETURN(VisualTreeHelper::FindElementsInHostCoordinatesPointStatic(
                position,
                rootElement.Get(),
                FALSE /* canHitDisabledElements */,
                FALSE /* canHitInvisibleElements */,
                &elementsAtPosition));

            IFC_RETURN(ToolTipService::PurgeInvalidNestedOwners());

            if (pToolTipServiceMetadataNoRef->m_nestedOwners != NULL)
            {
                auto nestedOwnersIterator = pToolTipServiceMetadataNoRef->m_nestedOwners->begin();
                while (nestedOwnersIterator != pToolTipServiceMetadataNoRef->m_nestedOwners->end())
                {
                    ctl::ComPtr<xaml::IDependencyObject> nestedOwner;
                    ctl::WeakRefPtr wrNestedOwner = *nestedOwnersIterator;

                    IFC_RETURN(wrNestedOwner.As(&nestedOwner));
                    if (!nestedOwner)
                    {
                        IFC_RETURN(pToolTipServiceMetadataNoRef->DeleteElementFromNestedOwners(nestedOwnersIterator));
                        continue;
                    }

                    bool ownerIsAtPosition = false;
                    ctl::ComPtr<wfc::IIterator<xaml::UIElement*> > elementsAtPositionIterator;

                    IFC_RETURN(elementsAtPosition->First(&elementsAtPositionIterator));

                    BOOLEAN hasCurrent = FALSE;
                    IFC_RETURN(elementsAtPositionIterator->get_HasCurrent(&hasCurrent));

                    while (hasCurrent)
                    {
                        ctl::ComPtr<xaml::IUIElement> elementAtPosition;
                        IFC_RETURN(elementsAtPositionIterator->get_Current(&elementAtPosition));

                        if (ctl::iinspectable_cast(elementAtPosition.Get()) == ctl::iinspectable_cast(nestedOwner.Get()))
                        {
                            ownerIsAtPosition = true;
                            break;
                        }

                        IFC_RETURN(elementsAtPositionIterator->MoveNext(&hasCurrent));
                    }

                    if (!ownerIsAtPosition)
                    {
                        IFC_RETURN(pToolTipServiceMetadataNoRef->DeleteElementFromNestedOwners(nestedOwnersIterator));
                        continue;
                    }

                    ctl::ComPtr<xaml::IFrameworkElement> spContainer;

                    IFC_RETURN(spPointerPoint->get_PointerDeviceType(&pointerDeviceType));
                    isInPointerMode = pointerDeviceType == mui::PointerDeviceType_Touch;

                    IFC_RETURN(GetContainerFromOwner(nestedOwner.Get(), &spContainer));

                    IFC_RETURN(ToolTipService::OnOwnerEnterInternal(
                        nestedOwner.Get(),
                        spContainer.Get(),
                        isInPointerMode ? AutomaticToolTipInputMode::Touch : AutomaticToolTipInputMode::Mouse));

                    break;
                }
            }
        }
    }

    return S_OK;
}

// Used to handle SizeChanged on the application root visual FrameworkElement.
_Check_return_ HRESULT ToolTipService::OnRootVisualSizeChanged(
    _In_ IInspectable* pSender,
    _In_ xaml::ISizeChangedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = NULL;

    IFC(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (pToolTipServiceMetadataNoRef->m_tpCurrentToolTip)
    {
        IFC(static_cast<ToolTip*>(pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.Get())->OnRootVisualSizeChanged());
    }

Cleanup:
    RRETURN(hr);
}

_Check_return_ HRESULT ToolTipService::OnToolTipChanged(
    _In_ xaml::IDependencyObject* pSender,
    _In_ const PropertyChangedParams& args)
{
    ctl::ComPtr<IFrameworkElement> spSenderAsFE;
    if (SUCCEEDED(ctl::do_query_interface(spSenderAsFE, pSender)))
    {
        const bool isKeyboardAcceleratorToolTip = args.m_pDP->GetIndex() == KnownPropertyIndex::ToolTipService_KeyboardAcceleratorToolTip;
        if (!args.m_pOldValue->IsNullOrUnset())
        {
            IFC_RETURN(ToolTipService::UnregisterToolTip(pSender, spSenderAsFE.Get(), isKeyboardAcceleratorToolTip));
        }

        ctl::ComPtr<IInspectable> spToolTip;
        IFC_RETURN(CValueBoxer::UnboxObjectValue(args.m_pNewValue, /* pTargetType */ nullptr, &spToolTip));
        if (spToolTip != nullptr)
        {
            IFC_RETURN(ToolTipService::RegisterToolTip(pSender, spSenderAsFE.Get(), spToolTip.Get(), isKeyboardAcceleratorToolTip));
        }
    }

    return S_OK;
}

bool ToolTipService::IsAttachedPropertySet(
    _In_opt_ xaml::IDependencyObject* pOwner,
    _In_ KnownPropertyIndex propertyIndex)
{
    if (!pOwner)
    {
        return false;
    }

    CDependencyObject* coreOwner = static_cast<DependencyObject*>(pOwner)->GetHandle();
    if (!coreOwner)
    {
        return false;
    }

    const CDependencyProperty* dp = MetadataAPI::GetDependencyPropertyByIndex(propertyIndex);
    return coreOwner->GetBaseValueSource(dp) != BaseValueSourceDefault;
}

_Check_return_ HRESULT ToolTipService::IsToolTipEnabled(
    _In_opt_ xaml::IDependencyObject* pOwner,
    _Out_ bool* pIsEnabled)
{
    *pIsEnabled = true;

    if (pOwner)
    {
        BOOLEAN isEnabled = TRUE;
        IFC_RETURN(ToolTipServiceFactory::GetIsEnabledStatic(pOwner, &isEnabled));
        *pIsEnabled = !!isEnabled;
    }

    return S_OK;
}

_Check_return_ HRESULT ToolTipService::OnIsEnabledChanged(
    _In_ xaml::IDependencyObject* pSender,
    _In_ const PropertyChangedParams& /*args*/)
{
    bool isEnabled = true;
    IFC_RETURN(IsToolTipEnabled(pSender, &isEnabled));

    if (!isEnabled)
    {
        IFC_RETURN(OnOwnerLeaveInternal(pSender));
    }

    return S_OK;
}

_Check_return_ HRESULT ToolTipService::OnShowOnDisabledChanged(
    _In_ xaml::IDependencyObject* pSender,
    _In_ const PropertyChangedParams& /*args*/)
{
    BOOLEAN showOnDisabled = FALSE;
    IFC_RETURN(ToolTipServiceFactory::GetShowOnDisabledStatic(pSender, &showOnDisabled));

    if (showOnDisabled)
    {
        IFC_RETURN(RegisterShowOnDisabledOwner(pSender));
    }
    else
    {
        IFC_RETURN(UnregisterShowOnDisabledOwner(pSender));

        ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
        IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

        bool isCurrentOwner = false;
        if (pToolTipServiceMetadataNoRef->m_tpOwner)
        {
            IFC_RETURN(ctl::are_equal(pSender, pToolTipServiceMetadataNoRef->m_tpOwner.Get(), &isCurrentOwner));
        }

        if (isCurrentOwner && pToolTipServiceMetadataNoRef->m_isCurrentOwnerDisabled)
        {
            IFC_RETURN(OnOwnerLeaveInternal(pSender));
        }
    }

    return S_OK;
}

void ToolTipService::CompactExpiredShowOnDisabledOwners(
    _In_ ToolTipServiceMetadata* pToolTipServiceMetadataNoRef)
{
    auto& owners = pToolTipServiceMetadataNoRef->m_showOnDisabledOwners;
    owners.erase(
        std::remove_if(
            owners.begin(),
            owners.end(),
            [](ToolTipServiceMetadata::ShowOnDisabledOwnerEntry& entry)
            {
                ctl::ComPtr<xaml::IDependencyObject> existingOwner;
                return FAILED(entry.wrOwner.As(&existingOwner)) || !existingOwner;
            }),
        owners.end());
}

bool ToolTipService::IsOwnerInRoot(
    _In_opt_ xaml::IDependencyObject* pOwner,
    _In_opt_ xaml::IUIElement* pRootElement)
{
    if (!pOwner || !pRootElement)
    {
        return false;
    }

    CDependencyObject* coreOwner = static_cast<DependencyObject*>(pOwner)->GetHandle();
    CDependencyObject* coreRoot = static_cast<UIElement*>(pRootElement)->GetHandle();
    if (!coreOwner || !coreRoot)
    {
        return false;
    }

    VisualTree* ownerVisualTree = VisualTree::GetForElementNoRef(coreOwner);
    return ownerVisualTree != nullptr && ownerVisualTree->GetRootElementNoRef() == coreRoot;
}

_Check_return_ HRESULT ToolTipService::RegisterShowOnDisabledOwner(
    _In_ xaml::IDependencyObject* pOwner)
{
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    CompactExpiredShowOnDisabledOwners(pToolTipServiceMetadataNoRef);

    bool alreadyTracked = false;
    auto& owners = pToolTipServiceMetadataNoRef->m_showOnDisabledOwners;
    for (auto& entry : owners)
    {
        ctl::ComPtr<xaml::IDependencyObject> existingOwner;
        IFC_RETURN(entry.wrOwner.As(&existingOwner));
        if (existingOwner)
        {
            bool areEqual = false;
            IFC_RETURN(ctl::are_equal(pOwner, existingOwner.Get(), &areEqual));
            if (areEqual)
            {
                alreadyTracked = true;
                break;
            }
        }
    }

    if (!alreadyTracked)
    {
        ToolTipServiceMetadata::ShowOnDisabledOwnerEntry newEntry;
        IFC_RETURN(ctl::AsWeak(pOwner, &newEntry.wrOwner));

        ctl::ComPtr<xaml::IFrameworkElement> ownerAsFE;
        if (SUCCEEDED(ctl::do_query_interface(ownerAsFE, pOwner)))
        {
            ctl::WeakRefPtr wrOwner = newEntry.wrOwner;
            IFC_RETURN(ownerAsFE->add_Loaded(
                wrl::Callback<xaml::IRoutedEventHandler>(
                    [wrOwner](IInspectable* /*sender*/, xaml::IRoutedEventArgs* /*args*/) mutable -> HRESULT
                    {
                        ctl::ComPtr<xaml::IDependencyObject> owner;
                        IFC_RETURN(wrOwner.As(&owner));
                        if (owner)
                        {
                            BOOLEAN showOnDisabled = FALSE;
                            IFC_RETURN(ToolTipServiceFactory::GetShowOnDisabledStatic(owner.Get(), &showOnDisabled));
                            if (showOnDisabled)
                            {
                                IFC_RETURN(ToolTipService::EnsureShowOnDisabledRootHandler(owner.Get()));
                            }
                        }
                        return S_OK;
                    }).Get(),
                &newEntry.loadedToken));
        }

        owners.push_back(std::move(newEntry));
    }

    IFC_RETURN(EnsureShowOnDisabledRootHandler(pOwner));

    return S_OK;
}

_Check_return_ HRESULT ToolTipService::UnregisterShowOnDisabledOwner(
    _In_ xaml::IDependencyObject* pOwner)
{
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef, false /*createIfNeeded*/));
    if (!pToolTipServiceMetadataNoRef)
    {
        return S_OK;
    }

    auto& owners = pToolTipServiceMetadataNoRef->m_showOnDisabledOwners;
    owners.erase(
        std::remove_if(
            owners.begin(),
            owners.end(),
            [pOwner](ToolTipServiceMetadata::ShowOnDisabledOwnerEntry& entry)
            {
                ctl::ComPtr<xaml::IDependencyObject> existingOwner;
                if (FAILED(entry.wrOwner.As(&existingOwner)) || !existingOwner)
                {
                    return true;
                }

                bool areEqual = false;
                if (SUCCEEDED(ctl::are_equal(pOwner, existingOwner.Get(), &areEqual)) && areEqual)
                {
                    if (entry.loadedToken.value != 0)
                    {
                        ctl::ComPtr<xaml::IFrameworkElement> ownerAsFE;
                        if (SUCCEEDED(existingOwner.As(&ownerAsFE)) && ownerAsFE)
                        {
                            IGNOREHR(ownerAsFE->remove_Loaded(entry.loadedToken));
                        }
                        entry.loadedToken = {};
                    }
                    return true;
                }
                return false;
            }),
        owners.end());

    return S_OK;
}

_Check_return_ HRESULT ToolTipService::EnsureShowOnDisabledRootHandler(
    _In_ xaml::IDependencyObject* pOwner)
{
    CDependencyObject* coreOwner = static_cast<DependencyObject*>(pOwner)->GetHandle();
    if (!coreOwner)
    {
        return S_OK;
    }

    VisualTree* visualTree = VisualTree::GetForElementNoRef(coreOwner);
    if (!visualTree)
    {
        return S_OK;
    }

    CUIElement* coreRootElement = visualTree->GetRootElementNoRef();
    if (!coreRootElement)
    {
        return S_OK;
    }

    ctl::ComPtr<DependencyObject> rootPeer;
    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(coreRootElement, &rootPeer));
    ctl::ComPtr<UIElement> rootUIElement = rootPeer.AsOrNull<UIElement>();
    if (!rootUIElement)
    {
        return S_OK;
    }

    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    auto& roots = pToolTipServiceMetadataNoRef->m_showOnDisabledRoots;
    roots.erase(
        std::remove_if(
            roots.begin(),
            roots.end(),
            [](ctl::WeakRefPtr& wrRoot)
            {
                ctl::ComPtr<xaml::IUIElement> existingRoot;
                return FAILED(wrRoot.As(&existingRoot)) || !existingRoot;
            }),
        roots.end());

    for (auto& wrRoot : roots)
    {
        ctl::ComPtr<xaml::IUIElement> existingRoot;
        IFC_RETURN(wrRoot.As(&existingRoot));
        if (existingRoot)
        {
            bool areEqual = false;
            IFC_RETURN(ctl::are_equal(static_cast<xaml::IUIElement*>(rootUIElement.Get()), existingRoot.Get(), &areEqual));
            if (areEqual)
            {
                return S_OK;
            }
        }
    }

    ctl::ComPtr<IPointerEventHandler> spRootPointerMovedHandler;
    spRootPointerMovedHandler.Attach(
        new StaticMemberEventHandler<
            IPointerEventHandler,
            IInspectable,
            IPointerRoutedEventArgs>(&ToolTipService::OnRootPointerMovedForShowOnDisabled));

    UIElement::PointerMovedEventSourceType* pointerMovedEventSource = nullptr;
    IFC_RETURN(rootUIElement->GetPointerMovedEventSourceNoRef(&pointerMovedEventSource));
    IFC_RETURN(pointerMovedEventSource->AddHandler(spRootPointerMovedHandler.Get(), TRUE /* handledEventsToo */));

    ctl::ComPtr<IPointerEventHandler> spRootPointerExitedHandler;
    spRootPointerExitedHandler.Attach(
        new StaticMemberEventHandler<
            IPointerEventHandler,
            IInspectable,
            IPointerRoutedEventArgs>(&ToolTipService::OnRootPointerExitedForShowOnDisabled));

    UIElement::PointerExitedEventSourceType* pointerExitedEventSource = nullptr;
    IFC_RETURN(rootUIElement->GetPointerExitedEventSourceNoRef(&pointerExitedEventSource));
    IFC_RETURN(pointerExitedEventSource->AddHandler(spRootPointerExitedHandler.Get(), TRUE /* handledEventsToo */));

    ctl::WeakRefPtr wrRoot;
    IFC_RETURN(ctl::AsWeak(static_cast<xaml::IUIElement*>(rootUIElement.Get()), &wrRoot));
    roots.push_back(wrRoot);

    return S_OK;
}

_Check_return_ HRESULT ToolTipService::OnRootPointerExitedForShowOnDisabled(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IPointerRoutedEventArgs* /*pArgs*/)
{
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef, false /*createIfNeeded*/));
    if (!pToolTipServiceMetadataNoRef)
    {
        return S_OK;
    }

    if (pToolTipServiceMetadataNoRef->m_isCurrentOwnerDisabled &&
        pToolTipServiceMetadataNoRef->m_tpOwner &&
        !pToolTipServiceMetadataNoRef->m_tpCurrentToolTip)
    {
        ctl::ComPtr<xaml::IUIElement> rootElement;
        if (SUCCEEDED(ctl::do_query_interface(rootElement, pSender)) &&
            IsOwnerInRoot(pToolTipServiceMetadataNoRef->m_tpOwner.Get(), rootElement.Get()))
        {
            IFC_RETURN(CancelAutomaticToolTip());
        }
    }

    return S_OK;
}

bool ToolTipService::HasDisabledShowOnDisabledOwnerInRoot(
    _In_ ToolTipServiceMetadata* pToolTipServiceMetadataNoRef,
    _In_opt_ xaml::IUIElement* pRootElement)
{
    if (!pRootElement)
    {
        return false;
    }

    for (auto& entry : pToolTipServiceMetadataNoRef->m_showOnDisabledOwners)
    {
        ctl::ComPtr<xaml::IDependencyObject> existingOwner;
        if (SUCCEEDED(entry.wrOwner.As(&existingOwner)) && existingOwner)
        {
            CDependencyObject* coreOwner = static_cast<DependencyObject*>(existingOwner.Get())->GetHandle();
            if (coreOwner &&
                coreOwner->OfTypeByIndex<KnownTypeIndex::UIElement>() &&
                !static_cast<CUIElement*>(coreOwner)->IsEnabled() &&
                IsOwnerInRoot(existingOwner.Get(), pRootElement))
            {
                return true;
            }
        }
    }

    return false;
}

_Check_return_ HRESULT ToolTipService::OnRootPointerMovedForShowOnDisabled(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    ToolTipServiceMetadata* pToolTipServiceMetadataNoRef = nullptr;
    IFC_RETURN(DXamlCore::GetCurrent()->GetToolTipServiceMetadata(pToolTipServiceMetadataNoRef));

    if (pToolTipServiceMetadataNoRef->m_showOnDisabledOwners.empty())
    {
        return S_OK;
    }

    ctl::ComPtr<xaml::IUIElement> rootElement;
    if (FAILED(ctl::do_query_interface(rootElement, pSender)) || !rootElement)
    {
        return S_OK;
    }

    // Skip full disabled hit-testing unless at least one tracked ShowOnDisabled owner in this root
    // is currently disabled (still handling exit/safe-zone cleanup if a previously disabled owner
    // was just re-enabled while its tooltip was pending or open).
    if (!HasDisabledShowOnDisabledOwnerInRoot(pToolTipServiceMetadataNoRef, rootElement.Get()))
    {
        if (pToolTipServiceMetadataNoRef->m_isCurrentOwnerDisabled &&
            pToolTipServiceMetadataNoRef->m_tpOwner &&
            IsOwnerInRoot(pToolTipServiceMetadataNoRef->m_tpOwner.Get(), rootElement.Get()))
        {
            if (!pToolTipServiceMetadataNoRef->m_tpCurrentToolTip)
            {
                IFC_RETURN(CancelAutomaticToolTip());
            }
            else
            {
                ctl::ComPtr<xaml::IUIElement> currentToolTipAsUIE;
                if (SUCCEEDED(pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.As(&currentToolTipAsUIE)) && currentToolTipAsUIE)
                {
                    ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
                    wf::Point position = {};
                    IFC_RETURN(pArgs->GetCurrentPoint(nullptr, &spPointerPoint));
                    IFCPTR_RETURN(spPointerPoint);
                    IFC_RETURN(spPointerPoint->get_Position(&position));

                    ctl::ComPtr<xaml::IDependencyObject> ownerDO(pToolTipServiceMetadataNoRef->m_tpOwner.Get());
                    IFC_RETURN(HandleToolTipSafeZone(position, currentToolTipAsUIE, ownerDO));
                }
            }
        }
        return S_OK;
    }

    ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
    wf::Point position = {};
    IFC_RETURN(pArgs->GetCurrentPoint(nullptr, &spPointerPoint));
    IFCPTR_RETURN(spPointerPoint);
    IFC_RETURN(spPointerPoint->get_Position(&position));

    ctl::ComPtr<wfc::IIterable<xaml::UIElement*>> elementsAtPosition;
    IFC_RETURN(VisualTreeHelper::FindElementsInHostCoordinatesPointStatic(
        position,
        rootElement.Get(),
        TRUE /* canHitDisabledElements */,
        FALSE /* canHitInvisibleElements */,
        &elementsAtPosition));

    ctl::ComPtr<wfc::IIterator<xaml::UIElement*>> iterator;
    IFC_RETURN(elementsAtPosition->First(&iterator));

    BOOLEAN hasCurrent = FALSE;
    IFC_RETURN(iterator->get_HasCurrent(&hasCurrent));

    ctl::ComPtr<xaml::IDependencyObject> disabledTarget;
    bool pointerOverCurrentToolTip = false;
    ctl::ComPtr<xaml::IUIElement> currentToolTipAsUIE;
    if (pToolTipServiceMetadataNoRef->m_tpCurrentToolTip)
    {
        IGNOREHR(pToolTipServiceMetadataNoRef->m_tpCurrentToolTip.As(&currentToolTipAsUIE));
    }

    // Walk only the frontmost hit element's ancestor chain so an occluded disabled element
    // behind a covering sibling cannot display its tooltip.
    if (hasCurrent)
    {
        ctl::ComPtr<xaml::IUIElement> frontmostElement;
        IFC_RETURN(iterator->get_Current(&frontmostElement));

        if (frontmostElement)
        {
            CUIElement* currentCore = static_cast<CUIElement*>(static_cast<UIElement*>(frontmostElement.Get())->GetHandle());
            while (currentCore)
            {
                ctl::ComPtr<DependencyObject> currentPeer;
                IFC_RETURN(DXamlCore::GetCurrent()->TryGetPeer(currentCore, &currentPeer));

                if (currentPeer)
                {
                    if (currentToolTipAsUIE)
                    {
                        ctl::ComPtr<xaml::IUIElement> currentAsUIE = currentPeer.AsOrNull<xaml::IUIElement>();
                        if (currentAsUIE && ctl::are_equal(currentAsUIE.Get(), currentToolTipAsUIE.Get()))
                        {
                            pointerOverCurrentToolTip = true;
                            break;
                        }
                    }

                    ctl::ComPtr<xaml::IDependencyObject> elementAsDO = currentPeer.AsOrNull<xaml::IDependencyObject>();
                    if (elementAsDO)
                    {
                        ctl::ComPtr<IToolTip> spToolTip;
                        ToolTipService::GetActualToolTipObjectStatic(elementAsDO.Get(), &spToolTip);

                        if (spToolTip)
                        {
                            if (currentCore->IsEnabled())
                            {
                                // Enabled tooltip owner in front: let normal pointer events handle it.
                                break;
                            }

                            BOOLEAN showOnDisabled = FALSE;
                            IFC_RETURN(ToolTipServiceFactory::GetShowOnDisabledStatic(elementAsDO.Get(), &showOnDisabled));

                            bool isToolTipEnabled = true;
                            IFC_RETURN(IsToolTipEnabled(elementAsDO.Get(), &isToolTipEnabled));

                            if (showOnDisabled && isToolTipEnabled)
                            {
                                disabledTarget = elementAsDO;
                                break;
                            }
                        }
                    }
                }

                currentCore = currentCore->GetUIElementAdjustedParentInternal(FALSE);
            }
        }
    }

    if (pointerOverCurrentToolTip)
    {
        return S_OK;
    }

    if (disabledTarget)
    {
        bool isAlreadyOwner = false;
        if (pToolTipServiceMetadataNoRef->m_tpOwner)
        {
            IFC_RETURN(ctl::are_equal(disabledTarget.Get(), pToolTipServiceMetadataNoRef->m_tpOwner.Get(), &isAlreadyOwner));
        }

        if (!isAlreadyOwner)
        {
            mui::PointerDeviceType pointerDeviceType = mui::PointerDeviceType_Mouse;
            IFC_RETURN(spPointerPoint->get_PointerDeviceType(&pointerDeviceType));
            const AutomaticToolTipInputMode inputMode =
                (pointerDeviceType == mui::PointerDeviceType_Touch)
                    ? AutomaticToolTipInputMode::Touch
                    : AutomaticToolTipInputMode::Mouse;

            s_lastPointerEnteredPoint = position;
            IFC_RETURN(OnOwnerEnterInternal(
                disabledTarget.Get(),
                disabledTarget.Get(),
                inputMode,
                true /* isDisabledOwner */));
        }
    }
    else if (pToolTipServiceMetadataNoRef->m_isCurrentOwnerDisabled &&
             pToolTipServiceMetadataNoRef->m_tpOwner &&
             IsOwnerInRoot(pToolTipServiceMetadataNoRef->m_tpOwner.Get(), rootElement.Get()))
    {
        if (!pToolTipServiceMetadataNoRef->m_tpCurrentToolTip)
        {
            IFC_RETURN(CancelAutomaticToolTip());
        }
        else if (currentToolTipAsUIE)
        {
            ctl::ComPtr<xaml::IDependencyObject> ownerDO(pToolTipServiceMetadataNoRef->m_tpOwner.Get());
            IFC_RETURN(HandleToolTipSafeZone(position, currentToolTipAsUIE, ownerDO));
        }
    }

    return S_OK;
}

// Used to handle GotFocus on a ToolTip's owner FrameworkElement.
_Check_return_
HRESULT
ToolTipService::OnOwnerGotFocus(
    _In_ IInspectable* pSender,
    _In_ IRoutedEventArgs* pArgs)
{
    ctl::ComPtr<IToolTip> spToolTipObject;
    ctl::ComPtr<xaml::IDependencyObject> spSenderAsDO;
    BOOLEAN isAlreadyOpen = FALSE;

    IFC_RETURN(ctl::do_query_interface(spSenderAsDO, pSender));

    bool isToolTipEnabled = true;
    IFC_RETURN(IsToolTipEnabled(spSenderAsDO.Get(), &isToolTipEnabled));
    if (!isToolTipEnabled)
    {
        return S_OK;
    }

    ToolTipService::GetActualToolTipObjectStatic(spSenderAsDO.Get(), &spToolTipObject);
    IFCEXPECT_RETURN(spToolTipObject);
    IFC_RETURN(spToolTipObject->get_IsOpen(&isAlreadyOpen));

    if (!isAlreadyOpen)
    {
        CContentRoot* contentRoot = VisualTree::GetContentRootForElement(spSenderAsDO.Cast<DependencyObject>()->GetHandle());

        auto focusState = contentRoot->GetFocusManagerNoRef()->GetRealFocusStateForFocusedElement();

        // If the source of a programmatic focus was UIA, we should show the tooltip:
        bool shouldShowToolTip = (focusState == DirectUI::FocusState::Keyboard) ||
                                 (focusState == DirectUI::FocusState::Programmatic && spSenderAsDO && contentRoot->GetInputManager().GetWasUIAFocusSetSinceLastInput());

        if (shouldShowToolTip)
        {
            ctl::ComPtr<IInspectable> spOriginalSource;

            IFC_RETURN(pArgs->get_OriginalSource(&spOriginalSource));
            IFC_RETURN(ToolTipService::OnOwnerEnterInternal(pSender, spOriginalSource.Get(), AutomaticToolTipInputMode::Keyboard));
        }
    }

    return S_OK;
}

_Check_return_
HRESULT
ToolTipService::OnOwnerGotFocusFromCore(
    _In_ CDependencyObject* sender,
    _In_ CRoutedEventArgs* args)
{
    ctl::ComPtr<DependencyObject> senderPeer;
    ctl::ComPtr<IInspectable> argsPeer;

    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(sender, &senderPeer));
    IFC_RETURN(args->CreateFrameworkPeer(&argsPeer));

    if (senderPeer && argsPeer)
    {
        ctl::ComPtr<xaml::IRoutedEventArgs> argsPeerAsRoutedEventArgs;

        IFC_RETURN(argsPeer.As(&argsPeerAsRoutedEventArgs));
        IFC_RETURN(OnOwnerGotFocus(senderPeer.Cast<xaml::IDependencyObject>(), argsPeerAsRoutedEventArgs.Get()));
    }

    return S_OK;
}

 // Used to handle LostFocus on a ToolTip's owner FrameworkElement.
 _Check_return_
HRESULT
ToolTipService::OnOwnerLostFocus(
    _In_ IInspectable* pSender,
    _In_ IRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;

    IFC(OnOwnerLeaveInternal(pSender));

Cleanup:
    RRETURN(hr);
}

_Check_return_
HRESULT
ToolTipService::OnOwnerLostFocusFromCore(
    _In_ CDependencyObject* sender,
    _In_ CRoutedEventArgs* args)
{
    ctl::ComPtr<DependencyObject> senderPeer;
    ctl::ComPtr<IInspectable> argsPeer;

    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(sender, &senderPeer));
    IFC_RETURN(args->CreateFrameworkPeer(&argsPeer));

    if (senderPeer && argsPeer)
    {
        ctl::ComPtr<xaml::IRoutedEventArgs> argsPeerAsRoutedEventArgs;

        IFC_RETURN(argsPeer.As(&argsPeerAsRoutedEventArgs));
        IFC_RETURN(OnOwnerLostFocus(senderPeer.Cast<xaml::IDependencyObject>(), argsPeerAsRoutedEventArgs.Get()));
    }

    return S_OK;
}

 // For a given input mode, returns the initial delay before the ToolTip shows according to spec.
//
// There are normal and reshow timers.  The normal timer is used when first opening a ToolTip.
// The reshow timer is used when a previous ToolTip has been shown within BETWEEN_SHOW_DELAY_MS
// of invoking this one.
//
//          Touch   Mouse   Keyboard
//  --------------------------------
//  Normal     1x      2x         2x
//  Reshow      0    1.5x         2x
//
//  where x = SPI_GETMOUSEHOVERTIME (400 ms by default)
_Check_return_ HRESULT
ToolTipService::GetInitialShowDelay(
    _In_opt_ xaml::IDependencyObject* pOwner,
    _In_ AutomaticToolTipInputMode mode,
    _In_ BOOLEAN isReshow,
    _Out_ wf::TimeSpan* pDelay)
{
    HRESULT hr = S_OK;
    ULONG ulSPIGetMouseHoverTimeMS = 0;
    INT64 ulSPIGetMouseHoverTimeTicks = 0;
    wf::TimeSpan initialShowDelayTimeSpan = {};

    IFCPTR(pDelay);

    if (isReshow &&
        (s_lastBetweenShowDelayWasExplicit ||
         IsAttachedPropertySet(pOwner, KnownPropertyIndex::ToolTipService_InitialShowDelay)))
    {
        initialShowDelayTimeSpan.Duration = 0;
        *pDelay = initialShowDelayTimeSpan;
        goto Cleanup;
    }

    if (IsAttachedPropertySet(pOwner, KnownPropertyIndex::ToolTipService_InitialShowDelay))
    {
        INT32 initialShowDelayMs = 0;
        IFC(ToolTipServiceFactory::GetInitialShowDelayStatic(pOwner, &initialShowDelayMs));
        initialShowDelayTimeSpan.Duration = static_cast<INT64>(initialShowDelayMs) * TICKS_PER_MILLISECOND;
        *pDelay = initialShowDelayTimeSpan;
        goto Cleanup;
    }

    if (!::SystemParametersInfo(SPI_GETMOUSEHOVERTIME, 0, &ulSPIGetMouseHoverTimeMS, 0))
    {
#ifdef DBG
        Trace(L"Failed to fetch SPI_GETMOUSEHOVERTIME. Falling back to DEFAULT_SPI_GETMOUSEHOVERTIME.");
        WCHAR szTrace[32];
        IFCEXPECT(swprintf_s(szTrace, 32, L"Last Error: 0x%08X", HRESULT_FROM_WIN32(GetLastError())));
        Trace(szTrace);
#endif
        ulSPIGetMouseHoverTimeMS = DEFAULT_SPI_GETMOUSEHOVERTIME;
    }

    ulSPIGetMouseHoverTimeTicks = ulSPIGetMouseHoverTimeMS * TICKS_PER_MILLISECOND;

    switch (mode)
    {
    case AutomaticToolTipInputMode::Touch:
        ulSPIGetMouseHoverTimeTicks *= isReshow ? 0 : 1;
        break;
    case AutomaticToolTipInputMode::Mouse:
        ulSPIGetMouseHoverTimeTicks *= static_cast<INT64>(isReshow ? 1.5 : 2);
        break;
    case AutomaticToolTipInputMode::Keyboard:
        ulSPIGetMouseHoverTimeTicks *= 2;
        break;
    case AutomaticToolTipInputMode::None:
        break;
    }

    initialShowDelayTimeSpan.Duration = ulSPIGetMouseHoverTimeTicks;
    *pDelay = initialShowDelayTimeSpan;

Cleanup:
    RRETURN(hr);
}

_Check_return_ HRESULT
ToolTipService::GetContainerFromOwner(
    _In_ xaml::IDependencyObject *owner,
    _Outptr_ xaml::IFrameworkElement** container)
{
    ctl::ComPtr<IToolTip> toolTipObject;

    *container = nullptr;

    ToolTipService::GetActualToolTipObjectStatic(owner, &toolTipObject);

    if (toolTipObject)
    {
        ctl::ComPtr<ToolTip> toolTipObjectConcrete;
        toolTipObjectConcrete = toolTipObject.Cast<ToolTip>();

        IFC_RETURN(toolTipObjectConcrete->GetContainer(container));
    }

    return S_OK;
}

_Check_return_ HRESULT
ToolTipService::GetDispatcherQueueForCurrentThread(
    _Outptr_ msy::IDispatcherQueue** value)
{
    ctl::ComPtr<msy::IDispatcherQueueStatics> dispatcherQueueStatics;

    IFC_RETURN(ctl::GetActivationFactory(
        wrl_wrappers::HStringReference(RuntimeClass_Microsoft_UI_Dispatching_DispatcherQueue).Get(),
        &dispatcherQueueStatics));
    IFC_RETURN(dispatcherQueueStatics->GetForCurrentThread(value));

    return S_OK;
}

SIZE
ToolTipPositioning::MakeMultipleOfUnit(
    _In_ const CConstraint &constraint,
    _In_ SIZE size,
    _In_range_(>, 0) INT unit)
{
    ASSERT("The given size must fit within the constraint",
        size.cx <= RECTWIDTH(constraint) && size.cy <= RECTHEIGHT(constraint));

    SIZE sizeUnit;

    INT cxLarger = ((size.cx % unit) != 0) ? size.cx + unit - (size.cx % unit) : size.cx;
    if (cxLarger > RECTWIDTH(constraint))
    {
        sizeUnit.cx = size.cx - (size.cx % unit);
    }
    else
    {
        sizeUnit.cx = cxLarger;
    }

    INT cyLarger = ((size.cy % unit) != 0) ? size.cy + unit - (size.cy % unit) : size.cy;
    if (cyLarger > RECTHEIGHT(constraint))
    {
        sizeUnit.cy = size.cy - (size.cy % unit);
    }
    else
    {
        sizeUnit.cy = cyLarger;
    }

    return sizeUnit;
}

ToolTipPositioning::CConstraint::CConstraint(
    _In_ INT iLeft,
    _In_ INT iTop,
    _In_ INT iRight,
    _In_ INT iBottom)
{
    left = iLeft;
    top = iTop;
    right = iRight;
    bottom = iBottom;
}

void ToolTipPositioning::CConstraint::SetRect(
    _In_ const RECT &rc)
{
    left = rc.left;
    right = rc.right;
    top = rc.top;
    bottom = rc.bottom;
}

void ToolTipPositioning::CConstraint::SetRect(
    _In_ INT iLeft,
    _In_ INT iTop,
    _In_ INT iRight,
    _In_ INT iBottom)
{
    left = iLeft;
    top = iTop;
    right = iRight;
    bottom = iBottom;
}

BOOL
ToolTipPositioning::IsLefthandedUser()
{
    // Get the menu drop alignment setting
    // On right-handed systems menus are right aligned
    BOOL fRightAlignMenu = TRUE;
    BOOL fRet = ::SystemParametersInfo(SPI_GETMENUDROPALIGNMENT, 0, reinterpret_cast<LPVOID>(&fRightAlignMenu), 0);
    if (!fRet)
    {
#ifdef DBG
        Trace(L"Failed to fetch SPI_GETMENUDROPALIGNMENT. Falling back to right-aligned menu.");
        WCHAR szTrace[32];
        VERIFYHR(swprintf_s(szTrace, 32, L"Last Error: 0x%08X", HRESULT_FROM_WIN32(GetLastError())));
        Trace(szTrace);
#endif
        // Continue with right-aligned menu...
        fRightAlignMenu = TRUE;
    }
    return fRightAlignMenu;
}

SIZE
ToolTipPositioning::ConstrainSize(
    _In_ const SIZE &size,
    _In_ const INT xMax,
    _In_ const INT yMax)
{
    // Apply constraint
    SIZE sizeShrunk = size;

    // Calc horizontal constraint
    if (size.cx > xMax)
    {
        sizeShrunk.cx = xMax;
    }
    // Calc vertical constraint
    if (size.cy > yMax)
    {
        sizeShrunk.cy = yMax;
    }
    return sizeShrunk;
}

RECT
ToolTipPositioning::HorizontallyCenterRect(
    _In_ const CConstraint &container,
    _In_ const RECT &rcToCenter)
{
    INT dx = ((container.left - rcToCenter.left) + (container.right - rcToCenter.right)) / 2;
    RECT rcCentered = rcToCenter;
    OffsetRect(&rcCentered, dx, 0);
    return rcCentered;
}

RECT
ToolTipPositioning::VerticallyCenterRect(
    _In_ const CConstraint &container,
    _In_ const RECT &rcToCenter)
{
    INT dy = ((container.top - rcToCenter.top) + (container.bottom - rcToCenter.bottom)) / 2;
    RECT rcCentered = rcToCenter;
    OffsetRect(&rcCentered, 0, dy);
    return rcCentered;
}

RECT
ToolTipPositioning::MoveNearRect(
    _In_ const RECT &rcWindow,
    _In_ const RECT &rcWindowToTract,
    _In_ const xaml_primitives::PlacementMode nSide)
{
    POINT ptOffset = {0};
    switch (nSide)
    {
    case xaml_primitives::PlacementMode_Left:
        ptOffset.y = 0;
        ptOffset.x = rcWindowToTract.left - rcWindow.right;
        break;
    case xaml_primitives::PlacementMode_Right:
        ptOffset.y = 0;
        ptOffset.x = rcWindowToTract.right - rcWindow.left;
        break;
    case xaml_primitives::PlacementMode_Top:
        ptOffset.y = rcWindowToTract.top - rcWindow.bottom;
        ptOffset.x = 0;
        break;
    case xaml_primitives::PlacementMode_Bottom:
        ptOffset.y = rcWindowToTract.bottom - rcWindow.top;
        ptOffset.x = 0;
        break;
    case xaml_primitives::PlacementMode_Mouse:
        break;
    }
    RECT rcOffset = rcWindow;
    OffsetRect(&rcOffset, ptOffset);
    return rcOffset;
}

BOOL
ToolTipPositioning::IsContainedInRect(
    _In_ const CConstraint &container,
    _In_ const RECT &rc)
{
    bool isContained = true;
    if (rc.left > rc.right || rc.top > rc.bottom)
    {
        ASSERT(false, "This rect is ill formed.");
        isContained = false;
    }
    if (rc.left < container.left || rc.right > container.right || rc.top < container.top || rc.bottom > container.bottom)
    {
        isContained = false;
    }

    return isContained;
}

RECT
ToolTipPositioning::MoveRectToPoint(
    _In_ const RECT &rc,
    _In_ INT x,
    _In_ INT y)
{
    RECT rcMoved = rc;
    OffsetRect(&rcMoved, x - rcMoved.left, y - rcMoved.top);
    return rcMoved;
}

RECT
ToolTipPositioning::ShiftRectIntoContainer(
    _In_ const CConstraint &container,
    _In_ const RECT &rcToShift)
{
    ASSERT("A rect must be fit in a container in order to be shifted into it",
        (RECTWIDTH(rcToShift) <= RECTWIDTH(container)) && (RECTHEIGHT(rcToShift) <= RECTHEIGHT(container)));

    RECT rcShifted = rcToShift;
    if (rcShifted.left < container.left)
    {
        rcShifted = MoveRectToPoint(rcShifted, container.left, rcShifted.top);
    }
    else if (rcShifted.right > container.right)
    {
        rcShifted = MoveRectToPoint(rcShifted, container.right - RECTWIDTH(rcShifted), rcShifted.top);
    }

    if (rcShifted.top < container.top)
    {
        rcShifted = MoveRectToPoint(rcShifted, rcShifted.left, container.top);
    }
    else if (rcShifted.bottom > container.bottom)
    {
        rcShifted = MoveRectToPoint(rcShifted, rcShifted.left, container.bottom - RECTHEIGHT(rcShifted));
    }
    ASSERT(IsContainedInRect(container, rcShifted));
    return rcShifted;
}

BOOL
ToolTipPositioning::CanPositionRelativeOnSide(
    _In_ const CConstraint &windowToTrack,
    _In_ const RECT &rcWindow,
    _In_ xaml_primitives::PlacementMode nSide,
    _In_ const CConstraint &constraint)
{
    INT nAvailableWidth = 0;
    INT nAvailableHeight = 0;
    switch (nSide)
    {
    case xaml_primitives::PlacementMode_Left:
        {
            nAvailableWidth = windowToTrack.left - constraint.left;
            nAvailableHeight = RECTHEIGHT(constraint);
        }
        break;

    case xaml_primitives::PlacementMode_Top:
        {
            nAvailableWidth = RECTWIDTH(constraint);
            nAvailableHeight = windowToTrack.top - constraint.top;
        }
        break;

    case xaml_primitives::PlacementMode_Right:
        {
            nAvailableWidth = constraint.right - windowToTrack.right;
            nAvailableHeight = RECTHEIGHT(constraint);
        }
        break;

    case xaml_primitives::PlacementMode_Bottom:
        {
            nAvailableWidth = RECTWIDTH(constraint);
            nAvailableHeight = constraint.bottom - windowToTrack.bottom;
        }
        break;
    case xaml_primitives::PlacementMode_Mouse:
        break;
    }
    return ((nAvailableWidth >= RECTWIDTH(rcWindow)) &&
            (nAvailableHeight >= RECTHEIGHT(rcWindow)));
}

RECT
ToolTipPositioning::PositionRelativeOnSide(
    _In_ const CConstraint &windowToTrack,
    _In_ const RECT &rcWindow,
    _In_ xaml_primitives::PlacementMode nSide,
    _In_ const CConstraint &constraint)
{
    RECT rcAdjusted = {};
    switch (nSide)
    {
    case xaml_primitives::PlacementMode_Left:
    case xaml_primitives::PlacementMode_Right:
        {
            rcAdjusted = VerticallyCenterRect(windowToTrack, MoveNearRect(rcWindow, windowToTrack, nSide));
        }
        break;

    case xaml_primitives::PlacementMode_Top:
    case xaml_primitives::PlacementMode_Bottom:
        {
            rcAdjusted = HorizontallyCenterRect(windowToTrack, MoveNearRect(rcWindow, windowToTrack, nSide));
        }
        break;
    case xaml_primitives::PlacementMode_Mouse:
        break;
    }

    if (!IsContainedInRect(constraint, rcAdjusted))
    {
        rcAdjusted = ShiftRectIntoContainer(constraint, rcAdjusted);
    }
    return rcAdjusted;
}

// Adjusts a window to use relative positioning.
// -  constraint is the rectangle which should fully contain the Flyout, in screen coordinates
// -  sizeFlyout is the proposed SIZE of the Flyout, in screen coordinates
// -  rcDockTo is the RECT Flyout should not obscure, in screen coordinates
// -  sidePreferred is the side the Flyout should appear on
//
// Returns a RECT which should be used for the Flyout, in screen coordinates
RECT
ToolTipPositioning::QueryRelativePosition(
    _In_ const CConstraint &constraint,
    _In_ SIZE sizeFlyout,
    _In_ RECT rcDockTo,
    _In_ xaml_primitives::PlacementMode nSidePreferred,
    _In_ POPUP_SNAPPING popupSnapping,
    _Out_ xaml_primitives::PlacementMode* pSideChosen)
{
    ASSERT(pSideChosen, "pSideChosen must be non-null");

    CConstraint typographic = constraint;
    xaml_primitives::PlacementMode nSideChosen = ToolTip::DefaultPlacementMode;

    if (popupSnapping == PS_TYPOGRAPHIC_GRID)
    {
        InflateRect(&typographic, -TYPOGRAPHIC_LARGE, -TYPOGRAPHIC_LARGE);
    }

    SIZE sizeUnit = ConstrainSize(sizeFlyout, RECTWIDTH(typographic), RECTHEIGHT(typographic));
    if (popupSnapping == PS_TYPOGRAPHIC_GRID)
    {
        sizeUnit = MakeMultipleOfUnit(typographic, sizeUnit, TYPOGRAPHIC_SMALL);
    }

    RECT rcFlyout = {};
    rcFlyout.right = sizeUnit.cx;
    rcFlyout.bottom = sizeUnit.cy;

    CConstraint constraintDockTo;
    constraintDockTo.SetRect(rcDockTo);

    RECT rcAdjusted = {};
    if (CanPositionRelativeOnSide(constraintDockTo, rcFlyout, nSidePreferred, typographic))
    {
        rcAdjusted = PositionRelativeOnSide(constraintDockTo, rcFlyout, nSidePreferred, typographic);
        nSideChosen = nSidePreferred;
    }
    else
    {
        // fTriedRight isnt needed since if we know the other three are true then it must be that
        // we didn't try the right side
        bool fTriedLeft = false;
        bool fTriedAbove = false;
        bool fTriedBelow = false;

        xaml_primitives::PlacementMode nSideOpposite = xaml_primitives::PlacementMode_Top;
        switch (nSidePreferred)
        {
        case xaml_primitives::PlacementMode_Top:
            nSideOpposite = xaml_primitives::PlacementMode_Bottom;
            fTriedAbove = true;
            fTriedBelow = true;
            break;

        case xaml_primitives::PlacementMode_Bottom:
            nSideOpposite = xaml_primitives::PlacementMode_Top;
            fTriedAbove = true;
            fTriedBelow = true;
            break;

        case xaml_primitives::PlacementMode_Left:
            nSideOpposite = xaml_primitives::PlacementMode_Right;
            fTriedLeft = true;
            break;

        case xaml_primitives::PlacementMode_Right:
            nSideOpposite = xaml_primitives::PlacementMode_Left;
            fTriedLeft = true;
            break;
        case xaml_primitives::PlacementMode_Mouse:
            break;
        }

        if (CanPositionRelativeOnSide(constraintDockTo, rcFlyout, nSideOpposite, typographic))
        {
            rcAdjusted = PositionRelativeOnSide(constraintDockTo, rcFlyout, nSideOpposite, typographic);
            nSideChosen = nSideOpposite;
        }
        else
        {
            xaml_primitives::PlacementMode nSideAxialBest;
            if ((nSidePreferred == xaml_primitives::PlacementMode_Left) || (nSidePreferred == xaml_primitives::PlacementMode_Right))
            {
                nSideAxialBest = xaml_primitives::PlacementMode_Top;
                fTriedAbove = true;
            }
            else
            {
                if (IsLefthandedUser())
                {
                    nSideAxialBest = xaml_primitives::PlacementMode_Right;
                }
                else
                {
                    nSideAxialBest = xaml_primitives::PlacementMode_Left;
                    fTriedLeft = true;
                }
            }

            if (CanPositionRelativeOnSide(constraintDockTo, rcFlyout, nSideAxialBest, typographic))
            {
                rcAdjusted = PositionRelativeOnSide(constraintDockTo, rcFlyout, nSideAxialBest, typographic);
                nSideChosen = nSideAxialBest;
            }
            else
            {
                xaml_primitives::PlacementMode nSideRemaining;
                if (!fTriedAbove)
                {
                    nSideRemaining = xaml_primitives::PlacementMode_Top;
                }
                else if (!fTriedBelow)
                {
                    nSideRemaining = xaml_primitives::PlacementMode_Bottom;
                }
                else if (!fTriedLeft)
                {
                    nSideRemaining = xaml_primitives::PlacementMode_Left;
                }
                else
                {
                    nSideRemaining = xaml_primitives::PlacementMode_Right;
                }

                if (CanPositionRelativeOnSide(constraintDockTo, rcFlyout, nSideRemaining, typographic))
                {
                    rcAdjusted = PositionRelativeOnSide(constraintDockTo, rcFlyout, nSideRemaining, typographic);
                    nSideChosen = nSideRemaining;
                }
                else
                {
                    switch (nSidePreferred)
                    {
                    case xaml_primitives::PlacementMode_Left:
                        {
                            POINT pt;
                            pt.x = typographic.left;
                            pt.y = rcFlyout.top;
                            rcAdjusted = MoveRectToPoint(rcFlyout, pt.x, pt.y);
                            rcAdjusted = VerticallyCenterRect(constraintDockTo, rcAdjusted);
                        }
                        break;

                    case xaml_primitives::PlacementMode_Top:
                        {
                            POINT pt;
                            pt.x = rcFlyout.left;
                            pt.y = typographic.top;
                            rcAdjusted = MoveRectToPoint(rcFlyout, pt.x, pt.y);
                            rcAdjusted = HorizontallyCenterRect(constraintDockTo, rcAdjusted);
                        }
                        break;

                    case xaml_primitives::PlacementMode_Right:
                        {
                            POINT pt;
                            pt.x = typographic.right - RECTWIDTH(rcFlyout);
                            pt.y = rcFlyout.top;
                            rcAdjusted = MoveRectToPoint(rcFlyout, pt.x, pt.y);
                            rcAdjusted = VerticallyCenterRect(constraintDockTo, rcAdjusted);
                        }
                        break;

                    case xaml_primitives::PlacementMode_Bottom:
                        {
                            POINT pt;
                            pt.x = rcFlyout.left;
                            pt.y = typographic.bottom - RECTHEIGHT(rcFlyout);
                            rcAdjusted = MoveRectToPoint(rcFlyout, pt.x, pt.y);
                            rcAdjusted = HorizontallyCenterRect(constraintDockTo, rcAdjusted);
                        }
                        break;

                    case xaml_primitives::PlacementMode_Mouse:
                        break;
                    }

                    rcAdjusted = ShiftRectIntoContainer(typographic, rcAdjusted);
                    nSideChosen = nSidePreferred;
                }
            }
        }
    }

    *pSideChosen = nSideChosen;
    return rcAdjusted;
}
