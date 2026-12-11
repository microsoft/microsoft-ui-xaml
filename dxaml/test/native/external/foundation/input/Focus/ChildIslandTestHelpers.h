// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>

#ifdef BUILD_WINDOWS
    #error "BUILD_WINDOWS must not be defined."
#endif
#include <Microsoft.UI.Interop.h>

#include <functional>
#include <memory>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input {

        // A second XAML island, with its own content root, hosted in a child window of the test window, on the test's
        // UI thread.
        struct ChildIsland
        {
            HWND hwnd = nullptr;
            xaml_hosting::DesktopWindowXamlSource^ source = nullptr;
            // When set, runs on the UI thread right before the island is closed, e.g. to detach event handlers from it.
            std::function<void(xaml_hosting::DesktopWindowXamlSource^)> beforeClose;
        };

        // Registers the child window class. Called on the UI thread.
        inline void RegisterChildWindowClass(const wchar_t* windowClassName)
        {
            WNDCLASSEXW windowClass = {};
            windowClass.cbSize = sizeof(windowClass);
            windowClass.lpfnWndProc = ::DefWindowProcW;
            windowClass.hInstance = ::GetModuleHandleW(nullptr);
            windowClass.lpszClassName = windowClassName;
            if (!::RegisterClassExW(&windowClass))
            {
                VERIFY_ARE_EQUAL(static_cast<DWORD>(ERROR_CLASS_ALREADY_EXISTS), ::GetLastError());
            }
        }

        // Closes the island (with whatever content it still hosts) and destroys its window on the UI thread. Called
        // from scope guards, so it must not throw.
        inline void CloseChildIsland(const std::shared_ptr<ChildIsland>& island)
        {
            try
            {
                ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([island]()
                {
                    if (island->source)
                    {
                        try
                        {
                            if (island->beforeClose)
                            {
                                island->beforeClose(island->source);
                            }
                            delete island->source;
                        }
                        catch (...)
                        {
                        }
                        island->source = nullptr;
                    }
                    if (island->hwnd)
                    {
                        ::DestroyWindow(island->hwnd);
                        island->hwnd = nullptr;
                    }
                });
                ::test_infra::TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
            }
        }

        // Creates the island in a child window of the test window, at childWindowRect (in the test window's client
        // coordinates), hosting the given content (which may be null). configure, when set, runs on the UI thread once
        // the island hosts the content. TIsland is ChildIsland or a type derived from it that holds test observations.
        template <typename TIsland = ChildIsland>
        std::shared_ptr<TIsland> CreateChildIsland(
            const wchar_t* windowClassName,
            const RECT& childWindowRect,
            xaml::UIElement^ content,
            const std::function<void(TIsland&)>& configure = nullptr)
        {
            auto island = std::make_shared<TIsland>();
            // Release whatever was created if any step below fails.
            auto closeOnFailure = wil::scope_exit([island]() { CloseChildIsland(island); });

            ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
            {
                RegisterChildWindowClass(windowClassName);

                auto mainRoot = ::test_infra::TestServices::WindowHelper->WindowContent->XamlRoot;
                VERIFY_IS_NOT_NULL(mainRoot);
                ABI::Microsoft::UI::WindowId mainWindowId{ mainRoot->ContentIslandEnvironment->AppWindowId.Value };
                HWND mainHwnd = nullptr;
                VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(mainWindowId, &mainHwnd));
                VERIFY_IS_NOT_NULL(mainHwnd);

                island->hwnd = ::CreateWindowExW(
                    0, windowClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                    childWindowRect.left, childWindowRect.top,
                    childWindowRect.right - childWindowRect.left, childWindowRect.bottom - childWindowRect.top,
                    mainHwnd, nullptr, ::GetModuleHandleW(nullptr), nullptr);
                VERIFY_IS_NOT_NULL(island->hwnd);

                ABI::Microsoft::UI::WindowId childWindowId{};
                VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowIdFromWindow(island->hwnd, &childWindowId));

                island->source = ref new xaml_hosting::DesktopWindowXamlSource();
                island->source->Initialize(::Microsoft::UI::WindowId{ childWindowId.Value });
                island->source->Content = content;

                if (configure)
                {
                    configure(*island);
                }
            });
            ::test_infra::TestServices::WindowHelper->WaitForIdle();

            // Back on the test thread: the child window and the island exist, and the island hosts the content.
            VERIFY_IS_NOT_NULL(island->hwnd);
            VERIFY_IS_TRUE(!!::IsWindow(island->hwnd));
            VERIFY_IS_NOT_NULL(island->source);
            bool contentIsHosted = false;
            ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
            {
                Platform::Object^ hostedContent = island->source->Content;
                if (content == nullptr || hostedContent == nullptr)
                {
                    contentIsHosted = content == nullptr && hostedContent == nullptr;
                }
                else
                {
                    ::Microsoft::WRL::ComPtr<IUnknown> hostedIdentity;
                    ::Microsoft::WRL::ComPtr<IUnknown> contentIdentity;
                    contentIsHosted =
                        SUCCEEDED(reinterpret_cast<IInspectable*>(hostedContent)->QueryInterface(IID_PPV_ARGS(&hostedIdentity))) &&
                        SUCCEEDED(reinterpret_cast<IInspectable*>(content)->QueryInterface(IID_PPV_ARGS(&contentIdentity))) &&
                        hostedIdentity.Get() == contentIdentity.Get() &&
                        content->XamlRoot != nullptr;
                }
            });
            VERIFY_IS_TRUE(contentIsHosted);

            closeOnFailure.release();
            return island;
        }

    } }
} } } }
