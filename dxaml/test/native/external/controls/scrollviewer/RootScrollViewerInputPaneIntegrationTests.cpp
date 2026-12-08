// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RootScrollViewerInputPaneIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <ScrollingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        // Clears the simulated input pane even when the test exits early.
        auto HideInputPaneOnExit(xaml::XamlRoot^ xamlRoot)
        {
            return wil::scope_exit([xamlRoot]()
            {
                try { TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, wf::Rect(0, 0, 0, 0)); } catch (...) {}
            });
        }

        wf::Rect GetBoundsOnUIThread(xaml::FrameworkElement^ element)
        {
            wf::Rect bounds = {};
            RunOnUIThread([&]() { bounds = ControlHelper::GetBounds(element); });
            return bounds;
        }
    }

    bool RootScrollViewerInputPaneIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RootScrollViewerInputPaneIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RootScrollViewerInputPaneIntegrationTests::ValidateSimulatedInputPaneRepositionsOpenFlyout()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        // The CommandBar registers the XamlRoot's application bar service, which is notified of input pane changes too.
        auto root = LoadContent<xaml_controls::Grid>(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
            L"<CommandBar VerticalAlignment='Top'/>"
            L"<Button Content='Target' HorizontalAlignment='Center' VerticalAlignment='Bottom' Margin='0,0,0,20'>"
            L"<Button.Flyout><Flyout><Border Width='120' Height='100' Background='Red'/></Flyout></Button.Flyout>"
            L"</Button></Grid>");
        VERIFY_IS_NOT_NULL(root);
        if (!root) return;

        xaml_controls::Button^ button = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        xaml::FrameworkElement^ content = nullptr;
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]()
        {
            button = dynamic_cast<xaml_controls::Button^>(root->Children->GetAt(1));
            flyout = button ? dynamic_cast<xaml_controls::Flyout^>(button->Flyout) : nullptr;
            content = flyout ? dynamic_cast<xaml::FrameworkElement^>(flyout->Content) : nullptr;
            xamlRoot = root->XamlRoot;
        });
        VERIFY_IS_NOT_NULL(content);
        VERIFY_IS_NOT_NULL(xamlRoot);
        if (!content || !xamlRoot) return;

        auto openedEvent = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closed);
        openedRegistration.Attach(flyout, [openedEvent]() { openedEvent->Set(); });
        closedRegistration.Attach(flyout, [closedEvent]() { closedEvent->Set(); });
        auto hideFlyoutOnExit = wil::scope_exit([flyout]()
        {
            try { RunOnUIThread([flyout]() { flyout->Hide(); }); } catch (...) {}
        });

        RunOnUIThread([&]() { flyout->ShowAt(button); });
        VERIFY_IS_TRUE(openedEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        const wf::Rect original = GetBoundsOnUIThread(content);

        // The simulated input pane covers y >= 250 (the Flyout content starts below it); hiding it restores the placement.
        wf::Rect shown = {};
        {
            auto hideInputPane = HideInputPaneOnExit(xamlRoot);
            TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, wf::Rect(0, 250, 400, 150));
            TestServices::WindowHelper->WaitForIdle();
            shown = GetBoundsOnUIThread(content);
        }
        TestServices::WindowHelper->WaitForIdle();
        const wf::Rect restored = GetBoundsOnUIThread(content);
        LOG_OUTPUT(L"Flyout content y: original [%.1f, %.1f], shown [%.1f, %.1f], restored [%.1f, %.1f]",
            original.Y, original.Y + original.Height, shown.Y, shown.Y + shown.Height, restored.Y, restored.Y + restored.Height);

        VERIFY_IS_GREATER_THAN(original.Y + original.Height, 250.0f);
        VERIFY_IS_LESS_THAN_OR_EQUAL(shown.Y + shown.Height, 250.5f);
        VERIFY_ARE_EQUAL(original.Height, shown.Height);
        VERIFY_ARE_EQUAL(original.X, shown.X);
        VERIFY_IS_TRUE(ControlHelper::AreClose(wf::Point(original.X, original.Y), wf::Point(restored.X, restored.Y), 1.0f));
        VERIFY_ARE_EQUAL(original.Height, restored.Height);
        VERIFY_IS_FALSE(closedEvent->HasFired());

        hideFlyoutOnExit.release();
        RunOnUIThread([&]() { flyout->Hide(); });
        VERIFY_IS_TRUE(closedEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
    }

} } } } } }
