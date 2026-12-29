// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PageIntegrationTests.h"

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

#include "FileLoader.h"
#include "WUCRenderingScopeGuard.h"
#include <HostingCoverageTestHelpers.h>
#include <RuntimeEnabledFeatureOverride.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace Microsoft::UI::Xaml::Media;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Page {

    bool PageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void PageIntegrationTests::CanInstantiate()
    {
        Generic::DependencyObjectTests<xaml_controls::Page>::CanInstantiate();
    }

    void PageIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        Generic::FrameworkElementTests<xaml_controls::Page>::CanEnterAndLeaveLiveTree();
    }

    void PageIntegrationTests::CanGetAndSetProperties()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]()
        {
            auto page = ref new xaml_controls::Page();
            auto commandBar = ref new xaml_controls::CommandBar();

            //NavigationCacheMode
            VERIFY_IS_TRUE(page->NavigationCacheMode == xaml_navigation::NavigationCacheMode::Disabled);
            page->NavigationCacheMode = xaml_navigation::NavigationCacheMode::Required;
            VERIFY_IS_TRUE(page->NavigationCacheMode == xaml_navigation::NavigationCacheMode::Required);
            page->NavigationCacheMode = xaml_navigation::NavigationCacheMode::Enabled;
            VERIFY_IS_TRUE(page->NavigationCacheMode == xaml_navigation::NavigationCacheMode::Enabled);

            //BottomAppBar
            VERIFY_IS_NULL(page->BottomAppBar);
            page->BottomAppBar = commandBar;
            VERIFY_ARE_EQUAL(page->BottomAppBar, commandBar);
        });
    }

    void PageIntegrationTests::CanGetAndSetDesktopOnlyProperties()
    {
        RunOnUIThread([&]()
        {
            auto page = ref new xaml_controls::Page();
            auto appBar = ref new xaml_controls::AppBar();

            //TopAppBar
            VERIFY_IS_NULL(page->TopAppBar);
            page->TopAppBar = appBar;
            VERIFY_ARE_EQUAL(page->TopAppBar, appBar);
        });
    }

    void PageIntegrationTests::LayoutToLayoutBoundsTest()
    {
        TestCleanupWrapper cleanup;

        auto rootPage = safe_cast<xaml_controls::Page^>(LoadXamlFileOnUIThread(GetPackageFolder() + L"resources\\native\\controls\\Page\\PageLayoutToWindowBoundsTest.xaml"));
        VERIFY_IS_NOT_NULL(rootPage);

        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Page, Loaded);

        RunOnUIThread([&]()
        {
            loadedRegistration.Attach(rootPage,
                ref new xaml::RoutedEventHandler([loadedEvent](Platform::Object^ sender, xaml::RoutedEventArgs^ args)
            {
                loadedEvent->Set();
            }));

            TestServices::WindowHelper->WindowContent = rootPage;
        });

        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        ValidateRectanglePlacement(rootPage);
        ValidateToolTipPlacement(rootPage);
    }

    void PageIntegrationTests::LayoutUpdateTriggeredByCoreWindowResize()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Page^ page = nullptr;
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Page, Loaded);
        auto layoutRegistration = CreateSafeEventRegistration(xaml_controls::Page, LayoutUpdated);
        auto loadedEvent = std::make_shared<Event>();
        auto layoutEvent = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            page = TestServices::WindowHelper->SetupSimulatedAppPage();
            loadedRegistration.Attach(page, [loadedEvent]() { loadedEvent->Set(); });

            layoutRegistration.Attach(page, ref new wf::EventHandler<Platform::Object^>([layoutEvent](Platform::Object^, Platform::Object^)
            {
                layoutEvent->Set();
            }));
        });

        loadedEvent->WaitForDefault();
        layoutEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        // We need to wait until the window is active before we can set its size. However, there's no way to
        // explicitly wait for that to happen. As such, we'll just sleep for a second to ensure that it has
        // enough time to become active.
        Sleep(1000);

        //Reduce window size
        TestServices::WindowHelper->SetDesktopWindowSize(400, 400);
        layoutEvent->WaitForDefault();

        //increase window size
        TestServices::WindowHelper->MaximizeDesktopWindow();
        layoutEvent->WaitForDefault();

        TestServices::WindowHelper->WaitForIdle();
    }

    void PageIntegrationTests::ValidatePageStackEntryCollectionBehavior()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Frame^ frame = nullptr;

        Microsoft::UI::Xaml::Navigation::PageStackEntry^ backwardStackEntry = nullptr;
        Microsoft::UI::Xaml::Navigation::PageStackEntry^ forwardStackEntry = nullptr;

        Microsoft::UI::Xaml::Media::Animation::CommonNavigationTransitionInfo^ commonNTI = nullptr;

        wxaml_interop::TypeName pageType = { L"Microsoft.UI.Xaml.Controls.Page", wxaml_interop::TypeKind::Primitive };

        RunOnUIThread([&]()
        {
            frame = ref new xaml_controls::Frame();
            TestServices::WindowHelper->WindowContent = frame;
        });

        TestServices::WindowHelper->WaitForIdle();

        //Navigate three times with a slide transition then go back one with a common transition, this will give us a PageStackEntry in the ForwardStack and the BackStack
        RunOnUIThread([&]()
        {
            frame->Navigate(pageType);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            frame->Navigate(pageType);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            frame->Navigate(pageType);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            frame->GoBack(commonNTI);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            //Verify both stacks are the right size.
            VERIFY_IS_TRUE(frame->BackStack->Size == 1);
            VERIFY_IS_TRUE(frame->ForwardStack->Size == 1);

            forwardStackEntry = frame->ForwardStack->GetAt(frame->ForwardStack->Size - 1);
            backwardStackEntry = frame->BackStack->GetAt(frame->BackStack->Size - 1);

            //Add onto backstack
            frame->BackStack->Append(backwardStackEntry);
            VERIFY_IS_TRUE(frame->BackStack->Size == 2);
            VERIFY_IS_TRUE(frame->BackStack->GetAt(1) == backwardStackEntry);

            //Change the new entry
            frame->BackStack->SetAt(1, forwardStackEntry);
            VERIFY_IS_TRUE(frame->BackStack->Size == 2);
            VERIFY_IS_TRUE(frame->BackStack->GetAt(1) == forwardStackEntry);

            //Insert between the two entries
            frame->BackStack->InsertAt(1, backwardStackEntry);
            VERIFY_IS_TRUE(frame->BackStack->Size == 3);
            VERIFY_IS_TRUE(frame->BackStack->GetAt(1) == backwardStackEntry);
            VERIFY_IS_TRUE(frame->BackStack->GetAt(2) == forwardStackEntry);

            //Remove from between the two entries
            frame->BackStack->RemoveAt(1);
            VERIFY_IS_TRUE(frame->BackStack->Size == 2);
            VERIFY_IS_TRUE(frame->BackStack->GetAt(1) == forwardStackEntry);

            //Remove from end of backstack
            frame->BackStack->RemoveAtEnd();
            VERIFY_IS_TRUE(frame->BackStack->Size == 1);

            //Append a few items
            frame->BackStack->Append(backwardStackEntry);
            frame->BackStack->Append(backwardStackEntry);
            frame->BackStack->Append(backwardStackEntry);
            VERIFY_IS_TRUE(frame->BackStack->Size == 4);

            //Clear the backstack
            frame->BackStack->Clear();
            VERIFY_IS_TRUE(frame->BackStack->Size == 0);
        });
    }

    void PageIntegrationTests::PageRendersBackgroundCommon()
    {
        const auto& windowHelper = TestServices::WindowHelper;
        const auto& utilities = TestServices::Utilities;

        WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

        xaml_controls::Page^ page = nullptr;
        RunOnUIThread([&]()
        {
            page = ref new xaml_controls::Page();
            page->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            windowHelper->WindowContent = page;
        });
        windowHelper->WaitForIdle();
        utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"Empty");

        RunOnUIThread([&]()
        {
            page->Content = ref new xaml_controls::Grid();
        });
        windowHelper->WaitForIdle();
        utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"Default");

        RunOnUIThread([&]()
        {
            page->Width = 100;
            page->Height = 100;
        });
        windowHelper->WaitForIdle();
        utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"Explicit");
    }

    void PageIntegrationTests::PageRendersBackground()
    {
        PageRendersBackgroundCommon();
    }

    void PageIntegrationTests::VerifyFullWindowPageLaidOutToWindowBoundsTracksResize()
    {
        TestCleanupWrapper cleanup;

#ifndef DBG
        WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped,
            L"Only debug builds of Microsoft.UI.Xaml.dll honor the ShrinkApplicationViewVisibleBounds feature.");
