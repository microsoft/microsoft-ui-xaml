// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <MUX-ETWEvents.h>
#include "XamlOptionalChangesTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <PublicApiCallStartStopObserver.h>
#include "TraceConsumerSession.h"
#include <wrl/wrappers/corewrappers.h>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#undef GetCurrentTime

#include <Microsoft.UI.Xaml.h>

using namespace WEX::Logging;
using namespace WEX::Common;
using namespace Microsoft::WRL;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;

namespace xaml_settings_abi = ABI::Microsoft::UI::Xaml::Settings;

using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Settings {

// ---------------------------------------------------------------------------
// Helper: acquire IXamlOptionalChangesStatics from the in-proc DLL factory.
// ---------------------------------------------------------------------------
static ComPtr<xaml_settings_abi::IXamlOptionalChangesStatics> GetStatics()
{
    HMODULE hModXAML{};
    VERIFY_IS_TRUE(
        GetModuleHandleEx(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          L"Microsoft.UI.Xaml.dll", &hModXAML) == TRUE,
        L"Unable to get the handle for Microsoft.UI.Xaml.dll.");

    typedef HRESULT(WINAPI* FpnDllGetActivationFactory)(HSTRING, IActivationFactory**);
    auto pfn = reinterpret_cast<FpnDllGetActivationFactory>(
        GetProcAddress(hModXAML, "DllGetActivationFactory"));
    VERIFY_IS_NOT_NULL(pfn);

    ComPtr<IActivationFactory> factory;
    VERIFY_SUCCEEDED(pfn(
        WRL::Wrappers::HStringReference(
            L"Microsoft.UI.Xaml.Settings.XamlOptionalChanges").Get(),
        &factory));

    ComPtr<xaml_settings_abi::IXamlOptionalChangesStatics> statics;
    VERIFY_SUCCEEDED(factory.As(&statics));
    return statics;
}

static const auto c_iconNoGrid = xaml_settings_abi::XamlChangeId_IconNoGridOptimization;

// ---------------------------------------------------------------------------
// Setup / Cleanup
// ---------------------------------------------------------------------------

bool XamlOptionalChangesTests::ClassSetup()
{
    Microsoft::UI::Xaml::Tests::Common::CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool XamlOptionalChangesTests::TestSetup()
{
    // Reset the process-wide optional-changes state via the DLL's test hook
    // so each test starts with a clean, unlocked bitmask.
    TestServices::Utilities->ResetOptionalChanges();
    return true;
}

bool XamlOptionalChangesTests::TestCleanup()
{
    // Re-lock so XAML is back in its normal post-init state for any
    // subsequent tests in the same process.
    auto statics = GetStatics();
    BOOLEAN dummy;
    statics->Lock(&dummy);
    return true;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

void XamlOptionalChangesTests::CanEnableAndQueryBeforeLock()
{
    auto statics = GetStatics();
    BOOLEAN val = FALSE;

    // Not locked (reset cleared it)
    VERIFY_SUCCEEDED(statics->IsLocked(&val));
    VERIFY_IS_FALSE(!!val);

    // Initially disabled
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(c_iconNoGrid, &val));
    VERIFY_IS_FALSE(!!val);

    // Enable — recognized id pre-lock returns TRUE.
    BOOLEAN mutated = FALSE;
    VERIFY_SUCCEEDED(statics->EnableChange(c_iconNoGrid, &mutated));
    VERIFY_IS_TRUE(!!mutated);
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(c_iconNoGrid, &val));
    VERIFY_IS_TRUE(!!val);

    // Disable — recognized id pre-lock returns TRUE.
    mutated = FALSE;
    VERIFY_SUCCEEDED(statics->DisableChange(c_iconNoGrid, &mutated));
    VERIFY_IS_TRUE(!!mutated);
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(c_iconNoGrid, &val));
    VERIFY_IS_FALSE(!!val);
}

