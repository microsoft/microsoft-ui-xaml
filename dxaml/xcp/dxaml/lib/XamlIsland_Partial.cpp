// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "XamlIsland.g.h"
#include "WindowsXamlManager_Partial.h"

#include "DCompTreeHost.h"
#include "DiagnosticsInterop.h"
#include "FrameworkApplication_Partial.h"
#include "IFocusController.h"
#include "WindowsXamlManager_Partial.h"
#include "XAMLIslandRoot_Partial.h"
#include "DCompTreeHost.h"
#include "Microsoft.UI.Input.h"
#include "WrlHelper.h"
#include "SystemBackdrop.g.h"

using namespace DirectUI;

namespace DirectUI
{
    _Check_return_ IActivationFactory* CreateActivationFactory_WindowsXamlManager();
    _Check_return_ IActivationFactory* CreateActivationFactory_XamlSourceFocusNavigationRequest();
}

XamlIsland::XamlIsland()
{
}

XamlIsland::~XamlIsland()
{
    // A composing outer object is already gone here, so Close() must not AddRef this object.
    m_isDestroying = true;
    VERIFYHR(Close());
}

void XamlIsland::EnsureDiagnosticsRootHandle()
{
    if (m_diagnosticsRootHandle == 0)
    {
        m_diagnosticsRootHandle = Diagnostics::DiagnosticsInterop::GetRootHandle(ctl::iinspectable_cast(this));
    }
}

_Check_return_ HRESULT XamlIsland::QueryInterfaceImpl(_In_ REFIID iid, _Outptr_ void** ppObject)
{
    return __super::QueryInterfaceImpl(iid, ppObject);
}

_Check_return_ HRESULT XamlIsland::Initialize()
{
    IFC_RETURN(WeakReferenceSourceNoThreadId::Initialize());

    ctl::ComPtr<IActivationFactory> activationFactory;
    activationFactory.Attach(CreateActivationFactory_WindowsXamlManager());
    IFCPTR_RETURN(activationFactory.Get());
    ctl::ComPtr<xaml_hosting::IWindowsXamlManagerStatics> coreFactory;
    IFC_RETURN(activationFactory.As(&coreFactory));
    ctl::ComPtr<xaml_hosting::IWindowsXamlManager> core;
    IFC_RETURN(coreFactory->InitializeForCurrentThread(&core));
    IFC_RETURN(core.As(&m_spXamlCore));

    IFC_RETURN(CheckThread());

    // Used by the DesktopWindowXamlSource to ensure it doesn't get released during garbage
    // collection in the case that it isn't exposed to a C# desktop app. Since the XamlIsland isn't used in
    // a desktop app, it's possible that this can be removed.
    SetReferenceTrackerPeg();

    // This will make sure that it doesn't get cleared off thread in WeakReferenceSourceNoThreadId::OnFinalReleaseOffThread()
    // as it has thread-local variables and needs to be disposed off by the same thread
    AddToReferenceTrackingList();

    ctl::ComPtr<FrameworkApplication> frameworkApplication = FrameworkApplication::GetCurrentNoRef();
    IFC_RETURN(frameworkApplication->CreateIslandRootWithContentBridge(ctl::iinspectable_cast(this), nullptr, m_spXamlIsland.ReleaseAndGetAddressOf()));

    // Get and store the XamlIslandRoot
    m_xamlIslandRoot = m_spXamlIsland.Cast<XamlIslandRoot>();

    // Get and store the CXamlIslandRoot
    m_pXamlIslandCore = static_cast<CXamlIslandRoot *>(m_xamlIslandRoot->GetHandle());

    // Set the background transparent so that the SystemBackdrop is not occluded.
    m_pXamlIslandCore->SetHasTransparentBackground(true);

    // Note: This is marking CXamlIslandRoot::SetContentRequested, which is required for the island
    // to get a present target and to start rendering. See xamlIslandRoot->GetContentRequested() check inside
    // DCompTreeHost::EnsureXamlIslandTargetRoots.
    m_pXamlIslandCore->SetContentRequested(true);

    if (auto interop = Diagnostics::GetDiagnosticsInterop(false))
    {
        EnsureDiagnosticsRootHandle();
        interop->SignalRootMutation(ctl::iinspectable_cast(this), VisualMutationType::Add);
    }

    return InitializeContentIsland();
}