#else
        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });

        // The page is the content of a desktop Window owned by the test, so it is associated with a Window.
        ScopedDesktopWindow window;
        xaml_controls::Page^ page = nullptr;
        xaml_controls::Border^ child = nullptr;
        xaml_controls::CommandBar^ topAppBar = nullptr;
        xaml_controls::CommandBar^ bottomAppBar = nullptr;
        xaml::XamlRoot^ xamlRoot = nullptr;
        wf::EventRegistrationToken changedToken = {};
        auto changedCount = std::make_shared<int>(0);
        auto releaseContent = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (xamlRoot != nullptr && changedToken.Value != 0)
                    {
                        xamlRoot->Changed -= changedToken;
                    }
                    xamlRoot = nullptr;
                    page = nullptr;
                    child = nullptr;
                    topAppBar = nullptr;
                    bottomAppBar = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the page on the UI thread failed.");
            }
        });
        // In debug builds this feature lays pages out to the window bounds; the destructor restores its previous state.
        RuntimeEnabledFeatureOverride layoutToWindowBounds;

        struct Layout
        {
            int pageWidth = -1;
            int pageHeight = -1;
            int childX = -1;
            int childY = -1;
            int childWidth = -1;
            int childHeight = -1;
            int childDesiredHeight = -1;
            int topHeight = -1;
            int bottomHeight = -1;
            int rootWidth = -1;
            int rootHeight = -1;
            int changedCount = -1;
        };
        auto readLayout = [&](const wchar_t* label)
        {
            Layout layout;
            RunOnUIThread([&]()
            {
                const auto origin = child->TransformToVisual(page)->TransformPoint(wf::Point(0, 0));
                layout.pageWidth = static_cast<int>(page->ActualWidth);
                layout.pageHeight = static_cast<int>(page->ActualHeight);
                layout.childX = static_cast<int>(origin.X);
                layout.childY = static_cast<int>(origin.Y);
                layout.childWidth = static_cast<int>(child->ActualWidth);
                layout.childHeight = static_cast<int>(child->ActualHeight);
                layout.childDesiredHeight = static_cast<int>(child->DesiredSize.Height);
                layout.topHeight = static_cast<int>(topAppBar->ActualHeight);
                layout.bottomHeight = static_cast<int>(bottomAppBar->ActualHeight);
                layout.rootWidth = static_cast<int>(xamlRoot->Size.Width);
                layout.rootHeight = static_cast<int>(xamlRoot->Size.Height);
                layout.changedCount = *changedCount;
            });
            LOG_OUTPUT(L"%s: page %dx%d, child at (%d,%d) %dx%d (desired height %d), app bars %d/%d, XamlRoot %dx%d, XamlRoot.Changed %d", label,
                layout.pageWidth, layout.pageHeight, layout.childX, layout.childY, layout.childWidth, layout.childHeight, layout.childDesiredHeight,
                layout.topHeight, layout.bottomHeight, layout.rootWidth, layout.rootHeight, layout.changedCount);
            return layout;
        };

        HRESULT activateResult = E_FAIL;
        RunOnUIThread([&]()
        {
            window.Create();
            page = ref new xaml_controls::Page();
            child = ref new xaml_controls::Border();
            // Taller than any window here, so the Border's desired height is the height the page offered it when it was last measured.
            auto tallContent = ref new xaml_shapes::Rectangle();
            tallContent->Height = 1000;
            child->Child = tallContent;
            page->Content = child;
            topAppBar = ref new xaml_controls::CommandBar();
            topAppBar->Content = L"Top";
            page->TopAppBar = topAppBar;
            bottomAppBar = ref new xaml_controls::CommandBar();
            bottomAppBar->Content = L"Bottom";
            page->BottomAppBar = bottomAppBar;
            window->Content = page;
            activateResult = CallAndGetHResult([&]() { window->Activate(); });
        });
        VERIFY_SUCCEEDED(activateResult);
        VERIFY_IS_TRUE(WaitForUICondition([&]()
        {
            return page->XamlRoot != nullptr && page->ActualHeight > 0 && child->ActualHeight > 0 && topAppBar->ActualHeight > 0 && bottomAppBar->ActualHeight > 0;
        }, L"the page and its app bars to be laid out"));
        RunOnUIThread([&]()
        {
            xamlRoot = page->XamlRoot;
            changedToken = xamlRoot->Changed += ref new wf::TypedEventHandler<xaml::XamlRoot^, xaml::XamlRootChangedEventArgs^>(
                [changedCount](xaml::XamlRoot^, xaml::XamlRootChangedEventArgs^) { ++*changedCount; });
        });

        // A full-window page keeps its content clear of its closed app bars.
        const Layout initial = readLayout(L"Initial");
        VERIFY_ARE_EQUAL(initial.rootWidth, initial.pageWidth);
        VERIFY_ARE_EQUAL(initial.rootHeight, initial.pageHeight);
        VERIFY_ARE_EQUAL(0, initial.childX);
        VERIFY_ARE_EQUAL(initial.topHeight, initial.childY);
        VERIFY_ARE_EQUAL(initial.pageWidth, initial.childWidth);
        VERIFY_ARE_EQUAL(initial.pageHeight - initial.topHeight - initial.bottomHeight, initial.childHeight);

        // Laid out to the window bounds, the content fills the whole page, app bars included.
        layoutToWindowBounds.Initialize(RuntimeFeatureBehavior::RuntimeEnabledFeature::ShrinkApplicationViewVisibleBounds, true);
        RunOnUIThread([&]() { page->InvalidateMeasure(); });
        VERIFY_IS_TRUE(WaitForUICondition([&]() { return child->ActualHeight == page->ActualHeight; }, L"the content to fill the page"));
        const Layout toWindowBounds = readLayout(L"Laid out to the window bounds");
        VERIFY_ARE_EQUAL(0, toWindowBounds.childX);
        VERIFY_ARE_EQUAL(0, toWindowBounds.childY);
        VERIFY_ARE_EQUAL(toWindowBounds.pageWidth, toWindowBounds.childWidth);
        VERIFY_ARE_EQUAL(toWindowBounds.pageHeight, toWindowBounds.childHeight);

        // Resizing the window changes the XamlRoot; the page follows the new size and still fills it.
        HRESULT resizeResult = E_FAIL;
        RunOnUIThread([&]() { resizeResult = CallAndGetHResult([&]() { window->AppWindow->ResizeClient({ 520, 400 }); }); });
        VERIFY_SUCCEEDED(resizeResult);
        VERIFY_IS_TRUE(WaitForUICondition([&]()
        {
            return static_cast<int>(page->ActualWidth) != toWindowBounds.pageWidth
                && static_cast<int>(page->ActualWidth) == static_cast<int>(xamlRoot->Size.Width)
                && static_cast<int>(page->ActualHeight) == static_cast<int>(xamlRoot->Size.Height);
        }, L"the page to take the new window size"));
        TestServices::WindowHelper->WaitForIdle();
        const Layout resized = readLayout(L"Resized");
        VERIFY_IS_GREATER_THAN(resized.changedCount, toWindowBounds.changedCount);
        VERIFY_ARE_EQUAL(resized.rootWidth, resized.pageWidth);
        VERIFY_ARE_EQUAL(resized.rootHeight, resized.pageHeight);
        VERIFY_ARE_EQUAL(0, resized.childY);
        VERIFY_ARE_EQUAL(resized.pageWidth, resized.childWidth);
        VERIFY_ARE_EQUAL(resized.pageHeight, resized.childHeight);

        // Back to the visible bounds, the content is clear of the app bars again.
        layoutToWindowBounds.Initialize(RuntimeFeatureBehavior::RuntimeEnabledFeature::ShrinkApplicationViewVisibleBounds, false);
        RunOnUIThread([&]() { page->InvalidateMeasure(); });
        VERIFY_IS_TRUE(WaitForUICondition([&]() { return child->ActualHeight < page->ActualHeight; }, L"the content to leave room for the app bars"));
        const Layout visibleBounds = readLayout(L"Visible bounds again");
        VERIFY_ARE_EQUAL(visibleBounds.topHeight, visibleBounds.childY);
        VERIFY_ARE_EQUAL(visibleBounds.pageHeight - visibleBounds.topHeight - visibleBounds.bottomHeight, visibleBounds.childHeight);

        // Switch to the window bounds again, this time without invalidating the page: nothing re-lays it out by itself.
        layoutToWindowBounds.Initialize(RuntimeFeatureBehavior::RuntimeEnabledFeature::ShrinkApplicationViewVisibleBounds, true);
        TestServices::WindowHelper->WaitForIdle();
        const Layout notInvalidated = readLayout(L"Window bounds again, page not invalidated");
        VERIFY_ARE_EQUAL(visibleBounds.topHeight, notInvalidated.childY);
        VERIFY_ARE_EQUAL(visibleBounds.childHeight, notInvalidated.childHeight);
        VERIFY_ARE_EQUAL(visibleBounds.childHeight, notInvalidated.childDesiredHeight);

        // Hiding and showing the window changes the XamlRoot (IsHostVisible) but not its size. A full-window page lays itself
        // out again on every XamlRoot change, so it now picks up the window bounds and the content fills the page.
        HRESULT hideResult = E_FAIL;
        RunOnUIThread([&]() { hideResult = CallAndGetHResult([&]() { window->AppWindow->Hide(); }); });
        VERIFY_SUCCEEDED(hideResult);
        VERIFY_IS_TRUE(WaitForUICondition([&]() { return !xamlRoot->IsHostVisible; }, L"the XamlRoot to report the hidden host"));
        HRESULT showResult = E_FAIL;
        RunOnUIThread([&]() { showResult = CallAndGetHResult([&]() { window->AppWindow->Show(); }); });
        VERIFY_SUCCEEDED(showResult);
        VERIFY_IS_TRUE(WaitForUICondition([&]() { return xamlRoot->IsHostVisible; }, L"the XamlRoot to report the visible host"));
        VERIFY_IS_TRUE(WaitForUICondition([&]() { return child->ActualHeight == page->ActualHeight; }, L"the content to fill the page after the XamlRoot changed"));
        TestServices::WindowHelper->WaitForIdle();
        const Layout afterRootChange = readLayout(L"After hiding and showing the window");
        VERIFY_IS_GREATER_THAN(afterRootChange.changedCount, notInvalidated.changedCount);
        VERIFY_ARE_EQUAL(notInvalidated.rootWidth, afterRootChange.rootWidth);
        VERIFY_ARE_EQUAL(notInvalidated.rootHeight, afterRootChange.rootHeight);
        VERIFY_ARE_EQUAL(0, afterRootChange.childY);
        VERIFY_ARE_EQUAL(afterRootChange.pageWidth, afterRootChange.childWidth);
        VERIFY_ARE_EQUAL(afterRootChange.pageHeight, afterRootChange.childHeight);
        // The page was measured again (not only arranged): its content was offered the whole page height.
        VERIFY_ARE_EQUAL(afterRootChange.pageHeight, afterRootChange.childDesiredHeight);
