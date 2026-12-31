// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlIslandTests.h"
#include <XamlTailored.h>
#include <Microsoft.UI.Content.h>
#include <Microsoft.UI.Dispatching.h>
#include <Microsoft.UI.Xaml.h>
#include "TestEvent.h"
#include "WaitForDebugger.h"
#include <functional>
#include <array>
#include <Microsoft.UI.Composition.SystemBackdrops.h>
#include "FileLoader.h"
#include "VisualDebugTags.h"

#ifdef BUILD_WINDOWS
    #error "BUILD_WINDOWS must not be defined."
#endif
#include <Microsoft.UI.Interop.h>

#include <AutomationClient/AutomationClientManager.h>
#include <shlwapi.h>
#include <UIAutomation.h>
#include <detours.h>
#include <intrin.h>
#include <utility>
#include <GeneratedClassProbe.h>
#include <RuntimeEnabledFeaturesEnum.h>
// LightDismissDoesNotStealWin32FocusFromSiblingHwnd overrides a runtime feature; TestServices is not available in Win32Explicit.
#include <HostingCoverageXamlTestHooks.h>

using namespace Microsoft::UI;
using namespace Microsoft::UI::Composition;
using namespace Microsoft::UI::Composition::SystemBackdrops;
using namespace Microsoft::UI::Content;
using namespace Microsoft::UI::Dispatching;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Microsoft::UI::Xaml::Documents;
using namespace Microsoft::UI::Xaml::Hosting;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Interop;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Windows::Foundation;
using namespace Private::Infrastructure;
using namespace Platform;

#pragma warning(disable:4698)   // warning C4698: 'Microsoft::UI::Dispatching::DispatcherQueueController::ShutdownQueue'
                                // is for evaluation purposes only and is subject to change or removal in future updates.

#include "XamlIslandTestUtil.h"
#include "ApplicationWithMuxc.h"

namespace Microsoft::UI::Xaml::Tests::Foundation::Hosting {

#include "ApplicationLikeFileExplorer.h"
#include "XamlIslandTestHelper.h"

namespace
{
    auto g_realUiaLookupId = &::UiaLookupId;
    thread_local std::function<void()> g_onXamlIsControlElementLookup;

    bool IsCalledFromMicrosoftUIXaml(void* returnAddress)
    {
        HMODULE caller{};
        return ::GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                static_cast<LPCWSTR>(returnAddress),
                &caller) &&
            caller == ::GetModuleHandleW(L"Microsoft.UI.Xaml.dll");
    }

    int WINAPI UiaLookupIdDetour(AutomationIdentifierType type, const GUID* guid)
    {
        const int id = g_realUiaLookupId(type, guid);

        // CUIAWindow::InitIds is the only Microsoft.UI.Xaml caller of this lookup.
        if (g_onXamlIsControlElementLookup &&
            type == AutomationIdentifierType_Property &&
            IsEqualGUID(*guid, IsControlElement_Property_GUID) &&
            IsCalledFromMicrosoftUIXaml(_ReturnAddress()))
        {
            // Disarm before invoking, since closing the island can reenter UIA.
            std::exchange(g_onXamlIsControlElementLookup, nullptr)();
        }

        return id;
    }

    // The detour is process-wide; tests using it must run with method isolation.
    class UiaLookupIdDetourScope
    {
    public:
        UiaLookupIdDetourScope()
        {
            VERIFY_ARE_EQUAL(NO_ERROR, Update(true /* attach */));
        }

        ~UiaLookupIdDetourScope()
        {
            g_onXamlIsControlElementLookup = nullptr;
            const LONG result = Update(false /* attach */);
            if (result != NO_ERROR)
            {
                LOG_OUTPUT(L"Failed to remove the UiaLookupId detour: %d", result);
            }
        }

        UiaLookupIdDetourScope(const UiaLookupIdDetourScope&) = delete;
        UiaLookupIdDetourScope& operator=(const UiaLookupIdDetourScope&) = delete;

    private:
        static LONG Update(bool attach)
        {
            LONG result = DetourTransactionBegin();
            if (result != NO_ERROR)
            {
                return result;
            }

            result = DetourUpdateThread(::GetCurrentThread());
            if (result == NO_ERROR)
            {
                auto target = reinterpret_cast<PVOID*>(&g_realUiaLookupId);
                auto detour = reinterpret_cast<PVOID>(UiaLookupIdDetour);
                result = attach ? DetourAttach(target, detour) : DetourDetach(target, detour);
            }

            if (result != NO_ERROR)
            {
                DetourTransactionAbort();
                return result;
            }

            return DetourTransactionCommit();
        }
    };
}

ref class XamlIslandTests_Application sealed : Microsoft::UI::Xaml::Application
{
public:
    XamlIslandTests_Application()
    {
        LOG_OUTPUT(L"    > [XamlIslandTests_Application] ctor called!");
    }

    int GetOnLaunchedCallCount() { return m_onLaunchedCallCount; }

    void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs^) override
    {
        m_onLaunchedCallCount++;
        LOG_OUTPUT(L"    > [XamlIslandTests_Application] OnLaunched called! New call count: %d", m_onLaunchedCallCount);
    }

private:
    int m_onLaunchedCallCount {0};
};

StackPanel^ CreateControlSubtree(
    Platform::Object^ buttonContent,
    IslandSceneKind kind = IslandSceneKind::WithButton)
{
    StackPanel^ stackPanel = ref new StackPanel();
    stackPanel->Width = 200;
    stackPanel->Height = 200;
    stackPanel->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0, 0xff, 0));

    switch (kind)
    {
        case IslandSceneKind::ManyControls:
            {
                RadioButton^ rb = ref new RadioButton();
                rb->Content = ref new Platform::String(L"Radio button");
                stackPanel->Children->Append(rb);

                TextBox^ tb = ref new TextBox();
                tb->Text = L"TextBox";
                stackPanel->Children->Append(tb);

                RichTextBlock^ rtb = ref new RichTextBlock();
                Paragraph^ p = ref new Paragraph();
                Run^ r = ref new Run();
                r->Text = L"Go to Bing";
                r->FontSize = 22.0;
                r->FontFamily = ref new FontFamily(L"Tahoma");
                r->Foreground = ref new SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(0xf0, 0x33, 0x33, 0xff));
                Hyperlink^ h = ref new Hyperlink();
                h->NavigateUri = ref new ::Windows::Foundation::Uri(ref new Platform::String(L"http://bing.com"));
                h->Inlines->Append(r);
                p->Inlines->Append(h);
                rtb->Blocks->Append(p);
                stackPanel->Children->Append(rtb);

                ListView^ list = ref new ListView();
                ListViewItem^ lvi = ref new ListViewItem();
                lvi->Content = ref new Platform::String(L"list view item 1");
                list->Items->Append(lvi);
                stackPanel->Children->Append(list);

                CalendarView^ cal = ref new CalendarView();
                stackPanel->Children->Append(cal);

                tb->Loaded += ref new Microsoft::UI::Xaml::RoutedEventHandler([=](Platform::Object^ sender, RoutedEventArgs^ e) {
                    MenuFlyout^ mf = ref new MenuFlyout();
                    MenuFlyoutItem^ item = ref new MenuFlyoutItem();
                    item->Text = ref new Platform::String(L"Item 1");
                    mf->Items->Append(item);
                    mf->ShouldConstrainToRootBounds = false;
                    mf->ShowAt(stackPanel);
                    });
            } // fall-through
        case IslandSceneKind::WithNumberBox:
            {
                NumberBox^ numberBox = ref new NumberBox();
                numberBox->Width = 125;
                numberBox->Height = 50;
                numberBox->AcceptsExpression = true;
                numberBox->Text = L"42 + 12";
                stackPanel->Children->Append(numberBox);
            } // fall-through...
        case IslandSceneKind::WithButton:
            {
                Button^ button = ref new Button();
                button->Width = 125;
                button->Height = 50;
                button->Content = buttonContent;
                stackPanel->Children->Append(button);
            }
    }

    return stackPanel;
}

DesktopWindowXamlSource^ CreateDesktopWindowXamlSource(
    const HWND hwnd,
    Platform::Object^ buttonContent,
    IslandSceneKind kind = IslandSceneKind::WithButton)
{
    WEX::TestExecution::SetVerifyOutput verifySettings(WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures);

    DesktopWindowXamlSource^ dwxs = ref new DesktopWindowXamlSource();
    LOG_OUTPUT(L"  ui> DesktopWindowXamlSource created.");

    // Breadcrumb for OS bug #63350935: connecting/re-creating an island can AV in IXP's
    // DragDropManager::Initialize (dangling factory-cache pointer into unloaded DataExchange.dll).
    // If the test host crashes shortly after this line, that is the known bug, not a WinUI regression.
    LOG_OUTPUT(L"  ui> NOTE: connecting island. A crash here (AV in Microsoft.UI.Input DragDropManager::Initialize) is KNOWN OS bug #63350935.");

    mu::WindowId windowId;
    VERIFY_SUCCEEDED(GetWindowIdFromWindow(hwnd, (::ABI::Microsoft::UI::WindowId*) &windowId));

    dwxs->Initialize(windowId);
    LOG_OUTPUT(L"    ui> DesktopWindowXamlSource Initialized, attached to hwnd.");

    dwxs->Content = CreateControlSubtree(buttonContent, kind);
    LOG_OUTPUT(L"  ui> DesktopWindowXamlSource.Content assigned.");

    return dwxs;
}

XamlIsland^ CreateXamlIsland(
    Platform::Object^ buttonContent,
    IslandSceneKind kind = IslandSceneKind::WithButton)
{
    WEX::TestExecution::SetVerifyOutput verifySettings(WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures);

    XamlIsland^ xi = ref new XamlIsland();
    LOG_OUTPUT(L"  ui> XamlIsland created.");

    // Breadcrumb for OS bug #63350935: connecting/re-creating an island can AV in IXP's
    // DragDropManager::Initialize (dangling factory-cache pointer into unloaded DataExchange.dll).
    // If the test host crashes shortly after this line, that is the known bug, not a WinUI regression.
    LOG_OUTPUT(L"  ui> NOTE: connecting island. A crash here (AV in Microsoft.UI.Input DragDropManager::Initialize) is KNOWN OS bug #63350935.");

    xi->Content = CreateControlSubtree(buttonContent, kind);
    LOG_OUTPUT(L"  ui> XamlIsland.Content assigned.");

    return xi;
}

void XamlIslandTests::ClearFlags()
{
    m_hwndMap.clear();
    m_flagMap.clear();
}

bool XamlIslandTests::ClassSetup()
{
    // Keep COM alive across tests without choosing an apartment model for the test thread.
    VERIFY_SUCCEEDED(::CoIncrementMTAUsage(&m_mtaUsageCookie));
    return true;
}

bool XamlIslandTests::ClassCleanup()
{
    ReleaseSharedXamlIslandTestApplication();
    if (m_mtaUsageCookie)
    {
        VERIFY_SUCCEEDED(::CoDecrementMTAUsage(m_mtaUsageCookie));
        m_mtaUsageCookie = nullptr;
    }
    return true;
}

bool XamlIslandTests::TestSetup()
{
    // Need a better way to do this. This breaks between every test. Without it, we don't get a chance to attach at all.
    // Do this during ClassSetup?
    WaitForDebugger();

    WNDCLASSEX windowClass = {};
    windowClass.cbSize = sizeof(WNDCLASSEX);
    windowClass.lpfnWndProc = DefWindowProc;
    windowClass.lpszClassName = L"XamlIslandTests_WindowClass";
    m_windowClassAtom = ::RegisterClassEx(&windowClass);

    return true;
}

bool XamlIslandTests::TestCleanup()
{
    ClearFlags();

    ::UnregisterClassW(MAKEINTATOM(m_windowClassAtom), nullptr);
    m_windowClassAtom = 0;

    return true;
}

void XamlIslandTests::SetFlagAndPokeHwnd(int id, HWND hwnd)
{
    auto unlockOnExit = m_cs.lock();
    m_flagMap[id] = true;

    if (hwnd != NULL)
    {
        // Also poke the hwnd with a message. It might be blocked in GetMessage() and won't wake up otherwise.
        ::PostMessageA(hwnd, WM_NULL, 0, 0);
    }
}

void XamlIslandTests::ClearFlag(int id)
{
    auto unlockOnExit = m_cs.lock();
    m_flagMap[id] = false;
}

void XamlIslandTests::PumpMessagesWhileWaitingForFlag(int id)
{
    DrainMessageQueue();

    if (GetFlag(id))
    {
        return;
    }

    MSG msg = {};
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);

        if (GetFlag(id))
        {
            break;
        }
    }
}

bool XamlIslandTests::GetFlag(int id)
{
    auto unlockOnExit = m_cs.lock();
    return m_flagMap[id];
}

HWND XamlIslandTests::CreateHwnd(int id, HWND parent)
{
    HWND hwnd = CreateWindowW(
        MAKEINTATOM(m_windowClassAtom),
        L"XamlIslandRootsTest Test Window",
        parent != NULL ? WS_CHILD : WS_OVERLAPPEDWINDOW,
        0,
        0,
        300 /* width */,
        300 /* height */,
        parent /* hwndParent */,
        nullptr /* hMenu */,
        nullptr /* hInstance */,
        nullptr /* lpParam */);

    ::ShowWindow(hwnd, SW_SHOW);

    ::SetFocus(hwnd);

    LOG_OUTPUT(L"  > Hwnd created.");

    {
        auto unlockOnExit = m_cs.lock();
        m_hwndMap[id] = hwnd;
    }

    return hwnd;
}

HWND XamlIslandTests::CreateHwnd()
{
    {
        auto unlockOnExit = m_cs.lock();
        ASSERT(m_hwndMap.size() == 0);
    }

    return CreateHwnd(0);
}

HWND XamlIslandTests::GetHwnd(int id)
{
    auto unlockOnExit = m_cs.lock();
    return m_hwndMap[id];
}

HWND XamlIslandTests::GetHwnd()
{
    auto unlockOnExit = m_cs.lock();
    ASSERT(m_hwndMap.size() == 1);
    return GetHwnd(0);
}

void XamlIslandTests::IslandsRequireDispatcherQueueController()
{
    auto uiThread = RunOnNewThread([]() {
        Platform::Exception^ thrownException;
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

        try
        {
            LOG_OUTPUT(L"Creating DesktopWindowXamlSource...");
            DesktopWindowXamlSource^ dwxs = ref new DesktopWindowXamlSource();
        }
        catch (Platform::Exception^ ex)
        {
            thrownException = ex;
            LOG_OUTPUT(L"Caught Exception.");
        }
        VERIFY_IS_NOT_NULL(thrownException);
        thrownException = nullptr;

        try
        {
            LOG_OUTPUT(L"Creating WindowsXamlManager...");
            WindowsXamlManager^ wxm = WindowsXamlManager::InitializeForCurrentThread();
        }
        catch (Platform::Exception^ ex)
        {
            thrownException = ex;
            LOG_OUTPUT(L"Caught Exception.");
        }
        VERIFY_IS_NOT_NULL(thrownException);
        thrownException = nullptr;

        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        try
        {
            LOG_OUTPUT(L"Creating WindowsXamlManager...");
            WindowsXamlManager^ wxm = WindowsXamlManager::InitializeForCurrentThread();
        }
        catch (Platform::Exception^ ex)
        {
            thrownException = ex;
            LOG_OUTPUT(L"Caught Exception.");
        }

        VERIFY_IS_NULL(thrownException);

        DrainMessageQueue();
        dqc->ShutdownQueue();
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::WindowsXamlManagerCreationScenarios()
{
    auto uiThread = RunOnNewThread([this]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

        WindowsXamlManager^ wxm1;
        WindowsXamlManager^ wxm2;
        WindowsXamlManager^ wxm3;

        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        LOG_OUTPUT(L"Creating WindowsXamlManager wxm1...");
        wxm1 = WindowsXamlManager::InitializeForCurrentThread();

        DrainMessageQueue();

        LOG_OUTPUT(L"Close wxm1 and create wxm2 before wxm1 has finished closing...");
        CloseObject(wxm1);

        wxm2 = WindowsXamlManager::InitializeForCurrentThread();

        LOG_OUTPUT(L"Drain message queue and try creating wxm2, wxm3 again...");
        DrainMessageQueue();
        wxm2 = WindowsXamlManager::InitializeForCurrentThread();
        wxm3 = WindowsXamlManager::InitializeForCurrentThread();

        DrainMessageQueue();

        CloseObject(wxm3);
        CloseObject(wxm2);
        DrainMessageQueue();

        dqc->ShutdownQueue();
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::WindowsXamlManagerKeptAlive()
{
    auto uiThread = RunOnNewThread([this]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

        VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());

        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());

        LOG_OUTPUT(L"Creating WindowsXamlManager wxm1...");
        WindowsXamlManager^ wxm1 = WindowsXamlManager::InitializeForCurrentThread();
        IUnknown* rawUnk1 {reinterpret_cast<IUnknown*>(wxm1)};

        LOG_OUTPUT(L"Close wxm1 and let go of the reference.");
        CloseObject(wxm1);
        wxm1 = nullptr;

        DrainMessageQueue();

        LOG_OUTPUT(L"Creating WindowsXamlManager wxm2...");
        WindowsXamlManager^ wxm2 = WindowsXamlManager::InitializeForCurrentThread();
        IUnknown* rawUnk2 {reinterpret_cast<IUnknown*>(wxm2)};
        VERIFY_ARE_EQUAL(rawUnk1, rawUnk2);

        CloseObject(wxm2);

        WindowsXamlManager^ wxm3 = WindowsXamlManager::GetForCurrentThread();
        IUnknown* rawUnk3 {reinterpret_cast<IUnknown*>(wxm3)};
        VERIFY_ARE_EQUAL(rawUnk1, rawUnk3);

        Platform::WeakReference weakWxm(wxm3);
        wxm2 = nullptr;
        wxm3 = nullptr;

        VERIFY_IS_NOT_NULL(weakWxm.Resolve<WindowsXamlManager>());

        dqc->ShutdownQueue();

        VERIFY_IS_NULL(weakWxm.Resolve<WindowsXamlManager>());
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::ValidateXamlShutdownCompletedOnThread()
{
    ScopedRoInitialize roInit(RO_INIT_MULTITHREADED);

    VERIFY_IS_NULL(Application::Current);

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);
    auto ih2 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    VERIFY_IS_NOT_NULL(Application::Current);

    WindowsXamlManager^ wxm1;
    WindowsXamlManager^ wxm2;

    int numberOfTimesEventFired = 0;

    RunOnIslandUIThread(ih1, [&]()
    {
        safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->Content = CreateControlSubtree("Button1");

        wxm1 = WindowsXamlManager::InitializeForCurrentThread();
        wxm1->XamlShutdownCompletedOnThread +=
            ref new ::Windows::Foundation::TypedEventHandler<
                WindowsXamlManager^, XamlShutdownCompletedOnThreadEventArgs^>(
                    [&](WindowsXamlManager^ wxm, XamlShutdownCompletedOnThreadEventArgs^ args){
                        ++numberOfTimesEventFired;
                        LOG_OUTPUT(L"XamlShutdownCompletedOnThread for wxm1 raised.");
                        LOG_OUTPUT(L"Application::Current is valid? %d", Application::Current != nullptr);
                        VERIFY_IS_NOT_NULL(Application::Current);
                    });
    });

    RunOnIslandUIThread(ih2, [&]()
    {
        safe_cast<DesktopWindowXamlSource^>(ih2->DesktopWindowXamlSource)->Content = CreateControlSubtree("Button2");

        wxm2 = WindowsXamlManager::InitializeForCurrentThread();
        wxm2->XamlShutdownCompletedOnThread +=
            ref new ::Windows::Foundation::TypedEventHandler<
                WindowsXamlManager^, XamlShutdownCompletedOnThreadEventArgs^>(
                    [&](WindowsXamlManager^ wxm, XamlShutdownCompletedOnThreadEventArgs^ args){
                        ++numberOfTimesEventFired;
                        LOG_OUTPUT(L"XamlShutdownCompletedOnThread for wxm2 raised.");
                        LOG_OUTPUT(L"Application::Current is valid? %d", Application::Current != nullptr);
                        VERIFY_IS_NULL(Application::Current);
                    });
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(200);

    LOG_OUTPUT(L"Close windows.");
    ih1 = nullptr;
    ih2 = nullptr;

    wxm1 = nullptr;
    wxm2 = nullptr;

    VERIFY_ARE_EQUAL(2, numberOfTimesEventFired);
}

void XamlIslandTests::ValidateXamlShutdownCompletedOnThreadWithDeferral()
{
    ScopedRoInitialize roInit(RO_INIT_MULTITHREADED);

    Deferral^ deferral;
    bool didWxm1RaiseEvent {false};
    bool didWxm2RaiseEvent {false};
    bool didShutdownQueueComplete {false};
    DispatcherQueueController^ uiThreadDqc;
    Event uiThreadReady;
    WindowsXamlManager^ wxm1;
    WindowsXamlManager^ wxm2;

    VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());

    auto uiThread = RunOnNewThread([&]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

        VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());

        uiThreadDqc = DispatcherQueueController::CreateOnCurrentThread();

        VERIFY_IS_NULL(Application::Current);

        LOG_OUTPUT(L"Creating WindowsXamlManager wxm1...");
        wxm1 = WindowsXamlManager::InitializeForCurrentThread();

        VERIFY_IS_NOT_NULL(WindowsXamlManager::GetForCurrentThread());
        VERIFY_IS_NOT_NULL(Application::Current);

        wxm2 = WindowsXamlManager::InitializeForCurrentThread();

        wxm1->XamlShutdownCompletedOnThread +=
            ref new ::Windows::Foundation::TypedEventHandler<
                WindowsXamlManager^, XamlShutdownCompletedOnThreadEventArgs^>(
                    [&](WindowsXamlManager^ wxm, XamlShutdownCompletedOnThreadEventArgs^ args){
                        LOG_OUTPUT(L"XamlShutdownCompletedOnThread for wxm1 raised.");
                        VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());
                        VERIFY_IS_NULL(Application::Current);
                        VERIFY_IS_FALSE(didWxm1RaiseEvent);
                        VERIFY_IS_FALSE(didWxm2RaiseEvent);
                        didWxm1RaiseEvent = true;

                        // XamlShutdownCompletedOnThreadEventArgs.g.h: internal class IID of the generated class.
                        ProbeGeneratedClass(args, L"{c21339b3-e8f2-42b1-b5fc-335b78e66879}");
                        deferral = args->GetDispatcherQueueDeferral();
                    });


        wxm2->XamlShutdownCompletedOnThread +=
            ref new ::Windows::Foundation::TypedEventHandler<
                WindowsXamlManager^, XamlShutdownCompletedOnThreadEventArgs^>(
                    [&](WindowsXamlManager^ wxm, XamlShutdownCompletedOnThreadEventArgs^ args){
                        LOG_OUTPUT(L"XamlShutdownCompletedOnThread for wxm2 raised.");
                        VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());
                        VERIFY_IS_NULL(Application::Current);
                        VERIFY_IS_TRUE(didWxm1RaiseEvent);
                        VERIFY_IS_FALSE(didWxm2RaiseEvent);
                        didWxm2RaiseEvent = true;
                    });

        VERIFY_IS_FALSE(didWxm1RaiseEvent);
        VERIFY_IS_FALSE(didWxm2RaiseEvent);

        uiThreadDqc->DispatcherQueue->ShutdownStarting +=
            ref new ::Windows::Foundation::TypedEventHandler<DispatcherQueue^,DispatcherQueueShutdownStartingEventArgs^>(
            [&](DispatcherQueue^ sender, DispatcherQueueShutdownStartingEventArgs^ args) {
                VERIFY_IS_NOT_NULL(WindowsXamlManager::GetForCurrentThread());
                LOG_OUTPUT(L"ShutdownStarting raised.");
                VERIFY_IS_FALSE(didWxm1RaiseEvent);
                VERIFY_IS_FALSE(didWxm2RaiseEvent);
            });

        uiThreadReady.Set();

        VERIFY_IS_NOT_NULL(WindowsXamlManager::GetForCurrentThread());

        LOG_OUTPUT(L"Calling ShutdownQueue()...");
        uiThreadDqc->ShutdownQueue();

        VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());
        didShutdownQueueComplete = true;

        VERIFY_IS_TRUE(didWxm1RaiseEvent);
        VERIFY_IS_TRUE(didWxm2RaiseEvent);
    });

    uiThreadReady.WaitForDefault();

    VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());

    // Ensure the DispatcherQueue is running and working at this point.
    for (int i=0; i<5; ++i)
    {
        Event waitCompleted;
        uiThreadDqc->DispatcherQueue->TryEnqueue(
            Microsoft::UI::Dispatching::DispatcherQueuePriority::Low,
            ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&](){
                LOG_OUTPUT(L"  Using DispatcherQueue to make sure deferral is working...");
                waitCompleted.Set();
            }));
        waitCompleted.WaitForDefault();
    }

    // Since we took thre deferral, shutdown should have not completed at this point.
    VERIFY_IS_NOT_NULL(deferral);
    VERIFY_IS_TRUE(didWxm1RaiseEvent);
    VERIFY_IS_TRUE(didWxm2RaiseEvent);
    VERIFY_IS_FALSE(didShutdownQueueComplete);

    deferral->Complete();

    WaitForSingleObjectWithTimeout(uiThread);
    VERIFY_IS_TRUE(didShutdownQueueComplete);

    // Release objects before ScopedRoInitialize calls RoUninitialize().
    wxm1 = nullptr;
    wxm2 = nullptr;
    deferral = nullptr;
    uiThreadDqc = nullptr;
}

