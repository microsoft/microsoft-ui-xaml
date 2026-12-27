// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlIslandRootLifecycleIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <IslandCoreTestHelpers.h>
#include <detours.h>
#include <atomic>
#include <cmath>
#include <memory>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace IslandCoreTestHelpers;

#pragma warning(disable:4698) // ContentIsland.Connected/Disconnected are experimental members.

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    // A plain custom Panel: its core object reports the Panel type, the type XAML's hosted-HWND focus exception checks.
    ref class IslandFocusLossTestPanel sealed : public xaml_controls::Panel
    {
    };

    namespace
    {
        namespace content = Microsoft::UI::Content;

        template <typename TPredicate>
        bool WaitUntil(const TPredicate& predicate, DWORD timeoutMs = 5000)
        {
            const ULONGLONG deadline = ::GetTickCount64() + timeoutMs;
            for (;;)
            {
                TestServices::WindowHelper->WaitForIdle();
                if (predicate())
                {
                    return true;
                }
                const ULONGLONG now = ::GetTickCount64();
                if (now >= deadline)
                {
                    return false;
                }
                ::Sleep(static_cast<DWORD>((std::min<ULONGLONG>)(100, deadline - now)));
            }
        }

        // RegGetValueW detour: XAML reads HKCU ...\Personalize\AppsUseLightTheme to find the system theme.
        decltype(&::RegGetValueW) s_trueRegGetValueW = ::RegGetValueW;
        std::atomic<DWORD> s_appsUseLightTheme{ 0 };

        LSTATUS WINAPI DetouredRegGetValueW(HKEY hkey, LPCWSTR subKey, LPCWSTR value, DWORD flags, LPDWORD type, PVOID data, LPDWORD dataSize)
        {
            if (value && wcscmp(value, L"AppsUseLightTheme") == 0 && data && dataSize && *dataSize >= sizeof(DWORD))
            {
                *static_cast<DWORD*>(data) = s_appsUseLightTheme.load();
                *dataSize = sizeof(DWORD);
                if (type)
                {
                    *type = REG_DWORD;
                }
                return ERROR_SUCCESS;
            }
            return s_trueRegGetValueW(hkey, subKey, value, flags, type, data, dataSize);
        }

        LONG UpdateRegGetValueDetour(bool attach)
        {
            LONG result = ::DetourTransactionBegin();
            if (result == NO_ERROR)
            {
                ::DetourUpdateThread(::GetCurrentThread());
                result = attach
                    ? ::DetourAttach(reinterpret_cast<PVOID*>(&s_trueRegGetValueW), reinterpret_cast<PVOID>(DetouredRegGetValueW))
                    : ::DetourDetach(reinterpret_cast<PVOID*>(&s_trueRegGetValueW), reinterpret_cast<PVOID>(DetouredRegGetValueW));
                const LONG commit = (result == NO_ERROR) ? ::DetourTransactionCommit() : ::DetourTransactionAbort();
                if (result == NO_ERROR)
                {
                    result = commit;
                }
            }
            return result;
        }
    }

    bool XamlIslandRootLifecycleIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlIslandRootLifecycleIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlIslandRootLifecycleIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlIslandRootLifecycleIntegrationTests::VerifyHostedIslandSurvivesSiteLinkDisconnect()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Border^ host = nullptr;
        auto releaseHost = ReleaseOnUIThreadNoThrow([&]() { host = nullptr; });
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            host = ref new xaml_controls::Border();
            host->Width = 240;
            host->Height = 96;
            root->Children->Append(host);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto connected = std::make_shared<std::atomic<int>>(0);
        auto disconnected = std::make_shared<std::atomic<int>>(0);
        xaml::XamlIsland^ island = nullptr;
        content::ContentIsland^ contentIsland = nullptr;
        content::ChildSiteLink^ link = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::Grid^ islandRoot = nullptr;
        xaml::XamlRoot^ islandXamlRoot = nullptr;
        xaml::XamlRoot^ mainXamlRoot = nullptr;
        wf::EventRegistrationToken connectedToken = {}, disconnectedToken = {};

        auto closeAll = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    try
                    {
                        if (contentIsland)
                        {
                            contentIsland->Connected -= connectedToken;
                            contentIsland->Disconnected -= disconnectedToken;
                        }
                        if (island)
                        {
                            island->Content = nullptr;
                            delete island; // IClosable.Close; never touch the island afterwards.
                        }
                    }
                    catch (...) { LOG_OUTPUT(L"Cleanup: closing the island failed."); }
                    try { if (link) { delete link; } } catch (...) { LOG_OUTPUT(L"Cleanup: closing the link failed."); }
                    island = nullptr; contentIsland = nullptr; link = nullptr;
                    button = nullptr; islandRoot = nullptr; islandXamlRoot = nullptr; mainXamlRoot = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the hosted island failed.");
            }
        });

        bool connectedAfterConnect = false;
        RunOnUIThread([&]()
        {
            island = ref new xaml::XamlIsland();
            contentIsland = island->ContentIsland;
            connectedToken = contentIsland->Connected += ref new wf::EventHandler<content::ContentIsland^>(
                [connected](Platform::Object^, content::ContentIsland^) { ++(*connected); });
            disconnectedToken = contentIsland->Disconnected += ref new wf::EventHandler<content::ContentIsland^>(
                [disconnected](Platform::Object^, content::ContentIsland^) { ++(*disconnected); });

            button = ref new xaml_controls::Button();
            button->Content = L"1";
            button->HorizontalAlignment = xaml::HorizontalAlignment::Stretch;
            button->VerticalAlignment = xaml::VerticalAlignment::Stretch;
            islandRoot = ref new xaml_controls::Grid();
            islandRoot->Children->Append(button);
            island->Content = islandRoot;

            auto visual = safe_cast<Microsoft::UI::Composition::ContainerVisual^>(xaml_hosting::ElementCompositionPreview::GetElementVisual(host));
            link = content::ChildSiteLink::Create(host->XamlRoot->ContentIsland, visual);
            link->Connect(contentIsland);
            link->ActualSize = host->ActualSize;
            connectedAfterConnect = contentIsland->IsConnected;
            mainXamlRoot = host->XamlRoot;
        });
        TestServices::WindowHelper->WaitForIdle();

        double width = 0, height = 0;
        RunOnUIThread([&]() { width = button->ActualWidth; height = button->ActualHeight; islandXamlRoot = button->XamlRoot; });
        VERIFY_IS_NOT_NULL(islandXamlRoot);
        LOG_OUTPUT(L"connectedAfterConnect=%d connected=%d disconnected=%d size=%.1fx%.1f", connectedAfterConnect, connected->load(), disconnected->load(), width, height);
        VERIFY_IS_TRUE(connectedAfterConnect);
        VERIFY_ARE_EQUAL(1, connected->load());
        VERIFY_ARE_EQUAL(0, disconnected->load());
        VERIFY_ARE_EQUAL(240.0, width);
        VERIFY_ARE_EQUAL(96.0, height);

        // Distinct non-default last-input states on both roots; only the disconnected island must drop its own.
        TestServices::WindowHelper->SetLastInputMethod(test_infra::LastInputDeviceType::Keyboard, islandXamlRoot);
        TestServices::WindowHelper->SetLastInputMethod(test_infra::LastInputDeviceType::Mouse, mainXamlRoot);
        VERIFY_ARE_EQUAL(test_infra::LastInputDeviceType::Keyboard, TestServices::WindowHelper->GetLastInputMethod(islandXamlRoot));
        VERIFY_ARE_EQUAL(test_infra::LastInputDeviceType::Mouse, TestServices::WindowHelper->GetLastInputMethod(mainXamlRoot));

        LOG_OUTPUT(L"Close the link while the island stays alive.");
        bool connectedAfterClose = true;
        RunOnUIThread([&]()
        {
            delete link;
            link = nullptr;
            connectedAfterClose = contentIsland->IsConnected;
        });
        const bool disconnectedInTime = WaitUntil([disconnected]() { return disconnected->load() >= 1; });

        bool sameContentIsland = false, sameContent = false, sameXamlRoot = false;
        RunOnUIThread([&]()
        {
            sameContentIsland = SameObject(island->ContentIsland, contentIsland);
            sameContent = SameObject(island->Content, islandRoot);
            sameXamlRoot = SameObject(button->XamlRoot, islandXamlRoot);
        });
        const auto islandInputAfter = TestServices::WindowHelper->GetLastInputMethod(islandXamlRoot);
        const auto mainInputAfter = TestServices::WindowHelper->GetLastInputMethod(mainXamlRoot);
        LOG_OUTPUT(L"connectedAfterClose=%d connected=%d disconnected=%d islandInput=%d mainInput=%d", connectedAfterClose, connected->load(), disconnected->load(),
            static_cast<int>(islandInputAfter), static_cast<int>(mainInputAfter));
        VERIFY_IS_FALSE(connectedAfterClose);
        VERIFY_IS_TRUE(disconnectedInTime);
        VERIFY_ARE_EQUAL(1, disconnected->load());
        VERIFY_ARE_EQUAL(1, connected->load());
        VERIFY_ARE_EQUAL(test_infra::LastInputDeviceType::None, islandInputAfter);
        VERIFY_ARE_EQUAL(test_infra::LastInputDeviceType::Mouse, mainInputAfter);
        VERIFY_IS_TRUE(sameContentIsland);
        VERIFY_IS_TRUE(sameContent);
        VERIFY_IS_TRUE(sameXamlRoot);
    }

    void XamlIslandRootLifecycleIntegrationTests::VerifyRtlBridgeOverrideIsForcedBackToLtr()
    {
        TestCleanupWrapper cleanup;
        LoadMainWindowContent([]() { return ref new xaml_controls::Grid(); });

        IslandHost host;
        auto closeAll = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    try
                    {
                        if (host.source && host.source->SiteBridge)
                        {
                            host.source->SiteBridge->LayoutDirectionOverride = ref new Platform::Box<content::ContentLayoutDirection>(content::ContentLayoutDirection::LeftToRight);
                        }
                    }
                    catch (...) { LOG_OUTPUT(L"Cleanup: restoring the bridge layout direction failed."); }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring the bridge layout direction failed.");
            }
            CloseIslandHostNoThrow(host);
        });

        xaml_controls::Grid^ grid = nullptr;
        xaml_controls::Button^ button = nullptr;
        auto releaseElements = ReleaseOnUIThreadNoThrow([&]() { button = nullptr; grid = nullptr; });
        HWND bridgeHwnd = nullptr;
        RunOnUIThread([&]()
        {
            grid = ref new xaml_controls::Grid();
            button = ref new xaml_controls::Button();
            button->Content = L"1";
            grid->Children->Append(button);
            OpenIslandHost(host, 64, 48, 320, 200, grid);
            if (host.initialized)
            {
                bridgeHwnd = HwndOf(host.source->SiteBridge->WindowId);
            }
        });
        VERIFY_IS_TRUE(host.initialized);
        VERIFY_IS_NOT_NULL(bridgeHwnd);
        TestServices::WindowHelper->WaitForIdle();

        RECT bridgeRect = {};
        wf::Point ltrOffset = {};
        RunOnUIThread([&]()
        {
            ::GetWindowRect(bridgeHwnd, &bridgeRect);
            ltrOffset = ReadIslandScreenPoint(button, wf::Point{ 1, 1 }).offset;
        });
        LOG_OUTPUT(L"bridgeRect=(%d,%d,%d,%d) ltrOffset=(%.1f,%.1f)", bridgeRect.left, bridgeRect.top, bridgeRect.right, bridgeRect.bottom, ltrOffset.X, ltrOffset.Y);

        LOG_OUTPUT(L"The app mirrors the bridge; XAML still reports the island's top-left corner while mirrored.");
        content::ContentLayoutDirection directionWhileMirrored = content::ContentLayoutDirection::LeftToRight;
        LONG exStyleWhileMirrored = 0;
        wf::Point rtlOffset = {};
        RunOnUIThread([&]()
        {
            host.source->SiteBridge->LayoutDirectionOverride = ref new Platform::Box<content::ContentLayoutDirection>(content::ContentLayoutDirection::RightToLeft);
            directionWhileMirrored = button->XamlRoot->ContentIsland->LayoutDirection;
            exStyleWhileMirrored = ::GetWindowLongW(bridgeHwnd, GWL_EXSTYLE);
            rtlOffset = ReadIslandScreenPoint(button, wf::Point{ 1, 1 }).offset;
        });
        LOG_OUTPUT(L"direction=%d exStyle=0x%08x rtlOffset=(%.1f,%.1f)", static_cast<int>(directionWhileMirrored), static_cast<unsigned>(exStyleWhileMirrored), rtlOffset.X, rtlOffset.Y);

        TestServices::WindowHelper->WaitForIdle();
        bool hasOverride = false;
        content::ContentLayoutDirection overrideAfter = content::ContentLayoutDirection::RightToLeft;
        content::ContentLayoutDirection directionAfter = content::ContentLayoutDirection::RightToLeft;
        LONG exStyleAfter = 0;
        xaml::FlowDirection flowAfter = xaml::FlowDirection::RightToLeft;
        wf::Point offsetAfter = {};
        auto readAfter = [&]()
        {
            RunOnUIThread([&]()
            {
                auto value = host.source->SiteBridge->LayoutDirectionOverride;
                hasOverride = value != nullptr;
                overrideAfter = hasOverride ? value->Value : content::ContentLayoutDirection::RightToLeft;
                directionAfter = button->XamlRoot->ContentIsland->LayoutDirection;
                exStyleAfter = ::GetWindowLongW(bridgeHwnd, GWL_EXSTYLE);
                flowAfter = grid->FlowDirection;
                offsetAfter = ReadIslandScreenPoint(button, wf::Point{ 1, 1 }).offset;
            });
            return hasOverride && overrideAfter == content::ContentLayoutDirection::LeftToRight;
        };
        const bool forcedBack = WaitUntil(readAfter);
        LOG_OUTPUT(L"forcedBack=%d override=%d direction=%d exStyle=0x%08x flow=%d offsetAfter=(%.1f,%.1f)", forcedBack, static_cast<int>(overrideAfter),
            static_cast<int>(directionAfter), static_cast<unsigned>(exStyleAfter), static_cast<int>(flowAfter), offsetAfter.X, offsetAfter.Y);

        VERIFY_ARE_EQUAL(static_cast<float>(bridgeRect.left), ltrOffset.X);
        VERIFY_ARE_EQUAL(static_cast<float>(bridgeRect.top), ltrOffset.Y);
        VERIFY_ARE_EQUAL(content::ContentLayoutDirection::RightToLeft, directionWhileMirrored);
        VERIFY_IS_TRUE((exStyleWhileMirrored & WS_EX_LAYOUTRTL) != 0);
        VERIFY_ARE_EQUAL(ltrOffset.X, rtlOffset.X);
        VERIFY_ARE_EQUAL(ltrOffset.Y, rtlOffset.Y);

        VERIFY_IS_TRUE(forcedBack);
        VERIFY_ARE_EQUAL(content::ContentLayoutDirection::LeftToRight, directionAfter);
        VERIFY_IS_TRUE((exStyleAfter & WS_EX_LAYOUTRTL) == 0);
        VERIFY_ARE_EQUAL(xaml::FlowDirection::LeftToRight, flowAfter);
        VERIFY_ARE_EQUAL(ltrOffset.X, offsetAfter.X);
        VERIFY_ARE_EQUAL(ltrOffset.Y, offsetAfter.Y);
    }

    void XamlIslandRootLifecycleIntegrationTests::VerifyIslandFocusLossWithFocusedPanelClosesLightDismissPopup()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ root = nullptr;
        auto releaseRoot = ReleaseOnUIThreadNoThrow([&]() { root = nullptr; });
        LoadMainWindowContent([&]() { root = ref new xaml_controls::Grid(); return root; });
        VERIFY_IS_NOT_NULL(root);

        HWND topHwnd = nullptr;
        RunOnUIThread([&]() { topHwnd = HwndOf(root->XamlRoot->ContentIslandEnvironment->AppWindowId); });
        VERIFY_IS_NOT_NULL(topHwnd);
        test_infra::IslandHelper::SetForegroundWindow(reinterpret_cast<UINT64>(topHwnd));

        auto closed = std::make_shared<std::atomic<int>>(0);
        xaml_controls::Primitives::Popup^ popup = nullptr;
        IslandFocusLossTestPanel^ panel = nullptr;
        wf::EventRegistrationToken closedToken = {};
        HWND focusTarget = nullptr;
        HWND islandFocusHwnd = nullptr;
        auto restore = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (islandFocusHwnd && ::IsWindow(islandFocusHwnd)) { ::SetFocus(islandFocusHwnd); }
                    if (focusTarget) { ::DestroyWindow(focusTarget); focusTarget = nullptr; }
                    try
                    {
                        if (popup)
                        {
                            popup->Closed -= closedToken;
                            popup->IsOpen = false;
                            popup->Child = nullptr;
                        }
                    }
                    catch (...) { LOG_OUTPUT(L"Cleanup: closing the popup failed."); }
                    popup = nullptr;
                    panel = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring focus failed.");
            }
        });

        RunOnUIThread([&]()
        {
            panel = ref new IslandFocusLossTestPanel();
            panel->IsTabStop = true;
            panel->Width = 120;
            panel->Height = 64;
            auto brush = ref new xaml_media::SolidColorBrush();
            brush->Color = Microsoft::UI::Colors::SteelBlue;
            panel->Background = brush;
            popup = ref new xaml_controls::Primitives::Popup();
            popup->Child = panel;
            popup->IsLightDismissEnabled = true;
            popup->XamlRoot = root->XamlRoot;
            closedToken = popup->Closed += ref new wf::EventHandler<Platform::Object^>([closed](Platform::Object^, Platform::Object^) { ++(*closed); });
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool focused = false, panelIsFocused = false, openBefore = false;
        RunOnUIThread([&]()
        {
            focused = panel->Focus(xaml::FocusState::Programmatic);
            panelIsFocused = SameObject(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot), panel);
            islandFocusHwnd = ::GetFocus();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { openBefore = popup->IsOpen; });
        LOG_OUTPUT(L"focused=%d panelIsFocused=%d islandFocusHwnd=%p openBefore=%d closed=%d", focused, panelIsFocused, islandFocusHwnd, openBefore, closed->load());
        VERIFY_IS_TRUE(focused);
        VERIFY_IS_TRUE(panelIsFocused);
        VERIFY_IS_NOT_NULL(islandFocusHwnd);
        VERIFY_IS_TRUE(openBefore);
        VERIFY_ARE_EQUAL(0, closed->load());

        LOG_OUTPUT(L"Move Win32 focus to a plain child window of the host.");
        HWND focusAfter = nullptr;
        RunOnUIThread([&]()
        {
            focusTarget = ::CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 8, 8, topHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
            if (focusTarget)
            {
                ::SetFocus(focusTarget);
            }
            focusAfter = ::GetFocus();
        });
        VERIFY_IS_NOT_NULL(focusTarget);
        bool openAfter = true;
        const bool closedInTime = WaitUntil([&]()
        {
            RunOnUIThread([&]() { openAfter = popup->IsOpen; });
            return !openAfter;
        });
        LOG_OUTPUT(L"focusTarget=%p focusAfter=%p closedInTime=%d closed=%d", focusTarget, focusAfter, closedInTime, closed->load());
        VERIFY_ARE_EQUAL(focusTarget, focusAfter);
        VERIFY_IS_TRUE(focusAfter != islandFocusHwnd);
        VERIFY_IS_TRUE(closedInTime);
        VERIFY_IS_FALSE(openAfter);
        VERIFY_ARE_EQUAL(1, closed->load());
    }

    void XamlIslandRootLifecycleIntegrationTests::VerifyEnvironmentThemeChangeReevaluatesApplicationTheme()
    {
        TestCleanupWrapper cleanup;

        s_appsUseLightTheme = 0;
        VERIFY_ARE_EQUAL(NO_ERROR, UpdateRegGetValueDetour(true));
        auto detach = wil::scope_exit([]()
        {
            const LONG result = UpdateRegGetValueDetour(false);
            if (result != NO_ERROR)
            {
                LOG_OUTPUT(L"Cleanup: detaching the RegGetValueW detour failed (%d).", result);
            }
        });

        xaml_controls::Grid^ root = nullptr;
        auto releaseRoot = ReleaseOnUIThreadNoThrow([&]() { root = nullptr; });
        LoadMainWindowContent([&]() { root = ref new xaml_controls::Grid(); return root; });
        VERIFY_IS_NOT_NULL(root);
        xaml_controls::TextBlock^ text = nullptr;
        auto releaseText = ReleaseOnUIThreadNoThrow([&]() { text = nullptr; });
        RunOnUIThread([&]()
        {
            text = ref new xaml_controls::TextBlock();
            root->Children->Append(text);
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::ThemingHelper->RemoveThemingOverrides();
        TestServices::WindowHelper->WaitForIdle();

        auto themeChanges = std::make_shared<std::atomic<int>>(0);
        wf::EventRegistrationToken themeToken = {};
        HWND topHwnd = nullptr;
        xaml::ApplicationTheme initial = xaml::ApplicationTheme::Light;
        RunOnUIThread([&]()
        {
            initial = xaml::Application::Current->RequestedTheme;
            themeToken = text->ActualThemeChanged += ref new wf::TypedEventHandler<xaml::FrameworkElement^, Platform::Object^>(
                [themeChanges](xaml::FrameworkElement^, Platform::Object^) { ++(*themeChanges); });
            topHwnd = HwndOf(root->XamlRoot->ContentIslandEnvironment->AppWindowId);
        });
        auto unhook = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { text->ActualThemeChanged -= themeToken; }); }
            catch (...) { LOG_OUTPUT(L"Cleanup: removing the theme handler failed."); }
        });
        VERIFY_ARE_EQUAL(xaml::ApplicationTheme::Dark, initial);
        VERIFY_IS_NOT_NULL(topHwnd);

        auto readTheme = []()
        {
            xaml::ApplicationTheme theme = xaml::ApplicationTheme::Dark;
            RunOnUIThread([&]() { theme = xaml::Application::Current->RequestedTheme; });
            return theme;
        };

        // The trigger is process-local: the host window receives WM_THEMECHANGED, which IXP reports as
        // ContentIslandEnvironment.ThemeChanged; XAML has no other WM_THEMECHANGED handling.
        auto sendThemeChanged = [topHwnd]() { RunOnUIThread([topHwnd]() { ::SendMessageW(topHwnd, WM_THEMECHANGED, 0, 0); }); };

        LOG_OUTPUT(L"Unchanged system theme: the notification re-evaluates without a theme change.");
        sendThemeChanged();
        TestServices::WindowHelper->WaitForIdle();
        const xaml::ApplicationTheme unchanged = readTheme();
        const int changesAfterUnchanged = themeChanges->load();

        LOG_OUTPUT(L"The system switches to light; XAML keeps its cached theme until notified.");
        s_appsUseLightTheme = 1;
        TestServices::WindowHelper->WaitForIdle();
        const xaml::ApplicationTheme withoutNotification = readTheme();
        const int changesWithoutNotification = themeChanges->load();

        sendThemeChanged();
        const bool becameLight = WaitUntil([&]() { return readTheme() == xaml::ApplicationTheme::Light && themeChanges->load() >= 1; });
        const int changesAfterLight = themeChanges->load();

        LOG_OUTPUT(L"The system switches back to dark.");
        s_appsUseLightTheme = 0;
        sendThemeChanged();
        const bool becameDark = WaitUntil([&]() { return readTheme() == xaml::ApplicationTheme::Dark && themeChanges->load() >= 2; });
        TestServices::WindowHelper->WaitForIdle();
        const int changesAfterDark = themeChanges->load();
        LOG_OUTPUT(L"changes: unchanged=%d withoutNotification=%d light=%d dark=%d", changesAfterUnchanged, changesWithoutNotification, changesAfterLight, changesAfterDark);

        VERIFY_ARE_EQUAL(xaml::ApplicationTheme::Dark, unchanged);
        VERIFY_ARE_EQUAL(0, changesAfterUnchanged);
        VERIFY_ARE_EQUAL(xaml::ApplicationTheme::Dark, withoutNotification);
        VERIFY_ARE_EQUAL(0, changesWithoutNotification);
        VERIFY_IS_TRUE(becameLight);
        VERIFY_ARE_EQUAL(1, changesAfterLight);
        VERIFY_IS_TRUE(becameDark);
        VERIFY_ARE_EQUAL(2, changesAfterDark);
    }
    void XamlIslandRootLifecycleIntegrationTests::VerifyRtlHostCaptionPointerReachesElementUnderPointer()
    {
        TestCleanupWrapper cleanup;
        LoadMainWindowContent([]() { return ref new xaml_controls::Grid(); });

        constexpr int c_width = 400;
        constexpr int c_height = 200;
        constexpr int c_captionHeight = 40;

        IslandHost host;
        Microsoft::UI::Input::InputNonClientPointerSource^ nonClient = nullptr;
        xaml_controls::Border^ left = nullptr;
        xaml_controls::Border^ right = nullptr;
        auto leftMoves = std::make_shared<std::atomic<int>>(0);
        auto rightMoves = std::make_shared<std::atomic<int>>(0);
        auto leftX = std::make_shared<std::atomic<float>>(-1.0f);
        auto closeAll = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    try
                    {
                        if (nonClient)
                        {
                            nonClient->ClearRegionRects(Microsoft::UI::Input::NonClientRegionKind::Caption);
                        }
                    }
                    catch (...) { LOG_OUTPUT(L"Cleanup: clearing the caption region failed."); }
                    nonClient = nullptr;
                    left = nullptr;
                    right = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the caption region failed.");
            }
            CloseIslandHostNoThrow(host);
        });

        RunOnUIThread([&]()
        {
            // The app's own top-level window is right-to-left; XAML content is laid out left-to-right.
            host.hwnd = CreateHostWindow(64, 48, c_width, c_height);
            if (!host.hwnd)
            {
                return;
            }
            ::SetWindowLongW(host.hwnd, GWL_EXSTYLE, ::GetWindowLongW(host.hwnd, GWL_EXSTYLE) | WS_EX_LAYOUTRTL);
            ::SetWindowPos(host.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);

            auto grid = ref new xaml_controls::Grid();
            grid->FlowDirection = xaml::FlowDirection::LeftToRight;
            grid->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
            auto leftColumn = ref new xaml_controls::ColumnDefinition();
            auto rightColumn = ref new xaml_controls::ColumnDefinition();
            grid->ColumnDefinitions->Append(leftColumn);
            grid->ColumnDefinitions->Append(rightColumn);
            left = ref new xaml_controls::Border();
            right = ref new xaml_controls::Border();
            for (auto border : { left, right })
            {
                border->Height = c_captionHeight;
                border->VerticalAlignment = xaml::VerticalAlignment::Top;
                border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Green);
                grid->Children->Append(border);
            }
            xaml_controls::Grid::SetColumn(right, 1);
            left->PointerMoved += ref new xaml_input::PointerEventHandler([leftMoves, leftX](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
            {
                ++*leftMoves;
                *leftX = args->GetCurrentPoint(safe_cast<xaml::UIElement^>(sender))->Position.X;
            });
            right->PointerMoved += ref new xaml_input::PointerEventHandler([rightMoves](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                ++*rightMoves;
            });

            host.source = ref new xaml_hosting::DesktopWindowXamlSource();
            host.source->Initialize(WindowIdOf(host.hwnd));
            host.source->SiteBridge->MoveAndResize({ 0, 0, c_width, c_height });
            host.source->Content = grid;
            host.initialized = true;

            // A full-width caption strip: XAML receives the pointer input of this non-client region.
            nonClient = Microsoft::UI::Input::InputNonClientPointerSource::GetForWindowId(WindowIdOf(host.hwnd));
            auto rects = ref new Platform::Array<::Windows::Graphics::RectInt32>(1);
            rects[0] = ::Windows::Graphics::RectInt32{ 0, 0, c_width, c_captionHeight };
            nonClient->SetRegionRects(Microsoft::UI::Input::NonClientRegionKind::Caption, rects);
        });
        VERIFY_IS_TRUE(host.initialized);
        VERIFY_IS_NOT_NULL(nonClient);
        TestServices::WindowHelper->WaitForIdle();

        RECT windowRect = {};
        LONG exStyle = 0;
        double scale = 0;
        RunOnUIThread([&]()
        {
            ::GetWindowRect(host.hwnd, &windowRect);
            exStyle = ::GetWindowLongW(host.hwnd, GWL_EXSTYLE);
            scale = left->XamlRoot->RasterizationScale;
        });
        LOG_OUTPUT(L"windowRect=(%d,%d,%d,%d) exStyle=0x%08x scale=%.2f", windowRect.left, windowRect.top, windowRect.right, windowRect.bottom, static_cast<unsigned>(exStyle), scale);
        VERIFY_IS_TRUE((exStyle & WS_EX_LAYOUTRTL) != 0, L"Precondition: the host window is right-to-left.");
        VERIFY_IS_GREATER_THAN(scale, 0.0);

        // Hover the left quarter of the caption strip (screen coordinates are not mirrored).
        const int targetX = windowRect.left + (windowRect.right - windowRect.left) / 4;
        const int targetY = windowRect.top + c_captionHeight / 2;
        const auto moveMouse = [](int x, int y)
        {
            INPUT input = {};
            input.type = INPUT_MOUSE;
            input.mi.dx = static_cast<LONG>((x - ::GetSystemMetrics(SM_XVIRTUALSCREEN)) * 65535 / (::GetSystemMetrics(SM_CXVIRTUALSCREEN) - 1));
            input.mi.dy = static_cast<LONG>((y - ::GetSystemMetrics(SM_YVIRTUALSCREEN)) * 65535 / (::GetSystemMetrics(SM_CYVIRTUALSCREEN) - 1));
            input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
            return ::SendInput(1, &input, sizeof(input)) == 1;
        };
        auto parkMouse = wil::scope_exit([&]() { moveMouse(0, 0); });
        VERIFY_IS_TRUE(moveMouse(targetX - 6, targetY));
        Sleep(100);
        VERIFY_IS_TRUE(moveMouse(targetX, targetY));
        // Wait for the move to the target (the earlier move lands 6 px short) or for any move on the mirrored side.
        const float expectedX = static_cast<float>((windowRect.right - windowRect.left) / 4 / scale);
        const bool moved = WaitUntil([&]() { return rightMoves->load() > 0 || (leftMoves->load() > 0 && std::abs(leftX->load() - expectedX) <= 2.0f); });
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"moved=%d leftMoves=%d rightMoves=%d leftX=%.1f expected=%.1f", moved, leftMoves->load(), rightMoves->load(), leftX->load(), expectedX);
        VERIFY_IS_TRUE(moved, L"Pointer moves over the caption region reach XAML.");
        VERIFY_IS_GREATER_THAN(leftMoves->load(), 0, L"The element under the pointer gets the move.");
        VERIFY_ARE_EQUAL(0, rightMoves->load(), L"The mirrored position's element gets nothing.");
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(leftX->load() - expectedX), 2.0f, L"The move is reported at the pointer's position.");
    }

} } } } } }