_Check_return_ HRESULT XamlIsland::InitializeContentIsland()
{
    // Configure the XamlIsland will take focus when requested
    // Get a FocusControllerStatics and get current FocusController for ContentIsland
    ctl::ComPtr<ixp::IInputFocusController> inputFocusController;
    IFCFAILFAST(ActivationFactoryCache::GetActivationFactoryCache()->GetInputFocusControllerStatics()->GetForIsland(m_pXamlIslandCore->GetContentIsland(), &inputFocusController));
    IFCFAILFAST(inputFocusController.As(&m_inputFocusController2));

    XamlIslandRoot* xamlIslandRoot = m_xamlIslandRoot;
    IFCFAILFAST(m_inputFocusController2->add_NavigateFocusRequested(
        WRLHelper::MakeAgileCallback<wf::ITypedEventHandler<ixp::InputFocusController*, ixp::FocusNavigationRequestEventArgs*>>(
            [xamlIslandRoot](ixp::IInputFocusController* sender, ixp::IFocusNavigationRequestEventArgs* args) -> HRESULT
            {
                // Convert IXP FocusNavigationRequest to Xaml FocusNavigationRequest
                wrl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationRequest> xamlSourceFocusNavigationRequest;
                wrl::ComPtr<IActivationFactory> requestActivationFactory;
                requestActivationFactory.Attach(DirectUI::CreateActivationFactory_XamlSourceFocusNavigationRequest());
                wrl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationRequestFactory> requestFactory;
                IFC_RETURN(requestActivationFactory.As(&requestFactory));

                wrl::ComPtr<ixp::IFocusNavigationRequest> ixpRequest;
                IFC_RETURN(args->get_Request(&ixpRequest));

                // Convert IXP FocusNavigationReason to Xaml FocusNavigationReason
                ixp::FocusNavigationReason ixpReason;
                xaml_hosting::XamlSourceFocusNavigationReason xamlReason;
                IFC_RETURN(ixpRequest->get_Reason(&ixpReason));
                switch (ixpReason)
                {
                case ixp::FocusNavigationReason::FocusNavigationReason_Programmatic:
                    xamlReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Programmatic;
                    break;
                case ixp::FocusNavigationReason::FocusNavigationReason_Restore:
                    xamlReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Restore;
                    break;
                case ixp::FocusNavigationReason::FocusNavigationReason_Left:
                    xamlReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Left;
                    break;
                case ixp::FocusNavigationReason::FocusNavigationReason_Down:
                    xamlReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Down;
                    break;
                case ixp::FocusNavigationReason::FocusNavigationReason_First:
                    xamlReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_First;
                    break;
                case ixp::FocusNavigationReason::FocusNavigationReason_Right:
                    xamlReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Right;
                    break;
                case ixp::FocusNavigationReason::FocusNavigationReason_Up:
                    xamlReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Up;
                    break;
                case ixp::FocusNavigationReason::FocusNavigationReason_Last:
                    xamlReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Last;
                    break;
                }

                // Get HintRect and CorrelationID from IXP FocusNavigationRequest
                ctl::ComPtr<ABI::Windows::Foundation::IReference<ABI::Windows::Foundation::Rect>> hintRectRef;
                IFC_RETURN(ixpRequest->get_HintRect(&hintRectRef));
                ABI::Windows::Foundation::Rect hintRect;
                if (hintRectRef != nullptr)
                {
                    IFC_RETURN(hintRectRef->get_Value(&hintRect));
                }
                GUID correlationId;
                IFC_RETURN(ixpRequest->get_CorrelationId(&correlationId));

                IFC_RETURN(requestFactory->CreateInstanceWithHintRectAndCorrelationId(
                    xamlReason,
                    hintRect,
                    correlationId,
                    &xamlSourceFocusNavigationRequest));

                // Get Xaml FocusController and FocusManager
                ctl::ComPtr<IInspectable> spInsp;
                ctl::ComPtr<xaml_hosting::IFocusController> spFocusController;
                IFC_RETURN(xamlIslandRoot->get_FocusController(&spInsp));
                IFC_RETURN(spInsp.As(&spFocusController));
                CFocusManager* focusManager = VisualTree::GetFocusManagerForElement(xamlIslandRoot->GetHandle());

                // Pass IXP focus navigation on to Xaml focus navigation logic to set Xaml logical focus
                ctl::ComPtr<xaml_hosting::IXamlSourceFocusNavigationResult> pResult = nullptr;
                IFC_RETURN(spFocusController->NavigateFocus(xamlSourceFocusNavigationRequest.Get(), focusManager->GetFocusObserverNoRef(), pResult.GetAddressOf()));

                // Convert Xaml focus navigation result to IXP focus navigation result
                boolean wasFocusMoved;
                IFC_RETURN(pResult->get_WasFocusMoved(&wasFocusMoved));
                ixp::FocusNavigationResult ixpResult = wasFocusMoved ? ixp::FocusNavigationResult::FocusNavigationResult_Moved : ixp::FocusNavigationResult::FocusNavigationResult_NotMoved;
                IFC_RETURN(args->put_Result(ixpResult));

                return S_OK;
            }).Get(), &m_focusNavigationRequestedToken));

    // Note: This is needed for ScrollViewer initialization.
    // CUIElement::CanDMContainerInitialize looks for a valid input window, and CanDMContainerInitialize
    // is needed before CInputServices::InitializeDirectManipulationContainers can activate DM for a
    // ScrollViewer.
    wrl::ComPtr<ixp::IContentIsland> contentIsland = m_pXamlIslandCore->GetContentIsland();
    wrl::ComPtr<ixp::IContentIslandExperimental> contentIslandExperimental;
    IFCFAILFAST(contentIsland.As(&contentIslandExperimental));

    // Right now, the InputSite only has a valid HWND once the island has connected. This means that
    // we wait to set it on the XamlIslandRoot until the connected event. Once velocity key
    // 45720437 has been flipped on, we can remove this and set the input site on initialization.
    // http://task.ms/48681310: Once we flip this InputSite velocity key in Xaml, we can set the InputSite as
    // soon as the XamlIsland is initialized and won't have to wait for connection.

    ctl::WeakRefPtr wrThis;
    IFC_RETURN(ctl::AsWeak(this, &wrThis));

    IFCFAILFAST(contentIslandExperimental->add_Connected(
        WRLHelper::MakeAgileCallback<wf::IEventHandler<ixp::ContentIsland *>>(
            [wrThis](IInspectable *, ixp::IContentIsland * /* content */) mutable -> HRESULT
            {
                ctl::ComPtr<XamlIsland> spThis;
                IFC_RETURN(wrThis.As(&spThis));

                if (spThis)
                {
                    spThis->m_pXamlIslandCore->OnContentIslandConnected();
                }

                return S_OK;
            })
            .Get(),
        &m_islandConnectedToken));

    IFCFAILFAST(contentIslandExperimental->add_Disconnected(
        WRLHelper::MakeAgileCallback<wf::IEventHandler<ixp::ContentIsland *>>(
            [wrThis](IInspectable *, ixp::IContentIsland * /* content */) mutable -> HRESULT
            {
                ctl::ComPtr<XamlIsland> spThis;
                IFC_RETURN(wrThis.As(&spThis));

                if (spThis && spThis->m_pXamlIslandCore)
                {
                    spThis->m_pXamlIslandCore->OnContentIslandDisconnected();
                }

                return S_OK;
            })
            .Get(),
        &m_islandDisconnectedToken));

    return S_OK;
}

