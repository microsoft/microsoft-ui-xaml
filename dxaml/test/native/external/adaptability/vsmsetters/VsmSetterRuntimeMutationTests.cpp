// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <cmath>
#include "VsmSetterRuntimeMutationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Adaptability {

    namespace
    {
        // Group1/State1 sets MyBorder.Height; State2 has no setters.
        const wchar_t c_heightStateMarkup[] =
            L"<UserControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"    <Border x:Name='MyBorder' Background='Pink'>"
            L"        <VisualStateManager.VisualStateGroups>"
            L"            <VisualStateGroup x:Name='Group1'>"
            L"                <VisualState x:Name='State1'>"
            L"                    <VisualState.Setters>"
            L"                        <Setter Target='MyBorder.Height' Value='40' />"
            L"                    </VisualState.Setters>"
            L"                </VisualState>"
            L"                <VisualState x:Name='State2' />"
            L"            </VisualStateGroup>"
            L"        </VisualStateManager.VisualStateGroups>"
            L"    </Border>"
            L"</UserControl>";

        // State1 and State2 both set MyBorder.Height (40 / 50).
        const wchar_t c_twoHeightStatesMarkup[] =
            L"<UserControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"    <Border x:Name='MyBorder' Background='Pink'>"
            L"        <VisualStateManager.VisualStateGroups>"
            L"            <VisualStateGroup x:Name='Group1'>"
            L"                <VisualState x:Name='State1'>"
            L"                    <VisualState.Setters>"
            L"                        <Setter Target='MyBorder.Height' Value='40' />"
            L"                    </VisualState.Setters>"
            L"                </VisualState>"
            L"                <VisualState x:Name='State2'>"
            L"                    <VisualState.Setters>"
            L"                        <Setter Target='MyBorder.Height' Value='50' />"
            L"                    </VisualState.Setters>"
            L"                </VisualState>"
            L"            </VisualStateGroup>"
            L"        </VisualStateManager.VisualStateGroups>"
            L"    </Border>"
            L"</UserControl>";

        // Test infrastructure enables EnforceXbfV2Stream for every test (text XAML is converted to an XBFv2
        // stream before loading), while the product default is disabled (text is written directly by the
        // ObjectWriter). Run each scenario on both routes; the window content is reset between routes.
        template <typename TBody>
        void RunOnBothParserRoutes(TBody body)
        {
            for (bool enforceXbfV2Stream : { true, false })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
                body();
                RunOnUIThread([]()
                {
                    TestServices::WindowHelper->WindowContent = nullptr;
                });
                TestServices::WindowHelper->WaitForIdle();
            }
        }

        // Runs a step on the UI thread and turns an unexpected WinRT exception into a test failure instead of
        // letting it escape the UI-thread callback.
        template <typename TBody>
        void RunStepOnUIThread(const wchar_t* step, TBody body)
        {
            RunOnUIThread([&]()
            {
                try
                {
                    body();
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"Step '%s' threw 0x%08X: %s", step, e->HResult, e->Message != nullptr ? e->Message->Data() : L"");
                    VERIFY_FAIL(L"The step must not throw.");
                }
            });
        }

        VisualStateGroup^ GetOnlyGroup(FrameworkElement^ owner)
        {
            auto groups = VisualStateManager::GetVisualStateGroups(owner);
            VERIFY_ARE_EQUAL(1u, groups->Size);
            return groups->GetAt(0);
        }

        VisualState^ FindState(VisualStateGroup^ group, String^ name)
        {
            for (unsigned int i = 0; i < group->States->Size; i++)
            {
                auto state = group->States->GetAt(i);
                if (String::CompareOrdinal(name, state->Name) == 0)
                {
                    return state;
                }
            }
            VERIFY_FAIL(L"VisualState not found.");
            return nullptr;
        }

        String^ CurrentStateName(VisualStateGroup^ group)
        {
            auto state = group->CurrentState;
            return state != nullptr ? state->Name : ref new String(L"<none>");
        }

        void VerifyCurrentState(VisualStateGroup^ group, const wchar_t* expectedName)
        {
            auto actualName = CurrentStateName(group);
            LOG_OUTPUT(L"Current state: %s", actualName->Data());
            VERIFY_ARE_EQUAL(0, String::CompareOrdinal(ref new String(expectedName), actualName));
        }

        // A setter target with an explicit target object and a property path, as an app would build it in code.
        TargetPropertyPath^ MakeTargetPropertyPath(DependencyObject^ target, const wchar_t* path)
        {
            auto targetPropertyPath = ref new TargetPropertyPath();
            targetPropertyPath->Target = target;
            targetPropertyPath->Path = ref new PropertyPath(ref new String(path));
            return targetPropertyPath;
        }

        Object^ BoxDouble(double value)
        {
            return ::Windows::Foundation::PropertyValue::CreateDouble(value);
        }
    }

    bool VsmSetterRuntimeMutationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool VsmSetterRuntimeMutationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool VsmSetterRuntimeMutationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void VsmSetterRuntimeMutationTests::SetterWithClearedTargetIsSkippedOnGoToState()
    {
        TestCleanupWrapper cleanup;
        // An invalid setter is reported as an error (only surfaced when a debugger is attached).
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            UserControl^ root = nullptr;
            Border^ border = nullptr;
            VisualStateGroup^ group = nullptr;
            Setter^ widthSetter = nullptr;
            TargetPropertyPath^ widthPath = nullptr;

            RunStepOnUIThread(L"Load", [&]()
            {
                root = safe_cast<UserControl^>(XamlReader::Load(StringReference(c_heightStateMarkup)));
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Add a setter, clear its Target and enter State1", [&]()
            {
                border = safe_cast<Border^>(root->FindName(L"MyBorder"));
                group = GetOnlyGroup(border);
                auto state1 = FindState(group, L"State1");
                VERIFY_ARE_EQUAL(1u, state1->Setters->Size);

                widthPath = MakeTargetPropertyPath(border, L"Width");
                widthSetter = ref new Setter();
                widthSetter->Target = widthPath;
                widthSetter->Value = BoxDouble(200.0);
                // Insert it before the markup setter so a valid setter follows the invalid one.
                state1->Setters->InsertAt(0, widthSetter);
                VERIFY_ARE_EQUAL(2u, state1->Setters->Size);

                widthSetter->Target = nullptr;
                VERIFY_IS_NULL(widthSetter->Target);

                const bool result = VisualStateManager::GoToState(root, L"State1", false);
                LOG_OUTPUT(L"GoToState(State1) with a target-less setter returned %d", result);
                VERIFY_IS_TRUE(result);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Verify the target-less setter was skipped", [&]()
            {
                LOG_OUTPUT(L"Height=%f Width=%f", border->Height, border->Width);
                VerifyCurrentState(group, L"State1");
                VERIFY_ARE_EQUAL(40.0, border->Height, L"The state's valid setter must still be applied.");
                VERIFY_IS_TRUE(std::isnan(border->Width), L"A setter without a Target must not change anything.");

                VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State2", false));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Give the setter its Target back and re-enter State1", [&]()
            {
                LOG_OUTPUT(L"After State2: Height=%f Width=%f", border->Height, border->Width);
                VerifyCurrentState(group, L"State2");
                VERIFY_IS_TRUE(std::isnan(border->Height), L"Leaving State1 must remove its setter values.");

                widthSetter->Target = widthPath;
                VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State1", false));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Verify the retargeted setter applies", [&]()
            {
                LOG_OUTPUT(L"Height=%f Width=%f", border->Height, border->Width);
                VerifyCurrentState(group, L"State1");
                VERIFY_ARE_EQUAL(40.0, border->Height);
                VERIFY_ARE_EQUAL(200.0, border->Width, L"Once it has a Target again the same setter is applied.");
            });

            RunOnUIThread([&]()
            {
                widthSetter = nullptr;
                widthPath = nullptr;
                group = nullptr;
                border = nullptr;
                root = nullptr;
            });
        });
    }

    void VsmSetterRuntimeMutationTests::SettingValueOnSetterAddedToActiveStateAppliesImmediately()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            UserControl^ root = nullptr;
            Border^ border = nullptr;
            VisualStateGroup^ group = nullptr;
            Setter^ activeStateSetter = nullptr;
            Setter^ inactiveStateSetter = nullptr;

            RunStepOnUIThread(L"Load", [&]()
            {
                root = safe_cast<UserControl^>(XamlReader::Load(StringReference(c_twoHeightStatesMarkup)));
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Enter State1", [&]()
            {
                border = safe_cast<Border^>(root->FindName(L"MyBorder"));
                group = GetOnlyGroup(border);
                VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State1", false));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Append a value-less setter to the active state", [&]()
            {
                VerifyCurrentState(group, L"State1");
                VERIFY_ARE_EQUAL(40.0, border->Height);
                VERIFY_IS_TRUE(std::isnan(border->Width));

                activeStateSetter = ref new Setter();
                activeStateSetter->Target = MakeTargetPropertyPath(border, L"Width");
                auto state1 = FindState(group, L"State1");
                state1->Setters->Append(activeStateSetter);
                VERIFY_ARE_EQUAL(2u, state1->Setters->Size);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Assign the Value of the active state's setter", [&]()
            {
                LOG_OUTPUT(L"Width after appending a value-less setter: %f", border->Width);
                VERIFY_IS_TRUE(std::isnan(border->Width), L"A setter without a Value must not change anything.");

                activeStateSetter->Value = BoxDouble(123.0);
                LOG_OUTPUT(L"Width right after assigning Value: %f", border->Width);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Give a setter of the inactive State2 a Value", [&]()
            {
                LOG_OUTPUT(L"Width=%f Height=%f", border->Width, border->Height);
                VerifyCurrentState(group, L"State1");
                VERIFY_ARE_EQUAL(123.0, border->Width, L"Assigning the Value of an active state's setter applies it without another GoToState.");
                VERIFY_ARE_EQUAL(40.0, border->Height);

                inactiveStateSetter = ref new Setter();
                inactiveStateSetter->Target = MakeTargetPropertyPath(border, L"Width");
                auto state2 = FindState(group, L"State2");
                state2->Setters->Append(inactiveStateSetter);
                inactiveStateSetter->Value = BoxDouble(77.0);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Enter State2", [&]()
            {
                LOG_OUTPUT(L"Width=%f Height=%f", border->Width, border->Height);
                VerifyCurrentState(group, L"State1");
                VERIFY_ARE_EQUAL(123.0, border->Width, L"A setter of an inactive state must not be applied when its Value is assigned.");

                VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State2", false));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Return to State1", [&]()
            {
                LOG_OUTPUT(L"Width=%f Height=%f", border->Width, border->Height);
                VerifyCurrentState(group, L"State2");
                VERIFY_ARE_EQUAL(77.0, border->Width);
                VERIFY_ARE_EQUAL(50.0, border->Height);

                VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State1", false));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Verify State1 now includes the added setter", [&]()
            {
                LOG_OUTPUT(L"Width=%f Height=%f", border->Width, border->Height);
                VerifyCurrentState(group, L"State1");
                VERIFY_ARE_EQUAL(123.0, border->Width);
                VERIFY_ARE_EQUAL(40.0, border->Height);
            });

            RunOnUIThread([&]()
            {
                activeStateSetter = nullptr;
                inactiveStateSetter = nullptr;
                group = nullptr;
                border = nullptr;
                root = nullptr;
            });
        });
    }

    void VsmSetterRuntimeMutationTests::SetterWhoseTargetWasReleasedIsSkippedOnStateChanges()
    {
        TestCleanupWrapper cleanup;

        for (bool leaveInSameTurn : { true, false })
        {
            LOG_OUTPUT(L"Leave State1 %s", leaveInSameTurn ? L"in the turn that releases the target" : L"after XAML went idle");
            UserControl^ root = nullptr;
            Border^ border = nullptr;
            VisualStateGroup^ group = nullptr;
            Platform::WeakReference releasedTargetWeak;

            RunStepOnUIThread(L"Load", [&]()
            {
                root = safe_cast<UserControl^>(XamlReader::Load(StringReference(c_heightStateMarkup)));
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Target a detached Border from State1 and release it", [&]()
            {
                border = safe_cast<Border^>(root->FindName(L"MyBorder"));
                group = GetOnlyGroup(border);
                auto state1 = FindState(group, L"State1");

                // The released element is only referenced by this scope and by the setter's TargetPropertyPath.
                auto releasedTarget = ref new Border();
                auto setter = ref new Setter();
                setter->Target = MakeTargetPropertyPath(releasedTarget, L"Width");
                setter->Value = BoxDouble(33.0);
                state1->Setters->Append(setter);

                VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State1", false));
                VerifyCurrentState(group, L"State1");
                VERIFY_ARE_EQUAL(33.0, releasedTarget->Width, L"Positive control: the added setter applies to its target.");
                VERIFY_ARE_EQUAL(40.0, border->Height);

                releasedTargetWeak = Platform::WeakReference(releasedTarget);
                setter = nullptr;
                releasedTarget = nullptr;
                if (leaveInSameTurn)
                {
                    VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State2", false));
                    VerifyCurrentState(group, L"State2");
                    VERIFY_IS_TRUE(std::isnan(border->Height), L"Leaving State1 unapplies its other setter.");
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->WaitForIdle();

            RunStepOnUIThread(L"Change states after the release", [&]()
            {
                auto release = wil::scope_exit([&]()
                {
                    group = nullptr;
                    border = nullptr;
                    root = nullptr;
                    TestServices::WindowHelper->WindowContent = nullptr;
                });

                if (!leaveInSameTurn)
                {
                    VERIFY_IS_NULL(releasedTargetWeak.Resolve<Border>(), L"The released target element no longer exists.");
                    VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State2", false));
                    VerifyCurrentState(group, L"State2");
                    VERIFY_IS_TRUE(std::isnan(border->Height), L"Leaving State1 unapplies its other setter.");
                }

                VERIFY_IS_TRUE(VisualStateManager::GoToState(root, L"State1", false));
                VerifyCurrentState(group, L"State1");
                VERIFY_ARE_EQUAL(40.0, border->Height, L"Re-entering State1 applies its other setter again.");
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }
} } } } }