void XamlOptionalChangesTests::LockReturnsTrueOnFirstCall()
{
    auto statics = GetStatics();
    BOOLEAN result = FALSE;

    // First lock succeeds
    VERIFY_SUCCEEDED(statics->Lock(&result));
    VERIFY_IS_TRUE(!!result);

    // Second lock is a no-op
    VERIFY_SUCCEEDED(statics->Lock(&result));
    VERIFY_IS_FALSE(!!result);

    // IsLocked confirms
    BOOLEAN locked = FALSE;
    VERIFY_SUCCEEDED(statics->IsLocked(&locked));
    VERIFY_IS_TRUE(!!locked);
}

void XamlOptionalChangesTests::EnableChangeFailsAfterLock()
{
    auto statics = GetStatics();
    BOOLEAN dummy;
    VERIFY_SUCCEEDED(statics->Lock(&dummy));

    BOOLEAN mutated = TRUE;
    HRESULT hr = statics->EnableChange(c_iconNoGrid, &mutated);
    VERIFY_ARE_EQUAL(hr, E_ILLEGAL_STATE_CHANGE);
    VERIFY_IS_FALSE(!!mutated);
}

void XamlOptionalChangesTests::DisableChangeFailsAfterLock()
{
    auto statics = GetStatics();
    BOOLEAN dummy;
    VERIFY_SUCCEEDED(statics->Lock(&dummy));

    BOOLEAN mutated = TRUE;
    HRESULT hr = statics->DisableChange(c_iconNoGrid, &mutated);
    VERIFY_ARE_EQUAL(hr, E_ILLEGAL_STATE_CHANGE);
    VERIFY_IS_FALSE(!!mutated);
}

void XamlOptionalChangesTests::IsChangeEnabledWorksAfterLock()
{
    auto statics = GetStatics();
    BOOLEAN val = FALSE;
    BOOLEAN mutated = FALSE;

    // Enable, then lock
    VERIFY_SUCCEEDED(statics->EnableChange(c_iconNoGrid, &mutated));
    VERIFY_IS_TRUE(!!mutated);
    BOOLEAN dummy;
    VERIFY_SUCCEEDED(statics->Lock(&dummy));

    // Query still works after lock
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(c_iconNoGrid, &val));
    VERIFY_IS_TRUE(!!val);
}

void XamlOptionalChangesTests::UnrecognizedValueContract()
{
    auto statics = GetStatics();

    // Sentinel: _Reserved (= 0) is a non-recognized placeholder value, used here
    // to exercise the "unrecognized XamlChangeId" contract.
    const auto sentinel = xaml_settings_abi::XamlChangeId__Reserved;

    // Pre-lock: EnableChange returns S_OK with out=FALSE (unrecognized), no bit set.
    BOOLEAN mutated = TRUE;
    VERIFY_SUCCEEDED(statics->EnableChange(sentinel, &mutated));
    VERIFY_IS_FALSE(!!mutated);
    BOOLEAN enabled = TRUE;
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(sentinel, &enabled));
    VERIFY_IS_FALSE(!!enabled);

    // Pre-lock: DisableChange behaves identically.
    mutated = TRUE;
    VERIFY_SUCCEEDED(statics->DisableChange(sentinel, &mutated));
    VERIFY_IS_FALSE(!!mutated);

    // Lock the state.
    BOOLEAN dummy;
    VERIFY_SUCCEEDED(statics->Lock(&dummy));

    // Post-lock: Enable/Disable throw E_ILLEGAL_STATE_CHANGE even for unrecognized values.
    mutated = TRUE;
    VERIFY_ARE_EQUAL(statics->EnableChange(sentinel, &mutated), E_ILLEGAL_STATE_CHANGE);
    VERIFY_IS_FALSE(!!mutated);
    mutated = TRUE;
    VERIFY_ARE_EQUAL(statics->DisableChange(sentinel, &mutated), E_ILLEGAL_STATE_CHANGE);
    VERIFY_IS_FALSE(!!mutated);

    // IsChangeEnabled never throws, returns FALSE for unrecognized values.
    enabled = TRUE;
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(sentinel, &enabled));
    VERIFY_IS_FALSE(!!enabled);
}

