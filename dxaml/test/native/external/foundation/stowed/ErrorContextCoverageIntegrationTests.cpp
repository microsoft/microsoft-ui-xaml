// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ErrorContextCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>

#include <errorcontext.h>
#include <ErrorContextStructure.h>
#include <IXamlTestHooks-errors.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Stowed {

namespace
{
    // STOWED_EXCEPTION_INFORMATION_V2 values (see ErrorContextStructure.h / WER documentation).
    constexpr ULONG c_stowedV2Signature = ('S' << 24) | ('E' << 16) | ('0' << 8) | '2';
    constexpr ULONG c_errorContextType = 'X' | ('A' << 8) | ('M' << 16) | (static_cast<ULONG>('L') << 24);
    constexpr ULONG c_warningContextType = 'X' | ('A' << 8) | ('M' << 16) | (static_cast<ULONG>('W') << 24);
    // Layout cycle: internal AG_E_LAYOUT_CYCLE or the public E_LAYOUTCYCLE.
    constexpr HRESULT c_agLayoutCycle = static_cast<HRESULT>(0x88000FA8);
    constexpr HRESULT c_layoutCycle = static_cast<HRESULT>(0x802B0014);

    // Each call creates a new hooks object, so keep the returned reference alive while using it.
    ::IXamlErrorTestHooks* AsNative(Private::Infrastructure::IXamlErrorTestHooks^ hooks)
    {
        return reinterpret_cast<::IXamlErrorTestHooks*>(hooks);
    }

    DWORD GetErrorContextTlsIndexFromProduct()
    {
        typedef DWORD(__cdecl* GetErrorContextIndexFuncPtr)();
        auto pfn = reinterpret_cast<GetErrorContextIndexFuncPtr>(GetProcAddress(GetModuleHandle(L"Microsoft.UI.Xaml.dll"), "GetErrorContextIndex"));
        return pfn ? pfn() : TLS_OUT_OF_INDEXES;
    }

    struct StowedEntry
    {
        HRESULT result;
        ULONG nestedType;
        ULONG signature;
    };

    struct StowedCapture
    {
        int calls = 0;
        HRESULT hr = S_OK;
        std::vector<StowedEntry> entries;

        size_t Count(ULONG nestedType) const
        {
            return std::count_if(entries.begin(), entries.end(), [nestedType](const StowedEntry& e) { return e.nestedType == nestedType; });
        }
    };

    // Installs IXamlErrorTestHooks::SetRoFailFastMock so a fail-fast only records the stowed exceptions.
    class RoFailFastMock
    {
    public:
        explicit RoFailFastMock(std::shared_ptr<StowedCapture> capture)
            : m_hooks(TestServices::WindowHelper->GetErrorHandlingTestHooks())
        {
            m_mock = [capture](HRESULT hrError, ULONG cStowed, _In_reads_opt_(cStowed) PSTOWED_EXCEPTION_INFORMATION_V2 stowed[])
            {
                // A propagating failure can fail-fast again in outer frames; keep the first (originating) call.
                if (capture->calls++ == 0)
                {
                    capture->hr = hrError;
                    for (ULONG i = 0; stowed && i < cStowed; ++i)
                    {
                        if (stowed[i])
                        {
                            capture->entries.push_back({ stowed[i]->ResultCode, stowed[i]->NestedExceptionType, stowed[i]->Header.Signature });
                        }
                    }
                }
            };
            AsNative(m_hooks)->SetRoFailFastMock(&m_mock);
        }

        ~RoFailFastMock()
        {
            AsNative(m_hooks)->SetRoFailFastMock(nullptr);
        }

        RoFailFastMock(const RoFailFastMock&) = delete;
        RoFailFastMock& operator=(const RoFailFastMock&) = delete;

    private:
        Private::Infrastructure::IXamlErrorTestHooks^ m_hooks;
        std::function<decltype(RoFailFastWithErrorContextInternal2)> m_mock;
    };

    struct CycleCounter
    {
        int budget = 0;
        int calls = 0;
    };

    struct SavedEnvironmentVariable
    {
        std::wstring name;
        bool present = false;
        std::wstring value;
    };

