// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SplitViewPaneAutomationCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SplitView {

    namespace
    {
        // Must be called on the UI thread.
        xaml_controls::SplitView^ CreatePaneAutomationSplitView(xaml_controls::SplitViewDisplayMode displayMode)
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<SplitView x:Name='splitView' Width='400' Height='300' OpenPaneLength='150' CompactPaneLength='48' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<SplitView.Pane><Button Content='Pane'/></SplitView.Pane>"
                L"<Border Background='Purple'/>"
                L"</SplitView>"
                L"</Grid>"));

            auto splitView = safe_cast<xaml_controls::SplitView^>(root->FindName(L"splitView"));
            splitView->DisplayMode = displayMode;
            TestServices::WindowHelper->WindowContent = root;
            return splitView;
        }

        // Closes the pane if a test exits early.
        auto ClosePaneAutomationSplitViewOnExit(xaml_controls::SplitView^ splitView)
        {
            return wil::scope_exit([splitView]()
            {
                try
                {
                    RunOnUIThread([splitView]()
                    {
                        try { splitView->IsPaneOpen = false; } catch (...) {}
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }
                catch (...) {}
            });
        }

        bool IsWrongThread(Platform::Exception^ ex)
        {
            return ex->HResult == RPC_E_WRONG_THREAD;
        }
    }

    bool SplitViewPaneAutomationCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SplitViewPaneAutomationCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SplitViewPaneAutomationCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void SplitViewPaneAutomationCoverageIntegrationTests::LightDismissPaneWindowProviderReportsModalTopmostWindow()
    {
        TestCleanupWrapper cleanup;

        struct WindowPatternCase
        {
            xaml_controls::SplitViewDisplayMode displayMode;
            bool isLightDismissible;
            const wchar_t* name;
        };

        const WindowPatternCase cases[] =
        {
            { xaml_controls::SplitViewDisplayMode::Overlay, true, L"Overlay" },
            { xaml_controls::SplitViewDisplayMode::CompactOverlay, true, L"CompactOverlay" },
            { xaml_controls::SplitViewDisplayMode::Inline, false, L"Inline" },
            { xaml_controls::SplitViewDisplayMode::CompactInline, false, L"CompactInline" },
        };

        for (const auto& testCase : cases)
        {
            LOG_OUTPUT(L"DisplayMode=%s", testCase.name);

            xaml_controls::SplitView^ splitView = nullptr;
            xaml_automation_peers::AutomationPeer^ panePeer = nullptr;
            xaml_automation::Provider::IWindowProvider^ windowProvider = nullptr;
            auto openedEvent = std::make_shared<Event>();
            auto closedEvent = std::make_shared<Event>();

            // UI thread only.
            auto windowPattern = [&]() { return panePeer->GetPattern(xaml_automation_peers::PatternInterface::Window); };

            RunOnUIThread([&]()
            {
                splitView = CreatePaneAutomationSplitView(testCase.displayMode);
                splitView->PaneOpened += ref new wf::TypedEventHandler<xaml_controls::SplitView^, Platform::Object^>(
                    [openedEvent](xaml_controls::SplitView^, Platform::Object^) { openedEvent->Set(); });
                splitView->PaneClosed += ref new wf::TypedEventHandler<xaml_controls::SplitView^, Platform::Object^>(
                    [closedEvent](xaml_controls::SplitView^, Platform::Object^) { closedEvent->Set(); });
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_NOT_NULL(splitView);
            auto closePane = ClosePaneAutomationSplitViewOnExit(splitView);

            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(splitView->IsPaneOpen);
            });

            RunOnUIThread([&]() { splitView->IsPaneOpen = true; });
            openedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            // The pane root is collapsed while the pane is closed, so its peer is created once the pane is open.
            RunOnUIThread([&]()
            {
                auto paneRoot = TreeHelper::GetVisualChildByName(splitView, L"PaneRoot");
                VERIFY_IS_NOT_NULL(paneRoot);
                if (paneRoot != nullptr)
                {
                    panePeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(paneRoot);
                }
                VERIFY_IS_NOT_NULL(panePeer);
                if (panePeer != nullptr)
                {
                    VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::Window, panePeer->GetAutomationControlType());
                }
            });
            if (panePeer == nullptr)
            {
                return;
            }

            if (!testCase.isLightDismissible)
            {
                RunOnUIThread([&]()
                {
                    LOG_OUTPUT(L"An open pane that is not light-dismissible exposes no Window pattern.");
                    VERIFY_IS_TRUE(splitView->IsPaneOpen);
                    VERIFY_IS_NULL(windowPattern());
                });
            }
            else
            {
                RunOnUIThread([&]()
                {
                    LOG_OUTPUT(L"An open light-dismissible pane exposes the Window pattern.");
                    VERIFY_IS_TRUE(splitView->IsPaneOpen);
                    auto pattern = windowPattern();
                    VERIFY_IS_NOT_NULL(pattern);
                    windowProvider = dynamic_cast<xaml_automation::Provider::IWindowProvider^>(pattern);
                    VERIFY_IS_NOT_NULL(windowProvider);

                    // Read twice: the answers are stable.
                    for (int read = 0; read < 2; ++read)
                    {
                        VERIFY_IS_TRUE(windowProvider->IsModal);
                        VERIFY_IS_TRUE(windowProvider->IsTopmost);
                    }
                    VERIFY_IS_FALSE(windowProvider->Maximizable);
                    VERIFY_IS_FALSE(windowProvider->Minimizable);
                    VERIFY_ARE_EQUAL(xaml_automation::WindowInteractionState::Running, windowProvider->InteractionState);
                    VERIFY_ARE_EQUAL(xaml_automation::WindowVisualState::Normal, windowProvider->VisualState);
                });
                VERIFY_IS_NOT_NULL(windowProvider);

                LOG_OUTPUT(L"Off the UI thread every IWindowProvider member fails with RPC_E_WRONG_THREAD.");
                VERIFY_THROWS_SPECIFIC_WINRT((void)windowProvider->IsModal, Platform::Exception^, IsWrongThread);
                VERIFY_THROWS_SPECIFIC_WINRT((void)windowProvider->IsTopmost, Platform::Exception^, IsWrongThread);
                VERIFY_THROWS_SPECIFIC_WINRT((void)windowProvider->Maximizable, Platform::Exception^, IsWrongThread);
                VERIFY_THROWS_SPECIFIC_WINRT((void)windowProvider->Minimizable, Platform::Exception^, IsWrongThread);
                VERIFY_THROWS_SPECIFIC_WINRT((void)windowProvider->InteractionState, Platform::Exception^, IsWrongThread);
                VERIFY_THROWS_SPECIFIC_WINRT((void)windowProvider->VisualState, Platform::Exception^, IsWrongThread);
                VERIFY_THROWS_SPECIFIC_WINRT(windowProvider->Close(), Platform::Exception^, IsWrongThread);
                VERIFY_THROWS_SPECIFIC_WINRT(windowProvider->SetVisualState(xaml_automation::WindowVisualState::Normal), Platform::Exception^, IsWrongThread);
                VERIFY_THROWS_SPECIFIC_WINRT((void)windowProvider->WaitForInputIdle(0), Platform::Exception^, IsWrongThread);

                RunOnUIThread([&]()
                {
                    // The rejected off-thread calls left the pane as it was.
                    VERIFY_IS_TRUE(splitView->IsPaneOpen);

                    // On the UI thread the calls succeed. What they do to the pane is not part of the pattern's
                    // contract for a pane, so only their success is checked; the WaitForInputIdle result is logged.
                    bool callsSucceeded = false;
                    try
                    {
                        const bool idleAfterZero = windowProvider->WaitForInputIdle(0);
                        const bool idleAfterWait = windowProvider->WaitForInputIdle(100);
                        LOG_OUTPUT(L"WaitForInputIdle returned %d and %d.", idleAfterZero, idleAfterWait);
                        windowProvider->SetVisualState(xaml_automation::WindowVisualState::Normal);
                        windowProvider->SetVisualState(xaml_automation::WindowVisualState::Maximized);
                        windowProvider->SetVisualState(xaml_automation::WindowVisualState::Minimized);
                        windowProvider->Close();
                        callsSucceeded = true;
                    }
                    catch (Platform::Exception^ ex)
                    {
                        LOG_OUTPUT(L"IWindowProvider call failed: 0x%08x", ex->HResult);
                    }
                    VERIFY_IS_TRUE(callsSucceeded);
                });
                TestServices::WindowHelper->WaitForIdle();

                if (testCase.displayMode == xaml_controls::SplitViewDisplayMode::Overlay)
                {
                    LOG_OUTPUT(L"The Window pattern follows the display mode of an open pane.");
                    RunOnUIThread([&]() { splitView->IsPaneOpen = true; });
                    TestServices::WindowHelper->WaitForIdle();
                    RunOnUIThread([&]()
                    {
                        VERIFY_IS_TRUE(splitView->IsPaneOpen);
                        VERIFY_IS_NOT_NULL(windowPattern());
                        splitView->DisplayMode = xaml_controls::SplitViewDisplayMode::Inline;
                    });
                    TestServices::WindowHelper->WaitForIdle();
                    RunOnUIThread([&]()
                    {
                        VERIFY_IS_TRUE(splitView->IsPaneOpen);
                        VERIFY_IS_NULL(windowPattern());
                        splitView->DisplayMode = xaml_controls::SplitViewDisplayMode::Overlay;
                    });
                    TestServices::WindowHelper->WaitForIdle();
                    RunOnUIThread([&]()
                    {
                        VERIFY_IS_TRUE(splitView->IsPaneOpen);
                        VERIFY_IS_NOT_NULL(windowPattern());
                    });
                }
            }

            LOG_OUTPUT(L"After the pane closes it exposes no Window pattern.");
            bool wasOpen = false;
            RunOnUIThread([&]()
            {
                wasOpen = splitView->IsPaneOpen;
                splitView->IsPaneOpen = false;
            });
            if (wasOpen)
            {
                closedEvent->WaitForDefault();
            }
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(splitView->IsPaneOpen);
                VERIFY_IS_NULL(windowPattern());
            });
        }
    }

} } } } } }
