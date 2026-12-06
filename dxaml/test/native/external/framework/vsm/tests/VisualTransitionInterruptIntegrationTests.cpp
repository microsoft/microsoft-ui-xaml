// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "VisualTransitionInterruptIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Vsm {

    namespace
    {
        const wchar_t* c_transitionMarkup =
            L"<ContentControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
            L"                xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
            L"                Width='100' Height='100'>"
            L"  <ContentControl.Template>"
            L"    <ControlTemplate TargetType='ContentControl'>"
            L"      <Grid x:Name='templateRoot'>"
            L"        <VisualStateManager.VisualStateGroups>"
            L"          <VisualStateGroup x:Name='TestStates'>"
            L"            <VisualStateGroup.Transitions>"
            L"              <VisualTransition From='StateA' To='StateB'>"
            L"                <Storyboard>"
            L"                  <DoubleAnimation Storyboard.TargetName='target' Storyboard.TargetProperty='Opacity' From='1' To='0.5' Duration='0:0:30'/>"
            L"                  <DoubleAnimation Storyboard.TargetName='target' Storyboard.TargetProperty='Height' From='50' To='60' Duration='0:0:30' EnableDependentAnimation='True'/>"
            L"                </Storyboard>"
            L"              </VisualTransition>"
            L"            </VisualStateGroup.Transitions>"
            L"            <VisualState x:Name='StateA'>"
            L"              <VisualState.Setters><Setter Target='target.Width' Value='10'/></VisualState.Setters>"
            L"            </VisualState>"
            L"            <VisualState x:Name='StateB'>"
            L"              <VisualState.Setters><Setter Target='target.Width' Value='20'/></VisualState.Setters>"
            L"            </VisualState>"
            L"          </VisualStateGroup>"
            L"        </VisualStateManager.VisualStateGroups>"
            L"        <Rectangle x:Name='target' Fill='Red' Width='5' Height='10'/>"
            L"      </Grid>"
            L"    </ControlTemplate>"
            L"  </ContentControl.Template>"
            L"</ContentControl>";
    }

    bool VisualTransitionInterruptIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool VisualTransitionInterruptIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool VisualTransitionInterruptIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void VisualTransitionInterruptIntegrationTests::InterruptedVisualTransitionStopsAndTargetStateApplies()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ContentControl^ control = nullptr;
        xaml_shapes::Rectangle^ target = nullptr;
        xaml::VisualStateGroup^ group = nullptr;
        auto currentStates = std::make_shared<std::vector<Platform::String^>>();

        RunOnUIThread([&]()
        {
            control = safe_cast<xaml_controls::ContentControl^>(xaml_markup::XamlReader::Load(Platform::StringReference(c_transitionMarkup)));
            TestServices::WindowHelper->WindowContent = control;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(control);
            if (control == nullptr)
            {
                return;
            }
            auto templateRoot = safe_cast<xaml_controls::Grid^>(xaml_media::VisualTreeHelper::GetChild(control, 0));
            VERIFY_IS_NOT_NULL(templateRoot);
            target = safe_cast<xaml_shapes::Rectangle^>(templateRoot->FindName(L"target"));
            VERIFY_IS_NOT_NULL(target);
            if (target == nullptr)
            {
                return;
            }
            auto groups = xaml::VisualStateManager::GetVisualStateGroups(templateRoot);
            VERIFY_ARE_EQUAL(1u, groups->Size);
            group = groups->GetAt(0);
            VERIFY_IS_NOT_NULL(group);
            if (group == nullptr)
            {
                return;
            }
            group->CurrentStateChanged += ref new xaml::VisualStateChangedEventHandler(
                [currentStates](Platform::Object^, xaml::VisualStateChangedEventArgs^ args)
                {
                    currentStates->push_back(args->NewState != nullptr ? args->NewState->Name : nullptr);
                });

            VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(control, L"StateA", false));
            VERIFY_ARE_EQUAL(10.0, target->Width);
            VERIFY_ARE_EQUAL(1.0, target->Opacity);

            LOG_OUTPUT(L"Go to StateB with transitions: the 30 second transition storyboard starts.");
            VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(control, L"StateB", true));

            LOG_OUTPUT(L"Go back to StateA while the transition is running.");
            VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(control, L"StateA", true));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (group == nullptr || target == nullptr)
            {
                VERIFY_FAIL(L"The template root, target element or visual state group was not found; earlier setup failed.");
                return;
            }

            LOG_OUTPUT(L"StateA is current and its setter applies.");
            VERIFY_IS_NOT_NULL(group->CurrentState);
            VERIFY_ARE_EQUAL(0, wcscmp(L"StateA", group->CurrentState->Name->Data()));
            VERIFY_ARE_EQUAL(10.0, target->Width);

            LOG_OUTPUT(L"The interrupted transition animations no longer hold the opacity and height.");
            LOG_OUTPUT(L"Opacity after the interruption: %f, Height: %f", target->Opacity, target->Height);
            VERIFY_ARE_EQUAL(1.0, target->Opacity);
            VERIFY_ARE_EQUAL(10.0, target->Height);

            LOG_OUTPUT(L"CurrentStateChanged reported %u changes.", static_cast<unsigned int>(currentStates->size()));
            for (const auto& name : *currentStates)
            {
                LOG_OUTPUT(L"  %s", name == nullptr ? L"(null)" : name->Data());
            }
            VERIFY_IS_TRUE(currentStates->size() >= 1);
            VERIFY_IS_NOT_NULL(currentStates->back());
            VERIFY_ARE_EQUAL(0, wcscmp(L"StateA", currentStates->back()->Data()));
        });

        // The same transition must start again and be stopped again by a later interruption. The Height animation is a
        // dependent animation (ticked on the UI thread), so its value shows whether the transition is running. The
        // wait polls instead of waiting for idle, because a running 30 second animation keeps the UI thread busy.
        auto waitForTransitionHeight = [&]()
        {
            double height = 0.0;
            for (int attempt = 0; attempt < 60; ++attempt)
            {
                RunOnUIThread([&]()
                {
                    height = target != nullptr ? target->Height : 0.0;
                });
                if (height >= 50.0)
                {
                    break;
                }
                Sleep(50);
            }
            return height;
        };

        for (int run = 2; run <= 3; ++run)
        {
            LOG_OUTPUT(L"Transition run %d: go to StateB with transitions again.", run);
            bool wentToStateB = false;
            RunOnUIThread([&]()
            {
                if (control != nullptr)
                {
                    wentToStateB = xaml::VisualStateManager::GoToState(control, L"StateB", true);
                }
            });
            VERIFY_IS_TRUE(wentToStateB);

            const double runningHeight = waitForTransitionHeight();
            LOG_OUTPUT(L"Height while the transition runs: %f", runningHeight);
            VERIFY_IS_TRUE(runningHeight >= 50.0 && runningHeight <= 60.0);

            LOG_OUTPUT(L"Interrupt it by going back to StateA.");
            bool wentToStateA = false;
            RunOnUIThread([&]()
            {
                if (control != nullptr)
                {
                    wentToStateA = xaml::VisualStateManager::GoToState(control, L"StateA", true);
                }
            });
            VERIFY_IS_TRUE(wentToStateA);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                if (group == nullptr || target == nullptr)
                {
                    VERIFY_FAIL(L"The target element or visual state group was not found; earlier setup failed.");
                    return;
                }
                LOG_OUTPUT(L"Opacity after the interruption: %f, Height: %f", target->Opacity, target->Height);
                VERIFY_IS_NOT_NULL(group->CurrentState);
                VERIFY_ARE_EQUAL(0, wcscmp(L"StateA", group->CurrentState->Name->Data()));
                VERIFY_ARE_EQUAL(10.0, target->Width);
                VERIFY_ARE_EQUAL(10.0, target->Height);
                VERIFY_ARE_EQUAL(1.0, target->Opacity);
            });
        }
    }

} } } } } }