    SavedEnvironmentVariable SaveEnvironmentVariable(const wchar_t* name)
    {
        SavedEnvironmentVariable saved{ name };
        DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
        if (size > 0)
        {
            saved.value.resize(size);
            saved.value.resize(GetEnvironmentVariableW(name, &saved.value[0], size));
            saved.present = true;
        }
        return saved;
    }

    void RestoreEnvironmentVariable(const SavedEnvironmentVariable& saved)
    {
        SetEnvironmentVariableW(saved.name.c_str(), saved.present ? saved.value.c_str() : nullptr);
    }

    bool PathExists(const std::wstring& path)
    {
        return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

#ifdef DBG
    // The log is written as raw UTF-16 without a BOM.
    std::wstring ReadUtf16File(const std::wstring& path)
    {
        std::wstring content;
        wil::unique_hfile file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        LARGE_INTEGER size{};
        if (file && GetFileSizeEx(file.get(), &size) && size.QuadPart > 0 && size.QuadPart < 64 * 1024 * 1024)
        {
            content.resize(static_cast<size_t>(size.QuadPart) / sizeof(wchar_t));
            DWORD read = 0;
            if (!ReadFile(file.get(), &content[0], static_cast<DWORD>(content.size() * sizeof(wchar_t)), &read, nullptr))
            {
                read = 0;
            }
            content.resize(read / sizeof(wchar_t));
        }
        return content;
    }

    size_t CountOccurrences(const std::wstring& text, const std::wstring& token)
    {
        size_t count = 0;
        for (size_t pos = text.find(token); pos != std::wstring::npos; pos = text.find(token, pos + token.size()))
        {
            ++count;
        }
        return count;
    }
#endif
}

bool ErrorContextCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool ErrorContextCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool ErrorContextCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void ErrorContextCoverageIntegrationTests::VerifyLayoutCycleWarningContextsAreStowedOnFailFast()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrorReporting;

    const int borderCount = 30;
    auto errorTestHooks = TestServices::WindowHelper->GetErrorHandlingTestHooks();
    DebugSettings^ debugSettings = nullptr;
    LayoutCycleTracingLevel originalTracingLevel = LayoutCycleTracingLevel::None;
    StackPanel^ root = nullptr;
    std::vector<Border^> borders;

