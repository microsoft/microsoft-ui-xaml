// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"

#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <WindowAutoCloser.h>
#include <microsoft.ui.xaml.window.h>
#include <wrl.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#ifdef MUX_PRERELEASE
namespace
{
    HWND GetWindowHandle(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> windowNative;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&windowNative)));
        VERIFY_IS_NOT_NULL(windowNative.Get());

        HWND hwnd = nullptr;
        VERIFY_SUCCEEDED(windowNative->get_WindowHandle(&hwnd));
        VERIFY_IS_TRUE(hwnd != nullptr);
        return hwnd;
    }

    mu::WindowId WindowIdFromHwnd(HWND hwnd)
    {
        return mu::WindowId{ reinterpret_cast<uint64_t>(hwnd) };
    }

    HWND CreateStandaloneHostHwnd(int x, int y, int width, int height)
    {
        static const wchar_t kClassName[] = L"WinUIGetWindowTestIslandHost";
        static bool s_registered = false;
        if (!s_registered)
        {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = ::DefWindowProcW;
            wc.hInstance = ::GetModuleHandleW(nullptr);
            wc.lpszClassName = kClassName;
            if (::RegisterClassExW(&wc) != 0 || ::GetLastError() == ERROR_CLASS_ALREADY_EXISTS)
            {
                s_registered = true;
            }
        }
        VERIFY_IS_TRUE(s_registered);

        HWND hwnd = ::CreateWindowExW(
            0,
            kClassName,
            L"GetWindow Standalone Island Host",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            x,
            y,
            width,
            height,
            nullptr,
            nullptr,
            ::GetModuleHandleW(nullptr),
            nullptr);
        VERIFY_IS_TRUE(hwnd != nullptr);
        return hwnd;
    }

    bool AreSameObject(Platform::Object^ left, Platform::Object^ right)
    {
        if (left == nullptr || right == nullptr)
        {
            return left == right;
        }

        Microsoft::WRL::ComPtr<IUnknown> leftIdentity;
        Microsoft::WRL::ComPtr<IUnknown> rightIdentity;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(left)->QueryInterface(IID_PPV_ARGS(&leftIdentity)));
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(right)->QueryInterface(IID_PPV_ARGS(&rightIdentity)));
        return leftIdentity.Get() == rightIdentity.Get();
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    void WindowIntegrationTests::GetWindowThrowsOnNullDependencyObject()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            bool threwInvalidArg = false;
            try
            {
                auto result = xaml::Window::GetWindow(nullptr);
                UNREFERENCED_PARAMETER(result);
            }
            catch (Platform::InvalidArgumentException^)
            {
                threwInvalidArg = true;
            }
            VERIFY_IS_TRUE(threwInvalidArg, L"Window.GetWindow(nullptr) should fail with E_INVALIDARG.");
        });
    }

    void WindowIntegrationTests::GetWindowHandlesClosedCancelAndContentSwap()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto window = ref new xaml::Window();
            auto closeGuard = wil::scope_exit([&]() { window->Close(); });

            auto firstContent = ref new xaml_controls::Button();
            firstContent->Content = L"First";
            window->Content = firstContent;

            // Resolves even before Activate().
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(firstContent)));

            window->Activate();
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(firstContent)));

            // Swapping Window.Content detaches firstContent and attaches secondContent.
            auto secondContent = ref new xaml_controls::Button();
            secondContent->Content = L"Second";
            window->Content = secondContent;
            VERIFY_IS_NULL(xaml::Window::GetWindow(firstContent));
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(secondContent)));

            bool cancelClose = true;
            bool observedDuringClosed = false;
            bool matchedDuringClosed = false;

            auto token = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^ args)
                {
                    observedDuringClosed = true;
                    matchedDuringClosed = AreSameObject(window, xaml::Window::GetWindow(secondContent));
                    if (cancelClose)
                    {
                        args->Handled = true;
                    }
                });
            auto unreg = wil::scope_exit([&]() { window->Closed -= token; });

            // Canceled close keeps the Window open and content resolvable.
            window->Close();
            VERIFY_IS_TRUE(observedDuringClosed);
            VERIFY_IS_TRUE(matchedDuringClosed);
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(secondContent)));

            // Allowing Close to complete makes GetWindow return nullptr.
            cancelClose = false;
            observedDuringClosed = false;
            matchedDuringClosed = false;
            window->Close();
            VERIFY_IS_TRUE(observedDuringClosed);
            VERIFY_IS_TRUE(matchedDuringClosed);
            VERIFY_IS_NULL(xaml::Window::GetWindow(secondContent));
        });
    }

    void WindowIntegrationTests::GetWindowReturnsHostingWindowAcrossMultipleWindows()
    {
        TestCleanupWrapper cleanup;

        xaml::Window^ windowA = nullptr;
        xaml::Window^ windowB = nullptr;
        xaml_controls::Grid^ rootA = nullptr;
        xaml_controls::Grid^ rootB = nullptr;
        xaml_controls::Button^ deepButtonA = nullptr;
        xaml_controls::Button^ deepButtonB = nullptr;
        xaml_controls::Border^ movableBorder = nullptr;

        auto closeWindows = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                if (windowA) { windowA->Close(); windowA = nullptr; }
                if (windowB) { windowB->Close(); windowB = nullptr; }
            });
        });

        RunOnUIThread([&]()
        {
            windowA = ref new xaml::Window();
            windowB = ref new xaml::Window();

            rootA = ref new xaml_controls::Grid();
            auto stackA = ref new xaml_controls::StackPanel();
            movableBorder = ref new xaml_controls::Border();
            deepButtonA = ref new xaml_controls::Button();
            deepButtonA->Content = L"Button A";
            movableBorder->Child = deepButtonA;
            stackA->Children->Append(movableBorder);
            rootA->Children->Append(stackA);
            windowA->Content = rootA;

            rootB = ref new xaml_controls::Grid();
            auto borderB = ref new xaml_controls::Border();
            deepButtonB = ref new xaml_controls::Button();
            deepButtonB->Content = L"Button B";
            borderB->Child = deepButtonB;
            rootB->Children->Append(borderB);
            windowB->Content = rootB;

            // Works as soon as content is attached to each Window (before Activate).
            VERIFY_IS_TRUE(AreSameObject(windowA, xaml::Window::GetWindow(rootA)));
            VERIFY_IS_TRUE(AreSameObject(windowA, xaml::Window::GetWindow(deepButtonA)));
            VERIFY_IS_TRUE(AreSameObject(windowB, xaml::Window::GetWindow(rootB)));
            VERIFY_IS_TRUE(AreSameObject(windowB, xaml::Window::GetWindow(deepButtonB)));

            windowA->Activate();
            windowB->Activate();
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameObject(windowA, xaml::Window::GetWindow(deepButtonA)));
            VERIFY_IS_TRUE(AreSameObject(windowB, xaml::Window::GetWindow(deepButtonB)));

            // Reparent movableBorder (containing deepButtonA) from Window A to Window B.
            auto stackA = safe_cast<xaml_controls::StackPanel^>(rootA->Children->GetAt(0));
            stackA->Children->Clear();

            // While detached between windows, GetWindow returns nullptr.
            VERIFY_IS_NULL(xaml::Window::GetWindow(movableBorder));
            VERIFY_IS_NULL(xaml::Window::GetWindow(deepButtonA));

            rootB->Children->Append(movableBorder);
            VERIFY_IS_TRUE(AreSameObject(windowB, xaml::Window::GetWindow(movableBorder)));
            VERIFY_IS_TRUE(AreSameObject(windowB, xaml::Window::GetWindow(deepButtonA)));
        });
    }

    void WindowIntegrationTests::GetWindowReturnsNullForDetachedElements()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            // Never-attached elements return nullptr.
            auto detachedButton = ref new xaml_controls::Button();
            auto detachedGrid = ref new xaml_controls::Grid();
            detachedGrid->Children->Append(detachedButton);
            VERIFY_IS_NULL(xaml::Window::GetWindow(detachedGrid));
            VERIFY_IS_NULL(xaml::Window::GetWindow(detachedButton));

            auto window = ref new xaml::Window();
            auto closeGuard = wil::scope_exit([&]() { window->Close(); });

            auto root = ref new xaml_controls::Grid();
            auto child = ref new xaml_controls::Button();
            root->Children->Append(child);
            window->Content = root;
            window->Activate();

            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(root)));
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(child)));

            // Removing child from root immediately returns nullptr (must not use stale VisualTree).
            root->Children->Clear();
            VERIFY_IS_NULL(xaml::Window::GetWindow(child));
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(root)));

            // Clearing Window.Content detaches root as well.
            window->Content = nullptr;
            VERIFY_IS_NULL(xaml::Window::GetWindow(root));
        });
    }

    void WindowIntegrationTests::GetWindowReturnsHostingWindowForPopupsFlyoutsDialogsAndTextElements()
    {
        TestCleanupWrapper cleanup;

        xaml::Window^ window = nullptr;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Button^ flyoutTarget = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_controls::Border^ popupChild = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        xaml_controls::Button^ flyoutContent = nullptr;
        xaml_controls::MenuFlyout^ menuFlyout = nullptr;
        xaml_controls::MenuFlyoutItem^ menuItem = nullptr;
        xaml_controls::ContentDialog^ dialog = nullptr;
        xaml_controls::TextBlock^ dialogContent = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_docs::Run^ run = nullptr;

        auto closeWindow = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                if (dialog) { dialog->Hide(); dialog = nullptr; }
                if (menuFlyout) { menuFlyout->Hide(); menuFlyout = nullptr; }
                if (flyout) { flyout->Hide(); flyout = nullptr; }
                if (popup) { popup->IsOpen = false; popup = nullptr; }
                if (window) { window->Close(); window = nullptr; }
            });
        });

        RunOnUIThread([&]()
        {
            window = ref new xaml::Window();
            root = ref new xaml_controls::Grid();

            flyoutTarget = ref new xaml_controls::Button();
            flyoutTarget->Content = L"Host";
            root->Children->Append(flyoutTarget);

            // TextElement (non-UIElement DependencyObject) inside TextBlock.
            textBlock = ref new xaml_controls::TextBlock();
            run = ref new xaml_docs::Run();
            run->Text = L"Inline Run";
            textBlock->Inlines->Append(run);
            root->Children->Append(textBlock);

            // Popup placed in the visual tree.
            popup = ref new xaml_primitives::Popup();
            popupChild = ref new xaml_controls::Border();
            popupChild->Width = 80;
            popupChild->Height = 40;
            popup->Child = popupChild;
            root->Children->Append(popup);

            window->Content = root;
            window->Activate();
        });

        TestServices::WindowHelper->WaitForIdle();

        // TextElement (Run) resolves while attached and returns nullptr when detached.
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(run)));
            textBlock->Inlines->Clear();
            VERIFY_IS_NULL(xaml::Window::GetWindow(run));
            textBlock->Inlines->Append(run);
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(run)));

            // Popup in tree resolves; its child resolves while open and returns nullptr when closed.
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(popup)));
            popup->IsOpen = true;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(popupChild)));
            popup->IsOpen = false;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(xaml::Window::GetWindow(popupChild));

            // Flyout content resolves while shown and returns nullptr after Hide.
            flyout = ref new xaml_controls::Flyout();
            flyoutContent = ref new xaml_controls::Button();
            flyoutContent->Content = L"Flyout Button";
            flyout->Content = flyoutContent;
            flyout->ShowAt(flyoutTarget);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(flyoutContent)));
            flyout->Hide();
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(xaml::Window::GetWindow(flyoutContent));

            // MenuFlyout / MenuFlyoutItem resolves while shown.
            menuFlyout = ref new xaml_controls::MenuFlyout();
            menuItem = ref new xaml_controls::MenuFlyoutItem();
            menuItem->Text = L"Action";
            menuFlyout->Items->Append(menuItem);
            menuFlyout->ShowAt(flyoutTarget);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(menuItem)));
            menuFlyout->Hide();
        });

        TestServices::WindowHelper->WaitForIdle();

        // ContentDialog and its content resolve while open.
        auto dialogOpenedEvent = std::make_shared<Event>();
        RunOnUIThread([&]()
        {
            dialog = ref new xaml_controls::ContentDialog();
            dialog->XamlRoot = root->XamlRoot;
            dialog->Title = L"Dialog";
            dialogContent = ref new xaml_controls::TextBlock();
            dialogContent->Text = L"Dialog body";
            dialog->Content = dialogContent;
            dialog->CloseButtonText = L"Close";
            dialog->Opened += ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogOpenedEventArgs^>(
                [dialogOpenedEvent](xaml_controls::ContentDialog^, xaml_controls::ContentDialogOpenedEventArgs^)
                {
                    dialogOpenedEvent->Set();
                });
            dialog->ShowAsync();
        });

        dialogOpenedEvent->WaitForDefault();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(dialog)));
            VERIFY_IS_TRUE(AreSameObject(window, xaml::Window::GetWindow(dialogContent)));
            dialog->Hide();
        });

        TestServices::WindowHelper->WaitForIdle();
    }

    void WindowIntegrationTests::GetWindowReturnsNullAfterWindowClosed()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto windowA = ref new xaml::Window();
            auto windowB = ref new xaml::Window();
            auto closeGuardA = wil::scope_exit([&]() { windowA->Close(); });
            auto closeGuardB = wil::scope_exit([&]() { windowB->Close(); });

            auto buttonA = ref new xaml_controls::Button();
            buttonA->Content = L"A";
            windowA->Content = buttonA;

            auto buttonB = ref new xaml_controls::Button();
            buttonB->Content = L"B";
            windowB->Content = buttonB;

            windowA->Activate();
            windowB->Activate();

            bool observedClosed = false;
            bool buttonMatchedDuringClosed = false;
            auto token = windowA->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [&](Platform::Object^, xaml::WindowEventArgs^)
                {
                    observedClosed = true;
                    buttonMatchedDuringClosed = AreSameObject(windowA, xaml::Window::GetWindow(buttonA));
                });
            auto unreg = wil::scope_exit([&]() { windowA->Closed -= token; });

            windowA->Close();

            VERIFY_IS_TRUE(observedClosed);
            VERIFY_IS_TRUE(buttonMatchedDuringClosed);
            VERIFY_IS_NULL(xaml::Window::GetWindow(buttonA));

            // Closing windowA must not affect windowB.
            VERIFY_IS_TRUE(AreSameObject(windowB, xaml::Window::GetWindow(buttonB)));
        });
    }

    void WindowIntegrationTests::GetWindowReturnsNullForStandaloneDesktopWindowXamlSource()
    {
        TestCleanupWrapper cleanup;

        HWND standaloneHwnd = nullptr;
        xaml_hosting::DesktopWindowXamlSource^ standaloneIsland = nullptr;
        xaml::Window^ hostWindow = nullptr;
        xaml_hosting::DesktopWindowXamlSource^ childIslandOnWindowHwnd = nullptr;
        xaml_controls::Button^ standaloneButton = nullptr;
        xaml_controls::Button^ windowButton = nullptr;
        xaml_controls::Button^ childIslandButton = nullptr;

        auto cleanupScope = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                if (childIslandOnWindowHwnd)
                {
                    childIslandOnWindowHwnd->Content = nullptr;
                    delete childIslandOnWindowHwnd;
                    childIslandOnWindowHwnd = nullptr;
                }
                if (hostWindow)
                {
                    hostWindow->Close();
                    hostWindow = nullptr;
                }
                if (standaloneIsland)
                {
                    standaloneIsland->Content = nullptr;
                    delete standaloneIsland;
                    standaloneIsland = nullptr;
                }
                if (standaloneHwnd)
                {
                    ::DestroyWindow(standaloneHwnd);
                    standaloneHwnd = nullptr;
                }
            });
        });

        RunOnUIThread([&]()
        {
            // 1. Standalone Win32 HWND + DesktopWindowXamlSource (no Microsoft.UI.Xaml.Window).
            standaloneHwnd = CreateStandaloneHostHwnd(80, 80, 240, 160);
            standaloneIsland = ref new xaml_hosting::DesktopWindowXamlSource();
            standaloneIsland->Initialize(WindowIdFromHwnd(standaloneHwnd));
            standaloneIsland->SiteBridge->MoveAndResize({ 0, 0, 240, 160 });
            standaloneButton = ref new xaml_controls::Button();
            standaloneButton->Content = L"Standalone Island";
            standaloneIsland->Content = standaloneButton;

            // 2. Standalone DesktopWindowXamlSource explicitly parented to an open Window's HWND.
            //    Must still return nullptr (unlike HWND-parent lookup which would falsely match hostWindow).
            hostWindow = ref new xaml::Window();
            windowButton = ref new xaml_controls::Button();
            windowButton->Content = L"Window Content";
            hostWindow->Content = windowButton;
            hostWindow->Activate();

            HWND hostHwnd = GetWindowHandle(hostWindow);
            childIslandOnWindowHwnd = ref new xaml_hosting::DesktopWindowXamlSource();
            childIslandOnWindowHwnd->Initialize(WindowIdFromHwnd(hostHwnd));
            childIslandOnWindowHwnd->SiteBridge->MoveAndResize({ 0, 0, 120, 60 });
            childIslandButton = ref new xaml_controls::Button();
            childIslandButton->Content = L"Child Island On Window HWND";
            childIslandOnWindowHwnd->Content = childIslandButton;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(xaml::Window::GetWindow(standaloneButton));
            VERIFY_IS_NULL(xaml::Window::GetWindow(childIslandButton));
            VERIFY_IS_TRUE(AreSameObject(hostWindow, xaml::Window::GetWindow(windowButton)));
        });
    }

} } } } } }
#endif // MUX_PRERELEASE
