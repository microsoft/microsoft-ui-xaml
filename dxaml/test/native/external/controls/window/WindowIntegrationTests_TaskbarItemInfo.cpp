// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"
#include <collection.h>
#include <Microsoft.UI.Xaml.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <microsoft.ui.xaml.window.h>
#include <shobjidl_core.h>
#include <robuffer.h>
#include <wrl.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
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

    // Minimal valid 1x1 RGBA PNG for file:// URI icon decoding tests.
    void WriteMinimalPngFile(const std::filesystem::path& filePath)
    {
        static const unsigned char kPng1x1[] = {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,
            0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
            0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
            0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4,
            0x89, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x44, 0x41,
            0x54, 0x78, 0x9C, 0x63, 0xF8, 0xCF, 0xC0, 0xF0,
            0x1F, 0x00, 0x05, 0x00, 0x01, 0xFF, 0x89, 0x99,
            0x3D, 0x1D, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45,
            0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82
        };
        std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
        VERIFY_IS_TRUE(ofs.is_open());
        ofs.write(reinterpret_cast<const char*>(kPng1x1), sizeof(kPng1x1));
        ofs.close();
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

    // Custom ICommand whose CanExecute clears ThumbButtonInfo.Command re-entrantly.
    ref class ReentrantCanExecuteCommand sealed : public xaml_input::ICommand
    {
    public:
        ReentrantCanExecuteCommand(xaml::ThumbButtonInfo^ target)
            : m_target(target)
        {
        }

        virtual event wf::EventHandler<Platform::Object^>^ CanExecuteChanged;

        virtual bool CanExecute(Platform::Object^ /*parameter*/)
        {
            if (!m_cleared && m_target != nullptr)
            {
                m_cleared = true;
                // Clearing Command triggers a nested UpdateCanExecute() that sets m_canExecute = true.
                // Returning false here must be discarded as superseded.
                m_target->Command = nullptr;
            }
            return false;
        }

        virtual void Execute(Platform::Object^ /*parameter*/) {}

    private:
        xaml::ThumbButtonInfo^ m_target;
        bool m_cleared = false;
    };

    // Native COM ICommand deliberately omitting IWeakReferenceSource to verify old-DP-value detach.
    class NonWeakRefCommand final : public Microsoft::WRL::RuntimeClass<
        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::WinRt | Microsoft::WRL::InhibitWeakReference>,
        ABI::Microsoft::UI::Xaml::Input::ICommand>
    {
    public:
        int AddCount() const { return m_addCount; }
        int RemoveCount() const { return m_removeCount; }

        IFACEMETHODIMP add_CanExecuteChanged(
            _In_ ABI::Windows::Foundation::IEventHandler<IInspectable*>* /*handler*/,
            _Out_ EventRegistrationToken* token) override
        {
            token->value = ++m_nextToken;
            ++m_addCount;
            return S_OK;
        }

        IFACEMETHODIMP remove_CanExecuteChanged(EventRegistrationToken /*token*/) override
        {
            ++m_removeCount;
            return S_OK;
        }

        IFACEMETHODIMP CanExecute(_In_opt_ IInspectable* /*parameter*/, _Out_ boolean* returnValue) override
        {
            *returnValue = TRUE;
            return S_OK;
        }

        IFACEMETHODIMP Execute(_In_opt_ IInspectable* /*parameter*/) override
        {
            return S_OK;
        }

    private:
        INT64 m_nextToken = 0;
        int m_addCount = 0;
        int m_removeCount = 0;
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

            // ThumbButtonInfo defaults and Description preservation (truncation happens only when filling THUMBBUTTON::szTip).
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
            VERIFY_ARE_EQUAL(300u, btn->Description->Length());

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

    void WindowIntegrationTests::TaskbarItemInfoThumbButtonInfosSetValueClearValueAndCoercion()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;
        HWND hwnd = nullptr;
        int customClickCount = 0;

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
            auto info = ref new xaml::TaskbarItemInfo();
            window->TaskbarItemInfo = info;

            // SetValue on ThumbButtonInfosProperty must stay in sync with getter and active taskbar buttons.
            auto customVec = ref new Platform::Collections::Vector<xaml::ThumbButtonInfo^>();
            auto customBtn = ref new xaml::ThumbButtonInfo();
            customBtn->Description = L"Via SetValue";
            customBtn->Click += ref new wf::TypedEventHandler<xaml::ThumbButtonInfo^, Platform::Object^>(
                [&](xaml::ThumbButtonInfo^, Platform::Object^) { ++customClickCount; });
            customVec->Append(customBtn);

            info->SetValue(xaml::TaskbarItemInfo::ThumbButtonInfosProperty, customVec);
            VERIFY_ARE_EQUAL(customVec, info->ThumbButtonInfos);
            VERIFY_ARE_EQUAL(1u, info->ThumbButtonInfos->Size);

            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(1, customClickCount);

            // ClearValue must revert to the empty default collection and clear active buttons.
            info->ClearValue(xaml::TaskbarItemInfo::ThumbButtonInfosProperty);
            VERIFY_IS_NOT_NULL(info->ThumbButtonInfos);
            VERIFY_ARE_EQUAL(0u, info->ThumbButtonInfos->Size);

            ::SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(1, customClickCount);

            // Coercing ProgressValue (2.0 -> 1.0) must not suppress an unrelated ProgressState -> None update.
            info->ProgressState = xaml::TaskbarItemProgressState::Normal;
            bool stateCallbackSeen = false;
            auto stateToken = info->RegisterPropertyChangedCallback(
                xaml::TaskbarItemInfo::ProgressStateProperty,
                ref new xaml::DependencyPropertyChangedCallback(
                    [&](xaml::DependencyObject^, xaml::DependencyProperty^)
                    {
                        if (info->ProgressState == xaml::TaskbarItemProgressState::None)
                        {
                            stateCallbackSeen = true;
                        }
                    }));
            auto valueToken = info->RegisterPropertyChangedCallback(
                xaml::TaskbarItemInfo::ProgressValueProperty,
                ref new xaml::DependencyPropertyChangedCallback(
                    [&](xaml::DependencyObject^, xaml::DependencyProperty^)
                    {
                        info->ProgressState = xaml::TaskbarItemProgressState::None;
                    }));

            info->ProgressValue = 2.0;
            VERIFY_ARE_EQUAL(1.0, info->ProgressValue);
            VERIFY_ARE_EQUAL(xaml::TaskbarItemProgressState::None, info->ProgressState);
            VERIFY_IS_TRUE(stateCallbackSeen);

            info->UnregisterPropertyChangedCallback(xaml::TaskbarItemInfo::ProgressValueProperty, valueToken);
            info->UnregisterPropertyChangedCallback(xaml::TaskbarItemInfo::ProgressStateProperty, stateToken);
        });
    }

    void WindowIntegrationTests::TaskbarItemInfoReentrancyAndCanExecuteSupersede()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window1;
        WindowAutoCloser window2;
        HWND hwnd1 = nullptr;
        int clickCount = 0;

        RunOnUIThread([&]()
        {
            window1.Attach(ref new xaml::Window());
            window1->Content = ref new xaml_controls::Grid();
            hwnd1 = GetHwndForTaskbar(window1.get());
            window1->Activate();

            window2.Attach(ref new xaml::Window());
            window2->Content = ref new xaml_controls::Grid();
            window2->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // 1. Superseded CanExecute result: command clears itself during CanExecute and returns false.
            // The nested commandless evaluation (m_canExecute = true) must win so Click still fires.
            auto info1 = ref new xaml::TaskbarItemInfo();
            auto btn = ref new xaml::ThumbButtonInfo();
            btn->Click += ref new wf::TypedEventHandler<xaml::ThumbButtonInfo^, Platform::Object^>(
                [&](xaml::ThumbButtonInfo^, Platform::Object^)
                {
                    ++clickCount;
                    // Re-entrantly clear window2's TaskbarItemInfo during Click to exercise owner-list safety.
                    window2->TaskbarItemInfo = nullptr;
                });

            auto reentrantCmd = ref new ReentrantCanExecuteCommand(btn);
            btn->Command = reentrantCmd;
            VERIFY_IS_NULL(btn->Command);

            info1->ThumbButtonInfos->Append(btn);
            window1->TaskbarItemInfo = info1;

            // Share the same ThumbButtonInfo across two windows to test owner notification retention.
            auto info2 = ref new xaml::TaskbarItemInfo();
            info2->ThumbButtonInfos->Append(btn);
            window2->TaskbarItemInfo = info2;

            ::SendMessageW(hwnd1, WM_COMMAND, MAKEWPARAM(0, THBN_CLICKED), 0);
            VERIFY_ARE_EQUAL(1, clickCount);
            VERIFY_IS_NULL(window2->TaskbarItemInfo);

            // Mutating shared button after window2 detached must notify remaining owner safely.
            btn->Description = L"Updated after window2 detach";

            // 2. ICommand without IWeakReferenceSource must detach via old DP value when replaced/cleared.
            auto nonWeakCmd = Microsoft::WRL::Make<NonWeakRefCommand>();
            VERIFY_IS_NOT_NULL(nonWeakCmd.Get());
            xaml_input::ICommand^ cxNonWeakCmd = reinterpret_cast<xaml_input::ICommand^>(nonWeakCmd.Get());

            btn->Command = cxNonWeakCmd;
            VERIFY_ARE_EQUAL(1, nonWeakCmd->AddCount());
            VERIFY_ARE_EQUAL(0, nonWeakCmd->RemoveCount());

            btn->Command = nullptr;
            VERIFY_ARE_EQUAL(1, nonWeakCmd->RemoveCount());
        });
    }

    void WindowIntegrationTests::TaskbarItemInfoUriResolutionClipOverflowAndIconCaching()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        // Create a temporary PNG whose path contains both Unicode (café) and a space (%20 in file:// URI).
        const auto tempDir = std::filesystem::temp_directory_path() / L"winui_taskbar_caf\u00E9 dir";
        std::filesystem::create_directories(tempDir);
        const auto pngPath = tempDir / L"my badge.png";
        WriteMinimalPngFile(pngPath);
        auto removeTemp = wil::scope_exit([&]()
        {
            std::error_code ec;
            std::filesystem::remove_all(tempDir, ec);
        });

        std::wstring fileUriStr = L"file:///";
        for (wchar_t ch : pngPath.wstring())
        {
            if (ch == L'\\')
            {
                fileUriStr.push_back(L'/');
            }
            else if (ch == L' ')
            {
                fileUriStr.append(L"%20");
            }
            else
            {
                fileUriStr.push_back(ch);
            }
        }

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            window->Content = ref new xaml_controls::Grid();
            window->Activate();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto info = ref new xaml::TaskbarItemInfo();
            window->TaskbarItemInfo = info;

            // 1. Unicode + %20 file:// URI for Overlay and ThumbButtonInfo.ImageSource.
            auto unicodeFileImg = ref new xaml_imaging::BitmapImage(
                ref new wf::Uri(ref new Platform::String(fileUriStr.c_str())));
            info->Overlay = unicodeFileImg;

            auto btn = ref new xaml::ThumbButtonInfo();
            btn->Description = L"Unicode URI";
            btn->ImageSource = unicodeFileImg;
            info->ThumbButtonInfos->Append(btn);

            // 2. Icon caching path: changing only tooltip and enabled state keeps ImageSource unchanged.
            btn->Description = L"Updated tooltip only";
            btn->IsEnabled = false;
            btn->IsEnabled = true;

            // 3. UNC file://server/share/... and ms-appdata:///local/... URIs must parse without crash.
            info->Overlay = ref new xaml_imaging::BitmapImage(
                ref new wf::Uri(L"file://127.0.0.1/nonexistent_share/badge%20icon.png"));
            info->Overlay = ref new xaml_imaging::BitmapImage(
                ref new wf::Uri(L"ms-appdata:///local/nonexistent_badge.png"));

            // 4. Huge finite ThumbnailClipMargin whose sum overflows 32-bit LONG must not overflow or crash.
            info->ThumbnailClipMargin = xaml::Thickness{ 1100000000.0, 1100000000.0, 1100000000.0, 1100000000.0 };
            VERIFY_ARE_EQUAL(1100000000.0, info->ThumbnailClipMargin.Left);
            VERIFY_ARE_EQUAL(1100000000.0, info->ThumbnailClipMargin.Right);

            // Reset clip margin to zero.
            info->ThumbnailClipMargin = xaml::Thickness{ 0.0, 0.0, 0.0, 0.0 };
        });
    }

    void WindowIntegrationTests::TaskbarItemInfoDescriptionBindingAndIsEnabledCanExecute()
    {
        TestCleanupWrapper cleanup;
        WindowAutoCloser window;

        RunOnUIThread([&]()
        {
            window.Attach(ref new xaml::Window());
            auto root = ref new xaml_controls::Grid();
            auto descSource = ref new xaml_controls::TextBlock();
            auto enabledSource = ref new xaml_controls::Button();
            enabledSource->IsEnabled = true;
            root->Children->Append(descSource);
            root->Children->Append(enabledSource);
            window->Content = root;

            auto info = ref new xaml::TaskbarItemInfo();
            auto btn = ref new xaml::ThumbButtonInfo();

            // 1. OneWay Binding on Description must stay live even after receiving a >259-char string.
            auto descBinding = ref new xaml_data::Binding();
            descBinding->Source = descSource;
            descBinding->Path = ref new xaml::PropertyPath(L"Text");
            descBinding->Mode = xaml_data::BindingMode::OneWay;
            xaml_data::BindingOperations::SetBinding(btn, xaml::ThumbButtonInfo::DescriptionProperty, descBinding);

            info->ThumbButtonInfos->Append(btn);
            window->TaskbarItemInfo = info;
            window->Activate();

            std::wstring longTip(300, L'Z');
            descSource->Text = ref new Platform::String(longTip.c_str());
            VERIFY_ARE_EQUAL(300u, btn->Description->Length());

            // Subsequent source update must still arrive (binding was not broken by a local write).
            descSource->Text = L"Short tip after long tip";
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Short tip after long tip"), btn->Description);

            // 2. Public IsEnabled and GetValue(IsEnabledProperty) must reflect Command.CanExecute
            //    without clobbering a OneWay Binding or explicit IsEnabled = false.
            auto enabledBinding = ref new xaml_data::Binding();
            enabledBinding->Source = enabledSource;
            enabledBinding->Path = ref new xaml::PropertyPath(L"IsEnabled");
            enabledBinding->Mode = xaml_data::BindingMode::OneWay;
            xaml_data::BindingOperations::SetBinding(btn, xaml::ThumbButtonInfo::IsEnabledProperty, enabledBinding);

            int isEnabledChangedCount = 0;
            auto isEnabledToken = btn->RegisterPropertyChangedCallback(
                xaml::ThumbButtonInfo::IsEnabledProperty,
                ref new xaml::DependencyPropertyChangedCallback(
                    [&](xaml::DependencyObject^, xaml::DependencyProperty^)
                    {
                        ++isEnabledChangedCount;
                    }));

            auto cmd = ref new TestThumbCommand(false);
            btn->Command = cmd;
            VERIFY_IS_FALSE(btn->IsEnabled);
            VERIFY_IS_FALSE(safe_cast<bool>(btn->GetValue(xaml::ThumbButtonInfo::IsEnabledProperty)));
            VERIFY_ARE_EQUAL(1, isEnabledChangedCount);

            // Flipping CanExecute back to true restores IsEnabled = true and notifies observers.
            cmd->SetCanExecute(true);
            VERIFY_IS_TRUE(btn->IsEnabled);
            VERIFY_IS_TRUE(safe_cast<bool>(btn->GetValue(xaml::ThumbButtonInfo::IsEnabledProperty)));
            VERIFY_ARE_EQUAL(2, isEnabledChangedCount);

            // Binding on IsEnabled is still alive: disabling the source disables the button even when CanExecute == true.
            enabledSource->IsEnabled = false;
            VERIFY_IS_FALSE(btn->IsEnabled);
            VERIFY_IS_FALSE(safe_cast<bool>(btn->GetValue(xaml::ThumbButtonInfo::IsEnabledProperty)));

            // While raw IsEnabled is false, toggling CanExecute must keep IsEnabled == false.
            cmd->SetCanExecute(false);
            VERIFY_IS_FALSE(btn->IsEnabled);
            cmd->SetCanExecute(true);
            VERIFY_IS_FALSE(btn->IsEnabled);

            // Re-enabling the binding source restores IsEnabled = true.
            enabledSource->IsEnabled = true;
            VERIFY_IS_TRUE(btn->IsEnabled);

            // Explicit local IsEnabled = false also takes precedence over CanExecute == true.
            btn->IsEnabled = false;
            cmd->SetCanExecute(false);
            cmd->SetCanExecute(true);
            VERIFY_IS_FALSE(btn->IsEnabled);
            VERIFY_IS_FALSE(safe_cast<bool>(btn->GetValue(xaml::ThumbButtonInfo::IsEnabledProperty)));

            btn->UnregisterPropertyChangedCallback(xaml::ThumbButtonInfo::IsEnabledProperty, isEnabledToken);
        });
    }

} } } } } }
#endif // MUX_PRERELEASE
