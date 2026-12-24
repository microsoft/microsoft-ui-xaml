// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <microsoft.ui.xaml.window.h>
#include <shobjidl_core.h>
#include <robuffer.h>
#include <wrl.h>
#include <cmath>
#include <limits>
#include <string>
#include <thread>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#ifdef MUX_PRERELEASE
namespace
{
    HWND GetHwndForTaskbar(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> native;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&native)));
        HWND hwnd{};
        VERIFY_SUCCEEDED(native->get_WindowHandle(&hwnd));
        VERIFY_IS_TRUE(hwnd != nullptr);
        return hwnd;
    }

    xaml_imaging::WriteableBitmap^ CreateSolidWriteableBitmap(int width, int height, BYTE b, BYTE g, BYTE r, BYTE a)
    {
        auto bmp = ref new xaml_imaging::WriteableBitmap(width, height);
        Microsoft::WRL::ComPtr<Windows::Storage::Streams::IBufferByteAccess> byteAccess;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(bmp->PixelBuffer)->QueryInterface(IID_PPV_ARGS(&byteAccess)));
        BYTE* pixels = nullptr;
        VERIFY_SUCCEEDED(byteAccess->Buffer(&pixels));
        for (int i = 0; i < width * height; ++i)
        {
            pixels[i * 4 + 0] = b;
            pixels[i * 4 + 1] = g;
            pixels[i * 4 + 2] = r;
            pixels[i * 4 + 3] = a;
        }
        bmp->Invalidate();
        return bmp;
    }

    ref class TestThumbCommand sealed : public xaml_input::ICommand
    {
    public:
        TestThumbCommand(bool canExecute)
            : m_canExecute(canExecute)
        {
        }

        property int ExecuteCount
        {
            int get() { return m_executeCount; }
        }

        property Platform::Object^ LastParameter
        {
            Platform::Object^ get() { return m_lastParameter; }
        }

        void SetCanExecute(bool canExecute)
        {
            m_canExecute = canExecute;
            CanExecuteChanged(this, nullptr);
        }

        virtual event wf::EventHandler<Platform::Object^>^ CanExecuteChanged;

        virtual bool CanExecute(Platform::Object^ /*parameter*/)
        {
            return m_canExecute;
        }

        virtual void Execute(Platform::Object^ parameter)
        {
            ++m_executeCount;
            m_lastParameter = parameter;
        }

    private:
        bool m_canExecute = true;
        int m_executeCount = 0;
        Platform::Object^ m_lastParameter = nullptr;
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window
{
    void WindowIntegrationTests::TaskbarItemInfoDefaultsCoercionAndRoundTrip()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            VERIFY_IS_NULL(window->TaskbarItemInfo);

            auto info = ref new xaml::TaskbarItemInfo();
            VERIFY_ARE_EQUAL(xaml::TaskbarItemProgressState::None, info->ProgressState);
            VERIFY_ARE_EQUAL(0.0, info->ProgressValue);
            VERIFY_IS_NULL(info->Overlay);
            VERIFY_ARE_EQUAL(Platform::StringReference(L""), info->Description);
            VERIFY_ARE_EQUAL(0.0, info->ThumbnailClipMargin.Left);
            VERIFY_ARE_EQUAL(0.0, info->ThumbnailClipMargin.Top);
            VERIFY_ARE_EQUAL(0.0, info->ThumbnailClipMargin.Right);
            VERIFY_ARE_EQUAL(0.0, info->ThumbnailClipMargin.Bottom);
            VERIFY_IS_NOT_NULL(info->ThumbButtonInfos);
            VERIFY_ARE_EQUAL(0u, info->ThumbButtonInfos->Size);

            // ProgressValue coercion: clamp [0, 1] and NaN -> 0.
            info->ProgressValue = -0.5;
            VERIFY_ARE_EQUAL(0.0, info->ProgressValue);
            info->ProgressValue = 1.75;
            VERIFY_ARE_EQUAL(1.0, info->ProgressValue);
            info->ProgressValue = std::numeric_limits<double>::quiet_NaN();
            VERIFY_ARE_EQUAL(0.0, info->ProgressValue);
            info->ProgressValue = 0.42;
            VERIFY_ARE_EQUAL(0.42, info->ProgressValue);

            // ProgressState valid round-trip and invalid coercion -> None.
            info->ProgressState = xaml::TaskbarItemProgressState::Indeterminate;
            VERIFY_ARE_EQUAL(xaml::TaskbarItemProgressState::Indeterminate, info->ProgressState);
            info->ProgressState = xaml::TaskbarItemProgressState::Normal;
            VERIFY_ARE_EQUAL(xaml::TaskbarItemProgressState::Normal, info->ProgressState);
            info->ProgressState = xaml::TaskbarItemProgressState::Error;
            VERIFY_ARE_EQUAL(xaml::TaskbarItemProgressState::Error, info->ProgressState);
            info->ProgressState = xaml::TaskbarItemProgressState::Paused;
            VERIFY_ARE_EQUAL(xaml::TaskbarItemProgressState::Paused, info->ProgressState);
            info->ProgressState = static_cast<xaml::TaskbarItemProgressState>(99);
            VERIFY_ARE_EQUAL(xaml::TaskbarItemProgressState::None, info->ProgressState);

            // ThumbnailClipMargin valid round-trip and invalid (negative/NaN/Infinity) coercion -> empty.
            info->ThumbnailClipMargin = xaml::Thickness{ 10, 20, 30, 40 };
            VERIFY_ARE_EQUAL(10.0, info->ThumbnailClipMargin.Left);
            VERIFY_ARE_EQUAL(20.0, info->ThumbnailClipMargin.Top);
            VERIFY_ARE_EQUAL(30.0, info->ThumbnailClipMargin.Right);
            VERIFY_ARE_EQUAL(40.0, info->ThumbnailClipMargin.Bottom);

            info->ThumbnailClipMargin = xaml::Thickness{ -1, 5, 5, 5 };
            VERIFY_ARE_EQUAL(0.0, info->ThumbnailClipMargin.Left);
            VERIFY_ARE_EQUAL(0.0, info->ThumbnailClipMargin.Top);

            info->ThumbnailClipMargin = xaml::Thickness{ std::numeric_limits<double>::quiet_NaN(), 5, 5, 5 };
            VERIFY_ARE_EQUAL(0.0, info->ThumbnailClipMargin.Left);

            info->ThumbnailClipMargin = xaml::Thickness{ 5, std::numeric_limits<double>::infinity(), 5, 5 };
            VERIFY_ARE_EQUAL(0.0, info->ThumbnailClipMargin.Top);

            // ThumbButtonInfo defaults and Description truncation to 259 chars.
            auto btn = ref new xaml::ThumbButtonInfo();
            VERIFY_ARE_EQUAL(xaml::Visibility::Visible, btn->Visibility);
            VERIFY_IS_FALSE(btn->DismissWhenClicked);
            VERIFY_IS_NULL(btn->ImageSource);
            VERIFY_IS_TRUE(btn->IsBackgroundVisible);
            VERIFY_ARE_EQUAL(Platform::StringReference(L""), btn->Description);
            VERIFY_IS_TRUE(btn->IsEnabled);
            VERIFY_IS_TRUE(btn->IsInteractive);
            VERIFY_IS_NULL(btn->Command);
            VERIFY_IS_NULL(btn->CommandParameter);

            std::wstring longTip(300, L'A');
            btn->Description = ref new Platform::String(longTip.c_str());
            VERIFY_ARE_EQUAL(259u, btn->Description->Length());

            // Attach to window and verify round-trip.
            window->TaskbarItemInfo = info;
            VERIFY_ARE_EQUAL(info, window->TaskbarItemInfo);
        });
    }

    void WindowIntegrationTests::TaskbarItemInfoXamlMarkupAndResources()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(safe_cast<xaml::Window^>(xaml_markup::XamlReader::Load(
                L"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <Window.TaskbarItemInfo>"
                L"    <TaskbarItemInfo ProgressState='Normal' ProgressValue='0.65' Description='Uploading' ThumbnailClipMargin='10,20,30,40'>"
                L"      <TaskbarItemInfo.ThumbButtonInfos>"
                L"        <ThumbButtonInfo Description='Play' DismissWhenClicked='True' IsBackgroundVisible='False'/>"
                L"        <ThumbButtonInfo Description='Pause' IsEnabled='False' IsInteractive='False'/>"
                L"      </TaskbarItemInfo.ThumbButtonInfos>"
                L"    </TaskbarItemInfo>"
                L"  </Window.TaskbarItemInfo>"
                L"  <Grid/>"
                L"</Window>")));

            auto info = window->TaskbarItemInfo;
            VERIFY_IS_NOT_NULL(info);
            VERIFY_ARE_EQUAL(xaml::TaskbarItemProgressState::Normal, info->ProgressState);
            VERIFY_IS_TRUE(std::fabs(info->ProgressValue - 0.65) < 1e-5);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Uploading"), info->Description);
            VERIFY_ARE_EQUAL(10.0, info->ThumbnailClipMargin.Left);
            VERIFY_ARE_EQUAL(20.0, info->ThumbnailClipMargin.Top);
            VERIFY_ARE_EQUAL(30.0, info->ThumbnailClipMargin.Right);
            VERIFY_ARE_EQUAL(40.0, info->ThumbnailClipMargin.Bottom);

            VERIFY_IS_NOT_NULL(info->ThumbButtonInfos);
            VERIFY_ARE_EQUAL(2u, info->ThumbButtonInfos->Size);

            auto btn0 = info->ThumbButtonInfos->GetAt(0);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Play"), btn0->Description);
            VERIFY_IS_TRUE(btn0->DismissWhenClicked);
            VERIFY_IS_FALSE(btn0->IsBackgroundVisible);
            VERIFY_IS_TRUE(btn0->IsEnabled);

            auto btn1 = info->ThumbButtonInfos->GetAt(1);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Pause"), btn1->Description);
            VERIFY_IS_FALSE(btn1->IsEnabled);
            VERIFY_IS_FALSE(btn1->IsInteractive);
        });
    }

    void WindowIntegrationTests::TaskbarItemInfoThumbButtonClickAndCommand()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;

        int clickCount0 = 0;
        int clickCount1 = 0;
        int clickCount2 = 0;
        int clickCount3 = 0;
        TestThumbCommand^ cmd0 = nullptr;
        TestThumbCommand^ cmd1 = nullptr;
        TestThumbCommand^ cmd2 = nullptr;
        TestThumbCommand^ cmd3 = nullptr;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetHwndForTaskbar(window.get());

            auto info = ref new xaml::TaskbarItemInfo();

            // Button 0: active + command
            auto btn0 = ref new xaml::ThumbButtonInfo();
            btn0->Description = L"Active";
            cmd0 = ref new TestThumbCommand(true);
            btn0->Command = cmd0;
            btn0->CommandParameter = L"param-0";
            btn0->Click += ref new wf::TypedEventHandler<xaml::ThumbButtonInfo^, Platform::Object^>(
                [btn0, &clickCount0](xaml::ThumbButtonInfo^ sender, Platform::Object^ /*args*/)
                {
                    VERIFY_ARE_EQUAL(btn0, sender);
                    ++clickCount0;
                });

            // Button 1: disabled
            auto btn1 = ref new xaml::ThumbButtonInfo();
            btn1->IsEnabled = false;
            cmd1 = ref new TestThumbCommand(true);
            btn1->Command = cmd1;
            btn1->Click += ref new wf::TypedEventHandler<xaml::ThumbButtonInfo^, Platform::Object^>(
                [&](xaml::ThumbButtonInfo^, Platform::Object^) { ++clickCount1; });

            // Button 2: non-interactive
            auto btn2 = ref new xaml::ThumbButtonInfo();
            btn2->IsInteractive = false;
            cmd2 = ref new TestThumbCommand(true);
            btn2->Command = cmd2;
            btn2->Click += ref new wf::TypedEventHandler<xaml::ThumbButtonInfo^, Platform::Object^>(
                [&](xaml::ThumbButtonInfo^, Platform::Object^) { ++clickCount2; });

            // Button 3: collapsed
            auto btn3 = ref new xaml::ThumbButtonInfo();
            btn3->Visibility = xaml::Visibility::Collapsed;
            cmd3 = ref new TestThumbCommand(true);
            btn3->Command = cmd3;
            btn3->Click += ref new wf::TypedEventHandler<xaml::ThumbButtonInfo^, Platform::Object^>(
                [&](xaml::ThumbButtonInfo^, Platform::Object^) { ++clickCount3; });

            info->ThumbButtonInfos->Append(btn0);
            info->ThumbButtonInfos->Append(btn1);
            info->ThumbButtonInfos->Append(btn2);
            info->ThumbButtonInfos->Append(btn3);

            window->TaskbarItemInfo = info;
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Click button 0 -> fires Click and Command.Execute with CommandParameter.
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(1, clickCount0);
            VERIFY_ARE_EQUAL(1, cmd0->ExecuteCount);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"param-0"), safe_cast<Platform::String^>(cmd0->LastParameter));

            // Disable via Command.CanExecuteChanged -> click is suppressed.
            cmd0->SetCanExecute(false);
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(1, clickCount0);
            VERIFY_ARE_EQUAL(1, cmd0->ExecuteCount);

            // Re-enable via Command.CanExecuteChanged -> click works again.
            cmd0->SetCanExecute(true);
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(2, clickCount0);
            VERIFY_ARE_EQUAL(2, cmd0->ExecuteCount);

            // Disabled, non-interactive, collapsed, and out-of-range buttons must not fire.
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(1, THBN_CLICKED), 0);
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(2, THBN_CLICKED), 0);
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(3, THBN_CLICKED), 0);
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(6, THBN_CLICKED), 0);
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(9, THBN_CLICKED), 0);

            VERIFY_ARE_EQUAL(0, clickCount1);
            VERIFY_ARE_EQUAL(0, cmd1->ExecuteCount);
            VERIFY_ARE_EQUAL(0, clickCount2);
            VERIFY_ARE_EQUAL(0, cmd2->ExecuteCount);
            VERIFY_ARE_EQUAL(0, clickCount3);
            VERIFY_ARE_EQUAL(0, cmd3->ExecuteCount);
        });
    }

    void WindowIntegrationTests::TaskbarItemInfoLiveUpdatesOverlayExplorerRestartAndLifecycle()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;
        int firstClickCount = 0;
        int secondClickCount = 0;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetHwndForTaskbar(window.get());
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto info1 = ref new xaml::TaskbarItemInfo();
            info1->ProgressState = xaml::TaskbarItemProgressState::Normal;
            info1->ProgressValue = 0.5;
            info1->Description = L"Downloading 50%";
            info1->Overlay = CreateSolidWriteableBitmap(16, 16, 0, 200, 0, 255);
            info1->ThumbnailClipMargin = xaml::Thickness{ 8, 8, 8, 8 };

            auto btn1 = ref new xaml::ThumbButtonInfo();
            btn1->Description = L"Button 1";
            btn1->ImageSource = CreateSolidWriteableBitmap(16, 16, 255, 128, 0, 255);
            btn1->Click += ref new wf::TypedEventHandler<xaml::ThumbButtonInfo^, Platform::Object^>(
                [&](xaml::ThumbButtonInfo^, Platform::Object^) { ++firstClickCount; });
            info1->ThumbButtonInfos->Append(btn1);

            window->TaskbarItemInfo = info1;

            // Live property mutations + Explorer restart message (WM_TASKBARBUTTONCREATED).
            info1->ProgressValue = 0.85;
            info1->ProgressState = xaml::TaskbarItemProgressState::Paused;
            info1->Description = L"Paused at 85%";
            btn1->Description = L"Resume";

            const UINT wmTaskbarButtonCreated = ::RegisterWindowMessageW(L"TaskbarButtonCreated");
            VERIFY_IS_TRUE(wmTaskbarButtonCreated != 0);
            ::SendMessageW(hwnd, wmTaskbarButtonCreated, 0, 0);

            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(1, firstClickCount);

            // Resize window to exercise ThumbnailClipMargin update on WM_SIZE.
            window->AppWindow->Resize({ 640, 420 });

            // Swap to a second TaskbarItemInfo; old one must detach cleanly.
            auto info2 = ref new xaml::TaskbarItemInfo();
            auto btn2 = ref new xaml::ThumbButtonInfo();
            btn2->Click += ref new wf::TypedEventHandler<xaml::ThumbButtonInfo^, Platform::Object^>(
                [&](xaml::ThumbButtonInfo^, Platform::Object^) { ++secondClickCount; });
            info2->ThumbButtonInfos->Append(btn2);

            window->TaskbarItemInfo = info2;
            info1->ProgressValue = 0.1; // Mutating detached TaskbarItemInfo must be safe.

            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(1, firstClickCount);
            VERIFY_ARE_EQUAL(1, secondClickCount);

            // Clear TaskbarItemInfo to nullptr; clicks must no longer dispatch.
            window->TaskbarItemInfo = nullptr;
            VERIFY_IS_NULL(window->TaskbarItemInfo);
            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(1, secondClickCount);
        });
    }

    void WindowIntegrationTests::TaskbarItemInfoClosedWindowAndCrossThread()
    {
        TestCleanupWrapper cleanup;
        xaml::Window^ window = nullptr;
        xaml::TaskbarItemInfo^ info = nullptr;

        auto getHResult = [](auto&& action) -> HRESULT
        {
            try
            {
                action();
                return S_OK;
            }
            catch (Platform::Exception^ ex)
            {
                return ex->HResult;
            }
        };

        RunOnUIThread([&]()
        {
            window = ref new xaml::Window();
            info = ref new xaml::TaskbarItemInfo();
            window->TaskbarItemInfo = info;
        });

        // Cross-thread access must fail with RPC_E_WRONG_THREAD.
        HRESULT getThreadHr = S_OK;
        HRESULT putThreadHr = S_OK;
        std::thread bgThread([&]()
        {
            getThreadHr = getHResult([&]() { (void)window->TaskbarItemInfo; });
            putThreadHr = getHResult([&]() { window->TaskbarItemInfo = nullptr; });
        });
        bgThread.join();
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, getThreadHr);
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, putThreadHr);

        // Post-Close access must fail with E_INVALID_OPERATION and detached TaskbarItemInfo mutations must be safe.
        RunOnUIThread([&]()
        {
            constexpr HRESULT closedError = HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION);
            window->Close();
            VERIFY_ARE_EQUAL(closedError, getHResult([&]() { (void)window->TaskbarItemInfo; }));
            VERIFY_ARE_EQUAL(closedError, getHResult([&]() { window->TaskbarItemInfo = nullptr; }));

            info->ProgressState = xaml::TaskbarItemProgressState::Error;
            info->ProgressValue = 0.75;
            info->Description = L"Mutated after close";
            window = nullptr;
            info = nullptr;
        });
    }

} } } } } }
#endif // MUX_PRERELEASE
