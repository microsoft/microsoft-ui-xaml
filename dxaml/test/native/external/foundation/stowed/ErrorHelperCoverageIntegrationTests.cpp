// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ErrorHelperCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <Microsoft.UI.Xaml.h>
#include <roerrorapi.h>
#include <oleauto.h>
#include <thread>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <wrl/event.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Stowed {

bool ErrorHelperCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool ErrorHelperCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool ErrorHelperCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void ErrorHelperCoverageIntegrationTests::ApiCalledOnAnotherThreadFailsWithWrongThread()
{
    TestCleanupWrapper cleanup;

    Canvas^ canvas = nullptr;
    RunOnUIThread([&]()
    {
        canvas = ref new Canvas();
        canvas->Width = 42;
    });

    HRESULT readHr = S_OK;
    HRESULT writeHr = S_OK;
    double readValue = 0;
    std::thread otherThread([&]()
    {
        // This thread has never used Xaml, so it has no Xaml core.
        try
        {
            readValue = canvas->Width;
        }
        catch (Platform::Exception^ e)
        {
            readHr = e->HResult;
        }

        try
        {
            canvas->Width = 7;
        }
        catch (Platform::Exception^ e)
        {
            writeHr = e->HResult;
        }
    });
    otherThread.join();

    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, readHr, L"Reading a property from another thread");
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, writeHr, L"Writing a property from another thread");
    VERIFY_ARE_EQUAL(0.0, readValue, L"A failed read produces no value");

    double widthAfter = 0;
    RunOnUIThread([&]()
    {
        widthAfter = canvas->Width;
        canvas = nullptr;
    });
    VERIFY_ARE_EQUAL(42.0, widthAfter, L"The failed write from the other thread changed nothing");
}

namespace
{
    namespace abi_markup = ::ABI::Microsoft::UI::Xaml::Markup;

    struct FailedLoad
    {
        HRESULT hr = S_OK;
        bool hasErrorInfo = false;
        bool isRestrictedErrorInfo = false;
        std::wstring description;
    };

    // Runs a XamlReader.Load that fails, directly through the ABI so that the IErrorInfo it leaves on the thread can be
    // read. Must be called on the UI thread.
    FailedLoad LoadMalformedMarkupAndReadErrorInfo()
    {
        FailedLoad result;
        ::Microsoft::WRL::ComPtr<abi_markup::IXamlReaderStatics> statics;
        result.hr = ::RoGetActivationFactory(
            ::Microsoft::WRL::Wrappers::HStringReference(RuntimeClass_Microsoft_UI_Xaml_Markup_XamlReader).Get(), IID_PPV_ARGS(&statics));
        if (FAILED(result.hr))
        {
            return result;
        }

        ::SetErrorInfo(0, nullptr);
        ::Microsoft::WRL::ComPtr<IInspectable> loaded;
        result.hr = statics->Load(
            ::Microsoft::WRL::Wrappers::HStringReference(L"<Button xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Content=").Get(),
            &loaded);

        ::Microsoft::WRL::ComPtr<IErrorInfo> errorInfo;
        if (::GetErrorInfo(0, &errorInfo) == S_OK && errorInfo != nullptr)
        {
            result.hasErrorInfo = true;
            // The IErrorInfo that Xaml creates itself carries only the description; the one that WinRT sets for an
            // originated error also implements IRestrictedErrorInfo.
            ::Microsoft::WRL::ComPtr<IRestrictedErrorInfo> restricted;
            result.isRestrictedErrorInfo = SUCCEEDED(errorInfo.As(&restricted));
            BSTR description = nullptr;
            if (SUCCEEDED(errorInfo->GetDescription(&description)) && description != nullptr)
            {
                result.description = description;
                ::SysFreeString(description);
            }
        }
        return result;
    }
}

