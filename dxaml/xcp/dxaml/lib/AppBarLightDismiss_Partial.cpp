// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "XamlTelemetry.h"
#include "AppBarLightDismiss.g.h"
#include "AppBarLightDismissAutomationPeer.g.h"
#include "ApplicationBarService.g.h"
#include "XamlRoot.g.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

// Create AppBarLightDismissAutomationPeer to represent the AppBarLightDismiss.
IFACEMETHODIMP AppBarLightDismiss::OnCreateAutomationPeer(_Outptr_ xaml_automation_peers::IAutomationPeer** ppAutomationPeer)
{
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

    HRESULT hr = S_OK;

    ctl::ComPtr<AppBarLightDismissAutomationPeer> spAutomationPeer;
    IFC(ActivationAPI::ActivateAutomationInstance(KnownTypeIndex::AppBarLightDismissAutomationPeer, GetHandle(), spAutomationPeer.GetAddressOf()));
    IFC(spAutomationPeer->put_Owner(this));
    *ppAutomationPeer = spAutomationPeer.Detach();

Cleanup:
    RRETURN(hr);

    });
}

HRESULT AppBarLightDismiss::AutomationClick()
{
    ctl::ComPtr<IApplicationBarService> applicationBarService;
    if (const auto xamlRoot = XamlRoot::GetImplementationForElementStatic(this))
    {
        IFC_RETURN(xamlRoot->GetApplicationBarService(applicationBarService));
    }
    if (applicationBarService)
    {
        IFC_RETURN(applicationBarService->CloseAllNonStickyAppBars());
    }

    return S_OK;
}
