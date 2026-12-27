// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemsPresenterCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define IP_XMLNS L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsPresenterCoverage {

    namespace
    {
        // Loads the markup inside a 400x400 Grid, runs 'prepare' before the content enters the tree and waits for Loaded and idle.
        xaml::FrameworkElement^ LoadContent(const std::wstring& body, const std::function<void(xaml::FrameworkElement^)>& prepare = nullptr)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
            xaml::FrameworkElement^ root = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            const std::wstring markup = std::wstring(L"<Grid " IP_XMLNS L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>") + body + L"</Grid>";
            RunOnUIThread([&]()
            {
                try
                {
                    root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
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

        // Item container style with zero min sizes, padding and margin plus the given setters.
        std::wstring ContainerStyle(const wchar_t* owner, const wchar_t* containerType, const wchar_t* setters)
        {
            return std::wstring(L"<") + owner + L".ItemContainerStyle><Style TargetType='" + containerType + L"'>"
                L"<Setter Property='MinWidth' Value='0'/><Setter Property='MinHeight' Value='0'/>"
                L"<Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>" + setters +
                L"</Style></" + owner + L".ItemContainerStyle>";
        }

        Platform::Collections::Vector<Platform::Object^>^ MakeStrings(int count)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < count; ++i)
            {
                items->Append(ref new Platform::String((L"i" + std::to_wstring(i)).c_str()));
            }
            return items;
        }

        // Must run on the UI thread.
        std::wstring Text(Platform::Object^ item)
        {
            auto text = dynamic_cast<Platform::String^>(item);
            return text ? std::wstring(text->Data()) : std::wstring();
        }

        // Must run on the UI thread. Leading edge of the element in the virtualizing direction, relative to 'relativeTo'.
        float Pos(xaml::UIElement^ element, xaml::UIElement^ relativeTo, bool horizontal)
        {
            const auto point = element->TransformToVisual(relativeTo)->TransformPoint(wf::Point(0, 0));
            return horizontal ? point.X : point.Y;
        }

        void VerifyPos(float actual, float expected, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: %.2f (expected %.2f)", what, actual, expected);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(actual - expected), 0.5f);
        }

        // Must run on the UI thread. The ItemsPresenter child container that hosts 'content' (header or footer).
        xaml_controls::ContentControl^ ContainerOf(xaml_controls::ItemsPresenter^ presenter, Platform::Object^ content)
        {
            const int count = xaml_media::VisualTreeHelper::GetChildrenCount(presenter);
            for (int i = 0; i < count; ++i)
            {
                auto container = dynamic_cast<xaml_controls::ContentControl^>(xaml_media::VisualTreeHelper::GetChild(presenter, i));
                if (container && ControlHelper::AreSameObject(container->Content, content))
                {
                    return container;
                }
            }
            return nullptr;
        }

        // Must run on the UI thread.
        xaml_animation::TransitionCollection^ MakeTransitions()
        {
            auto transitions = ref new xaml_animation::TransitionCollection();
            transitions->Append(ref new xaml_animation::EntranceThemeTransition());
            return transitions;
        }

        bool IsUnsetOrEmpty(xaml_animation::TransitionCollection^ transitions)
        {
            return !transitions || transitions->Size == 0;
        }

        // Non-animated jump of the virtualizing-direction offset.
        void JumpTo(xaml_controls::ScrollViewer^ viewer, bool horizontal, double offset)
        {
            RunOnUIThread([&]()
            {
                if (horizontal)
                {
                    viewer->ChangeView(offset, nullptr, nullptr, true);
                }
                else
                {
                    viewer->ChangeView(nullptr, offset, nullptr, true);
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // ListBox (default template, VirtualizingStackPanel) with 4 items of 50px and a 150px ItemsPresenter header in a 300px viewport.
        void VerifyVirtualizingHeaderScene(bool horizontal)
        {
            LOG_OUTPUT(L"%s VirtualizingStackPanel.", horizontal ? L"Horizontal" : L"Vertical");
            const float itemSize = 50.0f;
            const int itemCount = 4;
            auto root = LoadContent(
                std::wstring(L"<ListBox x:Name='list' Padding='0' BorderThickness='0' HorizontalAlignment='Left' VerticalAlignment='Top' ") +
                (horizontal
                    ? L"Width='300' Height='100' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Hidden' ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'>"
                      L"<ListBox.ItemsPanel><ItemsPanelTemplate><VirtualizingStackPanel Orientation='Horizontal'/></ItemsPanelTemplate></ListBox.ItemsPanel>"
                    : L"Width='200' Height='300' ScrollViewer.VerticalScrollBarVisibility='Hidden'>") +
                ContainerStyle(L"ListBox", L"ListBoxItem", horizontal ? L"<Setter Property='Width' Value='50'/>" : L"<Setter Property='Height' Value='50'/>") +
                L"</ListBox>",
                [itemCount](xaml::FrameworkElement^ r) { safe_cast<xaml_controls::ListBox^>(r->FindName(L"list"))->ItemsSource = MakeStrings(itemCount); });
            if (!root)
            {
                return;
            }

            xaml_controls::ListBox^ list = nullptr;
            xaml_controls::ScrollViewer^ viewer = nullptr;
            xaml_controls::Border^ header = nullptr;
            RunOnUIThread([&]()
            {
                list = safe_cast<xaml_controls::ListBox^>(root->FindName(L"list"));
                viewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(list, L"ScrollViewer"));
                auto presenter = TreeHelper::GetVisualChildByType<xaml_controls::ItemsPresenter>(list);
                VERIFY_IS_NOT_NULL(viewer);
                VERIFY_IS_NOT_NULL(presenter);
                VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::VirtualizingStackPanel^>(list->ItemsPanelRoot));
                if (!viewer || !presenter)
                {
                    return;
                }
                header = ref new xaml_controls::Border();
                if (horizontal)
                {
                    header->Width = 150;
                }
                else
                {
                    header->Height = 150;
                }
                presenter->Header = header;
            });
            if (!header)
            {
                return;
            }
            TestServices::WindowHelper->WaitForIdle();

            float viewport = 0;
            float headerSize = 0;
            // Positions of the header and of the first/last item; the panel follows the header.
            auto verifyLayout = [&](float expectedHeaderPos, const wchar_t* step)
            {
                LOG_OUTPUT(L"%s (logical offset %.3f).", step, horizontal ? viewer->HorizontalOffset : viewer->VerticalOffset);
                auto first = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(0));
                auto last = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(itemCount - 1));
                VERIFY_IS_NOT_NULL(first);
                VERIFY_IS_NOT_NULL(last);
                if (!first || !last)
                {
                    return;
                }
                VerifyPos(Pos(header, viewer, horizontal), expectedHeaderPos, L"Header");
                VerifyPos(Pos(first, viewer, horizontal), expectedHeaderPos + headerSize, L"Item 0");
                VerifyPos(Pos(last, viewer, horizontal), expectedHeaderPos + headerSize + (itemCount - 1) * itemSize, L"Last item");
            };

            RunOnUIThread([&]()
            {
                viewport = static_cast<float>(horizontal ? viewer->ActualWidth : viewer->ActualHeight);
                headerSize = static_cast<float>(horizontal ? header->ActualWidth : header->ActualHeight);
                LOG_OUTPUT(L"Viewport %.1f, header %.1f.", viewport, headerSize);
                VERIFY_ARE_EQUAL(300.0f, viewport);
                VERIFY_ARE_EQUAL(150.0f, headerSize);
            });
            // Items fit in the viewport, items plus header overshoot it. The initial position depends on how the offset kept from
            // before the header was added is coerced, so either edge (header at the start, or last item at the viewport end) is accepted.
            const float overshoot = headerSize + itemCount * itemSize - viewport;
            RunOnUIThread([&]()
            {
                const float initial = Pos(header, viewer, horizontal);
                LOG_OUTPUT(L"Initial header position %.2f (overshoot %.2f).", initial, overshoot);
                const bool atStart = std::abs(initial) <= 0.5f;
                VERIFY_IS_TRUE(atStart || std::abs(initial + overshoot) <= 0.5f);
                verifyLayout(atStart ? 0.0f : -overshoot, L"Initial");
            });

            // Logical scroll metrics reported to the ScrollViewer: the overshoot spans overshoot / headerSize header units.
            auto offset = [&]() { return horizontal ? viewer->HorizontalOffset : viewer->VerticalOffset; };
            auto scrollable = [&]() { return horizontal ? viewer->ScrollableWidth : viewer->ScrollableHeight; };
            double topOffset = 0;
            JumpTo(viewer, horizontal, 0);
            RunOnUIThread([&]()
            {
                verifyLayout(0, L"After ChangeView to 0");
                topOffset = offset();
                LOG_OUTPUT(L"Scrollable %.3f at the top.", scrollable());
                VERIFY_IS_GREATER_THAN(scrollable(), 0.0);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(scrollable() - topOffset - overshoot / headerSize), 0.01);
                // A fully visible item needs no scrolling.
                list->ScrollIntoView(list->Items->GetAt(0));
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                verifyLayout(0, L"After ScrollIntoView of item 0");
                list->ScrollIntoView(list->Items->GetAt(itemCount - 1));
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { verifyLayout(-overshoot, L"After ScrollIntoView of the last item"); });

            // A far request stops at the header overshoot: the last item ends at the viewport edge.
            JumpTo(viewer, horizontal, 0);
            RunOnUIThread([&]() { verifyLayout(0, L"After ChangeView back to 0"); });
            JumpTo(viewer, horizontal, 1000);
            RunOnUIThread([&]()
            {
                verifyLayout(-overshoot, L"After ChangeView to 1000");
                VERIFY_IS_GREATER_THAN(offset(), topOffset);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(offset() - scrollable()), 0.001);
                // A 40px header fits together with the items: nothing can scroll any more.
                if (horizontal)
                {
                    header->Width = 40;
                }
                else
                {
                    header->Height = 40;
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                headerSize = static_cast<float>(horizontal ? header->ActualWidth : header->ActualHeight);
                VERIFY_ARE_EQUAL(40.0f, headerSize);
                verifyLayout(0, L"After shrinking the header");
            });
            JumpTo(viewer, horizontal, 1000);
            RunOnUIThread([&]() { verifyLayout(0, L"After ChangeView to 1000 with a fitting header"); });
        }

        // Must run on the UI thread. Irregular snap points: header point, then item points spaced by 'interval'.
        void VerifySnapPoints(wfc::IVectorView<float>^ points, float headerPoint, float firstItemPoint, float interval, const wchar_t* alignment)
        {
            VERIFY_IS_NOT_NULL(points);
            if (!points)
            {
                return;
            }
            LOG_OUTPUT(L"%s: %u snap points, first %.1f.", alignment, points->Size, points->Size > 0 ? points->GetAt(0) : -1.0f);
            // At least the header and the 10 items.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(points->Size, 11u);
            if (points->Size < 11)
            {
                return;
            }
            VERIFY_ARE_EQUAL(headerPoint, points->GetAt(0));
            for (unsigned int k = 1; k < points->Size; ++k)
            {
                VERIFY_ARE_EQUAL(firstItemPoint + static_cast<float>(k - 1) * interval, points->GetAt(k));
            }
        }

        std::wstring Key(const std::shared_ptr<std::vector<std::wstring>>& keys)
        {
            return keys->empty() ? std::wstring() : keys->back();
        }

        // Restores a relative scroll position and waits (bounded) for the operation and layout.
        void Restore(xaml_controls::ListView^ list, Platform::String^ position, const std::shared_ptr<int>& lookups)
        {
            auto done = std::make_shared<Event>();
            auto status = std::make_shared<wf::AsyncStatus>(wf::AsyncStatus::Started);
            RunOnUIThread([&]()
            {
                auto action = xaml_controls::ListViewPersistenceHelper::SetRelativeScrollPositionAsync(list, position,
                    ref new xaml_controls::ListViewKeyToItemHandler([lookups](Platform::String^) -> wf::IAsyncOperation<Platform::Object^>^
                    {
                        ++*lookups;
                        return nullptr;
                    }));
                action->Completed = ref new wf::AsyncActionCompletedHandler([done, status](wf::IAsyncAction^, wf::AsyncStatus actionStatus)
                {
                    *status = actionStatus;
                    done->Set();
                });
            });
            VERIFY_IS_TRUE(done->WaitForNoThrow(std::chrono::milliseconds(10000)));
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), static_cast<int>(*status));
            TestServices::WindowHelper->WaitForIdle();
        }

        // ListView (ItemsStackPanel) with a 150px header, 10 items of 40px and, when vertical, a 600px footer, in a 300px viewport.
        void VerifyRelativeScrollPositionScene(bool horizontal)
        {
            LOG_OUTPUT(L"%s ListView.", horizontal ? L"Horizontal" : L"Vertical");
            auto root = LoadContent(
                std::wstring(L"<ListView x:Name='list' Padding='0' BorderThickness='0' HorizontalAlignment='Left' VerticalAlignment='Top' ") +
                (horizontal
                    ? L"Width='300' Height='100' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Hidden' ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'>"
                      L"<ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel Orientation='Horizontal'/></ItemsPanelTemplate></ListView.ItemsPanel>"
                      L"<ListView.Header><Border Width='150'/></ListView.Header>"
                    : L"Width='200' Height='300' ScrollViewer.VerticalScrollBarVisibility='Hidden'>"
                      L"<ListView.Header><Border Height='150'/></ListView.Header><ListView.Footer><Border Height='600'/></ListView.Footer>") +
                L"<ListView.ItemContainerTransitions><TransitionCollection/></ListView.ItemContainerTransitions>" +
                ContainerStyle(L"ListView", L"ListViewItem", horizontal ? L"<Setter Property='Width' Value='40'/>" : L"<Setter Property='Height' Value='40'/>") +
                L"</ListView>",
                [](xaml::FrameworkElement^ r) { safe_cast<xaml_controls::ListView^>(r->FindName(L"list"))->ItemsSource = MakeStrings(10); });
            if (!root)
            {
                return;
            }

            xaml_controls::ListView^ list = nullptr;
            xaml_controls::ScrollViewer^ viewer = nullptr;
            auto keys = std::make_shared<std::vector<std::wstring>>();
            auto lookups = std::make_shared<int>(0);
            xaml_controls::ListViewItemToKeyHandler^ itemToKey = nullptr;
            RunOnUIThread([&]()
            {
                list = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
                viewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(list, L"ScrollViewer"));
                VERIFY_IS_NOT_NULL(viewer);
                itemToKey = ref new xaml_controls::ListViewItemToKeyHandler([keys](Platform::Object^ item) -> Platform::String^
                {
                    keys->push_back(Text(item));
                    return ref new Platform::String(keys->back().c_str());
                });
            });
            if (!viewer)
            {
                return;
            }

            auto capture = [&]()
            {
                Platform::String^ position = nullptr;
                RunOnUIThread([&]()
                {
                    keys->clear();
                    position = xaml_controls::ListViewPersistenceHelper::GetRelativeScrollPosition(list, itemToKey);
                    LOG_OUTPUT(L"Offset %.1f -> %u key lookups.", horizontal ? viewer->HorizontalOffset : viewer->VerticalOffset, static_cast<unsigned int>(keys->size()));
                });
                VERIFY_IS_NOT_NULL(position);
                return position;
            };
            auto headerOf = [&]() { return safe_cast<xaml::UIElement^>(list->Header); };

            // Viewport starts 40px inside the header: header part, no item key.
            JumpTo(viewer, horizontal, 40);
            auto headerPosition = capture();
            RunOnUIThread([&]() { VerifyPos(Pos(headerOf(), viewer, horizontal), -40, L"Header"); });
            VERIFY_IS_TRUE(keys->empty());

            // Viewport starts inside item 1 (150 + 40 .. 150 + 80): panel part, keyed by that item.
            JumpTo(viewer, horizontal, 210);
            capture();
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(keys->size()));
            VERIFY_ARE_EQUAL(std::wstring(L"i1"), Key(keys));

            Platform::String^ footerPosition = nullptr;
            Platform::String^ midFooterPosition = nullptr;
            float footerPos = 0;
            if (!horizontal)
            {
                xaml::FrameworkElement^ footer = nullptr;
                double end = 0;
                RunOnUIThread([&]()
                {
                    footer = safe_cast<xaml::FrameworkElement^>(list->Footer);
                    end = viewer->ScrollableHeight;
                    LOG_OUTPUT(L"Footer height %.1f, scrollable height %.1f.", footer->ActualHeight, end);
                    VERIFY_ARE_EQUAL(600.0, footer->ActualHeight);
                });
                // The viewport top lands inside the footer, which starts after the header and the items.
                JumpTo(viewer, horizontal, end);
                footerPosition = capture();
                VERIFY_IS_TRUE(keys->empty());
                RunOnUIThread([&]()
                {
                    VERIFY_IS_GREATER_THAN(viewer->VerticalOffset, 150.0 + 400.0);
                    footerPos = Pos(footer, viewer, false);
                    VerifyPos(footerPos, static_cast<float>(150.0 + 400.0 - viewer->VerticalOffset), L"Footer");
                });
                // Viewport top 100px inside the footer, away from the scroll end so a wrong restore offset cannot be clamped back.
                JumpTo(viewer, false, 150.0 + 400.0 + 100.0);
                midFooterPosition = capture();
                VERIFY_IS_TRUE(keys->empty());
                RunOnUIThread([&]() { VerifyPos(Pos(footer, viewer, false), -100, L"Mid footer"); });
            }

            Restore(list, headerPosition, lookups);
            RunOnUIThread([&]()
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs((horizontal ? viewer->HorizontalOffset : viewer->VerticalOffset) - 40.0), 1.0);
                VerifyPos(Pos(headerOf(), viewer, horizontal), -40, L"Restored header");
            });

            if (footerPosition)
            {
                Restore(list, footerPosition, lookups);
                RunOnUIThread([&]() { VerifyPos(Pos(safe_cast<xaml::UIElement^>(list->Footer), viewer, false), footerPos, L"Restored footer"); });
            }
            if (midFooterPosition)
            {
                Restore(list, midFooterPosition, lookups);
                RunOnUIThread([&]()
                {
                    VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(viewer->VerticalOffset - 650.0), 1.0);
                    VerifyPos(Pos(safe_cast<xaml::UIElement^>(list->Footer), viewer, false), -100, L"Restored mid footer");
                });
            }
            // Header and footer positions restore without resolving an item key.
            VERIFY_ARE_EQUAL(0, *lookups);
        }
    }

    bool ItemsPresenterCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemsPresenterCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemsPresenterCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ItemsPresenterCoverageIntegrationTests::ListBoxItemsStackPanelForwardsHeaderAndFooterTransitions()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadContent(
            L"<ListBox x:Name='list' Width='200' Height='300' Padding='0' BorderThickness='0' HorizontalAlignment='Left' VerticalAlignment='Top' ScrollViewer.VerticalScrollBarVisibility='Hidden'>"
            L"<ListBox.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel/></ItemsPanelTemplate></ListBox.ItemsPanel>" +
            ContainerStyle(L"ListBox", L"ListBoxItem", L"<Setter Property='Height' Value='40'/>") + L"</ListBox>",
            [](xaml::FrameworkElement^ r) { safe_cast<xaml_controls::ListBox^>(r->FindName(L"list"))->ItemsSource = MakeStrings(5); });
        if (!root)
        {
            return;
        }

        xaml_controls::ListBox^ list = nullptr;
        xaml_controls::ItemsPresenter^ presenter = nullptr;
        xaml_controls::Border^ header = nullptr;
        xaml_controls::Border^ footer = nullptr;
        RunOnUIThread([&]()
        {
            list = safe_cast<xaml_controls::ListBox^>(root->FindName(L"list"));
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(list->ItemsPanelRoot));
            for (int i = 0; i < 5; ++i)
            {
                auto item = dynamic_cast<xaml_controls::ListBoxItem^>(list->ContainerFromIndex(i));
                VERIFY_IS_NOT_NULL(item);
                if (item)
                {
                    VERIFY_ARE_EQUAL(L"i" + std::to_wstring(i), Text(item->Content));
                }
            }
            presenter = TreeHelper::GetVisualChildByType<xaml_controls::ItemsPresenter>(list);
            VERIFY_IS_NOT_NULL(presenter);
            if (!presenter)
            {
                return;
            }
            header = ref new xaml_controls::Border();
            header->Height = 60;
            footer = ref new xaml_controls::Border();
            footer->Height = 40;
            presenter->Header = header;
            presenter->Footer = footer;
        });
        if (!presenter)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::ScrollViewer^ viewer = nullptr;
        xaml_controls::Panel^ panel = nullptr;
        auto verifyLayout = [&]()
        {
            auto first = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(0));
            VERIFY_IS_NOT_NULL(first);
            if (first)
            {
                VerifyPos(Pos(header, viewer, false), 0, L"Header");
                VerifyPos(Pos(first, viewer, false), 60, L"Item 0");
                VerifyPos(Pos(footer, viewer, false), 60 + 5 * 40, L"Footer");
            }
        };
        RunOnUIThread([&]()
        {
            viewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(list, L"ScrollViewer"));
            auto headerContainer = ContainerOf(presenter, header);
            auto footerContainer = ContainerOf(presenter, footer);
            VERIFY_IS_NOT_NULL(viewer);
            VERIFY_IS_NOT_NULL(headerContainer);
            VERIFY_IS_NOT_NULL(footerContainer);
            if (!viewer || !headerContainer || !footerContainer)
            {
                return;
            }
            verifyLayout();
            panel = list->ItemsPanelRoot;

            auto headerTransitions = MakeTransitions();
            auto otherHeaderTransitions = MakeTransitions();
            auto footerTransitions = MakeTransitions();
            presenter->HeaderTransitions = headerTransitions;
            presenter->FooterTransitions = footerTransitions;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(headerContainer->ContentTransitions, headerTransitions));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(footerContainer->ContentTransitions, footerTransitions));

            presenter->HeaderTransitions = otherHeaderTransitions;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(headerContainer->ContentTransitions, otherHeaderTransitions));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(footerContainer->ContentTransitions, footerTransitions));

            presenter->HeaderTransitions = nullptr;
            VERIFY_IS_TRUE(IsUnsetOrEmpty(headerContainer->ContentTransitions));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(footerContainer->ContentTransitions, footerTransitions));

            presenter->FooterTransitions = nullptr;
            VERIFY_IS_TRUE(IsUnsetOrEmpty(footerContainer->ContentTransitions));
            VERIFY_IS_TRUE(IsUnsetOrEmpty(headerContainer->ContentTransitions));

            // The containers keep their content.
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(headerContainer->Content, header));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(footerContainer->Content, footer));
        });
        if (!panel)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(list->ItemsPanelRoot, panel));
            verifyLayout();
        });
    }

    void ItemsPresenterCoverageIntegrationTests::ItemsPanelSwapAppliesTemplateOnDemand()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadContent(
            L"<ListBox x:Name='list' Width='300' Height='200' Padding='0' BorderThickness='0' HorizontalAlignment='Left' VerticalAlignment='Top' "
            L"ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Hidden' ScrollViewer.VerticalScrollBarVisibility='Hidden'>" +
            ContainerStyle(L"ListBox", L"ListBoxItem", L"<Setter Property='Width' Value='50'/><Setter Property='Height' Value='50'/>") + L"</ListBox>",
            [](xaml::FrameworkElement^ r) { safe_cast<xaml_controls::ListBox^>(r->FindName(L"list"))->ItemsSource = MakeStrings(100); });
        if (!root)
        {
            return;
        }

        xaml_controls::ListBox^ list = nullptr;
        xaml_controls::ScrollViewer^ viewer = nullptr;
        xaml_controls::ItemsPresenter^ presenter = nullptr;
        xaml_controls::VirtualizingStackPanel^ newPanel = nullptr;
        // Item 1 follows item 0 by one item size in the stacking direction only.
        auto verifyStacking = [&](bool horizontal)
        {
            auto first = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(0));
            auto second = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(1));
            VERIFY_IS_NOT_NULL(first);
            VERIFY_IS_NOT_NULL(second);
            if (first && second)
            {
                VerifyPos(Pos(second, viewer, horizontal) - Pos(first, viewer, horizontal), 50, L"Item 1 - item 0 (stacking)");
                VerifyPos(Pos(second, viewer, !horizontal), Pos(first, viewer, !horizontal), L"Item 1 (cross axis)");
            }
        };
        RunOnUIThread([&]()
        {
            list = safe_cast<xaml_controls::ListBox^>(root->FindName(L"list"));
            viewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(list, L"ScrollViewer"));
            presenter = TreeHelper::GetVisualChildByType<xaml_controls::ItemsPresenter>(list);
            auto oldPanel = dynamic_cast<xaml_controls::VirtualizingStackPanel^>(list->ItemsPanelRoot);
            VERIFY_IS_NOT_NULL(viewer);
            VERIFY_IS_NOT_NULL(presenter);
            VERIFY_IS_NOT_NULL(oldPanel);
            if (!viewer || !presenter || !oldPanel)
            {
                return;
            }
            verifyStacking(false);
            // The ItemsPresenter is the scroll owner of its virtualizing panel.
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(oldPanel->ScrollOwner, presenter));

            // Control: with a panel in place, a snap point query keeps it.
            const int childCount = xaml_media::VisualTreeHelper::GetChildrenCount(presenter);
            (void)presenter->AreVerticalSnapPointsRegular;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(list->ItemsPanelRoot, oldPanel));
            VERIFY_ARE_EQUAL(childCount, xaml_media::VisualTreeHelper::GetChildrenCount(presenter));

            list->ItemsPanel = safe_cast<xaml_controls::ItemsPanelTemplate^>(xaml_markup::XamlReader::Load(
                L"<ItemsPanelTemplate " IP_XMLNS L"><VirtualizingStackPanel Orientation='Horizontal'/></ItemsPanelTemplate>"));
            // The old panel is gone and no layout has run yet.
            VERIFY_ARE_EQUAL(0, xaml_media::VisualTreeHelper::GetChildrenCount(presenter));
            if (xaml_media::VisualTreeHelper::GetChildrenCount(presenter) != 0)
            {
                return;
            }

            (void)presenter->AreHorizontalSnapPointsRegular;
            VERIFY_IS_GREATER_THAN(xaml_media::VisualTreeHelper::GetChildrenCount(presenter), 0);
            if (xaml_media::VisualTreeHelper::GetChildrenCount(presenter) == 0)
            {
                return;
            }
            newPanel = dynamic_cast<xaml_controls::VirtualizingStackPanel^>(xaml_media::VisualTreeHelper::GetChild(presenter, 0));
            VERIFY_IS_NOT_NULL(newPanel);
            if (!newPanel)
            {
                return;
            }
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::Orientation::Horizontal), static_cast<int>(newPanel->Orientation));
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(newPanel, oldPanel));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(list->ItemsPanelRoot, newPanel));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(newPanel->ScrollOwner, presenter));
        });
        if (!newPanel)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        float viewport = 0;
        RunOnUIThread([&]()
        {
            // Layout keeps the panel created on demand.
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(list->ItemsPanelRoot, newPanel));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(newPanel->ScrollOwner, presenter));
            verifyStacking(true);
            viewport = static_cast<float>(viewer->ActualWidth);
        });

        JumpTo(viewer, true, 1000);
        RunOnUIThread([&]()
        {
            auto last = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(99));
            VERIFY_IS_NOT_NULL(last);
            if (last)
            {
                const float left = Pos(last, viewer, true);
                LOG_OUTPUT(L"Last item at %.1f in a %.1f viewport.", left, viewport);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(left, -0.5f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(left + 50, viewport + 0.5f);
            }
            auto first = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(0));
            VERIFY_IS_TRUE(!first || Pos(first, viewer, true) + 50 <= 0.5f);
        });
    }

    void ItemsPresenterCoverageIntegrationTests::VirtualizingHeaderScrollsWithinPanelExtent()
    {
        TestCleanupWrapper cleanup;
        VerifyVirtualizingHeaderScene(false);
        VerifyVirtualizingHeaderScene(true);
    }

    void ItemsPresenterCoverageIntegrationTests::StackPanelSnapPointsIncludeHeader()
    {
        TestCleanupWrapper cleanup;
        std::wstring items;
        for (int i = 0; i < 10; ++i)
        {
            items += L"<Border Height='40'/>";
        }
        auto root = LoadContent(
            L"<ItemsControl x:Name='items' Width='200' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<ItemsControl.Template><ControlTemplate TargetType='ItemsControl'><ScrollViewer VerticalScrollBarVisibility='Hidden'><ItemsPresenter/></ScrollViewer></ControlTemplate></ItemsControl.Template>"
            L"<ItemsControl.ItemsPanel><ItemsPanelTemplate><StackPanel AreScrollSnapPointsRegular='True'/></ItemsPanelTemplate></ItemsControl.ItemsPanel>" +
            items + L"</ItemsControl>");
        if (!root)
        {
            return;
        }

        xaml_controls::ItemsPresenter^ presenter = nullptr;
        xaml_controls::Border^ header = nullptr;
        float itemSize = 0;
        RunOnUIThread([&]()
        {
            auto itemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"items"));
            presenter = TreeHelper::GetVisualChildByType<xaml_controls::ItemsPresenter>(itemsControl);
            VERIFY_IS_NOT_NULL(presenter);
            VERIFY_ARE_EQUAL(10u, itemsControl->Items->Size);
            if (!presenter || itemsControl->Items->Size == 0)
            {
                return;
            }
            itemSize = static_cast<float>(safe_cast<xaml::FrameworkElement^>(itemsControl->Items->GetAt(0))->ActualHeight);
            VERIFY_ARE_EQUAL(40.0f, itemSize);

            // Without a header the panel's regular snap points pass through.
            VERIFY_IS_TRUE(presenter->AreVerticalSnapPointsRegular);
            VERIFY_IS_FALSE(presenter->AreHorizontalSnapPointsRegular);
            float offset = -1;
            const float interval = presenter->GetRegularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Near, &offset);
            VERIFY_ARE_EQUAL(itemSize, interval);
            VERIFY_ARE_EQUAL(0.0f, offset);

            header = ref new xaml_controls::Border();
            header->Height = 100;
            presenter->Header = header;
        });
        if (!header)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const float headerSize = static_cast<float>(header->ActualHeight);
            VERIFY_ARE_EQUAL(100.0f, headerSize);
            VERIFY_IS_FALSE(presenter->AreVerticalSnapPointsRegular);
            VerifySnapPoints(presenter->GetIrregularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Near),
                0, headerSize, itemSize, L"Near");
            VerifySnapPoints(presenter->GetIrregularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Center),
                headerSize / 2, headerSize + itemSize / 2, itemSize, L"Center");
            VerifySnapPoints(presenter->GetIrregularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Far),
                headerSize, headerSize + itemSize, itemSize, L"Far");
            // A vertical presenter has no horizontal snap points (null or empty).
            auto horizontalPoints = presenter->GetIrregularSnapPoints(xaml_controls::Orientation::Horizontal, xaml_primitives::SnapPointsAlignment::Near);
            VERIFY_IS_TRUE(!horizontalPoints || horizontalPoints->Size == 0);
        });

        // Regular snap points are not available while they are irregular.
        DisableErrorReportingScopeGuard disableErrors;
        RunOnUIThread([&]()
        {
            bool threw = false;
            try
            {
                float offset = 0;
                presenter->GetRegularSnapPoints(xaml_controls::Orientation::Vertical, xaml_primitives::SnapPointsAlignment::Near, &offset);
            }
            catch (Platform::Exception^ e)
            {
                threw = true;
                VERIFY_IS_TRUE(FAILED(e->HResult));
            }
            VERIFY_IS_TRUE(threw);
        });
    }

    void ItemsPresenterCoverageIntegrationTests::RelativeScrollPositionReportsHeaderAndFooterParts()
    {
        TestCleanupWrapper cleanup;
        VerifyRelativeScrollPositionScene(false);
        VerifyRelativeScrollPositionScene(true);
    }

    void ItemsPresenterCoverageIntegrationTests::NonTemplatedItemsPresenterHostsItems()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadContent(
            L"<ItemsControl x:Name='items' Width='200' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<ItemsControl.Template><ControlTemplate TargetType='ItemsControl'><Border/></ControlTemplate></ItemsControl.Template></ItemsControl>",
            [](xaml::FrameworkElement^ r) { safe_cast<xaml_controls::ItemsControl^>(r->FindName(L"items"))->ItemsSource = MakeStrings(3); });
        if (!root)
        {
            return;
        }

        xaml_controls::ItemsControl^ itemsControl = nullptr;
        xaml_controls::Border^ host = nullptr;
        xaml_controls::ItemsPresenter^ presenter = nullptr;
        RunOnUIThread([&]()
        {
            itemsControl = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"items"));
            VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(itemsControl));
            if (xaml_media::VisualTreeHelper::GetChildrenCount(itemsControl) != 1)
            {
                return;
            }
            host = dynamic_cast<xaml_controls::Border^>(xaml_media::VisualTreeHelper::GetChild(itemsControl, 0));
            VERIFY_IS_NOT_NULL(host);
            if (!host)
            {
                return;
            }
            // Without an items host nothing is realized.
            VERIFY_IS_NULL(itemsControl->ItemsPanelRoot);
            VERIFY_IS_NULL(itemsControl->ContainerFromIndex(0));
            presenter = ref new xaml_controls::ItemsPresenter();
            host->Child = presenter;
        });
        if (!presenter)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto panel = itemsControl->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            if (!panel)
            {
                return;
            }
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(panel), presenter));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(presenter), host));
            float expectedTop = 0;
            for (int i = 0; i < 3; ++i)
            {
                auto container = dynamic_cast<xaml_controls::ContentPresenter^>(itemsControl->ContainerFromIndex(i));
                VERIFY_IS_NOT_NULL(container);
                if (!container)
                {
                    return;
                }
                VERIFY_ARE_EQUAL(L"i" + std::to_wstring(i), Text(container->Content));
                VERIFY_IS_GREATER_THAN(container->ActualHeight, 0.0);
                VerifyPos(Pos(container, presenter, false), expectedTop, L"Container top");
                expectedTop += static_cast<float>(container->ActualHeight);
            }
        });
    }

    namespace
    {
        // Must run on the UI thread. Measures an element that is not in the live tree and returns the HRESULT of the
        // exception the measure threw (S_OK when it did not throw).
        HRESULT MeasureAndCapture(xaml::UIElement^ element)
        {
            try
            {
                element->Measure(wf::Size(300, 300));
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }

        // Must run on the UI thread.
        std::wstring TypeName(Platform::Object^ value)
        {
            return value ? std::wstring(value->GetType()->FullName->Data()) : std::wstring();
        }
    }

    void ItemsPresenterCoverageIntegrationTests::ItemsPanelNotSupportedByOwnerFailsMeasure()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        auto clearLayoutException = wil::scope_exit([]() { TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr); });
        // The controls under test stay out of the live tree; the window gets a small content so cleanup has a tree to reset.
        if (!LoadContent(L"<TextBlock Text='host'/>"))
        {
            return;
        }

        struct Case
        {
            const wchar_t* owner;
            const wchar_t* panel;
            bool supported;
        };
        const Case cases[] =
        {
            { L"ItemsControl", L"WrapGrid", true },
            { L"ListBox", L"WrapGrid", false },
            { L"ListBox", L"ItemsWrapGrid", false },
            { L"GridView", L"VariableSizedWrapGrid", true },
            { L"ListBox", L"VariableSizedWrapGrid", false },
            { L"ListBox", L"CarouselPanel", false },
            { L"ItemsControl", L"CalendarPanel", false },
            { L"ListBox", L"ItemsStackPanel", true },
        };

        for (const auto& testCase : cases)
        {
            LOG_OUTPUT(L"%s with a %s items panel (%s).", testCase.owner, testCase.panel, testCase.supported ? L"supported" : L"not supported");
            // An explicit template keeps the scene independent of the default styles, which an element outside the tree may not get.
            const std::wstring owner(testCase.owner);
            const std::wstring markup =
                L"<" + owner + L" " IP_XMLNS L" Width='300' Height='300'>"
                L"<" + owner + L".Template><ControlTemplate TargetType='" + owner + L"'><ItemsPresenter/></ControlTemplate></" + owner + L".Template>"
                L"<" + owner + L".ItemsPanel><ItemsPanelTemplate><" + testCase.panel + L"/></ItemsPanelTemplate></" + owner + L".ItemsPanel>"
                L"<x:String>a</x:String><x:String>b</x:String>"
                L"</" + owner + L">";
            RunOnUIThread([&]()
            {
                auto itemsControl = safe_cast<xaml_controls::ItemsControl^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                const HRESULT hr = MeasureAndCapture(itemsControl);
                LOG_OUTPUT(L"Measure: 0x%08x, items panel '%s'.", hr, TypeName(itemsControl->ItemsPanelRoot).c_str());
                if (testCase.supported)
                {
                    VERIFY_ARE_EQUAL(S_OK, hr);
                    VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Controls.") + testCase.panel, TypeName(itemsControl->ItemsPanelRoot));
                    VERIFY_ARE_EQUAL(2u, itemsControl->Items->Size);
                }
                else
                {
                    VERIFY_IS_TRUE(FAILED(hr));
                }
            });
            TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
        }
    }

    namespace
    {
        // A grouped ItemsControl named 'items' whose group template follows the GroupItem contract (the group's items are
        // shown by the 'ItemsControl' part) and whose groups use the given panel.
        std::wstring GroupedItemsControl(const wchar_t* groupPanel, bool withNamespaces)
        {
            return std::wstring(L"<ItemsControl x:Name='items' ") + (withNamespaces ? IP_XMLNS : L"") + L" Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<ItemsControl.Template><ControlTemplate TargetType='ItemsControl'><ItemsPresenter/></ControlTemplate></ItemsControl.Template>"
                L"<ItemsControl.GroupStyle><GroupStyle>"
                L"<GroupStyle.Panel><ItemsPanelTemplate><" + groupPanel + L"/></ItemsPanelTemplate></GroupStyle.Panel>"
                L"<GroupStyle.ContainerStyle><Style TargetType='GroupItem'><Setter Property='Template'><Setter.Value>"
                L"<ControlTemplate TargetType='GroupItem'><StackPanel><ContentControl x:Name='HeaderContent'/>"
                L"<ItemsControl x:Name='ItemsControl' ItemsSource='{Binding GroupItems}'>"
                L"<ItemsControl.Template><ControlTemplate TargetType='ItemsControl'><ItemsPresenter/></ControlTemplate></ItemsControl.Template>"
                L"</ItemsControl></StackPanel></ControlTemplate>"
                L"</Setter.Value></Setter></Style></GroupStyle.ContainerStyle>"
                L"</GroupStyle></ItemsControl.GroupStyle>"
                L"</ItemsControl>";
        }

        // Must run on the UI thread. Two groups with 2 and 1 items.
        Platform::Object^ MakeGroupedView()
        {
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(MakeStrings(2));
            groups->Append(MakeStrings(1));
            auto viewSource = ref new xaml_data::CollectionViewSource();
            viewSource->IsSourceGrouped = true;
            viewSource->Source = groups;
            return viewSource->View;
        }
    }

    void ItemsPresenterCoverageIntegrationTests::VirtualizingPanelInGroupItemFailsMeasure()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        auto clearLayoutException = wil::scope_exit([]() { TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr); });

        // Supported: in the live tree, a StackPanel group panel realizes every group with its items.
        auto root = LoadContent(GroupedItemsControl(L"StackPanel", false), [](xaml::FrameworkElement^ r)
        {
            safe_cast<xaml_controls::ItemsControl^>(r->FindName(L"items"))->ItemsSource = MakeGroupedView();
        });
        if (!root)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            auto panel = safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"items"))->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(panel);
            if (!panel)
            {
                return;
            }
            VERIFY_ARE_EQUAL(2u, panel->Children->Size);
            const unsigned int expectedItems[] = { 2u, 1u };
            for (unsigned int g = 0; g < panel->Children->Size && g < 2; ++g)
            {
                auto groupItem = dynamic_cast<xaml_controls::GroupItem^>(panel->Children->GetAt(g));
                VERIFY_IS_NOT_NULL(groupItem);
                auto inner = groupItem ? dynamic_cast<xaml_controls::ItemsControl^>(TreeHelper::GetVisualChildByName(groupItem, L"ItemsControl")) : nullptr;
                VERIFY_IS_NOT_NULL(inner);
                if (!inner)
                {
                    return;
                }
                VERIFY_ARE_EQUAL(expectedItems[g], inner->Items->Size);
                VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Controls.StackPanel"), TypeName(inner->ItemsPanelRoot));
                VERIFY_ARE_EQUAL(expectedItems[g], inner->ItemsPanelRoot ? inner->ItemsPanelRoot->Children->Size : 0u);
            }
        });

        // Not supported: the same scene with a VirtualizingStackPanel group panel fails to measure (kept out of the live
        // tree so the failure surfaces from Measure instead of the layout pass).
        RunOnUIThread([&]()
        {
            const std::wstring markup = GroupedItemsControl(L"VirtualizingStackPanel", true);
            auto itemsControl = safe_cast<xaml_controls::ItemsControl^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            itemsControl->ItemsSource = MakeGroupedView();
            const HRESULT hr = MeasureAndCapture(itemsControl);
            LOG_OUTPUT(L"Measure with a VirtualizingStackPanel group panel: 0x%08x.", hr);
            VERIFY_IS_TRUE(FAILED(hr));
        });
    }

} } } } } }