void ErrorHelperCoverageIntegrationTests::ReportedErrorKeepsItsMessageWhenWinRtErrorInfoIsSuppressed()
{
    TestCleanupWrapper cleanup;

    UINT32 originalFlags = 0;
    VERIFY_SUCCEEDED(::RoGetErrorReportingFlags(&originalFlags));
    auto restoreFlags = wil::scope_exit([&]()
    {
        ::RoSetErrorReportingFlags(originalFlags);
    });

    FailedLoad suppressed;
    VERIFY_SUCCEEDED(::RoSetErrorReportingFlags(RO_ERROR_REPORTING_SUPPRESSSETERRORINFO));
    RunOnUIThread([&]()
    {
        suppressed = LoadMalformedMarkupAndReadErrorInfo();
    });
    VERIFY_SUCCEEDED(::RoSetErrorReportingFlags(originalFlags));

    LOG_OUTPUT(L"With SetErrorInfo suppressed: hr=0x%08X, IErrorInfo present=%d, description length=%d",
        suppressed.hr, suppressed.hasErrorInfo ? 1 : 0, static_cast<int>(suppressed.description.size()));
    VERIFY_IS_TRUE(FAILED(suppressed.hr), L"Loading malformed markup fails");
    VERIFY_IS_TRUE(suppressed.hasErrorInfo, L"Xaml sets an IErrorInfo itself when WinRT does not");
    VERIFY_IS_FALSE(suppressed.description.empty(), L"The IErrorInfo carries the error message");

    // Suppressing SetErrorInfo wins over asking for it: Xaml still installs its own IErrorInfo with the message.
    FailedLoad suppressedAndUsed;
    VERIFY_SUCCEEDED(::RoSetErrorReportingFlags(RO_ERROR_REPORTING_SUPPRESSSETERRORINFO | RO_ERROR_REPORTING_USESETERRORINFO));
    RunOnUIThread([&]()
    {
        suppressedAndUsed = LoadMalformedMarkupAndReadErrorInfo();
    });
    VERIFY_SUCCEEDED(::RoSetErrorReportingFlags(originalFlags));

    LOG_OUTPUT(L"With SetErrorInfo suppressed and used: hr=0x%08X, IErrorInfo present=%d, restricted=%d, description length=%d",
        suppressedAndUsed.hr, suppressedAndUsed.hasErrorInfo ? 1 : 0, suppressedAndUsed.isRestrictedErrorInfo ? 1 : 0, static_cast<int>(suppressedAndUsed.description.size()));
    VERIFY_IS_TRUE(FAILED(suppressedAndUsed.hr), L"Loading malformed markup fails");
    VERIFY_IS_TRUE(suppressedAndUsed.hasErrorInfo, L"Xaml installs its IErrorInfo when WinRT is told both to suppress and to use SetErrorInfo");
    VERIFY_IS_FALSE(suppressedAndUsed.description.empty(), L"The IErrorInfo carries the error message");
    VERIFY_IS_FALSE(suppressedAndUsed.isRestrictedErrorInfo, L"The IErrorInfo is the one Xaml created, not the one WinRT sets");
    VERIFY_IS_FALSE(suppressed.isRestrictedErrorInfo, L"The IErrorInfo is the one Xaml created, not the one WinRT sets");

    UINT32 flagsAfter = 0;
    VERIFY_SUCCEEDED(::RoGetErrorReportingFlags(&flagsAfter));
    VERIFY_ARE_EQUAL(originalFlags, flagsAfter, L"The error reporting flags are restored");
}

namespace
{
    namespace abi_xaml = ::ABI::Microsoft::UI::Xaml;

    struct UnhandledReport
    {
        HRESULT hr = S_OK;
        std::wstring message;
    };

    std::wstring Trimmed(const std::wstring& text)
    {
        const auto first = text.find_first_not_of(L" \t\r\n");
        if (first == std::wstring::npos)
        {
            return std::wstring();
        }
        const auto last = text.find_last_not_of(L" \t\r\n");
        return text.substr(first, last - first + 1);
    }

    std::wstring SystemMessage(HRESULT hr)
    {
        wchar_t* buffer = nullptr;
        const DWORD length = ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr, static_cast<DWORD>(hr), 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
        std::wstring message = (length > 0 && buffer != nullptr) ? std::wstring(buffer, length) : std::wstring();
        if (buffer != nullptr)
        {
            ::LocalFree(buffer);
        }
        return Trimmed(message);
    }

