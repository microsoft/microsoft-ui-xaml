// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsPresenterLogicalScrollPaddingIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;
namespace automation = ::Microsoft::UI::Xaml::Automation;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        // Null (after a failed VERIFY) when the ScrollViewer exposes no scroll pattern; callers must bail.
        automation::Provider::IScrollProvider^ GetScrollProvider(xaml_controls::ScrollViewer^ sv)
        {
            automation::Provider::IScrollProvider^ provider = nullptr;
            RunOnUIThread([&]()
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(sv);
                provider = peer ? dynamic_cast<automation::Provider::IScrollProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Scroll)) : nullptr;
            });
            VERIFY_IS_NOT_NULL(provider);
            return provider;
        }

        // Line scroll through the ScrollViewer's automation peer (ScrollViewer::LineUp/LineDown -> the ItemsPresenter).
        void ScrollLine(automation::Provider::IScrollProvider^ provider, automation::ScrollAmount vertical, automation::ScrollAmount horizontal = automation::ScrollAmount::NoAmount)
        {
            RunOnUIThread([&]() { provider->Scroll(horizontal, vertical); });
            TestServices::WindowHelper->WaitForIdle();
        }

        // Null (after a failed VERIFY) when the template has no ScrollViewer; callers must bail.
        template <typename T>
        T^ LoadItems(const wchar_t* markup, int count, xaml_controls::ScrollViewer^* sv)
        {
            T^ control = nullptr;
            RunOnUIThread([&]()
            {
                control = safe_cast<T^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
                auto items = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int i = 0; i < count; ++i)
                {
                    items->Append(i);
                }
                control->ItemsSource = items;
                TestServices::WindowHelper->WindowContent = control;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { *sv = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(control); });
            VERIFY_IS_NOT_NULL(*sv);
            return *sv ? control : nullptr;
        }
    }

    bool ItemsPresenterLogicalScrollPaddingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsPresenterLogicalScrollPaddingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemsPresenterLogicalScrollPaddingIntegrationTests::VerticalLineScrollOverHorizontalVirtualizingStackPanelUsesPixelDelta()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ScrollViewer^ sv = nullptr;

        // Horizontal VirtualizingStackPanel of 300px-tall items in a 150px-high ScrollViewer: vertical line scrolls are
        // pixel based (a small pixel step, not an item) and leave the horizontal (logical) offset alone.
        auto itemsControl = LoadItems<xaml_controls::ItemsControl>(
            L"<ItemsControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='300' Height='150' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<ItemsControl.Template><ControlTemplate TargetType='ItemsControl'><ScrollViewer HorizontalScrollMode='Enabled' HorizontalScrollBarVisibility='Hidden' "
            L"VerticalScrollMode='Enabled' VerticalScrollBarVisibility='Hidden'><ItemsPresenter/></ScrollViewer></ControlTemplate></ItemsControl.Template>"
            L"<ItemsControl.ItemsPanel><ItemsPanelTemplate><VirtualizingStackPanel Orientation='Horizontal'/></ItemsPanelTemplate></ItemsControl.ItemsPanel>"
            L"<ItemsControl.ItemTemplate><DataTemplate><Border Width='100' Height='300'/></DataTemplate></ItemsControl.ItemTemplate></ItemsControl>", 10, &sv);
        VERIFY_IS_NOT_NULL(itemsControl);
        if (!itemsControl)
        {
            return;
        }
        auto provider = GetScrollProvider(sv);
        if (!provider)
        {
            return;
        }
        ScrollLine(provider, automation::ScrollAmount::NoAmount, automation::ScrollAmount::SmallIncrement);
        auto before = ReadView(sv);
        LOG_OUTPUT(L"horizontal %.2f scrollable height %.2f", before.horizontalOffset, before.scrollableHeight);
        VERIFY_IS_GREATER_THAN(before.horizontalOffset, 0.0);
        VerifyNear(150, before.scrollableHeight, L"pixel scrollable height");

        // The first line down defines the line size: a small pixel step, well below the 300px item height.
        ScrollLine(provider, automation::ScrollAmount::SmallIncrement);
        auto view = ReadView(sv);
        const double line = view.verticalOffset;
        LOG_OUTPUT(L"line size %.2f", line);
        VERIFY_IS_TRUE(line >= 4.0 && line <= 100.0);
        VerifyNear(before.horizontalOffset, view.horizontalOffset, L"horizontal offset");
        if (line < 4.0 || line > 100.0)
        {
            return;
        }
        // Later lines move by the same step, are clamped at the end of the 150px range and back at 0.
        ScrollLine(provider, automation::ScrollAmount::SmallIncrement);
        view = ReadView(sv);
        VerifyNear(2 * line, view.verticalOffset, L"vertical offset after two lines");
        const int linesToEnd = static_cast<int>(std::ceil(150.0 / line));
        for (int i = 0; i < linesToEnd; ++i)
        {
            ScrollLine(provider, automation::ScrollAmount::SmallIncrement);
        }
        view = ReadView(sv);
        VerifyNear(150, view.verticalOffset, L"vertical offset clamped at the end");
        VerifyNear(before.horizontalOffset, view.horizontalOffset, L"horizontal offset");
        ScrollLine(provider, automation::ScrollAmount::SmallDecrement);
        view = ReadView(sv);
        VerifyNear(150 - line, view.verticalOffset, L"vertical offset one line up from the end");
        for (int i = 0; i < linesToEnd; ++i)
        {
            ScrollLine(provider, automation::ScrollAmount::SmallDecrement);
        }
        view = ReadView(sv);
        VerifyNear(0, view.verticalOffset, L"vertical offset clamped at 0");
        VerifyNear(before.horizontalOffset, view.horizontalOffset, L"horizontal offset");
    }

} } } } } }
