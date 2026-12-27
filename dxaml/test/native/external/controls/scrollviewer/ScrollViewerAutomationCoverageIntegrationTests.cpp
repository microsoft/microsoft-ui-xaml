// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerAutomationCoverageIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ScrollingCoverageTestHelpers.h>
#include <functional>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
namespace sh = ::Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
namespace automation = ::Microsoft::UI::Xaml::Automation;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        // Documented UIA error codes (ElementNotEnabledException / InvalidOperationException).
        const HRESULT c_elementNotEnabled = static_cast<HRESULT>(0x80040200);
        const HRESULT c_invalidOperation = static_cast<HRESULT>(0x80131509);
    }

    bool ScrollViewerAutomationCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerAutomationCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerAutomationCoverageIntegrationTests::ValidateScrollProviderRejectsInvalidRequests()
    {
        TestCleanupWrapper cleanup;
        // Vertically scrollable only: 150x600 content, horizontal scrolling disabled, 200x200 viewport (ScrollableHeight 400).
        auto scrollViewer = sh::LoadContent<xaml_controls::ScrollViewer>(
            L"<ScrollViewer xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='200' Height='200' HorizontalAlignment='Left' "
            L"VerticalAlignment='Top' HorizontalScrollBarVisibility='Disabled' VerticalScrollBarVisibility='Auto'>"
            L"<Rectangle Width='150' Height='600' HorizontalAlignment='Left' Fill='Red'/></ScrollViewer>");
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }

        automation::Provider::IScrollProvider^ provider = nullptr;
        double noScroll = 0;
        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scrollViewer);
            provider = peer ? dynamic_cast<automation::Provider::IScrollProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Scroll)) : nullptr;
            noScroll = automation::ScrollPatternIdentifiers::NoScroll;
        });
        VERIFY_IS_NOT_NULL(provider);
        VERIFY_ARE_EQUAL(-1.0, noScroll);
        if (!provider)
        {
            return;
        }

        using Amount = automation::ScrollAmount;
        const auto unknown = static_cast<Amount>(42);
        struct Request { const wchar_t* name; std::function<void()> call; HRESULT hr; double horizontal; double vertical; };
        const Request requests[] =
        {
            { L"vertical 25%", [&]() { provider->SetScrollPercent(noScroll, 25); }, S_OK, 0, 100 },
            { L"line right (not scrollable)", [&]() { provider->Scroll(Amount::SmallIncrement, Amount::NoAmount); }, c_invalidOperation, 0, 100 },
            { L"unknown vertical amount", [&]() { provider->Scroll(Amount::NoAmount, unknown); }, c_invalidOperation, 0, 100 },
            { L"horizontal 50% (not scrollable)", [&]() { provider->SetScrollPercent(50, noScroll); }, c_invalidOperation, 0, 100 },
            { L"vertical 150%", [&]() { provider->SetScrollPercent(noScroll, 150); }, E_INVALIDARG, 0, 100 },
            { L"vertical -5%", [&]() { provider->SetScrollPercent(noScroll, -5); }, E_INVALIDARG, 0, 100 },
            { L"vertical 100%", [&]() { provider->SetScrollPercent(noScroll, 100); }, S_OK, 0, 400 },
            { L"vertical 0%", [&]() { provider->SetScrollPercent(noScroll, 0); }, S_OK, 0, 0 },
            { L"make horizontally scrollable", [&]()
                {
                    scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
                    safe_cast<xaml::FrameworkElement^>(scrollViewer->Content)->Width = 600;
                }, S_OK, 0, 0 },
            { L"horizontal 50%", [&]() { provider->SetScrollPercent(50, noScroll); }, S_OK, 200, 0 },
            { L"horizontal 150%", [&]() { provider->SetScrollPercent(150, noScroll); }, E_INVALIDARG, 200, 0 },
            { L"unknown horizontal amount", [&]() { provider->Scroll(unknown, Amount::NoAmount); }, c_invalidOperation, 200, 0 },
            { L"make vertically not scrollable", [&]() { safe_cast<xaml::FrameworkElement^>(scrollViewer->Content)->Height = 150; }, S_OK, 200, 0 },
            { L"line down (not scrollable)", [&]() { provider->Scroll(Amount::NoAmount, Amount::SmallIncrement); }, c_invalidOperation, 200, 0 },
            { L"disable", [&]() { scrollViewer->IsEnabled = false; }, S_OK, 200, 0 },
            { L"line down (disabled)", [&]() { provider->Scroll(Amount::NoAmount, Amount::SmallIncrement); }, c_elementNotEnabled, 200, 0 },
            { L"vertical 50% (disabled)", [&]() { provider->SetScrollPercent(noScroll, 50); }, c_elementNotEnabled, 200, 0 },
        };
        for (const auto& request : requests)
        {
            HRESULT hr = S_OK;
            RunOnUIThread([&]()
            {
                try { request.call(); }
                catch (Platform::Exception^ e) { hr = e->HResult; }
            });
            TestServices::WindowHelper->WaitForIdle();
            const auto view = sh::ReadView(scrollViewer);
            LOG_OUTPUT(L"%s: hr=0x%08x offsets (%f, %f).", request.name, hr, view.horizontalOffset, view.verticalOffset);
            VERIFY_ARE_EQUAL(request.hr, hr);
            VERIFY_ARE_EQUAL(request.horizontal, view.horizontalOffset);
            VERIFY_ARE_EQUAL(request.vertical, view.verticalOffset);
        }
    }

} } } } } }