    // UI thread: appends a Border whose Loaded handler, written against the ABI, fails with 'failure' and sets no error info,
    // so Xaml reports the bare HRESULT as an unhandled error.
    Border^ AppendBorderWithFailingLoadedHandler(Panel^ root, HRESULT failure, EventRegistrationToken* token)
    {
        auto border = ref new Border();
        border->Width = 10;
        border->Height = 10;
        ::Microsoft::WRL::ComPtr<abi_xaml::IFrameworkElement> element;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(border)->QueryInterface(IID_PPV_ARGS(&element)));
        auto handler = ::Microsoft::WRL::Callback<abi_xaml::IRoutedEventHandler>(
            [failure](IInspectable*, abi_xaml::IRoutedEventArgs*) -> HRESULT
            {
                ::SetErrorInfo(0, nullptr);
                return failure;
            });
        VERIFY_SUCCEEDED(element->add_Loaded(handler.Get(), token));
        root->Children->Append(border);
        return border;
    }

    void RemoveLoadedHandler(Border^ border, EventRegistrationToken token)
    {
        ::Microsoft::WRL::ComPtr<abi_xaml::IFrameworkElement> element;
        if (SUCCEEDED(reinterpret_cast<IInspectable*>(border)->QueryInterface(IID_PPV_ARGS(&element))))
        {
            element->remove_Loaded(token);
        }
    }
}

