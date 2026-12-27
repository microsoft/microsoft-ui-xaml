// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CarouselPanelIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <ItemsCoverageTestHelpers.h>
#include <atomic>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace CarouselPanel {

    namespace
    {
        const double c_tolerance = 0.01;

        struct Scene
        {
            xaml::FrameworkElement^ root = nullptr;
            xaml_controls::ItemsControl^ host = nullptr;
            xaml_controls::ScrollViewer^ viewer = nullptr;
            xaml_controls::ScrollViewer^ spare = nullptr;
            xaml_primitives::CarouselPanel^ panel = nullptr;
        };

        // A 200x200 ComboBox (the only control an ItemsPresenter accepts a CarouselPanel for) re-templated as a ScrollViewer
        // around the ItemsPresenter, whose items panel is a CarouselPanel (the panel is the ScrollViewer's IScrollInfo).
        // The ComboBox is never opened by touch, so the panel does not carousel. Containers are ComboBoxItems templated as a
        // bare ContentPresenter. The items source is set before the control enters the tree, so the panel never measures
        // without items inside a ScrollViewer.
        Scene LoadHost(Platform::Object^ itemsSource, const wchar_t* viewerAttributes = L"", const wchar_t* hostAttributes = L"")
        {
            Scene scene;
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 400));
            scene.root = ItemsCoverage::LoadContent(ref new Platform::String((std::wstring(
                L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='500' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <StackPanel Orientation='Horizontal' VerticalAlignment='Top'>"
                L"    <ComboBox x:Name='host' Width='200' Height='200' VerticalAlignment='Top' ") + hostAttributes + L">"
                L"      <ComboBox.Template><ControlTemplate TargetType='ComboBox'>"
                L"        <ScrollViewer x:Name='viewer' " + viewerAttributes + L"><ItemsPresenter/></ScrollViewer>"
                L"      </ControlTemplate></ComboBox.Template>"
                L"      <ComboBox.ItemContainerStyle><Style TargetType='ComboBoxItem'>"
                L"        <Setter Property='MinHeight' Value='0'/><Setter Property='MinWidth' Value='0'/><Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
                L"        <Setter Property='Template'><Setter.Value><ControlTemplate TargetType='ComboBoxItem'><ContentPresenter/></ControlTemplate></Setter.Value></Setter>"
                L"      </Style></ComboBox.ItemContainerStyle>"
                L"      <ComboBox.ItemsPanel><ItemsPanelTemplate><CarouselPanel/></ItemsPanelTemplate></ComboBox.ItemsPanel>"
                L"      <ComboBox.ItemTemplate><DataTemplate><Border Height='40' Width='150' Background='Transparent'><TextBlock Text='{Binding}'/></Border></DataTemplate></ComboBox.ItemTemplate>"
                L"    </ComboBox>"
                L"    <ScrollViewer x:Name='spare' Width='100' Height='100' Margin='20,0,0,0'/>"
                L"  </StackPanel>"
                L"</Grid>").c_str()),
                [itemsSource](xaml::FrameworkElement^ root)
                {
                    safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"host"))->ItemsSource = itemsSource;
                });
            if (!scene.root)
            {
                return scene;
            }
            RunOnUIThread([&]()
            {
                scene.host = safe_cast<xaml_controls::ItemsControl^>(scene.root->FindName(L"host"));
                scene.spare = safe_cast<xaml_controls::ScrollViewer^>(scene.root->FindName(L"spare"));
                scene.viewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.host);
                scene.panel = dynamic_cast<xaml_primitives::CarouselPanel^>(scene.host->ItemsPanelRoot);
                VERIFY_IS_NOT_NULL(scene.viewer);
                VERIFY_IS_NOT_NULL(scene.panel);
            });
            if (!scene.viewer || !scene.panel)
            {
                scene.panel = nullptr;
            }
            return scene;
        }

        // Runs a panel command on the UI thread, then waits for the resulting layout.
        template <typename TCommand>
        void Run(const TCommand& command)
        {
            RunOnUIThread([&]() { command(); });
            TestServices::WindowHelper->WaitForIdle();
        }

        double VerticalOffset(xaml_primitives::CarouselPanel^ panel)
        {
            double value = 0;
            RunOnUIThread([&]() { value = panel->VerticalOffset; });
            LOG_OUTPUT(L"Vertical offset: %.3f", value);
            return value;
        }

        double HorizontalOffset(xaml_primitives::CarouselPanel^ panel)
        {
            double value = 0;
            RunOnUIThread([&]() { value = panel->HorizontalOffset; });
            LOG_OUTPUT(L"Horizontal offset: %.3f", value);
            return value;
        }

        // Must run on the UI thread. Content of the realized container at the index, or "" when not realized.
        std::wstring ContainerText(xaml_controls::ItemsControl^ host, int index)
        {
            auto container = dynamic_cast<xaml_controls::ContentControl^>(host->ContainerFromIndex(index));
            return container ? ItemsCoverage::Text(container->Content) : std::wstring();
        }

        // Must run on the UI thread. Throws nothing; returns the HRESULT of a failed call.
        template <typename TCall>
        HRESULT CallAndCapture(const TCall& call)
        {
            try
            {
                call();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }
    }

    bool CarouselPanelIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CarouselPanelIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CarouselPanelIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CarouselPanelIntegrationTests::EmptyStandaloneCarouselPanelIgnoresScrollCommands()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        auto root = ItemsCoverage::LoadContent(ref new Platform::String(
            L"<Grid " ITEMS_COVERAGE_XMLNS L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <CarouselPanel x:Name='panel' Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'/>"
            L"</Grid>"));
        if (!root)
        {
            return;
        }
        xaml_primitives::CarouselPanel^ panel = nullptr;
        RunOnUIThread([&]()
        {
            panel = safe_cast<xaml_primitives::CarouselPanel^>(root->FindName(L"panel"));
            VERIFY_ARE_EQUAL(0u, panel->Children->Size);
            VERIFY_ARE_EQUAL(0.0, panel->ExtentHeight);
        });
        if (!panel)
        {
            return;
        }

        Run([&]() { panel->LineDown(); });
        VERIFY_ARE_EQUAL(0.0, VerticalOffset(panel));
        Run([&]() { panel->MouseWheelDown(); });
        VERIFY_ARE_EQUAL(0.0, VerticalOffset(panel));
        Run([&]() { panel->SetVerticalOffset(5); });
        VERIFY_ARE_EQUAL(0.0, VerticalOffset(panel));
        Run([&]() { panel->PageDown(); panel->SetVerticalOffset(-1); });
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0.0, panel->VerticalOffset);
            VERIFY_ARE_EQUAL(0.0, panel->ExtentHeight);
            VERIFY_ARE_EQUAL(0u, panel->Children->Size);
        });
    }

    void CarouselPanelIntegrationTests::LineAndWheelCommandsScrollVerticallyByItemFractions()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(20));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(panel->CanVerticallyScroll);
            VERIFY_ARE_EQUAL(20.0, panel->ExtentHeight);
            VERIFY_IS_GREATER_THAN(panel->ViewportHeight, 0.0);
            VERIFY_IS_LESS_THAN(panel->ViewportHeight, 20.0);
            VERIFY_ARE_EQUAL(0.0, panel->VerticalOffset);
        });

        // A line is 16px: 0.4 of a 40px item, then 0.8.
        Run([&]() { panel->LineDown(); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 0.4), c_tolerance);
        Run([&]() { panel->LineDown(); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 0.8), c_tolerance);
        Run([&]() { panel->LineUp(); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 0.4), c_tolerance);
        RunOnUIThread([&]()
        {
            // The ScrollViewer reports the panel's (logical) offset.
            VERIFY_IS_LESS_THAN(std::abs(scene.viewer->VerticalOffset - panel->VerticalOffset), c_tolerance);
        });

        // One wheel notch moves further than a line and less than a page; the opposite notch comes back.
        Run([&]() { panel->MouseWheelDown(); });
        const double afterWheelDown = VerticalOffset(panel);
        double viewport = 0;
        RunOnUIThread([&]() { viewport = panel->ViewportHeight; });
        VERIFY_IS_GREATER_THAN(afterWheelDown, 0.8);
        VERIFY_IS_LESS_THAN_OR_EQUAL(afterWheelDown, 0.4 + viewport);
        Run([&]() { panel->MouseWheelUp(); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 0.4), c_tolerance);

        Run([&]() { panel->LineUp(); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel)), c_tolerance);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(20.0, panel->ExtentHeight);
            VERIFY_ARE_EQUAL(std::wstring(L"i0"), ContainerText(scene.host, 0));
        });
    }

    void CarouselPanelIntegrationTests::VerticalScrollingClampsAtExtentEdges()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(20));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        double maxOffset = 0;
        RunOnUIThread([&]() { maxOffset = panel->ExtentHeight - panel->ViewportHeight; });
        LOG_OUTPUT(L"Maximum vertical offset: %.3f", maxOffset);
        VERIFY_IS_GREATER_THAN(maxOffset, 1.0);

        Run([&]() { panel->SetVerticalOffset(100); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - maxOffset), c_tolerance);

        // Two identical line requests in the same tick at the end of the extent.
        Run([&]() { panel->LineDown(); panel->LineDown(); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - maxOffset), c_tolerance);
        Run([&]() { panel->PageDown(); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - maxOffset), c_tolerance);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(20.0, panel->ExtentHeight);
            // The last item is realized at the end of the extent.
            VERIFY_ARE_EQUAL(std::wstring(L"i19"), ContainerText(scene.host, 19));
        });

        Run([&]() { panel->SetVerticalOffset(-3); });
        VERIFY_ARE_EQUAL(0.0, VerticalOffset(panel));
        Run([&]() { panel->LineUp(); panel->LineUp(); });
        VERIFY_ARE_EQUAL(0.0, VerticalOffset(panel));
        Run([&]() { panel->SetVerticalOffset(maxOffset - 0.5); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - (maxOffset - 0.5)), c_tolerance);
    }

    void CarouselPanelIntegrationTests::HorizontalScrollCommandsMoveInPixelsWhenContentIsWider()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(6), L"HorizontalScrollBarVisibility='Auto' HorizontalScrollMode='Enabled'");
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        RunOnUIThread([&]()
        {
            // Widen the first item to 400px; horizontal scrolling measures items with unlimited width.
            auto first = TreeHelper::GetVisualChildByType<xaml_controls::Border>(safe_cast<xaml::FrameworkElement^>(scene.host->ContainerFromIndex(0)));
            VERIFY_IS_NOT_NULL(first);
            if (first)
            {
                first->Width = 400;
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        double extent = 0;
        double viewport = 0;
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(panel->CanHorizontallyScroll);
            extent = panel->ExtentWidth;
            viewport = panel->ViewportWidth;
        });
        LOG_OUTPUT(L"Horizontal extent %.2f, viewport %.2f", extent, viewport);
        VERIFY_IS_LESS_THAN(std::abs(extent - 400.0), 0.5);
        VERIFY_IS_GREATER_THAN(viewport, 32.0);
        VERIFY_IS_LESS_THAN(viewport, 400.0);
        const double maxOffset = extent - viewport;

        Run([&]() { panel->LineRight(); });
        VERIFY_IS_LESS_THAN(std::abs(HorizontalOffset(panel) - 16.0), c_tolerance);
        Run([&]() { panel->LineRight(); });
        VERIFY_IS_LESS_THAN(std::abs(HorizontalOffset(panel) - 32.0), c_tolerance);
        Run([&]() { panel->LineLeft(); });
        VERIFY_IS_LESS_THAN(std::abs(HorizontalOffset(panel) - 16.0), c_tolerance);
        Run([&]() { panel->PageRight(); });
        VERIFY_IS_LESS_THAN(std::abs(HorizontalOffset(panel) - (std::min)(16.0 + viewport, maxOffset)), c_tolerance);
        Run([&]() { panel->PageLeft(); });
        VERIFY_IS_LESS_THAN(std::abs(HorizontalOffset(panel) - (std::max)(0.0, (std::min)(16.0 + viewport, maxOffset) - viewport)), c_tolerance);
        Run([&]() { panel->SetHorizontalOffset(0); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));
        Run([&]() { panel->LineLeft(); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));

        Run([&]() { panel->MouseWheelRight(); });
        const double afterWheel = HorizontalOffset(panel);
        VERIFY_IS_GREATER_THAN(afterWheel, 16.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(afterWheel, maxOffset + c_tolerance);
        Run([&]() { panel->MouseWheelLeft(); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));

        Run([&]() { panel->SetHorizontalOffset(50); });
        VERIFY_IS_LESS_THAN(std::abs(HorizontalOffset(panel) - (std::min)(50.0, maxOffset)), c_tolerance);
        RunOnUIThread([&]()
        {
            // The content moved left by the horizontal offset.
            auto container = safe_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(0));
            VERIFY_IS_LESS_THAN(std::abs(ItemsCoverage::Origin(container, scene.viewer).X + panel->HorizontalOffset), 0.5);
            VERIFY_IS_LESS_THAN(std::abs(scene.viewer->HorizontalOffset - panel->HorizontalOffset), c_tolerance);
        });
        Run([&]() { panel->SetHorizontalOffset(500); });
        VERIFY_IS_LESS_THAN(std::abs(HorizontalOffset(panel) - maxOffset), c_tolerance);
        Run([&]() { panel->SetHorizontalOffset(-10); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));
    }

    void CarouselPanelIntegrationTests::HorizontalScrollCommandsIgnoredWhenHorizontalScrollingDisabled()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(6), L"HorizontalScrollBarVisibility='Disabled' HorizontalScrollMode='Disabled'");
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        bool widened = false;
        RunOnUIThread([&]()
        {
            auto first = TreeHelper::GetVisualChildByType<xaml_controls::Border>(safe_cast<xaml::FrameworkElement^>(scene.host->ContainerFromIndex(0)));
            VERIFY_IS_NOT_NULL(first);
            if (first)
            {
                first->Width = 400;
                widened = true;
            }
        });
        if (!widened)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(panel->CanHorizontallyScroll);
            VERIFY_IS_LESS_THAN(std::abs(panel->ExtentWidth - panel->ViewportWidth), 0.5);
        });

        Run([&]() { panel->LineRight(); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));
        Run([&]() { panel->MouseWheelRight(); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));
        Run([&]() { panel->PageRight(); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));
        Run([&]() { panel->SetHorizontalOffset(50); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));
        Run([&]() { panel->LineLeft(); panel->MouseWheelLeft(); panel->PageLeft(); });
        VERIFY_ARE_EQUAL(0.0, HorizontalOffset(panel));
        // Vertical scrolling still works.
        Run([&]() { panel->LineDown(); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 0.4), c_tolerance);
    }

    void CarouselPanelIntegrationTests::SnapPointsQueriesReportNoRegularOrHorizontalSnapPoints()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(20));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(panel->AreHorizontalSnapPointsRegular);
            VERIFY_IS_FALSE(panel->AreVerticalSnapPointsRegular);

            const xaml_primitives::SnapPointsAlignment alignments[] = {
                xaml_primitives::SnapPointsAlignment::Near, xaml_primitives::SnapPointsAlignment::Center, xaml_primitives::SnapPointsAlignment::Far };
            for (auto alignment : alignments)
            {
                auto horizontalPoints = panel->GetIrregularSnapPoints(xaml_controls::Orientation::Horizontal, alignment);
                VERIFY_IS_TRUE(!horizontalPoints || horizontalPoints->Size == 0);

                float offset = -1.0f;
                const float interval = panel->GetRegularSnapPoints(xaml_controls::Orientation::Horizontal, alignment, &offset);
                VERIFY_ARE_EQUAL(0.0f, interval);
                VERIFY_ARE_EQUAL(0.0f, offset);

                const HRESULT verticalResult = CallAndCapture([&]()
                {
                    float verticalOffset = 0.0f;
                    panel->GetRegularSnapPoints(xaml_controls::Orientation::Vertical, alignment, &verticalOffset);
                });
                LOG_OUTPUT(L"Vertical GetRegularSnapPoints (alignment %d): 0x%08x", static_cast<int>(alignment), verticalResult);
                // Regular snap points are not supported along the stacking orientation: the query must fail.
                VERIFY_IS_TRUE(FAILED(verticalResult));
            }
        });
    }

    void CarouselPanelIntegrationTests::SnapPointsChangedNotRaisedWhileSnapPointSetIsEmpty()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(20));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        auto host = scene.host;

        // Outside a touch-opened ComboBox the panel does not carousel, so it reports no irregular snap points in either
        // orientation and regular snap points are off. Its snap point set is therefore empty before and after any layout
        // change, and neither change event may fire while handlers are added and removed in any order.
        // (Removing one of two handlers also turns change notifications off: CarouselPanel::remove_HorizontalSnapPointsChanged
        // and CarouselPanel::remove_VerticalSnapPointsChanged (CarouselPanel_Interfaces_Partial.cpp) test HasHandlers()
        // instead of !HasHandlers() before disabling notifications.
        // That is not observable here because a non-carouseling panel never has snap point keys to compare.)
        auto verticalRaised = std::make_shared<std::atomic<int>>(0);
        auto horizontalRaised = std::make_shared<std::atomic<int>>(0);
        auto makeHandler = [](std::shared_ptr<std::atomic<int>> counter)
        {
            return ref new wf::EventHandler<Platform::Object^>([counter](Platform::Object^, Platform::Object^) { ++(*counter); });
        };

        // Queries both snap point sets (as a ScrollViewer does before listening for changes), then resizes the item at
        // 'index' and waits for the arrange pass that compares the snap point keys.
        auto queryThenResize = [&](int index, double height) -> bool
        {
            bool resized = false;
            RunOnUIThread([&]()
            {
                auto vertical = panel->GetIrregularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Near);
                auto horizontal = panel->GetIrregularSnapPoints(xaml_controls::Orientation::Horizontal, xaml_primitives::SnapPointsAlignment::Near);
                VERIFY_IS_TRUE(!vertical || vertical->Size == 0);
                VERIFY_IS_TRUE(!horizontal || horizontal->Size == 0);
                auto container = dynamic_cast<xaml::FrameworkElement^>(host->ContainerFromIndex(index));
                VERIFY_IS_NOT_NULL(container);
                auto border = container ? TreeHelper::GetVisualChildByType<xaml_controls::Border>(container) : nullptr;
                VERIFY_IS_NOT_NULL(border);
                if (border)
                {
                    border->Height = height;
                    resized = true;
                }
            });
            if (!resized)
            {
                return false;
            }
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                // Positive control: the layout pass ran and the container took the new height.
                auto container = safe_cast<xaml::FrameworkElement^>(host->ContainerFromIndex(index));
                VERIFY_IS_LESS_THAN(std::abs(container->ActualHeight - height), 0.5);
                auto vertical = panel->GetIrregularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Far);
                VERIFY_IS_TRUE(!vertical || vertical->Size == 0);
            });
            LOG_OUTPUT(L"After resizing item %d to %.0f: vertical events %d, horizontal events %d", index, height, verticalRaised->load(), horizontalRaised->load());
            VERIFY_ARE_EQUAL(0, verticalRaised->load());
            VERIFY_ARE_EQUAL(0, horizontalRaised->load());
            return true;
        };

        ::Windows::Foundation::EventRegistrationToken h1{}, h2{}, v1{}, v2{};
        RunOnUIThread([&]()
        {
            v1 = panel->VerticalSnapPointsChanged += makeHandler(verticalRaised);
            h1 = panel->HorizontalSnapPointsChanged += makeHandler(horizontalRaised);
        });
        if (!queryThenResize(0, 60))
        {
            return;
        }

        RunOnUIThread([&]()
        {
            v2 = panel->VerticalSnapPointsChanged += makeHandler(verticalRaised);
            h2 = panel->HorizontalSnapPointsChanged += makeHandler(horizontalRaised);
            VERIFY_ARE_NOT_EQUAL(v1.Value, v2.Value);
            VERIFY_ARE_NOT_EQUAL(h1.Value, h2.Value);
        });
        if (!queryThenResize(1, 70))
        {
            return;
        }

        // Remove one of two handlers.
        RunOnUIThread([&]()
        {
            panel->VerticalSnapPointsChanged -= v1;
            panel->HorizontalSnapPointsChanged -= h1;
        });
        if (!queryThenResize(0, 40))
        {
            return;
        }

        // Remove the last handlers, then re-add one.
        RunOnUIThread([&]()
        {
            panel->VerticalSnapPointsChanged -= v2;
            panel->HorizontalSnapPointsChanged -= h2;
            v1 = panel->VerticalSnapPointsChanged += makeHandler(verticalRaised);
        });
        if (!queryThenResize(1, 40))
        {
            return;
        }
        RunOnUIThread([&]() { panel->VerticalSnapPointsChanged -= v1; });

        // The panel keeps scrolling normally after the handler churn.
        Run([&]() { panel->SetVerticalOffset(3); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 3.0), c_tolerance);
        VERIFY_ARE_EQUAL(0, verticalRaised->load());
        VERIFY_ARE_EQUAL(0, horizontalRaised->load());
    }

    void CarouselPanelIntegrationTests::MakeVisibleReturnsEmptyRectAndDoesNotScroll()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(20));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        Run([&]() { panel->SetVerticalOffset(4); });
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 4.0), c_tolerance);

        auto verifyEmptyRect = [](const wf::Rect& result)
        {
            VERIFY_ARE_EQUAL(0.0f, result.X);
            VERIFY_ARE_EQUAL(0.0f, result.Y);
            VERIFY_ARE_EQUAL(0.0f, result.Width);
            VERIFY_ARE_EQUAL(0.0f, result.Height);
        };

        // Index 5 is the second item in the viewport (items 4..8 at offset 4), so it must be realized.
        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(5));
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                verifyEmptyRect(panel->MakeVisible(container, wf::Rect(3, 5, 10, 20)));
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, CallAndCapture([&]() { panel->MakeVisible(nullptr, wf::Rect(0, 0, 10, 10)); }));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 4.0), c_tolerance);

        // An item that is realized but lies outside the viewport is not brought into view either.
        int offscreenIndex = -1;
        RunOnUIThread([&]()
        {
            const double viewportHeight = scene.viewer->ActualHeight;
            for (int index = 0; index < 20 && offscreenIndex < 0; ++index)
            {
                auto container = dynamic_cast<xaml::FrameworkElement^>(scene.host->ContainerFromIndex(index));
                if (container)
                {
                    const double top = ItemsCoverage::Origin(container, scene.viewer).Y;
                    if (top + container->ActualHeight <= 0.0 || top >= viewportHeight)
                    {
                        offscreenIndex = index;
                        verifyEmptyRect(panel->MakeVisible(container, wf::Rect(0, 0, 10, 10)));
                    }
                }
            }
        });
        // Items above the viewport stay realized (item 0 at offset 4), so an off-screen realized container exists.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(offscreenIndex, 0);
        if (offscreenIndex < 0)
        {
            return;
        }
        LOG_OUTPUT(L"Called MakeVisible on realized off-screen item %d", offscreenIndex);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_LESS_THAN(std::abs(VerticalOffset(panel) - 4.0), c_tolerance);
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN(std::abs(scene.viewer->VerticalOffset - 4.0), c_tolerance);
        });
    }

    void CarouselPanelIntegrationTests::ScrollOwnerChangeResetsScrollData()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(20));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        Run([&]() { panel->SetVerticalOffset(3); });

        Platform::Object^ originalOwner = nullptr;
        RunOnUIThread([&]()
        {
            originalOwner = panel->ScrollOwner;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(originalOwner, scene.viewer));

            // Assigning the current owner again changes nothing.
            panel->ScrollOwner = originalOwner;
            VERIFY_IS_LESS_THAN(std::abs(panel->VerticalOffset - 3.0), c_tolerance);
            VERIFY_ARE_EQUAL(20.0, panel->ExtentHeight);

            // A different owner clears the scroll data.
            panel->ScrollOwner = scene.spare;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(panel->ScrollOwner, scene.spare));
            VERIFY_ARE_EQUAL(0.0, panel->VerticalOffset);
            VERIFY_ARE_EQUAL(0.0, panel->ExtentHeight);
            VERIFY_ARE_EQUAL(0.0, panel->ViewportHeight);

            panel->ScrollOwner = originalOwner;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(panel->ScrollOwner, scene.viewer));
            VERIFY_ARE_EQUAL(20.0, panel->ExtentHeight);
            VERIFY_IS_GREATER_THAN(panel->ViewportHeight, 0.0);
        });
    }

    void CarouselPanelIntegrationTests::ReplacingAndRemovingItemsUpdatesRealizedContainers()
    {
        TestCleanupWrapper cleanup;
        auto items = ItemsCoverage::MakeStrings(20);
        auto scene = LoadHost(items);
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        auto verifyStart = [&](std::initializer_list<const wchar_t*> expected, double extent)
        {
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(extent, panel->ExtentHeight);
                int index = 0;
                for (auto text : expected)
                {
                    VERIFY_ARE_EQUAL(std::wstring(text), ContainerText(scene.host, index));
                    ++index;
                }
            });
        };

        // Replace a visible item.
        Run([&]() { items->SetAt(2, L"Z"); });
        verifyStart({ L"i0", L"i1", L"Z", L"i3", L"i4" }, 20.0);
        RunOnUIThread([&]()
        {
            auto replaced = safe_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(2));
            VERIFY_IS_LESS_THAN(std::abs(ItemsCoverage::Origin(replaced, scene.viewer).Y - 80.0f), 0.5f);
        });

        // Remove a realized item just past the viewport, then the unrealized last item.
        Run([&]() { items->RemoveAt(7); });
        verifyStart({ L"i0", L"i1", L"Z", L"i3", L"i4" }, 19.0);
        RunOnUIThread([&]()
        {
            const auto text = ContainerText(scene.host, 7);
            VERIFY_IS_TRUE(text.empty() || text == L"i8");
        });
        Run([&]() { items->RemoveAt(items->Size - 1); });
        verifyStart({ L"i0", L"i1", L"Z" }, 18.0);

        // Insert two items at the start and remove the second one again.
        Run([&]() { items->InsertAt(0, L"A"); items->InsertAt(0, L"B"); });
        verifyStart({ L"B", L"A", L"i0", L"i1", L"Z" }, 20.0);
        Run([&]() { items->RemoveAt(1); });
        verifyStart({ L"B", L"i0", L"i1", L"Z", L"i3" }, 19.0);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0.0, panel->VerticalOffset);
        });
    }

    void CarouselPanelIntegrationTests::StandardVirtualizationRealizesAndRemovesContainers()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadHost(ItemsCoverage::MakeStrings(50), L"", L"VirtualizingStackPanel.VirtualizationMode='Standard'");
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        xaml::UIElement^ first = nullptr;
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_controls::VirtualizationMode::Standard, xaml_controls::VirtualizingStackPanel::GetVirtualizationMode(scene.host));
            first = safe_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(first);
        });

        // Half an item: the first container stays realized (same instance) and moves up by 20px.
        Run([&]() { panel->SetVerticalOffset(0.5); });
        RunOnUIThread([&]()
        {
            auto current = dynamic_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(current);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(current, first));
            if (current)
            {
                VERIFY_IS_LESS_THAN(std::abs(ItemsCoverage::Origin(current, scene.viewer).Y + 20.0f), 0.5f);
            }
        });

        // Far away: the first container is removed and item 30 is at the top.
        Run([&]() { panel->SetVerticalOffset(30); });
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN(std::abs(panel->VerticalOffset - 30.0), c_tolerance);
            VERIFY_IS_NULL(scene.host->ContainerFromIndex(0));
            auto top = dynamic_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(30));
            VERIFY_IS_NOT_NULL(top);
            if (top)
            {
                VERIFY_IS_LESS_THAN(std::abs(ItemsCoverage::Origin(top, scene.viewer).Y), 0.5f);
            }
            VERIFY_ARE_EQUAL(std::wstring(L"i30"), ContainerText(scene.host, 30));
            VERIFY_IS_LESS_THAN(panel->Children->Size, 50u);
        });
    }

} } } } } } }
