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

}}}}}}
