// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"

#include <XamlTailored.h>
#include "SecondaryView.h"
#include <RuntimeEnabledFeaturesEnum.h>
#include <windows.applicationmodel.core.h>
#include "WindowHelper.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace Microsoft::UI::Xaml::Tests::Common;
namespace Private { namespace Infrastructure {

SecondaryView::SecondaryView()
    : m_closed(false)
{
}

SecondaryView::~SecondaryView()
{
    if (!m_closed)
    {
        Close();
    }
}

HRESULT SecondaryView::RuntimeClassInitialize()
{
    COM_START
    {
        wrl::ComPtr<wac::ICoreImmersiveApplication2> coreApplication;

        LogThrow_IfFailed(wf::GetActivationFactory(
            wrl::Wrappers::HStringReference(RuntimeClass_Windows_ApplicationModel_Core_CoreApplication).Get(),
            &coreApplication));

        LogThrow_IfFailed(coreApplication->CreateNewViewFromMainView(&m_view));

    }
    COM_END
}

HRESULT SecondaryView::Close()
{
    COM_START
    {
        if (m_closed) return S_OK;

        m_closed = true;

        wrl::ComPtr<test_infra::ITestServicesStatics> testServicesStatics;
        wrl::ComPtr<test_infra::IWindowHelper> windowHelper;
        LogThrow_IfFailed(wf::GetActivationFactory(
            wrl::Wrappers::HStringReference(RuntimeClass_Private_Infrastructure_TestServices).Get(),
            &testServicesStatics
        ));
        LogThrow_IfFailed(testServicesStatics->get_WindowHelper(&windowHelper));
        LogThrow_IfFailed(windowHelper->BringMainViewToFront());

        auto dispatcher = WindowHelper::GetDispatcherForView(m_view);

        // Use the Xaml window only on the view's own thread. If this thread dropped the last reference to it while the view
        // shuts down, Xaml would queue the final release to a dispatcher that no longer runs, and the queued callback would
        // show up as a leak.
        wil::unique_handle viewThread;
        RunOnDispatcherThread(dispatcher, [&]
        {
            viewThread.reset(::OpenThread(SYNCHRONIZE, FALSE, ::GetCurrentThreadId()));
            LogThrow_IfFailed(WindowHelper::GetXamlWindow()->Close());
        });
        WEX::Common::Throw::IfFalse(viewThread.is_valid(), E_FAIL, L"The view's thread could not be opened.");

        // We can't use any sort of WaitForIdle events here as the window is closed, we can no longer
        // run anything on the dispatcher. For XamlDiagnostics tests, we need to make sure that closing
        // the window will actually result in the visual tree being cleaned up. For that reason, we don't
        // put a specific ResetWindowContentAndWaitForIdle call here, so we wait for the view's thread to end, which it
        // does after Xaml has cleaned up. The window's Closed event is not enough: on Windows 10 1809 the thread usually
        // ends without raising it.
        if (::WaitForSingleObject(viewThread.get(), 30000) != WAIT_OBJECT_0)
        {
            WEX::Common::Throw::Exception(HRESULT_FROM_WIN32(WAIT_TIMEOUT), L"The secondary view did not shut down.");
        }
    }
    COM_END
}

HRESULT SecondaryView::get_View(_COM_Outptr_ wac::ICoreApplicationView** view)
{
    COM_START
    {
        LogThrow_IfFailed(m_view.CopyTo(view));
    }
    COM_END
}

HRESULT SecondaryView::get_Dispatcher(_COM_Outptr_ msy::IDispatcherQueue** dispatcherQueue)
{
    COM_START
    {
        *dispatcherQueue = WindowHelper::GetDispatcherForView(m_view).Detach();
    }
    COM_END
}

} }