void XamlOptionalChangesTests::BindingValidationIsEnabledByDefault()
{
    auto statics = GetStatics();

    HMODULE hModXAML{};
    VERIFY_IS_TRUE(!!GetModuleHandleEx(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, L"Microsoft.UI.Xaml.dll", &hModXAML));
    typedef HRESULT(WINAPI* FpnDllGetActivationFactory)(HSTRING, IActivationFactory**);
    auto pfn = reinterpret_cast<FpnDllGetActivationFactory>(GetProcAddress(hModXAML, "DllGetActivationFactory"));
    VERIFY_IS_NOT_NULL(pfn);
    ComPtr<IActivationFactory> activationFactory;
    VERIFY_SUCCEEDED(pfn(WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Data.DataErrorsChangedEventArgs").Get(), &activationFactory));
    ComPtr<ABI::Microsoft::UI::Xaml::Data::IDataErrorsChangedEventArgsFactory> argsFactory;
    VERIFY_SUCCEEDED(activationFactory.As(&argsFactory));

    // An empty name means that the errors of the whole object changed.
    BOOLEAN val = FALSE;
    ComPtr<ABI::Microsoft::UI::Xaml::Data::IDataErrorsChangedEventArgs> args;
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(xaml_settings_abi::XamlChangeId_BindingValidation, &val));
    VERIFY_IS_TRUE(!!val);
    VERIFY_SUCCEEDED(argsFactory->CreateInstance(nullptr, &args));

    args = nullptr;
    VERIFY_SUCCEEDED(statics->DisableChange(xaml_settings_abi::XamlChangeId_BindingValidation, &val));
    VERIFY_IS_TRUE(!!val);
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(xaml_settings_abi::XamlChangeId_BindingValidation, &val));
    VERIFY_IS_FALSE(!!val);
    VERIFY_ARE_EQUAL(E_INVALIDARG, argsFactory->CreateInstance(nullptr, &args));
    VERIFY_SUCCEEDED(argsFactory->CreateInstance(WRL::Wrappers::HStringReference(L"Name").Get(), &args));
}

