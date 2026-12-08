// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SemanticZoomClosestItemIntegrationTests.h"

#include <chrono>
#include <cmath>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SemanticZoom {

    namespace
    {
        // Item rectangles in the coordinate space of the Canvas items panel (x, y, width, height).
        struct ItemRect
        {
            double x;
            double y;
            double width;
            double height;
        };

        const ItemRect c_items[] =
        {
            { 20, 20, 60, 40 },   // i0: x [20, 80],   y [20, 60]
            { 120, 20, 60, 40 },  // i1: x [120, 180], y [20, 60]
            { 20, 120, 60, 40 },  // i2: x [20, 80],   y [120, 160]
            { 220, 120, 40, 40 }, // i3: x [220, 260], y [120, 160]
        };

        // Pointer positions in panel coordinates and the item whose bounds are closest to them.
        struct Probe
        {
            const wchar_t* description;
            float x;
            float y;
            unsigned int expectedIndex;
        };

        const Probe c_probes[] =
        {
            // Inside an item the distance is 0 and the search stops.
            { L"inside i1", 150, 40, 1 },
            // Straight below i0 (35 away) and straight above i2 (25 away).
            { L"vertical gap between i0 and i2", 50, 95, 2 },
            // Straight right of i0 (30 away) and straight left of i1 (10 away).
            { L"horizontal gap between i0 and i1", 110, 40, 1 },
            // i1's bottom-right corner is (20, 27) away (33.6) and i3's top-left corner (20, 33) away (38.6): both
            // corner distances are computed, and the nearer one (i1) wins by about 5 px (more than 2 px for any
            // pointer position within 1 px of the probe).
            { L"diagonal corners of i1 and i3, i1 nearer", 200, 87, 1 },
            // Only i3's bottom-right corner is close (10, 10).
            { L"beyond the bottom-right corner of i3", 270, 170, 3 },
            // i1's corner is sqrt(60^2 + 10^2) away, i3 is straight below but 110 away.
            { L"diagonal i1 corner beats a straight gap to i3", 240, 10, 1 },
        };

        const std::chrono::milliseconds c_viewChangeTimeout(10000);

        // Injected mouse input lands on whole physical pixels.
        const float c_pointerTolerance = 1.0f;

        // Shared with event handlers through a shared_ptr so that a late event never touches the test stack.
        struct ZoomLog
        {
            int zoomOutStarted = 0;
            int zoomOutCompleted = 0;
            int zoomInCompleted = 0;
            Platform::Object^ sourceItem = nullptr;
            wf::Rect sourceBounds = {};
            int wheelEvents = 0;
            wf::Point wheelPosition = {};
            bool wheelHadControl = false;
            xaml::UIElement^ panel = nullptr;
            std::shared_ptr<Event> zoomOutStartedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> zoomOutCompletedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> zoomInCompletedEvent = std::make_shared<Event>();
        };

        void PressControl(bool down)
        {
            TestServices::KeyboardHelper->PressKeySequence(down ? L"$d$_ctrl" : L"$u$_ctrl");
        }

        // One SemanticZoom setup. Every probe uses a freshly loaded scene: after a zoom out and back, the zoomed-in view
        // keeps animating its transform beyond ViewChangeCompleted, so reusing a scene would move the next probe point.
        struct ClosestItemScene
        {
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::SemanticZoom^ semanticZoom = nullptr;
            xaml_controls::ListView^ zoomedIn = nullptr;
            xaml_controls::Canvas^ overlay = nullptr;
            xaml::FrameworkElement^ probe = nullptr;
            xaml_input::PointerEventHandler^ wheelHandler = nullptr;
        };

        // Must run on the UI thread.
        ClosestItemScene LoadScene()
        {
            ClosestItemScene scene;

            // The zoomed-in ListView has no ScrollViewer (so nothing inside it consumes the wheel) and a Canvas
            // items panel, which does not implement the item lookup used by the default ListView panels.
            scene.root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"      Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <SemanticZoom x:Name='sezo' Width='300' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"    <SemanticZoom.ZoomedInView>"
                L"      <ListView x:Name='zoomedIn' Width='300' Height='200'>"
                L"        <ListView.Template>"
                // The template keeps the Canvas items panel at the ListView origin. For an IItemLookupPanel host the ListView
                // converts the zoom point to panel coordinates, but the fallback for other panels passes the ListView-relative
                // point to PanelGetClosestIndexSlow unchanged; with the panel at the origin both coordinate spaces coincide,
                // so this test covers the closest-item search and not that conversion.
                L"          <ControlTemplate TargetType='ListView'>"
                L"            <Border Background='Transparent'><ItemsPresenter/></Border>"
                L"          </ControlTemplate>"
                L"        </ListView.Template>"
                L"        <ListView.ItemsPanel><ItemsPanelTemplate><Canvas/></ItemsPanelTemplate></ListView.ItemsPanel>"
                L"        <ListView.ItemContainerStyle>"
                L"          <Style TargetType='ListViewItem'>"
                L"            <Setter Property='MinWidth' Value='0'/>"
                L"            <Setter Property='MinHeight' Value='0'/>"
                L"            <Setter Property='Padding' Value='0'/>"
                L"            <Setter Property='Margin' Value='0'/>"
                L"            <Setter Property='Template'>"
                L"              <Setter.Value><ControlTemplate TargetType='ListViewItem'><Border Background='SteelBlue'/></ControlTemplate></Setter.Value>"
                L"            </Setter>"
                L"          </Style>"
                L"        </ListView.ItemContainerStyle>"
                L"        <x:String>i0</x:String><x:String>i1</x:String><x:String>i2</x:String><x:String>i3</x:String>"
                L"      </ListView>"
                L"    </SemanticZoom.ZoomedInView>"
                L"    <SemanticZoom.ZoomedOutView>"
                L"      <ListView x:Name='zoomedOut'><x:String>o0</x:String><x:String>o1</x:String></ListView>"
                L"    </SemanticZoom.ZoomedOutView>"
                L"  </SemanticZoom>"
                L"  <Canvas x:Name='overlay' IsHitTestVisible='False'>"
                L"    <Border x:Name='probe' Width='2' Height='2'/>"
                L"  </Canvas>"
                L"</Grid>"));

            scene.semanticZoom = safe_cast<xaml_controls::SemanticZoom^>(scene.root->FindName(L"sezo"));
            scene.zoomedIn = safe_cast<xaml_controls::ListView^>(scene.root->FindName(L"zoomedIn"));
            scene.overlay = safe_cast<xaml_controls::Canvas^>(scene.root->FindName(L"overlay"));
            scene.probe = safe_cast<xaml::FrameworkElement^>(scene.root->FindName(L"probe"));
            return scene;
        }

        // Distance cases measured relative to the pointer's actual position in panel coordinates. Each case places the
        // four items around the point where the wheel lands, so every distance below is exact. Items i2 and i3 are
        // far-away fillers (at least 140 away) that never compete.
        struct DistanceCase
        {
            const wchar_t* description;
            ItemRect items[4]; // relative to the pointer position
            unsigned int expectedIndex;
        };

        const DistanceCase c_distanceCases[] =
        {
            // The pointer is on i1's left edge (distance 0); i0 is 5 away to the left. A pointer on an edge is 0 away from
            // the item whether or not the edge counts as inside, so this case checks the zero distance, not edge inclusivity.
            { L"on the left edge of i1, with i0 5 px away", { { -20, -10, 15, 20 }, { 0, -40, 60, 80 }, { 120, 80, 10, 10 }, { -140, 80, 10, 10 } }, 1 },
            // Straight below short i0 (near edge 15 away, far edge 35) and straight above tall i1 (near edge 10, far 90).
            { L"vertical gap: near tall item beats farther short item", { { -30, -35, 60, 20 }, { -30, 10, 60, 80 }, { 120, 80, 10, 10 }, { -140, 80, 10, 10 } }, 1 },
            // Straight right of narrow i0 (near edge 15 away, far edge 35) and straight left of wide i1 (near 10, far 110).
            { L"horizontal gap: near wide item beats farther narrow item", { { -35, -30, 20, 60 }, { 10, -30, 100, 60 }, { 120, 80, 10, 10 }, { -140, 80, 10, 10 } }, 1 },
            // Corners: small i0 at (15, 15) (21.2 away), tall i1 at (10, 10) (14.1 away); i1's far edge is 90 away in y.
            { L"corner: near tall item beats farther small item", { { -35, -35, 20, 20 }, { 10, 10, 20, 80 }, { 120, 80, 10, 10 }, { -140, 80, 10, 10 } }, 1 },
            // i0 ends half a pixel to the left of the pointer (distance 0.5); the pointer is inside i1. i0 is examined first,
            // so a nonzero subpixel distance must not end the search early: inside wins.
            { L"inside i1 with i0 half a pixel away", { { -20.5, -10, 20, 20 }, { -10, -10, 20, 20 }, { 120, 80, 10, 10 }, { -140, 80, 10, 10 } }, 1 },
        };

        // Where the pointer is injected for the distance cases, in panel coordinates (leaves room for every case).
        const wf::Point c_distanceProbePoint(150, 100);

        xaml_controls::SemanticZoomViewChangedEventHandler^ CreateViewChangeStartedHandler(std::shared_ptr<ZoomLog> log)
        {
            return ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                [log](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^ args)
                {
                    if (args->IsSourceZoomedInView)
                    {
                        ++log->zoomOutStarted;
                        log->sourceItem = args->SourceItem ? args->SourceItem->Item : nullptr;
                        log->sourceBounds = args->SourceItem ? args->SourceItem->Bounds : wf::Rect();
                        log->zoomOutStartedEvent->Set();
                    }
                });
        }

        xaml_controls::SemanticZoomViewChangedEventHandler^ CreateViewChangeCompletedHandler(std::shared_ptr<ZoomLog> log)
        {
            return ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                [log](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^ args)
                {
                    if (args->IsSourceZoomedInView)
                    {
                        ++log->zoomOutCompleted;
                        log->zoomOutCompletedEvent->Set();
                    }
                    else
                    {
                        ++log->zoomInCompleted;
                        log->zoomInCompletedEvent->Set();
                    }
                });
        }

        xaml_input::PointerEventHandler^ CreateWheelHandler(std::shared_ptr<ZoomLog> log)
        {
            return ref new xaml_input::PointerEventHandler(
                [log](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
                {
                    ++log->wheelEvents;
                    if (log->panel != nullptr)
                    {
                        log->wheelPosition = args->GetCurrentPoint(log->panel)->Position;
                    }
                    log->wheelHadControl = (static_cast<unsigned int>(args->KeyModifiers) &
                        static_cast<unsigned int>(::Windows::System::VirtualKeyModifiers::Control)) != 0;
                });
        }
    }

    bool SemanticZoomClosestItemIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SemanticZoomClosestItemIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SemanticZoomClosestItemIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void SemanticZoomClosestItemIntegrationTests::VerifyCtrlWheelZoomOutPicksClosestItemOnNonLookupPanel()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

        const unsigned int itemCount = ARRAYSIZE(c_items);

        for (const auto& testProbe : c_probes)
        {
            LOG_OUTPUT(L"Probe '%s' at (%.0f, %.0f), expecting i%u.", testProbe.description, testProbe.x, testProbe.y, testProbe.expectedIndex);
            VERIFY_IS_LESS_THAN(testProbe.expectedIndex, itemCount);

            // Fresh per-probe state: a late event from an earlier scene only touches that scene's own log.
            auto log = std::make_shared<ZoomLog>();
            ClosestItemScene scene;
            auto viewChangeStarted = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
            auto viewChangeCompleted = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);

            // Removes the wheel handler and releases this probe's XAML objects on the UI thread before the next probe
            // replaces the window content with a new scene.
            auto releaseScene = wil::scope_exit([&]()
            {
                // Each registration holds a strong reference to the SemanticZoom; drop those while the scene still holds one.
                try
                {
                    if (viewChangeStarted.IsAttached())
                    {
                        viewChangeStarted.Detach();
                    }
                    if (viewChangeCompleted.IsAttached())
                    {
                        viewChangeCompleted.Detach();
                    }
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to detach the SemanticZoom view change handlers.");
                }

                try
                {
                    RunOnUIThread([&]()
                    {
                        if (scene.zoomedIn != nullptr && scene.wheelHandler != nullptr)
                        {
                            scene.zoomedIn->RemoveHandler(xaml::UIElement::PointerWheelChangedEvent, scene.wheelHandler);
                        }
                        log->panel = nullptr;
                        scene = ClosestItemScene();
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release the SemanticZoom scene.");
                }
            });

            RunOnUIThread([&]()
            {
                scene = LoadScene();

                viewChangeStarted.Attach(scene.semanticZoom, ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                    [log](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^ args)
                    {
                        if (args->IsSourceZoomedInView)
                        {
                            ++log->zoomOutStarted;
                            log->sourceItem = args->SourceItem ? args->SourceItem->Item : nullptr;
                            log->sourceBounds = args->SourceItem ? args->SourceItem->Bounds : wf::Rect();
                            log->zoomOutStartedEvent->Set();
                        }
                    }));

                viewChangeCompleted.Attach(scene.semanticZoom, ref new xaml_controls::SemanticZoomViewChangedEventHandler(
                    [log](Platform::Object^, xaml_controls::SemanticZoomViewChangedEventArgs^ args)
                    {
                        if (args->IsSourceZoomedInView)
                        {
                            ++log->zoomOutCompleted;
                            log->zoomOutCompletedEvent->Set();
                        }
                        else
                        {
                            ++log->zoomInCompleted;
                            log->zoomInCompletedEvent->Set();
                        }
                    }));

                // Records where the wheel input landed, even though the SemanticZoom handles it.
                scene.wheelHandler = ref new xaml_input::PointerEventHandler(
                    [log](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
                    {
                        ++log->wheelEvents;
                        if (log->panel != nullptr)
                        {
                            log->wheelPosition = args->GetCurrentPoint(log->panel)->Position;
                        }
                        log->wheelHadControl = (static_cast<unsigned int>(args->KeyModifiers) &
                            static_cast<unsigned int>(::Windows::System::VirtualKeyModifiers::Control)) != 0;
                    });
                scene.zoomedIn->AddHandler(xaml::UIElement::PointerWheelChangedEvent, scene.wheelHandler, true /*handledEventsToo*/);

                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Mouse zooming requires a zoomable ScrollViewer in the SemanticZoom template.
                auto templateRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(scene.semanticZoom, 0));
                auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(templateRoot->FindName(L"ScrollViewer"));
                VERIFY_IS_NOT_NULL(scrollViewer);
                scrollViewer->ZoomMode = xaml_controls::ZoomMode::Enabled;

                auto panel = scene.zoomedIn->ItemsPanelRoot;
                VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::Canvas^>(panel));
                log->panel = panel;

                VERIFY_ARE_EQUAL(itemCount, scene.zoomedIn->Items->Size);
                for (unsigned int i = 0; i < itemCount; ++i)
                {
                    auto container = dynamic_cast<xaml_controls::ListViewItem^>(scene.zoomedIn->ContainerFromIndex(i));
                    VERIFY_IS_NOT_NULL(container);
                    xaml_controls::Canvas::SetLeft(container, c_items[i].x);
                    xaml_controls::Canvas::SetTop(container, c_items[i].y);
                    container->Width = c_items[i].width;
                    container->Height = c_items[i].height;
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
                for (unsigned int i = 0; i < itemCount; ++i)
                {
                    auto container = safe_cast<xaml::FrameworkElement^>(scene.zoomedIn->ContainerFromIndex(i));
                    const auto offset = container->TransformToVisual(log->panel)->TransformPoint(wf::Point(0, 0));
                    VERIFY_ARE_EQUAL(static_cast<float>(c_items[i].x), offset.X);
                    VERIFY_ARE_EQUAL(static_cast<float>(c_items[i].y), offset.Y);
                    VERIFY_ARE_EQUAL(c_items[i].width, container->ActualWidth);
                    VERIFY_ARE_EQUAL(c_items[i].height, container->ActualHeight);
                }

                // Center the 2x2 probe element on the target point so the wheel is injected there.
                const auto target = log->panel->TransformToVisual(scene.overlay)->TransformPoint(wf::Point(testProbe.x, testProbe.y));
                xaml_controls::Canvas::SetLeft(scene.probe, target.X - 1);
                xaml_controls::Canvas::SetTop(scene.probe, target.Y - 1);
            });
            TestServices::WindowHelper->WaitForIdle();

            {
                PressControl(true);
                auto releaseControl = wil::scope_exit([]()
                {
                    try
                    {
                        PressControl(false);
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Failed to release the Ctrl key.");
                    }
                });
                TestServices::InputHelper->ScrollMouseWheel(scene.probe, -1);

                // The wheel is injected asynchronously and SemanticZoom reads the current Ctrl state when it handles
                // it, so keep Ctrl down until the zoom out has started.
                VERIFY_IS_TRUE(log->zoomOutStartedEvent->WaitForNoThrow(c_viewChangeTimeout));
            }

            VERIFY_IS_TRUE(log->zoomOutCompletedEvent->WaitForNoThrow(c_viewChangeTimeout));
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Wheel at (%.2f, %.2f) with Ctrl=%d; source item '%s' bounds (%.1f, %.1f) %.1fx%.1f.",
                    log->wheelPosition.X, log->wheelPosition.Y, log->wheelHadControl,
                    log->sourceItem ? log->sourceItem->ToString()->Data() : L"<null>",
                    log->sourceBounds.X, log->sourceBounds.Y, log->sourceBounds.Width, log->sourceBounds.Height);

                // Input preconditions: the wheel landed on the probe point (within the 1 px precision of injected
                // input; every probe is at least 2 px from a decision boundary) with Ctrl down.
                VERIFY_ARE_EQUAL(1, log->wheelEvents);
                VERIFY_IS_TRUE(log->wheelHadControl);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(testProbe.x - log->wheelPosition.X), c_pointerTolerance);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(testProbe.y - log->wheelPosition.Y), c_pointerTolerance);

                VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
                VERIFY_ARE_EQUAL(1, log->zoomOutStarted);
                VERIFY_ARE_EQUAL(1, log->zoomOutCompleted);

                // The source item is the closest item, and its bounds are that item's container in ListView coordinates.
                // The items are strings, which are boxed per access, so the item is identified by value: its index in
                // Items (value equality) and its text.
                VERIFY_IS_NOT_NULL(log->sourceItem);
                if (log->sourceItem != nullptr)
                {
                    unsigned int sourceIndex = itemCount;
                    VERIFY_IS_TRUE(scene.zoomedIn->Items->IndexOf(log->sourceItem, &sourceIndex));
                    VERIFY_ARE_EQUAL(testProbe.expectedIndex, sourceIndex);
                    VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(scene.zoomedIn->Items->GetAt(testProbe.expectedIndex)->ToString(), log->sourceItem->ToString()));
                }

                auto container = safe_cast<xaml::FrameworkElement^>(scene.zoomedIn->ContainerFromIndex(testProbe.expectedIndex));
                const auto containerOffset = container->TransformToVisual(scene.zoomedIn)->TransformPoint(wf::Point(0, 0));
                VERIFY_ARE_EQUAL(containerOffset.X, log->sourceBounds.X);
                VERIFY_ARE_EQUAL(containerOffset.Y, log->sourceBounds.Y);
                VERIFY_ARE_EQUAL(static_cast<float>(c_items[testProbe.expectedIndex].width), log->sourceBounds.Width);
                VERIFY_ARE_EQUAL(static_cast<float>(c_items[testProbe.expectedIndex].height), log->sourceBounds.Height);

                scene.semanticZoom->ToggleActiveView();
            });

            VERIFY_IS_TRUE(log->zoomInCompletedEvent->WaitForNoThrow(c_viewChangeTimeout));
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
                VERIFY_ARE_EQUAL(1, log->zoomInCompleted);
            });
        }
    }

    void SemanticZoomClosestItemIntegrationTests::VerifyCtrlWheelZoomOutClosestItemDistanceCases()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

        const unsigned int itemCount = ARRAYSIZE(c_items);

        for (const auto& testCase : c_distanceCases)
        {
            LOG_OUTPUT(L"Distance case '%s', expecting i%u.", testCase.description, testCase.expectedIndex);
            VERIFY_IS_LESS_THAN(testCase.expectedIndex, itemCount);

            // Fresh per-case state: a late event from an earlier scene only touches that scene's own log.
            auto log = std::make_shared<ZoomLog>();
            ClosestItemScene scene;
            wf::Point landing = {};
            auto viewChangeStarted = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeStarted);
            auto viewChangeCompleted = CreateSafeEventRegistration(xaml_controls::SemanticZoom, ViewChangeCompleted);

            // Removes the wheel handler and releases this case's XAML objects on the UI thread before the next case
            // replaces the window content with a new scene.
            auto releaseScene = wil::scope_exit([&]()
            {
                // Each registration holds a strong reference to the SemanticZoom; drop those while the scene still holds one.
                try
                {
                    if (viewChangeStarted.IsAttached())
                    {
                        viewChangeStarted.Detach();
                    }
                    if (viewChangeCompleted.IsAttached())
                    {
                        viewChangeCompleted.Detach();
                    }
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to detach the SemanticZoom view change handlers.");
                }

                try
                {
                    RunOnUIThread([&]()
                    {
                        if (scene.zoomedIn != nullptr && scene.wheelHandler != nullptr)
                        {
                            scene.zoomedIn->RemoveHandler(xaml::UIElement::PointerWheelChangedEvent, scene.wheelHandler);
                        }
                        log->panel = nullptr;
                        scene = ClosestItemScene();
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release the SemanticZoom scene.");
                }
            });

            RunOnUIThread([&]()
            {
                scene = LoadScene();
                viewChangeStarted.Attach(scene.semanticZoom, CreateViewChangeStartedHandler(log));
                viewChangeCompleted.Attach(scene.semanticZoom, CreateViewChangeCompletedHandler(log));
                scene.wheelHandler = CreateWheelHandler(log);
                scene.zoomedIn->AddHandler(xaml::UIElement::PointerWheelChangedEvent, scene.wheelHandler, true /*handledEventsToo*/);
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Mouse zooming requires a zoomable ScrollViewer in the SemanticZoom template.
                auto templateRoot = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(scene.semanticZoom, 0));
                auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(templateRoot->FindName(L"ScrollViewer"));
                VERIFY_IS_NOT_NULL(scrollViewer);
                scrollViewer->ZoomMode = xaml_controls::ZoomMode::Enabled;

                auto panel = scene.zoomedIn->ItemsPanelRoot;
                VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::Canvas^>(panel));
                log->panel = panel;

                // Items are placed at exact (possibly half-pixel) offsets, so layout rounding is turned off.
                scene.zoomedIn->UseLayoutRounding = false;
                panel->UseLayoutRounding = false;

                const auto target = panel->TransformToVisual(scene.overlay)->TransformPoint(c_distanceProbePoint);
                xaml_controls::Canvas::SetLeft(scene.probe, target.X - 1);
                xaml_controls::Canvas::SetTop(scene.probe, target.Y - 1);
            });
            TestServices::WindowHelper->WaitForIdle();

            // A wheel without Ctrl does not zoom; it reports where the pointer lands for this probe.
            TestServices::InputHelper->ScrollMouseWheel(scene.probe, -1);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, log->wheelEvents);
                VERIFY_IS_FALSE(log->wheelHadControl);
                VERIFY_ARE_EQUAL(0, log->zoomOutStarted);
                VERIFY_IS_TRUE(scene.semanticZoom->IsZoomedInViewActive);
                landing = log->wheelPosition;
                LOG_OUTPUT(L"Pointer lands at (%.2f, %.2f).", landing.X, landing.Y);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(c_distanceProbePoint.X - landing.X), c_pointerTolerance);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(c_distanceProbePoint.Y - landing.Y), c_pointerTolerance);

                VERIFY_ARE_EQUAL(itemCount, scene.zoomedIn->Items->Size);
                for (unsigned int i = 0; i < itemCount; ++i)
                {
                    auto container = dynamic_cast<xaml_controls::ListViewItem^>(scene.zoomedIn->ContainerFromIndex(i));
                    VERIFY_IS_NOT_NULL(container);
                    container->UseLayoutRounding = false;
                    xaml_controls::Canvas::SetLeft(container, landing.X + testCase.items[i].x);
                    xaml_controls::Canvas::SetTop(container, landing.Y + testCase.items[i].y);
                    container->Width = testCase.items[i].width;
                    container->Height = testCase.items[i].height;
                }

                log->wheelEvents = 0;
                log->wheelHadControl = false;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Precondition: every item is exactly where the case puts it relative to the pointer.
                for (unsigned int i = 0; i < itemCount; ++i)
                {
                    auto container = safe_cast<xaml::FrameworkElement^>(scene.zoomedIn->ContainerFromIndex(i));
                    const auto offset = container->TransformToVisual(log->panel)->TransformPoint(wf::Point(0, 0));
                    VERIFY_ARE_EQUAL(static_cast<float>(landing.X + testCase.items[i].x), offset.X);
                    VERIFY_ARE_EQUAL(static_cast<float>(landing.Y + testCase.items[i].y), offset.Y);
                    VERIFY_ARE_EQUAL(testCase.items[i].width, container->ActualWidth);
                    VERIFY_ARE_EQUAL(testCase.items[i].height, container->ActualHeight);
                }
            });

            {
                PressControl(true);
                auto releaseControl = wil::scope_exit([]()
                {
                    try
                    {
                        PressControl(false);
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Failed to release the Ctrl key.");
                    }
                });
                TestServices::InputHelper->ScrollMouseWheel(scene.probe, -1);

                // The wheel is injected asynchronously and SemanticZoom reads the current Ctrl state when it handles
                // it, so keep Ctrl down until the zoom out has started.
                VERIFY_IS_TRUE(log->zoomOutStartedEvent->WaitForNoThrow(c_viewChangeTimeout));
            }

            VERIFY_IS_TRUE(log->zoomOutCompletedEvent->WaitForNoThrow(c_viewChangeTimeout));
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Wheel at (%.2f, %.2f) with Ctrl=%d; source item '%s' bounds (%.1f, %.1f) %.1fx%.1f.",
                    log->wheelPosition.X, log->wheelPosition.Y, log->wheelHadControl,
                    log->sourceItem ? log->sourceItem->ToString()->Data() : L"<null>",
                    log->sourceBounds.X, log->sourceBounds.Y, log->sourceBounds.Width, log->sourceBounds.Height);

                // Input preconditions: the same injection lands on the same point, now with Ctrl down.
                VERIFY_ARE_EQUAL(1, log->wheelEvents);
                VERIFY_IS_TRUE(log->wheelHadControl);
                VERIFY_ARE_EQUAL(landing.X, log->wheelPosition.X);
                VERIFY_ARE_EQUAL(landing.Y, log->wheelPosition.Y);

                VERIFY_IS_FALSE(scene.semanticZoom->IsZoomedInViewActive);
                VERIFY_ARE_EQUAL(1, log->zoomOutStarted);
                VERIFY_ARE_EQUAL(1, log->zoomOutCompleted);

                // The source item is the closest item (identified by value), and its bounds are that item's container.
                VERIFY_IS_NOT_NULL(log->sourceItem);
                if (log->sourceItem != nullptr)
                {
                    unsigned int sourceIndex = itemCount;
                    VERIFY_IS_TRUE(scene.zoomedIn->Items->IndexOf(log->sourceItem, &sourceIndex));
                    VERIFY_ARE_EQUAL(testCase.expectedIndex, sourceIndex);
                    VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(scene.zoomedIn->Items->GetAt(testCase.expectedIndex)->ToString(), log->sourceItem->ToString()));
                }

                auto container = safe_cast<xaml::FrameworkElement^>(scene.zoomedIn->ContainerFromIndex(testCase.expectedIndex));
                const auto containerOffset = container->TransformToVisual(scene.zoomedIn)->TransformPoint(wf::Point(0, 0));
                VERIFY_ARE_EQUAL(containerOffset.X, log->sourceBounds.X);
                VERIFY_ARE_EQUAL(containerOffset.Y, log->sourceBounds.Y);
                VERIFY_ARE_EQUAL(static_cast<float>(testCase.items[testCase.expectedIndex].width), log->sourceBounds.Width);
                VERIFY_ARE_EQUAL(static_cast<float>(testCase.items[testCase.expectedIndex].height), log->sourceBounds.Height);
            });
        }
    }

} } } } } }