void XamlIslandTests::XamlUnloadsAutomatically()
{
    auto uiThread = RunOnNewThread([this]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

        WindowsXamlManager^ wxm1;

        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        LOG_OUTPUT(L"Creating WindowsXamlManager wxm1.");
        wxm1 = WindowsXamlManager::InitializeForCurrentThread();

        DrainMessageQueue();

        LOG_OUTPUT(L"Application::Current should now be non-null");
        VERIFY_IS_NOT_NULL(Application::Current);

        dqc->ShutdownQueue();

        LOG_OUTPUT(L"DispatcherQueueController.ShutdownQueue has been called.");

        LOG_OUTPUT(L"Calling WindowsXamlManager.Close should safely no-op.");
        CloseObject(wxm1);

        LOG_OUTPUT(L"Application::Current should be null now");
        VERIFY_IS_NULL(Application::Current);
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::XamlIslandCreationScenarios()
{
    auto uiThread = RunOnNewThread([this]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

        HWND hwnd = CreateHwnd(1);
        mu::WindowId windowId;
        VERIFY_SUCCEEDED(GetWindowIdFromWindow(hwnd, (::ABI::Microsoft::UI::WindowId *)&windowId));

        auto dqc{DispatcherQueueController::CreateOnCurrentThread()};

        auto xi = CreateXamlIsland("Xaml Island Button");
        auto island = xi->ContentIsland;
        auto dispatcherQueue = island->DispatcherQueue;

        auto dcsb = DesktopChildSiteBridge::CreateWithDispatcherQueue(dispatcherQueue, windowId);

        dcsb->Connect(island);
        dcsb->Show();

        dqc->ShutdownQueue();
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

DWORD WINAPI TwoWindowsOnSameThread_ThreadProc(_In_ LPVOID lpParameter)
{
    XamlIslandTests* xamlIslandTests = reinterpret_cast<XamlIslandTests*>(lpParameter);

    HWND hwnd1 = xamlIslandTests->CreateHwnd(1);
    HWND hwnd2 = xamlIslandTests->CreateHwnd(2);

    auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

    DesktopWindowXamlSource^ dwxs1 = CreateDesktopWindowXamlSource(hwnd1, "Window 1 MUX button");
    DesktopWindowXamlSource^ dwxs2 = CreateDesktopWindowXamlSource(hwnd2, "Window 2 MUX button");

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(0);

    LOG_OUTPUT(L"  > Cleaning up DWXS 1.");
    dwxs1 = nullptr;

    LOG_OUTPUT(L"  > Pumping messages for DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(1);

    LOG_OUTPUT(L"  > Cleaning up DWXS 2.");
    dwxs2 = nullptr;

    LOG_OUTPUT(L"  > Pumping messages for DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(2);
    dqc->ShutdownQueue();

    return 0;
}

void XamlIslandTests::TwoWindowsOnSameThread()
{
    wil::unique_handle uiThread { CreateThread(nullptr, 0, TwoWindowsOnSameThread_ThreadProc, this /* lpParameter */, 0, nullptr) };

    LOG_OUTPUT(L"> Waiting 2 seconds for rendering...");
    Sleep(2000);
    HWND hwnd1 = GetHwnd(1);
    HWND hwnd2 = GetHwnd(2);

    LOG_OUTPUT(L"> Clean up first island");
    SetFlagAndPokeHwnd(0, hwnd1);

    LOG_OUTPUT(L"> Waiting 1 second for cleanup...");
    Sleep(1000);

    LOG_OUTPUT(L"> Clean up second island");
    SetFlagAndPokeHwnd(1, hwnd2);

    LOG_OUTPUT(L"> Waiting 1 second for cleanup...");
    Sleep(1000);

    LOG_OUTPUT(L"> Signal UI thread to exit.");
    SetFlagAndPokeHwnd(2, hwnd2);

    LOG_OUTPUT(L"> Waiting for UI thread to exit...");
    WaitForSingleObjectWithTimeout(uiThread);

    LOG_OUTPUT(L"> No crash. Exiting test.");
}

DWORD WINAPI TwoWindowsOnDifferentThreads_ThreadProc1(_In_ LPVOID lpParameter)
{
    XamlIslandTests* xamlIslandTests = reinterpret_cast<XamlIslandTests*>(lpParameter);

    HWND hwnd = xamlIslandTests->CreateHwnd(1);

    auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

    DesktopWindowXamlSource^ dwxs = CreateDesktopWindowXamlSource(hwnd, "Window 1 MUX button");

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(0);

    LOG_OUTPUT(L"  > Cleaning up DWXS 1.");
    dwxs = nullptr;

    LOG_OUTPUT(L"  > Pumping messages for DWXS cleanup.");
    DrainMessageQueue();
    dqc->ShutdownQueue();

    return 0;
}

DWORD WINAPI TwoWindowsOnDifferentThreads_ThreadProc2(_In_ LPVOID lpParameter)
{
    XamlIslandTests* xamlIslandTests = reinterpret_cast<XamlIslandTests*>(lpParameter);

    HWND hwnd = xamlIslandTests->CreateHwnd(2);

    auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

    DesktopWindowXamlSource^ dwxs = CreateDesktopWindowXamlSource(hwnd, "Window 2 MUX button");

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(1);

    LOG_OUTPUT(L"  > Cleaning up DWXS 2.");
    dwxs = nullptr;

    LOG_OUTPUT(L"  > Pumping messages for DWXS cleanup.");
    DrainMessageQueue();
    dqc->ShutdownQueue();

    return 0;
}

void XamlIslandTests::TwoWindowsOnDifferentThreads()
{
    ClearFlags();

    wil::unique_handle uiThread1 { CreateThread(nullptr, 0, TwoWindowsOnDifferentThreads_ThreadProc1, this /* lpParameter */, 0, nullptr) };
    wil::unique_handle uiThread2 { CreateThread(nullptr, 0, TwoWindowsOnDifferentThreads_ThreadProc2, this /* lpParameter */, 0, nullptr) };

    LOG_OUTPUT(L"> Waiting a moment for rendering...");
    Sleep(1000);
    HWND hwnd1 = GetHwnd(1);
    HWND hwnd2 = GetHwnd(2);

    LOG_OUTPUT(L"> Clean up first island");
    SetFlagAndPokeHwnd(0, hwnd1);

    LOG_OUTPUT(L"> Waiting briefly for cleanup...");
    Sleep(100);

    LOG_OUTPUT(L"> Clean up second island");
    SetFlagAndPokeHwnd(1, hwnd2);

    WaitForSingleObjectWithTimeout(uiThread1);
    WaitForSingleObjectWithTimeout(uiThread2);
}

void XamlIslandTests::IslandStressWorker(IslandSceneKind sceneKind)
{
    ClearFlags();

    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread(RO_INIT_MULTITHREADED);

    auto run = [&](int id){
        HWND hwnd = this->CreateHwnd(id);
        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        for (int i=0; i<100;++i)
        {
            ClearFlag(id);
            LOG_OUTPUT(L"Thread %d iteration %d", id, i);

            DesktopWindowXamlSource^ dwxs = CreateDesktopWindowXamlSource(hwnd, "Window 1 MUX button", sceneKind);

            auto callback = ref new ::Windows::Foundation::EventHandler<RenderedEventArgs^>(
                [this,id,hwnd](::Platform::Object^, RenderedEventArgs^) {
                    this->SetFlagAndPokeHwnd(id, hwnd);
                });
            auto renderedEventToken = (CompositionTarget::Rendered += callback);

            PumpMessagesWhileWaitingForFlag(id);

            CompositionTarget::Rendered -= renderedEventToken;

            // By letting the DWXS close and pumping messages, we make XAML do the extra work of shutting down on the thread.
            dwxs = nullptr;
            DrainMessageQueue();
        }
        dqc->ShutdownQueue();
    };

    constexpr int threadCount = 7;
    std::vector<wil::unique_handle> workerThreads;

    for (int i=0; i<threadCount; ++i)
    {
        workerThreads.push_back(RunOnNewThread([=](){ run(i+1); }));
    }

    for (auto& threadHandle : workerThreads)
    {
        WaitForSingleObjectWithTimeout(threadHandle);
    }

    testHelper.Close();

    // Third-party components may have registered custom DPs that need to stay valid in order to restart WinUI after
    // shutdown, so MUX no longer cleans up metadata after shutdown. That means the Application object stays alive
    // for the duration of the process.
}

void XamlIslandTests::IslandsOnDifferentThreadsStress()
{
    IslandStressWorker(IslandSceneKind::Blank);
}

void XamlIslandTests::IslandsOnDifferentThreadsWithButtonStress()
{
    IslandStressWorker(IslandSceneKind::WithButton);
}

void XamlIslandTests::IslandsOnDifferentThreadsWithManyControlsStress()
{
    IslandStressWorker(IslandSceneKind::ManyControls);
}

void XamlIslandTests::WindowsXamlManagerOnDifferentThreadsStress()
{
    ClearFlags();

    VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

    auto run = [&](int id){
        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        for (int i=0; i<100;++i)
        {
            ClearFlag(id);
            LOG_OUTPUT(L"Thread %d iteration %d", id, i);

            WindowsXamlManager^ wxm = WindowsXamlManager::InitializeForCurrentThread();

            DispatcherQueueTimer^ dqTimer {dqc->DispatcherQueue->CreateTimer()};
            ::Windows::Foundation::TimeSpan timeSpan{};
            constexpr int milliseconds = 50;
            timeSpan.Duration = (int64)10000 * milliseconds;
            dqTimer->Interval = timeSpan;
            dqTimer->Tick += ref new ::Windows::Foundation::TypedEventHandler<
                DispatcherQueueTimer^,Platform::Object^>(
                    [id,&dqTimer,this](DispatcherQueueTimer^,Platform::Object^)
                    {
                        dqTimer->Stop();
                        SetFlagAndPokeHwnd(id, NULL /*hwnd*/);
                    });
            dqTimer->Start();

            PumpMessagesWhileWaitingForFlag(id);

            wxm = nullptr;
            DrainMessageQueue();
        }
        dqc->ShutdownQueue();
    };

    constexpr int threadCount = 7;
    std::array<wil::unique_handle, threadCount> handleArray;

    for (int i=0; i<threadCount; ++i)
    {
        handleArray[i] = RunOnNewThread([=](){ run(i+1); });
    }

    for (int i=0; i<threadCount; ++i)
    {
        WaitForSingleObjectWithTimeout(handleArray[i]);
    }
}

void XamlIslandTests::ApplicationLikeFileExplorerStress()
{
    ClearFlags();

    VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

    LOG_OUTPUT(L"Creating Application object...");
    auto app { ref new ApplicationLikeFileExplorer()};

    // We want to crash immediately when we hit a failure to keep the max amount of state.
    app->DebugSettings->FailFastOnErrors = true;

    auto run = [&](int id){
        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        for (int i=0; i<2;++i)
        {
            ClearFlag(id);

            WindowsXamlManager^ wxm = WindowsXamlManager::InitializeForCurrentThread();

            DispatcherQueueTimer^ dqTimer {dqc->DispatcherQueue->CreateTimer()};
            ::Windows::Foundation::TimeSpan timeSpan{};
            constexpr int milliseconds = 50;
            timeSpan.Duration = (int64)10000 * milliseconds;
            dqTimer->Interval = timeSpan;
            dqTimer->Tick += ref new ::Windows::Foundation::TypedEventHandler<
                DispatcherQueueTimer^,Platform::Object^>(
                    [id,&dqTimer,this](DispatcherQueueTimer^,Platform::Object^)
                    {
                        dqTimer->Stop();
                        SetFlagAndPokeHwnd(id, NULL /*hwnd*/);
                    });
            dqTimer->Start();

            PumpMessagesWhileWaitingForFlag(id);

            wxm = nullptr;
            DrainMessageQueue();
        }
        dqc->ShutdownQueue();
    };

    // I was hoping we could run this in a loop and "Reset" some things in the Application object on
    // each iteration, but I only seem to hit interesting failures on the first iteration.
    //for (int outer=0;outer<50;++outer)
    {
        //LOG_OUTPUT(L"Iteration %d", outer);

        constexpr int threadCount = 2;
        std::array<wil::unique_handle, threadCount> handleArray;

        for (int i=0; i<threadCount; ++i)
        {
            handleArray[i] = RunOnNewThread([=](){ run(i+1); });
        }

        for (int i=0; i<threadCount; ++i)
        {
            WaitForSingleObjectWithTimeout(handleArray[i]);
        }

        app->Reset();
    }
}

DWORD WINAPI TwoDesktopIslandsInSameWindow_ThreadProc(_In_ LPVOID lpParameter)
{
    XamlIslandTests* xamlIslandTests = reinterpret_cast<XamlIslandTests*>(lpParameter);

    HWND hwnd = xamlIslandTests->CreateHwnd();

    auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

    DesktopWindowXamlSource^ dwxs1 = CreateDesktopWindowXamlSource(hwnd, "Island 1 MUX button");
    DesktopWindowXamlSource^ dwxs2 = CreateDesktopWindowXamlSource(hwnd, "Island 2 MUX button");

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(0);

    LOG_OUTPUT(L"  > Cleaning up DWXS 1.");
    dwxs1 = nullptr;

    LOG_OUTPUT(L"  > Pumping messages for DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(1);

    LOG_OUTPUT(L"  > Cleaning up DWXS 2.");
    dwxs2 = nullptr;

    DrainMessageQueue();
    dqc->ShutdownQueue();

    return 0;
}

void XamlIslandTests::TwoDesktopIslandsInSameWindow()
{
    wil::unique_handle uiThread { CreateThread(nullptr, 0, TwoDesktopIslandsInSameWindow_ThreadProc, this /* lpParameter */, 0, nullptr)};

    LOG_OUTPUT(L"> Waiting 2 seconds for rendering...");
    Sleep(2000);
    HWND hwnd = GetHwnd();

    LOG_OUTPUT(L"> Clean up first island");
    SetFlagAndPokeHwnd(0, hwnd);

    LOG_OUTPUT(L"> Waiting 1 second for cleanup...");
    Sleep(1000);

    LOG_OUTPUT(L"> Clean up second island");
    SetFlagAndPokeHwnd(1, hwnd);

    LOG_OUTPUT(L"> Waiting for UI thread to exit...");
    WaitForSingleObjectWithTimeout(uiThread);

    LOG_OUTPUT(L"> No crash. Exiting test.");
}

DWORD WINAPI TwoXamlIslandsInSameWindow_ThreadProc(_In_ LPVOID lpParameter)
{
    XamlIslandTests *xamlIslandTests = reinterpret_cast<XamlIslandTests *>(lpParameter);

    HWND hwnd = xamlIslandTests->CreateHwnd();
    mu::WindowId windowId;
    VERIFY_SUCCEEDED(GetWindowIdFromWindow(hwnd, (::ABI::Microsoft::UI::WindowId *)&windowId));

    auto dqc{DispatcherQueueController::CreateOnCurrentThread()};

    XamlIsland ^ xi1 = CreateXamlIsland("Island 1 MUX button");
    XamlIsland ^ xi2 = CreateXamlIsland("Island 2 MUX button");

    auto island1 = xi1->ContentIsland;
    auto island2 = xi2->ContentIsland;

    auto dispatcherQueue = island1->DispatcherQueue;

    auto dcsb1 = DesktopChildSiteBridge::CreateWithDispatcherQueue(dispatcherQueue, windowId);
    auto dcsb2 = DesktopChildSiteBridge::CreateWithDispatcherQueue(dispatcherQueue, windowId);

    dcsb1->Connect(island1);
    dcsb1->Show();

    dcsb2->Connect(island2);
    dcsb2->Show();

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(0);

    LOG_OUTPUT(L"  > Cleaning up XI1.");
    xi1 = nullptr;

    LOG_OUTPUT(L"  > Pumping messages for XI cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(1);

    LOG_OUTPUT(L"  > Cleaning up XI2.");
    xi2 = nullptr;

    DrainMessageQueue();
    dqc->ShutdownQueue();

    return 0;
}

void XamlIslandTests::TwoXamlIslandsInSameWindow()
{
    wil::unique_handle uiThread{CreateThread(nullptr, 0, TwoXamlIslandsInSameWindow_ThreadProc, this /* lpParameter */, 0, nullptr)};

    LOG_OUTPUT(L"> Waiting 2 seconds for rendering...");
    Sleep(2000);
    HWND hwnd = GetHwnd();

    LOG_OUTPUT(L"> Clean up first island");
    SetFlagAndPokeHwnd(0, hwnd);

    LOG_OUTPUT(L"> Waiting 1 second for cleanup...");
    Sleep(1000);

    LOG_OUTPUT(L"> Clean up second island");
    SetFlagAndPokeHwnd(1, hwnd);

    LOG_OUTPUT(L"> Waiting 1 second for cleanup...");
    Sleep(1000);

    LOG_OUTPUT(L"> Waiting for UI thread to exit...");
    WaitForSingleObjectWithTimeout(uiThread);

    LOG_OUTPUT(L"> No crash. Exiting test.");
}
void VerifyApplicationCurrentIsNull(const wchar_t* message)
{
    LOG_OUTPUT(message);
    Application^ currentApplication = Application::Current;
    VERIFY_IS_NULL(currentApplication);
}

void VerifyApplicationCurrentIsNotNull(const wchar_t* message)
{
    LOG_OUTPUT(message);
    Application^ currentApplication = Application::Current;
    VERIFY_IS_NOT_NULL(currentApplication);
}

void VerifyApplicationCurrentIsEqualTo(Application^ expected, const wchar_t* message)
{
    LOG_OUTPUT(message);
    Application^ currentApplication = Application::Current;
    VERIFY_IS_NOT_NULL(currentApplication);
    VERIFY_ARE_EQUAL(expected, currentApplication);
}

void VerifyApplicationCurrentIsNotEqualTo(Application^ expected, const wchar_t* message)
{
    LOG_OUTPUT(message);
    Application^ currentApplication = Application::Current;
    VERIFY_IS_NOT_NULL(currentApplication);
    VERIFY_ARE_NOT_EQUAL(expected, currentApplication);
}

// Template - copy for new "don't poison xaml" tests.
DWORD WINAPI ReinitializeXamlIslandOnUIThread_ThreadProc(_In_ LPVOID lpParameter)
{
    XamlIslandTests* xamlIslandTests = reinterpret_cast<XamlIslandTests*>(lpParameter);
    HWND hwnd = xamlIslandTests->CreateHwnd();

    // Application work before initializing Xaml

    LOG_OUTPUT(L"ui> Making DWXS.");
    DesktopWindowXamlSource^ dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button");

    // Application work after initializing Xaml

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(10);

    LOG_OUTPUT(L"ui> Cleaning up DWXS.");
    dwxs = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(20);

    // Application work after deinitializing Xaml, before reinitializing Xaml

    LOG_OUTPUT(L"  ui> Making second DWXS.");
    dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button 2");

    // Application work after reinitializing Xaml

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(30);

    LOG_OUTPUT(L"ui> Cleaning up second DWXS.");
    dwxs = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for second DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(40);

    // Application work after deinitializing Xaml a second time

    return 0;
}

// Common test thread for "don't poison xaml" tests.
// The UI thread does different things but the test thread does the same thing - signal the UI thread to make an island, to tear it down, to make another one, to tear that one down, then to exit.
// Different tests should create the UI thread, then call into this.
void XamlIslandTests::ReinitializeXamlIslandOnUIThread_Common(wil::unique_handle& uiThread)
{
    LOG_OUTPUT(L"1> Waiting 2 seconds for island creation and rendering...");
    Sleep(2000);
    HWND hwnd = GetHwnd();

    LOG_OUTPUT(L"1> Signal to clean up first island.");
    SetFlagAndPokeHwnd(10, hwnd);

    LOG_OUTPUT(L"1> Waiting 2s for cleanup...");
    Sleep(2000);

    LOG_OUTPUT(L"1> Signal to make second island.");
    SetFlagAndPokeHwnd(20, hwnd);

    LOG_OUTPUT(L"1> Waiting 2s for creation and rendering...");
    Sleep(2000);

    LOG_OUTPUT(L"1> Signal to clean up second island.");
    SetFlagAndPokeHwnd(30, hwnd);

    LOG_OUTPUT(L"1> Waiting 2s for cleanup...");
    Sleep(2000);

    LOG_OUTPUT(L"1> Signal to exit UI thread.");
    SetFlagAndPokeHwnd(40, hwnd);

    LOG_OUTPUT(L"1> Waiting for UI thread to exit...");
    WaitForSingleObjectWithTimeout(uiThread);

    LOG_OUTPUT(L"1> No crash. Exiting test.");
}

struct TestParams
{
    XamlIslandTests* XamlIslandTests;
    xaml::ShutdownModel ShutdownModel;
};

DWORD WINAPI ReinitializeXamlIslandOnUIThread_DefaultApplication_NoReferenceToApplication_ThreadProc(_In_ LPVOID lpParameter)
{
    TestParams* tp = reinterpret_cast<TestParams*>(lpParameter);
    XamlIslandTests* xamlIslandTests = tp->XamlIslandTests;
    HWND hwnd = xamlIslandTests->CreateHwnd();

    // Application work before initializing Xaml
    VerifyApplicationCurrentIsNull(L"ui> Xaml not initialized - Application::Current should return null.");

    auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

    LOG_OUTPUT(L"ui> Making DWXS.");
    DesktopWindowXamlSource^ dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button");

    // Application work after initializing Xaml
    VerifyApplicationCurrentIsNotNull(L"ui> Xaml initialized - Application::Current should return something.");
    dynamic_cast<xaml::IFrameworkApplicationPrivate^>(Application::Current)->ShutdownModel = tp->ShutdownModel;

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(10);

    LOG_OUTPUT(L"ui> Cleaning up DWXS.");
    dwxs = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(20);

    if (tp->ShutdownModel == xaml::ShutdownModel::Version1)
    {
        // Application work after deinitializing Xaml, before reinitializing Xaml
        VerifyApplicationCurrentIsNull(L"ui> Xaml deinitialized - Application::Current should return null again.");
    }
    else
    {
        VerifyApplicationCurrentIsNotNull(L"ui> Xaml still alive - Application::Current should return something.");
    }

    LOG_OUTPUT(L"  ui> Making second DWXS.");
    dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button 2");

    // Application work after reinitializing Xaml
    VerifyApplicationCurrentIsNotNull(L"ui> Xaml reinitialized - Application::Current should return something.");
    dynamic_cast<xaml::IFrameworkApplicationPrivate^>(Application::Current)->ShutdownModel = tp->ShutdownModel;

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(30);

    LOG_OUTPUT(L"ui> Cleaning up second DWXS.");
    dwxs = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for second DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(40);
    dqc->ShutdownQueue();

    // Application work after deinitializing Xaml a second time
    VerifyApplicationCurrentIsNull(L"ui> Xaml deinitialized again - Application::Current should return null again.");

    return 0;
}

void XamlIslandTests::ReinitializeXamlIslandOnUIThread_DefaultApplication_NoReferenceToApplication()
{
    LOG_OUTPUT(L"1> Creating UI thread.");
    TestParams tp {this, xaml::ShutdownModel::Version2};
    wil::unique_handle uiThread {CreateThread(nullptr, 0, ReinitializeXamlIslandOnUIThread_DefaultApplication_NoReferenceToApplication_ThreadProc, &tp /* lpParameter */, 0, nullptr)};

    ReinitializeXamlIslandOnUIThread_Common(uiThread);
}

DWORD WINAPI ReinitializeXamlIslandOnUIThread_DefaultApplication_KeepApplicationAlive_ThreadProc(_In_ LPVOID lpParameter)
{
    TestParams* tp = reinterpret_cast<TestParams*>(lpParameter);
    XamlIslandTests* xamlIslandTests = tp->XamlIslandTests;
    HWND hwnd = xamlIslandTests->CreateHwnd();

    // Application work before initializing Xaml
    VerifyApplicationCurrentIsNull(L"ui> Xaml not initialized - Application::Current should return null.");

    auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

    LOG_OUTPUT(L"ui> Making DWXS.");
    DesktopWindowXamlSource^ dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button");

    // Application work after initializing Xaml
    Application^ referenceToApplication = Application::Current;
    auto shutdownModel = dynamic_cast<xaml::IFrameworkApplicationPrivate^>(Application::Current)->ShutdownModel;
    VerifyApplicationCurrentIsEqualTo(referenceToApplication, L"ui> Xaml initialized - Application::Current should return something.");

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(10);

    LOG_OUTPUT(L"ui> Cleaning up DWXS.");
    dwxs = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(20);

    if (shutdownModel == xaml::ShutdownModel::Version1)
    {
        // Application work after deinitializing Xaml, before reinitializing Xaml
        VerifyApplicationCurrentIsNull(L"ui> Xaml deinitialized but Application is kept alive by the app - Application::Current should still return null.");
    }
    else
    {
        VerifyApplicationCurrentIsNotNull(L"ui> Application is still alive because ShutdownModel is version 2.");
    }

    LOG_OUTPUT(L"  ui> Making second DWXS.");
    dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button 2");

    // Application work after reinitializing Xaml
    VerifyApplicationCurrentIsEqualTo(referenceToApplication, L"ui> Xaml reinitialized while Application is kept alive by the app - Application::Current should not have changed.");

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(30);

    LOG_OUTPUT(L"ui> Cleaning up second DWXS and Application.");
    dwxs = nullptr;
    referenceToApplication = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for second DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(40);
    dqc->ShutdownQueue();

    // Application work after deinitializing Xaml a second time
    VerifyApplicationCurrentIsNull(L"ui> Xaml deinitialized again and Application released - Application::Current should return null again.");

    return 0;
}

void XamlIslandTests::ReinitializeXamlIslandOnUIThread_DefaultApplication_KeepApplicationAlive()
{
    LOG_OUTPUT(L"1> Creating UI thread.");
    TestParams tp {this, xaml::ShutdownModel::Version2};
    wil::unique_handle uiThread {CreateThread(nullptr, 0, ReinitializeXamlIslandOnUIThread_DefaultApplication_KeepApplicationAlive_ThreadProc, &tp /* lpParameter */, 0, nullptr)};

    ReinitializeXamlIslandOnUIThread_Common(uiThread);
}


DWORD WINAPI ReinitializeXamlIslandOnUIThread_CustomApplication_NoReferenceToApplication_ThreadProc(_In_ LPVOID lpParameter)
{
    TestParams* tp = reinterpret_cast<TestParams*>(lpParameter);
    XamlIslandTests* xamlIslandTests = tp->XamlIslandTests;
    HWND hwnd = xamlIslandTests->CreateHwnd();

    auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

    // Application work before initializing Xaml
    LOG_OUTPUT(L"ui> Making a new custom XamlIslandTests_Application.");
    XamlIslandTests_Application^ customApplication = ref new XamlIslandTests_Application();
    dynamic_cast<xaml::IFrameworkApplicationPrivate^>(Application::Current)->ShutdownModel = tp->ShutdownModel;
    VERIFY_IS_NOT_NULL(customApplication);
    VerifyApplicationCurrentIsEqualTo(customApplication, L"ui> Xaml not initialized - Application::Current should return the custom XamlIslandTests_Application.");

    LOG_OUTPUT(L"ui> Making DWXS.");
    DesktopWindowXamlSource^ dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button");

    // Application work after initializing Xaml
    VerifyApplicationCurrentIsEqualTo(customApplication, L"ui> Xaml initialized - Application::Current should return the custom XamlIslandTests_Application. OnLaunch should be called once.");
    VERIFY_ARE_EQUAL(1, customApplication->GetOnLaunchedCallCount());

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(10);

    LOG_OUTPUT(L"ui> Cleaning up DWXS and custom XamlIslandTests_Application.");
    dwxs = nullptr;
    customApplication = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(20);

    if (tp->ShutdownModel == xaml::ShutdownModel::Version1)
    {
        // Application work after deinitializing Xaml, before reinitializing Xaml
        VerifyApplicationCurrentIsNull(L"ui> Xaml deinitialized - Application::Current should return null again.");

        LOG_OUTPUT(L"ui> Making a new custom XamlIslandTests_Application again.");
        customApplication = ref new XamlIslandTests_Application();
    }
    else
    {
        VerifyApplicationCurrentIsNotNull(L"ui> Application is still alive because ShutdownModel is version 2.");
        customApplication = safe_cast<XamlIslandTests_Application^>(Application::Current);
    }

    VERIFY_IS_NOT_NULL(customApplication);
    VerifyApplicationCurrentIsEqualTo(customApplication, L"ui> Xaml not reinitialized yet - Application::Current should return the custom XamlIslandTests_Application.");

    LOG_OUTPUT(L"  ui> Making second DWXS.");
    dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button 2");

    // Application work after reinitializing Xaml
    VerifyApplicationCurrentIsEqualTo(customApplication, L"ui> Xaml reinitialized - Application::Current should return the custom XamlIslandTests_Application. OnLaunch should be called once.");
    VERIFY_ARE_EQUAL(1, customApplication->GetOnLaunchedCallCount());

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(30);

    LOG_OUTPUT(L"ui> Cleaning up second DWXS and custom XamlIslandTests_Application.");
    dwxs = nullptr;
    customApplication = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for second DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(40);
    dqc->ShutdownQueue();

    // Application work after deinitializing Xaml a second time
    VerifyApplicationCurrentIsNull(L"ui> Xaml deinitialized again - Application::Current should return null again.");

    return 0;
}

void XamlIslandTests::ReinitializeXamlIslandOnUIThread_CustomApplication_NoReferenceToApplication_v1Shutdown()
{
    LOG_OUTPUT(L"1> Creating UI thread.");
    TestParams tp {this, xaml::ShutdownModel::Version1};
    wil::unique_handle uiThread {CreateThread(nullptr, 0, ReinitializeXamlIslandOnUIThread_CustomApplication_NoReferenceToApplication_ThreadProc, &tp /* lpParameter */, 0, nullptr)};

    ReinitializeXamlIslandOnUIThread_Common(uiThread);
}

void XamlIslandTests::ReinitializeXamlIslandOnUIThread_CustomApplication_NoReferenceToApplication()
{
    LOG_OUTPUT(L"1> Creating UI thread.");
    TestParams tp {this, xaml::ShutdownModel::Version2};
    wil::unique_handle uiThread {CreateThread(nullptr, 0, ReinitializeXamlIslandOnUIThread_CustomApplication_NoReferenceToApplication_ThreadProc, &tp /* lpParameter */, 0, nullptr)};

    ReinitializeXamlIslandOnUIThread_Common(uiThread);
}



DWORD WINAPI ReinitializeXamlIslandOnUIThread_CustomApplication_KeepApplicationAlive_ThreadProc(_In_ LPVOID lpParameter)
{
    TestParams* tp = reinterpret_cast<TestParams*>(lpParameter);
    XamlIslandTests* xamlIslandTests = tp->XamlIslandTests;
    HWND hwnd = xamlIslandTests->CreateHwnd();

    auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

    // Application work before initializing Xaml
    LOG_OUTPUT(L"ui> Making a new custom XamlIslandTests_Application.");
    XamlIslandTests_Application^ customApplication = ref new XamlIslandTests_Application();
    dynamic_cast<xaml::IFrameworkApplicationPrivate^>(Application::Current)->ShutdownModel = tp->ShutdownModel;
    VERIFY_IS_NOT_NULL(customApplication);
    VerifyApplicationCurrentIsEqualTo(customApplication, L"ui> Xaml not initialized - Application::Current should return the custom XamlIslandTests_Application.");

    LOG_OUTPUT(L"ui> Making DWXS.");
    DesktopWindowXamlSource^ dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button");

    // Application work after initializing Xaml
    VerifyApplicationCurrentIsEqualTo(customApplication, L"ui> Xaml initialized - Application::Current should return the custom XamlIslandTests_Application. OnLaunch should be called once.");
    VERIFY_ARE_EQUAL(1, customApplication->GetOnLaunchedCallCount());

    xamlIslandTests->PumpMessagesWhileWaitingForFlag(10);

    LOG_OUTPUT(L"ui> Cleaning up DWXS.");
    dwxs = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(20);

    if (tp->ShutdownModel == xaml::ShutdownModel::Version1)
    {
        // Application work after deinitializing Xaml, before reinitializing Xaml
        VerifyApplicationCurrentIsNull(L"ui> Xaml deinitialized but custom XamlIslandTests_Application is kept alive - Application::Current should still return null.");
    }
    else
    {
        VerifyApplicationCurrentIsNotNull(L"ui> Application is still alive because ShutdownModel is version 2.");
    }

    LOG_OUTPUT(L"  ui> Making second DWXS.");
    dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button 2");

    // Application work after reinitializing Xaml
    VerifyApplicationCurrentIsEqualTo(customApplication, L"ui> Xaml reinitialized - Application::Current should pick up the previous custom XamlIslandTests_Application.");
    LOG_OUTPUT(L"ui> The old custom XamlIslandTests_Application's OnLaunch should be called again.");

    if (tp->ShutdownModel == xaml::ShutdownModel::Version1)
    {
        VERIFY_ARE_EQUAL(2, customApplication->GetOnLaunchedCallCount());
    }
    else
    {
        VERIFY_ARE_EQUAL(1, customApplication->GetOnLaunchedCallCount());
    }


    xamlIslandTests->PumpMessagesWhileWaitingForFlag(30);

    LOG_OUTPUT(L"ui> Cleaning up second DWXS.");
    dwxs = nullptr;
    customApplication = nullptr;

    LOG_OUTPUT(L"  ui> Pumping messages for second DWXS cleanup.");
    xamlIslandTests->PumpMessagesWhileWaitingForFlag(40);
    dqc->ShutdownQueue();

    // Application work after deinitializing Xaml a second time
    VerifyApplicationCurrentIsNull(L"ui> Xaml deinitialized again - Application::Current should return null again.");

    return 0;
}

void XamlIslandTests::ReinitializeXamlIslandOnUIThread_CustomApplication_KeepApplicationAlive_v1Shutdown()
{
    LOG_OUTPUT(L"1> Creating UI thread.");
    TestParams tp {this, xaml::ShutdownModel::Version1};
    wil::unique_handle uiThread {CreateThread(nullptr, 0, ReinitializeXamlIslandOnUIThread_CustomApplication_KeepApplicationAlive_ThreadProc, &tp /* lpParameter */, 0, nullptr)};

    ReinitializeXamlIslandOnUIThread_Common(uiThread);
}

void XamlIslandTests::ReinitializeXamlIslandOnUIThread_CustomApplication_KeepApplicationAlive()
{
    LOG_OUTPUT(L"1> Creating UI thread.");
    TestParams tp {this, xaml::ShutdownModel::Version2};
    wil::unique_handle uiThread {CreateThread(nullptr, 0, ReinitializeXamlIslandOnUIThread_CustomApplication_KeepApplicationAlive_ThreadProc, &tp /* lpParameter */, 0, nullptr)};

    ReinitializeXamlIslandOnUIThread_Common(uiThread);
}


DWORD WINAPI MultipleApplicationObjects_ThreadProc(_In_ LPVOID lpParameter)
{
    XamlIslandTests* xamlIslandTests = reinterpret_cast<XamlIslandTests*>(lpParameter);
    HWND hwnd = xamlIslandTests->CreateHwnd();

    // Application work before initializing Xaml
    LOG_OUTPUT(L"ui> Making a new custom XamlIslandTests_Application.");
    XamlIslandTests_Application^ customApplication = ref new XamlIslandTests_Application();
    VERIFY_IS_NOT_NULL(customApplication);
    VerifyApplicationCurrentIsEqualTo(customApplication, L"ui> Xaml not initialized - Application::Current should return the custom XamlIslandTests_Application.");

    bool didApplicationCreationFail = false;
    try
    {
        //
        // This just crashes before it can throw an exception.
        //
        // The failure HR gets this far before the crash:
        //
        // 0:008> k
        //  # ChildEBP RetAddr
        // 00 0578fbb8 6e34ab17     Microsoft_UI_Xaml_Tests_External_Foundation_Hosting!Microsoft::UI::Xaml::IApplicationFactory::CreateInstance+0x7b
        // 01 0578fc0c 6e34b242     Microsoft_UI_Xaml_Tests_External_Foundation_Hosting!Microsoft::UI::Xaml::Application::Application+0xb7
        // 02 0578fc68 6e34cd8f     Microsoft_UI_Xaml_Tests_External_Foundation_Hosting!Microsoft::UI::Xaml::Tests::Foundation::Hosting::XamlIslandTests_Application::XamlIslandTests_Application+0x92 [G:\l-c\dxaml\test\native\external\foundation\hosting\XamlIslandTests.cpp @ 19]
        // 03 0578fd14 75897ba9     Microsoft_UI_Xaml_Tests_External_Foundation_Hosting!Microsoft::UI::Xaml::Tests::Foundation::Hosting::MultipleApplicationObjects_ThreadProc+0x16f [G:\l-c\dxaml\test\native\external\foundation\hosting\XamlIslandTests.cpp @ 683]
        // 04 0578fd24 77a4c12b     KERNEL32!BaseThreadInitThunk+0x19 [clientcore\base\win32\client\thread.c @ 77]
        // 05 0578fd7c 77a4c0ae     ntdll!__RtlUserThreadStart+0x2b [minkernel\ntdll\rtlstrt.c @ 1192]
        // 06 0578fd8c 00000000     ntdll!_RtlUserThreadStart+0x1b [minkernel\ntdll\rtlstrt.c @ 1073]
        //
        // The lesson here seems to be "don't throw from a ctor".
        //
        XamlIslandTests_Application^ customApplication2 = ref new XamlIslandTests_Application();
    }
    catch (Platform::Exception^)
    {
        didApplicationCreationFail = true;
    }

    VERIFY_IS_TRUE(didApplicationCreationFail);

    return 0;
}

void XamlIslandTests::MultipleApplicationObjects()
{
    LOG_OUTPUT(L"1> Creating UI thread.");
    wil::unique_handle uiThread { CreateThread(nullptr, 0, MultipleApplicationObjects_ThreadProc, this /* lpParameter */, 0, nullptr) };

    LOG_OUTPUT(L"1> Waiting for UI thread to exit...");
    WaitForSingleObjectWithTimeout(uiThread);

    LOG_OUTPUT(L"1> No crash. Exiting test.");
}

void XamlIslandTests::FailFastWhenXamlNotShutdown()
{
    auto uiThread = RunOnNewThread([]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        LOG_OUTPUT(L"Creating WindowsXamlManager...");
        WindowsXamlManager^ wxm = WindowsXamlManager::InitializeForCurrentThread();

        dqc->ShutdownQueue();
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::FailFastWhenMessagesNotPumpedAfterClosing()
{
    auto uiThread = RunOnNewThread([]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        LOG_OUTPUT(L"Creating WindowsXamlManager...");
        WindowsXamlManager^ wxm = WindowsXamlManager::InitializeForCurrentThread();

        DrainMessageQueue();

        LOG_OUTPUT(L"Closing WindowsXamlManager...");
        CloseObject(wxm);

        LOG_OUTPUT(L"Calling DispatcherQueueController::ShutdownQueue...");
        dqc->ShutdownQueue();
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::GetDispatcherQueueFromThreadpoolAfterCoreShutdown()
{
    // Verifies that reading Window.DispatcherQueue from a thread-pool worker, on a closed Window that has outlived its
    // thread's XAML core, returns the window's (now shut down) DispatcherQueue without touching the deleted core.

    // Keep an Application alive on the test thread so Microsoft.UI.Xaml.dll stays loaded after the UI thread exits.
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    wrl::ComPtr<ABI::Microsoft::UI::Xaml::IWindow> survivingWindow;
    DispatcherQueue^ uiThreadQueue; // The Window holds its queue weakly; keep it alive for the final check.
    const auto identityOf = [](Platform::Object^ object) { return reinterpret_cast<uintptr_t>(CastHatTo<IUnknown>(object).Get()); };

    // On a UI thread, show and close a Window while keeping a reference to it, then shut down that thread's
    // DispatcherQueue, which deletes its XAML core.
    auto uiThread = RunOnNewThread([&]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));
        {
            auto dqc { DispatcherQueueController::CreateOnCurrentThread() };
            WindowsXamlManager^ wxm = WindowsXamlManager::InitializeForCurrentThread();
            uiThreadQueue = dqc->DispatcherQueue;

            Window^ window = ref new Window();
            CopyObjectTo(window, survivingWindow.ReleaseAndGetAddressOf());
            VERIFY_IS_NOT_NULL(window->DispatcherQueue);
            VERIFY_ARE_EQUAL(identityOf(uiThreadQueue), identityOf(window->DispatcherQueue));

            bool closedRaised = false;
            window->Closed += ref new ::Windows::Foundation::TypedEventHandler<Platform::Object^, WindowEventArgs^>(
                [&closedRaised](Platform::Object^, WindowEventArgs^) { closedRaised = true; });

            window->Activate();
            DrainMessageQueue();

            LOG_OUTPUT(L"Closing the Window while keeping a reference to it.");
            window->Close();
            DrainMessageQueue();
            VERIFY_IS_TRUE(closedRaised);
            VERIFY_IS_NOT_NULL(window->DispatcherQueue);
            VERIFY_ARE_EQUAL(identityOf(uiThreadQueue), identityOf(window->DispatcherQueue));
            window = nullptr;

            LOG_OUTPUT(L"Shutting down the UI thread's DispatcherQueue, which deletes its XAML core.");
            dqc->ShutdownQueue();

            // WindowsXamlManager is cleared only after the core is deinitialized, so this confirms the core is gone.
            VERIFY_IS_NULL(WindowsXamlManager::GetForCurrentThread());
        }
        ::RoUninitialize();
    });
    WaitForSingleObjectWithTimeout(uiThread);

    VERIFY_IS_NOT_NULL(survivingWindow.Get());

    struct WorkerContext
    {
        ABI::Microsoft::UI::Xaml::IWindow* window;
        HRESULT roInitializeHr = E_UNEXPECTED;
        HRESULT hr = E_UNEXPECTED;
        wrl::ComPtr<ABI::Microsoft::UI::Dispatching::IDispatcherQueue> queue;
    } context { survivingWindow.Get() };

    LOG_OUTPUT(L"Reading Window.DispatcherQueue from an MTA thread-pool worker after core shutdown.");
    PTP_WORK work = ::CreateThreadpoolWork(
        [](PTP_CALLBACK_INSTANCE, void* pv, PTP_WORK) {
            auto* ctx = static_cast<WorkerContext*>(pv);
            ctx->roInitializeHr = ::RoInitialize(RO_INIT_MULTITHREADED);
            if (SUCCEEDED(ctx->roInitializeHr))
            {
                ctx->hr = ctx->window->get_DispatcherQueue(ctx->queue.ReleaseAndGetAddressOf());
                ::RoUninitialize();
            }
        },
        &context,
        nullptr);
    VERIFY_IS_NOT_NULL(work);
    ::SubmitThreadpoolWork(work);
    ::WaitForThreadpoolWorkCallbacks(work, FALSE);
    ::CloseThreadpoolWork(work);
    VERIFY_SUCCEEDED(context.roInitializeHr);

    // The getter returns the window's own DispatcherQueue, which has shut down and so rejects new work.
    LOG_OUTPUT(L"Window.DispatcherQueue returned hr=0x%08x without crashing.", context.hr);
    VERIFY_SUCCEEDED(context.hr);
    VERIFY_IS_NOT_NULL(context.queue.Get());

    DispatcherQueue^ queue = safe_cast<DispatcherQueue^>(ToObject(context.queue.Get()));
    VERIFY_ARE_EQUAL(identityOf(uiThreadQueue), identityOf(queue));
    VERIFY_IS_FALSE(queue->TryEnqueue(ref new DispatcherQueueHandler([]() {})));
}


void XamlIslandTests::IslandWithMuxcDoesntPoisonThread()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread(RO_INIT_MULTITHREADED);

    auto uiThread = RunOnNewThread([this]() {
        ScopedRoInitialize uiRoInit(RO_INIT_MULTITHREADED);

        HWND hwnd1 = this->CreateHwnd(1);

        for (int i=0; i<3; ++i)
        {
            LOG_OUTPUT(L"> Creating DispatcherQueue (iteration %d).", i);
            auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

            LOG_OUTPUT(L"Create 3 distinct instances of DesktopWindowXamlSource in the same Window on the same thread.");
            for (int j=0; j<3; ++j)
            {
                LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource (iteration %d.%d).", i, j);
                auto dwxs = CreateDesktopWindowXamlSource(hwnd1, L"Button number 1", IslandSceneKind::WithNumberBox);

                DrainMessageQueue();
                ClearFlag(j);

                DispatcherQueueTimer^ dqTimer {dqc->DispatcherQueue->CreateTimer()};
                ::Windows::Foundation::TimeSpan timeSpan{};
                timeSpan.Duration = (int64)10000 * 100; // 100ms
                dqTimer->Interval = timeSpan;
                dqTimer->Tick += ref new ::Windows::Foundation::TypedEventHandler<
                    DispatcherQueueTimer^,Platform::Object^>(
                        [hwnd1,j,this](DispatcherQueueTimer^ sender,Platform::Object^)
                        {
                            sender->Stop();
                            LOG_OUTPUT(L"  > Tick event fired.");
                            SetFlagAndPokeHwnd(j, hwnd1);
                        });
                dqTimer->Start();

                LOG_OUTPUT(L"  > Waiting for DispatcherQueueTimer.Tick to fire.");
                PumpMessagesWhileWaitingForFlag(j);

                LOG_OUTPUT(L"  > Closing DesktopWindowXamlSource.");
                CloseObject(dwxs);
                DrainMessageQueue();
            }

            LOG_OUTPUT(L"Calling DispatcherQueueController::ShutdownQueue.");
            dqc->ShutdownQueue();
        }
    });

    WaitForSingleObjectWithTimeout(uiThread);

    LOG_OUTPUT(L"Shutdown outer DispatcherQueue.");
    testHelper.Close();
    DrainMessageQueue();
}

void XamlIslandTests::IslandsWithSuddenShutdown()
{
    ClearFlags();
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    bool buttonUnloaded{false};

    auto uiThread = RunOnNewThread([&]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        std::array<bool,2> buttonUnloadedFired = {false, false};
        std::array<DesktopWindowXamlSource^,2> desktopWindowXamlSources;
        std::array<HWND,2> hwnds {NULL,NULL};

        for (int i=0; i<2; ++i)
        {
            hwnds[i] = this->CreateHwnd(i);

            LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource.");
            auto dwxs = CreateDesktopWindowXamlSource(hwnds[i], L"Button", IslandSceneKind::WithNumberBox);
            desktopWindowXamlSources[i] = dwxs;

            Button^ b = ref new Button();
            b->Unloaded += ref new RoutedEventHandler([i,&buttonUnloadedFired](Platform::Object^, RoutedEventArgs^) {
                LOG_OUTPUT(L"    > Button %d unloaded.", i);
                buttonUnloadedFired[i] = true;
            });
            safe_cast<StackPanel^>(dwxs->Content)->Children->Append(b);
        }

        bool tickEventFired {false};
        DispatcherQueueTimer^ dqTimer {dqc->DispatcherQueue->CreateTimer()};
        ::Windows::Foundation::TimeSpan timeSpan{};
        timeSpan.Duration = (int64)10000 * 100; // 100ms
        dqTimer->Interval = timeSpan;
        dqTimer->Tick += ref new ::Windows::Foundation::TypedEventHandler<
            DispatcherQueueTimer^,Platform::Object^>(
                [&](DispatcherQueueTimer^,Platform::Object^)
                {
                    dqTimer->Stop();
                    LOG_OUTPUT(L"  > Tick event fired.");
                    SetFlagAndPokeHwnd(1, hwnds[0]);
                });
        dqTimer->Start();

        LOG_OUTPUT(L"  > Waiting for DispatcherQueueTimer.Tick to fire.");
        PumpMessagesWhileWaitingForFlag(1);


        VERIFY_IS_FALSE(buttonUnloadedFired[0]);
        VERIFY_IS_FALSE(buttonUnloadedFired[1]);

        LOG_OUTPUT(L"Calling DispatcherQueueController::ShutdownQueue.");
        dqc->ShutdownQueue();

        VERIFY_IS_TRUE(buttonUnloadedFired[0]);
        VERIFY_IS_TRUE(buttonUnloadedFired[1]);
    });

    WaitForSingleObjectWithTimeout(uiThread);

    LOG_OUTPUT(L"Shutdown outer DispatcherQueue.");
    testHelper.Close();
}

void XamlIslandTests::ShutdownWithLeakDetection()
{
    // This isolated test calls PerformProcessWideLeakDetection (which simulates DLL detach and deletes
    // FrameworkApplication's static lock), so keep the Application uncached and clean up MUXC before detach.
    ScopedRoInitialize roInit(RO_INIT_MULTITHREADED);
    auto testThreadDqc = DispatcherQueueController::CreateOnCurrentThread();
    auto app = ref new XamlIslandTests_ApplicationWithMuxc();
    auto testThreadWxm = WindowsXamlManager::InitializeForCurrentThread();

    HWND hwnd1 {NULL};
    DispatcherQueueController^ dqc;
    DispatcherQueue^ dq;
    WindowsXamlManager^ wxm;
    DesktopWindowXamlSource^ dwxs;
    Event uiThreadReady;

    auto uiThread = RunOnNewThread([&]()
    {
        ScopedRoInitialize uiRoInit(RO_INIT_MULTITHREADED);

        hwnd1 = this->CreateHwnd(1);

        dqc = DispatcherQueueController::CreateOnCurrentThread();
        dq = dqc->DispatcherQueue;
        uiThreadReady.Set();

        wxm = WindowsXamlManager::InitializeForCurrentThread();

        dqc->DispatcherQueue->RunEventLoop();

        LOG_OUTPUT(L"  > Exiting UI Thread.");
    });
    uiThreadReady.WaitForDefault();

    RunOnDispatcherThread(dq, true, [&]()
    {
        LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource.");

        // Note setting useMuxc to "true" here triggers a leak for an AutomationProperty on NumberBox
        dwxs = CreateDesktopWindowXamlSource(hwnd1, L"Button number 1", IslandSceneKind::WithButton);

        // uncomment lines to test leak detection:
        //auto leakyButton = ref new Button();
        //reinterpret_cast<IInspectable*>(safe_cast<Platform::Object^>(leakyButton))->AddRef();
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    RunOnDispatcherThread(dq, true, [&]()
    {
        LOG_OUTPUT(L"Closing up objects on test thread.");
        CloseObject(dwxs);
        dwxs = nullptr;

        // TODO: We shouldn't need to do this, but we leak if we don't.
        // TODO: Fix XAML Resources per-thread leak for islands apps
        Application::Current->Resources = nullptr;
    });

    RunOnDispatcherThread(dq, true, [&]()
    {
        LOG_OUTPUT(L"Calling DispatcherQueueController::ShutdownQueue.");
        dqc->ShutdownQueue();
        wxm = nullptr;
    });

    // TODO: We shouldn't need to do this, but we leak if we don't.
    // TODO: Fix XAML Resources per-thread leak for islands apps
    Application::Current->Resources = nullptr;

    testThreadDqc->ShutdownQueue();
    testThreadWxm = nullptr;
    app->CleanupForLeakDetection();
    app = nullptr;
    testThreadDqc = nullptr;

    Microsoft::UI::Xaml::DxamlCoreTestHooks::PerformProcessWideLeakDetection(20 /*max stacks to show*/);

    LOG_OUTPUT(L"Sending WM_QUIT to make UI thread exit.");
    ::DestroyWindow(hwnd1);
    ::PostMessage(hwnd1, WM_QUIT, 0, 0);
    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::ShowTeachingTipWhileIslandClosing()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    DesktopWindowXamlSource^ dwxs;
    Microsoft::UI::Xaml::Controls::TeachingTip^ teachingTip;

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource.");

        // Note setting useMuxc to "true" here triggers a leak for an AutomationProperty on NumberBox
        dwxs = CreateDesktopWindowXamlSource(testHelper.m_topLevelHwnd, L"Button number 1", IslandSceneKind::WithNumberBox);

        StackPanel^ sp = safe_cast<StackPanel^>(dwxs->Content);

        teachingTip = ref new Microsoft::UI::Xaml::Controls::TeachingTip();
        teachingTip->Title = L"My Teaching Tip";
        teachingTip->Target = sp;
        sp->Children->Append(teachingTip);
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    XamlRoot^ xamlRoot = nullptr;
    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"Open the TeachingTip.");
        teachingTip->IsOpen = true;

        // There's some strange behavior of the XamlRoot property here.  We need to hold on to a reference to the
        // XamlRoot to reproduce the bug we're hitting in the wild.  If we don't hold a reference, then when MUXC
        // queries TeachingTip.XamlRoot after the DesktopWindowXamlSource is closed, it the XamlRoot is null; if we _do_
        // hold a reference, then it returns the XamlRoot. This is because each element has a weak-ref pointer to the
        // VisualTree that contains it.  When the DesktopWindowXamlSource is closed, and if the app isn't holding any
        // references to the VisualTree, all the strong refs to the VisualTree are gone so it gets deleted. By holding a
        // reference to the XamlRoot, we keep a strong ref alive on the VisualTree.
        xamlRoot = dwxs->Content->XamlRoot;

        LOG_OUTPUT(L"Closing DesktopWindowXamlSource just after teachingTip is opened.");
        CloseObject(dwxs);
        dwxs = nullptr;

        LOG_OUTPUT(L"Ensure XamlRoot returns default values when DesktopWindowXamlSource is no longer live.");
        auto size = xamlRoot->Size;
        VERIFY_ARE_EQUAL(0.0f, size.Width);
        VERIFY_ARE_EQUAL(0.0f, size.Height);
        VERIFY_IS_FALSE(xamlRoot->IsHostVisible);
        VERIFY_IS_NULL(xamlRoot->Content);
    });

    ::Sleep(100);
}

// Regression test for bug 56349293 (Watson FailureHash 1ff4e5f0-fbf9-e1d3-0322-cffe35ae64af):
// setting Content on a DesktopWindowXamlSource after it has been closed must not crash.
// Before the fix, the call forwarded into the already-disposed core CXamlIslandRoot (whose
// m_contentRoot is null) and access-violated in VisualTree::SetPublicRootVisual. After the fix,
// clearing Content (= nullptr) is a benign no-op, and setting non-null Content fails cleanly with
// E_UNEXPECTED. Run against an unfixed build this test crashes (AV); against a fixed build it passes.
void XamlIslandTests::SetContentAfterCloseDoesNotCrash()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    DesktopWindowXamlSource^ dwxs;

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource.");
        dwxs = CreateDesktopWindowXamlSource(testHelper.m_topLevelHwnd, L"Button number 1");

        // Create a spare element up front, while the source is still open, so the post-Close
        // assignment below is the only thing under test.
        Button^ lateContent = ref new Button();

        LOG_OUTPUT(L"  > Closing DesktopWindowXamlSource.");
        CloseObject(dwxs);

        // (1) Clearing Content after Close() is a benign, idempotent no-op -- apps commonly set
        //     Content = null during their own teardown. This must neither throw nor crash.
        LOG_OUTPUT(L"  > Setting Content = nullptr after Close (expected: no-op, no crash).");
        bool clearContentThrew = false;
        try
        {
            dwxs->Content = nullptr;
        }
        catch (Platform::Exception^)
        {
            clearContentThrew = true;
        }
        VERIFY_IS_FALSE(clearContentThrew, L"Clearing Content after Close should be a no-op, not throw.");

        // (2) Setting non-null Content after Close() is invalid (there is no re-open API). It must
        //     fail cleanly with E_UNEXPECTED instead of access-violating.
        LOG_OUTPUT(L"  > Setting non-null Content after Close (expected: E_UNEXPECTED).");
        HRESULT setContentResult = S_OK;
        try
        {
            dwxs->Content = lateContent;
        }
        catch (Platform::COMException^ e)
        {
            setContentResult = e->HResult;
            LOG_OUTPUT(L"    Content setter threw hr=0x%08x.", setContentResult);
        }
        VERIFY_ARE_EQUAL(E_UNEXPECTED, setContentResult);

        dwxs = nullptr;
    });

    ::Sleep(100);
}

ref class CustomBackdrop_TrackOnConnected : public SystemBackdrop
{
public:
    void OnTargetConnected(ICompositionSupportsSystemBackdrop^ connectedTarget, XamlRoot^ xamlRoot) override
    {
        LOG_OUTPUT(L"    > SystemBackdrop::OnTargetConnected called.");
        m_connectedCount++;
        m_previousConnectedTarget = connectedTarget;
        m_previousConnectedXamlRoot = xamlRoot;
    }

    void OnTargetDisconnected(ICompositionSupportsSystemBackdrop^ disconnectedTarget) override
    {
        LOG_OUTPUT(L"    > SystemBackdrop::OnTargetDisconnected called.");
        m_disconnectedCount++;
        m_previousDisconnectedTarget = disconnectedTarget;
    }

    int GetConnectedCount() { return m_connectedCount; }
    ICompositionSupportsSystemBackdrop^ GetPreviousConnectedTarget() { return m_previousConnectedTarget; }
    XamlRoot^ GetPreviousConnectedXamlRoot() { return m_previousConnectedXamlRoot; }

    int GetDisconnectedCount() { return m_disconnectedCount; }
    ICompositionSupportsSystemBackdrop^ GetPreviousDisconnectedTarget() { return m_previousDisconnectedTarget; }

private:
    int m_connectedCount {0};
    ICompositionSupportsSystemBackdrop^ m_previousConnectedTarget;
    XamlRoot^ m_previousConnectedXamlRoot;

    int m_disconnectedCount {0};
    ICompositionSupportsSystemBackdrop^ m_previousDisconnectedTarget;
};

void XamlIslandTests::IslandSystemBackdrop()
{
    ScopedRoInitialize roInit(RO_INIT_MULTITHREADED);

    auto uiThread = RunOnNewThread([this]() {
        ScopedRoInitialize uiRoInit(RO_INIT_MULTITHREADED);

        HWND hwnd = CreateHwnd(1);
        mu::WindowId windowId;
        VERIFY_SUCCEEDED(GetWindowIdFromWindow(hwnd, (::ABI::Microsoft::UI::WindowId *)&windowId));

        auto dqc {DispatcherQueueController::CreateOnCurrentThread()};

        auto xi = CreateXamlIsland("Xaml Island Button");
        auto island = xi->ContentIsland;
        auto dispatcherQueue = island->DispatcherQueue;

        auto dcsb = DesktopChildSiteBridge::CreateWithDispatcherQueue(dispatcherQueue, windowId);

        dcsb->Connect(island);
        dcsb->Show();

        CustomBackdrop_TrackOnConnected^ customBackdrop = ref new CustomBackdrop_TrackOnConnected();

        ICompositionSupportsSystemBackdrop^ xiICSSB = dynamic_cast<ICompositionSupportsSystemBackdrop^>(xi);

        LOG_OUTPUT(L"  > Attaching SystemBackdrop. This should call OnTargetConnected.");
        xi->SystemBackdrop = customBackdrop;
        VERIFY_ARE_EQUAL(1, customBackdrop->GetConnectedCount());
        VERIFY_ARE_EQUAL(xiICSSB, customBackdrop->GetPreviousConnectedTarget());
        VERIFY_ARE_EQUAL(0, customBackdrop->GetDisconnectedCount());

        LOG_OUTPUT(L"  > Setting the same SystemBackdrop. This shouldn't call OnTargetConnected again.");
        xi->SystemBackdrop = customBackdrop;
        VERIFY_ARE_EQUAL(1, customBackdrop->GetConnectedCount());
        VERIFY_ARE_EQUAL(xiICSSB, customBackdrop->GetPreviousConnectedTarget());
        VERIFY_ARE_EQUAL(0, customBackdrop->GetDisconnectedCount());

        LOG_OUTPUT(L"  > Detaching SystemBackdrop. This should call OnTargetDisconnected.");
        xi->SystemBackdrop = nullptr;
        VERIFY_ARE_EQUAL(1, customBackdrop->GetConnectedCount());
        VERIFY_ARE_EQUAL(1, customBackdrop->GetDisconnectedCount());
        VERIFY_ARE_EQUAL(xiICSSB, customBackdrop->GetPreviousDisconnectedTarget());

        LOG_OUTPUT(L"  > Cleaning up XI.");

        dqc->ShutdownQueue();

        return 0;
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::IslandSystemBackdropBeforeContent()
{
    ScopedRoInitialize roInit(RO_INIT_MULTITHREADED);

    auto uiThread = RunOnNewThread([]()
    {
        ScopedRoInitialize uiRoInit(RO_INIT_MULTITHREADED);
        auto dqc = DispatcherQueueController::CreateOnCurrentThread();
        auto xi = ref new XamlIsland();
        auto customBackdrop = ref new CustomBackdrop_TrackOnConnected();
        auto target = safe_cast<ICompositionSupportsSystemBackdrop^>(xi);

        VERIFY_IS_NULL(xi->Content);
        LOG_OUTPUT(L"  > Setting SystemBackdrop before island content.");
        xi->SystemBackdrop = customBackdrop;

        VERIFY_IS_NULL(xi->Content);
        VERIFY_ARE_EQUAL(1, customBackdrop->GetConnectedCount());
        VERIFY_ARE_EQUAL(target, customBackdrop->GetPreviousConnectedTarget());
        VERIFY_IS_NOT_NULL(customBackdrop->GetPreviousConnectedXamlRoot());
        VERIFY_ARE_EQUAL(0, customBackdrop->GetDisconnectedCount());

        LOG_OUTPUT(L"  > Setting island content after SystemBackdrop.");
        xi->Content = ref new Grid();
        VERIFY_ARE_EQUAL(customBackdrop->GetPreviousConnectedXamlRoot(), xi->Content->XamlRoot);
        VERIFY_ARE_EQUAL(1, customBackdrop->GetConnectedCount());
        VERIFY_ARE_EQUAL(0, customBackdrop->GetDisconnectedCount());

        xi->SystemBackdrop = nullptr;
        VERIFY_ARE_EQUAL(1, customBackdrop->GetDisconnectedCount());
        VERIFY_ARE_EQUAL(target, customBackdrop->GetPreviousDisconnectedTarget());

        dqc->ShutdownQueue();
        return 0;
    });

    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::PointerInput()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    Popup^ windowedPopup;

    Button^ button;
    wf::EventRegistrationToken buttonClickToken = {};
    Event buttonClickEvent;

    Button^ button2;
    wf::EventRegistrationToken button2ClickToken = {};
    Event button2ClickEvent;

    auto ih = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    RunOnIslandUIThread(ih, [&]()
    {
        StackPanel^ stackPanel = CreateControlSubtree("MUX button");

        safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource)->Content = stackPanel;

        button = safe_cast<Button^>(stackPanel->Children->GetAt(0));

        buttonClickToken = button->Click +=
            ref new RoutedEventHandler([&] (Platform::Object^, RoutedEventArgs^) {
                buttonClickEvent.Set();
            });

        button2 = ref new Button();
        button2->Width = 100;
        button2->Height = 50;
        button2->Content = "Button in popup";
        button2->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0, 0, 0xff));
        button2->HorizontalAlignment = HorizontalAlignment::Center;

        button2ClickToken = button2->Click +=
            ref new RoutedEventHandler([&] (Platform::Object^, RoutedEventArgs^) {
                button2ClickEvent.Set();
            });

        Grid^ grid = ref new Grid();
        grid->Width = 200;
        grid->Height = 200;
        grid->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0, 0));
        grid->Children->Append(button2);

        windowedPopup = ref new Popup();
        windowedPopup->ShouldConstrainToRootBounds = false;
        windowedPopup->HorizontalOffset = 400;
        windowedPopup->VerticalOffset = 300;
        windowedPopup->Child = grid;
        stackPanel->Children->Append(windowedPopup);
        windowedPopup->IsOpen = true;
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    LOG_OUTPUT(L"> Clicking button in island.");
    ih->LeftMouseClick(button);
    buttonClickEvent.WaitForDefault();

    LOG_OUTPUT(L"> Clicking button in windowed popup.");
    ih->LeftMouseClick(button2);
    button2ClickEvent.WaitForDefault();

    ::Sleep(100);

    RunOnIslandUIThread(ih, [&]()
    {
        button->Click -= buttonClickToken;
        button2->Click -= button2ClickToken;
    });
}

void XamlIslandTests::LoadedImageSurface_DecodeOnShutdownCrash()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    HWND hwnd { nullptr };
    DispatcherQueueController^ dqc;
    DispatcherQueue^ dq;
    WindowsXamlManager^ wxm;
    DesktopWindowXamlSource^ dwxs;
    Event uiThreadReady;

    auto uiThreadHandle = RunOnNewThread([&]()
    {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

        LOG_OUTPUT(L"> Setting PerMonV2...");
        ::SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

        hwnd = this->CreateHwnd(1);

        dqc = DispatcherQueueController::CreateOnCurrentThread();
        dq = dqc->DispatcherQueue;
        uiThreadReady.Set();

        wxm = WindowsXamlManager::InitializeForCurrentThread();

        // Note: This call lets DispatcherQueue run the message pump and turns this UI thread into a "live app" that
        // responds to input and messages. It exits when we receive the WM_QUIT message posted at the end of the test.
        dqc->DispatcherQueue->RunEventLoop();

        LOG_OUTPUT(L"  > Exiting UI Thread.");
    });
    uiThreadReady.WaitForDefault();

    RunOnDispatcherThread(dq, true, [&]()
    {
        LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource.");
        dwxs = CreateDesktopWindowXamlSource(hwnd, "MUX button");
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    auto ih = IslandHelper::CreateWithExistingIsland(dqc->DispatcherQueue);

    // Use a test hook to stop all image decode activity. We'll set up a timing where we're decoding a
    // LoadedImageSurface as Xaml shuts down.
    ih->ThrottleImageTaskDispatcher(true, 0);

    LoadedImageSurface^ lis;
    RunOnDispatcherThread(dq, true, [&]()
    {
        LOG_OUTPUT(L"  > Creating LoadedImageSurface.");

        // Use a local resource - those give instant download responses
        auto uri = ref new Uri(L"ms-resource:///Files/Microsoft.UI.Xaml/Assets/NoiseAsset_256X256_PNG.png");
        lis = LoadedImageSurface::StartLoadFromUri(uri);
    });

    ::Sleep(100);

    RunOnDispatcherThread(dq, true, [&]()
    {
        LOG_OUTPUT(L"> Shutting down island while allowing decode. Don't crash.");

        LOG_OUTPUT(L"> Nulling out island.");
        dwxs = nullptr;
        LOG_OUTPUT(L"> Nulling out WindowsXamlManager.");
        wxm = nullptr;
        LOG_OUTPUT(L"> Resuming image task dispatcher.");
        ih->ThrottleImageTaskDispatcher(false, 0);
    });

    ::Sleep(100);

    RunOnDispatcherThread(dq, true, [&]()
    {
        LOG_OUTPUT(L"Calling DispatcherQueueController::ShutdownQueue.");
        dqc->ShutdownQueue();
    });

    LOG_OUTPUT(L"Shutdown outer DispatcherQueue.");
    testHelper.Close();

    LOG_OUTPUT(L"Sending WM_QUIT to make UI thread exit.");
    ::DestroyWindow(hwnd);
    ::PostMessage(hwnd, WM_QUIT, 0, 0);
    WaitForSingleObjectWithTimeout(uiThreadHandle);
}

void XamlIslandTests::ToggleAccessKeyDisplayModeOnMultipleIslands()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    DesktopWindowXamlSource^ dwxs1;
    DesktopWindowXamlSource^ dwxs2;

    wf::EventRegistrationToken isDisplayModeEnabledChangedEventToken {};
    int isDisplayModeEnabledChangedCounter {0};

    testHelper.RunOnIslandUIThread([&]()
    {
        isDisplayModeEnabledChangedEventToken = Microsoft::UI::Xaml::Input::AccessKeyManager::IsDisplayModeEnabledChanged +=
            ref new TypedEventHandler<Platform::Object^, Platform::Object^>([&isDisplayModeEnabledChangedCounter](const auto&, const auto&) {
            ++isDisplayModeEnabledChangedCounter;
        });

        LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource dwxs1.");
        dwxs1 = CreateDesktopWindowXamlSource(testHelper.m_topLevelHwnd, "MUX button");

        LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource dwxs2.");
        dwxs2 = CreateDesktopWindowXamlSource(testHelper.m_topLevelHwnd, "MUX button");
    });

    DrainMessageQueue(); // If we get WaitForIdle working, do that instead.

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"Ensure IsDisplayModeEnabled is true if any XamlRoot on the thread is in AccessKey Display Mode.");
        VERIFY_IS_FALSE(xaml::Input::AccessKeyManager::IsDisplayModeEnabled);
        VERIFY_ARE_EQUAL(0, isDisplayModeEnabledChangedCounter);

        xaml::Input::AccessKeyManager::EnterDisplayMode(dwxs1->Content->XamlRoot);
        VERIFY_IS_TRUE(xaml::Input::AccessKeyManager::IsDisplayModeEnabled);
        VERIFY_ARE_EQUAL(1, isDisplayModeEnabledChangedCounter);

        xaml::Input::AccessKeyManager::EnterDisplayMode(dwxs2->Content->XamlRoot);
        VERIFY_IS_TRUE(xaml::Input::AccessKeyManager::IsDisplayModeEnabled);
        VERIFY_ARE_EQUAL(1, isDisplayModeEnabledChangedCounter);

        xaml::Input::AccessKeyManager::ExitDisplayMode();
        VERIFY_IS_FALSE(xaml::Input::AccessKeyManager::IsDisplayModeEnabled);
        VERIFY_ARE_EQUAL(2, isDisplayModeEnabledChangedCounter);

        xaml::Input::AccessKeyManager::IsDisplayModeEnabledChanged -= isDisplayModeEnabledChangedEventToken;
    });
}