_Check_return_ HRESULT XamlIsland::UpdateContentIsland(bool initialize)
{
    if (!initialize)
    {
        IFC_RETURN(UpdateSystemBackdrop(false));
        ReleaseContentIslandResources();
        return S_OK;
    }

    IFC_RETURN(InitializeContentIsland());
    return UpdateSystemBackdrop(true);
}

_Check_return_ HRESULT XamlIsland::get_ContentImpl(_Outptr_ xaml::IUIElement** ppValue)
{
    *ppValue = nullptr;

    if (m_spXamlIsland)
    {
        IFC_RETURN(m_spXamlIsland->get_Content(ppValue));
    }

    return S_OK;
}

_Check_return_ HRESULT XamlIsland::put_ContentImpl(_In_opt_ xaml::IUIElement* pValue)
{
    if (m_bClosed)
    {
        if (pValue == nullptr)
        {
            // Close lets go of the content, so there is nothing left to clear.
            return S_OK;
        }

        IFC_RETURN(ErrorHelper::OriginateError(
            E_UNEXPECTED,
            wrl_wrappers::HStringReference(L"Cannot set non-null Content when the XamlIsland instance has been closed").Get()));
    }

    // Determine and set the content's layout direction.
    if (pValue)
    {
        ixp::ContentLayoutDirection layoutDirection;
        m_pXamlIslandCore->GetContentIsland()->get_LayoutDirection(&layoutDirection);

        // https://task.ms/43100993: In a Xaml island, we have no access to a bridge or HWND to
        // enforce the LTR layout that Xaml needs to perform layout correctly.
        // Until Xaml correctly handles the RTL coordinate space, this will lead to issues with input and
        // output, as the underlying HWND will be in RTL, so we FAILFAST here. Once RTL is properly
        // handled, we should be able to respond correctly to the ContentIsland's LayoutDirection.

        if (layoutDirection == ixp::ContentLayoutDirection_RightToLeft)
        {
            ::RoOriginateError(
                E_NOT_SUPPORTED,
                wrl_wrappers::HStringReference(
                L"RTL layout on the ContentIsland is not supported for XamlIsland. Use Xaml FlowDirection to set RTL on the content instead."
                ).Get());
            IFC_RETURN(E_NOT_SUPPORTED);        
        }
    }

    IFC_RETURN(m_spXamlIsland->put_Content(pValue));

    return S_OK;
}

