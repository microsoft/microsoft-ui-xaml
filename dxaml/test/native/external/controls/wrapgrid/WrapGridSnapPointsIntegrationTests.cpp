// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WrapGridSnapPointsIntegrationTests.h"

#include <collection.h>
#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace WrapGrid {

    namespace
    {
        struct SnapEventLog
        {
            int horizontal = 0;
            int vertical = 0;
            int secondVertical = 0;
            int foreignSenders = 0;
        };

        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (!first || !second)
            {
                return false;
            }
            Microsoft::WRL::ComPtr<IUnknown> a;
            Microsoft::WRL::ComPtr<IUnknown> b;
            return SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&a)))
                && SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&b)))
                && a.Get() == b.Get();
        }

        // Counts one snap points changed event and checks that the WrapGrid raised it. The grid is held weakly so the
        // handler does not keep it alive.
        wf::EventHandler<Platform::Object^>^ MakeCounter(std::shared_ptr<SnapEventLog> log, int SnapEventLog::* counter, xaml_controls::WrapGrid^ grid)
        {
            Platform::WeakReference weakGrid(grid);
            return ref new wf::EventHandler<Platform::Object^>([log, counter, weakGrid](Platform::Object^ sender, Platform::Object^)
            {
                ++((*log).*counter);
                if (!AreSameObject(sender, weakGrid.Resolve<xaml_controls::WrapGrid>()))
                {
                    ++log->foreignSenders;
                }
            });
        }
    }

    bool WrapGridSnapPointsIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WrapGridSnapPointsIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WrapGridSnapPointsIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void WrapGridSnapPointsIntegrationTests::VerifyWrapGridSnapPointsChangedNotifications()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        // Orientation='Horizontal' fills rows and scrolls vertically: the scrolling (physical) orientation is Vertical.
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int i = 0; i < 30; ++i)
        {
            items->Append(ref new Platform::String((L"i" + std::to_wstring(i)).c_str()));
        }
        xaml_controls::ItemsControl^ host = nullptr;
        xaml_controls::WrapGrid^ grid = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            host = safe_cast<xaml_controls::ItemsControl^>(xaml_markup::XamlReader::Load(
                L"<ItemsControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ItemsControl.Template><ControlTemplate TargetType='ItemsControl'>"
                L"    <ScrollViewer HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Auto' HorizontalScrollMode='Enabled' VerticalScrollMode='Enabled'><ItemsPresenter/></ScrollViewer>"
                L"  </ControlTemplate></ItemsControl.Template>"
                L"  <ItemsControl.ItemsPanel><ItemsPanelTemplate><WrapGrid Orientation='Horizontal' MaximumRowsOrColumns='4' ItemWidth='40' ItemHeight='40'/></ItemsPanelTemplate></ItemsControl.ItemsPanel>"
                L"  <ItemsControl.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ItemsControl.ItemTemplate>"
                L"</ItemsControl>"));
            host->ItemsSource = items;
            loadedRegistration.Attach(host, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = host;
        });
        VERIFY_IS_TRUE(loadedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            grid = dynamic_cast<xaml_controls::WrapGrid^>(host->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(grid);
        });
        if (!grid)
        {
            return;
        }

        // Must run on the UI thread. Interval of the regular snap points (Near alignment; the grid has no margin).
        auto interval = [&](xaml_controls::Orientation orientation)
        {
            float offset = -1;
            const float result = grid->GetRegularSnapPoints(orientation, xaml_primitives::SnapPointsAlignment::Near, &offset);
            LOG_OUTPUT(L"Regular snap points for orientation %d: offset %.2f, interval %.2f", static_cast<int>(orientation), offset, result);
            VERIFY_ARE_EQUAL(0.0f, offset);
            return result;
        };
        auto log = std::make_shared<SnapEventLog>();
        auto change = [&](const std::function<void()>& action, int horizontal, int vertical, int secondVertical)
        {
            RunOnUIThread([&]() { action(); });
            TestServices::WindowHelper->WaitForIdle();
            LOG_OUTPUT(L"Events: horizontal %d, vertical %d, second vertical %d", log->horizontal, log->vertical, log->secondVertical);
            VERIFY_ARE_EQUAL(horizontal, log->horizontal);
            VERIFY_ARE_EQUAL(vertical, log->vertical);
            VERIFY_ARE_EQUAL(secondVertical, log->secondVertical);
            VERIFY_ARE_EQUAL(0, log->foreignSenders);
        };

        wf::EventRegistrationToken horizontalToken = {};
        wf::EventRegistrationToken verticalToken = {};
        wf::EventRegistrationToken secondVerticalToken = {};
        // Subscribe before any snap point query: subscribing alone arms the notification.
        RunOnUIThread([&]()
        {
            verticalToken = grid->VerticalSnapPointsChanged += MakeCounter(log, &SnapEventLog::vertical, grid);
            horizontalToken = grid->HorizontalSnapPointsChanged += MakeCounter(log, &SnapEventLog::horizontal, grid);
        });
        change([]() {}, 0, 0, 0);

        // Item size changes along the scrolling direction raise one vertical notification each; querying re-arms it.
        change([&]() { grid->ItemHeight = 50; }, 0, 1, 0);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(grid->AreVerticalSnapPointsRegular);
            VERIFY_IS_FALSE(grid->AreHorizontalSnapPointsRegular);
            VERIFY_ARE_EQUAL(50.0f, interval(xaml_controls::Orientation::Vertical));
            VERIFY_ARE_EQUAL(0.0f, interval(xaml_controls::Orientation::Horizontal));
            // No irregular snap points (null and empty are both accepted).
            auto irregular = grid->GetIrregularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Near);
            VERIFY_IS_TRUE(!irregular || irregular->Size == 0);
        });
        change([&]() { grid->ItemHeight = 50; }, 0, 1, 0);
        change([&]() { grid->ItemHeight = 60; }, 0, 2, 0);
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(60.0f, interval(xaml_controls::Orientation::Vertical)); });

        // Without a query in between, a second change raises no further notification; the next query re-arms it.
        change([&]() { grid->ItemHeight = 65; }, 0, 3, 0);
        change([&]() { grid->ItemHeight = 70; }, 0, 3, 0);
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(70.0f, interval(xaml_controls::Orientation::Vertical)); });

        // Switching to horizontal scrolling invalidates the vertical snap points.
        change([&]() { grid->Orientation = xaml_controls::Orientation::Vertical; }, 0, 4, 0);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(grid->AreHorizontalSnapPointsRegular);
            VERIFY_IS_FALSE(grid->AreVerticalSnapPointsRegular);
            VERIFY_ARE_EQUAL(40.0f, interval(xaml_controls::Orientation::Horizontal));
        });
        change([&]() { grid->ItemWidth = 70; }, 1, 4, 0);
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(70.0f, interval(xaml_controls::Orientation::Horizontal)); });

        // Switching back invalidates the horizontal snap points.
        change([&]() { grid->Orientation = xaml_controls::Orientation::Horizontal; }, 2, 4, 0);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(70.0f, interval(xaml_controls::Orientation::Vertical));
            grid->HorizontalSnapPointsChanged -= horizontalToken;
            secondVerticalToken = grid->VerticalSnapPointsChanged += MakeCounter(log, &SnapEventLog::secondVertical, grid);
            grid->VerticalSnapPointsChanged -= verticalToken;
        });

        // Notifications continue while one vertical handler remains.
        change([&]() { grid->ItemHeight = 45; }, 2, 4, 1);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(45.0f, interval(xaml_controls::Orientation::Vertical));
            grid->VerticalSnapPointsChanged -= secondVerticalToken;
        });
        change([&]() { grid->ItemHeight = 55; grid->ItemWidth = 35; }, 2, 4, 1);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(55.0f, interval(xaml_controls::Orientation::Vertical));
            grid = nullptr;
            host = nullptr;
        });
    }

    void WrapGridSnapPointsIntegrationTests::VerifyWrapGridSnapPointsChangedWithoutScrollHost()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        // No ScrollViewer: nothing but the test ever asks this WrapGrid for its snap points.
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int i = 0; i < 12; ++i)
        {
            items->Append(ref new Platform::String((L"i" + std::to_wstring(i)).c_str()));
        }
        xaml_controls::ItemsControl^ host = nullptr;
        xaml_controls::WrapGrid^ grid = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            host = safe_cast<xaml_controls::ItemsControl^>(xaml_markup::XamlReader::Load(
                L"<ItemsControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ItemsControl.Template><ControlTemplate TargetType='ItemsControl'><ItemsPresenter/></ControlTemplate></ItemsControl.Template>"
                L"  <ItemsControl.ItemsPanel><ItemsPanelTemplate><WrapGrid Orientation='Horizontal' MaximumRowsOrColumns='4' ItemWidth='40' ItemHeight='40'/></ItemsPanelTemplate></ItemsControl.ItemsPanel>"
                L"  <ItemsControl.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ItemsControl.ItemTemplate>"
                L"</ItemsControl>"));
            host->ItemsSource = items;
            loadedRegistration.Attach(host, [loadedEvent]() { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = host;
        });
        VERIFY_IS_TRUE(loadedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();

        auto log = std::make_shared<SnapEventLog>();
        wf::EventRegistrationToken verticalToken = {};
        RunOnUIThread([&]()
        {
            grid = dynamic_cast<xaml_controls::WrapGrid^>(host->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(grid);
            if (grid)
            {
                // Subscribing is the first snap point request the panel sees.
                verticalToken = grid->VerticalSnapPointsChanged += MakeCounter(log, &SnapEventLog::vertical, grid);
            }
        });
        if (!grid)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, log->vertical);

        LOG_OUTPUT(L"A layout pass that does not change the item size raises no notification.");
        RunOnUIThread([&]()
        {
            items->Append(ref new Platform::String(L"i12"));
            grid->InvalidateMeasure();
            grid->InvalidateArrange();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_NOT_NULL(host->ContainerFromIndex(12)); });
        VERIFY_ARE_EQUAL(0, log->vertical);

        LOG_OUTPUT(L"The first item height change after subscribing raises one vertical notification.");
        RunOnUIThread([&]() { grid->ItemHeight = 50; });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1, log->vertical);
        VERIFY_ARE_EQUAL(0, log->foreignSenders);

        RunOnUIThread([&]()
        {
            float offset = -1;
            VERIFY_ARE_EQUAL(50.0f, grid->GetRegularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Near, &offset));
            VERIFY_ARE_EQUAL(0.0f, offset);
            grid->VerticalSnapPointsChanged -= verticalToken;
            grid = nullptr;
            host = nullptr;
        });
    }

} } } } } }