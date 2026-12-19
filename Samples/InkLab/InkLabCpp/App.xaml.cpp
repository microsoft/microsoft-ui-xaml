// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"

#pragma comment(lib, "shell32.lib")

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::InkLabCpp::implementation
{
    App::App()
    {
        // --compositor=system|lifted overrides INKLAB_COMPOSITOR. The compositor engine is process-wide and must
        // be chosen before any compositor exists, so switching means relaunching the process.
        std::wstring requested;
        wchar_t env[16]{};
        if (GetEnvironmentVariableW(L"INKLAB_COMPOSITOR", env, ARRAYSIZE(env)))
        {
            requested = env;
        }
        int argc = 0;
        if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc))
        {
            for (int i = 1; i < argc; i++)
            {
                std::wstring arg{ argv[i] };
                if (_wcsnicmp(arg.c_str(), L"--compositor=", 13) == 0)
                {
                    requested = arg.substr(13);
                }
                else if (_wcsicmp(arg.c_str(), L"--selftest") == 0)
                {
                    g_selfTestRequested = true;
                }
                else if (_wcsnicmp(arg.c_str(), L"--selftest-log=", 15) == 0)
                {
                    g_selfTestRequested = true;
                    g_selfTestLogPath = arg.substr(15);
                }
            }
            LocalFree(argv);
        }

        if (_wcsicmp(requested.c_str(), L"system") == 0)
        {
            g_systemRequested = true;
            try
            {
                bool engaged = false;
                check_hresult(GetCompositionEngineStatics()->TrySetProcessEngine(0 /* System */, &engaged));
                g_compositorStatus = std::wstring(L"system requested, TrySetProcessEngine => ") + (engaged ? L"True" : L"False");
            }
            catch (hresult_error const& ex)
            {
                wchar_t buf[96]{};
                swprintf_s(buf, L"system requested, TrySetProcessEngine THREW 0x%08X", static_cast<uint32_t>(ex.code()));
                g_compositorStatus = buf;
            }
        }

        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e)
        {
            wchar_t path[MAX_PATH]{};
            GetModuleFileNameW(nullptr, path, MAX_PATH);
            std::wstring file{ path };
            file = file.substr(0, file.find_last_of(L'\\') + 1) + L"InkLabCpp.crash.txt";
            FILE* f{};
            if (_wfopen_s(&f, file.c_str(), L"a, ccs=UTF-8") == 0 && f)
            {
                fwprintf(f, L"0x%08X %s (last log: %s)\n", static_cast<uint32_t>(e.Exception().value), e.Message().c_str(), g_lastLog.c_str());
                fclose(f);
            }
#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
            if (IsDebuggerPresent())
            {
                __debugbreak();
            }
#endif
        });
    }

    void App::OnLaunched([[maybe_unused]] LaunchActivatedEventArgs const& e)
    {
        m_window = make<MainWindow>();
        m_window.Activate();
    }
}