void XamlIslandTests::FindXamlRootTopLevelWindow()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    DesktopWindowXamlSource^ dwxs1;
    HWND intermediateHwnd {NULL};

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating child HWND.");
        intermediateHwnd = CreateHwnd(2, testHelper.m_topLevelHwnd);

        LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource dwxs1 in intermediateHwnd.");
        dwxs1 = CreateDesktopWindowXamlSource(intermediateHwnd, "MUX button");
    });

    ::Sleep(500);

    testHelper.RunOnIslandUIThread([&]()
    {
        Panel^ rootPanel = safe_cast<Panel^>(dwxs1->Content);
        Button^ button = safe_cast<Button^>(rootPanel->Children->GetAt(0));
        Microsoft::UI::Content::ContentIslandEnvironment^ contentEnvironment = button->XamlRoot->ContentIslandEnvironment;
        const Microsoft::UI::WindowId windowId = contentEnvironment->AppWindowId;

        // The WindowId property returns a WindowId type in the Microsoft::UI namespace, but GetWindowFromId from
        // Microsoft.UI.Interop.h requires the type to be in ABI::Microsoft::UI.
        const ABI::Microsoft::UI::WindowId windowIdAbi {windowId.Value};

        HWND windowIdHwnd {NULL};
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(windowIdAbi, &windowIdHwnd));

        LOG_OUTPUT(L"Top-level HWND is %p", testHelper.m_topLevelHwnd);
        LOG_OUTPUT(L"Intermediate HWND is %p", intermediateHwnd);
        LOG_OUTPUT(L"WindowId is %p", windowId);

        VERIFY_ARE_EQUAL(windowIdHwnd, testHelper.m_topLevelHwnd);
    });
}

void XamlIslandTests::ValidateContentIsland()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    DesktopWindowXamlSource^ dwxs1;
    HWND intermediateHwnd {NULL};

    Button^ button;
    XamlRoot^ xamlRoot;

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating child HWND.");
        intermediateHwnd = CreateHwnd(2, testHelper.m_topLevelHwnd);

        LOG_OUTPUT(L"  > Creating DesktopWindowXamlSource dwxs1 in intermediateHwnd.");
        dwxs1 = CreateDesktopWindowXamlSource(intermediateHwnd, "MUX button");
    });

    ::Sleep(500);

    testHelper.RunOnIslandUIThread([&]()
    {
        Panel^ rootPanel = safe_cast<Panel^>(dwxs1->Content);
        button = safe_cast<Button^>(rootPanel->Children->GetAt(0));
        xamlRoot = button->XamlRoot;
        Microsoft::UI::Content::ContentIslandEnvironment^ contentEnvironment = xamlRoot->ContentIslandEnvironment;
        Microsoft::UI::Content::ContentCoordinateConverter^ contentCoordinateConverter = xamlRoot->CoordinateConverter;
        Microsoft::UI::Content::ContentIsland^ contentIsland = xamlRoot->ContentIsland;

        // XamlRoot.ContentIslandEnvironment and XamlRoot.CoordinateConverter are now just convenience functions that
        // return the same result as the equivalent properties on ContentIsland.
        VERIFY_ARE_EQUAL(contentEnvironment, contentIsland->Environment);
        VERIFY_ARE_EQUAL(contentCoordinateConverter, contentIsland->CoordinateConverter);
    });

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Closing DesktopWindowXamlSource dwxs1.");
        CloseObject(dwxs1);
    });

    testHelper.RunOnIslandUIThread([&]()
    {
        // ContentIsland should be null after the underlying DWXS (or XamlIsland) has been closed.
        VERIFY_IS_NULL(xamlRoot->ContentIsland);
    });
}


void XamlIslandTests::ReparentScrollViewerAcrossIslands()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    IslandHelper^ ih1;
    IslandHelper^ ih2;

    testHelper.RunOnIslandUIThread([&]()
    {
        ih1 = IslandHelper::CreateOnCurrentThreadAndNewWindow(m_windowClassAtom);
        ih2 = IslandHelper::CreateOnCurrentThreadAndNewWindow(m_windowClassAtom);

        safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->Content = CreateControlSubtree("MUX button");
        safe_cast<DesktopWindowXamlSource^>(ih2->DesktopWindowXamlSource)->Content = CreateControlSubtree("MUX button");
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    // Make a Border, put a Grid inside, put a ScrollViewer inside that. Put the Border inside island 1. Render.
    // Detach the Border from island 1 and destroy island 1. Put the Border inside island 2. Render, and don't crash.
    Border^ border;
    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating Border-Grid-ScrollViewer-Canvas.");

        Canvas^ canvas = ref new Canvas();
        canvas->Width = 100;
        canvas->Height = 500;
        canvas->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0, 0x80, 0));

        ScrollViewer^ scrollViewer = ref new ScrollViewer();
        scrollViewer->Width = 100;
        scrollViewer->Height = 100;
        scrollViewer->Content = canvas;

        Grid^ grid = ref new Grid();
        grid->Width = 100;
        grid->Height = 100;
        grid->Children->Append(scrollViewer);

        border = ref new Border();
        border->Width = 100;
        border->Height = 100;
        border->Child = grid;

        StackPanel^ stackPanel = safe_cast<StackPanel^>(safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->Content);
        stackPanel->Children->Append(border);
    });

    ::Sleep(100);

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"> Detaching Border from island.");
        StackPanel^ stackPanel = safe_cast<StackPanel^>(safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->Content);
        stackPanel->Children->Clear();

        LOG_OUTPUT(L"> Nulling out island.");
        ih1 = nullptr;
    });

    ::Sleep(100);

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"> Moving Border to second island. Don't crash.");
        StackPanel^ stackPanel = safe_cast<StackPanel^>(safe_cast<DesktopWindowXamlSource^>(ih2->DesktopWindowXamlSource)->Content);
        stackPanel->Children->Append(border);
    });

    ::Sleep(100);
}

void XamlIslandTests::TwoUIThreads()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    Event blockUIThread1;
    Event uiThread1Done;

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);
    auto ih2 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    RunOnIslandUIThread(ih1, [&]()
    {
        safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->Content = CreateControlSubtree("Button1");
    });

    RunOnIslandUIThread(ih2, [&]()
    {
        safe_cast<DesktopWindowXamlSource^>(ih2->DesktopWindowXamlSource)->Content = CreateControlSubtree("Button2");
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    // Note: Async because this lambda contains a wait that will block the UI thread,
    // so we don't want to the test thread to be blocked on the UI thread work to complete.
    RunOnIslandUIThreadAsync(ih1, [&]()
    {
        LOG_OUTPUT(L"  1> UI thread 1 is waiting for event");
        blockUIThread1.WaitForDefault();
        LOG_OUTPUT(L"  1> UI thread 1 is unblocked");
        uiThread1Done.Set();
    });

    RunOnIslandUIThread(ih2, [&]()
    {
        LOG_OUTPUT(L"  2> UI thread 2 unblocking UI thread 1");
        blockUIThread1.Set();
    });

    uiThread1Done.WaitForDefault();
}

void XamlIslandTests::DeviceLostTest()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);
    auto ih2 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);
    Button^ button1;
    Button^ button2;
    RunOnIslandUIThread(ih1, [&]()
    {
        StackPanel^ stackPanel1 = CreateControlSubtree("MUX Button1");
        safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->Content = stackPanel1;
        button1 = safe_cast<Button^>(stackPanel1->Children->GetAt(0));
    });
    RunOnIslandUIThread(ih2, [&]()
    {
        StackPanel^ stackPanel2 = CreateControlSubtree("MUX Button2");
        safe_cast<DesktopWindowXamlSource^>(ih2->DesktopWindowXamlSource)->Content = stackPanel2;
        button2 = safe_cast<Button^>(stackPanel2->Children->GetAt(0));
    });
    // Short sleep just to allow DWXS to be briefly visible.
    LowBudgetWaitForIdle(ih1);

    // Get GraphicsDevice Pointer to compare to after DeviceLost
    INT64 d3d11DevicePtr_thread1_before = 0;
    INT64 d3d11DevicePtr_thread2_before = 0;
    LOG_OUTPUT(L"  > GetD3d11GraphicsDevice Thread 1 ");
    ih1->GetD3D11GraphicsDeviceAddress(&d3d11DevicePtr_thread1_before);
    LOG_OUTPUT(L"  > GetD3d11GraphicsDevice Thread 2 ");
    ih2->GetD3D11GraphicsDeviceAddress(&d3d11DevicePtr_thread2_before);
    VERIFY_IS_NOT_NULL(d3d11DevicePtr_thread1_before);
    VERIFY_IS_NOT_NULL(d3d11DevicePtr_thread2_before);
    VERIFY_ARE_EQUAL(d3d11DevicePtr_thread1_before, d3d11DevicePtr_thread2_before);

    // Keep the original device alive until the end of the test. Recovery releases it before it creates the new one, so
    // without this reference the new device can be allocated at the same address and look like the old one.
    wrl::ComPtr<IUnknown> originalDevice = reinterpret_cast<IUnknown*>(static_cast<INT_PTR>(d3d11DevicePtr_thread1_before));

    // Block UI Thread 2
    Event uiThreadBlock;
    Event uiThreadDone;
    RunOnIslandUIThreadAsync(ih2, [&]()
    {
        LOG_OUTPUT(L"  2> UI thread 2 is blocked");
        uiThreadBlock.WaitForDefault();
        INT64 d3d11DevicePtr = 0;
        ih2->GetD3D11GraphicsDeviceAddress(&d3d11DevicePtr);
        VERIFY_IS_NULL(d3d11DevicePtr);
        LOG_OUTPUT(L"  2> Dirting UI tree on UIThread 2");
        button2->Content = "MUX Button 2 Dirty";
        uiThreadDone.Set();
    });

    // Trigger DeviceLost
    LOG_OUTPUT(L"  > SimulateDeviceLost ");
    ih1->SimulateDeviceLost();
    ih1->MarkDeviceInstanceLost();
    RunOnIslandUIThread(ih1, [&]()
    {
        LOG_OUTPUT(L"  1> Dirtying UI Tree on UITread 1");
        button1->Content = "MUX Button1 Dirty";
    });
    Sleep(250);

    // Get GraphicsDevice Pointer after DeviceLost
    INT64 d3d11DevicePtr_thread1_after = 0;
    INT64 d3d11DevicePtr_thread2_after = 0;
    LOG_OUTPUT(L"  > GetD3d11GraphicsDevice Thread 1");
    ih1->GetD3D11GraphicsDeviceAddress(&d3d11DevicePtr_thread1_after);
    VERIFY_IS_NOT_NULL(d3d11DevicePtr_thread1_after);
    RunOnIslandUIThread(ih1, [&]()
    {
        LOG_OUTPUT(L"  1> UI thread 1 unblocking UI thread 2");
        uiThreadBlock.Set();
    });
    uiThreadDone.WaitForDefault();
    Sleep(250);
    LOG_OUTPUT(L"  > GetD3d11GraphicsDevice Thread 2");

    ih2->GetD3D11GraphicsDeviceAddress(&d3d11DevicePtr_thread2_after);
    VERIFY_IS_NOT_NULL(d3d11DevicePtr_thread2_after);
    VERIFY_ARE_EQUAL(d3d11DevicePtr_thread1_after, d3d11DevicePtr_thread2_after);
    VERIFY_ARE_NOT_EQUAL(d3d11DevicePtr_thread1_after, d3d11DevicePtr_thread1_before);
}

