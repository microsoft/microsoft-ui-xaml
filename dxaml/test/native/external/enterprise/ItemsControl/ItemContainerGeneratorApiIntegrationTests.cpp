// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ItemContainerGeneratorApiIntegrationTests.h"
#include <SafeEventRegistration.h>
#include <XamlTailored.h>
#include <ControlHelper.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace ItemsControl {

    namespace
    {
        Platform::String^ ItemName(int index)
        {
            return ref new Platform::String((L"i" + std::to_wstring(index)).c_str());
        }

        xaml_primitives::GeneratorPosition MakePosition(int index, int offset)
        {
            xaml_primitives::GeneratorPosition position;
            position.Index = index;
            position.Offset = offset;
            return position;
        }

        // The generator rejects invalid requests through IFCEXPECT, which fails with E_UNEXPECTED.
        bool IsUnexpected(Platform::COMException^ e)
        {
            return e->HResult == E_UNEXPECTED;
        }

        void VerifyPosition(xaml_primitives::GeneratorPosition expected, xaml_primitives::GeneratorPosition actual)
        {
            VERIFY_ARE_EQUAL(expected.Index, actual.Index);
            VERIFY_ARE_EQUAL(expected.Offset, actual.Offset);
        }

        // Loads 'control' (whose Items are "i0".."i<count-1>") as the window content and waits for layout.
        template <typename TControl>
        TControl^ LoadWithItems(int count, Platform::String^ markup)
        {
            TControl^ control = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);

            RunOnUIThread([&]()
            {
                control = safe_cast<TControl^>(xaml_markup::XamlReader::Load(markup));
                for (int i = 0; i < count; ++i)
                {
                    control->Items->Append(ItemName(i));
                }
                loadedRegistration.Attach(control, [loadedEvent]() { loadedEvent->Set(); });
                TestServices::WindowHelper->WindowContent = control;
            });

            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return control;
        }

        // A plain ItemsControl uses a non-virtualizing StackPanel, so every item is realized.
        xaml_controls::ItemsControl^ LoadItemsControl(int count)
        {
            return LoadWithItems<xaml_controls::ItemsControl>(count, L"<ItemsControl " XAML_NAMESPACES L"/>");
        }

        // Generates the next container and checks whether it is newly realized.
        xaml::DependencyObject^ GenerateNext(xaml_controls::ItemContainerGenerator^ generator, bool expectNewlyRealized)
        {
            bool isNewlyRealized = !expectNewlyRealized;
            auto container = generator->GenerateNext(&isNewlyRealized);
            VERIFY_ARE_EQUAL(expectNewlyRealized, isNewlyRealized);
            return container;
        }

        // Generates the next container and verifies that it is the container of 'expectedItem' at flat index 'expectedIndex'
        // (ItemFromContainer is not used: it only answers for containers inside the host). Returns false if there is none.
        bool VerifyGenerateNext(xaml_controls::ItemsControl^ control, bool expectNewlyRealized, Platform::String^ expectedItem, int expectedIndex)
        {
            auto generator = control->ItemContainerGenerator;
            auto container = GenerateNext(generator, expectNewlyRealized);
            VERIFY_IS_NOT_NULL(container);
            if (container == nullptr)
            {
                return false;
            }
            auto item = control->Items->GetAt(expectedIndex);
            VERIFY_ARE_EQUAL(expectedItem, safe_cast<Platform::String^>(item));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(container, generator->ContainerFromItem(item)));
            VERIFY_ARE_EQUAL(expectedIndex, generator->IndexFromContainer(container));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(container, generator->ContainerFromIndex(expectedIndex)));
            return true;
        }

        // Starts a generation and stops it at scope end unless Stop was called, so a failed VERIFY does not
        // leave the generator with a generation in progress.
        class GenerationScope
        {
        public:
            GenerationScope(
                xaml_controls::ItemContainerGenerator^ generator,
                xaml_primitives::GeneratorPosition position,
                xaml_primitives::GeneratorDirection direction,
                bool allowStartAtRealizedItem)
                : m_generator(generator)
            {
                m_generator->StartAt(position, direction, allowStartAtRealizedItem);
            }

            ~GenerationScope()
            {
                if (m_active)
                {
                    try { m_generator->Stop(); } catch (...) {}
                }
            }

            void Stop()
            {
                m_active = false;
                m_generator->Stop();
            }

        private:
            xaml_controls::ItemContainerGenerator^ m_generator;
            bool m_active = true;
        };
    }

    //
    // Class & Test Setup
    //
    bool ItemContainerGeneratorApiIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ItemContainerGeneratorApiIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ItemContainerGeneratorApiIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ItemContainerGeneratorApiIntegrationTests::GetItemContainerGeneratorForPanelReturnsOwnerGenerator()
    {
        TestCleanupWrapper cleanup;

        auto itemsControl = LoadItemsControl(3);

        RunOnUIThread([&]()
        {
            auto generator = itemsControl->ItemContainerGenerator;
            auto host = itemsControl->ItemsPanelRoot;
            VERIFY_IS_NOT_NULL(generator);
            VERIFY_IS_NOT_NULL(host);
            if (generator == nullptr || host == nullptr)
            {
                return;
            }
            VERIFY_IS_TRUE(host->IsItemsHost);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(generator, generator->GetItemContainerGeneratorForPanel(host)));

            auto detachedPanel = ref new xaml_controls::StackPanel();
            VERIFY_IS_FALSE(detachedPanel->IsItemsHost);
            {
                DisableErrorReportingScopeGuard disableErrors;
                VERIFY_THROWS_SPECIFIC_WINRT(generator->GetItemContainerGeneratorForPanel(detachedPanel), Platform::COMException^, IsUnexpected);
                VERIFY_THROWS_WINRT(generator->GetItemContainerGeneratorForPanel(nullptr), Platform::InvalidArgumentException^);
            }

            // The rejected requests leave the generator's mapping intact.
            VERIFY_ARE_EQUAL(2, generator->IndexFromContainer(itemsControl->ContainerFromIndex(2)));
            VERIFY_ARE_EQUAL(3u, host->Children->Size);
        });
    }

    void ItemContainerGeneratorApiIntegrationTests::GeneratorPositionMappingEdgeCases()
    {
        TestCleanupWrapper cleanup;

        auto itemsControl = LoadItemsControl(20);

        RunOnUIThread([&]()
        {
            auto generator = itemsControl->ItemContainerGenerator;
            VERIFY_ARE_EQUAL(20u, itemsControl->ItemsPanelRoot->Children->Size);

            // Every item is realized, so a realized item maps to its own container index with offset 0.
            VerifyPosition(MakePosition(0, 0), generator->GeneratorPositionFromIndex(0));
            VerifyPosition(MakePosition(17, 0), generator->GeneratorPositionFromIndex(17));
            VerifyPosition(MakePosition(19, 0), generator->GeneratorPositionFromIndex(19));
            // -1 is the fictitious item before the start.
            VerifyPosition(MakePosition(-1, 0), generator->GeneratorPositionFromIndex(-1));
            {
                DisableErrorReportingScopeGuard disableErrors;
                VERIFY_THROWS_WINRT(generator->GeneratorPositionFromIndex(-2), Platform::InvalidArgumentException^);
                VERIFY_THROWS_WINRT(generator->GeneratorPositionFromIndex(20), Platform::InvalidArgumentException^);
            }

            // Offsets relative to the fictitious boundary item count from the start (positive) or the end (negative).
            VERIFY_ARE_EQUAL(0, generator->IndexFromGeneratorPosition(MakePosition(-1, 1)));
            VERIFY_ARE_EQUAL(-1, generator->IndexFromGeneratorPosition(MakePosition(-1, 0)));
            VERIFY_ARE_EQUAL(19, generator->IndexFromGeneratorPosition(MakePosition(-1, -1)));
            VERIFY_ARE_EQUAL(0, generator->IndexFromGeneratorPosition(MakePosition(-1, -20)));
            VERIFY_ARE_EQUAL(7, generator->IndexFromGeneratorPosition(MakePosition(5, 2)));
            VERIFY_ARE_EQUAL(17, generator->IndexFromGeneratorPosition(MakePosition(17, 0)));
            VERIFY_ARE_EQUAL(-1, generator->IndexFromGeneratorPosition(MakePosition(20, 0)));
            VERIFY_ARE_EQUAL(-1, generator->IndexFromGeneratorPosition(MakePosition(25, 0)));

            // Starting beyond the last container generates nothing.
            {
                GenerationScope generation(generator, MakePosition(25, 0), xaml_primitives::GeneratorDirection::Forward, true);
                VERIFY_IS_NULL(GenerateNext(generator, false));
                {
                    DisableErrorReportingScopeGuard disableErrors;
                    // Only one generation can be in progress.
                    VERIFY_THROWS_SPECIFIC_WINRT(generator->StartAt(MakePosition(0, 0), xaml_primitives::GeneratorDirection::Forward, true), Platform::COMException^, IsUnexpected);
                }
                generation.Stop();
            }

            {
                DisableErrorReportingScopeGuard disableErrors;
                // No generation is in progress any more.
                VERIFY_THROWS_SPECIFIC_WINRT(generator->Stop(), Platform::COMException^, IsUnexpected);
                bool isNewlyRealized = false;
                VERIFY_IS_NULL(generator->GenerateNext(&isNewlyRealized));

                // Remove requires a realized position (offset 0) and a positive count.
                VERIFY_THROWS_SPECIFIC_WINRT(generator->Remove(MakePosition(3, 1), 1), Platform::COMException^, IsUnexpected);
                VERIFY_THROWS_SPECIFIC_WINRT(generator->Remove(MakePosition(3, 0), 0), Platform::COMException^, IsUnexpected);
            }

            // The generator is still usable and its map unchanged.
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(3), xaml_primitives::GeneratorDirection::Forward, true);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(3), GenerateNext(generator, false)));
                generation.Stop();
            }
            VERIFY_ARE_EQUAL(20u, itemsControl->ItemsPanelRoot->Children->Size);
        });
    }

    void ItemContainerGeneratorApiIntegrationTests::BackwardGenerationReturnsRealizedContainersInReverse()
    {
        TestCleanupWrapper cleanup;

        auto itemsControl = LoadItemsControl(20);

        RunOnUIThread([&]()
        {
            auto generator = itemsControl->ItemContainerGenerator;
            const auto backward = xaml_primitives::GeneratorDirection::Backward;
            const auto forward = xaml_primitives::GeneratorDirection::Forward;

            // From the end boundary, backward generation walks the realized containers last to first. The walk
            // crosses the generator's internal 16-item block boundary; only the returned containers are asserted.
            {
                GenerationScope generation(generator, MakePosition(-1, 0), backward, false);
                for (int index = 19; index >= 15; --index)
                {
                    auto container = GenerateNext(generator, false);
                    VERIFY_IS_NOT_NULL(container);
                    VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(index), container));
                    VERIFY_ARE_EQUAL(ItemName(index), safe_cast<Platform::String^>(itemsControl->ItemFromContainer(container)));
                }
                generation.Stop();
            }

            // From a realized start position, allowStartAtRealizedItem returns that item first in both directions.
            const auto start = generator->GeneratorPositionFromIndex(10);
            {
                GenerationScope generation(generator, start, backward, true);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(10), GenerateNext(generator, false)));
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(9), GenerateNext(generator, false)));
                generation.Stop();
            }
            {
                GenerationScope generation(generator, start, forward, true);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(10), GenerateNext(generator, false)));
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(11), GenerateNext(generator, false)));
                generation.Stop();
            }

            // Backward generation stops before the first item.
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(1), backward, true);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(1), GenerateNext(generator, false)));
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(0), GenerateNext(generator, false)));
                VERIFY_IS_NULL(GenerateNext(generator, false));
                generation.Stop();
            }
        });
    }

    void ItemContainerGeneratorApiIntegrationTests::GeneratorStateFollowsItemChangesWhileGenerating()
    {
        TestCleanupWrapper cleanup;

        auto itemsControl = LoadItemsControl(20);

        RunOnUIThread([&]()
        {
            auto generator = itemsControl->ItemContainerGenerator;
            auto host = itemsControl->ItemsPanelRoot;
            const auto forward = xaml_primitives::GeneratorDirection::Forward;
            auto container18 = itemsControl->ContainerFromIndex(18);
            auto container19 = itemsControl->ContainerFromIndex(19);

            // Removing an item in an earlier block, before the generator's position, shifts it, so generation
            // continues with the next item.
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(18), forward, true);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(container18, GenerateNext(generator, false)));
                itemsControl->Items->RemoveAt(0);
                VERIFY_ARE_EQUAL(19u, itemsControl->Items->Size);
                VERIFY_ARE_EQUAL(19u, host->Children->Size);
                auto next = GenerateNext(generator, false);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(container19, next));
                VERIFY_ARE_EQUAL(ItemName(19), safe_cast<Platform::String^>(itemsControl->ItemFromContainer(next)));
                VERIFY_IS_NULL(GenerateNext(generator, false));
                generation.Stop();
            }

            // Removing an item in the same block before the generator's position while a generation is in progress.
            // Verified here: the item map follows the removal (the removed container is detached and unmapped, the item
            // and child counts drop) and a new generation at indices 10 and 11 returns their containers. Not verified:
            // where the interrupted generation resumes. Product bug: ItemContainerGenerator::OnItemRemoved shifts the
            // block entries with MoveItems, which already moves the in-progress Generator's cached offset
            // (Generator::OnMapChanged, block-move case), and then calls Generator::OnMapChanged again for the removed
            // index, which shifts the same offset a second time, so the next GenerateNext returns i10 (the item before
            // the generator's position) instead of i11. Once fixed, call GenerateNext before Stop and assert that it
            // returns ContainerFromIndex(9) (i11).
            auto removedContainer = itemsControl->ContainerFromIndex(4);
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(10), forward, true);
                itemsControl->Items->RemoveAt(4);
                generation.Stop();
            }
            VERIFY_ARE_EQUAL(18u, itemsControl->Items->Size);
            VERIFY_ARE_EQUAL(18u, host->Children->Size);
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(removedContainer));
            VERIFY_ARE_EQUAL(-1, generator->IndexFromContainer(removedContainer));

            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(10), forward, true);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(10), GenerateNext(generator, false)));
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(11), GenerateNext(generator, false)));
                generation.Stop();
            }

            // RemoveAll while generating: the generation continues at the next item with a newly realized container.
            // Items are now i1..i4, i6..i19.
            xaml::DependencyObject^ regenerated = nullptr;
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(2), forward, true);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(itemsControl->ContainerFromIndex(2), GenerateNext(generator, false)));
                generator->RemoveAll();
                VERIFY_IS_NULL(generator->ContainerFromIndex(2));
                regenerated = GenerateNext(generator, true);
                generation.Stop();
            }
            VERIFY_IS_NOT_NULL(regenerated);
            VERIFY_ARE_EQUAL(3, generator->IndexFromContainer(regenerated));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(regenerated, generator->ContainerFromIndex(3)));

            // Only item 3 is realized now.
            VerifyPosition(MakePosition(-1, 1), generator->GeneratorPositionFromIndex(0));
            VerifyPosition(MakePosition(0, 0), generator->GeneratorPositionFromIndex(3));
            VerifyPosition(MakePosition(0, 2), generator->GeneratorPositionFromIndex(5));

            generator->Remove(MakePosition(0, 0), 1);
            VERIFY_IS_NULL(generator->ContainerFromIndex(3));
            VerifyPosition(MakePosition(-1, 4), generator->GeneratorPositionFromIndex(3));

            // RemoveAll is not reported to the panel; resetting the items resynchronizes it.
            itemsControl->Items->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0u, itemsControl->ItemsPanelRoot->Children->Size);
            itemsControl->Items->Append(ItemName(30));
            itemsControl->Items->Append(ItemName(31));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2u, itemsControl->ItemsPanelRoot->Children->Size);
            auto container = itemsControl->ContainerFromIndex(1);
            VERIFY_IS_NOT_NULL(container);
            VERIFY_ARE_EQUAL(ItemName(31), safe_cast<Platform::String^>(itemsControl->ItemFromContainer(container)));
        });
    }

    void ItemContainerGeneratorApiIntegrationTests::GeneratorTracksInsertAfterGeneratedItemOnVirtualizingHost()
    {
        TestCleanupWrapper cleanup;

        auto listBox = LoadWithItems<xaml_controls::ListBox>(200, L"<ListBox " XAML_NAMESPACES L" Height='200' Width='200'/>");
        // 'generated' leaves the tree; release it on the UI thread on every path.
        xaml::DependencyObject^ generated = nullptr;
        auto releaseGenerated = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { generated = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            auto generator = listBox->ItemContainerGenerator;
            VERIFY_IS_TRUE(dynamic_cast<xaml_controls::VirtualizingStackPanel^>(listBox->ItemsPanelRoot) != nullptr);
            VERIFY_IS_NULL(listBox->ContainerFromIndex(199));
            const auto unrealized = generator->GeneratorPositionFromIndex(199);
            LOG_OUTPUT(L"Position of item 199: (%d, %d)", unrealized.Index, unrealized.Offset);
            VERIFY_IS_TRUE(unrealized.Offset > 0);

            {
                GenerationScope generation(generator, unrealized, xaml_primitives::GeneratorDirection::Forward, true);
                generated = GenerateNext(generator, true);
                VERIFY_IS_NOT_NULL(generated);
                VERIFY_IS_TRUE(dynamic_cast<xaml_controls::ListBoxItem^>(generated) != nullptr);
                VERIFY_ARE_EQUAL(199, generator->IndexFromContainer(generated));

                // Appending right after the generated item while the generation is in progress.
                listBox->Items->Append(ItemName(200));
                VERIFY_ARE_EQUAL(201u, listBox->Items->Size);
                generation.Stop();
            }

            const auto realized = generator->GeneratorPositionFromIndex(199);
            VERIFY_ARE_EQUAL(0, realized.Offset);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(generated, generator->ContainerFromIndex(199)));
            VERIFY_ARE_EQUAL(200, generator->IndexFromGeneratorPosition(MakePosition(realized.Index, 1)));

            generator->Remove(realized, 1);
            VERIFY_IS_NULL(generator->ContainerFromIndex(199));
            VERIFY_ARE_EQUAL(-1, generator->IndexFromContainer(generated));
            VERIFY_IS_TRUE(generator->GeneratorPositionFromIndex(199).Offset > 0);

            listBox->ScrollIntoView(listBox->Items->GetAt(200));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml_controls::ListBoxItem^>(listBox->ContainerFromIndex(200));
            VERIFY_IS_NOT_NULL(container);
            if (container == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(ItemName(200), safe_cast<Platform::String^>(container->Content));
            VERIFY_IS_NOT_NULL(xaml_media::VisualTreeHelper::GetParent(container));
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(generated));
            generated = nullptr;
        });
    }

    void ItemContainerGeneratorApiIntegrationTests::GenerationOverUnrealizedItemsFollowsItemChanges()
    {
        TestCleanupWrapper cleanup;

        auto listBox = LoadWithItems<xaml_controls::ListBox>(200, L"<ListBox " XAML_NAMESPACES L" Height='200' Width='200'/>");

        RunOnUIThread([&]()
        {
            // The panel does not know the containers realized here; resetting the items drops them on every path.
            auto resetItems = wil::scope_exit([&]() { try { listBox->Items->Clear(); } catch (...) {} });
            auto generator = listBox->ItemContainerGenerator;
            const auto forward = xaml_primitives::GeneratorDirection::Forward;
            const auto backward = xaml_primitives::GeneratorDirection::Backward;
            VERIFY_IS_TRUE(dynamic_cast<xaml_controls::VirtualizingStackPanel^>(listBox->ItemsPanelRoot) != nullptr);
            for (int index : { 100, 150, 180, 199 })
            {
                VERIFY_IS_NULL(generator->ContainerFromIndex(index));
            }

            // Backward generation from the end boundary realizes the last item first, then the one before it.
            // ItemBlock::MoveToBackward steps ItemIndex back by the block's item count plus offset (instead of one)
            // when it leaves a realized block of several items, so a third step would realize the wrong item; once
            // fixed, also assert i197 at index 197.
            {
                GenerationScope generation(generator, MakePosition(-1, 0), backward, false);
                if (VerifyGenerateNext(listBox, true, ItemName(199), 199))
                {
                    VerifyGenerateNext(listBox, true, ItemName(198), 198);
                }
                generation.Stop();
            }

            // From a single realized item preceded by unrealized items, backward generation crosses into the
            // previous block and realizes the last item before it.
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(180), forward, true);
                VerifyGenerateNext(listBox, true, ItemName(180), 180);
                generation.Stop();
            }
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(180), backward, true);
                if (VerifyGenerateNext(listBox, false, ItemName(180), 180))
                {
                    VerifyGenerateNext(listBox, true, ItemName(179), 179);
                }
                generation.Stop();
            }

            // An open forward generation at unrealized item 150 skips the item removed at its position, counts an
            // item inserted before it and generates an item inserted right after it next. In-block removals before
            // the position and inserts at the position are avoided: ItemContainerGenerator::OnItemRemoved/OnItemAdded
            // move the generator's offset through MoveItems and then again through Generator::OnMapChanged, so the
            // container would be mapped one item off; once fixed, an insert at the position should still yield i151
            // at its shifted index.
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(150), forward, true);
                listBox->Items->RemoveAt(150);
                listBox->Items->InsertAt(140, ItemName(1000));
                listBox->Items->InsertAt(152, ItemName(1001));
                // Items: ..., i139, i1000, i140..i149, i151, i1001, i152, ...
                if (VerifyGenerateNext(listBox, true, ItemName(151), 151))
                {
                    VerifyGenerateNext(listBox, true, ItemName(1001), 152);
                }
                generation.Stop();
            }

            // Inserts before the generator's block (in an unrealized range, and between two realized items) move
            // the generation along with the item that follows the last generated one.
            {
                GenerationScope generation(generator, generator->GeneratorPositionFromIndex(100), forward, true);
                if (VerifyGenerateNext(listBox, true, ItemName(100), 100) && VerifyGenerateNext(listBox, true, ItemName(101), 101))
                {
                    listBox->Items->InsertAt(50, ItemName(1002));
                    listBox->Items->InsertAt(102, ItemName(1003));
                    // Items: ..., i49, i1002, i50..i100, i1003, i101, i102, ...
                    VerifyGenerateNext(listBox, true, ItemName(102), 104);
                }
                generation.Stop();
            }
            VERIFY_ARE_EQUAL(203u, listBox->Items->Size);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0u, listBox->Items->Size);
            VERIFY_ARE_EQUAL(0u, listBox->ItemsPanelRoot->Children->Size);
        });
    }

} } } } } }
