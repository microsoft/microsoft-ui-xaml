// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "DebugSettingsDiagnosticLevelsIntegrationTests.h"
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>
#include <wil/resource.h>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Settings {

    namespace
    {
        // Reads a DebugSettings property from the calling thread and returns the HRESULT of the failure, or S_OK.
        template <typename TAccess>
        HRESULT TryAccessFromCurrentThread(TAccess access)
        {
            try
            {
                access();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }
    }

    bool DebugSettingsDiagnosticLevelsIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DebugSettingsDiagnosticLevelsIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DebugSettingsDiagnosticLevelsIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DebugSettingsDiagnosticLevelsIntegrationTests::TextPerformanceVisualizationGetterTracksSetterOnUIThreadOnly()
    {
        TestCleanupWrapper cleanup;

        DebugSettings^ settings = nullptr;
        bool initialValue = true;
        RunOnUIThread([&]()
        {
            settings = Application::Current->DebugSettings;
            initialValue = settings->IsTextPerformanceVisualizationEnabled;
        });
        VERIFY_IS_NOT_NULL(settings);

        // Leave the visualization off for the next test, even if a verification below fails.
        auto restore = wil::scope_exit([settings]()
        {
            try
            {
                RunOnUIThread([settings]() { settings->IsTextPerformanceVisualizationEnabled = false; });
            }
            catch (...)
            {
            }
        });

        LOG_OUTPUT(L"A newly initialized XAML core has text performance visualization turned off.");
        VERIFY_IS_FALSE(initialValue);

        RunOnUIThread([&]()
        {
            settings->IsTextPerformanceVisualizationEnabled = true;
            VERIFY_IS_TRUE(settings->IsTextPerformanceVisualizationEnabled);

            // Application.DebugSettings returns the same object, and it reports the same value.
            DebugSettings^ secondReference = Application::Current->DebugSettings;
            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(settings)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(secondReference)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            VERIFY_ARE_EQUAL(firstIdentity.Get(), secondIdentity.Get());
            VERIFY_IS_TRUE(secondReference->IsTextPerformanceVisualizationEnabled);

            // Setting the current value again keeps it.
            settings->IsTextPerformanceVisualizationEnabled = true;
            VERIFY_IS_TRUE(settings->IsTextPerformanceVisualizationEnabled);
        });

        LOG_OUTPUT(L"A thread without XAML can neither read nor change the value.");
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, TryAccessFromCurrentThread([settings]()
        {
            bool value = settings->IsTextPerformanceVisualizationEnabled;
            UNREFERENCED_PARAMETER(value);
        }));
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, TryAccessFromCurrentThread([settings]()
        {
            settings->IsTextPerformanceVisualizationEnabled = false;
        }));

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(settings->IsTextPerformanceVisualizationEnabled, L"A failed write from another thread must not change the value.");

            settings->IsTextPerformanceVisualizationEnabled = false;
            VERIFY_IS_FALSE(settings->IsTextPerformanceVisualizationEnabled);
            VERIFY_IS_FALSE(Application::Current->DebugSettings->IsTextPerformanceVisualizationEnabled);
        });
    }

    void DebugSettingsDiagnosticLevelsIntegrationTests::LayoutCycleDebugBreakLevelRoundTripsIndependentOfTracingLevel()
    {
        TestCleanupWrapper cleanup;

        DebugSettings^ settings = nullptr;
        LayoutCycleDebugBreakLevel initialBreakLevel = LayoutCycleDebugBreakLevel::High;
        LayoutCycleTracingLevel initialTracingLevel = LayoutCycleTracingLevel::High;
        RunOnUIThread([&]()
        {
            settings = Application::Current->DebugSettings;
            initialBreakLevel = settings->LayoutCycleDebugBreakLevel;
            initialTracingLevel = settings->LayoutCycleTracingLevel;
        });
        VERIFY_IS_NOT_NULL(settings);

        // Both levels are process-wide, so restore them even if a verification below fails. No layout cycle is
        // produced while a break level is set; the debug break also requires an attached debugger.
        auto restore = wil::scope_exit([settings, initialTracingLevel]()
        {
            try
            {
                RunOnUIThread([settings, initialTracingLevel]()
                {
                    settings->LayoutCycleDebugBreakLevel = LayoutCycleDebugBreakLevel::None;
                    settings->LayoutCycleTracingLevel = initialTracingLevel;
                });
            }
            catch (...)
            {
            }
        });

        VERIFY_ARE_EQUAL(LayoutCycleDebugBreakLevel::None, initialBreakLevel, L"The default break level is None.");
        LOG_OUTPUT(L"Initial tracing level: %d", static_cast<int>(initialTracingLevel));

        // Each step writes one of the two levels to a value that differs from the current value of the other level,
        // so reading or writing the wrong setting is visible at every step. The values cycle through None, Low and High.
        struct Step
        {
            bool writesBreakLevel;
            LayoutCycleDebugBreakLevel expectedBreakLevel;
            LayoutCycleTracingLevel expectedTracingLevel;
        };
        const Step steps[] =
        {
            { false, LayoutCycleDebugBreakLevel::None, LayoutCycleTracingLevel::High },
            { true,  LayoutCycleDebugBreakLevel::Low,  LayoutCycleTracingLevel::High },
            { false, LayoutCycleDebugBreakLevel::Low,  LayoutCycleTracingLevel::None },
            { true,  LayoutCycleDebugBreakLevel::High, LayoutCycleTracingLevel::None },
            { false, LayoutCycleDebugBreakLevel::High, LayoutCycleTracingLevel::Low },
            { true,  LayoutCycleDebugBreakLevel::None, LayoutCycleTracingLevel::Low },
        };

        RunOnUIThread([&]()
        {
            for (const auto& step : steps)
            {
                VERIFY_ARE_NOT_EQUAL(static_cast<int>(step.expectedBreakLevel), static_cast<int>(step.expectedTracingLevel));
                if (step.writesBreakLevel)
                {
                    settings->LayoutCycleDebugBreakLevel = step.expectedBreakLevel;
                }
                else
                {
                    settings->LayoutCycleTracingLevel = step.expectedTracingLevel;
                }

                VERIFY_ARE_EQUAL(step.expectedBreakLevel, settings->LayoutCycleDebugBreakLevel);
                VERIFY_ARE_EQUAL(step.expectedTracingLevel, settings->LayoutCycleTracingLevel);

                // The levels are shared by every reference to the DebugSettings.
                VERIFY_ARE_EQUAL(step.expectedBreakLevel, Application::Current->DebugSettings->LayoutCycleDebugBreakLevel);
            }
        });
    }

} } } } } }