void XamlIslandTests::EnsureDwxsEventOrderDuringTabTraversal()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    DesktopWindowXamlSource^ desktopWindowXamlSource;
    Button^ button1;
    Button^ button2;

    std::vector<std::wstring> observedEvents;

    auto logEvent = [&observedEvents](const wchar_t* format, ...) {
        wchar_t buffer[4096];
        va_list args;
        va_start(args, format);
        vswprintf_s(buffer, ARRAYSIZE(buffer), format, args);
        va_end(args);

        observedEvents.push_back(buffer);
        LOG_OUTPUT(buffer);
    };

    auto button1GotFocusEvent = std::make_shared<Event>();
    auto button2GotFocusEvent = std::make_shared<Event>();
    auto button1LostFocusEvent = std::make_shared<Event>();
    auto button2LostFocusEvent = std::make_shared<Event>();
    auto resetEvents = [=]() {
        button1GotFocusEvent->Reset();
        button2GotFocusEvent->Reset();
        button1LostFocusEvent->Reset();
        button2LostFocusEvent->Reset();
    };

    wf::EventRegistrationToken gotFocusToken;
    wf::EventRegistrationToken takeFocusRequestedToken;

    RunOnIslandUIThread(ih1, [&]()
    {
        // Create a Xaml scene with two buttons:
        //   +-----------------------------+
        //   |  +-------------+            |
        //   |  |   button1   |            |
        //   |  +-------------+            |
        //   |  +-------------+            |
        //   |  |   button2   |            |
        //   |  +-------------+            |
        //   |                             |
        //   +-----------------------------+

        desktopWindowXamlSource = safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource);
        auto stackPanel = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
            L"  Padding='10' >"
            L"  <Button x:Name='button1' Width='125' Height='50'>button1</Button>"
            L"  <Button x:Name='button2' Width='125' Height='50'>button2</Button>"
            L"</StackPanel>"));

        button1 = safe_cast<Button^>(stackPanel->FindName("button1"));
        button2 = safe_cast<Button^>(stackPanel->FindName("button2"));

        desktopWindowXamlSource->Content = stackPanel;

        button1->GotFocus += ref new RoutedEventHandler([=](Platform::Object^,RoutedEventArgs^) {
            logEvent(L"button1 GotFocus fired.");
            button1GotFocusEvent->Set();
        });

        button2->GotFocus += ref new RoutedEventHandler([=](Platform::Object^,RoutedEventArgs^) {
            logEvent(L"button2 GotFocus fired.");
            button2GotFocusEvent->Set();
        });

        button1->LostFocus += ref new RoutedEventHandler([=](Platform::Object^,RoutedEventArgs^) {
            logEvent(L"button1 LostFocus fired.");
            button1LostFocusEvent->Set();
        });

        button2->LostFocus += ref new RoutedEventHandler([=](Platform::Object^,RoutedEventArgs^) {
            logEvent(L"button2 LostFocus fired.");
            button2LostFocusEvent->Set();
        });

        gotFocusToken = desktopWindowXamlSource->GotFocus +=
            ref new TypedEventHandler<DesktopWindowXamlSource^, DesktopWindowXamlSourceGotFocusEventArgs^>(
                [&] (DesktopWindowXamlSource^ dwxs, DesktopWindowXamlSourceGotFocusEventArgs^ args) {
                    const XamlSourceFocusNavigationReason reason = args->Request->Reason;
                    logEvent(L"Dwxs GotFocus Fired. Reason=%s", GetString(reason));
            });

        takeFocusRequestedToken = desktopWindowXamlSource->TakeFocusRequested +=
            ref new TypedEventHandler<DesktopWindowXamlSource^, DesktopWindowXamlSourceTakeFocusRequestedEventArgs^>(
                [&] (DesktopWindowXamlSource^ dwxs, DesktopWindowXamlSourceTakeFocusRequestedEventArgs^ args) {
                    const XamlSourceFocusNavigationReason reason = args->Request->Reason;
                    logEvent(L"Dwxs TakeFocusRequested Fired. Reason=%s", GetString(reason));

                    LOG_OUTPUT(L"Call win32 SetFocus on the top-level HWND (outside of Xaml) since in a real app, keyboard focus will be moving elsewhere.");
                    ::SetFocus(testHelper.m_topLevelHwnd);
            });
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(500);

    resetEvents();
    RunOnIslandUIThread(ih1, [&]()
    {
        LOG_OUTPUT(L"Simulate a tab key entering focus into the island.");
        logEvent(L"Call NavigateFocus. Reason=First");
        XamlSourceFocusNavigationRequest^ request = ref new XamlSourceFocusNavigationRequest(XamlSourceFocusNavigationReason::First);
        desktopWindowXamlSource->NavigateFocus(request);
    });
    button1GotFocusEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);

    // Focus is now on Button1.

    // This tab press moves focus to Button2.
    resetEvents();
    logEvent(L"Press Tab key.");
    SendTab();
    button2GotFocusEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);

    // This tab press triggers a TakeFocusRequested, since Button2 is the last TabStop in the island.
    resetEvents();
    logEvent(L"Press Tab key.");
    SendTab();
    button2LostFocusEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);

    resetEvents();
    RunOnIslandUIThread(ih1, [&]()
    {
        LOG_OUTPUT(L"Simulate a shift-tab key entering focus into the island from the other side.");
        logEvent(L"Call NavigateFocus. Reason=Last");
        XamlSourceFocusNavigationRequest^ request = ref new XamlSourceFocusNavigationRequest(XamlSourceFocusNavigationReason::Last);
        desktopWindowXamlSource->NavigateFocus(request);
    });
    button2GotFocusEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);

    // Focus is now on Button2.

    // This shift+tab press moves focus to Button1.
    resetEvents();
    logEvent(L"Press Shift+Tab.");
    SendShiftTab();
    button1GotFocusEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);

    // This tab press moves focus out of the island.
    resetEvents();
    logEvent(L"Press Shift+Tab.");
    SendShiftTab();
    button1LostFocusEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);

    RunOnIslandUIThread(ih1, [&]()
    {
        LOG_OUTPUT(L"Clean up on island 1.");
        desktopWindowXamlSource->TakeFocusRequested -= takeFocusRequestedToken;
        desktopWindowXamlSource->GotFocus -= gotFocusToken;
    });

    const wchar_t* expectedStrings[] = {
        L"Call NavigateFocus. Reason=First",
        L"button1 GotFocus fired.",
        L"button1 GotFocus fired.",
        L"Press Tab key.",
        L"button1 LostFocus fired.",
        L"button2 GotFocus fired.",
        L"Press Tab key.",
        L"Dwxs TakeFocusRequested Fired. Reason=First",
        L"button2 LostFocus fired.",
        L"Call NavigateFocus. Reason=Last",
        L"button2 GotFocus fired.",
        L"button2 GotFocus fired.",
        L"Press Shift+Tab.",
        L"button2 LostFocus fired.",
        L"button1 GotFocus fired.",
        L"Press Shift+Tab.",
        L"Dwxs TakeFocusRequested Fired. Reason=Last",
        L"button1 LostFocus fired."};

    bool areEventLogsSame = ARRAYSIZE(expectedStrings) == observedEvents.size();
    if (areEventLogsSame)
    {
        for (int i=0; i < ARRAYSIZE(expectedStrings); ++i)
        {
            if (wcscmp(expectedStrings[i], observedEvents[i].c_str()) != 0)
            {
                areEventLogsSame = false;
                break;
            }
        }
    }

    if (!areEventLogsSame)
    {
        LOG_OUTPUT(L"Event log is not as expected!");
        LOG_OUTPUT(L"Expected event log:");
        LOG_OUTPUT(L"----------");
        for (const wchar_t* str : expectedStrings)
        {
            LOG_OUTPUT(str);
        }
        LOG_OUTPUT(L"----------");
        LOG_OUTPUT(L"");
        LOG_OUTPUT(L"Observed event log:");
        LOG_OUTPUT(L"----------");
        for (auto str : observedEvents)
        {
            LOG_OUTPUT(str.c_str());
        }
        LOG_OUTPUT(L"----------");
    }
    VERIFY_IS_TRUE(areEventLogsSame);
}

namespace
{
    // Sets the calling thread's keyboard state so GetKeyState sees Tab/Shift as down, and restores it on scope exit.
    struct ScopedFakeKeyState
    {
        ScopedFakeKeyState(bool tabDown, bool shiftDown)
        {
            VERIFY_IS_TRUE(!!::GetKeyboardState(m_saved));
            BYTE state[256];
            memcpy(state, m_saved, sizeof(state));
            state[VK_TAB] = tabDown ? 0x80 : 0;
            state[VK_SHIFT] = shiftDown ? 0x80 : 0;
            state[VK_LSHIFT] = shiftDown ? 0x80 : 0;
            VERIFY_IS_TRUE(!!::SetKeyboardState(state));
        }

        ~ScopedFakeKeyState()
        {
            ::SetKeyboardState(m_saved);
        }

        BYTE m_saved[256] {};
    };

    // The bridge forwards Win32 focus to its island input HWND (a child), so focus "in the island" is either.
    bool IsFocusWithin(HWND bridge)
    {
        const HWND focus = ::GetFocus();
        return focus && (focus == bridge || ::IsChild(bridge, focus));
    }

    // Compares by name: '==' and ReferenceEquals compare interface pointers, which can differ for the same element.
    bool IsXamlFocused(FrameworkElement^ element)
    {
        auto focused = dynamic_cast<FrameworkElement^>(FocusManager::GetFocusedElement(element->XamlRoot));
        return focused != nullptr && focused->Name == element->Name;
    }

    LRESULT QueryDialogCodeForTab(HWND hwnd)
    {
        MSG msg {};
        msg.hwnd = hwnd;
        msg.message = WM_KEYDOWN;
        msg.wParam = VK_TAB;
        return ::SendMessage(hwnd, WM_GETDLGCODE, VK_TAB, reinterpret_cast<LPARAM>(&msg));
    }
}

// Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/9334: Win32 dialog hosts (IsDialogMessage)
// ask the island HWND for WM_GETDLGCODE. Without an answer the dialog swallows typed characters and Tab skips the island.
void XamlIslandTests::DialogHostedIslandAnswersGetDlgCode()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    DesktopWindowXamlSource^ desktopWindowXamlSource;
    Button^ button1;
    Button^ button2;
    HWND bridgeHwnd {};

    RunOnIslandUIThread(ih1, [&]()
    {
        desktopWindowXamlSource = safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource);
        auto stackPanel = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"  <Button x:Name='button1' Width='125' Height='50'>button1</Button>"
            L"  <Button x:Name='button2' Width='125' Height='50'>button2</Button>"
            L"</StackPanel>"));
        button1 = safe_cast<Button^>(stackPanel->FindName("button1"));
        button2 = safe_cast<Button^>(stackPanel->FindName("button2"));
        desktopWindowXamlSource->Content = stackPanel;

        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {desktopWindowXamlSource->SiteBridge->WindowId.Value},
            &bridgeHwnd));
    });
    LowBudgetWaitForIdle(ih1);

    const LRESULT wantKeys = DLGC_WANTCHARS | DLGC_WANTARROWS;

    auto focusAndVerify = [&](Button^ button, bool shift, bool expectWantTab)
    {
        RunOnIslandUIThread(ih1, [&]()
        {
            ::SetFocus(bridgeHwnd);
            VERIFY_IS_TRUE(IsFocusWithin(bridgeHwnd));
        });
        // Let the bridge's own focus restore finish so it can't override the Focus() call below.
        LowBudgetWaitForIdle(ih1);

        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_TRUE(button->Focus(Microsoft::UI::Xaml::FocusState::Keyboard));
        });
        LowBudgetWaitForIdle(ih1);

        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_TRUE(IsXamlFocused(button));

            ScopedFakeKeyState keys(true /* tabDown */, shift);
            const LRESULT code = QueryDialogCodeForTab(::GetFocus());
            LOG_OUTPUT(L"focused=%s shift=%d -> WM_GETDLGCODE=0x%x", button->Name->Data(), shift, static_cast<int>(code));
            VERIFY_ARE_EQUAL(wantKeys, code & wantKeys);
            VERIFY_ARE_EQUAL(expectWantTab, (code & DLGC_WANTTAB) != 0);
            VERIFY_ARE_EQUAL(0, static_cast<int>(code & (DLGC_WANTALLKEYS | DLGC_WANTMESSAGE)));
        });
    };

    RunOnIslandUIThread(ih1, [&]()
    {
        LOG_OUTPUT(L"Focus entering the island without a SetFocus on the island HWND (Control.Focus) is covered too.");
        VERIFY_IS_TRUE(button1->Focus(Microsoft::UI::Xaml::FocusState::Keyboard));
    });
    LowBudgetWaitForIdle(ih1);
    RunOnIslandUIThread(ih1, [&]()
    {
        VERIFY_IS_TRUE(IsFocusWithin(bridgeHwnd));
        VERIFY_ARE_EQUAL(wantKeys, ::SendMessage(::GetFocus(), WM_GETDLGCODE, 0, 0) & wantKeys);
    });

    RunOnIslandUIThread(ih1, [&]()
    {
        LOG_OUTPUT(L"The island HWND must be a dialog tab stop.");
        VERIFY_IS_TRUE((::GetWindowLongPtr(bridgeHwnd, GWL_STYLE) & WS_TABSTOP) != 0);

        LOG_OUTPUT(L"Without a Tab message, the island wants characters and arrows but not Tab/Enter/Escape.");
        const LRESULT code = ::SendMessage(bridgeHwnd, WM_GETDLGCODE, 0, 0);
        VERIFY_ARE_EQUAL(wantKeys, code & wantKeys);
        VERIFY_ARE_EQUAL(0, static_cast<int>(code & (DLGC_WANTTAB | DLGC_WANTALLKEYS | DLGC_WANTMESSAGE)));
    });

    LOG_OUTPUT(L"Tab stays in the island while Xaml has another tab stop, and goes to the dialog at the edge.");
    focusAndVerify(button1, false /* shift */, true /* expectWantTab */);
    focusAndVerify(button2, false /* shift */, false /* expectWantTab */);
    focusAndVerify(button2, true /* shift */, true /* expectWantTab */);
    focusAndVerify(button1, true /* shift */, false /* expectWantTab */);
}

// Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/9334: when the dialog's Tab/Shift+Tab moves
// Win32 focus into the island, Xaml focus goes to the first/last element instead of the element focused when the island
// was left (which is at the edge, so the next Tab would leave the island again immediately).
void XamlIslandTests::DialogTabEntryFocusesFirstOrLastElement()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    DesktopWindowXamlSource^ desktopWindowXamlSource;
    Button^ button1;
    Button^ button2;
    HWND bridgeHwnd {};
    HWND nativeButtonHwnd {};
    auto button1GotFocusEvent = std::make_shared<Event>();
    auto button2GotFocusEvent = std::make_shared<Event>();

    RunOnIslandUIThread(ih1, [&]()
    {
        desktopWindowXamlSource = safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource);
        auto stackPanel = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"  <Button x:Name='button1' Width='125' Height='50'>button1</Button>"
            L"  <Button x:Name='button2' Width='125' Height='50'>button2</Button>"
            L"</StackPanel>"));
        button1 = safe_cast<Button^>(stackPanel->FindName("button1"));
        button2 = safe_cast<Button^>(stackPanel->FindName("button2"));
        desktopWindowXamlSource->Content = stackPanel;

        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {desktopWindowXamlSource->SiteBridge->WindowId.Value},
            &bridgeHwnd));

        // A native tab stop next to the island, like an MFC dialog control. With only these two tab stops, the dialog's
        // Tab and Shift+Tab from the native button both lead to the island.
        nativeButtonHwnd = ::CreateWindowExW(0, L"BUTTON", L"native", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            0, 0, 10, 10, ::GetParent(bridgeHwnd), nullptr, nullptr, nullptr);
        VERIFY_IS_NOT_NULL(nativeButtonHwnd);

        button1->GotFocus += ref new RoutedEventHandler([=](Platform::Object^, RoutedEventArgs^) { button1GotFocusEvent->Set(); });
        button2->GotFocus += ref new RoutedEventHandler([=](Platform::Object^, RoutedEventArgs^) { button2GotFocusEvent->Set(); });
    });
    auto destroyNativeButton = wil::scope_exit([&]()
    {
        try
        {
            RunOnIslandUIThread(ih1, [&]()
            {
                ::DestroyWindow(nativeButtonHwnd);
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to destroy the native button.");
        }
    });
    LowBudgetWaitForIdle(ih1);

    auto gotFocusEventFor = [&](Button^ button)
    {
        return button == button1 ? button1GotFocusEvent : button2GotFocusEvent;
    };

    // Focuses 'leaveFrom' in Xaml, then moves Win32 focus to the native button.
    auto leaveIslandFrom = [&](Button^ leaveFrom)
    {
        RunOnIslandUIThread(ih1, [&]()
        {
            ::SetFocus(bridgeHwnd);
            VERIFY_IS_TRUE(IsFocusWithin(bridgeHwnd));
        });
        // Let the bridge's own focus restore finish so it can't override the Focus() call below.
        LowBudgetWaitForIdle(ih1);

        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_TRUE(leaveFrom->Focus(Microsoft::UI::Xaml::FocusState::Keyboard));
        });
        LowBudgetWaitForIdle(ih1);

        RunOnIslandUIThread(ih1, [&]()
        {
            ::SetFocus(nativeButtonHwnd);
            VERIFY_ARE_EQUAL(nativeButtonHwnd, ::GetFocus());
        });
        LowBudgetWaitForIdle(ih1);

        button1GotFocusEvent->Reset();
        button2GotFocusEvent->Reset();
    };

    auto verifyXamlFocus = [&](Button^ expectedFocus, Button^ unexpectedFocus)
    {
        RunOnIslandUIThread(ih1, [&]()
        {
            auto focused = FocusManager::GetFocusedElement(desktopWindowXamlSource->Content->XamlRoot);
            auto focusedElement = dynamic_cast<Microsoft::UI::Xaml::FrameworkElement^>(focused);
            LOG_OUTPUT(L"Xaml focus: %s", focusedElement ? focusedElement->Name->Data() : L"<null>");
            if (expectedFocus)
            {
                VERIFY_IS_TRUE(IsXamlFocused(expectedFocus));
            }
            if (unexpectedFocus)
            {
                VERIFY_IS_FALSE(IsXamlFocused(unexpectedFocus));
            }
        });
    };

    // Moves Win32 focus back to the island the way the dialog manager does (SetFocus while Tab is down).
    auto enterIslandAndVerify = [&](Button^ leaveFrom, bool tab, bool shift, Button^ expectedFocus, Button^ unexpectedFocus)
    {
        leaveIslandFrom(leaveFrom);

        RunOnIslandUIThread(ih1, [&]()
        {
            ScopedFakeKeyState keys(tab, shift);
            ::SetFocus(bridgeHwnd);
            VERIFY_IS_TRUE(IsFocusWithin(bridgeHwnd));
        });

        if (expectedFocus)
        {
            gotFocusEventFor(expectedFocus)->WaitForDefault();
        }
        LowBudgetWaitForIdle(ih1);
        verifyXamlFocus(expectedFocus, unexpectedFocus);

        if (expectedFocus && expectedFocus != leaveFrom)
        {
            // Entry goes straight to the first/last element; the previously focused element isn't restored first.
            VERIFY_IS_FALSE(gotFocusEventFor(leaveFrom)->HasFired());
        }
    };

    LOG_OUTPUT(L"Tab into the island focuses the first element.");
    enterIslandAndVerify(button2, true /* tab */, false /* shift */, button1, nullptr);

    LOG_OUTPUT(L"Shift+Tab into the island focuses the last element.");
    enterIslandAndVerify(button1, true /* tab */, true /* shift */, button2, nullptr);

    LOG_OUTPUT(L"Focus entering without Tab (e.g. click or activation) doesn't reset Xaml focus to the first element.");
    enterIslandAndVerify(button2, false /* tab */, false /* shift */, nullptr, button1);

    LOG_OUTPUT(L"End to end through the real dialog manager: IsDialogMessage(Tab) on the native button enters the island.");
    leaveIslandFrom(button2);
    RunOnIslandUIThread(ih1, [&]()
    {
        ScopedFakeKeyState keys(true /* tabDown */, false /* shiftDown */);
        MSG msg {};
        msg.hwnd = nativeButtonHwnd;
        msg.message = WM_KEYDOWN;
        msg.wParam = VK_TAB;
        VERIFY_IS_TRUE(!!::IsDialogMessageW(::GetParent(bridgeHwnd), &msg));
        VERIFY_IS_TRUE(IsFocusWithin(bridgeHwnd));
    });
    button1GotFocusEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);
    verifyXamlFocus(button1, nullptr);

    LOG_OUTPUT(L"An island with nothing focusable isn't a dead tab stop: Tab moves on to the next native control.");
    RunOnIslandUIThread(ih1, [&]()
    {
        ::SetFocus(nativeButtonHwnd);
        auto textBlock = ref new TextBlock();
        textBlock->Text = L"nothing focusable";
        desktopWindowXamlSource->Content = textBlock;
    });
    LowBudgetWaitForIdle(ih1);

    // The dialog's Tab must first enter the island (so a regressed WS_TABSTOP/WM_GETDLGCODE can't pass), and the
    // posted move must then take focus on to the next tab stop, which is the native button again.
    auto tabThroughEmptyIsland = [&](bool shift)
    {
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_ARE_EQUAL(nativeButtonHwnd, ::GetFocus());
            ScopedFakeKeyState keys(true /* tabDown */, shift);
            MSG msg {};
            msg.hwnd = nativeButtonHwnd;
            msg.message = WM_KEYDOWN;
            msg.wParam = VK_TAB;
            VERIFY_IS_TRUE(!!::IsDialogMessageW(::GetParent(bridgeHwnd), &msg));
            VERIFY_IS_TRUE(IsFocusWithin(bridgeHwnd));
        });
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_ARE_EQUAL(nativeButtonHwnd, ::GetFocus());
            VERIFY_IS_FALSE(desktopWindowXamlSource->HasFocus);
        });
    };
    tabThroughEmptyIsland(false /* shift */);
    LOG_OUTPUT(L"Same for Shift+Tab.");
    tabThroughEmptyIsland(true /* shift */);

    LOG_OUTPUT(L"An app that moves focus from TakeFocusRequested during entry ends up with consistent focus.");
    wf::EventRegistrationToken takeFocusToken {};
    auto takeFocusRequestedEvent = std::make_shared<Event>();
    RunOnIslandUIThread(ih1, [&]()
    {
        takeFocusToken = desktopWindowXamlSource->TakeFocusRequested +=
            ref new TypedEventHandler<DesktopWindowXamlSource^, DesktopWindowXamlSourceTakeFocusRequestedEventArgs^>(
                [&](DesktopWindowXamlSource^, DesktopWindowXamlSourceTakeFocusRequestedEventArgs^)
                {
                    takeFocusRequestedEvent->Set();
                    ::SetFocus(nativeButtonHwnd);
                });
    });
    auto removeTakeFocusHandler = wil::scope_exit([&]()
    {
        try
        {
            RunOnIslandUIThread(ih1, [&]()
            {
                desktopWindowXamlSource->TakeFocusRequested -= takeFocusToken;
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to remove the TakeFocusRequested handler.");
        }
    });
    RunOnIslandUIThread(ih1, [&]()
    {
        ScopedFakeKeyState keys(true /* tabDown */, false /* shiftDown */);
        ::SetFocus(bridgeHwnd);
    });
    takeFocusRequestedEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);
    RunOnIslandUIThread(ih1, [&]()
    {
        VERIFY_ARE_EQUAL(nativeButtonHwnd, ::GetFocus());
        VERIFY_IS_FALSE(desktopWindowXamlSource->HasFocus);
    });
}

namespace
{
    // Sends Tab/Shift+Tab to the dialog manager from 'from', then dispatches the messages it posts while Tab is still
    // down, like a real key press whose key-up is still queued. Returns where Win32 focus ends up.
    HWND TabThroughDialog(HWND dialog, HWND from, bool shift)
    {
        ScopedFakeKeyState keys(true /* tabDown */, shift);
        MSG msg {};
        msg.hwnd = from;
        msg.message = WM_KEYDOWN;
        msg.wParam = VK_TAB;
        VERIFY_IS_TRUE(!!::IsDialogMessageW(dialog, &msg));

        for (int i = 0; i < 100 && ::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); ++i)
        {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
        return ::GetFocus();
    }
}

// Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/9334: Tab from a native control skips any
// number of adjacent islands with nothing focusable, in both directions, and an island closed by its own
// TakeFocusRequested handler during that skip doesn't crash.
void XamlIslandTests::DialogTabSkipsAdjacentEmptyIslands()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    DesktopWindowXamlSource^ dwxs1;
    DesktopWindowXamlSource^ dwxs2;
    bool dwxs2Closed = false;
    HWND dialogHwnd {};
    HWND bridge1Hwnd {};
    HWND bridge2Hwnd {};
    HWND nativeEditHwnd {};

    RunOnIslandUIThread(ih1, [&]()
    {
        dwxs1 = safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource);
        dwxs1->Content = ref new TextBlock();
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {dwxs1->SiteBridge->WindowId.Value}, &bridge1Hwnd));
        dialogHwnd = ::GetParent(bridge1Hwnd);

        ABI::Microsoft::UI::WindowId dialogWindowId {};
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowIdFromWindow(dialogHwnd, &dialogWindowId));
        dwxs2 = ref new DesktopWindowXamlSource();
        dwxs2->Initialize(Microsoft::UI::WindowId {dialogWindowId.Value});
        dwxs2->Content = ref new TextBlock();
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {dwxs2->SiteBridge->WindowId.Value}, &bridge2Hwnd));
        VERIFY_ARE_EQUAL(dialogHwnd, ::GetParent(bridge2Hwnd));

        // The only other tab stop: Tab from it goes through both islands before coming back to it. An edit control,
        // so the test also checks that the skip selects its text like the dialog manager does.
        nativeEditHwnd = ::CreateWindowExW(0, L"EDIT", L"native", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            0, 0, 50, 20, dialogHwnd, nullptr, nullptr, nullptr);
        VERIFY_IS_NOT_NULL(nativeEditHwnd);
    });
    auto cleanup = wil::scope_exit([&]()
    {
        try
        {
            RunOnIslandUIThread(ih1, [&]()
            {
                ::DestroyWindow(nativeEditHwnd);
                if (!dwxs2Closed)
                {
                    CloseObject(dwxs2);
                }
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to clean up the native edit control and second island.");
        }
    });
    LowBudgetWaitForIdle(ih1);

    for (const bool shift : {false, true})
    {
        LOG_OUTPUT(L"%s from the native edit skips both empty islands and comes back to it, with its text selected.", shift ? L"Shift+Tab" : L"Tab");
        RunOnIslandUIThread(ih1, [&]()
        {
            ::SetFocus(nativeEditHwnd);
            ::SendMessageW(nativeEditHwnd, EM_SETSEL, 0, 0);
            VERIFY_ARE_EQUAL(nativeEditHwnd, TabThroughDialog(dialogHwnd, nativeEditHwnd, shift));
        });
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_ARE_EQUAL(nativeEditHwnd, ::GetFocus());
            DWORD selStart = 0;
            DWORD selEnd = 0;
            ::SendMessageW(nativeEditHwnd, EM_GETSEL, reinterpret_cast<WPARAM>(&selStart), reinterpret_cast<LPARAM>(&selEnd));
            VERIFY_ARE_EQUAL(0u, selStart);
            VERIFY_ARE_EQUAL(static_cast<DWORD>(::GetWindowTextLengthW(nativeEditHwnd)), selEnd);
        });
    }

    LOG_OUTPUT(L"Closing an island from its TakeFocusRequested handler during the skip doesn't crash.");
    auto takeFocusRequestedEvent = std::make_shared<Event>();
    RunOnIslandUIThread(ih1, [&]()
    {
        dwxs2->TakeFocusRequested +=
            ref new TypedEventHandler<DesktopWindowXamlSource^, DesktopWindowXamlSourceTakeFocusRequestedEventArgs^>(
                [&](DesktopWindowXamlSource^ sender, DesktopWindowXamlSourceTakeFocusRequestedEventArgs^)
                {
                    takeFocusRequestedEvent->Set();
                    dwxs2Closed = true;
                    CloseObject(sender);
                });
        ::SetFocus(nativeEditHwnd);
        TabThroughDialog(dialogHwnd, nativeEditHwnd, false /* shift */);
    });
    takeFocusRequestedEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih1);
    RunOnIslandUIThread(ih1, [&]()
    {
        VERIFY_IS_TRUE(dwxs2Closed);
        VERIFY_IS_FALSE(dwxs1->HasFocus);

        // Keyboard input isn't stranded: Win32 focus is on a live window in the dialog, not in a closed island.
        // The dialog itself counts: closing the focused island hands focus to its parent, as in any Win32 app.
        const HWND focus = ::GetFocus();
        LOG_OUTPUT(L"Win32 focus after the close: %p (native edit %p, dialog %p)", focus, nativeEditHwnd, dialogHwnd);
        VERIFY_IS_TRUE(focus == dialogHwnd || ::IsChild(dialogHwnd, focus));
        VERIFY_IS_FALSE(IsFocusWithin(bridge2Hwnd));
    });
}

// Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/9334: when the app itself moves focus into
// the island while Tab is down (Control.Focus or DesktopWindowXamlSource.NavigateFocus), the dialog-entry handling must
// not replace the element or the navigation request the app chose.
void XamlIslandTests::DialogTabEntryKeepsAppChosenFocus()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    DesktopWindowXamlSource^ desktopWindowXamlSource;
    Button^ button1;
    Button^ button2;
    HWND bridgeHwnd {};
    HWND nativeButtonHwnd {};
    auto button1GotFocusEvent = std::make_shared<Event>();
    auto button2GotFocusEvent = std::make_shared<Event>();

    RunOnIslandUIThread(ih1, [&]()
    {
        desktopWindowXamlSource = safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource);
        auto stackPanel = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"  <Button x:Name='button1' Width='125' Height='50'>button1</Button>"
            L"  <Button x:Name='button2' Width='125' Height='50'>button2</Button>"
            L"</StackPanel>"));
        button1 = safe_cast<Button^>(stackPanel->FindName("button1"));
        button2 = safe_cast<Button^>(stackPanel->FindName("button2"));
        desktopWindowXamlSource->Content = stackPanel;

        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {desktopWindowXamlSource->SiteBridge->WindowId.Value},
            &bridgeHwnd));

        nativeButtonHwnd = ::CreateWindowExW(0, L"BUTTON", L"native", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            0, 0, 10, 10, ::GetParent(bridgeHwnd), nullptr, nullptr, nullptr);
        VERIFY_IS_NOT_NULL(nativeButtonHwnd);

        button1->GotFocus += ref new RoutedEventHandler([=](Platform::Object^, RoutedEventArgs^) { button1GotFocusEvent->Set(); });
        button2->GotFocus += ref new RoutedEventHandler([=](Platform::Object^, RoutedEventArgs^) { button2GotFocusEvent->Set(); });
    });
    auto cleanup = wil::scope_exit([&]()
    {
        try
        {
            RunOnIslandUIThread(ih1, [&]()
            {
                ::DestroyWindow(nativeButtonHwnd);
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to destroy the native button.");
        }
    });
    LowBudgetWaitForIdle(ih1);

    // Leaves the island from button1, with Win32 focus on the native button (from which the dialog's Tab leads to the island).
    auto leaveIslandFromButton1 = [&]()
    {
        RunOnIslandUIThread(ih1, [&]()
        {
            ::SetFocus(bridgeHwnd);
        });
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_TRUE(button1->Focus(Microsoft::UI::Xaml::FocusState::Keyboard));
        });
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            ::SetFocus(nativeButtonHwnd);
            VERIFY_ARE_EQUAL(nativeButtonHwnd, ::GetFocus());
        });
        LowBudgetWaitForIdle(ih1);
        button1GotFocusEvent->Reset();
        button2GotFocusEvent->Reset();
    };

    auto verifyButton2Focused = [&]()
    {
        button2GotFocusEvent->WaitForDefault();
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_TRUE(IsFocusWithin(bridgeHwnd));
            VERIFY_IS_TRUE(IsXamlFocused(button2));
        });
        VERIFY_IS_FALSE(button1GotFocusEvent->HasFired());
    };

    LOG_OUTPUT(L"Control.Focus while Tab is down keeps the element the app chose (not the first element).");
    leaveIslandFromButton1();
    RunOnIslandUIThread(ih1, [&]()
    {
        ScopedFakeKeyState keys(true /* tabDown */, false /* shiftDown */);
        VERIFY_IS_TRUE(button2->Focus(Microsoft::UI::Xaml::FocusState::Keyboard));
    });
    verifyButton2Focused();

    LOG_OUTPUT(L"NavigateFocus(Last) while Tab is down keeps the app's request (not First).");
    leaveIslandFromButton1();
    RunOnIslandUIThread(ih1, [&]()
    {
        ScopedFakeKeyState keys(true /* tabDown */, false /* shiftDown */);
        auto result = desktopWindowXamlSource->NavigateFocus(ref new XamlSourceFocusNavigationRequest(XamlSourceFocusNavigationReason::Last));
        VERIFY_IS_TRUE(result->WasFocusMoved);
    });
    verifyButton2Focused();
}

namespace
{
    INT_PTR CALLBACK TestDialogProc(HWND, UINT message, WPARAM, LPARAM)
    {
        return message == WM_INITDIALOG ? TRUE : FALSE;
    }

    // Creates an empty modeless dialog (#32770) from an in-memory template.
    HWND CreateTestDialog(HWND parent, DWORD style, DWORD exStyle)
    {
        struct alignas(4) Template
        {
            DLGTEMPLATE dialog;
            WORD menu;
            WORD windowClass;
            WORD title;
        } dialogTemplate {};
        dialogTemplate.dialog.style = style;
        dialogTemplate.dialog.dwExtendedStyle = exStyle;
        dialogTemplate.dialog.cx = 300;
        dialogTemplate.dialog.cy = 200;
        return ::CreateDialogIndirectParamW(nullptr, &dialogTemplate.dialog, parent, &TestDialogProc, 0);
    }
}

// Regression test for https://github.com/microsoft/microsoft-ui-xaml/issues/9334 with a real Win32 dialog (the MFC CDialog
// scenario), the island hosted in a nested child dialog (DS_CONTROL, WS_EX_CONTROLPARENT), and Tab handled by the outer
// dialog's IsDialogMessage: Tab enters and leaves the island in the outer tab order, and an empty island is skipped
// through the dialog manager (WM_NEXTDLGCTL) without wrapping inside the child dialog.
void XamlIslandTests::DialogTabInNestedWin32Dialog()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    DesktopWindowXamlSource^ dwxs;
    StackPanel^ stackPanel;
    Button^ button1;
    Button^ button2;
    HWND outerDialog {};
    HWND innerDialog {};
    HWND bridgeHwnd {};
    HWND beforeButton {};
    HWND afterEdit {};
    auto button1GotFocusEvent = std::make_shared<Event>();
    auto button2GotFocusEvent = std::make_shared<Event>();

    // Registered before setup, so a failed setup VERIFY doesn't leak the dialog or the source into later tests.
    auto cleanup = wil::scope_exit([&]()
    {
        try
        {
            RunOnIslandUIThread(ih1, [&]()
            {
                if (dwxs)
                {
                    try
                    {
                        CloseObject(dwxs);
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Failed to close the island.");
                    }
                }
                if (outerDialog)
                {
                    ::DestroyWindow(outerDialog);
                }
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to clean up the nested dialog.");
        }
    });

    RunOnIslandUIThread(ih1, [&]()
    {
        HWND owner {};
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->SiteBridge->WindowId.Value},
            &owner));
        owner = ::GetAncestor(owner, GA_ROOT);

        // Creation order is the tab order: beforeButton, the child dialog (with the island), afterEdit.
        outerDialog = CreateTestDialog(owner, WS_POPUP | WS_CAPTION | WS_VISIBLE, 0);
        VERIFY_IS_NOT_NULL(outerDialog);
        beforeButton = ::CreateWindowExW(0, L"BUTTON", L"before", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            0, 0, 50, 20, outerDialog, nullptr, nullptr, nullptr);
        VERIFY_IS_NOT_NULL(beforeButton);
        innerDialog = CreateTestDialog(outerDialog, DS_CONTROL | WS_CHILD | WS_VISIBLE, WS_EX_CONTROLPARENT);
        VERIFY_IS_NOT_NULL(innerDialog);
        afterEdit = ::CreateWindowExW(0, L"EDIT", L"after", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            0, 250, 50, 20, outerDialog, nullptr, nullptr, nullptr);
        VERIFY_IS_NOT_NULL(afterEdit);

        ABI::Microsoft::UI::WindowId innerWindowId {};
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowIdFromWindow(innerDialog, &innerWindowId));
        dwxs = ref new DesktopWindowXamlSource();
        dwxs->Initialize(Microsoft::UI::WindowId {innerWindowId.Value});
        stackPanel = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"  <Button x:Name='button1' Width='125' Height='50'>button1</Button>"
            L"  <Button x:Name='button2' Width='125' Height='50'>button2</Button>"
            L"</StackPanel>"));
        button1 = safe_cast<Button^>(stackPanel->FindName("button1"));
        button2 = safe_cast<Button^>(stackPanel->FindName("button2"));
        button1->GotFocus += ref new RoutedEventHandler([=](Platform::Object^, RoutedEventArgs^) { button1GotFocusEvent->Set(); });
        button2->GotFocus += ref new RoutedEventHandler([=](Platform::Object^, RoutedEventArgs^) { button2GotFocusEvent->Set(); });
        dwxs->Content = stackPanel;
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {dwxs->SiteBridge->WindowId.Value}, &bridgeHwnd));
        VERIFY_ARE_EQUAL(innerDialog, ::GetParent(bridgeHwnd));
    });
    LowBudgetWaitForIdle(ih1);

    auto sendTab = [&](HWND from, bool shift)
    {
        ScopedFakeKeyState keys(true /* tabDown */, shift);
        MSG msg {};
        msg.hwnd = from;
        msg.message = WM_KEYDOWN;
        msg.wParam = VK_TAB;
        VERIFY_IS_TRUE(!!::IsDialogMessageW(outerDialog, &msg));
    };

    // Tab from the control before the child dialog enters at the first element, and Tab from the last element
    // leaves to the control after it; Shift+Tab mirrors both. Checks the edge element refuses Tab (DLGC_WANTTAB) too.
    for (const bool shift : {false, true})
    {
        const HWND from = shift ? afterEdit : beforeButton;
        const HWND to = shift ? beforeButton : afterEdit;
        Button^ entryElement = shift ? button2 : button1;
        Button^ exitElement = shift ? button1 : button2;
        auto entryGotFocusEvent = shift ? button2GotFocusEvent : button1GotFocusEvent;

        LOG_OUTPUT(L"%s from the native control enters the island at the %s element.", shift ? L"Shift+Tab" : L"Tab", shift ? L"last" : L"first");
        RunOnIslandUIThread(ih1, [&]()
        {
            ::SetFocus(from);
            entryGotFocusEvent->Reset();
            sendTab(from, shift);
            VERIFY_IS_TRUE(IsFocusWithin(bridgeHwnd));
        });
        entryGotFocusEvent->WaitForDefault();
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_TRUE(IsXamlFocused(entryElement));
            ScopedFakeKeyState keys(true /* tabDown */, shift);
            VERIFY_IS_TRUE((QueryDialogCodeForTab(::GetFocus()) & DLGC_WANTTAB) != 0);
        });

        LOG_OUTPUT(L"%s from the %s element leaves the island to the next control in the outer dialog.", shift ? L"Shift+Tab" : L"Tab", shift ? L"first" : L"last");
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_TRUE(exitElement->Focus(Microsoft::UI::Xaml::FocusState::Keyboard));
        });
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_TRUE(IsXamlFocused(exitElement));
            sendTab(::GetFocus(), shift);
            VERIFY_ARE_EQUAL(to, ::GetFocus());
        });
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            VERIFY_IS_FALSE(dwxs->HasFocus);
        });
    }

    LOG_OUTPUT(L"An empty island is skipped in the outer dialog's tab order, in both directions.");
    RunOnIslandUIThread(ih1, [&]()
    {
        auto textBlock = ref new TextBlock();
        textBlock->Text = L"nothing focusable";
        dwxs->Content = textBlock;
    });
    LowBudgetWaitForIdle(ih1);

    for (const bool shift : {false, true})
    {
        const HWND from = shift ? afterEdit : beforeButton;
        const HWND expected = shift ? beforeButton : afterEdit;
        RunOnIslandUIThread(ih1, [&]()
        {
            ::SetFocus(from);
            ::SendMessageW(afterEdit, EM_SETSEL, 0, 0);
            VERIFY_ARE_EQUAL(expected, TabThroughDialog(outerDialog, from, shift));
        });
        LowBudgetWaitForIdle(ih1);
        RunOnIslandUIThread(ih1, [&]()
        {
            LOG_OUTPUT(L"%s: focus %p (expected %p)", shift ? L"Shift+Tab" : L"Tab", ::GetFocus(), expected);
            VERIFY_ARE_EQUAL(expected, ::GetFocus());
            VERIFY_IS_FALSE(dwxs->HasFocus);
            if (!shift)
            {
                DWORD selStart = 0;
                DWORD selEnd = 0;
                ::SendMessageW(afterEdit, EM_GETSEL, reinterpret_cast<WPARAM>(&selStart), reinterpret_cast<LPARAM>(&selEnd));
                VERIFY_ARE_EQUAL(0u, selStart);
                VERIFY_ARE_EQUAL(static_cast<DWORD>(::GetWindowTextLengthW(afterEdit)), selEnd);
            }
        });
    }
}

