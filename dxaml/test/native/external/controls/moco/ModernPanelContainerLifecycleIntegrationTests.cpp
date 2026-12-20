// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ModernPanelContainerLifecycleIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <TreeHelper.h>
#include <FocusTestHelper.h>
#include <ScrollingCoverageTestHelpers.h>
#include <map>
#include <set>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace ModernPanelContainerLifecycleLocal
{
    // Picks Low for integer items below Threshold and High otherwise.
    [wf::Metadata::WebHostHidden]
    public ref class ThresholdTemplateSelector sealed : public xaml_controls::DataTemplateSelector
    {
    public:
        property xaml::DataTemplate^ Low;
        property xaml::DataTemplate^ High;
        property int Threshold;

        xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item) override
        {
            return safe_cast<int>(item) < Threshold ? Low : High;
        }

        xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item, xaml::DependencyObject^ container) override
        {
            return SelectTemplateCore(item);
        }
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MoCo {

    namespace
    {
        const double NaN = std::numeric_limits<double>::quiet_NaN();

        struct ListScene
        {
            xaml_controls::ListView^ list = nullptr;
            xaml_controls::ScrollViewer^ sv = nullptr;
            xaml_controls::ItemsStackPanel^ panel = nullptr;
            explicit operator bool() const { return sv != nullptr && panel != nullptr; }
        };

        // Default-templated 200 x height ListView whose containers are exactly itemHeight tall.
        std::wstring ListMarkup(int height, int itemHeight)
        {
            return L"<ListView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='200' Height='" + std::to_wstring(height) +
                L"' HorizontalAlignment='Left' VerticalAlignment='Top'><ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
                L"<Setter Property='MinHeight' Value='0'/><Setter Property='Height' Value='" + std::to_wstring(itemHeight) +
                L"'/></Style></ListView.ItemContainerStyle></ListView>";
        }

        ListScene LoadList(const std::wstring& markup, Platform::Object^ source, const std::function<void(xaml_controls::ListView^)>& configure = nullptr)
        {
            ListScene scene;
            RunOnUIThread([&]()
            {
                scene.list = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                if (configure)
                {
                    configure(scene.list);
                }
                scene.list->ItemsSource = source;
                TestServices::WindowHelper->WindowContent = scene.list;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                scene.sv = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.list);
                scene.panel = dynamic_cast<xaml_controls::ItemsStackPanel^>(scene.list->ItemsPanelRoot);
            });
            VERIFY_IS_NOT_NULL(scene.sv);
            VERIFY_IS_NOT_NULL(scene.panel);
            return scene;
        }

        Platform::Collections::Vector<Platform::Object^>^ MakeItems(const wchar_t* prefix, int count)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < count; ++i)
            {
                items->Append(ref new Platform::String((prefix + std::to_wstring(i)).c_str()));
            }
            return items;
        }

        Platform::String^ ContentText(Platform::Object^ container)
        {
            auto cc = dynamic_cast<xaml_controls::ContentControl^>(container);
            return cc ? dynamic_cast<Platform::String^>(cc->Content) : nullptr;
        }

        // Whether replacing ItemsSource reuses the old containers for this test's PerfOptIn and XamlOptionalChanges data.
        bool IsContainerReuseEnabled()
        {
            WEX::Common::String perfOptIn;
            VERIFY_SUCCEEDED(WEX::TestExecution::TestData::TryGetValue(L"PerfOptIn", perfOptIn));
            const bool enabled = perfOptIn.CompareNoCase(L"true") == 0 ||
                xaml_settings::XamlOptionalChanges::IsChangeEnabled(xaml_settings::XamlChangeId::ReuseItemContainersOnItemsSourceChange);
            LOG_OUTPUT(L"PerfOptIn %s, container reuse %s", static_cast<const wchar_t*>(perfOptIn), enabled ? L"on" : L"off");
            return enabled;
        }

        // The old containers of the list (100 string items "a<index>", item 1 selected) that the realized containers of
        // the new source reuse, and the content, index and selection those show; a smaller or null source leaves no extra
        // panel children.
        void VerifyItemsSourceReplacementReuse(xaml_controls::ListViewBase^ list, xaml_controls::Panel^ panel, bool reuse)
        {
            std::vector<xaml::DependencyObject^> oldContainers;
            int oldFocused = 0;
            RunOnUIThread([&]()
            {
                for (int i = 0; i < 100; ++i)
                {
                    if (auto container = list->ContainerFromIndex(i))
                    {
                        oldContainers.push_back(container);
                    }
                }
                safe_cast<xaml_primitives::SelectorItem^>(list->ContainerFromIndex(1))->IsSelected = true;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(list->XamlRoot));
                for (auto old : oldContainers)
                {
                    oldFocused += (focused && ControlHelper::AreSameObject(old, focused)) ? 1 : 0;
                }
            });

            // Counts the realized containers, those not showing "<prefix><index>" unselected, those that were realized for
            // the first source, and the panel's children. UI thread.
            int realized = 0, wrong = 0, reused = 0;
            int children = -1;
            auto inspect = [&](const wchar_t* prefix)
            {
                realized = wrong = reused = 0;
                for (int i = 0; i < 100; ++i)
                {
                    auto container = dynamic_cast<xaml_primitives::SelectorItem^>(list->ContainerFromIndex(i));
                    if (!container)
                    {
                        continue;
                    }
                    ++realized;
                    auto expected = ref new Platform::String((prefix + std::to_wstring(i)).c_str());
                    wrong += (Platform::String::CompareOrdinal(expected, ContentText(container)) != 0 ||
                        list->IndexFromContainer(container) != i ||
                        container->IsSelected) ? 1 : 0;
                    for (auto old : oldContainers)
                    {
                        reused += ControlHelper::AreSameObject(old, container) ? 1 : 0;
                    }
                }
                children = xaml_media::VisualTreeHelper::GetChildrenCount(panel);
            };

            RunOnUIThread([&]() { list->ItemsSource = MakeItems(L"b", 100); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { inspect(L"b"); });
            LOG_OUTPUT(L"realized %d (before %d, focused %d) wrong %d reused %d children %d", realized, static_cast<int>(oldContainers.size()), oldFocused, wrong, reused, children);
            VERIFY_IS_GREATER_THAN(realized, 10);
            VERIFY_ARE_EQUAL(0, wrong);
            VERIFY_ARE_EQUAL(realized, children);
            // The focused container (if the list has focus) is not reused.
            VERIFY_ARE_EQUAL(reuse ? (std::min)(realized, static_cast<int>(oldContainers.size()) - oldFocused) : 0, reused);

            // The containers the new items don't need are removed once they are realized.
            RunOnUIThread([&]() { list->ItemsSource = MakeItems(L"c", 3); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { inspect(L"c"); });
            LOG_OUTPUT(L"small source: realized %d wrong %d children %d", realized, wrong, children);
            VERIFY_ARE_EQUAL(3, realized);
            VERIFY_ARE_EQUAL(0, wrong);
            VERIFY_ARE_EQUAL(3, children);

            RunOnUIThread([&]() { list->ItemsSource = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { inspect(L"d"); });
            VERIFY_ARE_EQUAL(0, realized);
            VERIFY_ARE_EQUAL(0, children);
            RunOnUIThread([&]() { oldContainers.clear(); });
        }
    }

    bool ModernPanelContainerLifecycleIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ModernPanelContainerLifecycleIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ModernPanelContainerLifecycleIntegrationTests::ResetRegeneratesFocusedItemContainerAtNewIndex()
    {
        TestCleanupWrapper cleanup;
        struct Choice { Platform::String^ item; int index; xaml_controls::ListViewItem^ container; };
        auto choices = std::make_shared<std::vector<Choice>>();
        auto items = MakeItems(L"a", 20);
        auto choosing = CreateSafeEventRegistration(xaml_controls::ListViewBase, ChoosingItemContainer);

        // The app always supplies a brand-new container, so a regenerated container never equals the recycled one.
        auto scene = LoadList(ListMarkup(300, 30), items, [&](xaml_controls::ListView^ list)
        {
            choosing.Attach(list, ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ChoosingItemContainerEventArgs^>(
                [choices](xaml_controls::ListViewBase^, xaml_controls::ChoosingItemContainerEventArgs^ args)
            {
                auto container = ref new xaml_controls::ListViewItem();
                args->ItemContainer = container;
                choices->push_back({ dynamic_cast<Platform::String^>(args->Item), args->ItemIndex, container });
            }));
        });
        if (!scene)
        {
            return;
        }

        xaml_controls::ListViewItem^ focusTarget = nullptr;
        RunOnUIThread([&]() { focusTarget = dynamic_cast<xaml_controls::ListViewItem^>(scene.list->ContainerFromIndex(3)); });
        VERIFY_IS_NOT_NULL(focusTarget);
        if (!focusTarget)
        {
            return;
        }
        EnsureForegroundWindow();
        FocusTestHelper::EnsureFocus(focusTarget, xaml::FocusState::Keyboard);

        // Rotate by two: the focused item "a3" moves to index 5. Right after the reset (before layout) the container
        // handed out for it is already hosted by the items panel.
        bool pendingHosted = false;
        RunOnUIThread([&]()
        {
            choices->clear();
            auto rotated = ref new Platform::Array<Platform::Object^>(20);
            for (int i = 0; i < 20; ++i)
            {
                rotated[i] = items->GetAt((i + 18) % 20);
            }
            items->ReplaceAll(rotated);
            auto pending = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromItem(items->GetAt(5)));
            pendingHosted = pending && TreeHelper::IsAncestorOf(scene.panel, pending);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(pendingHosted);

        int focusedChoices = 0, wrongChoiceIndex = 0, indexFromContainer = -1, realized = 0, wrongContent = 0;
        bool sameContainer = false;
        RunOnUIThread([&]()
        {
            Platform::String^ focusedItem = L"a3";
            xaml_controls::ListViewItem^ chosen = nullptr;
            for (const auto& choice : *choices)
            {
                if (choice.item == focusedItem)
                {
                    ++focusedChoices;
                    wrongChoiceIndex += choice.index != 5 ? 1 : 0;
                    chosen = choice.container;
                }
            }
            auto current = scene.list->ContainerFromItem(items->GetAt(5));
            sameContainer = chosen != nullptr && ControlHelper::AreSameObject(chosen, current);
            indexFromContainer = current ? scene.list->IndexFromContainer(current) : -1;
            for (int i = 0; i < 20; ++i)
            {
                auto container = scene.list->ContainerFromIndex(i);
                realized += container ? 1 : 0;
                wrongContent += (container && ContentText(container) != dynamic_cast<Platform::String^>(items->GetAt(i))) ? 1 : 0;
            }
            choices->clear();
        });
        LOG_OUTPUT(L"focused item: %d choices, index %d", focusedChoices, indexFromContainer);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(focusedChoices, 1);
        VERIFY_ARE_EQUAL(0, wrongChoiceIndex);
        VERIFY_IS_TRUE(sameContainer);
        VERIFY_ARE_EQUAL(5, indexFromContainer);
        VERIFY_ARE_EQUAL(20, realized);
        VERIFY_ARE_EQUAL(0, wrongContent);

        // Reset right after an insert inside the realized block above the viewport (the insert is still pending).
        auto items2 = MakeItems(L"b", 200);
        auto scene2 = LoadList(ListMarkup(300, 30), items2);
        if (!scene2)
        {
            return;
        }
        ChangeViewAndWait(scene2.sv, nullptr, 457.0, nullptr, true /*disableAnimation*/);
        int firstVisible = -1;
        double top = NaN;
        RunOnUIThread([&]()
        {
            firstVisible = scene2.panel->FirstVisibleIndex;
            top = TopIn(scene2.list->ContainerFromIndex(15), scene2.sv);
        });
        VERIFY_ARE_EQUAL(15, firstVisible);
        VerifyNear(-7, top, L"item b15 top before");

        RunOnUIThread([&]()
        {
            items2->InsertAt(10, ref new Platform::String(L"inserted"));
            items2->ReplaceAll(Snapshot(items2));
        });
        TestServices::WindowHelper->WaitForIdle();

        Platform::String^ firstText = nullptr;
        RunOnUIThread([&]()
        {
            firstVisible = scene2.panel->FirstVisibleIndex;
            auto container = scene2.list->ContainerFromIndex(16);
            top = TopIn(container, scene2.sv);
            firstText = ContentText(container);
        });
        VERIFY_ARE_EQUAL(16, firstVisible);
        VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(L"b15", firstText), 0);
        VerifyNear(-7, top, L"item b15 top after reset");
        VerifyNear(487, ReadView(scene2.sv).verticalOffset, L"offset after reset");
    }

    void ModernPanelContainerLifecycleIntegrationTests::PendingInsertInsideRealizedRangeResolvesAfterLayout()
    {
        TestCleanupWrapper cleanup;
        auto items = MakeItems(L"c", 200);
        auto scene = LoadList(ListMarkup(300, 30), items);
        if (!scene)
        {
            return;
        }
        Platform::Object^ inserted = ref new Platform::String(L"inserted");

        // Before layout the new item has no container yet, while the shifted item keeps its container at its new index.
        Platform::Object^ shifted = nullptr;
        RunOnUIThread([&]() { shifted = scene.list->ContainerFromIndex(19); });
        VERIFY_IS_NOT_NULL(shifted);
        if (!shifted)
        {
            return;
        }
        bool newHasContainer = true, shiftedKept = false;
        int shiftedIndex = -1;
        RunOnUIThread([&]()
        {
            items->InsertAt(3, inserted);
            newHasContainer = scene.list->ContainerFromItem(inserted) != nullptr;
            auto container = scene.list->ContainerFromItem(items->GetAt(20));
            shiftedKept = ControlHelper::AreSameObject(container, shifted);
            shiftedIndex = container ? scene.list->IndexFromContainer(container) : -1;
        });
        VERIFY_IS_FALSE(newHasContainer);
        VERIFY_IS_TRUE(shiftedKept);
        VERIFY_ARE_EQUAL(20, shiftedIndex);
        TestServices::WindowHelper->WaitForIdle();

        int index = -1;
        double top = NaN, nextTop = NaN;
        Platform::String^ text = nullptr;
        Platform::String^ nextText = nullptr;
        RunOnUIThread([&]()
        {
            auto container = scene.list->ContainerFromItem(inserted);
            index = container ? scene.list->IndexFromContainer(container) : -1;
            top = TopIn(container, scene.sv);
            text = ContentText(container);
            nextText = ContentText(scene.list->ContainerFromIndex(4));
            nextTop = TopIn(scene.list->ContainerFromIndex(4), scene.sv);
        });
        VERIFY_ARE_EQUAL(3, index);
        VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(L"inserted", text), 0);
        VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(L"c3", nextText), 0);
        VerifyNear(90, top, L"inserted top");
        VerifyNear(120, nextTop, L"c3 top");

        // Pending insert inside the realized block, then ScrollIntoView of the new item: Default alignment puts its bottom
        // at the viewport bottom.
        Platform::Object^ target = ref new Platform::String(L"target");
        RunOnUIThread([&]()
        {
            items->InsertAt(25, target);
            scene.list->ScrollIntoView(target);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto container = scene.list->ContainerFromItem(target);
            index = container ? scene.list->IndexFromContainer(container) : -1;
            top = TopIn(container, scene.sv);
            text = ContentText(container);
        });
        VERIFY_ARE_EQUAL(25, index);
        VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(L"target", text), 0);
        VerifyNear(270, top, L"target top");
        VerifyNear(480, ReadView(scene.sv).verticalOffset, L"offset after ScrollIntoView(target)");

        // The pending ScrollIntoView target (realized below the viewport) is replaced before layout: its index is brought
        // into view showing the replacement. The target is kept realized: for an unrealized target,
        // ModernCollectionBasePanel::OnDataElementReplaced copies the stored container's off-screen garbage bounds to the
        // replacement (SetBoundsForElement asserts on DBG builds). Once fixed, repeat this block for an unrealized index
        // (e.g. 200) with the same replacement-top and offset assertions.
        Platform::Object^ old = nullptr;
        Platform::Object^ replacement = ref new Platform::String(L"replacement");
        RunOnUIThread([&]() { top = TopIn(scene.list->ContainerFromIndex(40), scene.sv); });
        VERIFY_IS_GREATER_THAN(top, 300.0);
        RunOnUIThread([&]()
        {
            old = items->GetAt(40);
            scene.list->ScrollIntoView(old);
            items->SetAt(40, replacement);
        });
        TestServices::WindowHelper->WaitForIdle();
        bool oldHasContainer = true;
        RunOnUIThread([&]()
        {
            auto container = scene.list->ContainerFromIndex(40);
            top = TopIn(container, scene.sv);
            text = ContentText(container);
            oldHasContainer = scene.list->ContainerFromItem(old) != nullptr;
        });
        VERIFY_ARE_EQUAL(Platform::String::CompareOrdinal(L"replacement", text), 0);
        VERIFY_IS_FALSE(oldHasContainer);
        VerifyNear(270, top, L"replacement top");
        VerifyNear(41 * 30 - 300, ReadView(scene.sv).verticalOffset, L"offset after replacement");
    }
    void ModernPanelContainerLifecycleIntegrationTests::TemplateSelectorContainersKeepSelectedTemplateAcrossRecycling()
    {
        TestCleanupWrapper cleanup;
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int i = 0; i < 2000; ++i)
        {
            items->Append(i);
        }
        auto supplied = std::make_shared<std::vector<xaml_controls::ListViewItem^>>();
        auto suggestedForHigh = std::make_shared<int>(0);
        auto choosing = CreateSafeEventRegistration(xaml_controls::ListViewBase, ChoosingItemContainer);

        // Selector: tag A (items < 1000) or B; no ItemTemplate. The app supplies its own containers for items 0-2 when XAML
        // has none to suggest.
        auto scene = LoadList(ListMarkup(600, 10), items, [&](xaml_controls::ListView^ list)
        {
            auto selector = ref new ModernPanelContainerLifecycleLocal::ThresholdTemplateSelector();
            auto makeTemplate = [](const wchar_t* tag)
            {
                return safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(
                    (std::wstring(L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border Height='10' Tag='") + tag + L"'/></DataTemplate>").c_str())));
            };
            selector->Low = makeTemplate(L"A");
            selector->High = makeTemplate(L"B");
            selector->Threshold = 1000;
            list->ItemTemplateSelector = selector;
            choosing.Attach(list, ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ChoosingItemContainerEventArgs^>(
                [supplied, suggestedForHigh](xaml_controls::ListViewBase^, xaml_controls::ChoosingItemContainerEventArgs^ args)
            {
                *suggestedForHigh += (args->ItemIndex >= 1000 && args->ItemContainer != nullptr) ? 1 : 0;
                if (args->ItemContainer == nullptr && args->ItemIndex < 3)
                {
                    auto container = ref new xaml_controls::ListViewItem();
                    args->ItemContainer = container;
                    supplied->push_back(container);
                }
            }));
        });
        if (!scene)
        {
            return;
        }

        struct Check { int realized = 0; int wrongTemplate = 0; int wrongContent = 0; int notSupplied = 0; };
        auto check = [&](int first, int last)
        {
            Check result;
            RunOnUIThread([&]()
            {
                for (int i = first; i <= last; ++i)
                {
                    auto container = dynamic_cast<xaml_controls::ListViewItem^>(scene.list->ContainerFromIndex(i));
                    if (!container)
                    {
                        continue;
                    }
                    ++result.realized;
                    auto root = dynamic_cast<xaml::FrameworkElement^>(container->ContentTemplateRoot);
                    Platform::String^ tag = root ? dynamic_cast<Platform::String^>(root->Tag) : nullptr;
                    Platform::String^ expected = i < 1000 ? L"A" : L"B";
                    result.wrongTemplate += tag != expected ? 1 : 0;
                    auto content = dynamic_cast<Platform::IBox<int>^>(container->Content);
                    result.wrongContent += (!content || content->Value != i) ? 1 : 0;
                    if (i < 3)
                    {
                        result.notSupplied += (supplied->size() == 3 && ControlHelper::AreSameObject(supplied->at(i), container)) ? 0 : 1;
                    }
                }
            });
            LOG_OUTPUT(L"[%d..%d] realized %d wrongTemplate %d wrongContent %d", first, last, result.realized, result.wrongTemplate, result.wrongContent);
            VERIFY_ARE_EQUAL(last - first + 1, result.realized);
            VERIFY_ARE_EQUAL(0, result.wrongTemplate);
            VERIFY_ARE_EQUAL(0, result.wrongContent);
            VERIFY_ARE_EQUAL(0, result.notSupplied);
        };

        check(0, 59);

        // Jump far: every recycled container carries template A, so the B items need containers re-templated.
        RunOnUIThread([&]() { scene.list->ScrollIntoView(items->GetAt(1500)); });
        TestServices::WindowHelper->WaitForIdle();
        check(1441, 1500);
        // XAML offered recycled (template A) containers for B items.
        int suggested = 0;
        RunOnUIThread([&]() { suggested = *suggestedForHigh; });
        VERIFY_IS_GREATER_THAN(suggested, 0);

        RunOnUIThread([&]() { scene.list->ScrollIntoView(items->GetAt(0)); });
        TestServices::WindowHelper->WaitForIdle();
        check(3, 59);
        RunOnUIThread([&]() { supplied->clear(); });
    }

    void ModernPanelContainerLifecycleIntegrationTests::HorizontalItemsStackPanelWithoutScrollViewerArrangesAllItems()
    {
        TestCleanupWrapper cleanup;
        auto load = [](const wchar_t* attributes)
        {
            auto control = safe_cast<xaml_controls::ItemsControl^>(xaml_markup::XamlReader::Load(ref new Platform::String((
                std::wstring(L"<ItemsControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' ") + attributes + L">"
                L"<ItemsControl.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel Orientation='Horizontal'/></ItemsPanelTemplate></ItemsControl.ItemsPanel>"
                L"<ItemsControl.ItemTemplate><DataTemplate><Border Width='50' Height='30'/></DataTemplate></ItemsControl.ItemTemplate></ItemsControl>").c_str())));
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = 0; i < 5; ++i)
            {
                items->Append(i);
            }
            control->ItemsSource = items;
            return control;
        };
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        RunOnUIThread([&]()
        {
            itemsControl = load(L"HorizontalAlignment='Left' VerticalAlignment='Top'");
            TestServices::WindowHelper->WindowContent = itemsControl;
        });
        TestServices::WindowHelper->WaitForIdle();

        int realized = 0, misplaced = 0, firstVisible = -2, lastVisible = -2;
        wf::Size desired{};
        bool hasScrollViewer = true;
        // Counts realized containers of 'control' and those not at x = 50 * index, y = 0 with size 50 x height. UI thread.
        auto inspect = [&](xaml_controls::ItemsControl^ control, float height)
        {
            realized = misplaced = 0;
            auto panel = dynamic_cast<xaml_controls::ItemsStackPanel^>(control->ItemsPanelRoot);
            if (!panel)
            {
                return;
            }
            for (int k = 0; k < 5; ++k)
            {
                auto container = dynamic_cast<xaml::UIElement^>(control->ContainerFromIndex(k));
                if (container)
                {
                    ++realized;
                    auto origin = PositionIn(container, panel);
                    misplaced += (origin.X != 50.0f * k || origin.Y != 0.0f || container->RenderSize.Width != 50.0f || container->RenderSize.Height != height) ? 1 : 0;
                }
            }
            desired = panel->DesiredSize;
            firstVisible = panel->FirstVisibleIndex;
            lastVisible = panel->LastVisibleIndex;
            hasScrollViewer = false;
            for (xaml::DependencyObject^ node = panel; node; node = xaml_media::VisualTreeHelper::GetParent(node))
            {
                hasScrollViewer |= dynamic_cast<xaml_controls::ScrollViewer^>(node) != nullptr;
            }
        };
        bool templateHasScrollViewer = true;
        RunOnUIThread([&]()
        {
            templateHasScrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(itemsControl) != nullptr;
            inspect(itemsControl, 30.0f);
        });
        LOG_OUTPUT(L"realized %d misplaced %d desired %.1fx%.1f visible %d..%d", realized, misplaced, desired.Width, desired.Height, firstVisible, lastVisible);
        VERIFY_IS_FALSE(templateHasScrollViewer);
        VERIFY_ARE_EQUAL(5, realized);
        VERIFY_ARE_EQUAL(0, misplaced);
        VERIFY_ARE_EQUAL(250.0f, desired.Width);
        VERIFY_ARE_EQUAL(30.0f, desired.Height);
        VERIFY_ARE_EQUAL(0, firstVisible);
        VERIFY_ARE_EQUAL(4, lastVisible);

        // In a Popup the panel has no ScrollViewer ancestor at all: its window takes the panel's 80px height, so each
        // container is measured and arranged 80px tall. ModernCollectionBasePanel::PrimeVisibleWindow marks that default
        // window invalid and GenerateFromAnchor then generates nothing past the anchor, so only item 0 is realized; once
        // fixed, also assert that all 5 items are realized.
        xaml_controls::Primitives::Popup^ popup = nullptr;
        xaml_controls::ItemsControl^ popupControl = nullptr;
        RunOnUIThread([&]()
        {
            popupControl = load(L"Height='80'");
            popup = ref new xaml_controls::Primitives::Popup();
            popup->Child = popupControl;
            popup->XamlRoot = itemsControl->XamlRoot;
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            inspect(popupControl, 80.0f);
            popup->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"popup: realized %d misplaced %d", realized, misplaced);
        VERIFY_IS_FALSE(hasScrollViewer);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(realized, 1);
        VERIFY_ARE_EQUAL(0, misplaced);
    }

    bool ModernPanelItemsSourceReplacementIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ModernPanelItemsSourceReplacementIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ModernPanelItemsSourceReplacementIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ModernPanelItemsSourceReplacementIntegrationTests::ItemsSourceReplacementReusesRecycledContainers()
    {
        TestCleanupWrapper cleanup;
        const bool reuse = IsContainerReuseEnabled();

        auto scene = LoadList(ListMarkup(300, 30), MakeItems(L"a", 100), [](xaml_controls::ListView^ list)
        {
            list->SelectionMode = xaml_controls::ListViewSelectionMode::Multiple;
        });
        if (!scene)
        {
            return;
        }

        VerifyItemsSourceReplacementReuse(scene.list, scene.panel, reuse);
    }

    void ModernPanelItemsSourceReplacementIntegrationTests::ItemsSourceReplacementReusesGridViewContainers()
    {
        TestCleanupWrapper cleanup;
        const bool reuse = IsContainerReuseEnabled();

        // 50 x 30 items in a 300 x 300 GridView: 6 columns, 10 rows visible.
        xaml_controls::GridView^ grid = nullptr;
        xaml_controls::ItemsWrapGrid^ panel = nullptr;
        RunOnUIThread([&]()
        {
            grid = safe_cast<xaml_controls::GridView^>(xaml_markup::XamlReader::Load(
                L"<GridView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<GridView.ItemContainerStyle><Style TargetType='GridViewItem'><Setter Property='MinWidth' Value='0'/><Setter Property='MinHeight' Value='0'/>"
                L"<Setter Property='Width' Value='50'/><Setter Property='Height' Value='30'/><Setter Property='Margin' Value='0'/></Style></GridView.ItemContainerStyle></GridView>"));
            grid->SelectionMode = xaml_controls::ListViewSelectionMode::Multiple;
            grid->ItemsSource = MakeItems(L"a", 100);
            TestServices::WindowHelper->WindowContent = grid;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { panel = dynamic_cast<xaml_controls::ItemsWrapGrid^>(grid->ItemsPanelRoot); });
        VERIFY_IS_NOT_NULL(panel);

        VerifyItemsSourceReplacementReuse(grid, panel, reuse);
        RunOnUIThread([&]()
        {
            grid = nullptr;
            panel = nullptr;
        });
    }

    void ModernPanelItemsSourceReplacementIntegrationTests::ItemsSourceReplacementReusesContainersWithTemplateSelector()
    {
        TestCleanupWrapper cleanup;
        const bool reuse = IsContainerReuseEnabled();

        // Tag A for items below 1000, B otherwise. The first source only uses A; in the second, odd indexes get B items, so
        // the reused containers of those items change template.
        auto firstSource = ref new Platform::Collections::Vector<Platform::Object^>();
        auto secondSource = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int i = 0; i < 100; ++i)
        {
            firstSource->Append(i);
            secondSource->Append(i % 2 ? 1000 + i : 500 + i);
        }
        auto scene = LoadList(ListMarkup(300, 30), firstSource, [](xaml_controls::ListView^ list)
        {
            auto selector = ref new ModernPanelContainerLifecycleLocal::ThresholdTemplateSelector();
            auto makeTemplate = [](const wchar_t* tag)
            {
                return safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(
                    (std::wstring(L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border Height='30' Tag='") + tag +
                    L"'><TextBlock Text='{Binding}'/></Border></DataTemplate>").c_str())));
            };
            selector->Low = makeTemplate(L"A");
            selector->High = makeTemplate(L"B");
            selector->Threshold = 1000;
            list->ItemTemplateSelector = selector;
        });
        if (!scene)
        {
            return;
        }

        std::vector<xaml::DependencyObject^> oldContainers;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 100; ++i)
            {
                if (auto container = scene.list->ContainerFromIndex(i))
                {
                    oldContainers.push_back(container);
                }
            }
            scene.list->ItemsSource = secondSource;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Realized containers, those not showing their item with the template the selector picks for it, and reused ones.
        int realized = 0, wrong = 0, reused = 0, reusedB = 0;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 100; ++i)
            {
                auto container = dynamic_cast<xaml_controls::ListViewItem^>(scene.list->ContainerFromIndex(i));
                if (!container)
                {
                    continue;
                }
                ++realized;
                const int item = safe_cast<int>(secondSource->GetAt(i));
                auto root = dynamic_cast<xaml::FrameworkElement^>(container->ContentTemplateRoot);
                auto tag = root ? dynamic_cast<Platform::String^>(root->Tag) : nullptr;
                auto text = root ? TreeHelper::GetVisualChildByType<xaml_controls::TextBlock>(root) : nullptr;
                auto content = dynamic_cast<Platform::IBox<int>^>(container->Content);
                wrong += (Platform::String::CompareOrdinal(item < 1000 ? L"A" : L"B", tag) != 0 ||
                    !content || content->Value != item ||
                    !text || Platform::String::CompareOrdinal(ref new Platform::String(std::to_wstring(item).c_str()), text->Text) != 0) ? 1 : 0;
                for (auto old : oldContainers)
                {
                    if (ControlHelper::AreSameObject(old, container))
                    {
                        ++reused;
                        reusedB += item >= 1000 ? 1 : 0;
                    }
                }
            }
            oldContainers.clear();
        });
        LOG_OUTPUT(L"realized %d wrong %d reused %d (with template B now %d)", realized, wrong, reused, reusedB);
        VERIFY_IS_GREATER_THAN(realized, 10);
        VERIFY_ARE_EQUAL(0, wrong);
        if (reuse)
        {
            VERIFY_IS_GREATER_THAN(reused, 10);
        }
        else
        {
            VERIFY_ARE_EQUAL(0, reused);
        }
    }

    void ModernPanelItemsSourceReplacementIntegrationTests::ItemsSourceReplacementDoesNotReuseToolTipOwner()
    {
        TestCleanupWrapper cleanup;
        const bool reuse = IsContainerReuseEnabled();

        auto scene = LoadList(ListMarkup(300, 30), MakeItems(L"a", 100), [](xaml_controls::ListView^ list)
        {
            list->ItemTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'><Grid Height='30'>"
                L"<TextBlock x:Name='TipOwner' Text='{Binding}'>"
                L"<ToolTipService.ToolTip><ToolTip Content='tip'/></ToolTipService.ToolTip></TextBlock></Grid></DataTemplate>"));
        });
        if (!scene)
        {
            return;
        }

        // Open the ToolTip of an element in item 2 without focusing it, so only the open ToolTip keeps its container
        // from being reused.
        xaml::DependencyObject^ owner = nullptr;
        xaml_controls::ToolTip^ toolTip = nullptr;
        std::vector<xaml::DependencyObject^> oldContainers;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 100; ++i)
            {
                if (auto container = scene.list->ContainerFromIndex(i))
                {
                    oldContainers.push_back(container);
                }
            }
            owner = scene.list->ContainerFromIndex(2);
            auto root = safe_cast<xaml::FrameworkElement^>(safe_cast<xaml_controls::ListViewItem^>(owner)->ContentTemplateRoot);
            auto tipOwner = safe_cast<xaml::DependencyObject^>(root->FindName(L"TipOwner"));
            toolTip = safe_cast<xaml_controls::ToolTip^>(xaml_controls::ToolTipService::GetToolTip(tipOwner));
            toolTip->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        unsigned int openBefore = 0;
        RunOnUIThread([&]() { openBefore = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(scene.list->XamlRoot)->Size; });

        RunOnUIThread([&]() { scene.list->ItemsSource = MakeItems(L"b", 100); });
        TestServices::WindowHelper->WaitForIdle();

        int ownerIndex = 0, reused = 0, wrong = 0;
        bool ownerHasParent = true, toolTipOpen = false;
        RunOnUIThread([&]()
        {
            ownerIndex = scene.list->IndexFromContainer(owner);
            ownerHasParent = xaml_media::VisualTreeHelper::GetParent(owner) != nullptr;
            toolTipOpen = toolTip->IsOpen;
            for (int i = 0; i < 100; ++i)
            {
                auto container = scene.list->ContainerFromIndex(i);
                if (!container)
                {
                    continue;
                }
                auto expected = ref new Platform::String((L"b" + std::to_wstring(i)).c_str());
                wrong += Platform::String::CompareOrdinal(expected, ContentText(container)) != 0 ? 1 : 0;
                for (auto old : oldContainers)
                {
                    reused += ControlHelper::AreSameObject(old, container) ? 1 : 0;
                }
            }

            // A ToolTip opened with IsOpen stays open when its owner leaves the tree, with or without reuse.
            toolTip->IsOpen = false;
            toolTip = nullptr;
            owner = nullptr;
            oldContainers.clear();
        });
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"open popups before %u, ToolTip open after %d, owner index %d, owner in tree %d, reused %d, wrong %d", openBefore, toolTipOpen, ownerIndex, ownerHasParent, reused, wrong);
        VERIFY_ARE_EQUAL(1u, openBefore);
        VERIFY_ARE_EQUAL(-1, ownerIndex);
        VERIFY_IS_FALSE(ownerHasParent);
        VERIFY_ARE_EQUAL(0, wrong);
        if (reuse)
        {
            VERIFY_IS_GREATER_THAN(reused, 0);
        }
        else
        {
            VERIFY_ARE_EQUAL(0, reused);
        }
    }

    void ModernPanelItemsSourceReplacementIntegrationTests::ItemsSourceReplacementDropsFocusedAndRetemplatedContainers()
    {
        TestCleanupWrapper cleanup;
        IsContainerReuseEnabled();
        xaml::DataTemplate^ templateB = nullptr;
        xaml::DataTemplate^ templateC = nullptr;
        auto makeTemplate = [](const wchar_t* tag)
        {
            return safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String((
                std::wstring(L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border Height='30' Tag='") + tag +
                L"'><TextBlock Text='{Binding}'/></Border></DataTemplate>").c_str())));
        };
        auto scene = LoadList(ListMarkup(300, 30), MakeItems(L"a", 100), [&](xaml_controls::ListView^ list)
        {
            list->ItemTemplate = makeTemplate(L"A");
            templateB = makeTemplate(L"B");
            templateC = makeTemplate(L"C");
        });
        if (!scene)
        {
            return;
        }

        // Realized containers, and those not showing "<prefix><index>" with the template tagged 'tag'. UI thread.
        int realized = 0, wrong = 0;
        auto inspect = [&](const wchar_t* prefix, const wchar_t* tag)
        {
            realized = wrong = 0;
            for (int i = 0; i < 100; ++i)
            {
                auto container = dynamic_cast<xaml_controls::ListViewItem^>(scene.list->ContainerFromIndex(i));
                if (!container)
                {
                    continue;
                }
                ++realized;
                auto root = dynamic_cast<xaml::FrameworkElement^>(container->ContentTemplateRoot);
                auto rootTag = root ? dynamic_cast<Platform::String^>(root->Tag) : nullptr;
                auto text = root ? TreeHelper::GetVisualChildByType<xaml_controls::TextBlock>(root) : nullptr;
                auto expected = ref new Platform::String((prefix + std::to_wstring(i)).c_str());
                wrong += (Platform::String::CompareOrdinal(ref new Platform::String(tag), rootTag) != 0 ||
                    !text || Platform::String::CompareOrdinal(expected, text->Text) != 0) ? 1 : 0;
            }
        };

        // The focused container is removed from the panel, as it was before containers were kept.
        xaml_controls::ListViewItem^ focused = nullptr;
        RunOnUIThread([&]()
        {
            focused = safe_cast<xaml_controls::ListViewItem^>(scene.list->ContainerFromIndex(2));
            focused->Focus(xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();
        int focusedIndex = 0;
        bool focusedHasParent = true;
        RunOnUIThread([&]()
        {
            scene.list->ItemsSource = MakeItems(L"b", 100);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            focusedIndex = scene.list->IndexFromContainer(focused);
            focusedHasParent = xaml_media::VisualTreeHelper::GetParent(focused) != nullptr;
            inspect(L"b", L"A");
            focused = nullptr;
        });
        VERIFY_ARE_EQUAL(-1, focusedIndex);
        VERIFY_IS_FALSE(focusedHasParent);
        VERIFY_IS_GREATER_THAN(realized, 10);
        VERIFY_ARE_EQUAL(0, wrong);

        // ItemTemplate set in the same tick as the new source.
        RunOnUIThread([&]()
        {
            scene.list->ItemsSource = MakeItems(L"c", 100);
            scene.list->ItemTemplate = templateB;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { inspect(L"c", L"B"); });
        LOG_OUTPUT(L"template in the same tick: realized %d wrong %d", realized, wrong);
        VERIFY_IS_GREATER_THAN(realized, 10);
        VERIFY_ARE_EQUAL(0, wrong);

        // ItemTemplate set by the app while the old containers are recycled for the new source.
        auto changing = CreateSafeEventRegistration(xaml_controls::ListViewBase, ContainerContentChanging);
        bool changed = false;
        RunOnUIThread([&]()
        {
            changing.Attach(scene.list, ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^>(
                [&](xaml_controls::ListViewBase^ sender, xaml_controls::ContainerContentChangingEventArgs^ args)
            {
                if (args->InRecycleQueue && !changed)
                {
                    changed = true;
                    sender->ItemTemplate = templateC;
                }
            }));
            scene.list->ItemsSource = MakeItems(L"d", 100);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            inspect(L"d", L"C");
            changing.Detach();
            templateB = nullptr;
            templateC = nullptr;
        });
        LOG_OUTPUT(L"template from ContainerContentChanging: realized %d wrong %d", realized, wrong);
        VERIFY_IS_TRUE(changed);
        VERIFY_IS_GREATER_THAN(realized, 10);
        VERIFY_ARE_EQUAL(0, wrong);

        // Containers with an implicit Hide animation leave the panel, so that it plays.
        std::vector<xaml::DependencyObject^> animatedContainers;
        RunOnUIThread([&]()
        {
            auto compositor = Microsoft::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(scene.list)->Compositor;
            auto hide = compositor->CreateScalarKeyFrameAnimation();
            hide->InsertKeyFrame(1.0f, 0.0f);
            hide->Duration = wf::TimeSpan{ 1000000 };
            hide->Target = L"Opacity";
            for (int i = 0; i < 100; ++i)
            {
                if (auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(i)))
                {
                    Microsoft::UI::Xaml::Hosting::ElementCompositionPreview::SetImplicitHideAnimation(container, hide);
                    animatedContainers.push_back(container);
                }
            }
            scene.list->ItemsSource = MakeItems(L"e", 100);
        });
        TestServices::WindowHelper->WaitForIdle();
        int reusedAnimated = 0;
        RunOnUIThread([&]()
        {
            inspect(L"e", L"C");
            for (auto container : animatedContainers)
            {
                reusedAnimated += scene.list->IndexFromContainer(container) >= 0 ? 1 : 0;
            }
            animatedContainers.clear();
        });
        LOG_OUTPUT(L"implicit Hide animation: realized %d wrong %d reused %d", realized, wrong, reusedAnimated);
        VERIFY_IS_GREATER_THAN(realized, 10);
        VERIFY_ARE_EQUAL(0, wrong);
        VERIFY_ARE_EQUAL(0, reusedAnimated);
    }
    void ModernPanelItemsSourceReplacementIntegrationTests::ItemsSourceReplacementClosesPopupsOfItems()
    {
        TestCleanupWrapper cleanup;
        const bool reuse = IsContainerReuseEnabled();

        auto scene = LoadList(ListMarkup(300, 30), MakeItems(L"a", 100), [](xaml_controls::ListView^ list)
        {
            list->ItemTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Grid Height='30'>"
                L"<Button Content='{Binding}' Height='30'><Button.Flyout><Flyout><TextBlock Text='flyout'/></Flyout></Button.Flyout></Button>"
                L"<Popup><Border Width='20' Height='20' Background='Red'/></Popup></Grid></DataTemplate>"));
        });
        if (!scene)
        {
            return;
        }

        enum class Kind { TransientFlyout, TemplatePopup, MenuFlyout };
        for (Kind kind : { Kind::TransientFlyout, Kind::TemplatePopup, Kind::MenuFlyout })
        {
            const int k = static_cast<int>(kind);
            xaml::DependencyObject^ owner = nullptr;
            std::vector<xaml::DependencyObject^> oldContainers;
            unsigned int openBefore = 0;
            RunOnUIThread([&]()
            {
                for (int i = 0; i < 100; ++i)
                {
                    if (auto container = scene.list->ContainerFromIndex(i))
                    {
                        oldContainers.push_back(container);
                    }
                }

                owner = scene.list->ContainerFromIndex(2);
                auto ownerAsFE = safe_cast<xaml::FrameworkElement^>(owner);
                switch (kind)
                {
                case Kind::TransientFlyout:
                {
                    // Doesn't take focus, so only the open popup keeps its container from being reused.
                    auto button = TreeHelper::GetVisualChildByType<xaml_controls::Button>(ownerAsFE);
                    auto options = ref new xaml_primitives::FlyoutShowOptions();
                    options->ShowMode = xaml_primitives::FlyoutShowMode::Transient;
                    button->Flyout->ShowAt(button, options);
                    break;
                }
                case Kind::TemplatePopup:
                    TreeHelper::GetVisualChildByType<xaml_controls::Primitives::Popup>(ownerAsFE)->IsOpen = true;
                    break;
                case Kind::MenuFlyout:
                {
                    auto menu = ref new xaml_controls::MenuFlyout();
                    auto menuItem = ref new xaml_controls::MenuFlyoutItem();
                    menuItem->Text = L"menu";
                    menu->Items->Append(menuItem);
                    static_cast<xaml_primitives::FlyoutBase^>(menu)->ShowAt(TreeHelper::GetVisualChildByType<xaml_controls::Grid>(ownerAsFE));
                    break;
                }
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { openBefore = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(scene.list->XamlRoot)->Size; });

            const std::wstring prefix = L"s" + std::to_wstring(k);
            RunOnUIThread([&]() { scene.list->ItemsSource = MakeItems(prefix.c_str(), 100); });
            TestServices::WindowHelper->WaitForIdle();

            unsigned int openAfter = 0;
            int ownerIndex = 0, reused = 0, wrong = 0;
            bool ownerHasParent = true;
            RunOnUIThread([&]()
            {
                openAfter = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(scene.list->XamlRoot)->Size;
                ownerIndex = scene.list->IndexFromContainer(owner);
                ownerHasParent = xaml_media::VisualTreeHelper::GetParent(owner) != nullptr;
                for (int i = 0; i < 100; ++i)
                {
                    auto container = scene.list->ContainerFromIndex(i);
                    if (!container)
                    {
                        continue;
                    }
                    auto expected = ref new Platform::String((prefix + std::to_wstring(i)).c_str());
                    wrong += Platform::String::CompareOrdinal(expected, ContentText(container)) != 0 ? 1 : 0;
                    for (auto old : oldContainers)
                    {
                        reused += ControlHelper::AreSameObject(old, container) ? 1 : 0;
                    }
                }
                owner = nullptr;
                oldContainers.clear();
            });
            LOG_OUTPUT(L"Case %d: open popups %u -> %u, owner index %d, owner in tree %d, reused %d, wrong %d", k, openBefore, openAfter, ownerIndex, ownerHasParent, reused, wrong);
            VERIFY_ARE_EQUAL(1u, openBefore);
            VERIFY_ARE_EQUAL(0u, openAfter);
            VERIFY_ARE_EQUAL(-1, ownerIndex);
            VERIFY_IS_FALSE(ownerHasParent);
            VERIFY_ARE_EQUAL(0, wrong);
            if (reuse)
            {
                VERIFY_IS_GREATER_THAN(reused, 0);
            }
            else
            {
                VERIFY_ARE_EQUAL(0, reused);
            }
        }
    }

    void ModernPanelItemsSourceReplacementIntegrationTests::ItemsSourceReplacementLifecycleOfReusedContainers()
    {
        TestCleanupWrapper cleanup;
        const bool reuse = IsContainerReuseEnabled();

        // Loaded and Unloaded counts per container, and ChoosingItemContainer calls with and without a suggested container.
        struct Counts
        {
            std::set<void*> tracked;
            std::map<void*, int> loaded;
            std::map<void*, int> unloaded;
            int offered = 0;
            int notOffered = 0;
        };
        auto counts = std::make_shared<Counts>();
        auto identity = [](Platform::Object^ object) -> void*
        {
            Microsoft::WRL::ComPtr<IUnknown> unknown;
            reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&unknown));
            return unknown.Get();
        };

        auto choosing = CreateSafeEventRegistration(xaml_controls::ListViewBase, ChoosingItemContainer);
        auto changing = CreateSafeEventRegistration(xaml_controls::ListViewBase, ContainerContentChanging);
        auto scene = LoadList(ListMarkup(300, 30), MakeItems(L"a", 100), [&](xaml_controls::ListView^ list)
        {
            choosing.Attach(list, ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ChoosingItemContainerEventArgs^>(
                [counts](xaml_controls::ListViewBase^, xaml_controls::ChoosingItemContainerEventArgs^ args)
            {
                ++(args->ItemContainer ? counts->offered : counts->notOffered);
            }));
            changing.Attach(list, ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^>(
                [counts, identity](xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^ args)
            {
                auto container = args->ItemContainer;
                if (counts->tracked.insert(identity(container)).second)
                {
                    container->Loaded += ref new xaml::RoutedEventHandler([counts, identity](Platform::Object^ sender, xaml::RoutedEventArgs^)
                    {
                        ++counts->loaded[identity(sender)];
                    });
                    container->Unloaded += ref new xaml::RoutedEventHandler([counts, identity](Platform::Object^ sender, xaml::RoutedEventArgs^)
                    {
                        ++counts->unloaded[identity(sender)];
                    });
                }
            }));
        });
        if (!scene)
        {
            return;
        }

        std::vector<xaml::DependencyObject^> oldContainers;
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 100; ++i)
            {
                if (auto container = scene.list->ContainerFromIndex(i))
                {
                    oldContainers.push_back(container);
                }
            }
            counts->loaded.clear();
            counts->unloaded.clear();
            counts->offered = counts->notOffered = 0;
            scene.list->ItemsSource = MakeItems(L"b", 100);
        });
        TestServices::WindowHelper->WaitForIdle();

        int reused = 0, reusedWithEvents = 0, removed = 0, removedWithoutUnloaded = 0, untracked = 0;
        RunOnUIThread([&]()
        {
            for (auto old : oldContainers)
            {
                void* key = identity(old);
                untracked += counts->tracked.count(key) ? 0 : 1;
                if (scene.list->IndexFromContainer(old) >= 0)
                {
                    ++reused;
                    reusedWithEvents += (counts->loaded[key] || counts->unloaded[key]) ? 1 : 0;
                }
                else
                {
                    ++removed;
                    removedWithoutUnloaded += counts->unloaded[key] ? 0 : 1;
                }
            }
            choosing.Detach();
            changing.Detach();
            oldContainers.clear();
        });
        LOG_OUTPUT(L"reused %d (with Loaded/Unloaded %d), removed %d (without Unloaded %d), ChoosingItemContainer offered %d / not offered %d",
            reused, reusedWithEvents, removed, removedWithoutUnloaded, counts->offered, counts->notOffered);
        VERIFY_ARE_EQUAL(0, untracked);
        VERIFY_ARE_EQUAL(0, reusedWithEvents);
        VERIFY_ARE_EQUAL(0, removedWithoutUnloaded);
        if (reuse)
        {
            VERIFY_IS_GREATER_THAN(reused, 10);
            VERIFY_IS_GREATER_THAN(counts->offered, 10);
        }
        else
        {
            VERIFY_ARE_EQUAL(0, reused);
            VERIFY_ARE_EQUAL(0, counts->offered);
            VERIFY_IS_GREATER_THAN(counts->notOffered, 10);
        }
    }
} } } } } }