_Check_return_ HRESULT XamlIsland::get_ContentIslandImpl(_Outptr_ ixp::IContentIsland **ppValue)
{
    ctl::ComPtr<ixp::IContentIsland> contentIsland = m_pXamlIslandCore ? m_pXamlIslandCore->GetContentIsland() : nullptr;
    *ppValue = contentIsland.Detach(); 

    return S_OK;
}

_Check_return_ HRESULT XamlIsland::get_ShouldConstrainPopupsToWorkAreaImpl(_Out_ boolean *pValue)
{
    *pValue = true;

    // Note: XamlIslandRoot won't have a ContentRoot (and VisualTree) if it's closing. No-op this case.
    auto visualTreeNoRef = m_pXamlIslandCore ? m_pXamlIslandCore->GetVisualTreeNoRef() : nullptr;
    if (visualTreeNoRef)
    {
        *pValue = visualTreeNoRef->ShouldConstrainPopupsToWorkArea();
    }
    return S_OK;
}

_Check_return_ HRESULT XamlIsland::put_ShouldConstrainPopupsToWorkAreaImpl(_In_opt_ boolean value)
{
    // Note: XamlIslandRoot won't have a ContentRoot (and VisualTree) if it's closing. No-op this case.
    auto visualTreeNoRef = m_pXamlIslandCore ? m_pXamlIslandCore->GetVisualTreeNoRef() : nullptr;
    if (visualTreeNoRef)
    {
        visualTreeNoRef->SetShouldConstrainPopupsToWorkArea(!!value);
    }
    return S_OK;
}

// Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop implementation
IFACEMETHODIMP XamlIsland::get_SystemBackdrop(_Outptr_result_maybenull_ ABI::Windows::UI::Composition::ICompositionBrush **systemBackdropBrush)
{
    ARG_VALIDRETURNPOINTER(systemBackdropBrush);
    *systemBackdropBrush = nullptr;

    IFC_RETURN(CheckThread());

    ctl::ComPtr<ABI::Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop> compositionSupportsSystemBackdrop;
    ctl::ComPtr<ixp::IContentIsland> contentIsland = m_pXamlIslandCore ? m_pXamlIslandCore->GetContentIsland() : nullptr;

    if (contentIsland)
    {
        IFC_RETURN(contentIsland.As(&compositionSupportsSystemBackdrop));

        IFC_RETURN(compositionSupportsSystemBackdrop->get_SystemBackdrop(systemBackdropBrush));
    }

    return S_OK;
}