void XamlOptionalChangesTests::StaticsWritePublicApiCallEvents()
{
    TestCleanupWrapper cleanup;

    auto statics = GetStatics();

    // Each generated static writes a PublicApiCall start event (HR 0) when it is entered and a stop event with its
    // HRESULT when it returns, while the Xaml provider is enabled. The observer waits for both events of each call (matched by
    // their IsStart field), so the start event and the stop event are each pinned to this method and HRESULT. The
    // observer runs each call twice, once per event, so a call whose second run would change the checked result passes a
    // separate repeat action.
    TraceConsumerSession traceSession(WINDOWS_UI_XAML_ETW_PROVIDER);
    TraceConsumer::EnableTracingByEventId(ApiFunctionCallStart_value);

    std::vector<std::pair<std::wstring, PublicApiCallObservation>> observations;
    const auto expectApiCallEvent = [&](const wchar_t* label, const wchar_t* methodName, HRESULT hr, const std::function<void()>& action, const std::function<void()>& repeatAction = nullptr)
    {
        observations.emplace_back(label, ObservePublicApiCallStartAndStop(label, methodName, hr, action, repeatAction));
    };

    BOOLEAN enabled = TRUE;
    BOOLEAN mutated = FALSE;
    BOOLEAN locked = TRUE;
    HRESULT enableResult = E_PENDING;
    HRESULT disableResult = E_PENDING;
    HRESULT queryResult = E_PENDING;
    HRESULT lockResult = E_PENDING;
    HRESULT isLockedResult = E_PENDING;

    // Unlocked: Enable, Query and Disable succeed.
    expectApiCallEvent(L"EnableChange (unlocked)", L"XamlOptionalChanges_EnableChange", S_OK, [&]()
    {
        enableResult = statics->EnableChange(c_iconNoGrid, &mutated);
    });
    VERIFY_ARE_EQUAL(S_OK, enableResult);
    VERIFY_IS_TRUE(!!mutated);

    expectApiCallEvent(L"IsChangeEnabled (enabled)", L"XamlOptionalChanges_IsChangeEnabled", S_OK, [&]()
    {
        queryResult = statics->IsChangeEnabled(c_iconNoGrid, &enabled);
    });
    VERIFY_ARE_EQUAL(S_OK, queryResult);
    VERIFY_IS_TRUE(!!enabled);

    mutated = FALSE;
    expectApiCallEvent(L"DisableChange (unlocked)", L"XamlOptionalChanges_DisableChange", S_OK, [&]()
    {
        disableResult = statics->DisableChange(c_iconNoGrid, &mutated);
    });
    VERIFY_ARE_EQUAL(S_OK, disableResult);
    VERIFY_IS_TRUE(!!mutated);

    enabled = TRUE;
    VERIFY_SUCCEEDED(statics->IsChangeEnabled(c_iconNoGrid, &enabled));
    VERIFY_IS_FALSE(!!enabled, L"DisableChange should clear the change again.");

    // IsLocked reports the unlocked state, Lock performs the lock, and IsLocked then reports it.
    expectApiCallEvent(L"IsLocked (unlocked)", L"XamlOptionalChanges_IsLocked", S_OK, [&]()
    {
        isLockedResult = statics->IsLocked(&locked);
    });
    VERIFY_ARE_EQUAL(S_OK, isLockedResult);
    VERIFY_IS_FALSE(!!locked);

    BOOLEAN lockPerformed = FALSE;
    expectApiCallEvent(L"Lock", L"XamlOptionalChanges_Lock", S_OK, [&]()
    {
        lockResult = statics->Lock(&lockPerformed);
    }, [&]()
    {
        // The second run finds the changes locked already; it only has to write the stop event.
        BOOLEAN ignored = TRUE;
        statics->Lock(&ignored);
    });
    VERIFY_ARE_EQUAL(S_OK, lockResult);
    VERIFY_IS_TRUE(!!lockPerformed);

    locked = FALSE;
    VERIFY_SUCCEEDED(statics->IsLocked(&locked));
    VERIFY_IS_TRUE(!!locked, L"Lock should leave the optional changes locked.");

    // Locked: Enable and Disable fail, and the stop event carries that failure. Only the stop event has this HR.
    mutated = TRUE;
    expectApiCallEvent(L"EnableChange (locked)", L"XamlOptionalChanges_EnableChange", E_ILLEGAL_STATE_CHANGE, [&]()
    {
        enableResult = statics->EnableChange(c_iconNoGrid, &mutated);
    });
    VERIFY_ARE_EQUAL(E_ILLEGAL_STATE_CHANGE, enableResult);
    VERIFY_IS_FALSE(!!mutated);

    mutated = TRUE;
    expectApiCallEvent(L"DisableChange (locked)", L"XamlOptionalChanges_DisableChange", E_ILLEGAL_STATE_CHANGE, [&]()
    {
        disableResult = statics->DisableChange(c_iconNoGrid, &mutated);
    });
    VERIFY_ARE_EQUAL(E_ILLEGAL_STATE_CHANGE, disableResult);
    VERIFY_IS_FALSE(!!mutated);

    // IsChangeEnabled still works when locked, and a second Lock reports that nothing was locked.
    enabled = TRUE;
    expectApiCallEvent(L"IsChangeEnabled (locked)", L"XamlOptionalChanges_IsChangeEnabled", S_OK, [&]()
    {
        queryResult = statics->IsChangeEnabled(c_iconNoGrid, &enabled);
    });
    VERIFY_ARE_EQUAL(S_OK, queryResult);
    VERIFY_IS_FALSE(!!enabled);

    lockPerformed = TRUE;
    VERIFY_SUCCEEDED(statics->Lock(&lockPerformed));
    VERIFY_IS_FALSE(!!lockPerformed, L"A second Lock should not perform a lock.");

    traceSession.Stop();

    for (const auto& observation : observations)
    {
        const std::wstring startMessage = observation.first + L": start event with HR 0";
        const std::wstring stopMessage = observation.first + L": stop event with the call's HRESULT";
        VERIFY_IS_TRUE(observation.second.startObserved, startMessage.c_str());
        VERIFY_IS_TRUE(observation.second.stopObserved, stopMessage.c_str());
    }
}

} } } } } }