void ErrorHelperCoverageIntegrationTests::FailingLoadedHandlerIsReportedAsUnhandledExceptionWithPublicErrorCode()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    // Xaml encodes its internal error codes as 0x88000000 | code (xcperrorresource.h).
    const HRESULT layoutCycle = static_cast<HRESULT>(0x88000000 | 4008);         // AG_E_LAYOUT_CYCLE
    const HRESULT elementVirtualized = static_cast<HRESULT>(0x88000000 | 6903);  // UIA_ELEMENT_IS_VIRTUALIZED
    const HRESULT getTextOutOfRange = static_cast<HRESULT>(0x88000000 | 6905);   // UIA_GETTEXT_OUTOFRANGE_LENGTH
    // A customer HRESULT the system has no message for.
    const HRESULT noSystemText = static_cast<HRESULT>(0xA0001234);

    auto reports = std::make_shared<std::vector<UnhandledReport>>();
    ::Windows::Foundation::EventRegistrationToken unhandledToken = {};
    StackPanel^ root = nullptr;
    auto detach = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                try
                {
                    Application::Current->UnhandledException -= unhandledToken;
                }
                catch (...)
                {
                }
                root = nullptr;
            });
        }
        catch (...)
        {
        }
    });

    RunOnUIThread([&]()
    {
        unhandledToken = Application::Current->UnhandledException += ref new UnhandledExceptionEventHandler(
            [reports](Platform::Object^, UnhandledExceptionEventArgs^ args)
            {
                UnhandledReport report;
                report.hr = args->Exception.Value;
                report.message = args->Message != nullptr ? std::wstring(args->Message->Data()) : std::wstring();
                reports->push_back(report);
                args->Handled = true;
            });
        root = ref new StackPanel();
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    // Loads one failing Border and returns the reports it caused.
    const auto loadFailingBorder = [&](HRESULT failure, bool rejectManipulationModeFirst, HRESULT* manipulationModeHr)
    {
        size_t before = 0;
        Border^ border = nullptr;
        EventRegistrationToken token = {};
        RunOnUIThread([&]()
        {
            before = reports->size();
            if (rejectManipulationModeFirst)
            {
                // System cannot be combined with inertia: Xaml rejects the value and records the error.
                auto rejecting = ref new Border();
                try
                {
                    rejecting->ManipulationMode = Microsoft::UI::Xaml::Input::ManipulationModes::System |
                        Microsoft::UI::Xaml::Input::ManipulationModes::TranslateInertia;
                    *manipulationModeHr = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    *manipulationModeHr = e->HResult;
                }
            }
            border = AppendBorderWithFailingLoadedHandler(root, failure, &token);
        });
        wh->WaitForIdle();

        std::vector<UnhandledReport> caused;
        RunOnUIThread([&]()
        {
            caused.assign(reports->begin() + before, reports->end());
            RemoveLoadedHandler(border, token);
            root->Children->Clear();
            border = nullptr;
        });
        wh->WaitForIdle();
        for (const auto& report : caused)
        {
            LOG_OUTPUT(L"Loaded failure 0x%08X reported as 0x%08X: '%s'", static_cast<unsigned int>(failure),
                static_cast<unsigned int>(report.hr), report.message.c_str());
        }
        return caused;
    };

    const auto layoutCycleReports = loadFailingBorder(layoutCycle, false, nullptr);
    const auto virtualizedReports = loadFailingBorder(elementVirtualized, false, nullptr);
    const auto outOfRangeReports = loadFailingBorder(getTextOutOfRange, false, nullptr);
    const auto noTextReports = loadFailingBorder(noSystemText, false, nullptr);
    HRESULT manipulationModeHr = E_PENDING;
    const auto afterRejectionReports = loadFailingBorder(E_FAIL, true, &manipulationModeHr);

    VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(layoutCycleReports.size()), L"One report for the layout-cycle failure");
    VERIFY_ARE_EQUAL(static_cast<HRESULT>(0x802B0014), layoutCycleReports[0].hr, L"AG_E_LAYOUT_CYCLE is reported as E_LAYOUTCYCLE");
    VERIFY_IS_FALSE(Trimmed(layoutCycleReports[0].message).empty(), L"The layout-cycle report has a message");

    VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(virtualizedReports.size()), L"One report for the virtualized-element failure");
    VERIFY_ARE_EQUAL(static_cast<HRESULT>(0x80040201), virtualizedReports[0].hr, L"UIA_ELEMENT_IS_VIRTUALIZED is reported as UIA_E_ELEMENTNOTAVAILABLE");
    VERIFY_IS_FALSE(Trimmed(virtualizedReports[0].message).empty());

    VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(outOfRangeReports.size()), L"One report for the GetText length failure");
    VERIFY_ARE_EQUAL(E_INVALIDARG, outOfRangeReports[0].hr, L"UIA_GETTEXT_OUTOFRANGE_LENGTH is reported as E_INVALIDARG");
    VERIFY_IS_FALSE(Trimmed(outOfRangeReports[0].message).empty());

    const std::wstring textNotFound = SystemMessage(RO_E_ERROR_STRING_NOT_FOUND);
    VERIFY_IS_TRUE(SystemMessage(noSystemText).empty(), L"Precondition: the system has no message for the customer HRESULT");
    VERIFY_IS_FALSE(textNotFound.empty(), L"Precondition: the system has a message for RO_E_ERROR_STRING_NOT_FOUND");
    VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(noTextReports.size()), L"One report for the customer HRESULT");
    VERIFY_ARE_EQUAL(noSystemText, noTextReports[0].hr, L"A non-Xaml HRESULT is reported unchanged");
    VERIFY_ARE_EQUAL(textNotFound, Trimmed(noTextReports[0].message), L"An HRESULT without text gets the 'text not found' message");

    VERIFY_ARE_EQUAL(E_INVALIDARG, manipulationModeHr, L"Xaml rejects System combined with inertia");
    VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(afterRejectionReports.size()), L"One report for the E_FAIL failure");
    VERIFY_ARE_EQUAL(E_FAIL, afterRejectionReports[0].hr);
    VERIFY_IS_FALSE(Trimmed(afterRejectionReports[0].message).empty());
    VERIFY_ARE_NOT_EQUAL(SystemMessage(E_FAIL), Trimmed(afterRejectionReports[0].message),
        L"The report carries the message of the error Xaml recorded for the rejected ManipulationMode");
}

