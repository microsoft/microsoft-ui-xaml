// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "VirtualizingStackPanelCoverageIntegrationTests.h"

#include <collection.h>
#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define VSP_COVERAGE_XMLNS L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace VirtualizingStackPanelCoverageLocal
{
    // An item that, once armed, asks its panel to scroll from inside its own MeasureOverride.
    [wf::Metadata::WebHostHidden]
    public ref class OffsetRequestingGrid sealed : public xaml_controls::Grid
    {
    public:
        OffsetRequestingGrid()
            : m_armed(false)
            , m_requestCount(0)
        {}

        void Arm(xaml_controls::VirtualizingStackPanel^ panel)
        {
            m_panel = Platform::WeakReference(panel);
            m_armed = true;
        }

        property int RequestCount
        {
            int get() { return m_requestCount; }
        }

    protected:
        wf::Size MeasureOverride(wf::Size availableSize) override
        {
            if (m_armed)
            {
                m_armed = false;
                auto panel = m_panel.Resolve<xaml_controls::VirtualizingStackPanel>();
                if (panel)
                {
                    ++m_requestCount;
                    panel->SetVerticalOffset(3);
                    panel->SetHorizontalOffset(3);
                }
            }
            return xaml_controls::Grid::MeasureOverride(availableSize);
        }

    private:
        Platform::WeakReference m_panel;
        bool m_armed;
        int m_requestCount;
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace VirtualizingStackPanelCoverage {

    namespace
    {
        const double c_tolerance = 0.001;

        struct Scene
        {
            xaml_controls::ItemsControl^ host = nullptr;
            xaml_controls::ScrollViewer^ viewer = nullptr;
            xaml_controls::VirtualizingStackPanel^ panel = nullptr;
            Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
        };

        struct Metrics
        {
            double verticalOffset = 0;
            double horizontalOffset = 0;
            double extentHeight = 0;
            double extentWidth = 0;
            double viewportHeight = 0;
            double viewportWidth = 0;
        };

        bool IsClose(double expected, double actual)
        {
            return std::abs(expected - actual) < c_tolerance;
        }

        enum class WheelCommand { None, Up, Down };

        // Shared with a PointerWheelChanged handler; only accessed on the UI thread.
        struct WheelHandlerState
        {
            WheelCommand command = WheelCommand::None;
            int calls = 0;
            HRESULT hr = S_OK;
        };

        // Loads the markup (after the optional prepare step) as window content and waits for Loaded and idle.
        // Returns null when loading failed; callers return early then.
        xaml::FrameworkElement^ LoadContent(Platform::String^ markup, const std::function<void(xaml::FrameworkElement^)>& prepare = nullptr)
        {
            xaml::FrameworkElement^ root = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            RunOnUIThread([&]()
            {
                try
                {
                    root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(markup));
                    if (prepare)
                    {
                        prepare(root);
                    }
                    loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                    TestServices::WindowHelper->WindowContent = root;
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                    root = nullptr;
                }
            });
            if (!root || !loadedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)))
            {
                VERIFY_FAIL(L"The test content did not load.");
                return nullptr;
            }
            TestServices::WindowHelper->WaitForIdle();
            return root;
        }

        Platform::Collections::Vector<Platform::Object^>^ MakeItems(unsigned int count)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (unsigned int i = 0; i < count; ++i)
            {
                items->Append(ref new Platform::String((L"i" + std::to_wstring(i)).c_str()));
            }
            return items;
        }

        std::wstring Text(Platform::Object^ item)
        {
            auto text = dynamic_cast<Platform::String^>(item);
            return text ? std::wstring(text->Data()) : std::wstring();
        }

        // An ItemsControl whose template is a ScrollViewer around the ItemsPresenter and whose items panel is a
        // VirtualizingStackPanel; items are 40px along the stacking direction and 60px across it (non-square, so width/height
        // mix-ups show). The vertical list is 200x400 (10 items per viewport), the horizontal one 400x200. The items source is
        // set before the control enters the tree. The optional attributes are added to the template's ScrollViewer and to the
        // panel.
        Scene LoadList(bool horizontal, Platform::Collections::Vector<Platform::Object^>^ items, const wchar_t* hostAttributes = L"",
            const wchar_t* viewerAttributes = L"", const wchar_t* panelAttributes = L"")
        {
            Scene scene;
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));
            const std::wstring markup = std::wstring(
                L"<Grid " VSP_COVERAGE_XMLNS L" Width='600' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ItemsControl x:Name='host' HorizontalAlignment='Left' VerticalAlignment='Top' ")
                + (horizontal ? L"Width='400' Height='200' " : L"Width='200' Height='400' ") + hostAttributes + L">"
                L"    <ItemsControl.Template><ControlTemplate TargetType='ItemsControl'><ScrollViewer "
                + (horizontal
                    ? L"HorizontalScrollBarVisibility='Auto' HorizontalScrollMode='Enabled' VerticalScrollBarVisibility='Disabled' VerticalScrollMode='Disabled'"
                    : L"VerticalScrollBarVisibility='Auto'")
                + L" " + viewerAttributes + L"><ItemsPresenter/></ScrollViewer></ControlTemplate></ItemsControl.Template>"
                L"    <ItemsControl.ItemsPanel><ItemsPanelTemplate><VirtualizingStackPanel Orientation='"
                + (horizontal ? L"Horizontal" : L"Vertical") + L"' " + panelAttributes + L"/></ItemsPanelTemplate></ItemsControl.ItemsPanel>"
                L"    <ItemsControl.ItemTemplate><DataTemplate><Border "
                + (horizontal ? L"Width='40' Height='60'" : L"Width='60' Height='40'")
                + L"><TextBlock Text='{Binding}'/></Border></DataTemplate></ItemsControl.ItemTemplate>"
                L"  </ItemsControl>"
                L"</Grid>";
            auto root = LoadContent(ref new Platform::String(markup.c_str()), [items](xaml::FrameworkElement^ root)
            {
                safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"host"))->ItemsSource = items;
            });
            if (!root)
            {
                return scene;
            }
            RunOnUIThread([&]()
            {
                scene.host = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"host"));
                scene.viewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.host);
                scene.panel = dynamic_cast<xaml_controls::VirtualizingStackPanel^>(scene.host->ItemsPanelRoot);
                scene.items = items;
                VERIFY_IS_NOT_NULL(scene.viewer);
                VERIFY_IS_NOT_NULL(scene.panel);
            });
            if (!scene.viewer)
            {
                scene.panel = nullptr;
            }
            return scene;
        }

        // Must run on the UI thread.
        Metrics Read(xaml_controls::VirtualizingStackPanel^ panel)
        {
            Metrics m;
            m.verticalOffset = panel->VerticalOffset;
            m.horizontalOffset = panel->HorizontalOffset;
            m.extentHeight = panel->ExtentHeight;
            m.extentWidth = panel->ExtentWidth;
            m.viewportHeight = panel->ViewportHeight;
            m.viewportWidth = panel->ViewportWidth;
            return m;
        }

        // Runs the command on the UI thread, completes layout and returns the panel's scroll metrics right after it.
        template <typename TCommand>
        Metrics Do(xaml_controls::VirtualizingStackPanel^ panel, const TCommand& command)
        {
            Metrics m;
            RunOnUIThread([&]()
            {
                command();
                panel->UpdateLayout();
                m = Read(panel);
            });
            TestServices::WindowHelper->WaitForIdle();
            LOG_OUTPUT(L"Offset (h %.3f, v %.3f), extent (%.3f, %.3f), viewport (%.3f, %.3f)",
                m.horizontalOffset, m.verticalOffset, m.extentWidth, m.extentHeight, m.viewportWidth, m.viewportHeight);
            return m;
        }

        // Must run on the UI thread. Content of the realized container at the index, or "" when not realized.
        std::wstring ContainerText(xaml_controls::ItemsControl^ host, int index)
        {
            auto container = dynamic_cast<xaml_controls::ContentPresenter^>(host->ContainerFromIndex(index));
            return container ? Text(container->Content) : std::wstring();
        }

        // Must run on the UI thread. Every realized container shows the item at its index and maps back to that index.
        // Returns the number of realized containers.
        unsigned int VerifyContainersMatchItems(const Scene& scene)
        {
            unsigned int realized = 0;
            unsigned int mismatches = 0;
            for (unsigned int i = 0; i < scene.items->Size; ++i)
            {
                auto container = scene.host->ContainerFromIndex(i);
                if (!container)
                {
                    continue;
                }
                ++realized;
                const auto expected = Text(scene.items->GetAt(i));
                const auto actual = ContainerText(scene.host, i);
                if (expected != actual || scene.host->IndexFromContainer(container) != static_cast<int>(i))
                {
                    if (mismatches++ == 0)
                    {
                        LOG_OUTPUT(L"Container %u shows '%s' (index %d), expected '%s'.", i, actual.c_str(), scene.host->IndexFromContainer(container), expected.c_str());
                    }
                }
            }
            LOG_OUTPUT(L"%u realized containers, %u panel children.", realized, scene.panel->Children->Size);
            VERIFY_ARE_EQUAL(0u, mismatches);
            VERIFY_IS_GREATER_THAN(realized, 0u);
            return realized;
        }

        // Must run on the UI thread. Position of the realized container along the stacking direction, relative to the panel,
        // which arranges its containers at their unscrolled extent position.
        float PositionInPanel(const Scene& scene, int index, bool horizontal = false)
        {
            auto container = dynamic_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(index));
            if (!container)
            {
                return -1.0f;
            }
            const auto point = container->TransformToVisual(scene.panel)->TransformPoint(wf::Point(0, 0));
            return horizontal ? point.X : point.Y;
        }

        // Must run on the UI thread. Position of the realized container along the stacking direction, relative to the viewer.
        float PositionInViewer(const Scene& scene, int index, bool horizontal = false)
        {
            auto container = dynamic_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(index));
            if (!container || !scene.viewer)
            {
                return -1.0f;
            }
            const auto point = container->TransformToVisual(scene.viewer)->TransformPoint(wf::Point(0, 0));
            return horizontal ? point.X : point.Y;
        }

        // Must run on the UI thread.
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
    }

    bool VirtualizingStackPanelCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool VirtualizingStackPanelCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool VirtualizingStackPanelCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyLineAndPageCommandsScrollVerticalPanel()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList(false, MakeItems(50));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        const auto initial = Do(panel, []() {});
        VERIFY_ARE_EQUAL(50.0, initial.extentHeight);
        VERIFY_IS_TRUE(IsClose(10.0, initial.viewportHeight));
        VERIFY_ARE_EQUAL(0.0, initial.verticalOffset);
        const double viewport = initial.viewportHeight;
        const double maxOffset = initial.extentHeight - viewport;

        // A line is 16px, 0.4 of a 40px item.
        VERIFY_IS_TRUE(IsClose(0.4, Do(panel, [&]() { panel->LineDown(); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(0.8, Do(panel, [&]() { panel->LineDown(); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(0.4, Do(panel, [&]() { panel->LineUp(); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->LineUp(); }).verticalOffset));
        VERIFY_ARE_EQUAL(0.0, Do(panel, [&]() { panel->LineUp(); }).verticalOffset);

        // The panel does not scroll across its stacking direction.
        auto m = Do(panel, [&]() { panel->LineRight(); panel->PageRight(); });
        VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        m = Do(panel, [&]() { panel->LineLeft(); panel->PageLeft(); });
        VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);

        // A page is one viewport.
        VERIFY_IS_TRUE(IsClose(viewport, Do(panel, [&]() { panel->PageDown(); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(2 * viewport, Do(panel, [&]() { panel->PageDown(); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(viewport, Do(panel, [&]() { panel->PageUp(); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->PageUp(); }).verticalOffset));
        VERIFY_ARE_EQUAL(0.0, Do(panel, [&]() { panel->PageUp(); }).verticalOffset);

        // Line commands issued before layout start from the requested offset, far beyond the realized items.
        VERIFY_IS_TRUE(IsClose(30.4, Do(panel, [&]() { panel->SetVerticalOffset(30); panel->LineDown(); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->SetVerticalOffset(0); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(29.6, Do(panel, [&]() { panel->SetVerticalOffset(30); panel->LineUp(); }).verticalOffset));

        // Offsets clamp to [0, extent - viewport].
        VERIFY_IS_TRUE(IsClose(maxOffset, Do(panel, [&]() { panel->SetVerticalOffset(1000); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(maxOffset, Do(panel, [&]() { panel->LineDown(); panel->PageDown(); }).verticalOffset));
        VERIFY_ARE_EQUAL(0.0, Do(panel, [&]() { panel->SetVerticalOffset(-5); }).verticalOffset);
        VERIFY_IS_TRUE(IsClose(maxOffset, Do(panel, [&]() { panel->SetVerticalOffset(maxOffset); }).verticalOffset));

        // At the end, 60 more pixels of viewport (1.5 items) are filled with earlier items, so the offset becomes fractional.
        m = Do(panel, [&]() { scene.host->Height = 460; });
        VERIFY_IS_TRUE(IsClose(viewport + 1.5, m.viewportHeight));
        VERIFY_IS_TRUE(IsClose(m.extentHeight - m.viewportHeight, m.verticalOffset));
        VERIFY_IS_TRUE(IsClose(maxOffset - 1.5, m.verticalOffset));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i49"), ContainerText(scene.host, 49));
            VERIFY_ARE_EQUAL(std::wstring(L"i38"), ContainerText(scene.host, 38));
            // Items are arranged at their extent position; the last one ends at the bottom of the 460px viewport.
            VERIFY_IS_TRUE(IsClose(40.0 * 38, PositionInPanel(scene, 38)));
            VERIFY_IS_TRUE(IsClose(40.0 * 49, PositionInPanel(scene, 49)));
            VERIFY_IS_TRUE(IsClose(420.0, PositionInViewer(scene, 49)));
            VerifyContainersMatchItems(scene);
        });
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyLineAndPageCommandsScrollHorizontalPanel()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList(true, MakeItems(50));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        const auto initial = Do(panel, []() {});
        VERIFY_ARE_EQUAL(50.0, initial.extentWidth);
        VERIFY_IS_TRUE(IsClose(10.0, initial.viewportWidth));
        const double viewport = initial.viewportWidth;
        const double maxOffset = initial.extentWidth - viewport;

        VERIFY_IS_TRUE(IsClose(0.4, Do(panel, [&]() { panel->LineRight(); }).horizontalOffset));
        VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->LineLeft(); }).horizontalOffset));
        VERIFY_ARE_EQUAL(0.0, Do(panel, [&]() { panel->LineLeft(); panel->LineLeft(); }).horizontalOffset);

        // The same line request repeated from the same state before layout resolves to the same offset.
        VERIFY_IS_TRUE(IsClose(0.4, Do(panel, [&]() { panel->LineRight(); panel->SetHorizontalOffset(0); panel->LineRight(); }).horizontalOffset));

        // Vertical commands don't scroll a horizontal panel.
        auto m = Do(panel, [&]() { panel->LineDown(); panel->PageDown(); });
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        VERIFY_IS_TRUE(IsClose(0.4, m.horizontalOffset));
        m = Do(panel, [&]() { panel->LineUp(); panel->PageUp(); });
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        VERIFY_IS_TRUE(IsClose(0.4, m.horizontalOffset));

        VERIFY_IS_TRUE(IsClose(0.4 + viewport, Do(panel, [&]() { panel->PageRight(); }).horizontalOffset));
        VERIFY_IS_TRUE(IsClose(0.4, Do(panel, [&]() { panel->PageLeft(); }).horizontalOffset));
        VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->PageLeft(); }).horizontalOffset));

        VERIFY_IS_TRUE(IsClose(29.6, Do(panel, [&]() { panel->SetHorizontalOffset(30); panel->LineLeft(); }).horizontalOffset));
        VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->SetHorizontalOffset(0); }).horizontalOffset));
        VERIFY_IS_TRUE(IsClose(30.4, Do(panel, [&]() { panel->SetHorizontalOffset(30); panel->LineRight(); }).horizontalOffset));

        VERIFY_IS_TRUE(IsClose(maxOffset, Do(panel, [&]() { panel->SetHorizontalOffset(1000); }).horizontalOffset));
        m = Do(panel, [&]() { scene.host->Width = 460; });
        VERIFY_IS_TRUE(IsClose(viewport + 1.5, m.viewportWidth));
        VERIFY_IS_TRUE(IsClose(maxOffset - 1.5, m.horizontalOffset));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i38"), ContainerText(scene.host, 38));
            VERIFY_IS_TRUE(IsClose(40.0 * 38, PositionInPanel(scene, 38, true)));
            VERIFY_IS_TRUE(IsClose(420.0, PositionInViewer(scene, 49, true)));
        });

        // Changing Orientation resets scrolling, even when it is changed back before the next layout.
        m = Do(panel, [&]() { panel->SetHorizontalOffset(20); });
        VERIFY_IS_TRUE(IsClose(20.0, m.horizontalOffset));
        m = Do(panel, [&]()
        {
            panel->Orientation = xaml_controls::Orientation::Vertical;
            panel->Orientation = xaml_controls::Orientation::Horizontal;
        });
        VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);
        VERIFY_ARE_EQUAL(50.0, m.extentWidth);
        m = Do(panel, [&]() { panel->Orientation = xaml_controls::Orientation::Vertical; });
        VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        VERIFY_ARE_EQUAL(50.0, m.extentHeight);
        // The items are 60px tall: the 200px panel shows 3 1/3 of them and they stack at 60px.
        VERIFY_IS_TRUE(IsClose(200.0 / 60, m.viewportHeight));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i0"), ContainerText(scene.host, 0));
            VERIFY_IS_TRUE(IsClose(0.0, PositionInPanel(scene, 0)));
            VERIFY_IS_TRUE(IsClose(60.0, PositionInPanel(scene, 1)));
        });
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyMouseWheelCommandsScrollAlongPhysicalOrientation()
    {
        TestCleanupWrapper cleanup;

        // One notch is max(48, 15% of the panel size) pixels: 60px of a 400px panel, 1.5 items. Across the stacking
        // direction the 200px size would give 48px, so the two dimensions are distinguishable.
        {
            auto scene = LoadList(false, MakeItems(50));
            if (!scene.panel)
            {
                return;
            }
            auto panel = scene.panel;
            RunOnUIThread([&]() { VERIFY_ARE_EQUAL(400.0f, panel->DesiredSize.Height); });
            VERIFY_IS_TRUE(IsClose(1.5, Do(panel, [&]() { panel->MouseWheelDown(); }).verticalOffset));
            VERIFY_IS_TRUE(IsClose(3.0, Do(panel, [&]() { panel->MouseWheelDown(); }).verticalOffset));
            VERIFY_IS_TRUE(IsClose(1.5, Do(panel, [&]() { panel->MouseWheelUp(); }).verticalOffset));
            VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->MouseWheelUp(); }).verticalOffset));
            VERIFY_ARE_EQUAL(0.0, Do(panel, [&]() { panel->MouseWheelUp(); }).verticalOffset);
            auto m = Do(panel, [&]() { panel->MouseWheelRight(); });
            VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);
            VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
            m = Do(panel, [&]() { panel->MouseWheelLeft(); });
            VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);
            VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        }

        auto scene = LoadList(true, MakeItems(50));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(400.0f, panel->DesiredSize.Width); });
        auto m = Do(panel, [&]() { panel->MouseWheelDown(); });
        VERIFY_IS_TRUE(IsClose(1.5, m.horizontalOffset));
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->MouseWheelUp(); }).horizontalOffset));
        VERIFY_ARE_EQUAL(0.0, Do(panel, [&]() { panel->MouseWheelUp(); }).horizontalOffset);
        VERIFY_IS_TRUE(IsClose(1.5, Do(panel, [&]() { panel->MouseWheelRight(); }).horizontalOffset));
        VERIFY_IS_TRUE(IsClose(3.0, Do(panel, [&]() { panel->MouseWheelRight(); }).horizontalOffset));
        VERIFY_IS_TRUE(IsClose(1.5, Do(panel, [&]() { panel->MouseWheelLeft(); }).horizontalOffset));
        VERIFY_IS_TRUE(IsClose(0.0, Do(panel, [&]() { panel->MouseWheelLeft(); }).horizontalOffset));
        m = Do(panel, [&]() { panel->MouseWheelLeft(); });
        VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyCtrlMouseWheelDoesNotScrollPanel()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList(false, MakeItems(50));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        VERIFY_IS_TRUE(IsClose(3.0, Do(panel, [&]() { panel->SetVerticalOffset(3); }).verticalOffset));

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
        auto releaseCtrl = wil::scope_exit([]()
        {
            try
            {
                TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        auto m = Do(panel, [&]() { VERIFY_SUCCEEDED(CallAndCapture([&]() { panel->MouseWheelDown(); })); });
        VERIFY_IS_TRUE(IsClose(3.0, m.verticalOffset));
        m = Do(panel, [&]() { VERIFY_SUCCEEDED(CallAndCapture([&]() { panel->MouseWheelUp(); })); });
        VERIFY_IS_TRUE(IsClose(3.0, m.verticalOffset));
        VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);

        releaseCtrl.reset();
        VERIFY_IS_TRUE(IsClose(4.5, Do(panel, [&]() { panel->MouseWheelDown(); }).verticalOffset));
        VERIFY_IS_TRUE(IsClose(3.0, Do(panel, [&]() { panel->MouseWheelUp(); }).verticalOffset));
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyCtrlMouseWheelIsPassedToScrollOwner()
    {
        TestCleanupWrapper cleanup;
        // The viewer can zoom between 1 and 4 and stops zoom chaining at those limits, so a wheel handed to it with the opposite
        // zoom direction at a limit is dropped (DirectManipulation takes the actual direction from the wheel message, so a
        // missing direction is not distinguishable). The transparent panel background makes the whole viewport hit the panel.
        auto scene = LoadList(false, MakeItems(50), L"",
            L"ZoomMode='Enabled' MinZoomFactor='1' MaxZoomFactor='4' IsZoomChainingEnabled='True'", L"Background='Transparent'");
        if (!scene.panel)
        {
            return;
        }
        auto viewer = scene.viewer;

        // The viewer hands only the pointer-wheel message currently being routed to DirectManipulation, so the panel's wheel
        // commands are called from a PointerWheelChanged handler on the panel. The handler marks the event handled, so the
        // viewer never processes the wheel itself.
        auto state = std::make_shared<WheelHandlerState>();
        auto viewChangedEvent = std::make_shared<Event>();
        auto wheelRegistration = CreateSafeEventRegistration(xaml::UIElement, PointerWheelChanged);
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        RunOnUIThread([&]()
        {
            wheelRegistration.Attach(scene.panel, ref new xaml_input::PointerEventHandler(
                [state](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
            {
                auto panel = safe_cast<xaml_controls::VirtualizingStackPanel^>(sender);
                ++state->calls;
                if (state->command == WheelCommand::Up)
                {
                    state->hr = CallAndCapture([&]() { panel->MouseWheelUp(); });
                }
                else if (state->command == WheelCommand::Down)
                {
                    state->hr = CallAndCapture([&]() { panel->MouseWheelDown(); });
                }
                args->Handled = true;
            }));
            viewChangedRegistration.Attach(viewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [viewChangedEvent](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
            {
                if (!args->IsIntermediate)
                {
                    viewChangedEvent->Set();
                }
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        float zoomFactor = 0;
        auto readZoom = [&]()
        {
            RunOnUIThread([&]() { zoomFactor = viewer->ZoomFactor; });
            LOG_OUTPUT(L"ZoomFactor %.4f", zoomFactor);
            return zoomFactor;
        };
        // Injects Ctrl+wheel notches over the list with the given handler command and verifies the handler ran once and the
        // panel command succeeded.
        auto wheel = [&](WheelCommand command, int notches)
        {
            RunOnUIThread([&]() { state->command = command; state->hr = E_PENDING; });
            viewChangedEvent->Reset();
            int callsBefore = 0;
            RunOnUIThread([&]() { callsBefore = state->calls; });
            TestServices::InputHelper->ScrollMouseWheel(scene.host, notches);
            int calls = callsBefore;
            HRESULT hr = E_PENDING;
            for (int i = 0; i < 50 && calls == callsBefore; ++i)
            {
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]() { calls = state->calls; hr = state->hr; });
            }
            VERIFY_ARE_EQUAL(callsBefore + 1, calls);
            if (command != WheelCommand::None)
            {
                VERIFY_SUCCEEDED(hr);
            }
        };

        VERIFY_ARE_EQUAL(1.0f, readZoom());
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
        auto releaseCtrl = wil::scope_exit([]()
        {
            try
            {
                TestServices::WindowHelper->WaitForIdle();
                TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Control: the handled Ctrl+wheel that is not handed to the panel does not zoom.");
        wheel(WheelCommand::None, 1);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(viewChangedEvent->HasFired());
        VERIFY_ARE_EQUAL(1.0f, readZoom());

        LOG_OUTPUT(L"At the minimum zoom, Ctrl+wheel up through MouseWheelUp zooms in.");
        wheel(WheelCommand::Up, 1);
        VERIFY_IS_TRUE(viewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_GREATER_THAN(readZoom(), 1.01f);

        viewChangedEvent->Reset();
        RunOnUIThread([&]() { viewer->ChangeView(nullptr, nullptr, 4.0f, true /* disableAnimation */); });
        VERIFY_IS_TRUE(viewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(IsClose(4.0, readZoom()));

        LOG_OUTPUT(L"At the maximum zoom, Ctrl+wheel down through MouseWheelDown zooms out.");
        wheel(WheelCommand::Down, -1);
        VERIFY_IS_TRUE(viewChangedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_LESS_THAN(readZoom(), 3.99f);
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyMakeVisibleAndRegularSnapPointQueries()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        auto scene = LoadList(false, MakeItems(50));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        VERIFY_IS_TRUE(IsClose(5.0, Do(panel, [&]() { panel->SetVerticalOffset(5); }).verticalOffset));

        // MakeVisible is not supported by this panel: it reports an empty rectangle and leaves the offsets alone.
        auto m = Do(panel, [&]()
        {
            for (int index : { 5, 14 })
            {
                auto container = dynamic_cast<xaml::UIElement^>(scene.host->ContainerFromIndex(index));
                VERIFY_IS_NOT_NULL(container);
                if (container)
                {
                    VERIFY_IS_TRUE(xaml::RectHelper::GetIsEmpty(panel->MakeVisible(container, wf::Rect(0, 0, 40, 40))));
                }
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, CallAndCapture([&]() { panel->MakeVisible(nullptr, wf::Rect(0, 0, 40, 40)); }));
        });
        VERIFY_IS_TRUE(IsClose(5.0, m.verticalOffset));
        VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);

        RunOnUIThread([&]()
        {
            float offset = -1;
            VERIFY_IS_FALSE(panel->AreScrollSnapPointsRegular);
            VERIFY_IS_TRUE(FAILED(CallAndCapture([&]()
            {
                panel->GetRegularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Near, &offset);
            })));

            panel->AreScrollSnapPointsRegular = true;
            panel->Margin = xaml::Thickness{ 0, 3, 0, 5 };
            panel->UpdateLayout();
            VERIFY_IS_TRUE(panel->AreVerticalSnapPointsRegular);
            VERIFY_IS_FALSE(panel->AreHorizontalSnapPointsRegular);

            // The interval is the item size; Near and Far start at the leading and trailing margins, Center adds half an item.
            const struct { xaml_primitives::SnapPointsAlignment alignment; float offset; } expectations[] = {
                { xaml_primitives::SnapPointsAlignment::Near, 3.0f },
                { xaml_primitives::SnapPointsAlignment::Center, 23.0f },
                { xaml_primitives::SnapPointsAlignment::Far, 5.0f },
            };
            for (const auto& expected : expectations)
            {
                offset = -1;
                const float interval = panel->GetRegularSnapPoints(xaml_controls::Orientation::Vertical, expected.alignment, &offset);
                LOG_OUTPUT(L"Alignment %d: offset %.2f, interval %.2f", static_cast<int>(expected.alignment), offset, interval);
                VERIFY_ARE_EQUAL(40.0f, interval);
                VERIFY_ARE_EQUAL(expected.offset, offset);
            }

            offset = -1;
            VERIFY_ARE_EQUAL(0.0f, panel->GetRegularSnapPoints(xaml_controls::Orientation::Horizontal, xaml_primitives::SnapPointsAlignment::Near, &offset));
            VERIFY_ARE_EQUAL(0.0f, offset);
        });
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyInsertionIndexesInBothOrientations()
    {
        TestCleanupWrapper cleanup;

        // Five 40px items in a 400px panel: item k spans [40k, 40k + 40). Probes avoid exact midpoints and exact item
        // boundaries: GetClosestOrInsertionIndex applies its past-the-end check against the cumulative size at which it
        // matched an item, so a point exactly on item k's trailing edge reports the end of the panel instead of (k, k + 1).
        // For the last item and beyond the end only 'first' is asserted: the end-of-panel value of 'second' is not documented.
        struct Probe { float along; int first; int second; bool checkSecond; };
        const Probe probes[] = {
            { 10.0f, -1, 0, true }, { 19.5f, -1, 0, true }, { 20.5f, 0, 1, true }, { 39.5f, 0, 1, true },
            { 59.5f, 0, 1, true }, { 60.5f, 1, 2, true }, { 130.0f, 2, 3, true },
            { 170.0f, 3, 0, false }, { 190.0f, 4, 0, false }, { 300.0f, 4, 0, false },
        };

        for (bool horizontal : { false, true })
        {
            auto scene = LoadList(horizontal, MakeItems(5));
            if (!scene.panel)
            {
                return;
            }
            xaml_controls::IInsertionPanel^ insertionPanel = nullptr;
            RunOnUIThread([&]()
            {
                insertionPanel = safe_cast<xaml_controls::IInsertionPanel^>(scene.panel);
                for (const auto& probe : probes)
                {
                    int first = -2;
                    int second = -2;
                    insertionPanel->GetInsertionIndexes(horizontal ? wf::Point(probe.along, 20.0f) : wf::Point(20.0f, probe.along), &first, &second);
                    LOG_OUTPUT(L"%s probe at %.1f: first=%d second=%d", horizontal ? L"Horizontal" : L"Vertical", probe.along, first, second);
                    VERIFY_ARE_EQUAL(probe.first, first);
                    if (probe.checkSecond)
                    {
                        VERIFY_ARE_EQUAL(probe.second, second);
                    }
                }
            });
            if (!insertionPanel)
            {
                return;
            }

            HRESULT offThread = S_OK;
            try
            {
                int first = 0;
                int second = 0;
                insertionPanel->GetInsertionIndexes(wf::Point(10.0f, 10.0f), &first, &second);
            }
            catch (Platform::Exception^ e)
            {
                offThread = e->HResult;
            }
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThread);
            RunOnUIThread([&]() { insertionPanel = nullptr; });
        }
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyReplacingItemsUpdatesRecyclingPanel()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList(false, MakeItems(50));
        if (!scene.panel)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_controls::VirtualizationMode::Recycling, xaml_controls::VirtualizingStackPanel::GetVirtualizationMode(scene.host));
            VERIFY_IS_NULL(scene.host->ContainerFromIndex(45));
        });

        // Replace the first, a middle and the last visible item; neighbours keep their containers.
        for (int index : { 2, 0, 9 })
        {
            Platform::Object^ before = nullptr;
            Platform::Object^ after = nullptr;
            const int previous = index - 1;
            const int next = index + 1;
            RunOnUIThread([&]()
            {
                before = previous >= 0 ? scene.host->ContainerFromIndex(previous) : nullptr;
                after = scene.host->ContainerFromIndex(next);
            });
            const std::wstring replacement = L"r" + std::to_wstring(index);
            auto m = Do(scene.panel, [&]() { scene.items->SetAt(static_cast<unsigned int>(index), ref new Platform::String(replacement.c_str())); });
            VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
            VERIFY_ARE_EQUAL(50.0, m.extentHeight);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(50u, scene.host->Items->Size);
                VERIFY_ARE_EQUAL(replacement, ContainerText(scene.host, index));
                VERIFY_IS_TRUE(IsClose(40.0 * index, PositionInPanel(scene, index)));
                if (before)
                {
                    VERIFY_IS_TRUE(AreSameObject(before, scene.host->ContainerFromIndex(previous)));
                }
                if (after)
                {
                    VERIFY_IS_TRUE(AreSameObject(after, scene.host->ContainerFromIndex(next)));
                    VERIFY_IS_TRUE(IsClose(40.0 * next, PositionInPanel(scene, next)));
                }
                VerifyContainersMatchItems(scene);
            });
        }

        // An unrealized item is replaced without touching the realized containers.
        Platform::Object^ first = nullptr;
        RunOnUIThread([&]() { first = scene.host->ContainerFromIndex(1); });
        Do(scene.panel, [&]() { scene.items->SetAt(45, ref new Platform::String(L"r45")); });
        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(scene.host->ContainerFromIndex(45));
            VERIFY_IS_TRUE(AreSameObject(first, scene.host->ContainerFromIndex(1)));
            VerifyContainersMatchItems(scene);
        });
        VERIFY_IS_TRUE(IsClose(40.0, Do(scene.panel, [&]() { scene.panel->SetVerticalOffset(40); }).verticalOffset));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"r45"), ContainerText(scene.host, 45));
            VerifyContainersMatchItems(scene);
        });
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyStandardModeVirtualizationReleasesContainers()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList(false, MakeItems(200), L"VirtualizingStackPanel.VirtualizationMode='Standard'");
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;

        // Must run on the UI thread. In Standard mode every child of the panel is the container of an item.
        auto verifyNoRecycledChildren = [&]()
        {
            unsigned int orphans = 0;
            for (auto child : panel->Children)
            {
                if (scene.host->IndexFromContainer(child) < 0)
                {
                    ++orphans;
                }
            }
            VERIFY_ARE_EQUAL(0u, orphans);
        };

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_controls::VirtualizationMode::Standard, xaml_controls::VirtualizingStackPanel::GetVirtualizationMode(scene.host));
            VERIFY_ARE_EQUAL(std::wstring(L"i0"), ContainerText(scene.host, 0));
        });

        auto m = Do(panel, [&]() { scene.host->Height = 360; });
        VERIFY_IS_TRUE(IsClose(9.0, m.viewportHeight));
        RunOnUIThread([&]()
        {
            VerifyContainersMatchItems(scene);
            verifyNoRecycledChildren();
        });

        VERIFY_IS_TRUE(IsClose(150.0, Do(panel, [&]() { panel->SetVerticalOffset(150); }).verticalOffset));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i150"), ContainerText(scene.host, 150));
            VERIFY_IS_NULL(scene.host->ContainerFromIndex(0));
            VERIFY_IS_LESS_THAN(panel->Children->Size, 100u);
            VerifyContainersMatchItems(scene);
            verifyNoRecycledChildren();
        });

        VERIFY_ARE_EQUAL(0.0, Do(panel, [&]() { panel->SetVerticalOffset(0); }).verticalOffset);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i0"), ContainerText(scene.host, 0));
            VERIFY_IS_NULL(scene.host->ContainerFromIndex(150));
            VerifyContainersMatchItems(scene);
            verifyNoRecycledChildren();
        });

        m = Do(panel, [&]()
        {
            xaml_controls::VirtualizingStackPanel::SetVirtualizationMode(scene.host, xaml_controls::VirtualizationMode::Recycling);
            panel->InvalidateMeasure();
        });
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i0"), ContainerText(scene.host, 0));
            VerifyContainersMatchItems(scene);
        });
        VERIFY_IS_TRUE(IsClose(150.0, Do(panel, [&]() { panel->SetVerticalOffset(150); }).verticalOffset));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i150"), ContainerText(scene.host, 150));
            VERIFY_IS_TRUE(IsClose(40.0 * 150, PositionInPanel(scene, 150)));
            VerifyContainersMatchItems(scene);
        });
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyRemovingAndInsertingAroundRecycledContainers()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList(false, MakeItems(60));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        VERIFY_IS_TRUE(IsClose(20.0, Do(panel, [&]() { panel->SetVerticalOffset(20); }).verticalOffset));

        // Remove the item just before the first visible one, then a visible one.
        Do(panel, [&]() { scene.items->RemoveAt(19); });
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(59u, scene.host->Items->Size); VerifyContainersMatchItems(scene); });
        Do(panel, [&]() { scene.items->RemoveAt(22); });
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(58u, scene.host->Items->Size); VerifyContainersMatchItems(scene); });

        // A 3-item viewport leaves recycled containers in Children; remove a visible item next to them.
        auto m = Do(panel, [&]() { scene.host->Height = 120; });
        VERIFY_IS_TRUE(IsClose(3.0, m.viewportHeight));
        const int firstVisible = static_cast<int>(std::floor(m.verticalOffset + c_tolerance));
        LOG_OUTPUT(L"First visible item index: %d", firstVisible);
        RunOnUIThread([&]() { VerifyContainersMatchItems(scene); });
        Do(panel, [&]() { scene.items->RemoveAt(firstVisible + 1); });
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(57u, scene.host->Items->Size); VerifyContainersMatchItems(scene); });

        // Insert at the first visible position and at the end of the visible range.
        Do(panel, [&]() { scene.items->InsertAt(static_cast<unsigned int>(firstVisible), ref new Platform::String(L"n0")); });
        Do(panel, [&]() { scene.items->InsertAt(static_cast<unsigned int>(firstVisible + 3), ref new Platform::String(L"n1")); });
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(59u, scene.host->Items->Size);
            VERIFY_IS_NOT_NULL(scene.host->ContainerFromIndex(firstVisible));
            VerifyContainersMatchItems(scene);
        });

        // Scrolling back to the start shows the remaining original items in order.
        VERIFY_ARE_EQUAL(0.0, Do(panel, [&]() { panel->SetVerticalOffset(0); }).verticalOffset);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"i0"), ContainerText(scene.host, 0));
            VERIFY_IS_TRUE(IsClose(40.0, PositionInPanel(scene, 1)));
            VerifyContainersMatchItems(scene);
        });
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyOffsetRequestedDuringMeasureIsIgnored()
    {
        TestCleanupWrapper cleanup;
        // The horizontal panel has no upper clamp for SetHorizontalOffset, so only the in-measure check keeps it at 0 there.
        for (bool horizontal : { false, true })
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            RunOnUIThread([&]()
            {
                for (int i = 0; i < 20; ++i)
                {
                    auto item = ref new VirtualizingStackPanelCoverageLocal::OffsetRequestingGrid();
                    if (horizontal)
                    {
                        item->Width = 40;
                    }
                    else
                    {
                        item->Height = 40;
                    }
                    items->Append(item);
                }
            });
            auto scene = LoadList(horizontal, items);
            if (!scene.panel)
            {
                return;
            }
            auto panel = scene.panel;
            VirtualizingStackPanelCoverageLocal::OffsetRequestingGrid^ item = nullptr;
            auto m = Do(panel, [&]()
            {
                item = safe_cast<VirtualizingStackPanelCoverageLocal::OffsetRequestingGrid^>(items->GetAt(0));
                item->Arm(panel);
                item->InvalidateMeasure();
                panel->InvalidateMeasure();
            });
            VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
            VERIFY_ARE_EQUAL(0.0, m.horizontalOffset);
            VERIFY_ARE_EQUAL(20.0, horizontal ? m.extentWidth : m.extentHeight);
            RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1, item->RequestCount); });

            // The same request outside layout scrolls.
            m = Do(panel, [&]() { horizontal ? panel->SetHorizontalOffset(3) : panel->SetVerticalOffset(3); });
            VERIFY_IS_TRUE(IsClose(3.0, horizontal ? m.horizontalOffset : m.verticalOffset));
            RunOnUIThread([&]() { item = nullptr; });
        }
    }

    void VirtualizingStackPanelCoverageIntegrationTests::VerifyBatchedInsertsAndClearKeepContainersConsistent()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList(false, MakeItems(60));
        if (!scene.panel)
        {
            return;
        }
        auto panel = scene.panel;
        VERIFY_IS_TRUE(IsClose(20.0, Do(panel, [&]() { panel->SetVerticalOffset(20); }).verticalOffset));
        // A 3-item viewport keeps containers before and after the visible items.
        auto m = Do(panel, [&]() { scene.host->Height = 120; });
        VERIFY_IS_TRUE(IsClose(3.0, m.viewportHeight));
        const int firstVisible = static_cast<int>(std::floor(m.verticalOffset + c_tolerance));
        LOG_OUTPUT(L"First visible item index: %d", firstVisible);
        RunOnUIThread([&]() { VerifyContainersMatchItems(scene); });

        // Several inserts in one tick: one before the realized range and two at the old first visible position, which
        // land among the containers kept before the viewport before the panel has processed the first insert.
        m = Do(panel, [&]()
        {
            scene.items->InsertAt(0, ref new Platform::String(L"n0"));
            scene.items->InsertAt(static_cast<unsigned int>(firstVisible), ref new Platform::String(L"n1"));
            scene.items->InsertAt(static_cast<unsigned int>(firstVisible), ref new Platform::String(L"n2"));
        });
        VERIFY_ARE_EQUAL(63.0, m.extentHeight);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(63u, scene.host->Items->Size);
            VerifyContainersMatchItems(scene);
            // The item at the scroll offset is the one at the top of the viewport.
            const int top = static_cast<int>(std::floor(Read(panel).verticalOffset + c_tolerance));
            VERIFY_IS_NOT_NULL(scene.host->ContainerFromIndex(top));
            VERIFY_IS_TRUE(IsClose(0.0, PositionInViewer(scene, top)));
        });

        // Clearing the items releases every container; items added afterwards are shown from the top.
        m = Do(panel, [&]() { scene.items->Clear(); });
        VERIFY_ARE_EQUAL(0.0, m.extentHeight);
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0u, scene.host->Items->Size);
            VERIFY_IS_NULL(scene.host->ContainerFromIndex(0));
        });
        m = Do(panel, [&]()
        {
            for (int i = 0; i < 5; ++i)
            {
                scene.items->Append(ref new Platform::String((L"m" + std::to_wstring(i)).c_str()));
            }
        });
        VERIFY_ARE_EQUAL(5.0, m.extentHeight);
        VERIFY_ARE_EQUAL(0.0, m.verticalOffset);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"m0"), ContainerText(scene.host, 0));
            VERIFY_IS_TRUE(IsClose(0.0, PositionInViewer(scene, 0)));
            VerifyContainersMatchItems(scene);
        });
    }

} } } } } }