#endif
    }

    void PageIntegrationTests::VerifyPageDataContextFlowsToAppBars()
    {
        TestCleanupWrapper cleanup;

        // The app bars are not children of the Page, so they do not inherit its DataContext through the tree.
        auto describe = [](Platform::Object^ dataContext)
        {
            auto value = dynamic_cast<wf::IPropertyValue^>(dataContext);
            return value == nullptr ? std::wstring(dataContext == nullptr ? L"<null>" : L"<not a string>") : std::wstring(value->GetString()->Data());
        };

        std::wstring initialTop;
        std::wstring initialBottom;
        std::wstring firstTop;
        std::wstring firstBottom;
        std::wstring secondTop;
        std::wstring secondBottom;
        std::wstring loneTop;

        RunOnUIThread([&]()
        {
            auto page = ref new xaml_controls::Page();
            auto topAppBar = ref new xaml_controls::AppBar();
            auto bottomAppBar = ref new xaml_controls::CommandBar();
            page->TopAppBar = topAppBar;
            page->BottomAppBar = bottomAppBar;
            initialTop = describe(topAppBar->DataContext);
            initialBottom = describe(bottomAppBar->DataContext);

            page->DataContext = L"First";
            firstTop = describe(topAppBar->DataContext);
            firstBottom = describe(bottomAppBar->DataContext);

            page->DataContext = L"Second";
            secondTop = describe(topAppBar->DataContext);
            secondBottom = describe(bottomAppBar->DataContext);

            auto pageWithTopAppBarOnly = ref new xaml_controls::Page();
            auto loneTopAppBar = ref new xaml_controls::AppBar();
            pageWithTopAppBarOnly->TopAppBar = loneTopAppBar;
            pageWithTopAppBarOnly->DataContext = L"Lone";
            loneTop = describe(loneTopAppBar->DataContext);
        });

        VERIFY_ARE_EQUAL(std::wstring(L"<null>"), initialTop);
        VERIFY_ARE_EQUAL(std::wstring(L"<null>"), initialBottom);
        VERIFY_ARE_EQUAL(std::wstring(L"First"), firstTop);
        VERIFY_ARE_EQUAL(std::wstring(L"First"), firstBottom);
        VERIFY_ARE_EQUAL(std::wstring(L"Second"), secondTop);
        VERIFY_ARE_EQUAL(std::wstring(L"Second"), secondBottom);
        VERIFY_ARE_EQUAL(std::wstring(L"Lone"), loneTop);
    }

    // Rectangle is placed entirely by Page layout
    void PageIntegrationTests::ValidateRectanglePlacement(xaml_controls::Page^ rootPage)
    {
        xaml_shapes::Rectangle^ rectangle = nullptr;

        RunOnUIThread([&]()
        {
            rectangle = dynamic_cast<xaml_shapes::Rectangle^>(rootPage->FindName(L"Rectangle1"));
            VERIFY_IS_NOT_NULL(rectangle);
        });

        RunOnUIThread([&]()
        {
            // Validate Rectangle position
            //
            // A rectangle will always be a rectangle - even in future UX changes -so we can verify its position precisely
            wf::Rect rectangleBounds = ControlHelper::GetBounds(safe_cast<xaml::FrameworkElement^>(rectangle));
            LOG_OUTPUT(L"Rectangle1 bounds left=%f top=%f width=%f height=%f", rectangleBounds.Left, rectangleBounds.Top, rectangleBounds.Width, rectangleBounds.Height);

            // wf::Rect windowBounds = TestServices::WindowHelper->WindowBounds;

            // Account for 2px border size
            wf::Rect expectedBounds = wf::Rect{ 2 + TitleSafe_Left, 2 + TitleSafe_Top, 200, 100 };

            LOG_OUTPUT(L"Expected bounds left=%f top=%f width=%f height=%f", expectedBounds.Left, expectedBounds.Top, expectedBounds.Width, expectedBounds.Height);
            VERIFY_ARE_EQUAL(rectangleBounds, expectedBounds);
        });

        TestServices::WindowHelper->WaitForIdle();
    }

    // ToolTip, like most popup-based controls, should use LayoutBounds to calculate placement.
    void PageIntegrationTests::ValidateToolTipPlacement(xaml_controls::Page^ rootPage)
    {
        xaml_controls::ToolTip^ toolTip = nullptr;
        xaml_controls::Button^ button = nullptr;

        auto toolTipOpenedEvent = std::make_shared<Event>();
        auto toolTipOpenedRegistration = CreateSafeEventRegistration(xaml_controls::ToolTip, Opened);
        auto toolTipClosedEvent = std::make_shared<Event>();
        auto toolTipClosedRegistration = CreateSafeEventRegistration(xaml_controls::ToolTip, Closed);

        RunOnUIThread([&]()
        {
            button = dynamic_cast<xaml_controls::Button^>(rootPage->FindName(L"Button1"));
            VERIFY_IS_NOT_NULL(button);

            toolTip = dynamic_cast<xaml_controls::ToolTip^>(rootPage->FindName(L"ToolTip1"));
            VERIFY_IS_NOT_NULL(toolTip);

            toolTipOpenedRegistration.Attach(
                toolTip,
                ref new xaml::RoutedEventHandler([toolTipOpenedEvent](Platform::Object^, xaml::RoutedEventArgs^)
            {
                toolTipOpenedEvent->Set();
            }));

            toolTipClosedRegistration.Attach(
                toolTip,
                ref new xaml::RoutedEventHandler([toolTipClosedEvent](Platform::Object^, xaml::RoutedEventArgs^)
            {
                toolTipClosedEvent->Set();
            }));

            toolTip->IsOpen = true;
        });

        toolTipOpenedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Validate ToolTip position
            wf::Rect toolTipBounds = ControlHelper::GetBounds(safe_cast<xaml::FrameworkElement^>(toolTip));
            LOG_OUTPUT(L"ToolTip1 bounds left=%f top=%f width=%f height=%f", toolTipBounds.Left, toolTipBounds.Top, toolTipBounds.Width, toolTipBounds.Height);

            wf::Rect buttonBounds = ControlHelper::GetBounds(safe_cast<xaml::FrameworkElement^>(button));
            LOG_OUTPUT(L"Button1 bounds left=%f top=%f width=%f height=%f", buttonBounds.Left, buttonBounds.Top, buttonBounds.Width, buttonBounds.Height);

            // Tooltip specifies Placement == Left, but the target is aligned to the left edge of the screen.
            // Regardless of Page.LayoutToWindowBounds setting, we expect that tooltip will be not be placed to the left, since there is no space there.
            // The case of LayoutToWindowBounds == false is more interesting, since tooltip can then fit into the overscan area to the left,
            // and we are verifying that the control logic uses the visible bounds to place the popup.
            VERIFY_IS_TRUE(toolTipBounds.Left > buttonBounds.Left);

            toolTip->IsOpen = false;
        });

        toolTipClosedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void PageIntegrationTests::SwapChainBackgroundPanelMustBeChildOfPage()
    {
        TestCleanupWrapper cleanup;

        HRESULT gridAppendResult = S_OK;
        unsigned int gridChildCount = 0;
        bool rejectedPanelHasParent = true;
        HRESULT pageContentResult = E_FAIL;
        bool pageHasPanelContent = false;

        RunOnUIThread([&]()
        {
            auto grid = ref new xaml_controls::Grid();
            auto rejectedPanel = ref new xaml_controls::SwapChainBackgroundPanel();
            try
            {
                grid->Children->Append(rejectedPanel);
            }
            catch (Platform::Exception^ e)
            {
                gridAppendResult = e->HResult;
            }
            gridChildCount = grid->Children->Size;
            rejectedPanelHasParent = rejectedPanel->Parent != nullptr;

            auto page = ref new xaml_controls::Page();
            auto acceptedPanel = ref new xaml_controls::SwapChainBackgroundPanel();
            try
            {
                page->Content = acceptedPanel;
                pageContentResult = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                pageContentResult = e->HResult;
            }
            pageHasPanelContent = ControlHelper::AreSameObject(page->Content, acceptedPanel);
        });

        LOG_OUTPUT(L"A SwapChainBackgroundPanel can't be a child of a Grid: the append fails and leaves the panel without a parent.");
        VERIFY_ARE_EQUAL(E_FAIL, gridAppendResult);
        VERIFY_ARE_EQUAL(0u, gridChildCount);
        VERIFY_IS_FALSE(rejectedPanelHasParent);

        LOG_OUTPUT(L"It can be the content of a parentless Page.");
        VERIFY_ARE_EQUAL(S_OK, pageContentResult);
        VERIFY_IS_TRUE(pageHasPanelContent);
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::Page