namespace
{
    std::wstring FocusedElementName(::Microsoft::UI::Xaml::XamlRoot^ xamlRoot)
    {
        auto focused = dynamic_cast<::Microsoft::UI::Xaml::FrameworkElement^>(FocusManager::GetFocusedElement(xamlRoot));
        if (focused == nullptr)
        {
            return L"<none>";
        }
        return focused->Name != nullptr ? std::wstring(focused->Name->Data()) : std::wstring(L"<unnamed>");
    }

    HRESULT GetSiteBridgeHwnd(DesktopWindowXamlSource^ dwxs, HWND* hwnd)
    {
        return ABI::Microsoft::UI::GetWindowFromWindowId(ABI::Microsoft::UI::WindowId{ dwxs->SiteBridge->WindowId.Value }, hwnd);
    }
}

void XamlIslandTests::NavigateFocusDirectionalUsesHintRect()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    // Island scene in DIPs; both hint rects lie above the island (Down requests) and are as wide as the buttons:
    //   hint 1 x 130..190: alignedRight (130,140) is fully under it, nearPartlyRight (172,10) 30% under it.
    //   hint 2 x 10..70:   alignedLeft  (10,140)  is fully under it, nearPartlyLeft  (52,10)  30% under it.
    // The near and the aligned candidate are both in the hint's shadow, so on distance alone the near one wins. The
    // manifold seeded from the hint rect adds its overlap (1.0 vs 0.3) times the manifold weight: the aligned one wins.
    DesktopWindowXamlSource^ dwxs;
    Canvas^ root;
    HRESULT setupHr = S_OK;
    auto loadedEvent = std::make_shared<Event>();
    wf::EventRegistrationToken loadedToken{};

    auto detachLoaded = wil::scope_exit([&]()
    {
        try
        {
            RunOnIslandUIThread(ih, [&]()
            {
                if (loadedToken.Value != 0)
                {
                    root->Loaded -= loadedToken;
                }
                root = nullptr;
                dwxs = nullptr;
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to detach the Loaded handler.");
        }
    });

    RunOnIslandUIThread(ih, [&]()
    {
        try
        {
            dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);
            HWND bridgeHwnd = nullptr;
            setupHr = GetSiteBridgeHwnd(dwxs, &bridgeHwnd);
            if (SUCCEEDED(setupHr))
            {
                const HWND hostHwnd = ::GetAncestor(bridgeHwnd, GA_ROOT);
                ::SetWindowPos(hostHwnd, nullptr, 0, 0, 640, 520, SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
                dwxs->SiteBridge->MoveAndResize({ 0, 0, 600, 460 });

                root = safe_cast<Canvas^>(XamlReader::Load(
                    L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Button x:Name='nearPartlyLeft' Canvas.Left='52' Canvas.Top='10' Width='60' Height='30'/>"
                    L"  <Button x:Name='nearPartlyRight' Canvas.Left='172' Canvas.Top='10' Width='60' Height='30'/>"
                    L"  <Button x:Name='alignedLeft' Canvas.Left='10' Canvas.Top='140' Width='60' Height='30'/>"
                    L"  <Button x:Name='alignedRight' Canvas.Left='130' Canvas.Top='140' Width='60' Height='30'/>"
                    L"</Canvas>"));
                loadedToken = root->Loaded += ref new RoutedEventHandler([loadedEvent](Platform::Object^, RoutedEventArgs^)
                {
                    loadedEvent->Set();
                });
                dwxs->Content = root;

                // Keyboard focus starts on the host, outside the island.
                ::SetFocus(hostHwnd);
            }
        }
        catch (Platform::Exception^ e)
        {
            setupHr = e->HResult;
        }
    });
    VERIFY_SUCCEEDED(setupHr);
    loadedEvent->WaitForDefault();
    LowBudgetWaitForIdle(ih);

    struct NavigateResult
    {
        HRESULT hr = S_OK;
        bool moved = false;
        std::wstring focused;
    };
    auto navigateDown = [&](::Windows::Foundation::Rect hintRect)
    {
        NavigateResult result;
        RunOnIslandUIThread(ih, [&]()
        {
            try
            {
                auto navigation = dwxs->NavigateFocus(ref new XamlSourceFocusNavigationRequest(XamlSourceFocusNavigationReason::Down, hintRect));
                result.moved = navigation->WasFocusMoved;
                result.focused = FocusedElementName(root->XamlRoot);
            }
            catch (Platform::Exception^ e)
            {
                result.hr = e->HResult;
            }
        });
        LowBudgetWaitForIdle(ih);
        LOG_OUTPUT(L"NavigateFocus(Down, x=%d) -> moved=%d focused=%s", static_cast<int>(hintRect.X), result.moved, result.focused.c_str());
        return result;
    };

    const NavigateResult intoRightColumn = navigateDown(::Windows::Foundation::Rect(130, -40, 60, 30));
    VERIFY_SUCCEEDED(intoRightColumn.hr);
    VERIFY_IS_TRUE(intoRightColumn.moved);
    VERIFY_ARE_EQUAL(std::wstring(L"alignedRight"), intoRightColumn.focused);

    // Each request reseeds the manifold from its own hint rect, replacing the one left by the previous move.
    const NavigateResult intoLeftColumn = navigateDown(::Windows::Foundation::Rect(10, -40, 60, 30));
    VERIFY_SUCCEEDED(intoLeftColumn.hr);
    VERIFY_IS_TRUE(intoLeftColumn.moved);
    VERIFY_ARE_EQUAL(std::wstring(L"alignedLeft"), intoLeftColumn.focused);
}

void XamlIslandTests::CommandBarFlyoutTest_VerifyCBFOverflowPopup(ContentIsland^ secondaryItemsContentIsland)
{
    VisualTreeVerifier^ verifier = VisualTreeVerifier::CreateFromVisual(secondaryItemsContentIsland->Root);
    verifier
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::WindowedPopup_AnimationRootVisual))
        // OverflowPopup's comp node
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::WindowedPopup_PublicRootVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_ContentVisual))
        // OuterOverflowContentRootV2's comp node
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrependVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_RoundedCornerClipVisual));
    // The overflow is on the bottom, so the top corners should be square
    verifier->VerifyRoundedCornerClipCorners(0, 0, 8, 8);
    verifier
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_ContentVisual))
        // OverflowPopupSystemBackdropRoot's comp node
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrependVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual));
    // 1 for the Content visual and 1 for the CEBL.PlacementVisual hand-in
    verifier->VerifyChildCount(2);
}

void XamlIslandTests::CommandBarFlyoutTest_VerifyCBFPopup(ContentIsland^ primaryMenuContentIsland)
{
    VisualTreeVerifier^ verifier = VisualTreeVerifier::CreateFromVisual(primaryMenuContentIsland->Root);
    verifier
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::WindowedPopup_AnimationRootVisual))
        // Popup's comp node
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::WindowedPopup_PublicRootVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_ContentVisual))
        // custom FlyoutPresenter's comp node
        ->WalkThroughSimpleCompNode()
        // FlyoutPresenter's border's comp node
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrependVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_RoundedCornerClipVisual));
    // The primary items are on top, so the bottom corners should be square
    verifier->VerifyRoundedCornerClipCorners(8, 8, 0, 0);
    verifier
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_ContentVisual))
        // ContentPresenter's comp node
        ->WalkThroughSimpleCompNode()
        // CommandBar's comp node
        ->WalkThroughSimpleCompNode()
        // LayoutRoot's comp node
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrependVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_RoundedCornerClipVisual));
    // There's a duplicate clip set down here
    verifier->VerifyRoundedCornerClipCorners(8, 8, 0, 0);
    verifier
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_ContentVisual))
        // PrimaryItemsSystemBackdropRoot's comp node
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrependVisual))
        ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual));
    // 1 for the Content visual and 1 for the CEBL.PlacementVisual hand-in
    verifier->VerifyChildCount(2);
}

void XamlIslandTests::CommandBarFlyoutTest_VerifyCBF(IslandHelper^ ih)
{
    RunOnIslandUIThread(ih, [&]()
    {
        auto contentIslands = ih->GetAllContentIslands();
        VERIFY_ARE_EQUAL(3, contentIslands->Size, "There should be the island and two open windowed popups for the CommandBarFlyout.");

        ContentIsland^ secondaryItemsContentIsland = safe_cast<ContentIsland^>(contentIslands->GetAt(1));
        VERIFY_IS_NOT_NULL(secondaryItemsContentIsland, "The second island should be the CommandBarFlyout's overflow windowed popup.");
        CommandBarFlyoutTest_VerifyCBFOverflowPopup(secondaryItemsContentIsland);

        ContentIsland^ primaryMenuContentIsland = safe_cast<ContentIsland^>(contentIslands->GetAt(2));
        VERIFY_IS_NOT_NULL(primaryMenuContentIsland, "The third island should be the CommandBarFlyout's windowed popup.");
        CommandBarFlyoutTest_VerifyCBFPopup(primaryMenuContentIsland);
    });
}

void XamlIslandTests::CommandBarFlyoutTest()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    Button^ button;
    CommandBarFlyout^ cbf;
    AppBarButton^ view;
    AppBarButton^ sort;

    RunOnIslandUIThread(ih, [&]()
    {
        LOG_OUTPUT(L"  > Creating tree.");

        DesktopWindowXamlSource^ dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);

        StackPanel^ stackPanel = ref new StackPanel();
        stackPanel->Width = 200;
        stackPanel->Height = 200;
        stackPanel->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0, 0xff, 0));
        dwxs->Content = stackPanel;

        button = ref new Button();
        button->Content = "Button";
        stackPanel->Children->Append(button);
    });
    LowBudgetWaitForIdle(ih);

    RunOnIslandUIThread(ih, [&]()
    {
        LOG_OUTPUT(L"  > Creating CommandBarFlyout.");

        cbf = ref new CommandBarFlyout();
        cbf->AlwaysExpanded = true;

        auto paste = ref new xaml_controls::AppBarButton();
        paste->Label = "Paste";
        paste->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Paste);
        cbf->PrimaryCommands->Append(paste);

        view = ref new xaml_controls::AppBarButton();
        view->Label = "View";
        view->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::ViewAll);
        cbf->SecondaryCommands->Append(view);

        {
            MenuFlyout^ subMenu = ref new xaml_controls::MenuFlyout();
            view->Flyout = subMenu;

            auto largeIcons = ref new xaml_controls::MenuFlyoutItem();
            largeIcons->Text = "Large icons";
            largeIcons->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::ViewAll);
            subMenu->Items->Append(largeIcons);

            auto mediumIcons = ref new xaml_controls::MenuFlyoutItem();
            mediumIcons->Text = "Medium icons";
            mediumIcons->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::ViewAll);
            subMenu->Items->Append(mediumIcons);

            auto smallIcons = ref new xaml_controls::MenuFlyoutItem();
            smallIcons->Text = "Small icons";
            smallIcons->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::ViewAll);
            subMenu->Items->Append(smallIcons);
        }

        sort = ref new xaml_controls::AppBarButton();
        sort->Label = "Sort";
        sort->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Sort);
        cbf->SecondaryCommands->Append(sort);

        auto refresh = ref new xaml_controls::AppBarButton();
        refresh->Label = "Refresh";
        refresh->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Refresh);
        cbf->SecondaryCommands->Append(refresh);

        FlyoutShowOptions^ options = ref new xaml_primitives::FlyoutShowOptions();
        options->ShowMode = xaml_primitives::FlyoutShowMode::Standard;
        options->Placement = xaml_primitives::FlyoutPlacementMode::RightEdgeAlignedTop;

        LOG_OUTPUT(L"  > Opening CommandBarFlyout.");
        cbf->ShowAt(button, options);
    });
    LowBudgetWaitForIdle(ih);

    CommandBarFlyoutTest_VerifyCBF(ih);

    RunOnIslandUIThread(ih, [&]()
    {
        LOG_OUTPUT(L"  > Modifying CommandBarFlyout to the same size.");

        auto refresh = ref new xaml_controls::AppBarButton();
        refresh->Label = "Refresh";
        refresh->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Refresh);
        cbf->SecondaryCommands->SetAt(2, refresh);
    });
    LowBudgetWaitForIdle(ih);

    CommandBarFlyoutTest_VerifyCBF(ih);

    RunOnIslandUIThread(ih, [&]()
    {
        LOG_OUTPUT(L"  > Modifying CommandBarFlyout to a different size.");

        auto refresh = ref new xaml_controls::AppBarButton();
        refresh->Label = "Refresh but waaaaaaaaaaaaaaaaaaaaay wider";
        refresh->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Refresh);
        cbf->SecondaryCommands->SetAt(2, refresh);
    });
    LowBudgetWaitForIdle(ih);

    CommandBarFlyoutTest_VerifyCBF(ih);

    LOG_OUTPUT(L"  > Opening submenu.");
    ih->LeftMouseClick(view);
    LowBudgetWaitForIdle(ih);

    RunOnIslandUIThread(ih, [&]()
    {
        auto contentIslands = ih->GetAllContentIslands();
        VERIFY_ARE_EQUAL(4, contentIslands->Size, "There should be the island, two open windowed popups for the CommandBarFlyout, and one open windowed popup for the submenu.");

        ContentIsland^ submenuContentIsland = safe_cast<ContentIsland^>(contentIslands->GetAt(1));
        VERIFY_IS_NOT_NULL(submenuContentIsland, "The second island should be the submenu's windowed popup.");

        {
            // The nested menu should have a backdrop as well.
            VisualTreeVerifier^ verifier = VisualTreeVerifier::CreateFromVisual(submenuContentIsland->Root);
            verifier
                ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::WindowedPopup_AnimationRootVisual))
                ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::WindowedPopup_SystemBackdropPlacementVisual));
        }

        ContentIsland^ secondaryItemsContentIsland = safe_cast<ContentIsland^>(contentIslands->GetAt(2));
        VERIFY_IS_NOT_NULL(secondaryItemsContentIsland, "The third island should be the CommandBarFlyout's overflow windowed popup.");
        CommandBarFlyoutTest_VerifyCBFOverflowPopup(secondaryItemsContentIsland);

        ContentIsland^ primaryMenuContentIsland = safe_cast<ContentIsland^>(contentIslands->GetAt(3));
        VERIFY_IS_NOT_NULL(primaryMenuContentIsland, "The fourth island should be the CommandBarFlyout's windowed popup.");
        CommandBarFlyoutTest_VerifyCBFPopup(primaryMenuContentIsland);
    });

    LOG_OUTPUT(L"  > Closing nested menu and CommandBarFlyout.");
    ih->LeftMouseClick(sort);
    LowBudgetWaitForIdle(ih);

    RunOnIslandUIThread(ih, [&]()
    {
        LOG_OUTPUT(L"  > Closing CommandBarFlyout.");
        cbf->Hide();
    });
    LowBudgetWaitForIdle(ih);

    // We get an assert during island teardown if we don't do an extra wait here for the popup to dismiss.
    ::Sleep(100);
}

void XamlIslandTests::EnsureWin32SetOnProgrammaticFocusToFocusedElement()
{
    // This test is based on a scenario that came up in File Explorer's AddressBar control.  It has a BreadcrumbBar
    // that, when clicked, focuses the TextBox of an AutoSuggestBox.  It normally works fine, but fails in the case
    // that the TextBox has focus, and then the user moves focus out of the DesktopWindowXamlSource, and then clicks
    // on the BreadcrumbBar.  The app's BreadcrumbBar.PointerPressed handler then calls Focus() on the ASB's TextBox.
    // But it fails because Xaml sees the TextBox already has focus, and neglects to call win32 ::SetFocus on it.
    // We set up a similar Xaml scene here:
    // Island 1:
    //  +-------------------------------------------+
    //  |                     o                     |   << Small button just for initial focus.
    //  |              +---------------+            |
    //  |              |    textBox    |            |
    //  |              +---------------+            |
    //  |              +---------------+            |
    //  |              |   rectangle   |            |   << When clicked, sets focus to textBox.
    //  |              +---------------+            |
    //  +-------------------------------------------+
    //
    // Island 2:
    //  +-------------------------------------------+
    //  |              +---------------+            |
    //  |              | island2Button |            |   << Clicked just to move focus out of island 1.
    //  |              +---------------+            |
    //  +-------------------------------------------+

    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    TextBox^ textBox;
    wf::EventRegistrationToken textBoxGotFocusToken {};
    wf::EventRegistrationToken textBoxLostFocusToken {};
    Event textBoxGotFocusEvent;
    Event textBoxLostFocusEvent;

    Shapes::Rectangle^ rectangle;
    wf::EventRegistrationToken rectanglePointerPressedToken {};

    Button^ island2Button;

    DesktopWindowXamlSource^ dwxs1;
    DesktopWindowXamlSource^ dwxs2;

    LOG_OUTPUT(L"Create island 1...");
    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);
    IslandHelper^ ih2;
    RunOnIslandUIThread(ih1, [&]()
    {
        auto stackPanel = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
            L"  Padding='10' Background='LightGray'>"
            L"  <Button x:Name='buttonWithInitialFocus' Width='10' Height='10'/>"
            L"  <TextBox x:Name='textBox' Width='125' Text='textBox' />"
            L"  <Rectangle x:Name='rectangle' Width='50' Height='50' Fill='Green'/>"
            L"</StackPanel>"));

        textBox = safe_cast<TextBox^>(stackPanel->FindName(L"textBox"));
        rectangle = safe_cast<Shapes::Rectangle^>(stackPanel->FindName(L"rectangle"));

        textBoxGotFocusToken = textBox->GotFocus += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ args){
            LOG_OUTPUT(L"=== textBox GotFocus fired.");
            textBoxGotFocusEvent.Set();
        });

        textBoxLostFocusToken = textBox->LostFocus += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ args){
            LOG_OUTPUT(L"=== textBox LostFocus fired.");
            textBoxLostFocusEvent.Set();
        });

        rectanglePointerPressedToken = rectangle->PointerPressed += ref new PointerEventHandler([&](Platform::Object^ sender, PointerRoutedEventArgs^ args)
        {
            LOG_OUTPUT(L"=== rectangle PointerPressed fired.  Setting focus to textBox.");
            args->Handled = true;
            textBox->Focus(FocusState::Pointer);
        });

        dwxs1 = safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource);
        dwxs1->SiteBridge->MoveAndResize({0,0,200,100});
        dwxs1->Content = stackPanel;

        Microsoft::UI::Content::ContentIslandEnvironment^ contentIslandEnvironment = stackPanel->XamlRoot->ContentIslandEnvironment;
        auto topLevelWindowId = contentIslandEnvironment->AppWindowId;

        LOG_OUTPUT(L"Create island 2...");
        ih2 = IslandHelper::CreateOnCurrentThreadAndWindow(topLevelWindowId);

        auto stackPanel2 = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
            L"  Padding='10' Background='Cyan'>"
            L"  <Button x:Name='island2Button'>island2Button in island2</Button>"
            L"</StackPanel>"));

        island2Button = safe_cast<Button^>(stackPanel2->FindName(L"island2Button"));

        dwxs2 = safe_cast<DesktopWindowXamlSource^>(ih2->DesktopWindowXamlSource);
        dwxs2->SiteBridge->MoveAndResize({0,150,200,50});
        dwxs2->Content = stackPanel2;
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    LOG_OUTPUT(L"> Clicking Rectangle in island1.  This will set focus to the TextBox.");
    ih1->LeftMouseClick(rectangle);
    textBoxGotFocusEvent.WaitForDefault(false);
    LowBudgetWaitForIdle(ih1);
    RunOnIslandUIThread(ih1, [&]()
    {
        VERIFY_IS_TRUE(dwxs1->HasFocus);
        VERIFY_IS_FALSE(dwxs2->HasFocus);
    });

    LOG_OUTPUT(L"> Clicking Button in island2.");
    ih2->LeftMouseClick(island2Button);
    textBoxLostFocusEvent.WaitForDefault(false);
    LowBudgetWaitForIdle(ih1);
    RunOnIslandUIThread(ih1, [&]()
    {
        VERIFY_IS_FALSE(dwxs1->HasFocus);
        VERIFY_IS_TRUE(dwxs2->HasFocus);
    });

    LOG_OUTPUT(L"> Clicking Rectangle in island1 again.");
    textBoxGotFocusEvent.Reset();
    ih1->LeftMouseClick(rectangle);
    textBoxGotFocusEvent.WaitForDefault(false);
    LowBudgetWaitForIdle(ih1);
    RunOnIslandUIThread(ih1, [&]()
    {
        VERIFY_IS_TRUE(dwxs1->HasFocus);
        VERIFY_IS_FALSE(dwxs2->HasFocus);
    });

    RunOnIslandUIThread(ih1, [&]()
    {
        textBox->GotFocus -= textBoxGotFocusToken;
        textBox->LostFocus -= textBoxLostFocusToken;
        rectangle->PointerPressed -= rectanglePointerPressedToken;
    });
    LowBudgetWaitForIdle(ih1);
}

namespace
{
    // Sets LightDismissFocusRestoreKeepsIslandWin32Focus for the lifetime of this object. Must be created and
    // destroyed on the Xaml UI thread.
    // IXamlTestHooks-win.h declares its own opaque RuntimeEnabledFeature inside HostingCoverageXamlTestHooks; the
    // value is passed through the vtable, so the product enum's value is converted to it.
    const auto c_feature = static_cast<HostingCoverageXamlTestHooks::RuntimeFeatureBehavior::RuntimeEnabledFeature>(
        static_cast<int>(RuntimeFeatureBehavior::RuntimeEnabledFeature::LightDismissFocusRestoreKeepsIslandWin32Focus));
    class LightDismissFocusFeatureOverride
    {
    public:
        explicit LightDismissFocusFeatureOverride(bool enabled)
        {
            m_hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
            VERIFY_IS_NOT_NULL(m_hooks.Get(), L"IXamlTestHooks should be available on the Xaml UI thread.");
            if (m_hooks)
            {
                m_hooks->SetRuntimeEnabledFeatureOverride(c_feature, enabled, &m_wasEnabled);
            }
        }

        ~LightDismissFocusFeatureOverride()
        {
            if (m_hooks)
            {
                m_hooks->SetRuntimeEnabledFeatureOverride(c_feature, m_wasEnabled, nullptr);
            }
        }

        LightDismissFocusFeatureOverride(const LightDismissFocusFeatureOverride&) = delete;
        LightDismissFocusFeatureOverride& operator=(const LightDismissFocusFeatureOverride&) = delete;

    private:
        Microsoft::WRL::ComPtr<HostingCoverageXamlTestHooks::IXamlTestHooks> m_hooks;
        bool m_wasEnabled = true;
    };

    // The interface XAML queries on a focused Panel's peer to find the HWND of a hosted non-XAML component (WebView2
    // implements it). Declared here with the name, IID and method of dxaml\xcp\core\inc\IHwndComponentHost.h.
    MIDL_INTERFACE("2EE738F4-402C-4F6E-9F93-DEDD89F09B49")
    IHwndComponentHost : public IUnknown
    {
    public:
        virtual HWND STDMETHODCALLTYPE GetComponentHwnd() = 0;
    };

    // A Panel that hosts an HWND-based component, like WebView2. It is composed over XAML's Panel (the XAML object is
    // the inner, this object the outer), so XAML finds IHwndComponentHost on the element's peer.
    class HwndComponentHostPanel : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix | wrl::InhibitWeakReference>, IHwndComponentHost, wrl::ComposableBase<IInspectable>>
    {
        InspectableClass(L"XamlIslandTests.HwndComponentHostPanel", BaseTrust);

    public:
        HRESULT RuntimeClassInitialize(HWND componentHwnd, Panel^* instance)
        {
            m_componentHwnd = componentHwnd;
            try
            {
                Platform::Object^ factory;
                THROW_IF_FAILED(wf::GetActivationFactory(
                    wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Controls.Panel").Get(),
                    reinterpret_cast<IInspectable**>(&factory)));
                wrl::ComPtr<IInspectable> outerInspectable;
                THROW_IF_FAILED(QueryInterface(IID_PPV_ARGS(&outerInspectable)));
                Platform::Object^ inner;
                auto panel = safe_cast<IPanelFactory^>(factory)->CreateInstance(
                    reinterpret_cast<Platform::Object^>(outerInspectable.Get()),
                    &inner);
                THROW_IF_FAILED(SetComposableBasePointers(reinterpret_cast<IInspectable*>(inner)));
                *instance = panel;
            }
            CATCH_RETURN();
            return S_OK;
        }

        HWND STDMETHODCALLTYPE GetComponentHwnd() override
        {
            return m_componentHwnd;
        }

    private:
        HWND m_componentHwnd = nullptr;
    };
}

void XamlIslandTests::LightDismissDoesNotStealWin32FocusFromSiblingHwnd()
{
    // A DesktopWindowXamlSource is hosted next to a sibling Win32 child HWND in the same top-level window. While a
    // light-dismiss flyout is open in the island, Win32 focus is moved out of the island and the flyout is dismissed.
    // Restoring XAML focus to the element that had it before the flyout opened must not pull Win32 focus back into the
    // island when focus went to the sibling HWND (the top-level window is still active, so the "inactive window" rule
    // doesn't apply). When focus went to the top-level window itself or to no HWND, nothing else can take keyboard
    // input, so the island must take Win32 focus back. With the servicing switch off, the old behavior is kept.
    //  +-----------------------------------+
    //  | island:  [ button ]               |
    //  |-----------------------------------|
    //  | sibling: [ EDIT                 ] |
    //  +-----------------------------------+

    enum class FlyoutKind { NonWindowedFlyout, WindowedFlyout, CommandBarFlyout, MenuFlyoutSubMenu };
    // HiddenSiblingHwnd: Win32 focus is on a hidden HWND, where keystrokes are lost, so it's treated like no HWND.
    enum class FocusTarget { SiblingHwnd, HiddenSiblingHwnd, TopLevelHwnd, NoHwnd };

    struct Scenario
    {
        const wchar_t* name;
        FlyoutKind kind;
        FocusTarget target;
        bool featureEnabled;
    };

    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    DesktopWindowXamlSource^ dwxs;
    Button^ button;
    HWND siblingHwnd = nullptr;

    testHelper.RunOnIslandUIThread([&]()
    {
        dwxs = CreateDesktopWindowXamlSource(testHelper.m_topLevelHwnd, L"button");
        dwxs->SiteBridge->MoveAndResize({0, 0, 300, 150});

        auto stackPanel = ref new StackPanel();
        button = ref new Button();
        button->Name = L"button";
        button->Content = L"button";
        stackPanel->Children->Append(button);
        dwxs->Content = stackPanel;

        siblingHwnd = ::CreateWindowExW(0, L"EDIT", L"sibling", WS_CHILD | WS_VISIBLE | WS_BORDER,
            0, 180, 250, 30, testHelper.m_topLevelHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
        VERIFY_IS_NOT_NULL(siblingHwnd);

        ::SetForegroundWindow(testHelper.m_topLevelHwnd);
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    const auto runScenario = [&](const Scenario& scenario)
    {
        LOG_OUTPUT(L"> Scenario: %s", scenario.name);

        // Win32 focus should end up back in the island unless it was moved to the sibling HWND with the fix enabled.
        const bool expectIslandFocus = (scenario.target != FocusTarget::SiblingHwnd) || !scenario.featureEnabled;

        std::unique_ptr<LightDismissFocusFeatureOverride> featureOverride;
        xaml_primitives::FlyoutBase^ flyout;
        Control^ focusTargetInFlyout;
        MenuFlyoutItem^ subMenuItem;
        auto flyoutOpened = std::make_shared<Event>();
        auto flyoutClosed = std::make_shared<Event>();
        auto subMenuOpened = std::make_shared<Event>();
        wf::EventRegistrationToken openedToken{};
        wf::EventRegistrationToken closedToken{};
        wf::EventRegistrationToken subMenuLoadedToken{};

        testHelper.RunOnIslandUIThread([&]()
        {
            featureOverride = std::make_unique<LightDismissFocusFeatureOverride>(scenario.featureEnabled);

            switch (scenario.kind)
            {
            case FlyoutKind::CommandBarFlyout:
            {
                auto cbf = ref new CommandBarFlyout();
                auto appBarButton = ref new xaml_controls::AppBarButton();
                appBarButton->Label = L"Paste";
                appBarButton->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Paste);
                cbf->PrimaryCommands->Append(appBarButton);
                flyout = cbf;
                break;
            }
            case FlyoutKind::MenuFlyoutSubMenu:
            {
                auto menuFlyout = ref new MenuFlyout();
                auto subItem = ref new MenuFlyoutSubItem();
                subItem->Text = L"subItem";
                subMenuItem = ref new MenuFlyoutItem();
                subMenuItem->Text = L"subMenuItem";
                subItem->Items->Append(subMenuItem);
                menuFlyout->Items->Append(subItem);
                subMenuLoadedToken = subMenuItem->Loaded += ref new RoutedEventHandler(
                    [subMenuOpened](Platform::Object^, RoutedEventArgs^) { subMenuOpened->Set(); });
                focusTargetInFlyout = subItem;
                flyout = menuFlyout;
                break;
            }
            default:
            {
                auto plainFlyout = ref new Flyout();
                auto buttonInFlyout = ref new Button();
                buttonInFlyout->Content = L"buttonInFlyout";
                plainFlyout->Content = buttonInFlyout;
                plainFlyout->ShouldConstrainToRootBounds = (scenario.kind == FlyoutKind::NonWindowedFlyout);
                focusTargetInFlyout = buttonInFlyout;
                flyout = plainFlyout;
                break;
            }
            }

            openedToken = flyout->Opened += ref new EventHandler<Object^>([flyoutOpened](Platform::Object^, Object^) { flyoutOpened->Set(); });
            closedToken = flyout->Closed += ref new EventHandler<Object^>([flyoutClosed](Platform::Object^, Object^) { flyoutClosed->Set(); });

            LOG_OUTPUT(L"  > Focus button, then open the flyout.");
            button->Focus(FocusState::Programmatic);
            flyout->ShowAt(button);
        });
        flyoutOpened->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        if (focusTargetInFlyout)
        {
            testHelper.RunOnIslandUIThread([&]()
            {
                focusTargetInFlyout->Focus(FocusState::Keyboard);
            });
            LowBudgetWaitForIdle(testHelper.m_uiThreadDq);
        }

        if (scenario.kind == FlyoutKind::MenuFlyoutSubMenu)
        {
            LOG_OUTPUT(L"  > Open the submenu with the Right key.");
            SendKeyPresses({ VK_RIGHT });
            subMenuOpened->WaitForDefault();
            LowBudgetWaitForIdle(testHelper.m_uiThreadDq);
            testHelper.RunOnIslandUIThread([&]()
            {
                LOG_OUTPUT(L"  > XAML focused element with the submenu open: %s", FocusedElementName(button->XamlRoot).c_str());
            });
        }

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_TRUE(flyout->IsOpen);
            LOG_OUTPUT(L"  > Foreground=%p TopLevel=%p Focus=%p", ::GetForegroundWindow(), testHelper.m_topLevelHwnd, ::GetFocus());
            // The focus steal only happens while the top-level window is active, so the test is meaningless otherwise.
            VERIFY_ARE_EQUAL(testHelper.m_topLevelHwnd, ::GetForegroundWindow(), L"The top-level window must be foreground.");
            VERIFY_IS_TRUE(dwxs->HasFocus, L"The island must have Win32 focus before it is moved away.");

            switch (scenario.target)
            {
            case FocusTarget::SiblingHwnd:
                LOG_OUTPUT(L"  > Move Win32 focus to the sibling HWND.");
                ::SetFocus(siblingHwnd);
                break;
            case FocusTarget::HiddenSiblingHwnd:
                LOG_OUTPUT(L"  > Hide the sibling HWND, then move Win32 focus to it.");
                ::ShowWindow(siblingHwnd, SW_HIDE);
                ::SetFocus(siblingHwnd);
                break;
            case FocusTarget::TopLevelHwnd:
                LOG_OUTPUT(L"  > Move Win32 focus to the top-level HWND.");
                ::SetFocus(testHelper.m_topLevelHwnd);
                break;
            case FocusTarget::NoHwnd:
                LOG_OUTPUT(L"  > Remove Win32 focus from every HWND.");
                ::SetFocus(nullptr);
                break;
            }
        });

        // Closed fires after any close animation (e.g. CommandBarFlyout's closing storyboard) has completed.
        flyoutClosed->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_FALSE(flyout->IsOpen);
            LOG_OUTPUT(L"  > After dismiss: Focus=%p island HasFocus=%d XAML focus=%s",
                ::GetFocus(), dwxs->HasFocus, FocusedElementName(button->XamlRoot).c_str());

            if (expectIslandFocus)
            {
                VERIFY_IS_TRUE(dwxs->HasFocus, L"The island should take Win32 focus back.");
                VERIFY_ARE_EQUAL(std::wstring(L"button"), FocusedElementName(button->XamlRoot));
            }
            else
            {
                VERIFY_ARE_EQUAL(siblingHwnd, ::GetFocus(), L"Win32 focus should stay on the sibling HWND.");
                VERIFY_IS_FALSE(dwxs->HasFocus);
            }

            LOG_OUTPUT(L"  > Focus the button programmatically; Win32 focus should be in the island.");
            button->Focus(FocusState::Programmatic);
        });
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_TRUE(dwxs->HasFocus);
            VERIFY_ARE_NOT_EQUAL(siblingHwnd, ::GetFocus());
            VERIFY_ARE_EQUAL(std::wstring(L"button"), FocusedElementName(button->XamlRoot));

            flyout->Opened -= openedToken;
            flyout->Closed -= closedToken;
            if (subMenuItem)
            {
                subMenuItem->Loaded -= subMenuLoadedToken;
            }
            if (scenario.target == FocusTarget::HiddenSiblingHwnd)
            {
                ::ShowWindow(siblingHwnd, SW_SHOWNA);
            }
            featureOverride.reset();
            // Release Xaml objects on the UI thread rather than when the lambda's locals go out of scope on the test thread.
            flyout = nullptr;
            focusTargetInFlyout = nullptr;
            subMenuItem = nullptr;
        });
    };

    const Scenario scenarios[] =
    {
        { L"Non-windowed Flyout, focus to sibling HWND",       FlyoutKind::NonWindowedFlyout, FocusTarget::SiblingHwnd,  true },
        { L"Windowed Flyout, focus to sibling HWND",           FlyoutKind::WindowedFlyout,    FocusTarget::SiblingHwnd,  true },
        { L"CommandBarFlyout, focus to sibling HWND",          FlyoutKind::CommandBarFlyout,  FocusTarget::SiblingHwnd,  true },
        { L"MenuFlyout submenu, focus to sibling HWND",        FlyoutKind::MenuFlyoutSubMenu, FocusTarget::SiblingHwnd,  true },
        { L"Windowed Flyout, focus to top-level HWND",         FlyoutKind::WindowedFlyout,    FocusTarget::TopLevelHwnd, true },
        { L"CommandBarFlyout, focus to top-level HWND",        FlyoutKind::CommandBarFlyout,  FocusTarget::TopLevelHwnd, true },
        { L"Non-windowed Flyout, focus to no HWND",            FlyoutKind::NonWindowedFlyout, FocusTarget::NoHwnd,       true },
        { L"Non-windowed Flyout, focus to hidden HWND",        FlyoutKind::NonWindowedFlyout, FocusTarget::HiddenSiblingHwnd, true },
        { L"CommandBarFlyout, focus to hidden HWND",           FlyoutKind::CommandBarFlyout,  FocusTarget::HiddenSiblingHwnd, true },
        { L"Non-windowed Flyout, sibling HWND, switch off",    FlyoutKind::NonWindowedFlyout, FocusTarget::SiblingHwnd,  false },
        { L"CommandBarFlyout, sibling HWND, switch off",       FlyoutKind::CommandBarFlyout,  FocusTarget::SiblingHwnd,  false },
    };

    for (const auto& scenario : scenarios)
    {
        runScenario(scenario);
    }

    testHelper.RunOnIslandUIThread([&]()
    {
        ::DestroyWindow(siblingHwnd);
        button = nullptr;
        CloseObject(dwxs);
        dwxs = nullptr;
    });
    ::Sleep(100);
}

