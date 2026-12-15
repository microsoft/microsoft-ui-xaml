// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <RpcServer.h>
#include <ResourcesPriHelper.h>
#include <WexTestClass.h>

#include <crtdbg.h>
#include <stdlib.h>
#include <stdio.h>
#include <Windows.h>
#include <WerApi.h>
#include <vector>
#include <string>
#include <sstream>
#include <filesystem>

#include <Versioning.h>

#define LOG_OUTPUT(fmt, ...) WEX::Logging::Log::Comment(WEX::Common::String().Format(fmt, __VA_ARGS__))

#if DBG
#define _DEBUG
#endif

// These methods will be called from the out-of-proc loaded instance of
// this DLL. They will register our RPC server.

BEGIN_MODULE()
    MODULE_PROPERTY(L"RunFixtureAs:Module", L"ElevatedUserOrSystem")
    MODULE_PROPERTY(L"EnsureLoggedOnUser:UserCount", L"1")
    MODULE_PROPERTY(L"DeploymentItem", L"..\\EtwProcessor.dll")
    MODULE_PROPERTY(L"ThreadingModel[@HostingMode='WPF']", L"STA")
    MODULE_PROPERTY(L"UAP:Host[@HostingMode='Win32Explicit']", L"PackagedCwa")
    MODULE_PROPERTY(L"UAP:Host[@HostingMode='WPF']", L"PackagedCwa")
    MODULE_PROPERTY(L"UAP:AppXManifest[@HostingMode='Win32Explicit']", APPXMANIFEST_WINDOWS_VERSION_CURRENT_CENTENNIAL)
    MODULE_PROPERTY(L"UAP:AppXManifest[@HostingMode='WPF']", APPXMANIFEST_WINDOWS_VERSION_CURRENT_CENTENNIAL)
    MODULE_PROPERTY(L"UAP:AppXManifest[default]", APPXMANIFEST_WINDOWS_VERSION_CURRENT)
    MODULE_PROPERTY(L"UAP:WaitForXamlWindowActivation", L"false")
    MODULE_PROPERTY(L"Hosting:Mode", L"WPF")
    MODULE_PROPERTY(L"TestPass:MinOSVer", WINDOWS_OS_VERSION_RS4)
    MODULE_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
END_MODULE()

MODULE_SETUP(ModuleSetup);
MODULE_CLEANUP(ModuleCleanup);

// Nice helper functions to split string
// https://stackoverflow.com/questions/236129/most-elegant-way-to-split-a-string
namespace StringHelpers
{
    template<typename Out>
    void Split(const std::string &s, char delim, Out result) {
        std::stringstream ss;
        ss.str(s);
        std::string item;
        while (std::getline(ss, item, delim)) {
            *(result++) = item;
        }
    }

    std::vector<std::string> Split(const std::string &s, char delim) {
        std::vector<std::string> elems;
        Split(s, delim, std::back_inserter(elems));
        return elems;
    }
}

// Suppress Windows crash/GP-fault error boxes and CRT dialog boxes that hang
// automated test runs or leave modal "Application Error" dialogs over the
// desktop.  TAEF spawns multiple Te.ProcessHost.exe processes; ModuleSetup
// only runs in one of them.  A static constructor runs in ALL processes that
// load this DLL, so the suppression is always active.
namespace {
#ifdef _DEBUG
    int __cdecl CrashOnCrtFailure(int reportType, wchar_t* filename, int linenumber, wchar_t*, wchar_t* message)
    {
        if (reportType == _CRT_ASSERT || reportType == _CRT_ERROR)
        {
            wchar_t buf[512];
            swprintf_s(buf, L"*** CRT %s: %s [%s:%d]\n",
                reportType == _CRT_ASSERT ? L"ASSERT" : L"ERROR",
                message ? message : L"(no message)",
                filename ? filename : L"(unknown)", linenumber);
            OutputDebugStringW(buf);
            fwprintf(stderr, L"%s", buf);

            // Break into debugger if attached, then failfast so WER
            // collects a crash dump for the test harness.
            if (IsDebuggerPresent()) __debugbreak();
            __fastfail(FAST_FAIL_FATAL_APP_EXIT);
        }
        return -1;  // _CRT_WARN: suppress dialog, keep running
    }
#endif

#ifndef _DEBUG
    void EnableWerNoUi()
    {
        // Suppress WER UI without setting SEM_NOGPFAULTERRORBOX, which skips WER
        // (and therefore LocalDumps crash dump collection) on unhandled exceptions.
        if (HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll"))
        {
            using WerGetFlagsFn = HRESULT (WINAPI*)(HANDLE, PDWORD);
            using WerSetFlagsFn = HRESULT (WINAPI*)(DWORD);
            auto werGetFlags = reinterpret_cast<WerGetFlagsFn>(GetProcAddress(kernel32, "WerGetFlags"));
            auto werSetFlags = reinterpret_cast<WerSetFlagsFn>(GetProcAddress(kernel32, "WerSetFlags"));
            if (werSetFlags)
            {
                DWORD flags = 0;
                if (!werGetFlags || FAILED(werGetFlags(GetCurrentProcess(), &flags)))
                {
                    flags = 0;
                }
                (void)werSetFlags(flags | WER_FAULT_REPORTING_NO_UI);
            }
        }
    }
#endif

    void ApplyErrorDialogSuppression()
    {
#ifdef _DEBUG
        _set_error_mode(_OUT_TO_STDERR);
        _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_DEBUG);
        _CrtSetReportMode(_CRT_ERROR,  _CRTDBG_MODE_DEBUG);
        _CrtSetReportMode(_CRT_WARN,   _CRTDBG_MODE_DEBUG);
        _CrtSetReportHookW2(_CRT_RPTHOOK_INSTALL, CrashOnCrtFailure);
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        const UINT prevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        SetErrorMode(prevErrorMode | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#else
        // In Release builds, keep suppression UI-only so WER/LocalDumps still collects
        // crash dumps on unhandled exceptions and abort():
        // - Clear only _WRITE_ABORT_MSG (preserving _CALL_REPORTFAULT).
        // - Set only SEM_FAILCRITICALERRORS (not SEM_NOGPFAULTERRORBOX, which bypasses WER).
        // - Set WER_FAULT_REPORTING_NO_UI via WerSetFlags.
        _set_abort_behavior(0, _WRITE_ABORT_MSG);
        const UINT prevErrorMode = SetErrorMode(SEM_FAILCRITICALERRORS);
        SetErrorMode(prevErrorMode | SEM_FAILCRITICALERRORS);
        EnableWerNoUi();
#endif
    }

    struct ErrorDialogSuppressor {
        ErrorDialogSuppressor() { ApplyErrorDialogSuppression(); }
    } g_errorDialogSuppressor;
}

bool ModuleSetup()
{
    // Re-apply: other DLLs loaded since the static constructor may
    // have overridden our error mode or CRT report settings.
    ApplyErrorDialogSuppression();

    VERIFY_SUCCEEDED(ConfigureResourcesPri(false /* configureManaged */));
    VERIFY_SUCCEEDED(RpcServerStart());
    return true;
}

bool ModuleCleanup()
{
    VERIFY_SUCCEEDED(RpcServerStop());
    return true;
}
