// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "XamlDiagnosticsConnectionRecoveryIntegrationTests.h"
#include <XamlTailored.h>
#include <string>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        namespace
        {
            // InitializeXamlDiagnosticsEx, exported by the framework UDK (see XamlDiagnosticsLauncher.cpp).
            typedef HRESULT(__stdcall* InitializeXamlDiagnosticsExMethod)(
                _In_z_ LPCWSTR endPointName,
                _In_ DWORD pid,
                _In_z_ LPCWSTR wszDllXamlDiagnostics,
                _In_z_ LPCWSTR wszDllTAP,
                _In_ CLSID tapClsid,
                _In_opt_z_ LPCWSTR initializationData);

            // The diagnostics endpoint of the test's XAML core, the same one the test TAP launcher connects to.
            constexpr wchar_t c_endpointName[] = L"WinUIVisualDiagConnection1";
            constexpr wchar_t c_frameworkUdk[] = L"Microsoft.Internal.FrameworkUdk.dll";

            // An arbitrary class id for the TAP that cannot be loaded.
            constexpr CLSID c_missingTapClsid = { 0x5f0d7b1e, 0x3c2a, 0x4e6b, { 0x9a, 0x41, 0x2d, 0x7c, 0x18, 0x6e, 0x53, 0xb9 } };
        }

        bool XamlDiagnosticsConnectionRecoveryIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool XamlDiagnosticsConnectionRecoveryIntegrationTests::ClassCleanup()
        {
            return true;
        }

        bool XamlDiagnosticsConnectionRecoveryIntegrationTests::TestSetup()
        {
            // The TAP is connected by the test itself, after the failing connection request.
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool XamlDiagnosticsConnectionRecoveryIntegrationTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void XamlDiagnosticsConnectionRecoveryIntegrationTests::MissingTapDllDoesNotBlockLaterConnection()
        {
            TestCleanupWrapper cleanup;

            // XAML only loads a TAP from an absolute path, so name a file that does not exist in the temp folder.
            wchar_t tempPath[MAX_PATH + 1] = {};
            VERIFY_IS_GREATER_THAN(GetTempPathW(ARRAYSIZE(tempPath), tempPath), 0UL);
            const std::wstring missingTap = std::wstring(tempPath) + L"XamlDiagnosticsMissingTap_" + std::to_wstring(GetCurrentProcessId()) + L".dll";
            DeleteFileW(missingTap.c_str());
            VERIFY_ARE_EQUAL(INVALID_FILE_ATTRIBUTES, GetFileAttributesW(missingTap.c_str()), L"Precondition: the TAP file does not exist.");

            HMODULE frameworkUdk = GetModuleHandleW(c_frameworkUdk);
            VERIFY_IS_NOT_NULL(frameworkUdk, L"XAML has loaded the framework UDK.");
            auto initializeXamlDiagnostics = reinterpret_cast<InitializeXamlDiagnosticsExMethod>(GetProcAddress(frameworkUdk, "InitializeXamlDiagnosticsEx"));
            VERIFY_IS_NOT_NULL(initializeXamlDiagnostics);

            // The request is posted to the XAML core, which tries to load the TAP on its UI thread.
            const HRESULT hr = initializeXamlDiagnostics(c_endpointName, GetCurrentProcessId(), c_frameworkUdk, missingTap.c_str(), c_missingTapClsid, nullptr);
            LOG_OUTPUT(L"InitializeXamlDiagnosticsEx with a missing TAP returned 0x%08X.", hr);
            VERIFY_SUCCEEDED(hr, L"The connection request is accepted; the TAP is loaded later.");
            TestServices::WindowHelper->WaitForIdle();

            // The outcome under test: a later connection request with the real TAP still connects. Both requests are
            // handled on the UI thread in the order they were posted, so the failed one has been handled by then.
            VERIFY_IS_TRUE(EnsureTapLoaded());
            VERIFY_IS_NOT_NULL(m_tap.Get(), L"The real TAP connected.");

            wrl::ComPtr<VisualTreeServiceCallback> callback;
            auto adviseCleanup = m_connectionHelper->Advise(
                ref new Platform::String(
                    L"<Grid x:Name='ConnectionRoot' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Button x:Name='ProbeButton' Content='Probe'/>"
                    L"</Grid>"),
                callback);

            // The connection reports the live tree: the handle of the named button resolves to the button in the window.
            const auto probe = callback->GetElementByName(L"ProbeButton");
            wrl::ComPtr<IInspectable> reported;
            VERIFY_SUCCEEDED(m_tap->GetIInspectableFromHandle(probe.Handle, &reported));
            wrl::ComPtr<IUnknown> reportedIdentity;
            VERIFY_SUCCEEDED(reported.As(&reportedIdentity));
            wrl::ComPtr<IUnknown> liveIdentity;
            RunOnUIThread([&]()
            {
                auto root = safe_cast<Grid^>(TestServices::WindowHelper->WindowContent);
                VERIFY_ARE_EQUAL(1u, root->Children->Size);
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(root->Children->GetAt(0))->QueryInterface(IID_PPV_ARGS(&liveIdentity)));
            });
            VERIFY_IS_NOT_NULL(liveIdentity.Get());
            VERIFY_ARE_EQUAL(liveIdentity.Get(), reportedIdentity.Get(), L"The reported element is the live button.");
        }
    }
} } } } }
