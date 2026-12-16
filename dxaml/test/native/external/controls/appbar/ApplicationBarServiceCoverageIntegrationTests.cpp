// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ApplicationBarServiceCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <microsoft.ui.xaml.window.h> // IWindowNative
#include <wrl.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace AppBar {

    namespace
    {
        // Keyboard focus assertions need the test window in the foreground.
        void EnsureForegroundWindow()
        {
            if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
            {
                TestServices::WindowHelper->RestoreForegroundWindow();
                TestServices::WindowHelper->WaitForIdle();
            }
        }

        // Written by UI-thread event handlers; read on the UI thread only. Index 0 = TopAppBar, 1 = BottomAppBar.
        struct BarLog
        {
            std::wstring focusSequence;
            int opened[2] = {};
            int closed[2] = {};
        };

        // UI-thread only (built, read and released inside RunOnUIThread).
        struct PageScene
        {
            xaml_controls::Page^ page = nullptr;
            xaml_controls::AppBar^ top = nullptr;
            xaml_controls::AppBar^ bottom = nullptr;
            xaml::FrameworkElement^ content = nullptr;
            std::map<std::wstring, xaml_controls::Control^> controls;
            std::shared_ptr<BarLog> log = std::make_shared<BarLog>();
            std::vector<std::function<void()>> detachers;
        };

        std::wstring TagOf(Platform::Object^ element)
        {
            auto frameworkElement = dynamic_cast<xaml::FrameworkElement^>(element);
            auto tag = frameworkElement ? frameworkElement->Tag : nullptr;
            return tag ? std::wstring(tag->ToString()->Data()) : std::wstring(L"?");
        }

        // A bar whose buttons use their tag as x:Name and Tag (AppBar content or CommandBar primary commands).
        std::wstring BarMarkup(const wchar_t* type, bool sticky, const wchar_t* closedDisplayMode, std::initializer_list<const wchar_t*> tags)
        {
            const bool isAppBar = std::wstring(type) == L"AppBar";
            std::wstring xaml = std::wstring(L"<") + type + L" IsSticky='" + (sticky ? L"True" : L"False") + L"' ClosedDisplayMode='" + closedDisplayMode + L"'>";
            xaml += isAppBar ? L"<StackPanel Orientation='Horizontal'>" : L"";
            for (auto tag : tags)
            {
                xaml += std::wstring(L"<AppBarButton x:Name='") + tag + L"' Tag='" + tag + L"'/>";
            }
            xaml += isAppBar ? L"</StackPanel>" : L"";
            return xaml + L"</" + type + L">";
        }

        // Page content: a hit-testable grid with the buttons P1 and P2 in its top-left corner (its centre is empty).
        std::wstring PageMarkup(const std::wstring& topBar, const std::wstring& bottomBar)
        {
            std::wstring xaml = L"<Page xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>";
            xaml += topBar.empty() ? L"" : L"<Page.TopAppBar>" + topBar + L"</Page.TopAppBar>";
            xaml += bottomBar.empty() ? L"" : L"<Page.BottomAppBar>" + bottomBar + L"</Page.BottomAppBar>";
            xaml += L"<Grid x:Name='ContentGrid' Background='Transparent'><StackPanel HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<Button x:Name='P1' Tag='P1' Content='1'/><Button x:Name='P2' Tag='P2' Content='2'/></StackPanel></Grid></Page>";
            return xaml;
        }

        // Loads the page, attaches focus/open/close recorders, hosts it via 'host' (UI thread; default: test window content),
        // waits for Loaded and tags the AppBar expand buttons TEB/BEB.
        void LoadPageScene(const std::shared_ptr<PageScene>& scene, const std::wstring& markup, std::function<void(xaml_controls::Page^)> host = nullptr)
        {
            auto loaded = std::make_shared<Event>();
            RunOnUIThread([&]()
            {
                auto page = safe_cast<xaml_controls::Page^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                scene->page = page;
                scene->top = page->TopAppBar;
                scene->bottom = page->BottomAppBar;
                auto log = scene->log;

                auto loadedToken = page->Loaded += ref new xaml::RoutedEventHandler([loaded](Platform::Object^, xaml::RoutedEventArgs^) { loaded->Set(); });
                scene->detachers.push_back([page, loadedToken]() { page->Loaded -= loadedToken; });

                auto onGotFocus = ref new xaml::RoutedEventHandler([log](Platform::Object^, xaml::RoutedEventArgs^ args)
                {
                    log->focusSequence += L"[" + TagOf(args->OriginalSource) + L"]";
                });
                for (xaml::UIElement^ element : { static_cast<xaml::UIElement^>(page), static_cast<xaml::UIElement^>(scene->top), static_cast<xaml::UIElement^>(scene->bottom) })
                {
                    if (element)
                    {
                        auto token = element->GotFocus += onGotFocus;
                        scene->detachers.push_back([element, token]() { element->GotFocus -= token; });
                    }
                }

                for (int index = 0; index < 2; ++index)
                {
                    auto bar = index == 0 ? scene->top : scene->bottom;
                    if (bar)
                    {
                        auto openedToken = bar->Opened += ref new wf::EventHandler<Platform::Object^>([log, index](Platform::Object^, Platform::Object^) { ++log->opened[index]; });
                        auto closedToken = bar->Closed += ref new wf::EventHandler<Platform::Object^>([log, index](Platform::Object^, Platform::Object^) { ++log->closed[index]; });
                        scene->detachers.push_back([bar, openedToken, closedToken]() { bar->Opened -= openedToken; bar->Closed -= closedToken; });
                    }
                }

                if (host)
                {
                    host(page);
                }
                else
                {
                    TestServices::WindowHelper->WindowContent = page;
                }
            });
            loaded->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            bool allFound = true;
            RunOnUIThread([&]()
            {
                scene->content = dynamic_cast<xaml::FrameworkElement^>(scene->page->FindName(L"ContentGrid"));
                for (auto name : { L"T1", L"T2", L"B1", L"B2", L"C1", L"P1", L"P2" })
                {
                    if (auto control = dynamic_cast<xaml_controls::Control^>(scene->page->FindName(ref new Platform::String(name))))
                    {
                        scene->controls[name] = control;
                    }
                }
                for (int index = 0; index < 2; ++index)
                {
                    auto bar = index == 0 ? scene->top : scene->bottom;
                    if (dynamic_cast<xaml_controls::CommandBar^>(bar) == nullptr && bar)
                    {
                        auto expandButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(bar, L"ExpandButton"));
                        allFound = allFound && expandButton != nullptr;
                        if (expandButton)
                        {
                            const wchar_t* tag = index == 0 ? L"TEB" : L"BEB";
                            expandButton->Tag = ref new Platform::String(tag);
                            scene->controls[tag] = expandButton;
                        }
                    }
                }
                allFound = allFound && scene->content != nullptr;
                allFound = allFound && (scene->top != nullptr) == (markup.find(L"<Page.TopAppBar>") != std::wstring::npos);
                allFound = allFound && (scene->bottom != nullptr) == (markup.find(L"<Page.BottomAppBar>") != std::wstring::npos);
            });
            VERIFY_IS_TRUE(allFound);
        }

        // Non-throwing: detaches the recorders, closes the bars and drops the references on the UI thread.
        void ReleaseScene(const std::shared_ptr<PageScene>& scene)
        {
            try
            {
                RunOnUIThread([scene]()
                {
                    for (auto& detach : scene->detachers)
                    {
                        try { detach(); } catch (...) {}
                    }
                    scene->detachers.clear();
                    for (auto bar : { scene->top, scene->bottom })
                    {
                        if (bar)
                        {
                            bar->IsSticky = false;
                            bar->IsOpen = false;
                        }
                    }
                    scene->controls.clear();
                    scene->content = nullptr;
                    scene->top = nullptr;
                    scene->bottom = nullptr;
                    scene->page = nullptr;
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the page scene failed.");
            }
        }

        // Polls (bounded) until the UI-thread condition holds.
        bool WaitUntil(const std::function<bool()>& uiCondition)
        {
            for (int attempt = 0; attempt < 30; ++attempt)
            {
                TestServices::WindowHelper->WaitForIdle();
                bool met = false;
                RunOnUIThread([&]() { met = uiCondition(); });
                if (met)
                {
                    return true;
                }
                ::Sleep(100);
            }
            return false;
        }

        std::wstring FocusedTag(const std::shared_ptr<PageScene>& scene)
        {
            std::wstring tag;
            RunOnUIThread([&]() { tag = TagOf(xaml_input::FocusManager::GetFocusedElement(scene->page->XamlRoot)); });
            return tag;
        }

        void VerifyFocusMovesTo(const std::shared_ptr<PageScene>& scene, const wchar_t* expectedTag)
        {
            const bool moved = WaitUntil([&]() { return TagOf(xaml_input::FocusManager::GetFocusedElement(scene->page->XamlRoot)) == expectedTag; });
            if (!moved)
            {
                LOG_OUTPUT(L"Expected focus on %s, actual %s.", expectedTag, FocusedTag(scene).c_str());
            }
            VERIFY_IS_TRUE(moved);
        }

        void FocusWithKeyboard(const std::shared_ptr<PageScene>& scene, const wchar_t* tag)
        {
            bool known = false;
            RunOnUIThread([&]()
            {
                auto entry = scene->controls.find(tag);
                known = entry != scene->controls.end();
                if (known)
                {
                    entry->second->Focus(xaml::FocusState::Keyboard);
                }
            });
            VERIFY_IS_TRUE(known);
            VerifyFocusMovesTo(scene, tag);
        }

        void PressTabAndVerifyFocus(const std::shared_ptr<PageScene>& scene, bool shift, const wchar_t* expectedTag)
        {
            if (shift)
            {
                TestServices::KeyboardHelper->ShiftTab();
            }
            else
            {
                TestServices::KeyboardHelper->Tab();
            }
            VerifyFocusMovesTo(scene, expectedTag);
        }

        Platform::String^ TakeFocusSequence(const std::shared_ptr<PageScene>& scene)
        {
            TestServices::WindowHelper->WaitForIdle();
            std::wstring sequence;
            RunOnUIThread([&]()
            {
                sequence = scene->log->focusSequence;
                scene->log->focusSequence.clear();
            });
            LOG_OUTPUT(L"GotFocus sequence: %s", sequence.c_str());
            return ref new Platform::String(sequence.c_str());
        }

        // Bar state read on the UI thread: IsOpen plus the Opened/Closed counts so far.
        struct BarState
        {
            bool isOpen = false;
            int opened = 0;
            int closed = 0;
        };

        BarState ReadBar(const std::shared_ptr<PageScene>& scene, int index)
        {
            BarState state;
            RunOnUIThread([&]()
            {
                auto bar = index == 0 ? scene->top : scene->bottom;
                state.isOpen = bar && bar->IsOpen;
                state.opened = scene->log->opened[index];
                state.closed = scene->log->closed[index];
            });
            return state;
        }

        void VerifyBar(const BarState& actual, bool isOpen, int opened, int closed)
        {
            LOG_OUTPUT(L"Bar: IsOpen=%d Opened=%d Closed=%d (expected %d/%d/%d).", actual.isOpen, actual.opened, actual.closed, isOpen, opened, closed);
            VERIFY_ARE_EQUAL(isOpen, actual.isOpen);
            VERIFY_ARE_EQUAL(opened, actual.opened);
            VERIFY_ARE_EQUAL(closed, actual.closed);
        }

        void OpenBarsAndWait(const std::shared_ptr<PageScene>& scene, bool openTop, bool openBottom)
        {
            RunOnUIThread([&]()
            {
                if (openTop) { scene->top->IsOpen = true; }
                if (openBottom) { scene->bottom->IsOpen = true; }
            });
            VERIFY_IS_TRUE(WaitUntil([&]()
            {
                return (!openTop || (scene->top->IsOpen && scene->log->opened[0] == 1)) &&
                    (!openBottom || (scene->bottom->IsOpen && scene->log->opened[1] == 1));
            }));
        }

        void RightClickContent(const std::shared_ptr<PageScene>& scene)
        {
            xaml::FrameworkElement^ content = nullptr;
            RunOnUIThread([&]() { content = scene->content; });
            TestServices::InputHelper->ClickMouseButton(MouseButton::Right, content);
        }
    }

    bool ApplicationBarServiceCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ApplicationBarServiceCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ApplicationBarServiceCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ApplicationBarServiceCoverageIntegrationTests::VerifyShiftTabOrderAcrossPageAppBarsAndContent()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scene = std::make_shared<PageScene>();
        auto release = wil::scope_exit([scene]() { ReleaseScene(scene); });
        LoadPageScene(scene, PageMarkup(
            BarMarkup(L"AppBar", false /* sticky */, L"Hidden", { L"T1", L"T2" }),
            BarMarkup(L"AppBar", false /* sticky */, L"Hidden", { L"B1", L"B2" })));
        OpenBarsAndWait(scene, true, true);

        LOG_OUTPUT(L"Light-dismiss bars: Shift+Tab from the top bar's first element enters the bottom bar at its last element and wraps back to the top bar's last element, never visiting the page.");
        FocusWithKeyboard(scene, L"T1");
        TakeFocusSequence(scene);
        for (auto tag : { L"BEB", L"B2", L"B1", L"TEB", L"T2", L"T1" })
        {
            PressTabAndVerifyFocus(scene, true /* shift */, tag);
        }
        VERIFY_ARE_EQUAL(ref new Platform::String(L"[BEB][B2][B1][TEB][T2][T1]"), TakeFocusSequence(scene));

        LOG_OUTPUT(L"Sticky bars visible when closed: Shift+Tab from the page's first element goes to the top bar's last element, then through the bottom bar to the page's last element.");
        RunOnUIThread([&]()
        {
            for (auto bar : { scene->top, scene->bottom })
            {
                bar->IsSticky = true;
                bar->ClosedDisplayMode = xaml_controls::AppBarClosedDisplayMode::Compact;
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        FocusWithKeyboard(scene, L"P1");
        TakeFocusSequence(scene);
        for (auto tag : { L"TEB", L"T2", L"T1", L"BEB", L"B2", L"B1", L"P2", L"P1" })
        {
            PressTabAndVerifyFocus(scene, true /* shift */, tag);
        }
        VERIFY_ARE_EQUAL(ref new Platform::String(L"[TEB][T2][T1][BEB][B2][B1][P2][P1]"), TakeFocusSequence(scene));

        LOG_OUTPUT(L"Keyboard navigation never closed or reopened either bar.");
        VerifyBar(ReadBar(scene, 0), true /* isOpen */, 1 /* opened */, 0 /* closed */);
        VerifyBar(ReadBar(scene, 1), true /* isOpen */, 1 /* opened */, 0 /* closed */);
    }

    void ApplicationBarServiceCoverageIntegrationTests::VerifyTabWrapsWithinLoneTopAppBarUntilSticky()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scene = std::make_shared<PageScene>();
        auto release = wil::scope_exit([scene]() { ReleaseScene(scene); });
        LoadPageScene(scene, PageMarkup(
            BarMarkup(L"AppBar", false /* sticky */, L"Hidden", { L"T1", L"T2" }),
            BarMarkup(L"AppBar", false /* sticky */, L"Hidden", { L"B1" })));
        OpenBarsAndWait(scene, true, true);

        LOG_OUTPUT(L"Remove the BottomAppBar (registered after the TopAppBar): it leaves the visual tree and the top bar stays open.");
        bool hostedBefore = false;
        bool hostedAfter = true;
        RunOnUIThread([&]()
        {
            hostedBefore = xaml_media::VisualTreeHelper::GetParent(scene->bottom) != nullptr;
            scene->page->BottomAppBar = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { hostedAfter = xaml_media::VisualTreeHelper::GetParent(scene->bottom) != nullptr; });
        VERIFY_IS_TRUE(hostedBefore);
        VERIFY_IS_FALSE(hostedAfter);
        VerifyBar(ReadBar(scene, 0), true /* isOpen */, 1 /* opened */, 0 /* closed */);
        const BarState removedBefore = ReadBar(scene, 1);

        LOG_OUTPUT(L"Light-dismiss lone top bar: Tab from its last element wraps to its first element and Shift+Tab wraps back.");
        FocusWithKeyboard(scene, L"TEB");
        TakeFocusSequence(scene);
        PressTabAndVerifyFocus(scene, false /* shift */, L"T1");
        PressTabAndVerifyFocus(scene, true /* shift */, L"TEB");

        LOG_OUTPUT(L"Sticky lone top bar: Shift+Tab from its first element leaves to the page's last element.");
        RunOnUIThread([&]() { scene->top->IsSticky = true; });
        TestServices::WindowHelper->WaitForIdle();
        FocusWithKeyboard(scene, L"T1");
        PressTabAndVerifyFocus(scene, true /* shift */, L"P2");
        VERIFY_ARE_EQUAL(ref new Platform::String(L"[T1][TEB][T1][P2]"), TakeFocusSequence(scene));
        VerifyBar(ReadBar(scene, 0), true /* isOpen */, 1 /* opened */, 0 /* closed */);

        LOG_OUTPUT(L"Right-click on the page toggles only the registered top bar; the removed bar keeps its state.");
        RightClickContent(scene);
        VERIFY_IS_TRUE(WaitUntil([&]() { return !scene->top->IsOpen && scene->log->closed[0] == 1; }));
        VerifyBar(ReadBar(scene, 0), false /* isOpen */, 1 /* opened */, 1 /* closed */);
        VerifyBar(ReadBar(scene, 1), removedBefore.isOpen, removedBefore.opened, removedBefore.closed);

        LOG_OUTPUT(L"Releasing the page and both bars destroys both bars: removing the bottom bar kept no reference to the top bar.");
        std::vector<Platform::WeakReference> weakBars;
        RunOnUIThread([&]()
        {
            weakBars.emplace_back(scene->top);
            weakBars.emplace_back(scene->bottom);
        });
        ReleaseScene(scene);
        RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = nullptr; });
        bool topAlive = true;
        bool bottomAlive = true;
        for (int attempt = 0; attempt < 30 && (topAlive || bottomAlive); ++attempt)
        {
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                topAlive = weakBars[0].Resolve<xaml_controls::AppBar>() != nullptr;
                bottomAlive = weakBars[1].Resolve<xaml_controls::AppBar>() != nullptr;
            });
            if (topAlive || bottomAlive)
            {
                ::Sleep(100);
            }
        }
        RunOnUIThread([&]() { weakBars.clear(); });
        LOG_OUTPUT(L"After release: top bar alive=%d, bottom bar alive=%d.", topAlive, bottomAlive);
        VERIFY_IS_FALSE(bottomAlive);
        VERIFY_IS_FALSE(topAlive);
    }

    void ApplicationBarServiceCoverageIntegrationTests::VerifyTabWrapsWithinLoneBottomAppBarUntilSticky()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scene = std::make_shared<PageScene>();
        auto release = wil::scope_exit([scene]() { ReleaseScene(scene); });
        LoadPageScene(scene, PageMarkup(L"", BarMarkup(L"AppBar", false /* sticky */, L"Hidden", { L"B1", L"B2" })));
        OpenBarsAndWait(scene, false, true);

        LOG_OUTPUT(L"Light-dismiss lone bottom bar: Tab from its last element wraps to its first element and Shift+Tab wraps back.");
        FocusWithKeyboard(scene, L"BEB");
        TakeFocusSequence(scene);
        PressTabAndVerifyFocus(scene, false /* shift */, L"B1");
        PressTabAndVerifyFocus(scene, true /* shift */, L"BEB");

        LOG_OUTPUT(L"Sticky lone bottom bar: Tab from its last element leaves to the page's first element; Shift+Tab from there re-enters the bar at its last element.");
        RunOnUIThread([&]() { scene->bottom->IsSticky = true; });
        TestServices::WindowHelper->WaitForIdle();
        VerifyFocusMovesTo(scene, L"BEB"); // still on the bar's last element
        PressTabAndVerifyFocus(scene, false /* shift */, L"P1");
        PressTabAndVerifyFocus(scene, true /* shift */, L"BEB");

        LOG_OUTPUT(L"Sticky lone bottom bar hidden when closed: Shift+Tab from its first element leaves to the page's last element instead of wrapping to the bar's last element.");
        FocusWithKeyboard(scene, L"B1");
        PressTabAndVerifyFocus(scene, true /* shift */, L"P2");
        VERIFY_ARE_EQUAL(ref new Platform::String(L"[B1][BEB][P1][BEB][B1][P2]"), TakeFocusSequence(scene));
        VerifyBar(ReadBar(scene, 1), true /* isOpen */, 1 /* opened */, 0 /* closed */);
    }

    void ApplicationBarServiceCoverageIntegrationTests::VerifyWindowDeactivationClosesOnlyNonStickyPageAppBars()
    {
        TestCleanupWrapper cleanup;

        // The Window is closed on the UI thread after the scene is released.
        struct WindowHolder { xaml::Window^ window = nullptr; wf::EventRegistrationToken token = {}; };
        auto holder = std::make_shared<WindowHolder>();
        auto activations = std::make_shared<std::vector<xaml::WindowActivationState>>();
        auto closeWindow = wil::scope_exit([holder]()
        {
            try
            {
                RunOnUIThread([holder]()
                {
                    if (holder->window)
                    {
                        try { holder->window->Activated -= holder->token; } catch (...) {}
                        try { holder->window->Close(); } catch (...) {}
                        holder->window = nullptr;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the Window failed.");
            }
        });

        auto scene = std::make_shared<PageScene>();
        auto release = wil::scope_exit([scene]() { ReleaseScene(scene); });
        LoadPageScene(scene,
            PageMarkup(BarMarkup(L"AppBar", false /* sticky */, L"Compact", { L"T1" }), BarMarkup(L"AppBar", true /* sticky */, L"Compact", { L"B1" })),
            [holder, activations](xaml_controls::Page^ page)
            {
                holder->window = ref new xaml::Window();
                holder->token = holder->window->Activated += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowActivatedEventArgs^>(
                    [activations](Platform::Object^, xaml::WindowActivatedEventArgs^ args) { activations->push_back(args->WindowActivationState); });
                holder->window->Content = page;
                holder->window->Activate();
            });

        LOG_OUTPUT(L"Open the sticky bottom bar, focus the page's P1, then open the top bar: it saves P1 and takes focus.");
        OpenBarsAndWait(scene, false, true);
        FocusWithKeyboard(scene, L"P1");
        OpenBarsAndWait(scene, true, false);
        VerifyFocusMovesTo(scene, L"T1");

        // A programmatic focus request is reported as Keyboard or Pointer depending on the last input device
        // (CFocusManager::CoerceFocusState); with Mouse as the last input it is reported as Pointer, unlike a Keyboard request.
        // The test hook records Mouse on this secondary Window's content root only, which is closed with the Window.
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]() { xamlRoot = scene->page->XamlRoot; });
        VERIFY_IS_NOT_NULL(xamlRoot);
        TestServices::WindowHelper->SetLastInputMethod(test_infra::LastInputDeviceType::Mouse, xamlRoot);
        VERIFY_IS_TRUE(test_infra::LastInputDeviceType::Mouse == TestServices::WindowHelper->GetLastInputMethod(xamlRoot));

        // Sends WM_ACTIVATE to the Window (synchronously, on its own thread) and returns the activation states it raised.
        auto sendActivate = [&](WORD state, bool* topOpenBefore) -> std::vector<xaml::WindowActivationState>
        {
            std::vector<xaml::WindowActivationState> raised;
            HRESULT hr = E_FAIL;
            RunOnUIThread([&]()
            {
                Microsoft::WRL::ComPtr<IWindowNative> windowNative;
                HWND hwnd = nullptr;
                hr = reinterpret_cast<IUnknown*>(holder->window)->QueryInterface(IID_PPV_ARGS(&windowNative));
                if (SUCCEEDED(hr))
                {
                    hr = windowNative->get_WindowHandle(&hwnd);
                }
                if (SUCCEEDED(hr) && hwnd)
                {
                    *topOpenBefore = scene->top->IsOpen;
                    const size_t first = activations->size();
                    ::SendMessageW(hwnd, WM_ACTIVATE, MAKEWPARAM(state, 0), 0);
                    raised.assign(activations->begin() + first, activations->end());
                }
            });
            VERIFY_SUCCEEDED(hr);
            TestServices::WindowHelper->WaitForIdle();
            return raised;
        };

        LOG_OUTPUT(L"Deactivating the Window closes the open non-sticky top bar only.");
        bool topOpenBefore = false;
        auto raised = sendActivate(WA_INACTIVE, &topOpenBefore);
        VERIFY_IS_TRUE(topOpenBefore);
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned>(raised.size()));
        VERIFY_IS_TRUE(raised[0] == xaml::WindowActivationState::Deactivated);
        VERIFY_IS_TRUE(WaitUntil([&]() { return scene->log->closed[0] == 1; }));
        VerifyBar(ReadBar(scene, 0), false /* isOpen */, 1 /* opened */, 1 /* closed */);
        VerifyBar(ReadBar(scene, 1), true /* isOpen */, 1 /* opened */, 0 /* closed */);

        LOG_OUTPUT(L"The closed top bar had focus: focus returns programmatically (Pointer, as Mouse is the last input device) to P1, saved when the bar opened.");
        VerifyFocusMovesTo(scene, L"P1");
        xaml::FocusState returnedFocusState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]() { returnedFocusState = scene->controls[L"P1"]->FocusState; });
        LOG_OUTPUT(L"P1 FocusState after the bar closed: %d", static_cast<int>(returnedFocusState));
        VERIFY_IS_TRUE(returnedFocusState == xaml::FocusState::Pointer);

        LOG_OUTPUT(L"Reopen the top bar; activating the Window closes nothing.");
        RunOnUIThread([&]() { scene->top->IsOpen = true; });
        VERIFY_IS_TRUE(WaitUntil([&]() { return scene->top->IsOpen && scene->log->opened[0] == 2; }));
        raised = sendActivate(WA_ACTIVE, &topOpenBefore);
        VERIFY_IS_TRUE(topOpenBefore);
        VERIFY_IS_FALSE(raised.empty());
        VERIFY_IS_TRUE(raised[0] == xaml::WindowActivationState::CodeActivated);
        for (auto state : raised)
        {
            VERIFY_IS_TRUE(state != xaml::WindowActivationState::Deactivated);
        }
        VerifyBar(ReadBar(scene, 0), true /* isOpen */, 2 /* opened */, 1 /* closed */);
        VerifyBar(ReadBar(scene, 1), true /* isOpen */, 1 /* opened */, 0 /* closed */);
    }

    void ApplicationBarServiceCoverageIntegrationTests::VerifyRightClickToggleLeavesPageCommandBarUnchanged()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scene = std::make_shared<PageScene>();
        auto release = wil::scope_exit([scene]() { ReleaseScene(scene); });
        LoadPageScene(scene, PageMarkup(
            BarMarkup(L"AppBar", true /* sticky */, L"Compact", { L"T1" }),
            BarMarkup(L"CommandBar", true /* sticky */, L"Compact", { L"C1" })));
        VerifyBar(ReadBar(scene, 0), false /* isOpen */, 0 /* opened */, 0 /* closed */);
        VerifyBar(ReadBar(scene, 1), false /* isOpen */, 0 /* opened */, 0 /* closed */);

        LOG_OUTPUT(L"Right-click opens the closed AppBar; the closed CommandBar stays closed.");
        RightClickContent(scene);
        VERIFY_IS_TRUE(WaitUntil([&]() { return scene->top->IsOpen && scene->log->opened[0] == 1; }));
        VerifyBar(ReadBar(scene, 0), true /* isOpen */, 1 /* opened */, 0 /* closed */);
        VerifyBar(ReadBar(scene, 1), false /* isOpen */, 0 /* opened */, 0 /* closed */);

        LOG_OUTPUT(L"With the CommandBar opened by the app, right-click closes the AppBar (the only toggled bar) and leaves the CommandBar open.");
        OpenBarsAndWait(scene, false, true);
        RightClickContent(scene);
        VERIFY_IS_TRUE(WaitUntil([&]() { return !scene->top->IsOpen && scene->log->closed[0] == 1; }));
        VerifyBar(ReadBar(scene, 0), false /* isOpen */, 1 /* opened */, 1 /* closed */);
        VerifyBar(ReadBar(scene, 1), true /* isOpen */, 1 /* opened */, 0 /* closed */);

        LOG_OUTPUT(L"A further right-click reopens the AppBar; the CommandBar is still open and was never toggled.");
        RightClickContent(scene);
        VERIFY_IS_TRUE(WaitUntil([&]() { return scene->top->IsOpen && scene->log->opened[0] == 2; }));
        VerifyBar(ReadBar(scene, 0), true /* isOpen */, 2 /* opened */, 1 /* closed */);
        VerifyBar(ReadBar(scene, 1), true /* isOpen */, 1 /* opened */, 0 /* closed */);
    }

} } } } } }