void XamlIslandTests::LightDismissRestoresIslandWin32FocusWhenPopupHadFocus()
{
    // Counterpart to LightDismissDoesNotStealWin32FocusFromSiblingHwnd: when the flyout itself has keyboard focus and
    // is closed programmatically, the focus restore must still take Win32 focus for the island.
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    DesktopWindowXamlSource^ dwxs;
    Button^ button;

    testHelper.RunOnIslandUIThread([&]()
    {
        dwxs = CreateDesktopWindowXamlSource(testHelper.m_topLevelHwnd, L"button");
        dwxs->SiteBridge->MoveAndResize({0, 0, 300, 150});

        auto stackPanel = ref new StackPanel();
        button = ref new Button();
        button->Name = L"button";
        button->Content = L"button";
        stackPanel->Children->Append(button);
        dwxs->Content = stackPanel;

        ::SetForegroundWindow(testHelper.m_topLevelHwnd);
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    const auto runScenario = [&](bool isWindowed, const wchar_t* name)
    {
        LOG_OUTPUT(L"> Scenario: %s", name);

        Flyout^ flyout;
        Button^ buttonInFlyout;
        auto flyoutOpened = std::make_shared<Event>();
        auto flyoutClosed = std::make_shared<Event>();
        wf::EventRegistrationToken openedToken{};
        wf::EventRegistrationToken closedToken{};

        testHelper.RunOnIslandUIThread([&]()
        {
            flyout = ref new Flyout();
            buttonInFlyout = ref new Button();
            buttonInFlyout->Name = L"buttonInFlyout";
            buttonInFlyout->Content = L"buttonInFlyout";
            flyout->Content = buttonInFlyout;
            flyout->ShouldConstrainToRootBounds = !isWindowed;

            openedToken = flyout->Opened += ref new EventHandler<Object^>([flyoutOpened](Platform::Object^, Object^) { flyoutOpened->Set(); });
            closedToken = flyout->Closed += ref new EventHandler<Object^>([flyoutClosed](Platform::Object^, Object^) { flyoutClosed->Set(); });

            LOG_OUTPUT(L"  > Focus button, then open the flyout.");
            button->Focus(FocusState::Programmatic);
            flyout->ShowAt(button);
        });
        flyoutOpened->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            buttonInFlyout->Focus(FocusState::Programmatic);
        });
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_TRUE(flyout->IsOpen);
            VERIFY_ARE_EQUAL(testHelper.m_topLevelHwnd, ::GetForegroundWindow(), L"The top-level window must be foreground.");
            VERIFY_ARE_EQUAL(std::wstring(L"buttonInFlyout"), FocusedElementName(button->XamlRoot));
            LOG_OUTPUT(L"  > Focus=%p island HasFocus=%d", ::GetFocus(), dwxs->HasFocus);

            LOG_OUTPUT(L"  > Hide the flyout while it has focus.");
            flyout->Hide();
        });
        flyoutClosed->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_FALSE(flyout->IsOpen);
            VERIFY_IS_TRUE(dwxs->HasFocus, L"The island should have Win32 focus after the focused flyout closes.");
            VERIFY_ARE_EQUAL(std::wstring(L"button"), FocusedElementName(button->XamlRoot));

            flyout->Opened -= openedToken;
            flyout->Closed -= closedToken;
            flyout = nullptr;
            buttonInFlyout = nullptr;
        });
    };

    runScenario(false /* isWindowed */, L"Non-windowed Flyout");
    runScenario(true /* isWindowed */, L"Windowed Flyout");

    {
        LOG_OUTPUT(L"> Scenario: MenuFlyout submenu closes while it has focus");

        MenuFlyout^ menuFlyout;
        MenuFlyoutSubItem^ subItem;
        MenuFlyoutItem^ subMenuItem;
        auto flyoutOpened = std::make_shared<Event>();
        auto flyoutClosed = std::make_shared<Event>();
        auto subMenuOpened = std::make_shared<Event>();
        auto subMenuClosed = std::make_shared<Event>();
        wf::EventRegistrationToken openedToken{};
        wf::EventRegistrationToken closedToken{};
        wf::EventRegistrationToken loadedToken{};
        wf::EventRegistrationToken unloadedToken{};

        testHelper.RunOnIslandUIThread([&]()
        {
            menuFlyout = ref new MenuFlyout();
            subItem = ref new MenuFlyoutSubItem();
            subItem->Name = L"subItem";
            subItem->Text = L"subItem";
            subMenuItem = ref new MenuFlyoutItem();
            subMenuItem->Name = L"subMenuItem";
            subMenuItem->Text = L"subMenuItem";
            subItem->Items->Append(subMenuItem);
            menuFlyout->Items->Append(subItem);

            openedToken = menuFlyout->Opened += ref new EventHandler<Object^>([flyoutOpened](Platform::Object^, Object^) { flyoutOpened->Set(); });
            closedToken = menuFlyout->Closed += ref new EventHandler<Object^>([flyoutClosed](Platform::Object^, Object^) { flyoutClosed->Set(); });
            loadedToken = subMenuItem->Loaded += ref new RoutedEventHandler([subMenuOpened](Platform::Object^, RoutedEventArgs^) { subMenuOpened->Set(); });
            unloadedToken = subMenuItem->Unloaded += ref new RoutedEventHandler([subMenuClosed](Platform::Object^, RoutedEventArgs^) { subMenuClosed->Set(); });

            button->Focus(FocusState::Programmatic);
            menuFlyout->ShowAt(button);
        });
        flyoutOpened->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            subItem->Focus(FocusState::Keyboard);
        });
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        LOG_OUTPUT(L"  > Open the submenu with the Right key.");
        SendKeyPresses({ VK_RIGHT });
        subMenuOpened->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"subMenuItem"), FocusedElementName(button->XamlRoot));
            LOG_OUTPUT(L"  > Focus=%p island HasFocus=%d", ::GetFocus(), dwxs->HasFocus);
        });

        LOG_OUTPUT(L"  > Close only the submenu with the Left key.");
        SendKeyPresses({ VK_LEFT });
        subMenuClosed->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_TRUE(menuFlyout->IsOpen);
            VERIFY_ARE_EQUAL(std::wstring(L"subItem"), FocusedElementName(button->XamlRoot));
            VERIFY_IS_TRUE(dwxs->HasFocus, L"The island should keep Win32 focus after the focused submenu closes.");

            menuFlyout->Hide();
        });
        flyoutClosed->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_TRUE(dwxs->HasFocus);
            VERIFY_ARE_EQUAL(std::wstring(L"button"), FocusedElementName(button->XamlRoot));

            menuFlyout->Opened -= openedToken;
            menuFlyout->Closed -= closedToken;
            subMenuItem->Loaded -= loadedToken;
            subMenuItem->Unloaded -= unloadedToken;
            menuFlyout = nullptr;
            subItem = nullptr;
            subMenuItem = nullptr;
        });
    }

    testHelper.RunOnIslandUIThread([&]()
    {
        button = nullptr;
        CloseObject(dwxs);
        dwxs = nullptr;
    });
    ::Sleep(100);
}

void XamlIslandTests::LightDismissInXamlWindowDoesNotStealWin32FocusFromSiblingHwnd()
{
    // Same as LightDismissDoesNotStealWin32FocusFromSiblingHwnd, but the content is hosted in a
    // Microsoft.UI.Xaml.Window (whose content is also a XAML island) with a sibling Win32 child HWND.
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    Window^ window;
    Button^ button;
    HWND windowHwnd = nullptr;
    HWND siblingHwnd = nullptr;
    auto buttonLoaded = std::make_shared<Event>();
    wf::EventRegistrationToken buttonLoadedToken{};

    testHelper.RunOnIslandUIThread([&]()
    {
        window = ref new Window();
        auto stackPanel = ref new StackPanel();
        button = ref new Button();
        button->Name = L"button";
        button->Content = L"button";
        buttonLoadedToken = button->Loaded += ref new RoutedEventHandler([buttonLoaded](Platform::Object^, RoutedEventArgs^) { buttonLoaded->Set(); });
        stackPanel->Children->Append(button);
        window->Content = stackPanel;
        window->Activate();

        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId { window->AppWindow->Id.Value }, &windowHwnd));
        siblingHwnd = ::CreateWindowExW(0, L"EDIT", L"sibling", WS_CHILD | WS_VISIBLE | WS_BORDER,
            0, 200, 250, 30, windowHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
        VERIFY_IS_NOT_NULL(siblingHwnd);
        ::SetWindowPos(siblingHwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

        ::SetForegroundWindow(windowHwnd);
    });
    buttonLoaded->WaitForDefault();
    LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

    const auto runScenario = [&](bool useCommandBarFlyout, bool hideSibling, const wchar_t* name)
    {
        LOG_OUTPUT(L"> Scenario: %s", name);

        xaml_primitives::FlyoutBase^ flyout;
        auto flyoutOpened = std::make_shared<Event>();
        auto flyoutClosed = std::make_shared<Event>();
        wf::EventRegistrationToken openedToken{};
        wf::EventRegistrationToken closedToken{};

        testHelper.RunOnIslandUIThread([&]()
        {
            LOG_OUTPUT(L"  > Creating the flyout.");
            if (useCommandBarFlyout)
            {
                auto cbf = ref new CommandBarFlyout();
                auto appBarButton = ref new xaml_controls::AppBarButton();
                appBarButton->Label = L"Paste";
                appBarButton->Icon = ref new xaml_controls::SymbolIcon(xaml_controls::Symbol::Paste);
                cbf->PrimaryCommands->Append(appBarButton);
                flyout = cbf;
            }
            else
            {
                auto plainFlyout = ref new Flyout();
                auto buttonInFlyout = ref new Button();
                buttonInFlyout->Content = L"buttonInFlyout";
                plainFlyout->Content = buttonInFlyout;
                plainFlyout->ShouldConstrainToRootBounds = true;
                flyout = plainFlyout;
            }

            openedToken = flyout->Opened += ref new EventHandler<Object^>([flyoutOpened](Platform::Object^, Object^) { flyoutOpened->Set(); });
            closedToken = flyout->Closed += ref new EventHandler<Object^>([flyoutClosed](Platform::Object^, Object^) { flyoutClosed->Set(); });

            LOG_OUTPUT(L"  > Focus button, then open the flyout.");
            button->Focus(FocusState::Programmatic);
            flyout->ShowAt(button);
            LOG_OUTPUT(L"  > ShowAt returned.");
        });
        flyoutOpened->WaitForDefault();
        LOG_OUTPUT(L"  > Flyout opened.");
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_TRUE(flyout->IsOpen);
            VERIFY_ARE_EQUAL(windowHwnd, ::GetForegroundWindow(), L"The Window must be foreground.");
            VERIFY_IS_TRUE(::IsChild(windowHwnd, ::GetFocus()) && ::GetFocus() != siblingHwnd, L"The Window's content must have Win32 focus.");

            if (hideSibling)
            {
                LOG_OUTPUT(L"  > Hide the sibling HWND, then move Win32 focus to it.");
                ::ShowWindow(siblingHwnd, SW_HIDE);
            }
            else
            {
                LOG_OUTPUT(L"  > Move Win32 focus to the sibling HWND.");
            }
            ::SetFocus(siblingHwnd);
        });
        flyoutClosed->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_FALSE(flyout->IsOpen);
            const HWND focusedHwnd = ::GetFocus();
            LOG_OUTPUT(L"  > After dismiss: Focus=%p XAML focus=%s", focusedHwnd, FocusedElementName(button->XamlRoot).c_str());

            if (hideSibling)
            {
                VERIFY_IS_TRUE(::IsChild(windowHwnd, focusedHwnd) && focusedHwnd != siblingHwnd,
                    L"The Window's content should take Win32 focus back from the hidden HWND.");
                VERIFY_ARE_EQUAL(std::wstring(L"button"), FocusedElementName(button->XamlRoot));
            }
            else
            {
                VERIFY_ARE_EQUAL(siblingHwnd, focusedHwnd, L"Win32 focus should stay on the sibling HWND.");
            }

            button->Focus(FocusState::Programmatic);
        });
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            const HWND focusedHwnd = ::GetFocus();
            VERIFY_IS_TRUE(::IsChild(windowHwnd, focusedHwnd) && focusedHwnd != siblingHwnd,
                L"A later Focus() should take Win32 focus into the Window's content.");

            flyout->Opened -= openedToken;
            flyout->Closed -= closedToken;
            if (hideSibling)
            {
                ::ShowWindow(siblingHwnd, SW_SHOWNA);
            }
            flyout = nullptr;
        });
    };

    runScenario(true /* useCommandBarFlyout */, false /* hideSibling */, L"CommandBarFlyout, focus to sibling HWND");
    runScenario(false /* useCommandBarFlyout */, false /* hideSibling */, L"Flyout, focus to sibling HWND");
    runScenario(false /* useCommandBarFlyout */, true /* hideSibling */, L"Flyout, focus to hidden HWND");

    testHelper.RunOnIslandUIThread([&]()
    {
        button->Loaded -= buttonLoadedToken;
        button = nullptr;
        ::DestroyWindow(siblingHwnd);
        window->Close();
        window = nullptr;
    });
    ::Sleep(100);
}

void XamlIslandTests::LightDismissRestoresIslandWin32FocusFromHostedComponentHwnd()
{
    // A WebView2-like element in a flyout hosts a component HWND and has XAML focus while the component HWND (or a child
    // of it) has Win32 focus. The component hides its HWND only when it's unloaded, which is after CPopup::Close restores
    // focus, so at restore time Win32 focus is on a visible, enabled HWND that is about to be hidden. The restore must
    // take Win32 focus back to the island, or keystrokes would go to the hidden HWND. This must also hold when the
    // component moves Win32 focus between its own windows while it's being disconnected, before the restore.
    //  +-----------------------------------+
    //  | island:  [ button ]  flyout: [P]  |   P = hostPanel (IHwndComponentHost)
    //  |-----------------------------------|
    //  | component HWND: [ child EDIT ]    |   hidden when hostPanel unloads
    //  +-----------------------------------+
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    DesktopWindowXamlSource^ dwxs;
    Button^ button;

    testHelper.RunOnIslandUIThread([&]()
    {
        dwxs = CreateDesktopWindowXamlSource(testHelper.m_topLevelHwnd, L"button");
        dwxs->SiteBridge->MoveAndResize({0, 0, 300, 150});

        auto stackPanel = ref new StackPanel();
        button = ref new Button();
        button->Name = L"button";
        button->Content = L"button";
        stackPanel->Children->Append(button);
        dwxs->Content = stackPanel;

        ::SetForegroundWindow(testHelper.m_topLevelHwnd);
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(100);

    const auto runScenario = [&](bool focusComponentChild, bool moveFocusToChildOnClose, const wchar_t* name)
    {
        LOG_OUTPUT(L"> Scenario: %s", name);

        Flyout^ flyout;
        Panel^ hostPanel;
        HWND componentHwnd = nullptr;
        HWND componentChildHwnd = nullptr;
        // Written by the button's GettingFocus handler on the UI thread during the focus restore; read on the UI thread.
        auto componentVisibleAtRestore = std::make_shared<int>(-1);
        auto focusAtRestore = std::make_shared<HWND>(nullptr);
        auto flyoutOpened = std::make_shared<Event>();
        auto flyoutClosed = std::make_shared<Event>();
        wf::EventRegistrationToken openedToken{};
        wf::EventRegistrationToken closedToken{};
        wf::EventRegistrationToken unloadedToken{};
        wf::EventRegistrationToken gettingFocusToken{};
        wf::EventRegistrationToken losingFocusToken{};

        testHelper.RunOnIslandUIThread([&]()
        {
            componentHwnd = ::CreateWindowExW(0, L"STATIC", L"component", WS_CHILD | WS_VISIBLE,
                0, 180, 250, 40, testHelper.m_topLevelHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
            VERIFY_IS_NOT_NULL(componentHwnd);
            componentChildHwnd = ::CreateWindowExW(0, L"EDIT", L"componentChild", WS_CHILD | WS_VISIBLE | WS_BORDER,
                0, 0, 250, 30, componentHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
            VERIFY_IS_NOT_NULL(componentChildHwnd);

            wrl::ComPtr<HwndComponentHostPanel> host;
            VERIFY_SUCCEEDED(wrl::MakeAndInitialize<HwndComponentHostPanel>(&host, componentHwnd, &hostPanel));
            hostPanel->Name = L"hostPanel";
            hostPanel->IsTabStop = true;
            hostPanel->Width = 100;
            hostPanel->Height = 40;

            // Like WebView2, hide the component HWND when the element is unloaded.
            const HWND hwndToHide = componentHwnd;
            unloadedToken = hostPanel->Unloaded += ref new RoutedEventHandler([hwndToHide](Platform::Object^, RoutedEventArgs^)
            {
                ::ShowWindow(hwndToHide, SW_HIDE);
            });

            const HWND hwndToCheck = componentHwnd;
            gettingFocusToken = button->GettingFocus += ref new TypedEventHandler<UIElement^, GettingFocusEventArgs^>(
                [hwndToCheck, componentVisibleAtRestore, focusAtRestore](UIElement^, GettingFocusEventArgs^)
            {
                *componentVisibleAtRestore = ::IsWindowVisible(hwndToCheck) ? 1 : 0;
                *focusAtRestore = ::GetFocus();
            });

            flyout = ref new Flyout();
            flyout->Content = hostPanel;
            flyout->ShouldConstrainToRootBounds = true;
            openedToken = flyout->Opened += ref new EventHandler<Object^>([flyoutOpened](Platform::Object^, Object^) { flyoutOpened->Set(); });
            closedToken = flyout->Closed += ref new EventHandler<Object^>([flyoutClosed](Platform::Object^, Object^) { flyoutClosed->Set(); });

            LOG_OUTPUT(L"  > Focus button, then open the flyout.");
            button->Focus(FocusState::Programmatic);
            flyout->ShowAt(button);
        });
        flyoutOpened->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_TRUE(hostPanel->Focus(FocusState::Keyboard));
        });
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"hostPanel"), FocusedElementName(button->XamlRoot));
            VERIFY_ARE_EQUAL(testHelper.m_topLevelHwnd, ::GetForegroundWindow(), L"The top-level window must be foreground.");
            VERIFY_IS_TRUE(dwxs->HasFocus, L"The island must have Win32 focus before it moves into the component.");

            const HWND target = focusComponentChild ? componentChildHwnd : componentHwnd;
            LOG_OUTPUT(L"  > Move Win32 focus into the hosted component (%p).", target);
            ::SetFocus(target);
            VERIFY_ARE_EQUAL(target, ::GetFocus());
        });
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_TRUE(flyout->IsOpen, L"Win32 focus moving into the focused element's hosted component must not light-dismiss the flyout.");
            VERIFY_ARE_EQUAL(std::wstring(L"hostPanel"), FocusedElementName(button->XamlRoot));

            if (moveFocusToChildOnClose)
            {
                // The panel loses XAML focus when the flyout's content is removed, which is after the popup records
                // where Win32 focus is and before focus is restored.
                const HWND hwndToFocus = componentChildHwnd;
                losingFocusToken = hostPanel->LosingFocus += ref new TypedEventHandler<UIElement^, LosingFocusEventArgs^>(
                    [hwndToFocus](UIElement^, LosingFocusEventArgs^)
                {
                    ::SetFocus(hwndToFocus);
                });
            }

            LOG_OUTPUT(L"  > Hide the flyout while the hosted component has Win32 focus.");
            flyout->Hide();
        });
        flyoutClosed->WaitForDefault();
        LowBudgetWaitForIdle(testHelper.m_uiThreadDq);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_IS_FALSE(flyout->IsOpen);
            LOG_OUTPUT(L"  > After close: Focus=%p island HasFocus=%d XAML focus=%s componentVisibleAtRestore=%d componentVisible=%d",
                ::GetFocus(), dwxs->HasFocus, FocusedElementName(button->XamlRoot).c_str(),
                *componentVisibleAtRestore, ::IsWindowVisible(componentHwnd));

            VERIFY_ARE_EQUAL(1, *componentVisibleAtRestore, L"The component HWND must still be visible when focus is restored.");
            if (moveFocusToChildOnClose)
            {
                VERIFY_ARE_EQUAL(componentChildHwnd, *focusAtRestore,
                    L"The component must have moved Win32 focus to its child window before focus is restored.");
                hostPanel->LosingFocus -= losingFocusToken;
            }
            VERIFY_IS_FALSE(::IsWindowVisible(componentHwnd), L"The component HWND should be hidden once the element unloads.");
            VERIFY_IS_TRUE(dwxs->HasFocus, L"The island should take Win32 focus back from the hosted component.");
            VERIFY_ARE_EQUAL(std::wstring(L"button"), FocusedElementName(button->XamlRoot));

            flyout->Opened -= openedToken;
            flyout->Closed -= closedToken;
            hostPanel->Unloaded -= unloadedToken;
            button->GettingFocus -= gettingFocusToken;
            ::DestroyWindow(componentHwnd);
            flyout = nullptr;
            hostPanel = nullptr;
        });
    };

    runScenario(false /* focusComponentChild */, false /* moveFocusToChildOnClose */, L"Win32 focus on the component HWND");
    runScenario(true /* focusComponentChild */, false /* moveFocusToChildOnClose */, L"Win32 focus on a child of the component HWND");
    runScenario(false /* focusComponentChild */, true /* moveFocusToChildOnClose */,
        L"Win32 focus moves from the component HWND to its child while the flyout closes");

    testHelper.RunOnIslandUIThread([&]()
    {
        button = nullptr;
        CloseObject(dwxs);
        dwxs = nullptr;
    });
    ::Sleep(100);
}

void XamlIslandTests::StagedFlyoutTest()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    IslandHelper^ ih;

    testHelper.RunOnIslandUIThread([&]()
    {
        ih = IslandHelper::CreateOnCurrentThreadAndNewWindow(m_windowClassAtom);
    });

    Button^ button;
    MenuFlyout^ flyout1;
    MenuFlyoutItem^ item1;
    MenuFlyout^ flyout2;
    MenuFlyoutItem^ item2;
    MenuFlyout^ flyout3;
    MenuFlyoutItem^ item3;

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating tree.");

        DesktopWindowXamlSource^ dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);

        button = ref new Button();
        button->Width = 125;
        button->Height = 50;
        button->Content = L"Button";

        StackPanel^ stackPanel = ref new StackPanel();
        stackPanel->Width = 200;
        stackPanel->Height = 200;
        stackPanel->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0, 0xff, 0));
        stackPanel->Children->Append(button);
        dwxs->Content = stackPanel;
    });

    LowBudgetWaitForIdle(ih);

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating Flyouts.");

        flyout1 = ref new MenuFlyout();
        item1 = ref new MenuFlyoutItem();
        item1->Text = ref new Platform::String(L"Flyout");
        item1->CompositeMode = ElementCompositeMode::SourceOver;    // Give it a comp node
        flyout1->Items->Append(item1);
        flyout1->ShouldConstrainToRootBounds = false;

        flyout2 = ref new MenuFlyout();
        item2 = ref new MenuFlyoutItem();
        item2->Text = ref new Platform::String(L"Staged flyout");
        item2->CompositeMode = ElementCompositeMode::SourceOver;    // Give it a comp node
        flyout2->Items->Append(item2);
        flyout2->ShouldConstrainToRootBounds = false;

        flyout3 = ref new MenuFlyout();
        item3 = ref new MenuFlyoutItem();
        item3->Text = ref new Platform::String(L"Staged flyout 2");
        item3->CompositeMode = ElementCompositeMode::SourceOver;    // Give it a comp node
        flyout3->Items->Append(item3);
        flyout3->ShouldConstrainToRootBounds = false;

        LOG_OUTPUT(L"  > Opening Flyout1.");
        flyout1->ShowAt(button);
    });

    LowBudgetWaitForIdle(ih);

    testHelper.RunOnIslandUIThread([&]()
    {
        VisualTreeVerifier^ verifier = VisualTreeVerifier::CreateFromElement(item1);
        verifier->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual))
            ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_ContentVisual));
        verifier->VerifyChildCount(1);

        LOG_OUTPUT(L"  > Opening Flyout2. It's now staged while Flyout1 closes.");
        flyout2->ShowAt(button);
    });

    LowBudgetWaitForIdle(ih);

    testHelper.RunOnIslandUIThread([&]()
    {
        VisualTreeVerifier^ verifier = VisualTreeVerifier::CreateFromElement(item2);
        verifier->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_PrimaryVisual))
            ->WalkToTaggedChild(static_cast<UINT>(VisualDebugTags::CompNode_ContentVisual));
        verifier->VerifyChildCount(1);

        LOG_OUTPUT(L"  > Opening Flyout3. It's now staged waiting on Flyout2 to close.");
        flyout3->ShowAt(button);

        // Destroy the island immediately. We want it cleaned up by the time flyout2 gets the presenter unloaded event.
        // Naively we'll open the staged flyout3 when flyout2's presenter unloads, but without any islands flyout3's
        // popup will AV when opening.
        ih = nullptr;
    });

    LOG_OUTPUT(L"> Don't crash during teardown.");
}

void XamlIslandTests::CloseWindowSuddenly()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    HWND topLevelHwnd {};
    HWND middleHwnd {};
    DesktopWindowXamlSource^ dwxs1;
    DesktopWindowXamlSource^ dwxs2;

    RunOnIslandUIThread(ih, [&]()
    {
        StackPanel^ stackPanel = ref new StackPanel();
        dwxs1 = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);
        dwxs1->Content = stackPanel;

        auto topLevelWindowId = stackPanel->XamlRoot->ContentIslandEnvironment->AppWindowId;
        ABI::Microsoft::UI::WindowId windowIdAbi { topLevelWindowId.Value };
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(windowIdAbi, &topLevelHwnd));

        middleHwnd = CreateHwnd(2, topLevelHwnd /*parent*/);
        ::SetWindowPos(middleHwnd, NULL, 10, 10, 200, 200, SWP_NOZORDER);
        ABI::Microsoft::UI::WindowId middleWindowId {};
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowIdFromWindow(middleHwnd, &middleWindowId));

        dwxs2 = ref new DesktopWindowXamlSource();
        dwxs2->Initialize(Microsoft::UI::WindowId {middleWindowId.Value });
        dwxs2->Content = CreateControlSubtree("Inner Button");
    });

    LowBudgetWaitForIdle(ih);

    RunOnIslandUIThread(ih, [&]()
    {
        LOG_OUTPUT(L"Destroying middle HWND.");
        DestroyWindow(middleHwnd);
    });
    LowBudgetWaitForIdle(ih);

    RunOnIslandUIThread(ih, [&]()
    {
        LOG_OUTPUT(L"Validate that calling DesktopWindowXamlSource.NavigateFocus when the window has been closed results in a no-op.");
        XamlSourceFocusNavigationResult^ result = dwxs2->NavigateFocus(ref new XamlSourceFocusNavigationRequest(XamlSourceFocusNavigationReason::First));
        VERIFY_IS_FALSE(result->WasFocusMoved);

        VERIFY_IS_FALSE(dwxs2->HasFocus);
    });

    RunOnIslandUIThread(ih, [&]()
    {
        CloseObject(dwxs2);

        CloseObject(dwxs1); // We didn't actually use this one.
    });
    LowBudgetWaitForIdle(ih);
}

void XamlIslandTests::UnrootedAutoSuggestBox()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    IslandHelper^ ih;

    testHelper.RunOnIslandUIThread([&]()
    {
        ih = IslandHelper::CreateOnCurrentThreadAndNewWindow(m_windowClassAtom);
    });

    StackPanel^ disconnected;
    AutoSuggestBox^ asb;

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating tree.");

        DesktopWindowXamlSource^ dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);

        disconnected = ref new StackPanel();
        disconnected->Width = 200;
        disconnected->Height = 200;
        disconnected->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0, 0xff, 0));
        dwxs->Content = disconnected;

        // Put this in the tree to start with so it can run layout and apply its template. This lets the AutoSuggestBox
        // find its suggestion popup. If we keep it out of the tree, the ASB doesn't have a popup and never tries to
        // open anything.
        asb = ref new AutoSuggestBox();
        asb->Margin = xaml::ThicknessHelper::FromLengths(50, 100, 0, 0);
        disconnected->Children->Append(asb);
    });

    LowBudgetWaitForIdle(ih);

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Taking AutoSuggestBox out of the tree.");

        DesktopWindowXamlSource^ dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);
        dwxs->Content = nullptr;
    });

    LowBudgetWaitForIdle(ih);

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Destroy the island.");
        ih = nullptr;
    });

    ::Sleep(50);

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Opening AutoSuggestBox's popup. Don't crash.");

        asb->IsSuggestionListOpen = true;
    });

    ::Sleep(50);
}

void XamlIslandTests::CloseIslandWhileAsbPopupOpening()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    IslandHelper^ ih;

    testHelper.RunOnIslandUIThread([&]()
    {
        ih = IslandHelper::CreateOnCurrentThreadAndNewWindow(m_windowClassAtom);
    });

    StackPanel^ sp;
    AutoSuggestBox^ asb;

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > Creating tree.");

        DesktopWindowXamlSource^ dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);

        sp = ref new StackPanel();
        sp->Width = 200;
        sp->Height = 200;
        sp->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0, 0xff, 0));
        dwxs->Content = sp;

        // Put this in the tree to start with so it can run layout and apply its template. This lets the AutoSuggestBox
        // find its suggestion popup. If we keep it out of the tree, the ASB doesn't have a popup and never tries to
        // open anything.
        asb = ref new AutoSuggestBox();
        asb->Margin = xaml::ThicknessHelper::FromLengths(50, 100, 0, 0);
        sp->Children->Append(asb);
    });

    LowBudgetWaitForIdle(ih);

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"  > opening popup and destroying island.");

        DesktopWindowXamlSource^ dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);
        asb->IsSuggestionListOpen = true;
        ih = nullptr;
    });

    ::Sleep(50);
}

void XamlIslandTests::ValidateUiaAfterVisualTreeReset()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    IslandHelper^ ih;
    DesktopWindowXamlSource^ dwxs;
    HWND dwxsHwnd {};

    testHelper.RunOnIslandUIThread([&]()
    {
        ih = IslandHelper::CreateOnCurrentThreadAndNewWindow(m_windowClassAtom);
    });

    Button^ button1;

    testHelper.RunOnIslandUIThread([&]()
    {
        dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);

        button1 = ref new Button();
        button1->Content = "BeforeButton";
        xaml_automation::AutomationProperties::SetName(button1, ref new Platform::String(L"BeforeButton"));
        dwxs->Content = button1;

        // The WindowId property returns a WindowId type in the Microsoft::UI namespace, but GetWindowFromId from
        // Microsoft.UI.Interop.h requires the type to be in ABI::Microsoft::UI.
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {dwxs->SiteBridge->WindowId.Value},
            &dwxsHwnd));
    });
    LowBudgetWaitForIdle(ih);

    auto findUiaElement = [&](const wchar_t* elementName) -> wrl::ComPtr<IUIAutomationElement> {
        wrl::ComPtr<IUIAutomationElement> automationElement;
        testHelper.RunOnIslandUIThread([&]()
        {
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = elementName;
            uiaInfo.m_AutomationID = elementName;
            uiaInfo.m_cType = UIA_ButtonControlTypeId;

            auto spAutomationClientManager = Automation::AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo, dwxsHwnd);
            spAutomationClientManager->GetCurrentUIAutomationElement(&automationElement);
        });
        return automationElement;
    };

    VERIFY_IS_NOT_NULL(findUiaElement(L"BeforeButton").Get());

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"Set DesktopWindowXamlSource.Content to null.");
        dwxs->Content = nullptr;
    });
    LowBudgetWaitForIdle(ih);

    VERIFY_IS_NULL(findUiaElement(L"BeforeButton").Get());

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"Set DesktopWindowXamlSource.Content to new Button 'AfterButton'.");
        Button^ afterButton = ref new Button();
        afterButton->Content = "AfterButton";
        xaml_automation::AutomationProperties::SetName(afterButton, ref new Platform::String(L"AfterButton"));
        dwxs->Content = afterButton;
    });
    LowBudgetWaitForIdle(ih);

    VERIFY_IS_NULL(findUiaElement(L"BeforeButton").Get());

    LowBudgetWaitForIdle(ih);

    VERIFY_IS_NOT_NULL(findUiaElement(L"AfterButton").Get());

    LowBudgetWaitForIdle(ih);
}