    auto restore = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                if (debugSettings)
                {
                    debugSettings->FailFastOnErrors = false;
                    debugSettings->LayoutCycleTracingLevel = originalTracingLevel;
                }
                AsNative(errorTestHooks)->ClearStowedExceptions();
                borders.clear();
                root = nullptr;
                debugSettings = nullptr;
            });
        }
        catch (...)
        {
        }
    });

    RunOnUIThread([&]()
    {
        debugSettings = Application::Current->DebugSettings;
        originalTracingLevel = debugSettings->LayoutCycleTracingLevel;
        debugSettings->LayoutCycleTracingLevel = LayoutCycleTracingLevel::None;

        root = ref new StackPanel();
        for (int i = 0; i < borderCount; ++i)
        {
            auto border = ref new Border();
            border->Width = 100;
            border->Height = 10;
            border->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Green);
            root->Children->Append(border);
            borders.push_back(border);
        }
        TestServices::WindowHelper->WindowContent = root;
    });
    TestServices::WindowHelper->WaitForIdle();

    auto capture = std::make_shared<StowedCapture>();
    RoFailFastMock failFastMock(capture);

    // Every Border toggles its Width (100 <-> 101) from SizeChanged while the shared budget lasts,
    // all inside one synchronous UpdateLayout.
    auto runLayout = [&](int budget, int& handlerCalls) -> HRESULT
    {
        auto counter = std::make_shared<CycleCounter>();
        counter->budget = budget;
        HRESULT hr = S_OK;
        RunOnUIThread([&]()
        {
            std::vector<::Windows::Foundation::EventRegistrationToken> tokens;
            for (auto border : borders)
            {
                tokens.push_back(border->SizeChanged += ref new SizeChangedEventHandler([counter](Platform::Object^ sender, SizeChangedEventArgs^)
                {
                    counter->calls++;
                    if (counter->budget > 0)
                    {
                        counter->budget--;
                        auto element = safe_cast<Border^>(sender);
                        element->Width = (element->Width == 100) ? 101 : 100;
                    }
                }));
            }
            for (auto border : borders)
            {
                border->Width = (border->Width == 100) ? 101 : 100;
            }

            try
            {
                root->UpdateLayout();
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }

            counter->budget = 0;
            for (size_t i = 0; i < tokens.size(); ++i)
            {
                borders[i]->SizeChanged -= tokens[i];
            }
        });
        handlerCalls = counter->calls;
        LOG_OUTPUT(L"UpdateLayout with budget %d: hr=0x%08x, SizeChanged calls=%d", budget, hr, handlerCalls);
        return hr;
    };

    // Fail-fast (mocked) from an originating failure: GetChildrenCount on a non-UIElement.
    auto stowAtFailFast = [&](const wchar_t* step) -> size_t
    {
        *capture = StowedCapture();
        HRESULT thrown = S_OK;
        RunOnUIThread([&]()
        {
            debugSettings->FailFastOnErrors = true;
            try
            {
                VisualTreeHelper::GetChildrenCount(ref new SolidColorBrush());
            }
            catch (Platform::Exception^ e)
            {
                thrown = e->HResult;
            }
            debugSettings->FailFastOnErrors = false;
        });

        const size_t errors = capture->Count(c_errorContextType);
        const size_t warnings = capture->Count(c_warningContextType);
        LOG_OUTPUT(L"%s: fail-fast calls=%d hr=0x%08x, stowed=%u (errors=%u, warnings=%u)",
            step, capture->calls, capture->hr, static_cast<unsigned>(capture->entries.size()), static_cast<unsigned>(errors), static_cast<unsigned>(warnings));

        VERIFY_ARE_EQUAL(E_UNEXPECTED, thrown, L"The mocked fail-fast returns, so the failure still surfaces as an exception.");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(capture->calls, 1);
        VERIFY_ARE_EQUAL(E_UNEXPECTED, capture->hr);
        VERIFY_ARE_EQUAL(capture->entries.size(), errors + warnings, L"Only error ('XAML') and warning ('XAMW') contexts are stowed.");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(errors, static_cast<size_t>(1));
        VERIFY_IS_TRUE(std::any_of(capture->entries.begin(), capture->entries.end(),
            [](const StowedEntry& e) { return e.nestedType == c_errorContextType && e.result == E_UNEXPECTED; }));
        for (const auto& entry : capture->entries)
        {
            VERIFY_ARE_EQUAL(c_stowedV2Signature, entry.signature);
            if (entry.nestedType == c_warningContextType)
            {
                VERIFY_ARE_EQUAL(S_FALSE, entry.result, L"Warning contexts are stowed as non-error entries.");
            }
        }

        RunOnUIThread([&]() { AsNative(errorTestHooks)->ClearStowedExceptions(); });
        return warnings;
    };

    RunOnUIThread([&]() { AsNative(errorTestHooks)->ClearStowedExceptions(); });

    LOG_OUTPUT(L"Positive control: no layout cycle yet, so the fail-fast stows no warning contexts.");
    VERIFY_ARE_EQUAL(static_cast<size_t>(0), stowAtFailFast(L"Before any cycle"));

    LOG_OUTPUT(L"A real layout cycle records warning contexts during the last layout iterations.");
    int fullCycleCalls = 0;
    HRESULT hr = runLayout(INT_MAX, fullCycleCalls);
    VERIFY_IS_TRUE(hr == c_agLayoutCycle || hr == c_layoutCycle);
    VERIFY_IS_GREATER_THAN_OR_EQUAL(fullCycleCalls, borderCount);
    const size_t warningsAfterFirstCycle = stowAtFailFast(L"After cycle 1");
    VERIFY_IS_GREATER_THAN_OR_EQUAL(warningsAfterFirstCycle, static_cast<size_t>(1));

    LOG_OUTPUT(L"A second cycle does not grow the bounded warning list.");
    int calls = 0;
    hr = runLayout(INT_MAX, calls);
    VERIFY_IS_TRUE(hr == c_agLayoutCycle || hr == c_layoutCycle);
    VERIFY_ARE_EQUAL(fullCycleCalls, calls);
    const size_t warningsAfterSecondCycle = stowAtFailFast(L"After cycle 2");
    VERIFY_ARE_EQUAL(warningsAfterFirstCycle, warningsAfterSecondCycle, L"Old warning contexts are recycled instead of accumulating.");

    LOG_OUTPUT(L"With LayoutCycleTracingLevel=High more warning contexts are kept.");
    RunOnUIThread([&]() { debugSettings->LayoutCycleTracingLevel = LayoutCycleTracingLevel::High; });
    hr = runLayout(INT_MAX, calls);
    RunOnUIThread([&]() { debugSettings->LayoutCycleTracingLevel = LayoutCycleTracingLevel::None; });
    VERIFY_IS_TRUE(hr == c_agLayoutCycle || hr == c_layoutCycle);
    const size_t warningsWithHighTracing = stowAtFailFast(L"After cycle 3 (tracing High)");
    VERIFY_IS_GREATER_THAN(warningsWithHighTracing, warningsAfterSecondCycle);

    LOG_OUTPUT(L"Leave the cycle one round before the iteration limit: layout settles inside the warning window.");
    // Every round raises SizeChanged once per Border; stopping one round early settles in the last iterations.
    hr = runLayout(fullCycleCalls - borderCount, calls);
    VERIFY_SUCCEEDED(hr);
    VERIFY_ARE_EQUAL(static_cast<size_t>(0), stowAtFailFast(L"After settling near the limit"),
        L"Settling inside the warning window discards the layout cycle warning contexts.");
}

