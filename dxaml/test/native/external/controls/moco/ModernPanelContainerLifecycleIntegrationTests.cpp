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

    // Returns a new ListViewItem-rooted template on every call.
    [wf::Metadata::WebHostHidden]
    public ref class FreshTemplateSelector sealed : public xaml_controls::DataTemplateSelector
    {
    public:
        xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item) override
        {
            return safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><ListViewItem Height='10' MinHeight='0'/></DataTemplate>"));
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

        // A DataTemplate whose root is the item container itself (ListViewItem or GridViewItem), tagged with 'tag'.
        xaml::DataTemplate^ MakeContainerRootTemplate(const wchar_t* containerType, const wchar_t* tag)
        {
            return safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(
                (std::wstring(L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><") + containerType +
                    L" Height='10' MinHeight='0' Tag='" + tag + L"'/></DataTemplate>").c_str())));
        }

        // A DataTemplate whose root is a Border tagged with 'tag'; the list generates the container around it.
        xaml::DataTemplate^ MakePlainTemplate(const wchar_t* tag)
        {
            return safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(
                (std::wstring(L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border Height='10' Tag='") +
                    tag + L"'/></DataTemplate>").c_str())));
        }

        struct SelectorListScene
        {
            xaml_controls::ListViewBase^ list = nullptr;
            xaml_controls::ScrollViewer^ sv = nullptr;
            explicit operator bool() const { return list != nullptr && sv != nullptr; }
        };

        // A 200 x 300 ListView or GridView with the given ItemTemplateSelector and no ItemTemplate.
        SelectorListScene LoadSelectorList(bool gridView, Platform::Object^ source, xaml_controls::DataTemplateSelector^ selector)
        {
            SelectorListScene scene;
            RunOnUIThread([&]()
            {
                scene.list = gridView
                    ? static_cast<xaml_controls::ListViewBase^>(ref new xaml_controls::GridView())
                    : static_cast<xaml_controls::ListViewBase^>(ref new xaml_controls::ListView());
                scene.list->Width = 200;
                scene.list->Height = 300;
                scene.list->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                scene.list->VerticalAlignment = xaml::VerticalAlignment::Top;
                scene.list->ItemTemplateSelector = selector;
                scene.list->ItemsSource = source;
                TestServices::WindowHelper->WindowContent = scene.list;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                scene.sv = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.list);
            });
            VERIFY_IS_NOT_NULL(scene.sv);
            return scene;
        }

        // Counts realized containers and those whose template is not the one the selector picks for their item: a
        // container-root template is identified by the container's Tag, a plain template by its ContentTemplateRoot's Tag.
        struct TemplateCheck { int realized = 0; int wrongTemplate = 0; int wrongDataContext = 0; };

        TemplateCheck CheckTemplates(xaml_controls::ListViewBase^ list, int threshold, bool highIsPlain)
        {
            TemplateCheck result;
            RunOnUIThread([&]()
            {
                for (unsigned i = 0; i < list->Items->Size; ++i)
                {
                    auto container = dynamic_cast<xaml_controls::ContentControl^>(list->ContainerFromIndex(i));
                    if (!container)
                    {
                        continue;
                    }
                    ++result.realized;
                    int value = safe_cast<int>(list->Items->GetAt(i));
                    bool expectLow = value < threshold;
                    auto containerTag = dynamic_cast<Platform::String^>(container->Tag);
                    auto root = dynamic_cast<xaml::FrameworkElement^>(container->ContentTemplateRoot);
                    auto contentTag = root ? dynamic_cast<Platform::String^>(root->Tag) : nullptr;
                    bool correct = (expectLow || !highIsPlain)
                        ? Platform::String::CompareOrdinal(containerTag, expectLow ? L"A" : L"B") == 0
                        : containerTag == nullptr && Platform::String::CompareOrdinal(contentTag, L"B") == 0;
                    result.wrongTemplate += correct ? 0 : 1;
                    if (!highIsPlain || expectLow)
                    {
                        auto data = dynamic_cast<Platform::IBox<int>^>(container->DataContext);
                        result.wrongDataContext += (data && data->Value == value) ? 0 : 1;
                    }
                }
            });
            return result;
        }

        void VerifyTemplates(xaml_controls::ListViewBase^ list, int threshold, bool highIsPlain, const wchar_t* step)
        {
            auto result = CheckTemplates(list, threshold, highIsPlain);
            LOG_OUTPUT(L"%s: realized %d wrongTemplate %d wrongDataContext %d", step, result.realized, result.wrongTemplate, result.wrongDataContext);
            VERIFY_IS_GREATER_THAN(result.realized, 0, step);
            VERIFY_ARE_EQUAL(0, result.wrongTemplate, step);
            VERIFY_ARE_EQUAL(0, result.wrongDataContext, step);
        }

        void ScrollIntoViewAndWait(xaml_controls::ListViewBase^ list, Platform::Object^ item)
        {
            RunOnUIThread([&]() { list->ScrollIntoView(item); });
            TestServices::WindowHelper->WaitForIdle();
        }

        Platform::Collections::Vector<Platform::Object^>^ MakeIntItems(int first, int count)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (int i = first; i < first + count; ++i)
            {
                items->Append(i);
            }
            return items;
        }

        // Items 0-999 use the A template and 1000-1999 the B template, both rooted in the list's own container type.
        // Jumping between the two ranges recycles many containers at once, which used to hand an A container to a B item.
        void VerifyTemplateRootContainersStayWithTheirTemplate(bool gridView)
        {
            TestCleanupWrapper cleanup;
            const wchar_t* containerType = gridView ? L"GridViewItem" : L"ListViewItem";
            auto items = MakeIntItems(0, 2000);
            ModernPanelContainerLifecycleLocal::ThresholdTemplateSelector^ selector = nullptr;
            RunOnUIThread([&]()
            {
                selector = ref new ModernPanelContainerLifecycleLocal::ThresholdTemplateSelector();
                selector->Low = MakeContainerRootTemplate(containerType, L"A");
                selector->High = MakeContainerRootTemplate(containerType, L"B");
                selector->Threshold = 1000;
            });
            auto scene = LoadSelectorList(gridView, items, selector);
            if (!scene)
            {
                return;
            }

            VerifyTemplates(scene.list, 1000, false, L"initial");
            for (int pass = 0; pass < 2; ++pass)
            {
                ScrollIntoViewAndWait(scene.list, items->GetAt(1999));
                VerifyTemplates(scene.list, 1000, false, L"after jumping to the end");
                ScrollIntoViewAndWait(scene.list, items->GetAt(0));
                VerifyTemplates(scene.list, 1000, false, L"after jumping to the top");
                ScrollIntoViewAndWait(scene.list, items->GetAt(1000));
                VerifyTemplates(scene.list, 1000, false, L"at the A/B boundary");
                ScrollIntoViewAndWait(scene.list, items->GetAt(1500));
                VerifyTemplates(scene.list, 1000, false, L"inside the B range");
            }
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

    void ModernPanelContainerLifecycleIntegrationTests::ListViewTemplateRootContainersStayWithTheirTemplate()
    {
        VerifyTemplateRootContainersStayWithTheirTemplate(false /* gridView */);
    }

    void ModernPanelContainerLifecycleIntegrationTests::GridViewTemplateRootContainersStayWithTheirTemplate()
    {
        VerifyTemplateRootContainersStayWithTheirTemplate(true /* gridView */);
    }

    void ModernPanelContainerLifecycleIntegrationTests::TemplateRootContainersStayWithTheirTemplateAfterReset()
    {
        TestCleanupWrapper cleanup;
        // 300 A items, realized past the viewport, are replaced by 12 B items: the reset puts every A container in the
        // recycle queue, so the B items find only A containers there.
        auto items = MakeIntItems(0, 300);
        ModernPanelContainerLifecycleLocal::ThresholdTemplateSelector^ selector = nullptr;
        RunOnUIThread([&]()
        {
            selector = ref new ModernPanelContainerLifecycleLocal::ThresholdTemplateSelector();
            selector->Low = MakeContainerRootTemplate(L"ListViewItem", L"A");
            selector->High = MakeContainerRootTemplate(L"ListViewItem", L"B");
            selector->Threshold = 1000;
        });
        auto scene = LoadSelectorList(false /* gridView */, items, selector);
        if (!scene)
        {
            return;
        }
        ScrollIntoViewAndWait(scene.list, items->GetAt(150));
        VerifyTemplates(scene.list, 1000, false, L"long A list");

        RunOnUIThread([&]()
        {
            items->Clear();
            for (int i = 1000; i < 1012; ++i)
            {
                items->Append(i);
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        auto result = CheckTemplates(scene.list, 1000, false);
        LOG_OUTPUT(L"short B list: realized %d wrongTemplate %d", result.realized, result.wrongTemplate);
        VERIFY_ARE_EQUAL(12, result.realized);
        VERIFY_ARE_EQUAL(0, result.wrongTemplate);
        VERIFY_ARE_EQUAL(0, result.wrongDataContext);
    }

    void ModernPanelContainerLifecycleIntegrationTests::MixedTemplateRootAndPlainTemplatesKeepTheirContainers()
    {
        TestCleanupWrapper cleanup;
        // A is rooted in a ListViewItem, B in a Border. An A container must not show a B item (its ContentTemplate is
        // never applied), and a generated B container must not be used as an A template root.
        auto items = MakeIntItems(0, 2000);
        ModernPanelContainerLifecycleLocal::ThresholdTemplateSelector^ selector = nullptr;
        RunOnUIThread([&]()
        {
            selector = ref new ModernPanelContainerLifecycleLocal::ThresholdTemplateSelector();
            selector->Low = MakeContainerRootTemplate(L"ListViewItem", L"A");
            selector->High = MakePlainTemplate(L"B");
            selector->Threshold = 1000;
        });
        auto scene = LoadSelectorList(false /* gridView */, items, selector);
        if (!scene)
        {
            return;
        }

        VerifyTemplates(scene.list, 1000, true, L"initial");
        for (int pass = 0; pass < 2; ++pass)
        {
            ScrollIntoViewAndWait(scene.list, items->GetAt(1999));
            VerifyTemplates(scene.list, 1000, true, L"after jumping to the end");
            ScrollIntoViewAndWait(scene.list, items->GetAt(0));
            VerifyTemplates(scene.list, 1000, true, L"after jumping to the top");
            ScrollIntoViewAndWait(scene.list, items->GetAt(1000));
            VerifyTemplates(scene.list, 1000, true, L"at the A/B boundary");
        }
    }

    void ModernPanelContainerLifecycleIntegrationTests::TemplateRootContainersForManyTemplatesStayBounded()
    {
        TestCleanupWrapper cleanup;
        // The selector creates a new container-root template on every call, so no queued container is ever
        // compatible. Template root containers are no longer reused across templates, so the panel must drop
        // unusable ones instead of keeping every container it ever created.
        auto items = MakeIntItems(0, 2000);
        auto selector = std::make_shared<ModernPanelContainerLifecycleLocal::FreshTemplateSelector^>(nullptr);
        RunOnUIThread([&]() { *selector = ref new ModernPanelContainerLifecycleLocal::FreshTemplateSelector(); });
        auto scene = LoadSelectorList(false /* gridView */, items, *selector);
        if (!scene)
        {
            return;
        }

        unsigned maxChildren = 0;
        int maxRealized = 0;
        for (int step = 0; step <= 20; ++step)
        {
            ScrollIntoViewAndWait(scene.list, items->GetAt(step * 99));
            RunOnUIThread([&]()
            {
                int realized = 0;
                for (unsigned i = 0; i < scene.list->Items->Size; ++i)
                {
                    realized += scene.list->ContainerFromIndex(i) ? 1 : 0;
                }
                maxRealized = (std::max)(maxRealized, realized);
                maxChildren = (std::max)(maxChildren, scene.list->ItemsPanelRoot->Children->Size);
            });
        }
        LOG_OUTPUT(L"max realized %d, max panel children %u", maxRealized, maxChildren);
        VERIFY_IS_GREATER_THAN(maxRealized, 0);
        // Realized containers plus at most about two fallback queue lengths (30) of recycled ones.
        VERIFY_IS_LESS_THAN_OR_EQUAL(maxChildren, static_cast<unsigned>(maxRealized + 2 * 30 + 10));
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
} } } } } }