void XamlIslandTests::ValidateIslandCloseDuringUiaInitialization()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    testHelper.RunOnIslandUIThread([&]()
    {
        auto dwxs = CreateDesktopWindowXamlSource(testHelper.m_topLevelHwnd, L"UIA initialization");

        wrl::ComPtr<ABI::Windows::Foundation::IClosable> closable;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(dwxs)->QueryInterface(IID_PPV_ARGS(&closable)));
        auto closeIsland = wil::scope_exit([&] { (void)closable->Close(); });

        HWND islandHwnd{};
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId{ dwxs->SiteBridge->WindowId.Value },
            &islandHwnd));
        VERIFY_IS_NOT_NULL(islandHwnd);

        wrl::ComPtr<IUIAutomation> automation;
        VERIFY_SUCCEEDED(::CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)));

        bool closeInjected = false;
        HRESULT closeResult = E_PENDING;
        UiaLookupIdDetourScope detour;

        g_onXamlIsControlElementLookup = [&]
        {
            closeInjected = true;
            LOG_OUTPUT(L"Closing the island before UiaLookupId returns to CUIAWindow::InitIds.");
            // A synchronous close is not deferred by the PauseNewDispatch in InitIds.
            closeResult = closable->Close();
        };

        // Like a focus-driven accessibility query, a same-thread UIA query makes the island create its
        // UIA window lazily through ContentIsland.AutomationProviderRequested.
        wrl::ComPtr<IUIAutomationElement> root;
        HRESULT queryResult = automation->ElementFromHandle(islandHwnd, &root);
        if (SUCCEEDED(queryResult) && !closeInjected)
        {
            wrl::ComPtr<IUIAutomationCondition> trueCondition;
            wrl::ComPtr<IUIAutomationElement> child;
            queryResult = automation->CreateTrueCondition(&trueCondition);
            if (SUCCEEDED(queryResult))
            {
                queryResult = root->FindFirst(TreeScope_Children, trueCondition.Get(), &child);
            }
        }
        LOG_OUTPUT(L"UIA query returned 0x%08x.", queryResult);

        VERIFY_IS_TRUE(closeInjected, L"The provider request must reach CUIAWindow::InitIds.");
        VERIFY_SUCCEEDED(closeResult);
    });
}

void XamlIslandTests::ValidateUiaConcurrentWithIslandClose()
{
    // Regression test: a re-entrant UIA call (bounding-rect / property fetch)
    // could land in CXamlIslandRoot::GetScreenOffset() during the COM modal
    // pump inside UIADisconnectAllProviders. By the time the pump dispatched
    // the queued call, Dispose() had already nulled m_contentRoot but UIA
    // had not yet been disconnected; the CUIAWindow validator was still
    // valid. The dispatched call therefore reached GetScreenOffset() which
    // dereferenced the null ContentIsland and AV'd.
    //
    // Fix (PR introducing this test):
    //   1. XamlIsland::Close() calls CXamlIslandRoot::DisconnectUIA() at the
    //      *top* of Close, so UIADisconnectAllProviders runs *before*
    //      m_contentRoot is nulled. Any in-flight UIA call dispatched by
    //      that modal pump still sees a live ContentIsland.
    //   2. CUIAWindow::get_BoundingRectangle() returns E_FAIL when the
    //      validator is no longer valid (defense-in-depth against any other
    //      stale-call paths).
    //   3. CXamlIslandRoot::GetScreenOffset() returns { 0, 0 } when the
    //      ContentIsland is already torn down (defense-in-depth).
    //
    // Strategy: spin up a worker thread in an MTA apartment that hammers
    // IUIAutomationElement::get_CurrentBoundingRectangle on the island's
    // root in a tight loop. UIA cross-thread-marshals these calls onto the
    // island UI thread's message queue. When XamlIsland::Close runs and
    // pumps inside UIADisconnectAllProviders, queued calls are drained --
    // pre-fix, at least one of those drained calls lands inside
    // GetScreenOffset with a null ContentIsland and AVs the test process.
    // Post-fix, UIA is disconnected before m_contentRoot is nulled, so the
    // drained calls either complete cleanly or get short-circuited by the
    // validator check. Either way, no AV.
    //
    // We do multiple iterations to amplify the race -- one Close may not be
    // enough to align with the worker, but eight iterations make a pre-fix
    // crash overwhelmingly likely.

    constexpr int IterationCount = 8;

    for (int iter = 0; iter < IterationCount; ++iter)
    {
        LOG_OUTPUT(L"=== ValidateUiaConcurrentWithIslandClose iteration %d ===", iter);

        XamlIslandTestHelper testHelper(this);
        testHelper.EnsureAppOnCurrentThread();
        testHelper.StartAndPrepNewUIThreadWithWindow();

        IslandHelper^ ih;
        DesktopWindowXamlSource^ dwxs;
        HWND dwxsHwnd {};

        testHelper.RunOnIslandUIThread([&]()
        {
            ih = IslandHelper::CreateOnCurrentThreadAndNewWindow(m_windowClassAtom);
        });

        testHelper.RunOnIslandUIThread([&]()
        {
            dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);

            auto sp = ref new StackPanel();
            sp->Width = 300;
            sp->Height = 300;
            sp->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0xff, 0xff));
            for (int i = 0; i < 8; ++i)
            {
                auto btn = ref new Button();
                wchar_t nameBuf[32];
                swprintf_s(nameBuf, L"Btn%d", i);
                Platform::String^ name = ref new Platform::String(nameBuf);
                btn->Content = name;
                xaml_automation::AutomationProperties::SetName(btn, name);
                sp->Children->Append(btn);
            }
            dwxs->Content = sp;

            VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
                ABI::Microsoft::UI::WindowId { dwxs->SiteBridge->WindowId.Value },
                &dwxsHwnd));
        });
        LowBudgetWaitForIdle(ih);

        // Sanity: hwnd was created.
        VERIFY_IS_TRUE(dwxsHwnd != nullptr);

        Event workerReady;
        Event stopWorker;
        LONG totalCalls = 0;
        LONG successfulCalls = 0;
        LONG failedCalls = 0;
        HWND hwndForWorker = dwxsHwnd;

        wil::unique_handle worker = RunOnNewThread([hwndForWorker, &workerReady, &stopWorker,
                                                     &totalCalls, &successfulCalls, &failedCalls]()
        {
            VERIFY_SUCCEEDED(::CoInitializeEx(nullptr, COINIT_MULTITHREADED));

            wrl::ComPtr<IUIAutomation> automation;
            HRESULT hrCreate = ::CoCreateInstance(
                CLSID_CUIAutomation8,
                nullptr,
                CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&automation));
            if (FAILED(hrCreate))
            {
                LOG_OUTPUT(L"  Worker: CoCreateInstance(CUIAutomation8) failed hr=0x%08x", hrCreate);
                workerReady.Set();
                ::CoUninitialize();
                return;
            }

            wrl::ComPtr<IUIAutomationElement> rootElement;
            HRESULT hrEfh = automation->ElementFromHandle(hwndForWorker, &rootElement);
            if (FAILED(hrEfh) || !rootElement)
            {
                LOG_OUTPUT(L"  Worker: ElementFromHandle failed hr=0x%08x", hrEfh);
                workerReady.Set();
                ::CoUninitialize();
                return;
            }

            workerReady.Set();

            while (!stopWorker.HasFired())
            {
                RECT r {};
                HRESULT hr = rootElement->get_CurrentBoundingRectangle(&r);
                ::InterlockedIncrement(&totalCalls);
                if (SUCCEEDED(hr))
                {
                    ::InterlockedIncrement(&successfulCalls);
                }
                else
                {
                    ::InterlockedIncrement(&failedCalls);
                }
            }

            rootElement.Reset();
            automation.Reset();
            ::CoUninitialize();
        });

        workerReady.WaitForDefault();

        // Let the worker hammer for a bit so there are queued calls when
        // Close runs.
        ::Sleep(150);

        // Close the island. Pre-fix: cross-thread UIA calls dispatched by
        // UIADisconnectAllProviders' modal pump can AV in GetScreenOffset.
        testHelper.RunOnIslandUIThread([&]()
        {
            LOG_OUTPUT(L"  Closing DesktopWindowXamlSource (iter %d).", iter);
            CloseObject(dwxs);
        });
        LowBudgetWaitForIdle(ih);

        // Let any racing calls drain, then stop the worker.
        ::Sleep(50);
        stopWorker.Set();
        WaitForSingleObjectWithTimeout(worker);

        LOG_OUTPUT(L"  Iter %d worker calls: total=%d succeeded=%d failed=%d",
            iter,
            static_cast<int>(::InterlockedAdd(&totalCalls, 0)),
            static_cast<int>(::InterlockedAdd(&successfulCalls, 0)),
            static_cast<int>(::InterlockedAdd(&failedCalls, 0)));

        // Sanity: the worker did some work. (If it produced zero calls we'd
        // be racing a no-op, which would weaken this regression test.)
        VERIFY_IS_TRUE(totalCalls > 0, L"Worker should have produced at least one UIA call.");
    }
}

// Issue #11139: a UIA client thread walks the island's UIA tree reading BoundingRectangle, then hit-tests it with
// ElementFromPoint, while the island's UI thread runs in the given apartment. XAML's providers report
// ProviderOptions_UseComThreading and aren't agile, so COM runs these calls on an STA UI thread. When the UI thread is
// in the MTA, COM calls CUIAWindow directly on the client thread, and before the fix
// CUIAWindow::get_BoundingRectangle / ElementProviderFromPoint -> CXamlIslandRoot::GetScreenOffset read the
// thread-affine ContentIsland there and the process failed fast with RPC_E_WRONG_THREAD.
static void RunUiaBoundsQueryFromWorkerThread(
    XamlIslandTests* tests,
    RO_INIT_TYPE uiThreadInitType)
{
    const bool isStaUIThread = (uiThreadInitType == RO_INIT_SINGLETHREADED);

    XamlIslandTestHelper testHelper(tests);
    testHelper.StartAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow(uiThreadInitType);

    IslandHelper^ ih;
    HWND dwxsHwnd {};

    testHelper.RunOnIslandUIThread([&]()
    {
        APTTYPE aptType {};
        APTTYPEQUALIFIER aptQualifier {};
        VERIFY_SUCCEEDED(::CoGetApartmentType(&aptType, &aptQualifier));
        LOG_OUTPUT(L"Island UI thread apartment type: %d", static_cast<int>(aptType));
        VERIFY_ARE_EQUAL(isStaUIThread, aptType == APTTYPE_STA || aptType == APTTYPE_MAINSTA);

        ih = IslandHelper::CreateOnCurrentThreadAndNewWindow(tests->GetWindowClassAtom());
        VERIFY_IS_NOT_NULL(ih);
        auto dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);

        auto sp = ref new StackPanel();
        sp->Width = 300;
        sp->Height = 300;
        sp->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0xff, 0xff));
        auto btn = ref new Button();
        btn->Content = L"Btn";
        sp->Children->Append(btn);
        dwxs->Content = sp;

        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId { dwxs->SiteBridge->WindowId.Value },
            &dwxsHwnd));
    });
    LowBudgetWaitForIdle(ih);
    VERIFY_IS_TRUE(dwxsHwnd != nullptr);

    // The worker is a raw thread, so it only records results; they're verified after the join.
    struct WorkerResults
    {
        HRESULT setupResult = E_PENDING;
        bool workerFinished = false;
        bool allBoundsSucceeded = true;
        bool foundButton = false;
        bool sawEmptyDepth1Bounds = false;
        HRESULT fromPointResult = E_PENDING;
        bool hitIsInXamlIsland = false;
    } results;

    wil::unique_handle worker = RunOnNewThread([dwxsHwnd, &results]()
    {
        results.setupResult = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(results.setupResult)) { return; }
        {
            wrl::ComPtr<IUIAutomation> automation;
            wrl::ComPtr<IUIAutomationElement> root;
            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            results.setupResult = ::CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation));
            if (SUCCEEDED(results.setupResult)) { results.setupResult = automation->ElementFromHandle(dwxsHwnd, &root); }
            if (SUCCEEDED(results.setupResult)) { results.setupResult = automation->get_RawViewWalker(&walker); }

            if (SUCCEEDED(results.setupResult))
            {
                // Walk the raw view depth-first, the way automation clients do, reading each element's bounds.
                std::vector<std::pair<wrl::ComPtr<IUIAutomationElement>, int>> stack;
                stack.emplace_back(root, 0);
                while (!stack.empty())
                {
                    auto [element, depth] = stack.back();
                    stack.pop_back();

                    RECT bounds {};
                    const HRESULT boundsResult = element->get_CurrentBoundingRectangle(&bounds);
                    BSTR name = nullptr;
                    element->get_CurrentName(&name);
                    LOG_OUTPUT(L"Worker: depth %d '%s' BoundingRectangle hr=0x%08x {%d,%d,%d,%d}",
                        depth, name ? name : L"", boundsResult, bounds.left, bounds.top, bounds.right, bounds.bottom);
                    results.allBoundsSucceeded = results.allBoundsSucceeded && SUCCEEDED(boundsResult);
                    results.foundButton = results.foundButton || (name && wcscmp(name, L"Btn") == 0);
                    // Depth 1 is the island's root provider (CUIAWindow) under the bridge hwnd's element.
                    results.sawEmptyDepth1Bounds = results.sawEmptyDepth1Bounds ||
                        (depth == 1 && SUCCEEDED(boundsResult) && ::IsRectEmpty(&bounds));
                    ::SysFreeString(name);

                    if (depth >= 8) { continue; }
                    wrl::ComPtr<IUIAutomationElement> child;
                    walker->GetFirstChildElement(element.Get(), &child);
                    while (child)
                    {
                        stack.emplace_back(child, depth + 1);
                        wrl::ComPtr<IUIAutomationElement> next;
                        walker->GetNextSiblingElement(child.Get(), &next);
                        child = next;
                    }
                }

                RECT windowRect {};
                ::GetWindowRect(dwxsHwnd, &windowRect);
                POINT center { (windowRect.left + windowRect.right) / 2, (windowRect.top + windowRect.bottom) / 2 };
                wrl::ComPtr<IUIAutomationElement> hit;
                results.fromPointResult = automation->ElementFromPoint(center, &hit);
                LOG_OUTPUT(L"Worker: ElementFromPoint(%d,%d) hr=0x%08x", center.x, center.y, results.fromPointResult);

                // The hit element, or one of its ancestors, must come from the island (FrameworkId "XAML").
                for (int level = 0; hit && level < 8 && !results.hitIsInXamlIsland; ++level)
                {
                    BSTR frameworkId = nullptr;
                    hit->get_CurrentFrameworkId(&frameworkId);
                    LOG_OUTPUT(L"Worker: hit level %d FrameworkId '%s'", level, frameworkId ? frameworkId : L"");
                    results.hitIsInXamlIsland = (frameworkId && wcscmp(frameworkId, L"XAML") == 0);
                    ::SysFreeString(frameworkId);

                    wrl::ComPtr<IUIAutomationElement> parent;
                    walker->GetParentElement(hit.Get(), &parent);
                    hit = parent;
                }
            }
        }
        ::CoUninitialize();
        results.workerFinished = true;
    });
    WaitForSingleObjectWithTimeout(worker);

    VERIFY_SUCCEEDED(results.setupResult, L"The UIA client thread must create IUIAutomation and get the island hwnd's element.");
    VERIFY_IS_TRUE(results.workerFinished, L"The UIA client thread must finish its walk and hit test.");

    if (isStaUIThread)
    {
        // COM runs every provider call on the UI thread, so XAML serves the whole tree.
        VERIFY_IS_TRUE(results.foundButton, L"The walk must reach the Button's XAML provider.");
        VERIFY_IS_TRUE(results.allBoundsSucceeded);
        VERIFY_SUCCEEDED(results.fromPointResult);
        VERIFY_IS_TRUE(results.hitIsInXamlIsland, L"ElementFromPoint must return an element in the XAML island.");
    }
    else
    {
        // COM calls the island's CUIAWindow directly on this thread. It must refuse instead of touching the
        // ContentIsland: get_BoundingRectangle fails (UIA reports empty bounds) and ElementProviderFromPoint
        // returns UIA_E_ELEMENTNOTAVAILABLE. Both prove UIA reached XAML's root provider.
        VERIFY_IS_TRUE(results.sawEmptyDepth1Bounds, L"The island's root provider must report empty bounds off the UI thread.");
        VERIFY_ARE_EQUAL(static_cast<HRESULT>(UIA_E_ELEMENTNOTAVAILABLE), results.fromPointResult);
        VERIFY_IS_FALSE(results.foundButton, L"XAML must not serve its element providers off the UI thread.");
    }
    // The process survived, and the island's UI thread still runs.
    testHelper.RunOnIslandUIThread([&]()
    {
        CloseObject(safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource));
    });
    LowBudgetWaitForIdle(ih);
}

void XamlIslandTests::ValidateCrossThreadUiaBoundsWithStaUIThread()
{
    RunUiaBoundsQueryFromWorkerThread(this, RO_INIT_SINGLETHREADED);
}

void XamlIslandTests::ValidateCrossThreadUiaBoundsWithMtaUIThread()
{
    RunUiaBoundsQueryFromWorkerThread(this, RO_INIT_MULTITHREADED);
}

void XamlIslandTests::ValidateCachedUiaProvidersWithMtaUIThread()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.StartAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow(RO_INIT_MULTITHREADED);

    IslandHelper^ ih;
    HWND dwxsHwnd {};
    testHelper.RunOnIslandUIThread([&]()
    {
        APTTYPE apartment {};
        APTTYPEQUALIFIER qualifier {};
        VERIFY_SUCCEEDED(::CoGetApartmentType(&apartment, &qualifier));
        VERIFY_ARE_EQUAL(APTTYPE_MTA, apartment);

        ih = IslandHelper::CreateOnCurrentThreadAndNewWindow(GetWindowClassAtom());
        VERIFY_IS_NOT_NULL(ih);
        auto dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);
        auto button = ref new Button();
        button->Content = L"Cached provider";
        xaml_automation::AutomationProperties::SetName(button, ref new Platform::String(L"Cached provider"));
        dwxs->Content = button;
        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId { dwxs->SiteBridge->WindowId.Value }, &dwxsHwnd));
    });
    LowBudgetWaitForIdle(ih);

    wrl::ComPtr<IUIAutomation> automation;
    wrl::ComPtr<IUIAutomationElement> element;
    wrl::ComPtr<IUIAutomationInvokePattern> invoke;
    testHelper.RunOnIslandUIThread([&]()
    {
        // Automation peers aren't providers. Let UIA obtain XAML's element and pattern providers on their owner thread.
        VERIFY_SUCCEEDED(::CoCreateInstance(
            CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)));
        wrl::ComPtr<IUIAutomationElement> root;
        VERIFY_SUCCEEDED(automation->ElementFromHandle(dwxsHwnd, &root));
        VERIFY_IS_NOT_NULL(root.Get());

        VARIANT nameValue {};
        nameValue.vt = VT_BSTR;
        nameValue.bstrVal = ::SysAllocString(L"Cached provider");
        VERIFY_IS_NOT_NULL(nameValue.bstrVal);
        wrl::ComPtr<IUIAutomationCondition> nameCondition;
        const HRESULT conditionResult = automation->CreatePropertyCondition(UIA_NamePropertyId, nameValue, &nameCondition);
        ::VariantClear(&nameValue);
        VERIFY_SUCCEEDED(conditionResult);
        VERIFY_SUCCEEDED(root->FindFirst(TreeScope_Descendants, nameCondition.Get(), &element));
        VERIFY_IS_NOT_NULL(element.Get(), L"The owner-thread search must reach the Button's XAML provider.");
        VERIFY_SUCCEEDED(element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke)));
        VERIFY_IS_NOT_NULL(invoke.Get());

        Common::AutoBSTR name;
        VERIFY_SUCCEEDED(element->get_CurrentName(name.ReleaseAndGetAddressOf()));
        VERIFY_IS_TRUE(name.Get() && wcscmp(name.Get(), L"Cached provider") == 0);

        SAFEARRAY* runtimeId = nullptr;
        const HRESULT runtimeIdResult = element->GetRuntimeId(&runtimeId);
        const bool hasRuntimeId = runtimeId != nullptr;
        if (runtimeId) { ::SafeArrayDestroy(runtimeId); }
        VERIFY_SUCCEEDED(runtimeIdResult);
        VERIFY_IS_TRUE(hasRuntimeId, L"The cached element must work on its owner thread.");
    });

    struct WorkerResults
    {
        HRESULT initialize = E_PENDING;
        HRESULT name = E_PENDING;
        HRESULT bounds = E_PENDING;
        HRESULT runtimeId = E_PENDING;
        HRESULT invoke = E_PENDING;
        RECT boundingRectangle {};
        bool nameIsEmpty = false;
        bool hasRuntimeId = false;
        bool finished = false;
    } results;

    // Both threads share the MTA. Reuse the client objects so discovery cannot stop at the root's thread guard.
    // Keep owning references alive until the worker joins, then release them on the UI thread.
    wil::unique_handle worker = RunOnNewThread([&]()
    {
        results.initialize = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(results.initialize)) { return; }
        results.bounds = element->get_CurrentBoundingRectangle(&results.boundingRectangle);
        BSTR name = nullptr;
        results.name = element->get_CurrentName(&name);
        results.nameIsEmpty = !name || ::SysStringLen(name) == 0;
        ::SysFreeString(name);
        results.invoke = invoke->Invoke();
        SAFEARRAY* runtimeId = nullptr;
        results.runtimeId = element->GetRuntimeId(&runtimeId);
        // UIA may retain runtime IDs on its client objects; record this without requiring provider rejection.
        results.hasRuntimeId = runtimeId != nullptr;
        if (runtimeId) { ::SafeArrayDestroy(runtimeId); }
        ::CoUninitialize();
        results.finished = true;
    });
    WaitForSingleObjectWithTimeout(worker);

    // Check owner-thread recovery and release the cached providers even when a worker assertion would fail.
    testHelper.RunOnIslandUIThread([&]()
    {
        Common::AutoBSTR name;
        const HRESULT nameResult = element->get_CurrentName(name.ReleaseAndGetAddressOf());
        const bool nameMatches = name.Get() && wcscmp(name.Get(), L"Cached provider") == 0;
        const HRESULT invokeResult = invoke->Invoke();
        invoke.Reset();
        element.Reset();
        automation.Reset();
        VERIFY_SUCCEEDED(nameResult);
        VERIFY_IS_TRUE(nameMatches, L"Rejecting a worker call must not permanently invalidate the provider.");
        VERIFY_SUCCEEDED(invokeResult, L"The cached Invoke pattern must still work on its owner thread.");
    });
    LowBudgetWaitForIdle(ih);
    testHelper.RunOnIslandUIThread([&]()
    {
        CloseObject(safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource));
    });
    LowBudgetWaitForIdle(ih);

    VERIFY_SUCCEEDED(results.initialize);
    VERIFY_IS_TRUE(results.finished);
    LOG_OUTPUT(L"Cached UIA worker: bounds=0x%08x {%d,%d,%d,%d}, name=0x%08x empty=%d, Invoke=0x%08x, runtimeId=0x%08x present=%d",
        results.bounds, results.boundingRectangle.left, results.boundingRectangle.top,
        results.boundingRectangle.right, results.boundingRectangle.bottom,
        results.name, results.nameIsEmpty, results.invoke, results.runtimeId, results.hasRuntimeId);
    // UIA can translate a provider failure into an empty property value; don't require a particular HRESULT.
    VERIFY_IS_TRUE(FAILED(results.bounds) || ::IsRectEmpty(&results.boundingRectangle),
        L"XAML bounds must not be served off-thread.");
    VERIFY_IS_TRUE(FAILED(results.name) || results.nameIsEmpty, L"XAML Name must not be served off-thread.");
    VERIFY_IS_TRUE(FAILED(results.invoke), L"A cached Invoke pattern must not bypass the owner-thread guard.");
}

void XamlIslandTests::ValidateCachedUiaProvidersDuringMtaIslandClose()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.StartAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow(RO_INIT_MULTITHREADED);

    IslandHelper^ ih;
    HWND dwxsHwnd {};
    POINT center {};
    wrl::ComPtr<IUIAutomation> automation;
    wrl::ComPtr<IUIAutomationElement> root;
    wrl::ComPtr<IUIAutomationElement> element;
    wrl::ComPtr<IUIAutomationInvokePattern> invoke;

    auto createIslandAndCacheProviders = [&]()
    {
        testHelper.RunOnIslandUIThread([&]()
        {
            APTTYPE apartment {};
            APTTYPEQUALIFIER qualifier {};
            VERIFY_SUCCEEDED(::CoGetApartmentType(&apartment, &qualifier));
            VERIFY_ARE_EQUAL(APTTYPE_MTA, apartment);

            ih = IslandHelper::CreateOnCurrentThreadAndNewWindow(GetWindowClassAtom());
            VERIFY_IS_NOT_NULL(ih);
            auto dwxs = safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource);
            auto button = ref new Button();
            button->Content = L"Lifecycle provider";
            xaml_automation::AutomationProperties::SetName(button, ref new Platform::String(L"Lifecycle provider"));
            dwxs->Content = button;
            VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
                ABI::Microsoft::UI::WindowId { dwxs->SiteBridge->WindowId.Value }, &dwxsHwnd));
        });
        LowBudgetWaitForIdle(ih);

        testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_SUCCEEDED(::CoCreateInstance(
                CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)));
            wrl::ComPtr<IUIAutomationElement> hwndElement;
            VERIFY_SUCCEEDED(automation->ElementFromHandle(dwxsHwnd, &hwndElement));
            VERIFY_IS_NOT_NULL(hwndElement.Get());
            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));
            // Exercise the island's CUIAWindow, not the bridge HWND's OS provider.
            VERIFY_SUCCEEDED(walker->GetFirstChildElement(hwndElement.Get(), &root));
            VERIFY_IS_NOT_NULL(root.Get());
            Common::AutoBSTR frameworkId;
            VERIFY_SUCCEEDED(root->get_CurrentFrameworkId(frameworkId.ReleaseAndGetAddressOf()));
            VERIFY_IS_TRUE(frameworkId.Get() && wcscmp(frameworkId.Get(), L"XAML") == 0);

            VARIANT nameValue {};
            nameValue.vt = VT_BSTR;
            nameValue.bstrVal = ::SysAllocString(L"Lifecycle provider");
            VERIFY_IS_NOT_NULL(nameValue.bstrVal);
            wrl::ComPtr<IUIAutomationCondition> condition;
            const HRESULT conditionResult = automation->CreatePropertyCondition(UIA_NamePropertyId, nameValue, &condition);
            ::VariantClear(&nameValue);
            VERIFY_SUCCEEDED(conditionResult);
            VERIFY_SUCCEEDED(root->FindFirst(TreeScope_Subtree, condition.Get(), &element));
            VERIFY_IS_NOT_NULL(element.Get());
            VERIFY_SUCCEEDED(element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke)));
            VERIFY_IS_NOT_NULL(invoke.Get());

            Common::AutoBSTR name;
            VERIFY_SUCCEEDED(element->get_CurrentName(name.ReleaseAndGetAddressOf()));
            VERIFY_IS_TRUE(name.Get() && wcscmp(name.Get(), L"Lifecycle provider") == 0);
            RECT bounds {};
            VERIFY_SUCCEEDED(root->get_CurrentBoundingRectangle(&bounds));
            VERIFY_IS_FALSE(::IsRectEmpty(&bounds));
            VERIFY_SUCCEEDED(element->get_CurrentBoundingRectangle(&bounds));
            VERIFY_IS_FALSE(::IsRectEmpty(&bounds));
            RECT windowRect {};
            VERIFY_IS_TRUE(!!::GetWindowRect(dwxsHwnd, &windowRect));
            center = POINT { (windowRect.left + windowRect.right) / 2, (windowRect.top + windowRect.bottom) / 2 };
        });
    };

    for (int iteration = 0; iteration < 3; ++iteration)
    {
        createIslandAndCacheProviders();

        struct WorkerResults
        {
            HRESULT initialize = E_PENDING;
            unsigned int beforeClose = 0;
            unsigned int afterClose = 0;
            unsigned int boundsCalls = 0;
            unsigned int nameCalls = 0;
            unsigned int invokeCalls = 0;
            unsigned int fromPointCalls = 0;
            unsigned int fromPointFailures = 0;
            bool servedBounds = false;
            bool servedName = false;
            bool invoked = false;
            bool releasedAfterClose = false;
            bool finished = false;
        } results;
        Event workerReady;
        Event islandClosed;
        Event queriedAfterClose;
        Event stopWorker;

        wil::unique_handle worker = RunOnNewThread([&]()
        {
            results.initialize = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (SUCCEEDED(results.initialize))
            {
                {
                    // Transfer the only retained client references to the worker. They must be released here
                    // after Close, while UIA disconnects and XAML's window validator has been invalidated.
                    auto workerAutomation = std::move(automation);
                    auto workerRoot = std::move(root);
                    auto workerElement = std::move(element);
                    auto workerInvoke = std::move(invoke);
                    while (!stopWorker.HasFired())
                    {
                        const bool closed = islandClosed.HasFired();
                        for (auto current : { workerRoot.Get(), workerElement.Get() })
                        {
                            RECT bounds {};
                            const HRESULT boundsResult = current->get_CurrentBoundingRectangle(&bounds);
                            ++results.boundsCalls;
                            results.servedBounds = results.servedBounds ||
                                (SUCCEEDED(boundsResult) && !::IsRectEmpty(&bounds));
                            BSTR name = nullptr;
                            const HRESULT nameResult = current->get_CurrentName(&name);
                            ++results.nameCalls;
                            results.servedName = results.servedName ||
                                (SUCCEEDED(nameResult) && name && ::SysStringLen(name) != 0);
                            ::SysFreeString(name);
                        }
                        const HRESULT invokeResult = workerInvoke->Invoke();
                        ++results.invokeCalls;
                        results.invoked = results.invoked || SUCCEEDED(invokeResult);
                        wrl::ComPtr<IUIAutomationElement> hit;
                        const HRESULT fromPointResult = workerAutomation->ElementFromPoint(center, &hit);
                        ++results.fromPointCalls;
                        if (FAILED(fromPointResult)) { ++results.fromPointFailures; }

                        if (closed)
                        {
                            ++results.afterClose;
                            queriedAfterClose.Set();
                        }
                        else
                        {
                            ++results.beforeClose;
                            workerReady.Set();
                        }
                    }
                    results.releasedAfterClose = islandClosed.HasFired();
                }
                ::CoUninitialize();
            }
            // Also unblock the coordinator if COM initialization failed; verify results only after joining.
            workerReady.Set();
            queriedAfterClose.Set();
            results.finished = true;
        });
        auto stopAndJoin = wil::scope_exit([&]()
        {
            stopWorker.Set();
            WaitForSingleObjectWithTimeout(worker);
        });

        workerReady.WaitForDefault();
        // The worker continues querying the retained root, element, and pattern throughout Close.
        testHelper.RunOnIslandUIThread([&]()
        {
            CloseObject(safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource));
        });
        islandClosed.Set();
        queriedAfterClose.WaitForDefault();
        stopWorker.Set();
        WaitForSingleObjectWithTimeout(worker);
        stopAndJoin.release();
        LowBudgetWaitForIdle(ih);
        testHelper.RunOnIslandUIThread([&]()
        {
            // These are normally empty after the transfer; clean up on the owner thread if COM setup failed.
            invoke.Reset();
            element.Reset();
            root.Reset();
            automation.Reset();
            ih = nullptr;
        });

        LOG_OUTPUT(L"Lifecycle UIA worker iteration %d: before=%u after=%u bounds=%u names=%u Invoke=%u FromPoint=%u failed=%u",
            iteration, results.beforeClose, results.afterClose, results.boundsCalls, results.nameCalls,
            results.invokeCalls, results.fromPointCalls, results.fromPointFailures);
        VERIFY_SUCCEEDED(results.initialize);
        VERIFY_IS_TRUE(results.finished);
        VERIFY_IS_TRUE(results.releasedAfterClose, L"Release the cached UIA clients on the worker after island closure.");
        VERIFY_IS_TRUE(results.beforeClose > 0, L"The worker must query live providers before closure.");
        VERIFY_IS_TRUE(results.afterClose > 0, L"The worker must query the retained providers after closure.");
        VERIFY_IS_FALSE(results.servedBounds, L"Worker calls must fail or return empty bounds, including across Close.");
        VERIFY_IS_FALSE(results.servedName, L"Worker calls must fail or return an empty Name, including across Close.");
        VERIFY_IS_FALSE(results.invoked, L"The retained Invoke pattern must reject every worker call.");
    }

    // Repeated disconnection and worker-side release must not poison UIA on this still-running UI thread.
    createIslandAndCacheProviders();
    testHelper.RunOnIslandUIThread([&]()
    {
        const HRESULT invokeResult = invoke->Invoke();
        invoke.Reset();
        element.Reset();
        root.Reset();
        automation.Reset();
        CloseObject(safe_cast<DesktopWindowXamlSource^>(ih->DesktopWindowXamlSource));
        VERIFY_SUCCEEDED(invokeResult, L"A new island must still serve UIA on its owner thread.");
    });
    LowBudgetWaitForIdle(ih);
}

void XamlIslandTests::ValidateDispatcherShutdownModeInIslandsApp()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    LOG_OUTPUT(L"DispatcherShutdownMode should default to OnExplicitShutdown.");
    VERIFY_ARE_EQUAL(DispatcherShutdownMode::OnExplicitShutdown, Application::Current->DispatcherShutdownMode);

    testHelper.StartAndPrepNewUIThreadWithWindow();

    Event dqExitEvent;

    testHelper.GetUIThreadDispatcherQueueController()->DispatcherQueue->ShutdownStarting +=
        ref new TypedEventHandler<DispatcherQueue^,DispatcherQueueShutdownStartingEventArgs^>(
            [&](DispatcherQueue^,DispatcherQueueShutdownStartingEventArgs^){
                LOG_OUTPUT(L"ShutdownStarting raised.");
                dqExitEvent.Set();
        });

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"DispatcherShutdownMode should default to OnExplicitShutdown.");
        VERIFY_ARE_EQUAL(DispatcherShutdownMode::OnExplicitShutdown, Application::Current->DispatcherShutdownMode);

        LOG_OUTPUT(L"Creating Window.");
        Window^ window = ref new Window();
        window->Activate();
        window->Close();
        LOG_OUTPUT(L"Closed Window.");
    });

    LowBudgetWaitForIdle(testHelper.GetUIThreadDispatcherQueueController()->DispatcherQueue);

    // DQ Should still be running.
    VERIFY_IS_FALSE(dqExitEvent.HasFired());

    testHelper.RunOnIslandUIThread([&]()
    {
        Application::Current->DispatcherShutdownMode = DispatcherShutdownMode::OnLastWindowClose;

        // Verify the prop round-trips.
        VERIFY_ARE_EQUAL(DispatcherShutdownMode::OnLastWindowClose, Application::Current->DispatcherShutdownMode);

        LOG_OUTPUT(L"Creating Window 2.");
        Window^ window = ref new Window();
        window->Activate();
        window->Close();
        LOG_OUTPUT(L"Closed Window 2.");
    });

    LOG_OUTPUT(L"The DispatcherQueue on the UI thread should automatically exit.");
    dqExitEvent.WaitForDefault();

    LOG_OUTPUT(L"DispatcherShutdownMode on the test thread should still be the default.");
    VERIFY_ARE_EQUAL(DispatcherShutdownMode::OnExplicitShutdown, Application::Current->DispatcherShutdownMode);

    testHelper.WaitForUIThreadExit();
}

void XamlIslandTests::ValidateDispatcherShutdownModeInDesktopApp()
{
    auto uiThread = RunOnNewThread([this]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

        LOG_OUTPUT(L"Start an Application the way a WinUI Desktop app does.");
        Application::Start(ref new ApplicationInitializationCallback(
            [](ApplicationInitializationCallbackParams^) {
                auto app = ref new Application();
                LOG_OUTPUT(L"DispatcherShutdownMode should default to OnLastWindowClose in this case.");
                VERIFY_ARE_EQUAL(DispatcherShutdownMode::OnLastWindowClose, Application::Current->DispatcherShutdownMode);

                LOG_OUTPUT(L"Exit should do a PostQuitMessage.");
                Application::Current->Exit();
            }));
    });
    WaitForSingleObjectWithTimeout(uiThread);
}