IFACEMETHODIMP XamlIsland::put_SystemBackdrop(_In_opt_ ABI::Windows::UI::Composition::ICompositionBrush *systemBackdropBrush)
{
    IFC_RETURN(CheckThread());

    ctl::ComPtr<ABI::Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop> compositionSupportsSystemBackdrop;
    ctl::ComPtr<ixp::IContentIsland> contentIsland = m_pXamlIslandCore ? m_pXamlIslandCore->GetContentIsland() : nullptr;

    // Ask for the island and not for m_bClosed: a SystemBackdrop takes its brush back while Close is running.
    if (contentIsland)
    {
        IFC_RETURN(contentIsland.As(&compositionSupportsSystemBackdrop));

        IFC_RETURN(compositionSupportsSystemBackdrop->put_SystemBackdrop(systemBackdropBrush));
    }
    else if (systemBackdropBrush)
    {
        IFC_RETURN(ErrorHelper::OriginateError(
            E_UNEXPECTED,
            wrl_wrappers::HStringReference(L"Cannot set non-null SystemBackdrop when the XamlIsland instance has been closed").Get()));
    }

    return S_OK;
}

_Check_return_ HRESULT XamlIsland::get_SystemBackdropImpl(_Outptr_result_maybenull_ xaml::Media::ISystemBackdrop **iSystemBackdrop)
{
    return m_systemBackdrop.CopyTo(iSystemBackdrop);
}

_Check_return_ HRESULT XamlIsland::put_SystemBackdropImpl(_In_opt_ xaml::Media::ISystemBackdrop *iSystemBackdrop)
{
    if (m_bClosed)
    {
        if (iSystemBackdrop == nullptr)
        {
            // Close disconnects the backdrop itself.
            return S_OK;
        }

        IFC_RETURN(ErrorHelper::OriginateError(
            E_UNEXPECTED,
            wrl_wrappers::HStringReference(L"Cannot set non-null SystemBackdrop when the XamlIsland instance has been closed").Get()));
    }

    // If nothing changed then do nothing. Otherwise we'd call OnTargetDisconnected and OnTargetConnected
    // back-to-back on the same SystemBackdrop.
    if (m_systemBackdrop.Get() != iSystemBackdrop)
    {
        IFC_RETURN(UpdateSystemBackdrop(false));

        m_systemBackdrop = iSystemBackdrop;
        IFC_RETURN(UpdateSystemBackdrop(true));
    }

    return S_OK;
}

_Check_return_ HRESULT XamlIsland::UpdateSystemBackdrop(bool connected)
{
    if (m_systemBackdrop)
    {
        ctl::ComPtr<DirectUI::SystemBackdrop> systemBackdrop;
        IFC_RETURN(m_systemBackdrop.As(&systemBackdrop));
        if (connected)
        {
            // Directly get the XamlRoot, creating it if necessary, so this works even if
            // no Content has yet been set on this XamlIsland.
            ctl::ComPtr<IInspectable> root = m_pXamlIslandCore->GetContentRootNoRef()->GetOrCreateXamlRootNoRef();
            if (root)
            {
                ctl::ComPtr<xaml::IXamlRoot> xamlRoot;
                IFC_RETURN(root.As(&xamlRoot));
                IFC_RETURN(systemBackdrop->InvokeOnTargetConnected(this, xamlRoot.Get()));
            }
        }
        else
        {
            IFC_RETURN(systemBackdrop->InvokeOnTargetDisconnected(this));
        }
    }

    return S_OK;
}

_Check_return_ xaml_hosting::IXamlIslandRoot* XamlIsland::GetXamlIslandRootNoRef()
{
    return m_spXamlIsland.Get();
}