void ErrorHelperCoverageIntegrationTests::UnhandledErrorReportedOnAThreadWithoutXamlRaisesHandledUnhandledException()
{
    TestCleanupWrapper cleanup;

    struct State
    {
        std::mutex lock;
        int count = 0;
        HRESULT hr = S_OK;
        std::wstring message;
        DWORD threadId = 0;
    };
    auto state = std::make_shared<State>();
    ::Windows::Foundation::EventRegistrationToken unhandledToken = {};
    auto detach = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                try
                {
                    Application::Current->UnhandledException -= unhandledToken;
                }
                catch (...)
                {
                }
            });
        }
        catch (...)
        {
        }
    });

    RunOnUIThread([&]()
    {
        unhandledToken = Application::Current->UnhandledException += ref new UnhandledExceptionEventHandler(
            [state](Platform::Object^, UnhandledExceptionEventArgs^ args)
            {
                std::lock_guard<std::mutex> guard(state->lock);
                ++state->count;
                state->hr = args->Exception.Value;
                state->message = args->Message != nullptr ? std::wstring(args->Message->Data()) : std::wstring();
                state->threadId = ::GetCurrentThreadId();
                args->Handled = true;
            });
    });

    const wchar_t c_message[] = L"Unhandled error reported by a worker thread";
    DWORD workerThreadId = 0;
    HRESULT initializeResult = E_PENDING;
    HRESULT getErrorInfoResult = E_PENDING;
    HRESULT reportResult = E_PENDING;
    std::thread worker([&workerThreadId, &initializeResult, &getErrorInfoResult, &reportResult, &c_message]()
    {
        workerThreadId = ::GetCurrentThreadId();
        initializeResult = ::RoInitialize(RO_INIT_MULTITHREADED);
        if (FAILED(initializeResult))
        {
            return;
        }
        ::RoOriginateError(E_NOTIMPL, ::Microsoft::WRL::Wrappers::HStringReference(c_message).Get());
        ::Microsoft::WRL::ComPtr<IRestrictedErrorInfo> errorInfo;
        getErrorInfoResult = ::GetRestrictedErrorInfo(&errorInfo);
        // vccorlib defines its own RoReportUnhandledError, so call the system one from combase.
        using RoReportUnhandledErrorFunction = HRESULT(WINAPI*)(IRestrictedErrorInfo*);
        const auto roReportUnhandledError = reinterpret_cast<RoReportUnhandledErrorFunction>(
            ::GetProcAddress(::GetModuleHandleW(L"combase.dll"), "RoReportUnhandledError"));
        if (SUCCEEDED(getErrorInfoResult) && errorInfo && roReportUnhandledError != nullptr)
        {
            reportResult = roReportUnhandledError(errorInfo.Get());
        }
        ::RoUninitialize();
    });
    worker.join();

    double width = 0;
    RunOnUIThread([&]()
    {
        auto border = ref new Border();
        border->Width = 12;
        width = border->Width;
    });

    int count = 0;
    HRESULT reportedHr = S_OK;
    std::wstring reportedMessage;
    DWORD handlerThreadId = 0;
    {
        std::lock_guard<std::mutex> guard(state->lock);
        count = state->count;
        reportedHr = state->hr;
        reportedMessage = state->message;
        handlerThreadId = state->threadId;
    }
    LOG_OUTPUT(L"RoReportUnhandledError 0x%08X; UnhandledException raised %d time(s) with 0x%08X '%s' on thread %u (worker %u).",
        static_cast<unsigned int>(reportResult), count, static_cast<unsigned int>(reportedHr), reportedMessage.c_str(),
        static_cast<unsigned int>(handlerThreadId), static_cast<unsigned int>(workerThreadId));

    VERIFY_SUCCEEDED(initializeResult);
    VERIFY_SUCCEEDED(getErrorInfoResult);
    VERIFY_SUCCEEDED(reportResult, L"The handled unhandled error is reported successfully");
    VERIFY_ARE_EQUAL(1, count, L"Application.UnhandledException is raised once");
    VERIFY_ARE_EQUAL(E_NOTIMPL, reportedHr);
    VERIFY_ARE_EQUAL(std::wstring(c_message), reportedMessage);
    VERIFY_ARE_EQUAL(workerThreadId, handlerThreadId, L"The event is raised on the reporting thread");
    VERIFY_ARE_EQUAL(12.0, width, L"Xaml stays usable");
}

}}}}}}