void XamlIslandTests::ValidateExitClosesAllWindowsInDesktopApp()
{
    constexpr int windowCount = 3;
    std::array<HWND, windowCount> hwnds {};
    int windowsVisibleBeforeExit = 0;
    int closedEventCount = 0;
    int closedEventCountAfterExit = -1;
    int windowsAliveAfterExit = -1;
    bool exitQueued = false;

    auto uiThread = RunOnNewThread([&]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

        Application::Start(ref new ApplicationInitializationCallback(
            [&](ApplicationInitializationCallbackParams^) {
                ref new Application();

                auto windows = std::make_shared<std::vector<Window^>>();
                for (int i = 0; i < windowCount; i++)
                {
                    Window^ window = ref new Window();
                    window->Closed += ref new TypedEventHandler<Platform::Object^, WindowEventArgs^>(
                        [&](Platform::Object^, WindowEventArgs^) { closedEventCount++; });
                    window->Activate();

                    HWND hwnd {};
                    if (SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
                        ABI::Microsoft::UI::WindowId { window->AppWindow->Id.Value }, &hwnd)))
                    {
                        hwnds[i] = hwnd;
                    }
                    windows->push_back(window);
                }

                // Call Exit later from the message loop, the way an app does from a button click.
                exitQueued = DispatcherQueue::GetForCurrentThread()->TryEnqueue(ref new DispatcherQueueHandler([&, windows]
                {
                    for (HWND hwnd : hwnds)
                    {
                        if (::IsWindow(hwnd) && ::IsWindowVisible(hwnd))
                        {
                            windowsVisibleBeforeExit++;
                        }
                    }

                    Application::Current->Exit();

                    closedEventCountAfterExit = closedEventCount;
                    windowsAliveAfterExit = 0;
                    for (HWND hwnd : hwnds)
                    {
                        if (::IsWindow(hwnd))
                        {
                            windowsAliveAfterExit++;
                        }
                    }

                    // If Exit left a window open, close it so the message loop ends and the test reports
                    // a failure instead of hanging. This is a no-op for windows that are already closed.
                    for (Window^ window : *windows)
                    {
                        window->Close();
                    }
                }));
                if (!exitQueued)
                {
                    for (Window^ window : *windows)
                    {
                        window->Close();
                    }
                }
            }));
    });
    WaitForSingleObjectWithTimeout(uiThread);

    VERIFY_IS_TRUE(exitQueued);
    LOG_OUTPUT(L"Windows visible before Exit: %d, Closed events during Exit: %d, HWNDs alive after Exit: %d",
        windowsVisibleBeforeExit, closedEventCountAfterExit, windowsAliveAfterExit);
    VERIFY_ARE_EQUAL(windowCount, windowsVisibleBeforeExit);
    VERIFY_ARE_EQUAL(windowCount, closedEventCountAfterExit);
    VERIFY_ARE_EQUAL(0, windowsAliveAfterExit);
}

struct ApplicationBehaviorState
{
    Application^ application = nullptr;
    ResourceDictionary^ resources = nullptr;
    DebugSettings^ debugSettings = nullptr;
    FocusVisualKind focusVisualKind{};
    ApplicationHighContrastAdjustment highContrastAdjustment{};
    ApplicationTheme requestedTheme{};
    bool enableFrameRateCounter{};
    bool failFastOnErrors{};
};

void VerifyApplicationBehaviorAtCoreShutdown(const ApplicationBehaviorState& state)
{
    VERIFY_IS_NULL(Application::Current);

    // Calling Exit when WinUI is already shut down is a no-op
    state.application->Exit();

    //
    // WinUI's Application object is a combination of things that are process-wide, independent of any UI
    // thread (like Xaml metadata, HighContrastAdjustment getter, FocusVisualKind, DebugSettings object,
    // and FailFastOnErrors), and things that are tied to a UI thread (everything else). Confirm that the
    // parts independent of the UI thread still work after shutdown, and the UI-thread-dependent stuff
    // returns RPC_E_WRONG_THREAD.
    //

    VERIFY_ARE_EQUAL(state.highContrastAdjustment, state.application->HighContrastAdjustment);
    VERIFY_ARE_EQUAL(state.focusVisualKind, state.application->FocusVisualKind);
    VERIFY_IS_TRUE(state.debugSettings == state.application->DebugSettings);
    VERIFY_ARE_EQUAL(state.failFastOnErrors, state.debugSettings->FailFastOnErrors);

    auto appXamlUri = ref new Uri(L"ms-appx:///App.xaml");
    VERIFY_THROWS_SPECIFIC_WINRT(
        Application::LoadComponent(state.application, appXamlUri),
        Platform::Exception^,
        [](Platform::Exception^ exception) { return exception->HResult == RPC_E_WRONG_THREAD; });

    VERIFY_THROWS_SPECIFIC_WINRT(
        static_cast<void>(state.application->Resources),
        Platform::Exception^,
        [](Platform::Exception^ exception) { return exception->HResult == RPC_E_WRONG_THREAD; });
    VERIFY_THROWS_SPECIFIC_WINRT(
        static_cast<void>(state.application->DispatcherShutdownMode),
        Platform::Exception^,
        [](Platform::Exception^ exception) { return exception->HResult == RPC_E_WRONG_THREAD; });
    VERIFY_THROWS_SPECIFIC_WINRT(
        static_cast<void>(state.application->RequestedTheme),
        Platform::Exception^,
        [](Platform::Exception^ exception) { return exception->HResult == RPC_E_WRONG_THREAD; });
    VERIFY_THROWS_SPECIFIC_WINRT(
        state.application->RequestedTheme = state.requestedTheme,
        Platform::Exception^,
        [](Platform::Exception^ exception) { return exception->HResult == RPC_E_WRONG_THREAD; });

    const auto newHighContrastAdjustment =
        state.highContrastAdjustment == ApplicationHighContrastAdjustment::Auto
        ? ApplicationHighContrastAdjustment::None
        : ApplicationHighContrastAdjustment::Auto;
    VERIFY_THROWS_SPECIFIC_WINRT(
        state.application->HighContrastAdjustment = newHighContrastAdjustment,
        Platform::Exception^,
        [](Platform::Exception^ exception) { return exception->HResult == RPC_E_WRONG_THREAD; });

    VERIFY_THROWS_SPECIFIC_WINRT(
        static_cast<void>(state.debugSettings->EnableFrameRateCounter),
        Platform::Exception^,
        [](Platform::Exception^ exception) { return exception->HResult == RPC_E_WRONG_THREAD; });
}

void VerifyApplicationBehaviorAfterStartup(ApplicationBehaviorState& state)
{
    auto restartedApplication = Application::Current;
    VERIFY_IS_NOT_NULL(restartedApplication);
    if (restartedApplication == nullptr)
    {
        return;
    }

    VERIFY_IS_TRUE(state.application == restartedApplication);

    auto restartedResources = restartedApplication->Resources;
    VERIFY_IS_NOT_NULL(restartedResources);
    VERIFY_IS_TRUE(state.resources != restartedResources);
    state.resources = restartedResources;

    VERIFY_IS_TRUE(state.debugSettings == restartedApplication->DebugSettings);

    state.enableFrameRateCounter = !state.enableFrameRateCounter;
    state.debugSettings->EnableFrameRateCounter = state.enableFrameRateCounter;
    VERIFY_ARE_EQUAL(state.enableFrameRateCounter, state.debugSettings->EnableFrameRateCounter);
}

void XamlIslandTests::ApplicationBehaviorAtCoreShutdown()
{
    auto uiThread = RunOnNewThread([]()
    {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

        ApplicationBehaviorState state;

        VERIFY_IS_NULL(Application::Current);

        Application::Start(ref new ApplicationInitializationCallback(
            [&](ApplicationInitializationCallbackParams^)
            {
                state.application = ref new Application();

                auto dispatcherQueue = DispatcherQueue::GetForCurrentThread();
                VERIFY_IS_NOT_NULL(dispatcherQueue);
                if (dispatcherQueue == nullptr)
                {
                    ::PostQuitMessage(0);
                    return;
                }

                const bool queued = dispatcherQueue->TryEnqueue(ref new DispatcherQueueHandler([&]
                {
                    auto currentApplication = Application::Current;
                    VERIFY_IS_NOT_NULL(currentApplication);
                    if (currentApplication == nullptr)
                    {
                        ::PostQuitMessage(0);
                        return;
                    }

                    // Queue teardown after asserts
                    currentApplication->Exit();
                    VERIFY_IS_TRUE(state.application == currentApplication);

                    state.resources = state.application->Resources;
                    VERIFY_IS_NOT_NULL(state.resources);
                    state.debugSettings = state.application->DebugSettings;
                    VERIFY_IS_NOT_NULL(state.debugSettings);

                    static_cast<void>(state.application->DispatcherShutdownMode);
                    state.focusVisualKind = state.application->FocusVisualKind;
                    state.highContrastAdjustment = state.application->HighContrastAdjustment;
                    state.requestedTheme = state.application->RequestedTheme;

                    state.enableFrameRateCounter = state.debugSettings->EnableFrameRateCounter;
                    state.failFastOnErrors = state.debugSettings->FailFastOnErrors;
                }));
                VERIFY_IS_TRUE(queued);
                if (!queued)
                {
                    ::PostQuitMessage(0);
                }
            }));

        VerifyApplicationBehaviorAtCoreShutdown(state);

        Application::Start(ref new ApplicationInitializationCallback(
            [&](ApplicationInitializationCallbackParams^)
            {
                auto dispatcherQueue = DispatcherQueue::GetForCurrentThread();
                VERIFY_IS_NOT_NULL(dispatcherQueue);
                if (dispatcherQueue == nullptr)
                {
                    ::PostQuitMessage(0);
                    return;
                }

                const bool queued = dispatcherQueue->TryEnqueue(ref new DispatcherQueueHandler([&]
                {
                    auto restartedApplication = Application::Current;
                    VERIFY_IS_NOT_NULL(restartedApplication);
                    if (restartedApplication == nullptr)
                    {
                        ::PostQuitMessage(0);
                        return;
                    }

                    // Queue teardown after asserts
                    restartedApplication->Exit();

                    VerifyApplicationBehaviorAfterStartup(state);
                }));
                VERIFY_IS_TRUE(queued);
                if (!queued)
                {
                    ::PostQuitMessage(0);
                }
            }));

        VerifyApplicationBehaviorAtCoreShutdown(state);

        auto dispatcherQueueController = DispatcherQueueController::CreateOnCurrentThread();
        auto windowsXamlManager = WindowsXamlManager::InitializeForCurrentThread();
        VERIFY_IS_NOT_NULL(windowsXamlManager);

        VerifyApplicationBehaviorAfterStartup(state);

        dispatcherQueueController->ShutdownQueue();
        VerifyApplicationBehaviorAtCoreShutdown(state);

        CloseObject(windowsXamlManager);
    });
    WaitForSingleObjectWithTimeout(uiThread);
}

// Application.FocusVisualKind is one value per process, but each UI thread's Xaml core keeps its own copy, which backs
// the IsApplicationFocusVisualKindReveal theme resource.
void XamlIslandTests::FocusVisualKindUpdatesEachUIThreadCore()
{
    VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_MULTITHREADED));

    auto isRevealResourceSet = []()
    {
        auto button = safe_cast<Button^>(XamlReader::Load(
            L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"UseSystemFocusVisuals='{ThemeResource IsApplicationFocusVisualKindReveal}'/>"));
        return button->UseSystemFocusVisuals;
    };

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);
    auto ih2 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    RunOnIslandUIThread(ih1, [&]()
    {
        Application::Current->FocusVisualKind = FocusVisualKind::Reveal;
        VERIFY_IS_TRUE(isRevealResourceSet());
    });

    LOG_OUTPUT(L"The other UI thread's core must pick up the value without setting it.");
    LowBudgetWaitForIdle(ih2);
    RunOnIslandUIThread(ih2, [&]()
    {
        VERIFY_IS_TRUE(isRevealResourceSet());
    });

    LOG_OUTPUT(L"A set from a thread without a Xaml core must reach every UI thread's core.");
    Application::Current->FocusVisualKind = FocusVisualKind::HighVisibility;
    LowBudgetWaitForIdle(ih1);
    LowBudgetWaitForIdle(ih2);
    RunOnIslandUIThread(ih1, [&]()
    {
        VERIFY_IS_FALSE(isRevealResourceSet());
    });
    RunOnIslandUIThread(ih2, [&]()
    {
        VERIFY_IS_FALSE(isRevealResourceSet());
    });

    LOG_OUTPUT(L"A core created after the value was set must start from it.");
    Application::Current->FocusVisualKind = FocusVisualKind::Reveal;
    auto ih3 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    RunOnIslandUIThread(ih3, [&]()
    {
        VERIFY_IS_TRUE(isRevealResourceSet());
    });

    ih1 = nullptr;
    ih2 = nullptr;
    ih3 = nullptr;

    ::RoUninitialize();
}

void XamlIslandTests::ValidateCallbackErrorPropagatesInDesktopApp()
{
    // Regression test for Bug 39852717: When the app's ApplicationInitializationCallback
    // fails (e.g. missing assembly, XAML parse error), the error should propagate back
    // from Application.Start() rather than fail-fasting inside Microsoft.UI.Xaml.dll.
    // This matches the UWP path (MainASTAInitialize) which uses IFC, not IFCFAILFAST.

    HRESULT startResult = S_OK;

    auto uiThread = RunOnNewThread([&]() {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

        LOG_OUTPUT(L"Start an Application with a callback that fails.");
        try
        {
            Application::Start(ref new ApplicationInitializationCallback(
                [](ApplicationInitializationCallbackParams^) {
                    LOG_OUTPUT(L"Inside callback - throwing E_FILENOTFOUND to simulate a missing assembly.");
                    throw ref new Platform::COMException(HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
                }));
        }
        catch (Platform::COMException^ e)
        {
            startResult = e->HResult;
            LOG_OUTPUT(L"Application::Start threw exception with hr=0x%08x.", startResult);
        }
    });
    WaitForSingleObjectWithTimeout(uiThread);

    LOG_OUTPUT(L"Verifying Application::Start propagated the error (hr=0x%08x).", startResult);
    VERIFY_ARE_EQUAL(startResult, HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
}

void XamlIslandTests::EffectiveViewportChangedInWindowedPopup()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    IslandHelper^ ih1;

    wf::EventRegistrationToken islandEffectiveViewportChangedToken = {};
    Event islandEffectiveViewportChangedEvent;
    float islandEffectiveViewportWidth = 0;
    float islandEffectiveViewportHeight = 0;
    bool islandEffectiveViewportChangedRaised = false;

    wf::EventRegistrationToken windowedPopupEffectiveViewportChangedToken = {};
    Event windowedPopupEffectiveViewportChangedEvent;
    float windowedPopupEffectiveViewportWidth = 0;
    float windowedPopupEffectiveViewportHeight = 0;
    bool windowedPopupEffectiveViewportChangedRaised = false;

    testHelper.RunOnIslandUIThread([&]()
    {
        LOG_OUTPUT(L"> Make a small island...");
        ih1 = IslandHelper::CreateOnCurrentThreadAndNewWindow(m_windowClassAtom);

        Grid^ rootGrid = ref new Grid();
        rootGrid->Width = 100;
        rootGrid->Height = 50;
        rootGrid->Background = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0, 0xff, 0));
        safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->Content = rootGrid;
        safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource)->SiteBridge->MoveAndResize({ 0, 0, 100, 50 });

        ScrollViewer^ scrollViewer = ref new ScrollViewer();
        rootGrid->Children->Append(scrollViewer);

        Grid^ grid = ref new Grid();
        grid->Width = 1000;
        grid->Height = 1000;
        scrollViewer->Content = grid;

        islandEffectiveViewportChangedToken = grid->EffectiveViewportChanged +=
            ref new ::Windows::Foundation::TypedEventHandler<FrameworkElement^, EffectiveViewportChangedEventArgs^>(
                [&](FrameworkElement^, EffectiveViewportChangedEventArgs^ args)
                {
                    // The EffectiveViewportChanged event in the small island should be clipped by the island size (i.e. be 100x50).
                    // Save the values and VERIFY_IS_TRUE outside the event handler. Failing a VERIFY_IS_TRUE check here
                    // crashes the test (as opposed to just failing the test, which is much faster).
                    islandEffectiveViewportWidth = args->EffectiveViewport.Width;
                    islandEffectiveViewportHeight = args->EffectiveViewport.Height;
                    LOG_OUTPUT(L"  > island ScrollViewer.Content EffectiveViewportChanged, viewport size is %.2f x %.2f", islandEffectiveViewportWidth, islandEffectiveViewportHeight);

                    islandEffectiveViewportChangedRaised = true;
                    islandEffectiveViewportChangedEvent.Set();
                });

        LOG_OUTPUT(L"> With a large windowed popup...");
        Popup^ windowedPopup = ref new Popup();
        windowedPopup->ShouldConstrainToRootBounds = false;
        rootGrid->Children->Append(windowedPopup);

        Grid^ windowedPopupRoot = ref new Grid();
        windowedPopupRoot->Width = 300;
        windowedPopupRoot->Height = 600;
        windowedPopup->Child = windowedPopupRoot;

        ScrollViewer^ popupScrollViewer = ref new ScrollViewer();
        windowedPopupRoot->Children->Append(popupScrollViewer);

        Grid^ popupGrid = ref new Grid();
        popupGrid->Width = 1000;
        popupGrid->Height = 1000;
        popupScrollViewer->Content = popupGrid;

        windowedPopupEffectiveViewportChangedToken = popupGrid->EffectiveViewportChanged +=
            ref new ::Windows::Foundation::TypedEventHandler<FrameworkElement^, EffectiveViewportChangedEventArgs^>(
                [&](FrameworkElement^, EffectiveViewportChangedEventArgs^ args)
                {
                    // The EffectiveViewportChanged event in the windowed popup should not be clipped by the island size (i.e. be 300x600).
                    // Save the values and VERIFY_IS_TRUE outside the event handler. Failing a VERIFY_IS_TRUE check here
                    // crashes the test (as opposed to just failing the test, which is much faster).
                    windowedPopupEffectiveViewportWidth = args->EffectiveViewport.Width;
                    windowedPopupEffectiveViewportHeight = args->EffectiveViewport.Height;
                    LOG_OUTPUT(L"  > popup ScrollViewer.Content EffectiveViewportChanged, viewport size is %.2f x %.2f", windowedPopupEffectiveViewportWidth, windowedPopupEffectiveViewportHeight);

                    windowedPopupEffectiveViewportChangedRaised = true;
                    windowedPopupEffectiveViewportChangedEvent.Set();
                });

        windowedPopup->IsOpen = true;
    });

    // Wait to verify both EffectiveViewportChanged events.
    islandEffectiveViewportChangedEvent.WaitForDefault();
    VERIFY_IS_TRUE(islandEffectiveViewportChangedRaised);
    // The MoveAndResize rect is in screen pixels. If there's a display scale, this viewport will be scaled by the display scale.
    // Use <= to allow for different display scales.
    VERIFY_IS_TRUE(0 < islandEffectiveViewportWidth && islandEffectiveViewportWidth <= 100);
    VERIFY_IS_TRUE(0 < islandEffectiveViewportHeight && islandEffectiveViewportHeight <= 50);

    windowedPopupEffectiveViewportChangedEvent.WaitForDefault();
    VERIFY_IS_TRUE(windowedPopupEffectiveViewportChangedRaised);
    // This viewport comes from the layout size imposed by windowedPopupRoot. That size is in logical pixels so we expect an exact match.
    VERIFY_IS_TRUE(windowedPopupEffectiveViewportWidth == 300);
    VERIFY_IS_TRUE(windowedPopupEffectiveViewportHeight == 600);

}

// This is a regression test for a bug where the UIA FindAll() would not find normal Xaml content in the tree if a windowed popup was open.
void XamlIslandTests::ValidateUiaFindAllWithWindowedPopup()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    auto ih1 = IslandHelper::CreateOnNewUIThreadAndNewWindow(m_windowClassAtom);

    DesktopWindowXamlSource^ desktopWindowXamlSource;
    Button^ buttonInPanel;
    Button^ buttonInPopup;
    Popup^ popup;
    HWND dwxsHwnd{};

    RunOnIslandUIThread(ih1, [&]()
    {
        desktopWindowXamlSource = safe_cast<DesktopWindowXamlSource^>(ih1->DesktopWindowXamlSource);
        auto stackPanel = safe_cast<StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel x:Name='root' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
            L"  Padding='10' >"
            L"  <Popup x:Name='popup' ShouldConstrainToRootBounds='False' >"
            L"    <Border Background='LightBlue'>"
            L"      <Button x:Name='buttonInPopup' AutomationProperties.Name='buttonInPopup' Margin='10' Width='125' Height='50'>buttonInPopup</Button>"
            L"    </Border>"
            L"  </Popup>"
            L"  <Button x:Name='buttonInPanel' AutomationProperties.Name='buttonInPanel' Margin='60' Width='125' Height='50'>buttonInPanel</Button>"
            L"</StackPanel>"));

        buttonInPanel = safe_cast<Button^>(stackPanel->FindName("buttonInPanel"));
        buttonInPopup = safe_cast<Button^>(stackPanel->FindName("buttonInPopup"));
        popup = safe_cast<Popup^>(stackPanel->FindName("popup"));

        desktopWindowXamlSource->Content = stackPanel;

        VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(
            ABI::Microsoft::UI::WindowId {desktopWindowXamlSource->SiteBridge->WindowId.Value},
            &dwxsHwnd));
    });

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(500);

    LowBudgetWaitForIdle(ih1);

    RunOnIslandUIThread(ih1, [&]()
    {
        popup->IsOpen = true;
    });
    LowBudgetWaitForIdle(ih1);

    bool buttonInPanelFound = false;
    bool buttonInPopupFound = false;

    // We specifically run this NOT on Xaml's UI thread.  When run on Xaml's UI thread, the bug doesn't repro.
    {
        wrl::ComPtr<IUIAutomation> automation;

        auto automationClientManager = std::make_shared<Automation::AutomationClient::AutomationClientManager>();
        automationClientManager->GetAutomation(&automation);

        wrl::ComPtr<IUIAutomationElement> windowElement;
        LogThrow_IfFailed(automation->ElementFromHandle(::GetParent(dwxsHwnd), &windowElement));

        auto visitElement = [&buttonInPanelFound, &buttonInPopupFound](const wchar_t* label, IUIAutomationElement* element)
        {
            Common::AutoBSTR currentName;
            Common::AutoBSTR currentClassName;
            element->get_CurrentName(currentName.ReleaseAndGetAddressOf());
            element->get_CurrentClassName(currentClassName.ReleaseAndGetAddressOf());

            LOG_OUTPUT(L"%s: Name='%s' Class='%s'", label, currentName.Get(), currentClassName.Get());

            if (currentName && wcscmp(currentName, L"buttonInPanel") == 0)
            {
                LOG_OUTPUT(L"(found buttonInPanel)");
                buttonInPanelFound = true;
            }
            else if (currentName && wcscmp(currentName, L"buttonInPopup") == 0)
            {
                LOG_OUTPUT(L"(found buttonInPopup)");
                buttonInPopupFound = true;
            }
        };

        visitElement(L"Root", windowElement.Get());

        wrl::ComPtr<IUIAutomationCondition> trueCondition;
        LogThrow_IfFailed(automation->CreateTrueCondition(&trueCondition));

        wrl::ComPtr<IUIAutomationElementArray> children;
        LogThrow_IfFailed(windowElement->FindAll(TreeScope_Descendants, trueCondition.Get(), &children));

        int childCount{};
        LogThrow_IfFailed(children->get_Length(&childCount));
        for (int i=0; i < childCount; ++i)
        {
            wrl::ComPtr<IUIAutomationElement> child;
            LogThrow_IfFailed(children->GetElement(i, &child));
            visitElement(L"Child", child.Get());
        }
    }

    VERIFY_IS_TRUE(buttonInPopupFound);
    VERIFY_IS_TRUE(buttonInPanelFound);
}

ref class MyNavView sealed
    : public Microsoft::UI::Xaml::Controls::NavigationView
{
public:
    MyNavView() {}
    virtual ~MyNavView() { LOG_OUTPUT(L"In MyNavView::~MyNavView");}
};

int GetRefCount(IUnknown* unk)
{
    unk->AddRef();
    return unk->Release();
}

void XamlIslandTests::ValidateNavigationView()
{
    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();

    IUnknown* unk {nullptr};

    LOG_OUTPUT(L"Create MyNavView...");
    {
        auto navView = ref new MyNavView();
        unk = reinterpret_cast<IUnknown*>(navView);

        // Add 3 extra refs, we'll inspect the refcount later.
        unk->AddRef();
        unk->AddRef();
        unk->AddRef();

        navView->SelectedItem = 1;
    }

    int refcount = GetRefCount(unk);
    VERIFY_ARE_EQUAL(3, refcount);

    while (unk->Release() > 0)
    {
        // Release all the extra refs.
    }

    // Short sleep just to allow DWXS to be briefly visible.
    ::Sleep(500);
}

void XamlIslandTests::WinUI3CohabitationWithFakeMuxModule()
{
    VERIFY_IS_NULL(::GetModuleHandleW(L"Microsoft.UI.Xaml.dll"));

    WEX::Common::String deploymentDir;
    VERIFY_SUCCEEDED(WEX::TestExecution::RuntimeParameters::TryGetValue(WEX::TestExecution::RuntimeParameterConstants::c_szTestDeploymentDir, deploymentDir));
    std::wstring baseDir = static_cast<const wchar_t*>(deploymentDir);
    if (!baseDir.empty() && baseDir.back() != L'\\') { baseDir += L'\\'; }

    const std::wstring emptyDllPath = baseDir + L"EmptyDll.dll";
    const std::wstring fakeDir = baseDir + L"fakemux\\";
    const std::wstring fakeMuxPath = fakeDir + L"Microsoft.UI.Xaml.dll";

    ::CreateDirectoryW(fakeDir.c_str(), nullptr);
    VERIFY_IS_TRUE(::CopyFileW(emptyDllPath.c_str(), fakeMuxPath.c_str(), FALSE));

    HMODULE fakeModule = ::LoadLibraryExW(fakeMuxPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    VERIFY_IS_NOT_NULL(fakeModule);
    auto freeFake = wil::scope_exit([&] { ::FreeLibrary(fakeModule); });

    XamlIslandTestHelper testHelper(this);
    testHelper.EnsureAppOnCurrentThread();
    testHelper.StartAndPrepNewUIThreadWithWindow();

    IslandHelper^ islandHelper = nullptr;
    Panel^ rootPanel = nullptr;

    testHelper.RunOnIslandUIThread([&]()
        {
            islandHelper = IslandHelper::CreateOnCurrentThreadAndNewWindow(GetWindowClassAtom());
        });

    testHelper.RunOnIslandUIThread([&]()
        {
            rootPanel = safe_cast<Panel^>(XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
                          xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
                          Background="{ThemeResource ApplicationPageBackgroundThemeBrush}">
                        <TextBlock x:Name="TestText" Text="WinUI3 rendering with fake module loaded"
                                   HorizontalAlignment="Center" VerticalAlignment="Center" />
                    </Grid>)"));

            DesktopWindowXamlSource^ dwxs = safe_cast<DesktopWindowXamlSource^>(islandHelper->DesktopWindowXamlSource);
            dwxs->Content = rootPanel;
        });

    LowBudgetWaitForIdle(islandHelper);

    testHelper.RunOnIslandUIThread([&]()
        {
            auto textBlock = safe_cast<TextBlock^>(rootPanel->FindName("TestText"));
            VERIFY_IS_NOT_NULL(textBlock);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"WinUI3 rendering with fake module loaded"), textBlock->Text);
        });
}

void XamlIslandTests::BasicHwndlessIslandTest()
{
    XamlIslandTestHelper testHelper(this);
    auto [islandHelper, xamlIsland] = testHelper.StartStandardHwndlessXamlIslandTest();

    Event childRootLoaded;

    testHelper.RunOnIslandUIThread([&]()
        {
            auto childRoot = safe_cast<Panel^>(XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" VerticalAlignment="Stretch" HorizontalAlignment="Stretch">
                        <TextBlock Text="HWND-less island" />
                    </Grid>)"));

            childRoot->Loaded += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ e)
                {
                    LOG_OUTPUT(L"Child root loaded.");
                    childRootLoaded.Set();
                });

            xamlIsland->Content = childRoot;
        });

    childRootLoaded.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);
}

void XamlIslandTests::ContentRendersInHwndlessIslands()
{
    XamlIslandTestHelper testHelper(this);
    auto [islandHelper, xamlIsland] = testHelper.StartStandardHwndlessXamlIslandTest();

    Grid^ childRoot = nullptr;
    Event childRootLoaded;

    testHelper.RunOnIslandUIThread([&]()
        {
            childRoot = safe_cast<Grid^>(XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" VerticalAlignment="Stretch" HorizontalAlignment="Stretch">
                        <StackPanel>
                            <TextBlock Text="HWND-less island" />
                            <TextBox Text="A text box" />
                            <Button Content="A button" />
                        </StackPanel>
                    </Grid>)"));

            childRoot->Loaded += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ e)
                {
                    LOG_OUTPUT(L"Child root loaded.");
                    childRootLoaded.Set();
                });

            xamlIsland->Content = childRoot;
        });

    childRootLoaded.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    RunOnIslandUIThread(islandHelper, [&]()
    {
        VisualTreeVerifier^ verifier = VisualTreeVerifier::CreateFromVisual(childRoot->XamlRoot->ContentIsland->Root);
        verifier->WalkToChildAtIndex(0, 1);
        verifier->VerifyVisualOffset(0, 0);
        verifier->VerifyVisualSize(284, 261);
    });
}

void XamlIslandTests::KeyboardInputWorksInHwndlessIslands()
{
    XamlIslandTestHelper testHelper(this);
    auto [islandHelper, xamlIsland] = testHelper.StartStandardHwndlessXamlIslandTest();

    Event childRootLoaded;
    TextBox^ textBox = nullptr;

    testHelper.RunOnIslandUIThread([&]()
        {
            auto childRoot = safe_cast<Panel^>(XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" VerticalAlignment="Stretch" HorizontalAlignment="Stretch">
                        <TextBox x:Name="TheTextBox" />
                    </Grid>)"));

            textBox = safe_cast<TextBox^>(childRoot->FindName(L"TheTextBox"));

            childRoot->Loaded += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ e)
                {
                    LOG_OUTPUT(L"Child root loaded.");
                    childRootLoaded.Set();
                });

            xamlIsland->Content = childRoot;
        });

    childRootLoaded.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    Event textBoxGotFocus;

    testHelper.RunOnIslandUIThread([&]()
        {
            textBox->GotFocus += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ e)
                {
                    LOG_OUTPUT(L"TextBox got focus.");
                    textBoxGotFocus.Set();
                });

            textBox->Focus(xaml::FocusState::Programmatic);
        });

    textBoxGotFocus.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    Event textBoxInputComplete;
    int textChangeCount = 0;

    testHelper.RunOnIslandUIThread([&]()
        {
            textBox->TextChanged += ref new Controls::TextChangedEventHandler([&](Platform::Object^ sender, Controls::TextChangedEventArgs^ e)
                {
                    LOG_OUTPUT(L"TextBox text changed.");
                    textChangeCount++;

                    if (textChangeCount == 5)
                    {
                        textBoxInputComplete.Set();
                    }
                });
        });

    SendKeyPresses({ 'H', 'E', 'L', 'L', 'O' });

    textBoxInputComplete.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    testHelper.RunOnIslandUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"hello"), textBox->Text);
            textBoxInputComplete.Set();
        });
}

void XamlIslandTests::PointerInputWorksInHwndlessIslands()
{
    XamlIslandTestHelper testHelper(this);
    auto [islandHelper, xamlIsland] = testHelper.StartStandardHwndlessXamlIslandTest();

    Event childRootLoaded;
    Button^ button = nullptr;
    Event buttonClicked;

    testHelper.RunOnIslandUIThread([&]()
        {
            auto childRoot = safe_cast<Panel^>(XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" VerticalAlignment="Stretch" HorizontalAlignment="Stretch">
                        <Button x:Name="TheButton" Content="Click me" />
                    </Grid>)"));

            button = safe_cast<Button^>(childRoot->FindName(L"TheButton"));

            button->Click += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ e)
                {
                    LOG_OUTPUT(L"Button clicked.");
                    buttonClicked.Set();
                });

            childRoot->Loaded += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ e)
                {
                    LOG_OUTPUT(L"Child root loaded.");
                    childRootLoaded.Set();
                });

            xamlIsland->Content = childRoot;
        });

    childRootLoaded.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    islandHelper->LeftMouseClick(button);

    buttonClicked.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);
}

void XamlIslandTests::PopupsWorkInHwndlessIslands()
{
    XamlIslandTestHelper testHelper(this);
    auto [islandHelper, xamlIsland] = testHelper.StartStandardHwndlessXamlIslandTest();

    Event childRootLoaded;
    Button^ windowlessFlyoutButton = nullptr;
    Button^ windowedFlyoutButton = nullptr;
    Event windowlessFlyoutOpened;
    Event windowlessFlyoutClosed;
    Event windowedFlyoutOpened;
    Event windowedFlyoutClosed;

    testHelper.RunOnIslandUIThread([&]()
        {
            auto childRoot = safe_cast<Panel^>(XamlReader::Load(
                LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" VerticalAlignment="Stretch" HorizontalAlignment="Stretch">
                        <StackPanel>
                            <Button x:Name="WindowlessFlyoutButton" Content="Click to open windowless flyout">
                                <Button.Flyout>
                                    <Flyout x:Name="WindowlessFlyout">
                                        <TextBlock Text="Flyout content" />
                                    </Flyout>
                                </Button.Flyout>
                            </Button>
                            <Button x:Name="WindowedFlyoutButton" Content="Click to open windowed flyout">
                                <Button.Flyout>
                                    <MenuFlyout x:Name="WindowedFlyout">
                                        <MenuFlyoutItem Text="Item 1" />
                                        <MenuFlyoutItem Text="Item 2" />
                                        <MenuFlyoutItem Text="Item 3" />
                                    </MenuFlyout>
                                </Button.Flyout>
                            </Button>
                        </StackPanel>
                    </Grid>)"));

            windowlessFlyoutButton = safe_cast<Button^>(childRoot->FindName(L"WindowlessFlyoutButton"));
            windowedFlyoutButton = safe_cast<Button^>(childRoot->FindName(L"WindowedFlyoutButton"));
            auto windowlessFlyout = safe_cast<Flyout^>(childRoot->FindName(L"WindowlessFlyout"));
            auto windowedFlyout = safe_cast<MenuFlyout^>(childRoot->FindName(L"WindowedFlyout"));

            childRoot->Loaded += ref new RoutedEventHandler([&](Platform::Object^ sender, RoutedEventArgs^ e)
                {
                    LOG_OUTPUT(L"Child root loaded.");
                    childRootLoaded.Set();
                });

            windowlessFlyout->Opened += ref new EventHandler<Object^>([&](Platform::Object^ sender, Object^ e)
                {
                    LOG_OUTPUT(L"Windowless flyout opened.");
                    windowlessFlyoutOpened.Set();
                });

            windowlessFlyout->Closed += ref new EventHandler<Object^>([&](Platform::Object^ sender, Object^ e)
                {
                    LOG_OUTPUT(L"Windowless flyout closed.");
                    windowlessFlyoutClosed.Set();
                });

            windowedFlyout->Opened += ref new EventHandler<Object^>([&](Platform::Object^ sender, Object^ e)
                {
                    LOG_OUTPUT(L"Windowed flyout opened.");
                    windowedFlyoutOpened.Set();
                });

            windowedFlyout->Closed += ref new EventHandler<Object^>([&](Platform::Object^ sender, Object^ e)
                {
                    LOG_OUTPUT(L"Windowed flyout closed.");
                    windowedFlyoutClosed.Set();
                });

            xamlIsland->Content = childRoot;
        });

    childRootLoaded.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    islandHelper->LeftMouseClick(windowlessFlyoutButton);

    windowlessFlyoutOpened.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    islandHelper->LeftMouseClick(windowlessFlyoutButton);

    windowlessFlyoutClosed.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    islandHelper->LeftMouseClick(windowedFlyoutButton);

    windowedFlyoutOpened.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);

    islandHelper->LeftMouseClick(windowedFlyoutButton);

    windowedFlyoutClosed.WaitForDefault();
    LowBudgetWaitForIdle(islandHelper);
}

} // namespace Microsoft::UI::Xaml::Tests::Foundation::Hosting