void ErrorContextCoverageIntegrationTests::VerifyErrorContextLogFileWrittenOnThreadDeinit()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrorReporting;

    const DWORD errorContextIndex = GetErrorContextTlsIndexFromProduct();
    VERIFY_ARE_NOT_EQUAL(static_cast<DWORD>(TLS_OUT_OF_INDEXES), errorContextIndex);
    auto errorTestHooks = TestServices::WindowHelper->GetErrorHandlingTestHooks();

    wchar_t tempPath[MAX_PATH + 1] = {};
    VERIFY_IS_GREATER_THAN(GetTempPathW(ARRAYSIZE(tempPath), tempPath), 0UL);
    const std::wstring unique = std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount64());
    const std::wstring logPath = std::wstring(tempPath) + L"ErrorContextLog_" + unique + L".log";
    const std::wstring missingDirectory = std::wstring(tempPath) + L"ErrorContextNoSuchDir_" + unique;

    const auto savedLogFile = SaveEnvironmentVariable(L"ErrorContextLogFile");
    const auto savedLogOnShutdown = SaveEnvironmentVariable(L"ErrorContextLogOnShutdown");
    auto restore = wil::scope_exit([&]()
    {
        RestoreEnvironmentVariable(savedLogFile);
        RestoreEnvironmentVariable(savedLogOnShutdown);
        DeleteFileW(logPath.c_str());
    });

    // Originates E_INVALIDARG on the UI thread, then deinitializes that thread's error contexts.
    auto failAndDeinitializeUIThread = [&]()
    {
        HRESULT hr = S_OK;
        bool contextsReleased = false;
        RunOnUIThread([&]()
        {
            try
            {
                VisualTreeHelper::GetChild(nullptr, 0);
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            AsNative(errorTestHooks)->ClearStowedExceptions();
            contextsReleased = TlsGetValue(errorContextIndex) == nullptr;
        });
        VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
        VERIFY_IS_TRUE(contextsReleased);
    };

    SetEnvironmentVariableW(L"ErrorContextLogFile", nullptr);
    SetEnvironmentVariableW(L"ErrorContextLogOnShutdown", nullptr);
    RunOnUIThread([&]() { AsNative(errorTestHooks)->ClearStowedExceptions(); });

    // Without ErrorContextLogFile, or with a log file whose directory does not exist, there is no file the product could
    // write, so these steps only verify that deinitialization still releases the thread's error contexts.
    LOG_OUTPUT(L"ErrorContextLogOnShutdown=true without ErrorContextLogFile: the error contexts are still released.");
    SetEnvironmentVariableW(L"ErrorContextLogOnShutdown", L"true");
    failAndDeinitializeUIThread();

    LOG_OUTPUT(L"A log file in a missing directory cannot be opened: the error contexts are still released.");
    SetEnvironmentVariableW(L"ErrorContextLogFile", (missingDirectory + L"\\x.log").c_str());
    failAndDeinitializeUIThread();

    LOG_OUTPUT(L"ErrorContextLogOnShutdown other than 'true' writes nothing.");
    SetEnvironmentVariableW(L"ErrorContextLogFile", logPath.c_str());
    SetEnvironmentVariableW(L"ErrorContextLogOnShutdown", L"false");
    failAndDeinitializeUIThread();
    VERIFY_IS_FALSE(PathExists(logPath));

    SetEnvironmentVariableW(L"ErrorContextLogOnShutdown", L"true");
    failAndDeinitializeUIThread();
#ifndef DBG
    // The error-context log is a debug-build diagnostic: its writers are compiled only into DBG builds, so a free
    // build never creates the file, even with both settings.
    LOG_OUTPUT(L"Free build: both settings still write nothing.");
    VERIFY_IS_FALSE(PathExists(logPath));
#else
    LOG_OUTPUT(L"Both settings: the loaded modules and the error stack are written.");
    VERIFY_IS_TRUE(PathExists(logPath));
    const std::wstring firstLog = ReadUtf16File(logPath);
    LOG_OUTPUT(L"Log size after the first write: %u characters", static_cast<unsigned>(firstLog.size()));

    const size_t modulesSections = CountOccurrences(firstLog, L"LoadedModules version=1\r\n");
    VERIFY_IS_GREATER_THAN_OR_EQUAL(modulesSections, static_cast<size_t>(1));
    std::wstring lowerLog(firstLog);
    std::transform(lowerLog.begin(), lowerLog.end(), lowerLog.begin(), towlower);
    VERIFY_IS_TRUE(lowerLog.find(L"\\microsoft.ui.xaml.dll\r\n") != std::wstring::npos, L"The module list names the XAML framework DLL.");

    const std::wstring header = L"ErrorContext version=1 originalHr=80070057 ";
    const size_t headerPos = firstLog.find(header);
    VERIFY_ARE_NOT_EQUAL(std::wstring::npos, headerPos, L"The E_INVALIDARG error context is logged.");
    if (headerPos == std::wstring::npos)
    {
        return;
    }
    const size_t frameStart = firstLog.find(L"\r\n", headerPos);
    VERIFY_ARE_NOT_EQUAL(std::wstring::npos, frameStart);
    if (frameStart == std::wstring::npos)
    {
        return;
    }
    const size_t frameEnd = firstLog.find(L"\r\n", frameStart + 2);
    VERIFY_ARE_NOT_EQUAL(std::wstring::npos, frameEnd);
    if (frameEnd == std::wstring::npos)
    {
        return;
    }
    const std::wstring firstFrame = firstLog.substr(frameStart + 2, frameEnd - frameStart - 2);
    VERIFY_IS_FALSE(firstFrame.empty());
    VERIFY_IS_TRUE(std::all_of(firstFrame.begin(), firstFrame.end(), [](wchar_t c) { return iswxdigit(c) != 0; }), L"Stack frames are logged as addresses.");

    LOG_OUTPUT(L"A second deinitialization appends to the existing log.");
    failAndDeinitializeUIThread();
    const std::wstring secondLog = ReadUtf16File(logPath);
    VERIFY_IS_GREATER_THAN(secondLog.size(), firstLog.size());
    VERIFY_IS_TRUE(secondLog.compare(0, firstLog.size(), firstLog) == 0, L"Earlier log content is preserved.");
    VERIFY_IS_GREATER_THAN(CountOccurrences(secondLog, L"LoadedModules version=1\r\n"), modulesSections);
#endif
}

}}}}}}
