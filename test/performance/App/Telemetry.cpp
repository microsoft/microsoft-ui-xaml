// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#include "pch.h"
#include "Telemetry.h"
#include <memory>
#include <array>
#include <bcrypt.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "bcrypt.lib")

TRACELOGGING_DEFINE_PROVIDER(
    g_treeViewPerfProvider,
    "TreeViewPerfApp",
    (0xc6f6a4f0, 0x6e53, 0x4b6b, 0x9b, 0x61, 0x9b, 0x9f, 0x6b, 0x6c, 0x8e, 0x21));

namespace perf
{
    namespace
    {
        std::wstring HashFile(const std::wstring& path)
        {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file) { throw winrt::hresult_error(E_FAIL, L"Cannot open loaded framework module."); }
            const auto length = file.tellg();
            if (length <= 0 || static_cast<uint64_t>(length) > ULONG_MAX)
            {
                throw winrt::hresult_error(E_FAIL, L"Invalid framework module size.");
            }
            std::vector<unsigned char> bytes(static_cast<size_t>(length));
            file.seekg(0);
            file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!file) { throw winrt::hresult_error(E_FAIL, L"Cannot read loaded framework module."); }
            std::array<unsigned char, 32> hash{};
            winrt::check_hresult(HRESULT_FROM_NT(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
                bytes.data(), static_cast<ULONG>(bytes.size()), hash.data(), static_cast<ULONG>(hash.size()))));
            constexpr wchar_t digits[] = L"0123456789abcdef";
            std::wstring text;
            text.reserve(64);
            for (auto value : hash)
            {
                text.push_back(digits[value >> 4]);
                text.push_back(digits[value & 15]);
            }
            return text;
        }
    }

    LaunchOptions ParseLaunchOptions()
    {
        int count{};
        std::unique_ptr<wchar_t*, decltype(&LocalFree)> arguments(
            CommandLineToArgvW(GetCommandLineW(), &count), &LocalFree);
        winrt::check_bool(arguments.get() != nullptr);
        if (count != 5)
        {
            throw winrt::hresult_invalid_argument(L"Expected --scenario NAME --run-id ID.");
        }

        LaunchOptions options;
        for (int i = 1; i < count; i += 2)
        {
            std::wstring key = arguments.get()[i];
            std::wstring value = arguments.get()[i + 1];
            if (key == L"--scenario" && options.Scenario.empty())
            {
                options.Scenario = value;
            }
            else if (key == L"--run-id" && options.RunId.empty())
            {
                options.RunId = value;
            }
            else
            {
                throw winrt::hresult_invalid_argument(L"Unknown or repeated argument: " + key);
            }
        }
        if (options.RunId.empty() ||
            (options.Scenario != L"BrowseWorkspace" && options.Scenario != L"LoadFolder" &&
                options.Scenario != L"RefreshFolder"))
        {
            throw winrt::hresult_invalid_argument(L"A supported scenario and nonempty run ID are required.");
        }
        return options;
    }

    int64_t QpcNow()
    {
        LARGE_INTEGER counter{};
        winrt::check_bool(QueryPerformanceCounter(&counter));
        return counter.QuadPart;
    }

    int64_t QpcFrequency()
    {
        LARGE_INTEGER frequency{};
        winrt::check_bool(QueryPerformanceFrequency(&frequency));
        return frequency.QuadPart;
    }

    void RegisterProvider()
    {
        winrt::check_win32(TraceLoggingRegister(g_treeViewPerfProvider));
    }

    void UnregisterProvider()
    {
        TraceLoggingUnregister(g_treeViewPerfProvider);
    }

    void WritePhase(const LaunchOptions& options, const wchar_t* phase)
    {
        TraceLoggingWrite(g_treeViewPerfProvider, "Phase",
            TraceLoggingWideString(options.RunId.c_str(), "RunId"),
            TraceLoggingWideString(options.Scenario.c_str(), "Scenario"),
            TraceLoggingWideString(phase, "Phase"));
    }

    void WriteFrameworkModules(const LaunchOptions& options)
    {
        for (auto name : { L"Microsoft.UI.Xaml.dll", L"Microsoft.UI.Xaml.Controls.dll" })
        {
            auto module = GetModuleHandleW(name);
            winrt::check_bool(module != nullptr);
            std::wstring path(32768, L'\0');
            auto length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
            winrt::check_bool(length != 0 && length < path.size());
            path.resize(length);
            const auto hash = HashFile(path);
            TraceLoggingWrite(g_treeViewPerfProvider, "FrameworkModule",
                TraceLoggingWideString(options.RunId.c_str(), "RunId"),
                TraceLoggingWideString(options.Scenario.c_str(), "Scenario"),
                TraceLoggingWideString(name, "Name"),
                TraceLoggingWideString(path.c_str(), "Path"),
                TraceLoggingWideString(hash.c_str(), "Sha256"));
        }
    }

    void WriteActionStart(const LaunchOptions& options, int32_t id, const std::wstring& name)
    {
        TraceLoggingWrite(g_treeViewPerfProvider, "ActionStart",
            TraceLoggingWideString(options.RunId.c_str(), "RunId"),
            TraceLoggingWideString(options.Scenario.c_str(), "Scenario"),
            TraceLoggingInt32(id, "ActionId"),
            TraceLoggingWideString(name.c_str(), "ActionName"));
    }

    void WriteActionStop(const LaunchOptions& options, const ActionResult& result)
    {
        TraceLoggingWrite(g_treeViewPerfProvider, "ActionStop",
            TraceLoggingWideString(options.RunId.c_str(), "RunId"),
            TraceLoggingWideString(options.Scenario.c_str(), "Scenario"),
            TraceLoggingInt32(result.Id, "ActionId"),
            TraceLoggingWideString(result.Name.c_str(), "ActionName"),
            TraceLoggingInt64(result.StartQpc, "StartQpc"),
            TraceLoggingInt64(result.StopQpc, "StopQpc"),
            TraceLoggingInt64(result.LayoutStopQpc, "LayoutStopQpc"),
            TraceLoggingInt64(result.FrameQpc, "FrameQpc"),
            TraceLoggingInt64(result.ExpectedRows, "ExpectedRows"),
            TraceLoggingInt64(result.ActualRows, "ActualRows"),
            TraceLoggingBool(result.OrderCorrect, "OrderCorrect"),
            TraceLoggingBool(result.SelectionCorrect, "SelectionCorrect"),
            TraceLoggingBool(result.Succeeded, "Succeeded"));
    }

    void WriteScenarioStart(const LaunchOptions& options, int64_t qpc)
    {
        TraceLoggingWrite(g_treeViewPerfProvider, "ScenarioStart",
            TraceLoggingWideString(options.RunId.c_str(), "RunId"),
            TraceLoggingWideString(options.Scenario.c_str(), "Scenario"),
            TraceLoggingInt32(1, "SchemaVersion"),
            TraceLoggingInt64(QpcFrequency(), "QpcFrequency"),
            TraceLoggingInt64(qpc, "StartQpc"));
    }

    void WriteScenarioStop(const LaunchOptions& options, int64_t qpc, bool succeeded)
    {
        TraceLoggingWrite(g_treeViewPerfProvider, "ScenarioStop",
            TraceLoggingWideString(options.RunId.c_str(), "RunId"),
            TraceLoggingWideString(options.Scenario.c_str(), "Scenario"),
            TraceLoggingInt64(qpc, "StopQpc"),
            TraceLoggingBool(succeeded, "Succeeded"));
    }

    void WriteFailure(const LaunchOptions& options, int32_t code, const wchar_t* message)
    {
        TraceLoggingWrite(g_treeViewPerfProvider, "Failure",
            TraceLoggingWideString(options.RunId.c_str(), "RunId"),
            TraceLoggingWideString(options.Scenario.c_str(), "Scenario"),
            TraceLoggingInt32(code, "HResult"),
            TraceLoggingWideString(message, "Message"));
        OutputDebugStringW(message);
    }
}