IFACEMETHODIMP XamlIsland::Close()
{
    if (m_bClosed)
    {
        return S_OK;
    }

    IFC_RETURN(CheckThread());

    m_bClosed = true;

    // Tell UIA Core we're going away BEFORE any island teardown
    // that may pump messages and cause reentrancy. This will allow
    // UIA Core to disconnect from us and avoid trying to talk to us during teardown.
    if (m_pXamlIslandCore != nullptr)
    {
        m_pXamlIslandCore->DisconnectUIA();
    }

    if (m_systemBackdrop.Get() != nullptr)
    {
        IFC_RETURN(UpdateSystemBackdrop(false));
        m_systemBackdrop = nullptr;
    }

    ReleaseContentIslandResources();

    if (m_spXamlIsland.Get() != nullptr)
    {
        auto frameworkApplication = FrameworkApplication::GetCurrentNoRef();
        IFCFAILFAST(frameworkApplication->RemoveIsland(m_spXamlIsland.Get()));

        // Turn off any frame counters (if they are on) for the same reason we remove the content.  Also inform
        // the core that we have done this in case it needs to re-evaluate whether to display on a future frame
        // (and a different island).
        if (m_pXamlIslandCore->GetDCompTreeHost())
        {
            IFC_RETURN(m_pXamlIslandCore->GetDCompTreeHost()->UpdateDebugSettings(false /* isFrameRateCounterEnabled */));
        }
        IFC_RETURN(m_pXamlIslandCore->GetContext()->OnDebugSettingsChanged());
    }

    // Signal to the interop tool of the closure after the XamlIslandRoot has been removed. This way
    // the RuntimeObjectCache stays connected. Remove by the handle captured at Add: this can run from
    // the destructor, where a composed outer object is already gone and can't be queried.
    if (auto interop = Diagnostics::GetDiagnosticsInterop(false))
    {
        interop->SignalRootRemoved(m_diagnosticsRootHandle);
    }

    if (m_spXamlIsland.Get() != nullptr)
    {
        m_pXamlIslandCore->Dispose();
        m_pXamlIslandCore = nullptr;
        m_spXamlIsland = nullptr;
    }

    if (m_spXamlCore.Get() != nullptr)
    {
        // Avoid deleting this. Skipped during destruction: AddRef would reach a destroyed composing
        // outer, and no references remain that closing the manager could drop.
        ctl::ComPtr<XamlIsland> spThis;
        if (!m_isDestroying)
        {
            spThis = this;
        }
        ctl::ComPtr<wf::IClosable> spClosable;

        IFC_RETURN(m_spXamlCore.As(&spClosable));
        IFC_RETURN(spClosable->Close());
        spClosable = nullptr;
        m_spXamlCore = nullptr;
    }

    return S_OK;
}

void XamlIsland::ReleaseContentIslandResources()
{
    if (m_inputFocusController2 != nullptr)
    {
        m_inputFocusController2->remove_NavigateFocusRequested(m_focusNavigationRequestedToken);
        m_inputFocusController2 = nullptr;
        m_focusNavigationRequestedToken.value = 0;
    }

    if (m_islandConnectedToken.value != 0 || m_islandDisconnectedToken.value != 0)
    {
        wrl::ComPtr<ixp::IContentIsland> contentIsland = m_pXamlIslandCore->GetContentIsland();
        wrl::ComPtr<ixp::IContentIslandExperimental> contentIslandExperimental;
        IFCFAILFAST(contentIsland.As(&contentIslandExperimental));

        if (m_islandConnectedToken.value != 0)
        {
            IFCFAILFAST(contentIslandExperimental->remove_Connected(m_islandConnectedToken));
            m_islandConnectedToken.value = 0;
        }
        if (m_islandDisconnectedToken.value != 0)
        {
            IFCFAILFAST(contentIslandExperimental->remove_Disconnected(m_islandDisconnectedToken));
            m_islandDisconnectedToken.value = 0;
        }
    }
}

void XamlIsland::PrepareToClose()
{
    CContentRoot *contentRoot = m_pXamlIslandCore->GetContentRootNoRef();
    contentRoot->PrepareToClose();
}
