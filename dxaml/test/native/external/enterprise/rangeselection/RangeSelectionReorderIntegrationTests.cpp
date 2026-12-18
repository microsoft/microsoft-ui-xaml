// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RangeSelectionIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <Collection.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace RangeSelection {

    ref class ItemsChangedArgs sealed : public wfc::IVectorChangedEventArgs
    {
    public:
        ItemsChangedArgs(wfc::CollectionChange change, unsigned int index) : m_change(change), m_index(index) {}

        virtual property wfc::CollectionChange CollectionChange { wfc::CollectionChange get() { return m_change; } }
        virtual property unsigned int Index { unsigned int get() { return m_index; } }

    private:
        wfc::CollectionChange m_change;
        unsigned int m_index;
    };

    // Items source in which "Item n" is a Color value (R = n) that is boxed again on every GetAt, like a .NET
    // collection of a value type, so the same item is never returned as the same object twice.
    // Any other name is stored as a string, which keeps its identity.
    ref class ColorItems sealed : public wfc::IObservableVector<Platform::Object^>
    {
    internal:
        ColorItems(const std::vector<std::wstring>& names)
        {
            for (const auto& name : names)
            {
                if (name.compare(0, 5, L"Item ") == 0)
                {
                    ::Windows::UI::Color color = { 255, static_cast<unsigned char>(std::stoi(name.substr(5))), 0, 0 };
                    m_items.push_back(ref new Platform::Box<::Windows::UI::Color>(color));
                }
                else
                {
                    m_items.push_back(ref new Platform::String(name.c_str()));
                }
            }
        }

    public:
        virtual event wfc::VectorChangedEventHandler<Platform::Object^>^ VectorChanged;

        virtual wfc::IIterator<Platform::Object^>^ First() { return Snapshot()->First(); }
        virtual property unsigned int Size { unsigned int get() { return static_cast<unsigned int>(m_items.size()); } }

        virtual Platform::Object^ GetAt(unsigned int index)
        {
            auto color = dynamic_cast<Platform::IBox<::Windows::UI::Color>^>(m_items.at(index));
            return color != nullptr ? ref new Platform::Box<::Windows::UI::Color>(color->Value) : m_items.at(index);
        }

        virtual wfc::IVectorView<Platform::Object^>^ GetView() { return Snapshot()->GetView(); }

        virtual bool IndexOf(Platform::Object^ value, unsigned int* index)
        {
            *index = 0;
            auto color = dynamic_cast<Platform::IBox<::Windows::UI::Color>^>(value);
            for (unsigned int i = 0; i < m_items.size(); ++i)
            {
                auto itemColor = dynamic_cast<Platform::IBox<::Windows::UI::Color>^>(m_items[i]);
                const bool isEqual = color != nullptr
                    ? itemColor != nullptr && itemColor->Value.A == color->Value.A && itemColor->Value.R == color->Value.R &&
                      itemColor->Value.G == color->Value.G && itemColor->Value.B == color->Value.B
                    : m_items[i] == value;
                if (isEqual)
                {
                    *index = i;
                    return true;
                }
            }
            return false;
        }

        virtual void SetAt(unsigned int index, Platform::Object^ value)
        {
            m_items.at(index) = value;
            VectorChanged(this, ref new ItemsChangedArgs(wfc::CollectionChange::ItemChanged, index));
        }

        virtual void InsertAt(unsigned int index, Platform::Object^ value)
        {
            m_items.insert(m_items.begin() + index, value);
            VectorChanged(this, ref new ItemsChangedArgs(wfc::CollectionChange::ItemInserted, index));
        }

        virtual void RemoveAt(unsigned int index)
        {
            m_items.erase(m_items.begin() + index);
            VectorChanged(this, ref new ItemsChangedArgs(wfc::CollectionChange::ItemRemoved, index));
        }

        virtual void Append(Platform::Object^ value) { InsertAt(Size, value); }
        virtual void RemoveAtEnd() { RemoveAt(Size - 1); }

        virtual void Clear()
        {
            m_items.clear();
            VectorChanged(this, ref new ItemsChangedArgs(wfc::CollectionChange::Reset, 0));
        }

        virtual unsigned int GetMany(unsigned int startIndex, Platform::WriteOnlyArray<Platform::Object^>^ items)
        {
            unsigned int count = 0;
            for (; count < items->Length && startIndex + count < Size; ++count)
            {
                items[count] = GetAt(startIndex + count);
            }
            return count;
        }

        virtual void ReplaceAll(const Platform::Array<Platform::Object^>^ items)
        {
            m_items.clear();
            for (auto item : items)
            {
                m_items.push_back(item);
            }
            VectorChanged(this, ref new ItemsChangedArgs(wfc::CollectionChange::Reset, 0));
        }

    private:
        Platform::Collections::Vector<Platform::Object^>^ Snapshot()
        {
            auto snapshot = ref new Platform::Collections::Vector<Platform::Object^>();
            for (unsigned int i = 0; i < Size; ++i)
            {
                snapshot->Append(GetAt(i));
            }
            return snapshot;
        }

        std::vector<Platform::Object^> m_items;
    };
    namespace
    {
        using ItemVector = Platform::Collections::Vector<Platform::Object^>;
        using ListViewHandler = std::function<void(xaml_controls::ListView^, wfc::IVector<Platform::Object^>^)>;

        std::vector<std::wstring> ItemNames(std::initializer_list<int> indexes)
        {
            std::vector<std::wstring> names;
            for (const int index : indexes)
            {
                names.push_back(L"Item " + std::to_wstring(index));
            }
            return names;
        }

        ItemVector^ CreateItems(const std::vector<std::wstring>& names)
        {
            auto items = ref new ItemVector();
            for (const auto& name : names)
            {
                items->Append(ref new Platform::String(name.c_str()));
            }
            return items;
        }

        Platform::String^ ItemName(Platform::Object^ item)
        {
            auto color = dynamic_cast<Platform::IBox<::Windows::UI::Color>^>(item);
            if (color != nullptr)
            {
                return ref new Platform::String((L"Item " + std::to_wstring(color->Value.R)).c_str());
            }
            return safe_cast<Platform::String^>(item);
        }

        struct KeyboardReorderScenario
        {
            std::vector<std::wstring> items = ItemNames({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 });
            bool useColorItems = false;
            xaml_controls::ListViewSelectionMode selectionMode = xaml_controls::ListViewSelectionMode::Extended;
            std::vector<int> selectedIndexes = { 1, 2, 3 };
            int focusedIndex = 3;
            bool moveDown = true;
            ListViewHandler onReselect;
            std::vector<std::wstring> expectedItems = ItemNames({ 0, 4, 1, 2, 3, 5, 6, 7, 8, 9 });
            std::vector<int> expectedSelectedIndexes = { 2, 3, 4 };
            int expectedFocusedIndex = 4;
        };

        void RunKeyboardReorderScenario(const KeyboardReorderScenario& scenario)
        {
            TestCleanupWrapper cleanup;
            xaml_controls::ListView^ listView = nullptr;
            wfc::IVector<Platform::Object^>^ items = nullptr;
            auto isArmed = std::make_shared<bool>(false);
            ::Windows::Foundation::EventRegistrationToken selectionChangedToken = {};

            RunOnUIThread([&]()
            {
                listView = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(
                    L"<ListView Height='600' Width='200' CanDragItems='True' CanReorderItems='True' AllowDrop='True' "
                    L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' />"));
                listView->SelectionMode = scenario.selectionMode;
                if (scenario.useColorItems)
                {
                    items = ref new ColorItems(scenario.items);
                }
                else
                {
                    items = CreateItems(scenario.items);
                }
                listView->ItemsSource = items;
                TestServices::WindowHelper->WindowContent = listView;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                for (const int index : scenario.selectedIndexes)
                {
                    if (scenario.selectionMode == xaml_controls::ListViewSelectionMode::Single)
                    {
                        listView->SelectedIndex = index;
                    }
                    else
                    {
                        listView->SelectRange(ref new Microsoft::UI::Xaml::Data::ItemIndexRange(index, 1));
                    }
                }
                VERIFY_ARE_EQUAL(static_cast<unsigned int>(scenario.selectedIndexes.size()), listView->SelectedItems->Size);
                auto focusedContainer = safe_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(scenario.focusedIndex));
                VERIFY_IS_NOT_NULL(focusedContainer);
                focusedContainer->Focus(xaml::FocusState::Keyboard);
            });
            TestServices::WindowHelper->WaitForIdle();

            if (scenario.onReselect)
            {
                RunOnUIThread([&]()
                {
                    const auto handler = scenario.onReselect;
                    auto localItems = items;
                    auto localListView = listView;
                    selectionChangedToken = listView->SelectionChanged += ref new xaml_controls::SelectionChangedEventHandler(
                        [isArmed, localListView, localItems, handler](Platform::Object^, xaml_controls::SelectionChangedEventArgs^ args)
                        {
                            if (*isArmed && args->AddedItems->Size > 0)
                            {
                                *isArmed = false;
                                handler(localListView, localItems);
                            }
                        });
                    *isArmed = true;
                });
            }

            TestServices::KeyboardHelper->PressKeySequence(scenario.moveDown
                ? L"$d$_shift#$d$_alt#$d$_down#$u$_down#$u$_alt#$u$_shift"
                : L"$d$_shift#$d$_alt#$d$_up#$u$_up#$u$_alt#$u$_shift");
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                if (scenario.onReselect)
                {
                    listView->SelectionChanged -= selectionChangedToken;
                    VERIFY_IS_FALSE(*isArmed);
                }

                auto currentItems = safe_cast<::Windows::Foundation::Collections::IVector<Platform::Object^>^>(listView->ItemsSource);
                VERIFY_ARE_EQUAL(static_cast<unsigned int>(scenario.expectedItems.size()), currentItems->Size);
                for (unsigned int i = 0; i < currentItems->Size; ++i)
                {
                    VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(
                        ref new Platform::String(scenario.expectedItems[i].c_str()),
                        ItemName(currentItems->GetAt(i))));
                }

                VERIFY_ARE_EQUAL(static_cast<unsigned int>(scenario.expectedSelectedIndexes.size()), listView->SelectedItems->Size);
                for (unsigned int i = 0; i < scenario.expectedSelectedIndexes.size(); ++i)
                {
                    VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(
                        ItemName(currentItems->GetAt(scenario.expectedSelectedIndexes[i])),
                        ItemName(listView->SelectedItems->GetAt(i))));
                }

                unsigned int selectedRangesLength = 0;
                for (unsigned int i = 0; i < listView->SelectedRanges->Size; ++i)
                {
                    auto range = listView->SelectedRanges->GetAt(i);
                    selectedRangesLength += range->Length;
                    for (int index = range->FirstIndex; index <= range->LastIndex; ++index)
                    {
                        VERIFY_IS_TRUE(std::find(scenario.expectedSelectedIndexes.begin(), scenario.expectedSelectedIndexes.end(), index)
                            != scenario.expectedSelectedIndexes.end());
                    }
                }
                VERIFY_ARE_EQUAL(static_cast<unsigned int>(scenario.expectedSelectedIndexes.size()), selectedRangesLength);

                for (unsigned int i = 0; i < currentItems->Size; ++i)
                {
                    auto container = safe_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(i));
                    if (container)
                    {
                        const bool expectedSelected = std::find(scenario.expectedSelectedIndexes.begin(), scenario.expectedSelectedIndexes.end(), i)
                            != scenario.expectedSelectedIndexes.end();
                        VERIFY_ARE_EQUAL(expectedSelected, container->IsSelected);
                    }
                }

                if (scenario.expectedFocusedIndex >= 0)
                {
                    VERIFY_IS_TRUE(listView->ContainerFromIndex(scenario.expectedFocusedIndex)->Equals(
                        xaml_input::FocusManager::GetFocusedElement(listView->XamlRoot)));
                }
            });

            if (TestServices::Utilities->IsDesktop)
            {
                TestServices::WindowHelper->RestoreForegroundWindow();
            }
        }
    }

    void RangeSelectionIntegrationTests::ValidateKeyboardReorderUpKeepsSelection()
    {
        KeyboardReorderScenario scenario;
        scenario.selectedIndexes = { 2, 3, 4 };
        scenario.focusedIndex = 2;
        scenario.moveDown = false;
        scenario.expectedItems = ItemNames({ 0, 2, 3, 4, 1, 5, 6, 7, 8, 9 });
        scenario.expectedSelectedIndexes = { 1, 2, 3 };
        scenario.expectedFocusedIndex = 1;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateKeyboardReorderOfNonContiguousSelection()
    {
        KeyboardReorderScenario scenario;
        scenario.selectedIndexes = { 1, 3 };
        scenario.expectedItems = ItemNames({ 0, 2, 4, 1, 3, 5, 6, 7, 8, 9 });
        scenario.expectedSelectedIndexes = { 3, 4 };
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateKeyboardReorderInMultipleSelectionMode()
    {
        KeyboardReorderScenario scenario;
        scenario.selectionMode = xaml_controls::ListViewSelectionMode::Multiple;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateKeyboardReorderInSingleSelectionMode()
    {
        KeyboardReorderScenario scenario;
        scenario.selectionMode = xaml_controls::ListViewSelectionMode::Single;
        scenario.selectedIndexes = { 2 };
        scenario.focusedIndex = 2;
        scenario.expectedItems = ItemNames({ 0, 1, 3, 2, 4, 5, 6, 7, 8, 9 });
        scenario.expectedSelectedIndexes = { 3 };
        scenario.expectedFocusedIndex = 3;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateKeyboardReorderWithDuplicateItems()
    {
        KeyboardReorderScenario scenario;
        scenario.items[2] = L"Dup";
        scenario.items[6] = L"Dup";
        scenario.expectedItems[3] = L"Dup";
        scenario.expectedItems[6] = L"Dup";
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateKeyboardReorderWithValueTypeItems()
    {
        // Item 2 is at index 0 and 2. Each GetAt returns a new box, so only the index identifies the moved one.
        KeyboardReorderScenario scenario;
        scenario.useColorItems = true;
        scenario.items = ItemNames({ 2, 1, 2, 3, 4, 5, 6, 7, 8, 9 });
        scenario.selectedIndexes = { 2 };
        scenario.focusedIndex = 2;
        scenario.expectedItems = ItemNames({ 2, 1, 3, 2, 4, 5, 6, 7, 8, 9 });
        scenario.expectedSelectedIndexes = { 3 };
        scenario.expectedFocusedIndex = 3;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateReorderWhenReselectHandlerRemovesItemBefore()
    {
        KeyboardReorderScenario scenario;
        scenario.onReselect = [](xaml_controls::ListView^, wfc::IVector<Platform::Object^>^ items) { items->RemoveAt(0); };
        scenario.expectedItems = ItemNames({ 4, 1, 2, 3, 5, 6, 7, 8, 9 });
        scenario.expectedSelectedIndexes = { 1, 2, 3 };
        scenario.expectedFocusedIndex = 3;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateReorderWhenReselectHandlerRemovesMovedItemWithDuplicate()
    {
        // Item 2 is at index 2 and 6. The moved Item 2 is removed while Item 1 is selected again,
        // and the other, equal Item 2 must not be selected instead.
        KeyboardReorderScenario scenario;
        scenario.useColorItems = true;
        scenario.items = ItemNames({ 0, 1, 2, 3, 4, 5, 2, 7, 8, 9 });
        scenario.onReselect = [](xaml_controls::ListView^, wfc::IVector<Platform::Object^>^ items) { items->RemoveAt(3); };
        scenario.expectedItems = ItemNames({ 0, 4, 1, 3, 5, 2, 7, 8, 9 });
        scenario.expectedSelectedIndexes = { 2, 3 };
        scenario.expectedFocusedIndex = 3;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateReorderWhenReselectHandlerClearsSelection()
    {
        KeyboardReorderScenario scenario;
        scenario.onReselect = [](xaml_controls::ListView^ listView, wfc::IVector<Platform::Object^>^ items)
        {
            listView->DeselectRange(ref new Microsoft::UI::Xaml::Data::ItemIndexRange(0, items->Size));
        };
        scenario.expectedSelectedIndexes = {};
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateReorderWhenReselectHandlerReplacesItemsSource()
    {
        KeyboardReorderScenario scenario;
        scenario.expectedItems = { L"New 0", L"New 1", L"New 2" };
        const auto replacement = scenario.expectedItems;
        scenario.onReselect = [replacement](xaml_controls::ListView^ listView, wfc::IVector<Platform::Object^>^)
        {
            listView->ItemsSource = CreateItems(replacement);
        };
        scenario.expectedSelectedIndexes = {};
        scenario.expectedFocusedIndex = -1;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateReorderWhenReselectHandlerClearsItems()
    {
        KeyboardReorderScenario scenario;
        scenario.onReselect = [](xaml_controls::ListView^, wfc::IVector<Platform::Object^>^ items) { items->Clear(); };
        scenario.expectedItems = {};
        scenario.expectedSelectedIndexes = {};
        scenario.expectedFocusedIndex = -1;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateReorderWhenReselectHandlerSwitchesToSingleSelectionMode()
    {
        KeyboardReorderScenario scenario;
        scenario.onReselect = [](xaml_controls::ListView^ listView, wfc::IVector<Platform::Object^>^)
        {
            listView->SelectionMode = xaml_controls::ListViewSelectionMode::Single;
            listView->SelectedIndex = 0;
        };
        scenario.expectedSelectedIndexes = { 0 };
        scenario.expectedFocusedIndex = -1;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateReorderWhenReselectHandlerSwitchesToNoneSelectionMode()
    {
        KeyboardReorderScenario scenario;
        scenario.onReselect = [](xaml_controls::ListView^ listView, wfc::IVector<Platform::Object^>^)
        {
            listView->SelectionMode = xaml_controls::ListViewSelectionMode::None;
        };
        scenario.expectedSelectedIndexes = {};
        scenario.expectedFocusedIndex = -1;
        RunKeyboardReorderScenario(scenario);
    }

    void RangeSelectionIntegrationTests::ValidateDragReorderOfSelectionPartlyDroppedInPlace()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ListView^ listView = nullptr;
        ColorItems^ items = nullptr;
        xaml::FrameworkElement^ draggedContainer = nullptr;
        int dragOffset = 0;

        RunOnUIThread([&]()
        {
            listView = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(
                L"<ListView Height='500' Width='200' SelectionMode='Extended' CanDragItems='True' CanReorderItems='True' AllowDrop='True' "
                L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' />"));
            // The rows that stay in place are Color values, boxed again on every read. The dragged row is a string,
            // like in the other drag test.
            auto names = ItemNames({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 });
            names[5] = L"Dragged";
            items = ref new ColorItems(names);
            listView->ItemsSource = items;
            TestServices::WindowHelper->WindowContent = listView;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            listView->SelectRange(ref new Microsoft::UI::Xaml::Data::ItemIndexRange(1, 2));
            listView->SelectRange(ref new Microsoft::UI::Xaml::Data::ItemIndexRange(5, 1));
            VERIFY_ARE_EQUAL(3u, listView->SelectedItems->Size);

            // Drop the dragged row between Item 2 and Item 3, so Item 1 and Item 2 stay where they are.
            draggedContainer = safe_cast<xaml::FrameworkElement^>(listView->ContainerFromIndex(5));
            auto targetContainer = safe_cast<xaml::FrameworkElement^>(listView->ContainerFromIndex(3));
            VERIFY_IS_NOT_NULL(draggedContainer);
            VERIFY_IS_NOT_NULL(targetContainer);
            dragOffset = static_cast<int>(targetContainer->TransformToVisual(draggedContainer)->TransformPoint(::Windows::Foundation::Point(0, 0)).Y
                - draggedContainer->ActualHeight / 2);
        });

        LOG_OUTPUT(L"Dragging row 5 by %d pixels...", dragOffset);
        TestServices::InputHelper->DragFromCenter(draggedContainer, 0, dragOffset, 0.1);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const std::vector<std::wstring> expectedItems = { L"Item 0", L"Item 1", L"Item 2", L"Dragged", L"Item 3", L"Item 4", L"Item 6" };
            for (unsigned int i = 0; i < expectedItems.size(); ++i)
            {
                VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(ref new Platform::String(expectedItems[i].c_str()), ItemName(items->GetAt(i))));
            }

            // Each selected row is listed once, even though every GetAt returns a new box.
            VERIFY_ARE_EQUAL(3u, listView->SelectedItems->Size);
            for (unsigned int i = 0; i < 7; ++i)
            {
                auto container = safe_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(i));
                VERIFY_IS_NOT_NULL(container);
                VERIFY_ARE_EQUAL(i >= 1 && i <= 3, container->IsSelected);
            }
        });

        if (TestServices::Utilities->IsDesktop)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
        }
    }

} } } } } }
