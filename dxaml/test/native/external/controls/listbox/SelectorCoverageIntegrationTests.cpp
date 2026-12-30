// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SelectorCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>
#include <RuntimeEnabledFeatureOverride.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SelectorCoverage {

    // Marks every KeyDown handled before the ListView's own key processing runs while HandleFirst is set.
    private ref class PreHandlingListView sealed : public xaml_controls::ListView
    {
    public:
        property bool HandleFirst;

    protected:
        virtual void OnKeyDown(xaml_input::KeyRoutedEventArgs^ e) override
        {
            if (HandleFirst)
            {
                e->Handled = true;
            }
            xaml_controls::ListView::OnKeyDown(e);
        }
    };

    // Marks every KeyDown handled before the ListBox's own key processing runs while HandleFirst is set.
    private ref class PreHandlingListBox sealed : public xaml_controls::ListBox
    {
    public:
        property bool HandleFirst;

    protected:
        virtual void OnKeyDown(xaml_input::KeyRoutedEventArgs^ e) override
        {
            if (HandleFirst)
            {
                e->Handled = true;
            }
            xaml_controls::ListBox::OnKeyDown(e);
        }
    };

    // A ComboBoxItem that marks PointerReleased handled before the base ComboBoxItem processing runs.
    private ref class ReleaseHandlingComboBoxItem sealed : public xaml_controls::ComboBoxItem
    {
    protected:
        virtual void OnPointerReleased(xaml_input::PointerRoutedEventArgs^ e) override
        {
            e->Handled = true;
            xaml_controls::ComboBoxItem::OnPointerReleased(e);
        }
    };

    // A ListBox that uses any SelectorItem item (not only ListBoxItems) as its own container.
    private ref class SelectorItemHostListBox sealed : public xaml_controls::ListBox
    {
    protected:
        virtual bool IsItemItsOwnContainerOverride(Platform::Object^ item) override
        {
            return dynamic_cast<xaml_primitives::SelectorItem^>(item) != nullptr;
        }
    };

    // Read-only items source that owns its selection (ISelectionInfo): it records every SelectRange/DeselectRange request
    // as "select(first,length)" / "deselect(first,length)" and answers IsSelected from the ranges it was asked to select.
    private ref class RecordingSelectionSource sealed
        : public wfc::IVector<Platform::Object^>
        , public xaml_data::ISelectionInfo
    {
    internal:
        RecordingSelectionSource(unsigned int count)
            : m_items(ref new Platform::Collections::Vector<Platform::Object^>())
            , m_selected(count, false)
        {
            for (unsigned int i = 0; i < count; ++i)
            {
                m_items->Append(ref new Platform::String((L"i" + std::to_wstring(i)).c_str()));
            }
        }


        std::wstring TakeCalls()
        {
            std::wstring calls;
            calls.swap(m_calls);
            return calls;
        }

        // Forgets the selection without telling the list (the source is the owner of its selection state).
        void ForgetSelection()
        {
            std::fill(m_selected.begin(), m_selected.end(), false);
        }

    public:
        virtual void SelectRange(xaml_data::ItemIndexRange^ range)
        {
            Record(L"select", range, true);
        }

        virtual void DeselectRange(xaml_data::ItemIndexRange^ range)
        {
            Record(L"deselect", range, false);
        }

        virtual bool IsSelected(int index)
        {
            return index >= 0 && static_cast<size_t>(index) < m_selected.size() && m_selected[index];
        }

        virtual wfc::IVectorView<xaml_data::ItemIndexRange^>^ GetSelectedRanges()
        {
            auto ranges = ref new Platform::Collections::Vector<xaml_data::ItemIndexRange^>();
            for (size_t i = 0; i < m_selected.size(); )
            {
                if (!m_selected[i])
                {
                    ++i;
                    continue;
                }
                size_t end = i;
                while (end < m_selected.size() && m_selected[end])
                {
                    ++end;
                }
                ranges->Append(ref new xaml_data::ItemIndexRange(static_cast<int>(i), static_cast<unsigned int>(end - i)));
                i = end;
            }
            return ranges->GetView();
        }

        virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }
        property unsigned int Size { virtual unsigned int get() { return m_items->Size; } }
        virtual Platform::Object^ GetAt(unsigned int index) { return m_items->GetAt(index); }
        virtual wfc::IVectorView<Platform::Object^>^ GetView() { return m_items->GetView(); }
        virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return m_items->IndexOf(value, index); }
        virtual unsigned int GetMany(unsigned int startIndex, Platform::WriteOnlyArray<Platform::Object^>^ items) { return m_items->GetMany(startIndex, items); }
        virtual void SetAt(unsigned int, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void InsertAt(unsigned int, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RemoveAt(unsigned int) { throw ref new Platform::NotImplementedException(); }
        virtual void Append(Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RemoveAtEnd() { throw ref new Platform::NotImplementedException(); }
        virtual void Clear() { throw ref new Platform::NotImplementedException(); }
        virtual void ReplaceAll(const Platform::Array<Platform::Object^>^) { throw ref new Platform::NotImplementedException(); }

    private:
        void Record(const wchar_t* kind, xaml_data::ItemIndexRange^ range, bool select)
        {
            m_calls += std::wstring(kind) + L"(" + std::to_wstring(range->FirstIndex) + L"," + std::to_wstring(range->Length) + L") ";
            for (int i = range->FirstIndex; i <= range->LastIndex; ++i)
            {
                if (i >= 0 && static_cast<size_t>(i) < m_selected.size())
                {
                    m_selected[i] = select;
                }
            }
        }

        Platform::Collections::Vector<Platform::Object^>^ m_items;
        std::vector<bool> m_selected;
        std::wstring m_calls;
    };
    // Observable items source that owns its selection (ISelectionInfo), so items can be added while it is the ItemsSource.
    private ref class ObservableSelectionSource sealed
        : public wfc::IObservableVector<Platform::Object^>
        , public xaml_data::ISelectionInfo
    {
    internal:
        ObservableSelectionSource()
            : m_items(ref new Platform::Collections::Vector<Platform::Object^>())
        {
            Platform::WeakReference weakThis(this);
            m_items->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [weakThis](wfc::IObservableVector<Platform::Object^>^, wfc::IVectorChangedEventArgs^ args)
            {
                if (auto self = weakThis.Resolve<ObservableSelectionSource>())
                {
                    self->RaiseVectorChanged(args);
                }
            });
        }

    public:
        virtual event wfc::VectorChangedEventHandler<Platform::Object^>^ VectorChanged;

        virtual void SelectRange(xaml_data::ItemIndexRange^ range) { SetRange(range, true); }
        virtual void DeselectRange(xaml_data::ItemIndexRange^ range) { SetRange(range, false); }
        virtual bool IsSelected(int index) { return index >= 0 && static_cast<size_t>(index) < m_selected.size() && m_selected[index]; }

        virtual wfc::IVectorView<xaml_data::ItemIndexRange^>^ GetSelectedRanges()
        {
            auto ranges = ref new Platform::Collections::Vector<xaml_data::ItemIndexRange^>();
            for (size_t i = 0; i < m_selected.size(); ++i)
            {
                if (m_selected[i])
                {
                    ranges->Append(ref new xaml_data::ItemIndexRange(static_cast<int>(i), 1));
                }
            }
            return ranges->GetView();
        }

        virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }
        property unsigned int Size { virtual unsigned int get() { return m_items->Size; } }
        virtual Platform::Object^ GetAt(unsigned int index) { return m_items->GetAt(index); }
        virtual wfc::IVectorView<Platform::Object^>^ GetView() { return m_items->GetView(); }
        virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return m_items->IndexOf(value, index); }
        virtual unsigned int GetMany(unsigned int startIndex, Platform::WriteOnlyArray<Platform::Object^>^ items) { return m_items->GetMany(startIndex, items); }
        virtual void Append(Platform::Object^ value) { m_selected.push_back(false); m_items->Append(value); }
        virtual void SetAt(unsigned int, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void InsertAt(unsigned int, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RemoveAt(unsigned int) { throw ref new Platform::NotImplementedException(); }
        virtual void RemoveAtEnd() { throw ref new Platform::NotImplementedException(); }
        virtual void Clear() { throw ref new Platform::NotImplementedException(); }
        virtual void ReplaceAll(const Platform::Array<Platform::Object^>^) { throw ref new Platform::NotImplementedException(); }

    private:
        void RaiseVectorChanged(wfc::IVectorChangedEventArgs^ args) { VectorChanged(this, args); }

        void SetRange(xaml_data::ItemIndexRange^ range, bool select)
        {
            for (int i = range->FirstIndex; i <= range->LastIndex; ++i)
            {
                if (i >= 0 && static_cast<size_t>(i) < m_selected.size())
                {
                    m_selected[i] = select;
                }
            }
        }

        Platform::Collections::Vector<Platform::Object^>^ m_items;
        std::vector<bool> m_selected;
    };

    namespace
    {
        const std::wstring c_xmlns = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";
        const std::wstring c_horizontalScrolling = L" ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'";

        void Idle()
        {
            TestServices::WindowHelper->WaitForIdle();
        }

        // Wraps 'body' in a top-left Grid, runs 'prepare' before the content enters the tree and waits (bounded) for Loaded.
        xaml::FrameworkElement^ Load(const std::wstring& body, const std::function<void(xaml::FrameworkElement^)>& prepare = nullptr)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));
            const std::wstring markup = L"<Grid" + c_xmlns + L" HorizontalAlignment='Left' VerticalAlignment='Top' UseLayoutRounding='False'>" + body + L"</Grid>";
            xaml::FrameworkElement^ root = nullptr;
            auto loaded = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            RunOnUIThread([&]()
            {
                try
                {
                    root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
                    if (prepare)
                    {
                        prepare(root);
                    }
                    loadedRegistration.Attach(root, [loaded]() { loaded->Set(); });
                    TestServices::WindowHelper->WindowContent = root;
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                    root = nullptr;
                }
            });
            if (!root || !loaded->WaitForNoThrow(std::chrono::milliseconds(10000)))
            {
                VERIFY_FAIL(L"The test content did not load.");
                return nullptr;
            }
            Idle();
            return root;
        }

        template <typename T>
        struct Scene
        {
            xaml::FrameworkElement^ root = nullptr;
            T^ list = nullptr;
            xaml_controls::ScrollViewer^ viewer = nullptr;
        };

        // Loads content holding a selector named 'list'; 'viewer' is the first ScrollViewer in its template, which must exist
        // unless expectViewer is false.
        template <typename T>
        Scene<T> LoadList(const std::wstring& body, const std::function<void(xaml::FrameworkElement^)>& prepare = nullptr, bool expectViewer = true)
        {
            Scene<T> scene;
            scene.root = Load(body, prepare);
            if (scene.root)
            {
                RunOnUIThread([&]()
                {
                    scene.list = dynamic_cast<T^>(scene.root->FindName(L"list"));
                    if (scene.list)
                    {
                        scene.viewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(scene.list);
                    }
                });
                VERIFY_IS_NOT_NULL(scene.list);
                if (scene.list && expectViewer)
                {
                    VERIFY_IS_NOT_NULL(scene.viewer);
                }
            }
            return scene;
        }

        Platform::Collections::Vector<Platform::Object^>^ Strings(std::initializer_list<const wchar_t*> values)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (auto value : values)
            {
                items->Append(value ? ref new Platform::String(value) : nullptr);
            }
            return items;
        }

        Platform::Collections::Vector<Platform::Object^>^ Numbered(unsigned int count)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (unsigned int i = 0; i < count; ++i)
            {
                items->Append(ref new Platform::String((L"i" + std::to_wstring(i)).c_str()));
            }
            return items;
        }

        // A ListBox named 'list' holding 'count' ListBoxItems with content "i<n>".
        std::wstring ListBoxBody(const std::wstring& listAttributes, int count, const std::wstring& itemAttributes, const std::wstring& inner = L"")
        {
            std::wstring body = L"<ListBox x:Name='list' Padding='0' BorderThickness='0' " + listAttributes + L">" + inner;
            for (int i = 0; i < count; ++i)
            {
                body += L"<ListBoxItem Padding='0' Margin='0' MinHeight='0' MinWidth='0' " + itemAttributes + L" Content='i" + std::to_wstring(i) + L"'/>";
            }
            return body + L"</ListBox>";
        }

        std::wstring ItemsPanel(const wchar_t* owner, const wchar_t* panel)
        {
            return std::wstring(L"<") + owner + L".ItemsPanel><ItemsPanelTemplate>" + panel + L"</ItemsPanelTemplate></" + owner + L".ItemsPanel>";
        }

        // A ListView named 'list' whose item containers have no padding/margin/minimum size plus the given setters.
        std::wstring ListViewBody(const std::wstring& listAttributes, const std::wstring& itemSetters, const std::wstring& inner = L"")
        {
            return L"<ListView x:Name='list' Padding='0' BorderThickness='0' " + listAttributes + L">"
                L"<ListView.ItemContainerStyle><Style TargetType='ListViewItem'>" + itemSetters +
                L"<Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/><Setter Property='MinHeight' Value='0'/><Setter Property='MinWidth' Value='0'/>"
                L"</Style></ListView.ItemContainerStyle>" + inner + L"</ListView>";
        }

        std::function<void(xaml::FrameworkElement^)> SetItemsSource(Platform::Object^ items)
        {
            return [items](xaml::FrameworkElement^ root)
            {
                safe_cast<xaml_controls::ItemsControl^>(root->FindName(L"list"))->ItemsSource = items;
            };
        }

        Platform::Object^ Str(const wchar_t* text)
        {
            return ref new Platform::String(text);
        }

        void VerifyText(const wchar_t* expected, Platform::String^ actual)
        {
            const std::wstring text = actual ? actual->Data() : L"";
            LOG_OUTPUT(L"Expected '%s', actual '%s'", expected, text.c_str());
            VERIFY_IS_TRUE(text == expected);
        }

        // Must run on the UI thread. Text of a string item or of a ContentControl's string content.
        Platform::String^ ItemText(Platform::Object^ item)
        {
            if (auto control = dynamic_cast<xaml_controls::ContentControl^>(item))
            {
                item = control->Content;
            }
            auto text = dynamic_cast<Platform::String^>(item);
            return text ? text : ref new Platform::String(item ? L"?" : L"null");
        }

        // Must run on the UI thread.
        Platform::String^ Join(wfc::IVector<Platform::Object^>^ items)
        {
            std::wstring joined;
            for (unsigned int i = 0; items && i < items->Size; ++i)
            {
                joined += std::wstring(i ? L"," : L"") + ItemText(items->GetAt(i))->Data();
            }
            return ref new Platform::String(joined.c_str());
        }

        // Must run on the UI thread. '1'/'0' per realized container IsSelected, '-' for unrealized ones.
        Platform::String^ SelectionStates(xaml_controls::ItemsControl^ list)
        {
            std::wstring states;
            for (unsigned int i = 0; i < list->Items->Size; ++i)
            {
                auto container = dynamic_cast<xaml_primitives::SelectorItem^>(list->ContainerFromIndex(i));
                states += container ? (container->IsSelected ? L'1' : L'0') : L'-';
            }
            return ref new Platform::String(states.c_str());
        }

        struct SelectionLog
        {
            int count = 0;
            Platform::String^ added = L"";
            Platform::String^ removed = L"";
        };

        template <typename TRegistration>
        std::shared_ptr<SelectionLog> TrackSelection(TRegistration& registration, xaml_primitives::Selector^ selector)
        {
            auto log = std::make_shared<SelectionLog>();
            registration.Attach(selector, ref new xaml_controls::SelectionChangedEventHandler(
                [log](Platform::Object^, xaml_controls::SelectionChangedEventArgs^ e)
                {
                    log->count++;
                    log->added = Join(e->AddedItems);
                    log->removed = Join(e->RemovedItems);
                }));
            return log;
        }

        // Must run on the UI thread.
        bool IsFocused(xaml::DependencyObject^ element)
        {
            auto focused = xaml_input::FocusManager::GetFocusedElement(TestServices::WindowHelper->WindowContent->XamlRoot);
            return element && focused && ControlHelper::AreSameObject(focused, element);
        }

        void FocusByKeyboard(xaml_controls::Control^ control)
        {
            VERIFY_IS_NOT_NULL(control);
            if (control)
            {
                FocusTestHelper::EnsureFocus(control, xaml::FocusState::Keyboard, 3);
            }
            Idle();
        }

        void FocusItem(xaml_controls::ItemsControl^ list, int index)
        {
            xaml_controls::Control^ container = nullptr;
            RunOnUIThread([&]() { container = dynamic_cast<xaml_controls::Control^>(list->ContainerFromIndex(index)); });
            FocusByKeyboard(container);
        }

        // SelectedIndex is 'index' and keyboard focus is on that item's container.
        void VerifySelectedAndFocused(xaml_primitives::Selector^ list, int index)
        {
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"SelectedIndex=%d (expected %d)", list->SelectedIndex, index);
                VERIFY_ARE_EQUAL(index, list->SelectedIndex);
                VERIFY_IS_TRUE(IsFocused(list->ContainerFromIndex(index)));
            });
        }

        struct Offsets
        {
            double h = 0;
            double v = 0;
        };

        Offsets OffsetsOf(xaml_controls::ScrollViewer^ viewer)
        {
            Offsets offsets;
            RunOnUIThread([&]()
            {
                offsets.h = viewer->HorizontalOffset;
                offsets.v = viewer->VerticalOffset;
            });
            LOG_OUTPUT(L"Offsets: h=%.2f v=%.2f", offsets.h, offsets.v);
            return offsets;
        }

        bool Near(double actual, double expected)
        {
            return std::abs(actual - expected) < 0.5;
        }

        // Negative values leave that offset unchanged.
        void ScrollTo(xaml_controls::ScrollViewer^ viewer, double h, double v)
        {
            RunOnUIThread([&]()
            {
                viewer->ChangeView(h < 0 ? nullptr : ref new Platform::Box<double>(h), v < 0 ? nullptr : ref new Platform::Box<double>(v), nullptr, true /*disableAnimation*/);
            });
            Idle();
        }

        // Runs 'action' (on the calling thread) and waits, bounded, for the viewer's final ViewChanged.
        // Optionally reports how many intermediate ViewChanged events were raised.
        bool RunAndWaitForFinalView(xaml_controls::ScrollViewer^ viewer, const std::function<void()>& action, int* intermediateCount = nullptr)
        {
            auto settled = std::make_shared<Event>();
            auto intermediate = std::make_shared<int>(0);
            auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
            viewChangedRegistration.Attach(viewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [settled, intermediate](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ e)
                {
                    if (e->IsIntermediate)
                    {
                        (*intermediate)++;
                    }
                    else
                    {
                        settled->Set();
                    }
                }));
            action();
            const bool fired = settled->WaitForNoThrow(std::chrono::milliseconds(5000));
            Idle();
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Intermediate ViewChanged events: %d", *intermediate);
                if (intermediateCount)
                {
                    *intermediateCount = *intermediate;
                }
            });
            return fired;
        }

        // Must run on the UI thread. Left edge of 'element' in the viewer's coordinate space.
        double LeftIn(xaml::UIElement^ element, xaml_controls::ScrollViewer^ viewer)
        {
            return element->TransformToVisual(viewer)->TransformPoint(wf::Point(0, 0)).X;
        }

        template <typename TRegistration>
        std::shared_ptr<Event> SignalSelectionChanged(TRegistration& registration, xaml_primitives::Selector^ selector)
        {
            auto changed = std::make_shared<Event>();
            registration.Attach(selector, ref new xaml_controls::SelectionChangedEventHandler(
                [changed](Platform::Object^, xaml_controls::SelectionChangedEventArgs^) { changed->Set(); }));
            return changed;
        }

        // Holds the modifier keys (key sequence names such as L"shift") down while 'input' runs and until 'reaction' is
        // signaled (bounded wait) or, without a reaction, until idle; releases them in reverse order on every path.
        // Returns false if the reaction was not signaled.
        bool WithModifiers(std::initializer_list<const wchar_t*> modifiers, const std::function<void()>& input, const std::shared_ptr<Event>& reaction)
        {
            std::vector<std::wstring> held;
            auto release = wil::scope_exit([&held]()
            {
                for (auto it = held.rbegin(); it != held.rend(); ++it)
                {
                    try
                    {
                        TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String((L"$u$_" + *it).c_str()));
                    }
                    catch (...)
                    {
                    }
                }
            });
            if (reaction)
            {
                reaction->Reset();
            }
            for (auto modifier : modifiers)
            {
                held.push_back(modifier);
                TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String((std::wstring(L"$d$_") + modifier).c_str()));
            }
            input();
            const bool reacted = !reaction || reaction->WaitForNoThrow(std::chrono::milliseconds(5000));
            Idle();
            return reacted;
        }

        void ClickContainer(xaml_controls::ItemsControl^ list, int index)
        {
            xaml::FrameworkElement^ container = nullptr;
            RunOnUIThread([&]() { container = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(index)); });
            VERIFY_IS_NOT_NULL(container);
            TestServices::InputHelper->LeftMouseClick(container);
        }

        std::wstring StatesOf(xaml_controls::ItemsControl^ list)
        {
            std::wstring states;
            RunOnUIThread([&]() { states = SelectionStates(list)->Data(); });
            LOG_OUTPUT(L"Selection states: %s", states.c_str());
            return states;
        }

        // Items 'a'..'h' as x:String elements.
        const wchar_t c_letterItems[] = L"<x:String>a</x:String><x:String>b</x:String><x:String>c</x:String><x:String>d</x:String>"
            L"<x:String>e</x:String><x:String>f</x:String><x:String>g</x:String><x:String>h</x:String>";

        std::wstring FixedHeightListBox(const wchar_t* mode, const std::wstring& items)
        {
            return std::wstring(L"<ListBox x:Name='list' SelectionMode='") + mode + L"' Width='200' Height='400' Padding='0' BorderThickness='0'>"
                L"<ListBox.ItemContainerStyle><Style TargetType='ListBoxItem'><Setter Property='Height' Value='30'/><Setter Property='MinHeight' Value='0'/>"
                L"<Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/></Style></ListBox.ItemContainerStyle>" + items + L"</ListBox>";
        }

        // Keyboard input and focus assertions require the test window to be the foreground window.
        void EnsureForegroundWindow()
        {
            if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
            {
                TestServices::WindowHelper->RestoreForegroundWindow();
                Idle();
            }
        }
    }

    bool SelectorCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SelectorCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SelectorCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void SelectorCoverageIntegrationTests::VerifyListBoxArrowKeysScrollAcrossOrientation()
    {
        TestCleanupWrapper cleanup;

        LOG_OUTPUT(L"Vertical ListBox wider than its viewport: Right/Left scroll horizontally and keep selection and focus.");
        {
            auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(
                L"Width='200' Height='150' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto'", 5, L"Width='600' Height='30'"));
            if (!scene.viewer)
            {
                return;
            }
            RunOnUIThread([&]() { scene.list->SelectedIndex = 1; });
            FocusItem(scene.list, 1);
            const auto start = OffsetsOf(scene.viewer);

            TestServices::KeyboardHelper->Right();
            Idle();
            const auto right = OffsetsOf(scene.viewer);
            VERIFY_IS_GREATER_THAN(right.h, start.h);
            VERIFY_IS_TRUE(Near(right.v, start.v));
            VerifySelectedAndFocused(scene.list, 1);

            TestServices::KeyboardHelper->Left();
            Idle();
            const auto left = OffsetsOf(scene.viewer);
            VERIFY_IS_TRUE(Near(left.h, start.h));
            VERIFY_IS_TRUE(Near(left.v, start.v));
            VerifySelectedAndFocused(scene.list, 1);
        }

        const std::wstring horizontal = L"Width='300' Height='150' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto' ScrollViewer.VerticalScrollMode='Enabled' ScrollViewer.VerticalScrollBarVisibility='Auto'";
        // A non-virtualizing panel keeps pixel offsets and keeps partially scrolled-out containers focused.
        const std::wstring horizontalPanel = ItemsPanel(L"ListBox", L"<StackPanel Orientation='Horizontal'/>");

        LOG_OUTPUT(L"Horizontal ListBox taller than its viewport: Down/Up scroll vertically; Left on the first and Right on the last item scroll horizontally and keep the selection.");
        {
            // 5 x 100px items in a 300px viewport: ScrollableWidth is 200.
            auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(horizontal, 5, L"Width='100' Height='400'", horizontalPanel));
            if (!scene.viewer)
            {
                return;
            }
            RunOnUIThread([&]() { scene.list->SelectedIndex = 0; });
            FocusItem(scene.list, 0);
            const auto start = OffsetsOf(scene.viewer);

            TestServices::KeyboardHelper->Down();
            Idle();
            const auto down = OffsetsOf(scene.viewer);
            VERIFY_IS_GREATER_THAN(down.v, start.v);
            VERIFY_IS_TRUE(Near(down.h, start.h));
            VerifySelectedAndFocused(scene.list, 0);

            TestServices::KeyboardHelper->Up();
            Idle();
            const auto up = OffsetsOf(scene.viewer);
            VERIFY_IS_TRUE(Near(up.v, start.v));
            VerifySelectedAndFocused(scene.list, 0);

            ScrollTo(scene.viewer, 50, -1);
            TestServices::KeyboardHelper->Left();
            Idle();
            const auto left = OffsetsOf(scene.viewer);
            VERIFY_IS_TRUE(left.h < 50 && left.h >= 0);
            VERIFY_IS_TRUE(Near(left.v, start.v));
            VerifySelectedAndFocused(scene.list, 0);

            TestServices::KeyboardHelper->End();
            Idle();
            VerifySelectedAndFocused(scene.list, 4);
            ScrollTo(scene.viewer, 150, -1);

            TestServices::KeyboardHelper->Right();
            Idle();
            const auto right = OffsetsOf(scene.viewer);
            VERIFY_IS_TRUE(right.h > 150 && right.h <= 200.5);
            VERIFY_IS_TRUE(Near(right.v, start.v));
            VerifySelectedAndFocused(scene.list, 4);
        }

        LOG_OUTPUT(L"Horizontal right-to-left ListBox: Left selects the next item and Right the previous one.");
        {
            auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(horizontal + L" FlowDirection='RightToLeft'", 5, L"Width='100' Height='100'", horizontalPanel));
            if (!scene.list)
            {
                return;
            }
            RunOnUIThread([&]() { scene.list->SelectedIndex = 2; });
            FocusItem(scene.list, 2);

            TestServices::KeyboardHelper->Left();
            Idle();
            VerifySelectedAndFocused(scene.list, 3);

            TestServices::KeyboardHelper->Right();
            Idle();
            VerifySelectedAndFocused(scene.list, 2);

            TestServices::KeyboardHelper->Right();
            Idle();
            VerifySelectedAndFocused(scene.list, 1);
        }
    }

    void SelectorCoverageIntegrationTests::VerifyListBoxNavigationSkipsDisabledItems()
    {
        TestCleanupWrapper cleanup;

        auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(L"Width='200' Height='300'", 5, L"Height='30'"));
        if (!scene.list)
        {
            return;
        }
        auto setEnabled = [&](std::initializer_list<int> indexes, bool enabled)
        {
            RunOnUIThread([&]()
            {
                for (int index : indexes)
                {
                    safe_cast<xaml_controls::Control^>(scene.list->Items->GetAt(index))->IsEnabled = enabled;
                }
            });
        };
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        auto log = TrackSelection(selectionRegistration, scene.list);

        setEnabled({ 1 }, false);
        RunOnUIThread([&]() { scene.list->SelectedIndex = 0; });
        FocusItem(scene.list, 0);

        TestServices::KeyboardHelper->Down();
        Idle();
        VerifySelectedAndFocused(scene.list, 2);

        TestServices::KeyboardHelper->Up();
        Idle();
        VerifySelectedAndFocused(scene.list, 0);

        TestServices::KeyboardHelper->Down();
        Idle();
        VerifySelectedAndFocused(scene.list, 2);

        LOG_OUTPUT(L"No enabled item after the focused one: Down keeps selection and focus.");
        setEnabled({ 3, 4 }, false);
        int eventsBefore = 0;
        RunOnUIThread([&]() { eventsBefore = log->count; });
        TestServices::KeyboardHelper->Down();
        Idle();
        VerifySelectedAndFocused(scene.list, 2);

        LOG_OUTPUT(L"No enabled item before the focused one: Up keeps selection and focus.");
        setEnabled({ 0 }, false);
        TestServices::KeyboardHelper->Up();
        Idle();
        VerifySelectedAndFocused(scene.list, 2);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(eventsBefore, log->count);
            VerifyText(L"00100", SelectionStates(scene.list));
        });
    }

    void SelectorCoverageIntegrationTests::VerifyListBoxPageKeysWithoutFocusedItemOrScrollHost()
    {
        TestCleanupWrapper cleanup;
        const std::wstring stackPanel = ItemsPanel(L"ListBox", L"<StackPanel/>");

        LOG_OUTPUT(L"PageDown with the focused item scrolled out of view brings it back and moves to the last fully visible item.");
        {
            // 160px viewport over 30px items: items 0-4 are fully visible when item 0 is at the top.
            auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(L"Width='200' Height='160'", 40, L"Height='30'", stackPanel));
            if (!scene.viewer)
            {
                return;
            }
            RunOnUIThread([&]() { scene.list->SelectedIndex = 0; });
            FocusItem(scene.list, 0);
            ScrollTo(scene.viewer, -1, 600);
            VERIFY_IS_TRUE(Near(OffsetsOf(scene.viewer).v, 600));

            TestServices::KeyboardHelper->PageDown();
            Idle();
            VerifySelectedAndFocused(scene.list, 4);
            // Item 0 is scrolled back to the top, then keyboard focus brings item 4 fully into the 160px view
            // (the exact offset depends on the framework's bring-into-view padding).
            const double pageOffset = OffsetsOf(scene.viewer).v;
            LOG_OUTPUT(L"Offset after PageDown: %f", pageOffset);
            VERIFY_IS_LESS_THAN(pageOffset, 30.0);
            RunOnUIThread([&]()
            {
                auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(4));
                VERIFY_IS_NOT_NULL(container);
                if (container)
                {
                    const double top = container->TransformToVisual(scene.viewer)->TransformPoint(wf::Point(0, 0)).Y;
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(top, -0.5);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(top + 30, 160.5);
                }
            });
        }

        LOG_OUTPUT(L"PageDown from a focused container whose data item is null moves forward to the last fully visible item.");
        {
            auto items = Numbered(20);
            items->SetAt(1, nullptr);
            auto scene = LoadList<xaml_controls::ListBox>(L"<ListBox x:Name='list' Width='200' Height='160' Padding='0' BorderThickness='0'>"
                L"<ListBox.ItemContainerStyle><Style TargetType='ListBoxItem'><Setter Property='Height' Value='30'/><Setter Property='Padding' Value='0'/>"
                L"<Setter Property='Margin' Value='0'/><Setter Property='MinHeight' Value='0'/></Style></ListBox.ItemContainerStyle>" + stackPanel + L"</ListBox>",
                SetItemsSource(items));
            if (!scene.viewer)
            {
                return;
            }
            FocusItem(scene.list, 1);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
                VERIFY_IS_TRUE(IsFocused(scene.list->ContainerFromIndex(1)));
            });

            TestServices::KeyboardHelper->PageDown();
            Idle();
            VerifySelectedAndFocused(scene.list, 4);
            VERIFY_IS_LESS_THAN(OffsetsOf(scene.viewer).v, 30.0);
        }

        LOG_OUTPUT(L"Page keys while focus is on a non-item element inside the ListBox do nothing.");
        {
            auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(L"Width='200'", 20, L"Height='30'",
                L"<ListBox.Template><ControlTemplate TargetType='ListBox'><StackPanel><Button x:Name='inner' Content='b' Height='40'/>"
                L"<ScrollViewer x:Name='ScrollViewer' Height='120'><ItemsPresenter/></ScrollViewer></StackPanel></ControlTemplate></ListBox.Template>"));
            if (!scene.viewer)
            {
                return;
            }
            xaml_controls::Button^ inner = nullptr;
            RunOnUIThread([&]() { inner = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(scene.list, L"inner")); });
            FocusByKeyboard(inner);
            const double before = OffsetsOf(scene.viewer).v;

            TestServices::KeyboardHelper->PageDown();
            Idle();
            TestServices::KeyboardHelper->PageUp();
            Idle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
                VERIFY_IS_TRUE(IsFocused(inner));
                VERIFY_IS_GREATER_THAN(scene.viewer->ScrollableHeight, 0.0);
                VERIFY_IS_TRUE(Near(scene.viewer->VerticalOffset, before));
            });
        }

        LOG_OUTPUT(L"Without a ScrollViewer every item counts as on the current page.");
        {
            auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(L"Width='200'", 10, L"Height='30'",
                stackPanel + L"<ListBox.Template><ControlTemplate TargetType='ListBox'><ItemsPresenter/></ControlTemplate></ListBox.Template>"), nullptr, false);
            if (!scene.list)
            {
                return;
            }
            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(scene.viewer);
                scene.list->SelectedIndex = 0;
            });
            FocusItem(scene.list, 0);

            TestServices::KeyboardHelper->PageDown();
            Idle();
            VerifySelectedAndFocused(scene.list, 9);

            TestServices::KeyboardHelper->PageUp();
            Idle();
            VerifySelectedAndFocused(scene.list, 0);
        }

        LOG_OUTPUT(L"ScrollIntoView is ignored when the ScrollViewer content is not the ItemsPresenter.");
        {
            auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(L"Width='200' Height='150'", 40, L"Height='30'",
                stackPanel + L"<ListBox.Template><ControlTemplate TargetType='ListBox'><ScrollViewer x:Name='ScrollViewer'><Border><ItemsPresenter/></Border></ScrollViewer></ControlTemplate></ListBox.Template>"));
            if (!scene.viewer)
            {
                return;
            }
            RunOnUIThread([&]() { scene.list->ScrollIntoView(scene.list->Items->GetAt(30)); });
            Idle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_GREATER_THAN(scene.viewer->ScrollableHeight, 0.0);
                VERIFY_IS_TRUE(Near(scene.viewer->VerticalOffset, 0));
            });
        }

        LOG_OUTPUT(L"Home from a scrolled virtualizing ListBox selects and focuses the first item.");
        {
            auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(L"Width='200' Height='150'", 60, L"Height='30'"));
            if (!scene.viewer)
            {
                return;
            }
            RunOnUIThread([&]()
            {
                scene.list->SelectedIndex = 40;
                scene.list->ScrollIntoView(scene.list->Items->GetAt(40));
            });
            Idle();
            FocusItem(scene.list, 40);
            VERIFY_IS_GREATER_THAN(OffsetsOf(scene.viewer).v, 0.0);

            // Item 0 stays realized off-screen, so Selector::ScrollIntoView takes its index-0 bail-out; only selection and focus are asserted.
            TestServices::KeyboardHelper->Home();
            Idle();
            VerifySelectedAndFocused(scene.list, 0);
        }
    }

    void SelectorCoverageIntegrationTests::VerifyHandledKeyDownIsIgnoredBySelector()
    {
        TestCleanupWrapper cleanup;

        PreHandlingListView^ list = nullptr;
        auto items = Numbered(5);
        // A derived control is hosted in a Grid; it fails as direct window content.
        auto root = Load(L"", [&list, items](xaml::FrameworkElement^ grid)
        {
            list = ref new PreHandlingListView();
            list->Width = 200;
            list->Height = 300;
            list->ItemsSource = items;
            safe_cast<xaml_controls::Grid^>(grid)->Children->Append(list);
        });
        if (!root || !list)
        {
            return;
        }
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        RunOnUIThread([&]() { list->SelectedIndex = 1; });
        auto log = TrackSelection(selectionRegistration, list);
        FocusItem(list, 1);

        RunOnUIThread([&]() { list->HandleFirst = true; });
        TestServices::KeyboardHelper->Down();
        Idle();
        VerifySelectedAndFocused(list, 1);
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, log->count); });

        LOG_OUTPUT(L"Positive control: the same key without pre-handling moves the selection.");
        RunOnUIThread([&]() { list->HandleFirst = false; });
        TestServices::KeyboardHelper->Down();
        Idle();
        VerifySelectedAndFocused(list, 2);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->count);
            VerifyText(L"i2", log->added);
            VerifyText(L"i1", log->removed);
        });
    }

    void SelectorCoverageIntegrationTests::VerifySelectedItemsVectorRemoveAndReplace()
    {
        TestCleanupWrapper cleanup;

        auto scene = LoadList<xaml_controls::ListBox>(
            L"<ListBox x:Name='list' SelectionMode='Multiple' Width='200'>"
            L"<x:String>a</x:String><x:String>b</x:String><x:String>c</x:String><x:String>d</x:String><x:String>e</x:String></ListBox>");
        if (!scene.list)
        {
            return;
        }
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        auto log = TrackSelection(selectionRegistration, scene.list);

        RunOnUIThread([&]()
        {
            for (auto text : { L"a", L"c", L"d" })
            {
                scene.list->SelectedItems->Append(Str(text));
            }
            VerifyText(L"a,c,d", Join(scene.list->SelectedItems));
            VerifyText(L"10110", SelectionStates(scene.list));
            log->count = 0;

            scene.list->SelectedItems->RemoveAt(1);
        });
        Idle();
        RunOnUIThread([&]()
        {
            VerifyText(L"a,d", Join(scene.list->SelectedItems));
            VerifyText(L"10010", SelectionStates(scene.list));
            VERIFY_ARE_EQUAL(1, log->count);
            VerifyText(L"c", log->removed);
            VerifyText(L"", log->added);

            scene.list->SelectedItems->SetAt(0, Str(L"b"));
        });
        Idle();
        RunOnUIThread([&]()
        {
            // SelectedItems is rebuilt in selection order, so the replacing item is appended; assert content, not slot.
            const std::wstring selected = Join(scene.list->SelectedItems)->Data();
            LOG_OUTPUT(L"SelectedItems: %s", selected.c_str());
            VERIFY_IS_TRUE(selected == L"b,d" || selected == L"d,b");
            VerifyText(L"01010", SelectionStates(scene.list));
            VERIFY_ARE_EQUAL(2, log->count);
            VerifyText(L"a", log->removed);
            VerifyText(L"b", log->added);
        });
    }

    void SelectorCoverageIntegrationTests::VerifyItemsSourceReplaceUpdatesSelection()
    {
        TestCleanupWrapper cleanup;
        const std::wstring listMarkup = L"<ListView x:Name='list' Width='200' Height='300'/>";

        LOG_OUTPUT(L"Replacing the selected source item clears the selection; replacing another item does not.");
        {
            auto items = Strings({ L"a", L"b", L"c", L"d" });
            auto scene = LoadList<xaml_controls::ListView>(listMarkup, SetItemsSource(items));
            if (!scene.list)
            {
                return;
            }
            auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
            RunOnUIThread([&]() { scene.list->SelectedIndex = 2; });
            auto log = TrackSelection(selectionRegistration, scene.list);

            RunOnUIThread([&]() { items->SetAt(0, Str(L"y")); });
            Idle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(2, scene.list->SelectedIndex);
                VerifyText(L"c", ItemText(scene.list->SelectedItem));
                VERIFY_ARE_EQUAL(0, log->count);

                items->SetAt(2, Str(L"z"));
            });
            Idle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
                VERIFY_IS_NULL(scene.list->SelectedItem);
                VERIFY_ARE_EQUAL(0u, scene.list->SelectedItems->Size);
                VERIFY_ARE_EQUAL(1, log->count);
                VerifyText(L"c", log->removed);
                VerifyText(L"", log->added);
                VerifyText(L"y,b,z,d", Join(scene.list->Items));
            });
        }

        LOG_OUTPUT(L"Replacing a source item with an already selected container selects it.");
        {
            Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
            auto scene = LoadList<xaml_controls::ListView>(listMarkup, [&items](xaml::FrameworkElement^ root)
            {
                items = ref new Platform::Collections::Vector<Platform::Object^>();
                for (auto text : { L"a", L"b", L"c" })
                {
                    auto item = ref new xaml_controls::ListViewItem();
                    item->Content = ref new Platform::String(text);
                    items->Append(item);
                }
                safe_cast<xaml_controls::ListView^>(root->FindName(L"list"))->ItemsSource = items;
            });
            if (!scene.list || !items)
            {
                return;
            }
            auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
            RunOnUIThread([&]() { scene.list->SelectedIndex = 0; });
            auto log = TrackSelection(selectionRegistration, scene.list);
            xaml_controls::ListViewItem^ replacement = nullptr;

            RunOnUIThread([&]()
            {
                replacement = ref new xaml_controls::ListViewItem();
                replacement->Content = Str(L"n");
                replacement->IsSelected = true;
                items->SetAt(1, replacement);
            });
            Idle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, scene.list->SelectedIndex);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(scene.list->SelectedItem, replacement));
                VERIFY_IS_TRUE(replacement->IsSelected);
                VERIFY_IS_FALSE(safe_cast<xaml_controls::ListViewItem^>(items->GetAt(0))->IsSelected);
                VERIFY_IS_FALSE(safe_cast<xaml_controls::ListViewItem^>(items->GetAt(2))->IsSelected);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(log->count, 1);
                VerifyText(L"n", log->added);
                VerifyText(L"a", log->removed);
            });
        }

        LOG_OUTPUT(L"Replacing the selected source item with an already selected container moves the selection to it.");
        {
            Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
            auto scene = LoadList<xaml_controls::ListView>(listMarkup, [&items](xaml::FrameworkElement^ root)
            {
                items = ref new Platform::Collections::Vector<Platform::Object^>();
                for (auto text : { L"a", L"b", L"c" })
                {
                    auto item = ref new xaml_controls::ListViewItem();
                    item->Content = ref new Platform::String(text);
                    items->Append(item);
                }
                safe_cast<xaml_controls::ListView^>(root->FindName(L"list"))->ItemsSource = items;
            });
            if (!scene.list || !items)
            {
                return;
            }
            auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
            RunOnUIThread([&]() { scene.list->SelectedIndex = 0; });
            auto log = TrackSelection(selectionRegistration, scene.list);
            xaml_controls::ListViewItem^ replacement = nullptr;
            auto release = wil::scope_exit([&]()
            {
                try { RunOnUIThread([&]() { replacement = nullptr; items = nullptr; scene = {}; }); } catch (...) {}
            });

            RunOnUIThread([&]()
            {
                replacement = ref new xaml_controls::ListViewItem();
                replacement->Content = Str(L"m");
                replacement->IsSelected = true;
                items->SetAt(0, replacement);
            });
            Idle();

            // Results are copied back and verified on the test thread.
            int selectedIndex = -2;
            bool selectedItemIsReplacement = false;
            bool replacementSelected = false;
            unsigned int selectedCount = 0;
            bool selectedItemsHoldReplacement = false;
            Platform::String^ states = nullptr;
            int changeCount = -1;
            Platform::String^ added = nullptr;
            Platform::String^ removedItems = nullptr;
            RunOnUIThread([&]()
            {
                selectedIndex = scene.list->SelectedIndex;
                selectedItemIsReplacement = ControlHelper::AreSameObject(scene.list->SelectedItem, replacement);
                replacementSelected = replacement->IsSelected;
                selectedCount = scene.list->SelectedItems->Size;
                selectedItemsHoldReplacement = selectedCount == 1 && ControlHelper::AreSameObject(scene.list->SelectedItems->GetAt(0), replacement);
                states = SelectionStates(scene.list);
                changeCount = log->count;
                added = log->added;
                removedItems = log->removed;
            });
            LOG_OUTPUT(L"SelectionChanged count %d, last added '%s', last removed '%s'", changeCount,
                added ? added->Data() : L"(null)", removedItems ? removedItems->Data() : L"(null)");
            VERIFY_ARE_EQUAL(0, selectedIndex);
            VERIFY_IS_TRUE(selectedItemIsReplacement);
            VERIFY_IS_TRUE(replacementSelected);
            VERIFY_ARE_EQUAL(1u, selectedCount);
            VERIFY_IS_TRUE(selectedItemsHoldReplacement);
            VerifyText(L"100", states);
            VERIFY_ARE_EQUAL(1, changeCount);
            VerifyText(L"m", added);
            VerifyText(L"a", removedItems);
        }

        LOG_OUTPUT(L"Replacing a null (placeholder) item shows the new item.");
        {
            auto items = Strings({ L"a", nullptr, L"c" });
            auto scene = LoadList<xaml_controls::ListView>(listMarkup, SetItemsSource(items));
            if (!scene.list)
            {
                return;
            }
            RunOnUIThread([&]() { items->SetAt(1, Str(L"x")); });
            Idle();
            RunOnUIThread([&]()
            {
                VerifyText(L"x", ItemText(scene.list->ContainerFromIndex(1)));
                VerifyText(L"a", ItemText(scene.list->ContainerFromIndex(0)));
                VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
            });
        }
    }

    void SelectorCoverageIntegrationTests::VerifyCollectionViewSynchronizationResumesAndStops()
    {
        TestCleanupWrapper cleanup;

        xaml_data::ICollectionView^ view = nullptr;
        auto scene = LoadList<xaml_controls::ListBox>(L"<ListBox x:Name='list' SelectionMode='Multiple' Width='200' Height='300'/>",
            [&view](xaml::FrameworkElement^ root)
            {
                auto source = ref new xaml_data::CollectionViewSource();
                source->Source = Strings({ L"a", L"b", L"c", L"d", L"e" });
                view = source->View;
                safe_cast<xaml_controls::ListBox^>(root->FindName(L"list"))->ItemsSource = view;
            });
        if (!scene.list || !view)
        {
            return;
        }
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        auto log = TrackSelection(selectionRegistration, scene.list);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Multiple mode does not follow the current item.");
            VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
            view->MoveCurrentToPosition(3);
            VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
            VERIFY_ARE_EQUAL(0, log->count);

            LOG_OUTPUT(L"Switching to Single starts synchronizing with the current item.");
            scene.list->SelectionMode = xaml_controls::SelectionMode::Single;
            VERIFY_ARE_EQUAL(3, scene.list->SelectedIndex);
            VerifyText(L"d", ItemText(scene.list->SelectedItem));
            VERIFY_ARE_EQUAL(1, log->count);
            VerifyText(L"d", log->added);

            view->MoveCurrentToPosition(1);
            VERIFY_ARE_EQUAL(1, scene.list->SelectedIndex);
            scene.list->SelectedIndex = 0;
            VERIFY_ARE_EQUAL(0, view->CurrentPosition);

            LOG_OUTPUT(L"Replacing the view with a plain vector stops the synchronization.");
            scene.list->ItemsSource = Strings({ L"p", L"q", L"r" });
        });
        Idle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
            const int eventsBefore = log->count;

            view->MoveCurrentToPosition(4);
            VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
            VERIFY_ARE_EQUAL(eventsBefore, log->count);

            scene.list->SelectedIndex = 2;
            VerifyText(L"r", ItemText(scene.list->SelectedItem));
            VERIFY_ARE_EQUAL(4, view->CurrentPosition);
        });
    }

    void SelectorCoverageIntegrationTests::VerifySwitchToSingleModeTrimsMultipleSelection()
    {
        TestCleanupWrapper cleanup;

        const std::wstring strings = L"<x:String>a</x:String><x:String>b</x:String><x:String>c</x:String><x:String>d</x:String><x:String>e</x:String>";
        const std::pair<const wchar_t*, std::wstring> cases[] =
        {
            { L"ListView", L"<ListView x:Name='list' SelectionMode='Multiple' Width='200' Height='300'>" + strings + L"</ListView>" },
            { L"ListBox", L"<ListBox x:Name='list' SelectionMode='Multiple' Width='200' Height='300'>" + strings + L"</ListBox>" },
        };
        for (const auto& testCase : cases)
        {
            LOG_OUTPUT(L"%s: select b, d and e, then switch to Single.", testCase.first);
            auto scene = LoadList<xaml_primitives::Selector>(testCase.second);
            if (!scene.list)
            {
                return;
            }
            auto releaseScene = wil::scope_exit([&]()
            {
                try { RunOnUIThread([&]() { scene = {}; }); } catch (...) {}
            });

            // One "removed|added|container states" entry per SelectionChanged, the states read inside the handler.
            auto events = std::make_shared<std::vector<std::wstring>>();
            auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
            int indexBefore = -2;
            Platform::String^ statesBefore = nullptr;
            RunOnUIThread([&]()
            {
                for (const int index : { 1, 3, 4 })
                {
                    safe_cast<xaml_primitives::SelectorItem^>(scene.list->ContainerFromIndex(index))->IsSelected = true;
                }
                indexBefore = scene.list->SelectedIndex;
                statesBefore = SelectionStates(scene.list);

                selectionRegistration.Attach(scene.list, ref new xaml_controls::SelectionChangedEventHandler(
                    [events](Platform::Object^ sender, xaml_controls::SelectionChangedEventArgs^ e)
                    {
                        events->push_back(std::wstring(Join(e->RemovedItems)->Data()) + L"|" + Join(e->AddedItems)->Data() + L"|" +
                            SelectionStates(safe_cast<xaml_controls::ItemsControl^>(sender))->Data());
                    }));

                if (auto listView = dynamic_cast<xaml_controls::ListViewBase^>(scene.list))
                {
                    listView->SelectionMode = xaml_controls::ListViewSelectionMode::Single;
                }
                else
                {
                    safe_cast<xaml_controls::ListBox^>(scene.list)->SelectionMode = xaml_controls::SelectionMode::Single;
                }
            });
            Idle();

            std::vector<std::wstring> recorded;
            RunOnUIThread([&]()
            {
                selectionRegistration.Detach();
                recorded = *events;
                LOG_OUTPUT(L"After the switch: SelectedIndex %d, container states '%s'", scene.list->SelectedIndex, SelectionStates(scene.list)->Data());
            });
            for (const auto& entry : recorded)
            {
                LOG_OUTPUT(L"SelectionChanged removed|added|states: '%s'", entry.c_str());
            }

            VERIFY_ARE_EQUAL(1, indexBefore);
            VerifyText(L"01011", statesBefore);
            // Only the trimming SelectionChanged is checked. Product bug: after MakeSingleSelection keeps the item at
            // SelectedIndex, the SelectionMode change handler calls Selector::UpdateCVSynchronizationState, which sets
            // SelectedItem to null whenever the list is not synchronized with a collection view, so a second
            // SelectionChanged deselects the kept item too. Once fixed, also assert exactly one SelectionChanged and that
            // SelectedIndex stays 1 with container states "01000".
            VERIFY_IS_GREATER_THAN_OR_EQUAL(recorded.size(), static_cast<size_t>(1));
            VerifyText(L"d,e||01000", ref new Platform::String(recorded[0].c_str()));
        }
    }

    void SelectorCoverageIntegrationTests::VerifyXamlInitReplaysSelectedValueAndItem()
    {
        TestCleanupWrapper cleanup;

        auto root = Load(
            L"<StackPanel>"
            L"<ListBox x:Name='byValue' SelectedValuePath='Tag' SelectedValue='b'>"
            L"<ListBoxItem Tag='a' Content='A'/><ListBoxItem Tag='b' Content='B'/><ListBoxItem Tag='c' Content='C'/></ListBox>"
            L"<ListBox x:Name='byItem' SelectedItem='b'><x:String>a</x:String><x:String>b</x:String><x:String>c</x:String></ListBox>"
            L"<ListBox x:Name='noMatch' SelectedValuePath='Tag' SelectedValue='z'><ListBoxItem Tag='a' Content='A'/><ListBoxItem Tag='b' Content='B'/></ListBox>"
            L"</StackPanel>");
        if (!root)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            auto byValue = dynamic_cast<xaml_controls::ListBox^>(root->FindName(L"byValue"));
            auto byItem = dynamic_cast<xaml_controls::ListBox^>(root->FindName(L"byItem"));
            auto noMatch = dynamic_cast<xaml_controls::ListBox^>(root->FindName(L"noMatch"));
            VERIFY_IS_TRUE(byValue && byItem && noMatch);
            if (!byValue || !byItem || !noMatch)
            {
                return;
            }

            VERIFY_ARE_EQUAL(1, byValue->SelectedIndex);
            VerifyText(L"b", ItemText(byValue->SelectedValue));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(byValue->SelectedItem, byValue->Items->GetAt(1)));
            VerifyText(L"010", SelectionStates(byValue));

            VERIFY_ARE_EQUAL(1, byItem->SelectedIndex);
            VerifyText(L"b", ItemText(byItem->SelectedItem));
            VerifyText(L"010", SelectionStates(byItem));

            VERIFY_ARE_EQUAL(-1, noMatch->SelectedIndex);
            VERIFY_IS_NULL(noMatch->SelectedItem);
            VerifyText(L"00", SelectionStates(noMatch));

            LOG_OUTPUT(L"The value path stays active after loading.");
            byValue->SelectedValue = Str(L"c");
            VERIFY_ARE_EQUAL(2, byValue->SelectedIndex);
        });
    }

    void SelectorCoverageIntegrationTests::VerifySelectionApiRejectsInvalidRequests()
    {
        TestCleanupWrapper cleanup;

        auto scene = LoadList<xaml_controls::ListView>(
            L"<ListView x:Name='list' Width='200' Height='300'><x:String>a</x:String><x:String>b</x:String><x:String>c</x:String></ListView>");
        if (!scene.list)
        {
            return;
        }
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        auto log = TrackSelection(selectionRegistration, scene.list);

        RunOnUIThread([&]()
        {
            scene.list->SelectedIndex = 2;
            VERIFY_ARE_EQUAL(2, scene.list->SelectedIndex);
            scene.list->SelectedIndex = 1;
            const int eventsBefore = log->count;

            VERIFY_THROWS_WINRT(scene.list->SelectedIndex = 3, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(scene.list->SelectedIndex = -2, Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(scene.list->SelectAll(), Platform::Exception^);
            VERIFY_THROWS_WINRT(scene.list->SelectRange(ref new xaml_data::ItemIndexRange(0, 2)), Platform::Exception^);

            VERIFY_ARE_EQUAL(1, scene.list->SelectedIndex);
            VerifyText(L"b", Join(scene.list->SelectedItems));
            VerifyText(L"010", SelectionStates(scene.list));
            VERIFY_ARE_EQUAL(eventsBefore, log->count);

            LOG_OUTPUT(L"Positive control: the same multi-item requests succeed in Multiple mode.");
            scene.list->SelectionMode = xaml_controls::ListViewSelectionMode::Multiple;
            scene.list->SelectedItems->Clear();
            scene.list->SelectRange(ref new xaml_data::ItemIndexRange(0, 2));
            VerifyText(L"a,b", Join(scene.list->SelectedItems));
            scene.list->SelectAll();
            VERIFY_ARE_EQUAL(3u, scene.list->SelectedItems->Size);
            VerifyText(L"111", SelectionStates(scene.list));
        });
    }

    void SelectorCoverageIntegrationTests::VerifyComboBoxCtrlClickTogglesSelectedItem()
    {
        TestCleanupWrapper cleanup;

        auto root = Load(L"<ComboBox x:Name='combo' Width='200' SelectedIndex='1'>"
            L"<ComboBoxItem Content='a'/><ComboBoxItem Content='b'/><ComboBoxItem Content='c'/></ComboBox>");
        if (!root)
        {
            return;
        }
        xaml_controls::ComboBox^ combo = nullptr;
        RunOnUIThread([&]() { combo = dynamic_cast<xaml_controls::ComboBox^>(root->FindName(L"combo")); });
        VERIFY_IS_NOT_NULL(combo);
        if (!combo)
        {
            return;
        }
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownOpened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownClosed);
        openedRegistration.Attach(combo, [opened]() { opened->Set(); });
        closedRegistration.Attach(combo, [closed]() { closed->Set(); });

        // Opens the drop-down and Ctrl+clicks the item; returns false when the drop-down did not open or close.
        auto ctrlClick = [&](int index)
        {
            opened->Reset();
            closed->Reset();
            RunOnUIThread([&]() { combo->IsDropDownOpen = true; });
            if (!opened->WaitForNoThrow(std::chrono::milliseconds(5000)))
            {
                return false;
            }
            Idle();
            xaml_controls::ComboBoxItem^ item = nullptr;
            RunOnUIThread([&]() { item = safe_cast<xaml_controls::ComboBoxItem^>(combo->Items->GetAt(index)); });
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#");
            {
                auto releaseCtrl = wil::scope_exit([]()
                {
                    try
                    {
                        TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl#");
                    }
                    catch (...)
                    {
                    }
                });
                TestServices::InputHelper->LeftMouseClick(item);
                Idle();
            }
            const bool didClose = closed->WaitForNoThrow(std::chrono::milliseconds(5000));
            Idle();
            return didClose;
        };

        LOG_OUTPUT(L"Ctrl+click on the selected item deselects it.");
        VERIFY_IS_TRUE(ctrlClick(1));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(-1, combo->SelectedIndex);
            VERIFY_IS_NULL(combo->SelectedItem);
            VERIFY_IS_FALSE(combo->IsDropDownOpen);
            VerifyText(L"000", SelectionStates(combo));
        });

        LOG_OUTPUT(L"Ctrl+click on an unselected item selects it.");
        VERIFY_IS_TRUE(ctrlClick(2));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, combo->SelectedIndex);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(combo->SelectedItem, combo->Items->GetAt(2)));
            VERIFY_IS_FALSE(combo->IsDropDownOpen);
            VerifyText(L"001", SelectionStates(combo));
        });
    }

    void SelectorCoverageIntegrationTests::VerifyGetIsSelectionActive()
    {
        TestCleanupWrapper cleanup;

        // IsSelectionActive follows focus on the selector itself; an empty focusable list keeps focus instead of forwarding it to an item.
        auto root = Load(L"<StackPanel><Button x:Name='button' Content='b'/><ListView x:Name='list' IsTabStop='True' Width='200' Height='200'/></StackPanel>");
        if (!root)
        {
            return;
        }
        xaml_controls::Button^ button = nullptr;
        xaml_controls::ListView^ list = nullptr;
        RunOnUIThread([&]()
        {
            button = dynamic_cast<xaml_controls::Button^>(root->FindName(L"button"));
            list = dynamic_cast<xaml_controls::ListView^>(root->FindName(L"list"));
        });
        if (!button || !list)
        {
            VERIFY_FAIL(L"Missing test elements.");
            return;
        }
        auto isActive = [&]()
        {
            bool active = false;
            RunOnUIThread([&]() { active = xaml_primitives::Selector::GetIsSelectionActive(list); });
            return active;
        };

        FocusByKeyboard(button);
        VERIFY_IS_FALSE(isActive());

        FocusByKeyboard(list);
        RunOnUIThread([&]() { VERIFY_IS_TRUE(IsFocused(list)); });
        VERIFY_IS_TRUE(isActive());

        FocusByKeyboard(button);
        VERIFY_IS_FALSE(isActive());

        RunOnUIThread([&]()
        {
            VERIFY_THROWS_WINRT(xaml_primitives::Selector::GetIsSelectionActive(nullptr), Platform::Exception^);
        });
    }

    void SelectorCoverageIntegrationTests::VerifyListViewHeaderPageKeysScrollViewport()
    {
        TestCleanupWrapper cleanup;

        LOG_OUTPUT(L"Vertical ListView: page keys from the focused header scroll by one viewport.");
        {
            auto scene = LoadList<xaml_controls::ListView>(ListViewBody(L"Width='300' Height='300'", L"<Setter Property='Height' Value='40'/>",
                L"<ListView.Header><Button x:Name='hdr' Content='header' Height='40'/></ListView.Header>"), SetItemsSource(Numbered(100)));
            if (!scene.viewer)
            {
                return;
            }
            xaml_controls::Button^ header = nullptr;
            double viewport = 0;
            RunOnUIThread([&]()
            {
                header = dynamic_cast<xaml_controls::Button^>(scene.root->FindName(L"hdr"));
                viewport = scene.viewer->ViewportHeight;
            });
            FocusByKeyboard(header);
            auto pressAndCheck = [&](const wchar_t* name, const std::function<void()>& press)
            {
                LOG_OUTPUT(L"Pressing %s", name);
                press();
                Idle();
                const auto offsets = OffsetsOf(scene.viewer);
                RunOnUIThread([&]()
                {
                    VERIFY_IS_TRUE(IsFocused(header));
                    VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
                    VERIFY_IS_TRUE(Near(offsets.h, 0));
                });
                return offsets.v;
            };

            VERIFY_IS_TRUE(Near(OffsetsOf(scene.viewer).v, 0));
            const double first = pressAndCheck(L"PageDown", []() { TestServices::KeyboardHelper->PageDown(); });
            VERIFY_IS_TRUE(first > 0 && first <= viewport + 0.5);
            const double second = pressAndCheck(L"PageDown", []() { TestServices::KeyboardHelper->PageDown(); });
            VERIFY_IS_TRUE(second > first && second <= first + viewport + 0.5);
            const double back = pressAndCheck(L"PageUp", []() { TestServices::KeyboardHelper->PageUp(); });
            VERIFY_IS_TRUE(Near(back, first));
            const double end = pressAndCheck(L"End", []() { TestServices::KeyboardHelper->End(); });
            double scrollable = 0;
            RunOnUIThread([&]() { scrollable = scene.viewer->ScrollableHeight; });
            VERIFY_IS_TRUE(end > second && Near(end, scrollable));
            const double home = pressAndCheck(L"Home", []() { TestServices::KeyboardHelper->Home(); });
            VERIFY_IS_TRUE(Near(home, 0));
        }

        LOG_OUTPUT(L"Horizontal right-to-left ListView: PageDown and PageUp from the header move by up to one viewport in opposite directions.");
        {
            auto scene = LoadList<xaml_controls::ListView>(ListViewBody(L"Width='300' Height='150' FlowDirection='RightToLeft'" + c_horizontalScrolling,
                L"<Setter Property='Width' Value='100'/>",
                L"<ListView.Header><Button x:Name='hdr' Content='h' Width='60'/></ListView.Header>" + ItemsPanel(L"ListView", L"<ItemsStackPanel Orientation='Horizontal'/>")),
                SetItemsSource(Numbered(50)));
            if (!scene.viewer)
            {
                return;
            }
            xaml_controls::Button^ header = nullptr;
            double viewport = 0;
            RunOnUIThread([&]()
            {
                header = dynamic_cast<xaml_controls::Button^>(scene.root->FindName(L"hdr"));
                viewport = scene.viewer->ViewportWidth;
            });
            FocusByKeyboard(header);
            ScrollTo(scene.viewer, 1000, -1);
            const auto start = OffsetsOf(scene.viewer);
            VERIFY_IS_TRUE(Near(start.h, 1000));

            TestServices::KeyboardHelper->PageDown();
            Idle();
            const auto down = OffsetsOf(scene.viewer);
            const double moved = down.h - start.h;
            VERIFY_IS_TRUE(std::abs(moved) > 0.5 && std::abs(moved) <= viewport + 0.5);

            TestServices::KeyboardHelper->PageUp();
            Idle();
            const auto up = OffsetsOf(scene.viewer);
            VERIFY_IS_TRUE(Near(up.h, start.h));
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(IsFocused(header));
                VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
                VERIFY_IS_TRUE(Near(scene.viewer->VerticalOffset, 0));
            });
        }
    }

    void SelectorCoverageIntegrationTests::VerifyHorizontalScrollIntoViewAlignment()
    {
        TestCleanupWrapper cleanup;

        // 350px viewport over 100px containers in a non-virtualizing horizontal StackPanel.
        auto items = Numbered(30);
        auto scene = LoadList<xaml_controls::ListView>(ListViewBody(L"Width='350' Height='120'" + c_horizontalScrolling,
            L"<Setter Property='Width' Value='100'/><Setter Property='Height' Value='80'/>", ItemsPanel(L"ListView", L"<StackPanel Orientation='Horizontal'/>")),
            SetItemsSource(items));
        if (!scene.viewer)
        {
            return;
        }
        // Scrolls item 'index' into view and returns its left edge in viewport coordinates.
        auto scrollTo = [&](int index, xaml_controls::ScrollIntoViewAlignment alignment)
        {
            RunOnUIThread([&]() { scene.list->ScrollIntoView(items->GetAt(index), alignment); });
            Idle();
            double left = -1;
            RunOnUIThread([&]()
            {
                auto container = dynamic_cast<xaml::UIElement^>(scene.list->ContainerFromIndex(index));
                VERIFY_IS_NOT_NULL(container);
                left = container ? LeftIn(container, scene.viewer) : -1;
            });
            LOG_OUTPUT(L"Item %d left edge: %.2f", index, left);
            return left;
        };
        double viewport = 0;
        double scrollable = 0;
        RunOnUIThread([&]()
        {
            viewport = scene.viewer->ViewportWidth;
            scrollable = scene.viewer->ScrollableWidth;
        });

        VERIFY_IS_TRUE(Near(scrollTo(12, xaml_controls::ScrollIntoViewAlignment::Leading), 0));
        const auto leading = OffsetsOf(scene.viewer);
        VERIFY_IS_GREATER_THAN(leading.h, 0.0);

        LOG_OUTPUT(L"Default alignment leaves a fully visible item where it is.");
        VERIFY_IS_TRUE(Near(scrollTo(12, xaml_controls::ScrollIntoViewAlignment::Default), 0));
        VERIFY_IS_TRUE(Near(OffsetsOf(scene.viewer).h, leading.h));

        LOG_OUTPUT(L"Default alignment of an item past the trailing edge aligns its right edge with the viewport.");
        VERIFY_IS_TRUE(Near(scrollTo(25, xaml_controls::ScrollIntoViewAlignment::Default) + 100, viewport));
        const auto trailing = OffsetsOf(scene.viewer);
        VERIFY_IS_GREATER_THAN(trailing.h, leading.h);

        LOG_OUTPUT(L"Default alignment of an item before the leading edge aligns its left edge.");
        VERIFY_IS_TRUE(Near(scrollTo(3, xaml_controls::ScrollIntoViewAlignment::Default), 0));
        VERIFY_IS_LESS_THAN(OffsetsOf(scene.viewer).h, trailing.h);

        LOG_OUTPUT(L"Leading alignment of the last item is clamped to the end of the extent.");
        VERIFY_IS_TRUE(Near(scrollTo(29, xaml_controls::ScrollIntoViewAlignment::Leading) + 100, viewport));
        VERIFY_IS_TRUE(Near(OffsetsOf(scene.viewer).h, scrollable));
        VERIFY_IS_TRUE(Near(OffsetsOf(scene.viewer).v, 0));
    }

    void SelectorCoverageIntegrationTests::VerifyHorizontalHeaderKeyboardAnimatedBringIntoView()
    {
        TestCleanupWrapper cleanup;

        auto items = Numbered(40);
        auto scene = LoadList<xaml_controls::ListView>(ListViewBody(L"Width='300' Height='120'" + c_horizontalScrolling, L"<Setter Property='Width' Value='100'/>",
            L"<ListView.Header><Button x:Name='hdr' Content='h' Width='150'/></ListView.Header><ListView.Footer><Button Content='f' Width='150'/></ListView.Footer>" +
            ItemsPanel(L"ListView", L"<ItemsStackPanel Orientation='Horizontal'/>")),
            SetItemsSource(items));
        if (!scene.viewer)
        {
            return;
        }
        xaml_controls::Button^ header = nullptr;
        RunOnUIThread([&]() { header = dynamic_cast<xaml_controls::Button^>(scene.root->FindName(L"hdr")); });
        VERIFY_IS_NOT_NULL(header);
        if (!header)
        {
            return;
        }

        auto animatedScrollIntoView = [&](bool footer)
        {
            return RunAndWaitForFinalView(scene.viewer, [&]()
            {
                RunOnUIThread([&]()
                {
                    auto privateList = dynamic_cast<xaml_controls::IListViewBasePrivate^>(scene.list);
                    VERIFY_IS_NOT_NULL(privateList);
                    if (privateList)
                    {
                        privateList->ScrollIntoViewWithOptionalAnimation(footer ? scene.list->Footer : scene.list->Header,
                            xaml_controls::ScrollIntoViewAlignment::Default, false /*disableAnimation*/);
                    }
                });
            });
        };

        LOG_OUTPUT(L"Animated ScrollIntoView of the header brings its leading edge to the viewport edge.");
        ScrollTo(scene.viewer, 2000, -1);
        const auto start = OffsetsOf(scene.viewer);
        VERIFY_IS_TRUE(Near(start.h, 2000));
        VERIFY_IS_TRUE(animatedScrollIntoView(false));
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(Near(LeftIn(header, scene.viewer), 0));
            VERIFY_IS_LESS_THAN(scene.viewer->HorizontalOffset, start.h);
            VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
        });

        LOG_OUTPUT(L"Animated ScrollIntoView of the footer, the last element of the extent, scrolls to the end with the footer fully visible.");
        VERIFY_IS_TRUE(Near(OffsetsOf(scene.viewer).h, 0));
        VERIFY_IS_TRUE(animatedScrollIntoView(true));
        RunOnUIThread([&]()
        {
            auto footer = safe_cast<xaml::FrameworkElement^>(scene.list->Footer);
            const double left = LeftIn(footer, scene.viewer);
            LOG_OUTPUT(L"Footer left=%.2f width=%.2f viewport=%.2f offset=%.2f scrollable=%.2f", left, footer->ActualWidth, scene.viewer->ViewportWidth,
                scene.viewer->HorizontalOffset, scene.viewer->ScrollableWidth);
            VERIFY_IS_GREATER_THAN(scene.viewer->ScrollableWidth, 0.0);
            VERIFY_IS_TRUE(Near(scene.viewer->HorizontalOffset, scene.viewer->ScrollableWidth));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(left, -0.5);
            VERIFY_IS_LESS_THAN_OR_EQUAL(left + footer->ActualWidth, scene.viewer->ViewportWidth + 0.5);
            VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
        });

#ifdef DBG
        LOG_OUTPUT(L"Left on the first item scrolls toward the header and keeps focus: in one step by default, animated with animated keyboard scrolling.");
        // Returns the number of intermediate ViewChanged events raised by the scroll.
        auto leftFromFirstItem = [&]()
        {
            RunOnUIThread([&]() { scene.list->ScrollIntoView(items->GetAt(0), xaml_controls::ScrollIntoViewAlignment::Leading); });
            Idle();
            FocusItem(scene.list, 0);
            const auto beforeKey = OffsetsOf(scene.viewer);
            VERIFY_IS_GREATER_THAN(beforeKey.h, 0.0);

            int intermediate = -1;
            VERIFY_IS_TRUE(RunAndWaitForFinalView(scene.viewer, []() { TestServices::KeyboardHelper->Left(); }, &intermediate));
            const auto afterKey = OffsetsOf(scene.viewer);
            VERIFY_IS_LESS_THAN(afterKey.h, beforeKey.h);
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(IsFocused(scene.list->ContainerFromIndex(0)));
                VERIFY_ARE_EQUAL(-1, scene.list->SelectedIndex);
            });
            return intermediate;
        };
        VERIFY_ARE_EQUAL(0, leftFromFirstItem());

        RuntimeEnabledFeatureOverride animatedScrolling(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableAnimatedListViewBaseScrolling, true);
        VERIFY_IS_GREATER_THAN(leftFromFirstItem(), 0);
#endif
    }

    void SelectorCoverageIntegrationTests::VerifySelectionInfoSourceReceivesRangeRequests()
    {
        TestCleanupWrapper cleanup;
        RecordingSelectionSource^ source = nullptr;
        RunOnUIThread([&]() { source = ref new RecordingSelectionSource(10); });
        auto releaseSource = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { source = nullptr; }); } catch (...) {}
        });
        auto scene = LoadList<xaml_controls::ListView>(
            ListViewBody(L"SelectionMode='Multiple' Width='200' Height='400'", L"<Setter Property='Height' Value='30'/>"),
            SetItemsSource(source));
        if (!scene.list)
        {
            return;
        }
        auto list = scene.list;
        auto takeCalls = [&]()
        {
            std::wstring calls;
            RunOnUIThread([&]() { calls = source->TakeCalls(); });
            LOG_OUTPUT(L"Source calls: '%s'", calls.c_str());
            return calls;
        };
        takeCalls();

        // SelectAll and SelectRange are forwarded to the source as one range each.
        RunOnUIThread([&]() { list->SelectAll(); });
        Idle();
        VERIFY_ARE_EQUAL(std::wstring(L"select(0,10) "), takeCalls());
        RunOnUIThread([&]()
        {
            // The selected ranges are the source's own.
            auto ranges = list->SelectedRanges;
            VERIFY_IS_NOT_NULL(ranges);
            VERIFY_ARE_EQUAL(1u, ranges ? ranges->Size : 0u);
            if (ranges && ranges->Size == 1)
            {
                VERIFY_ARE_EQUAL(0, ranges->GetAt(0)->FirstIndex);
                VERIFY_ARE_EQUAL(10u, ranges->GetAt(0)->Length);
            }
            source->ForgetSelection();
            list->SelectRange(ref new xaml_data::ItemIndexRange(2, 3));
        });
        Idle();
        VERIFY_ARE_EQUAL(std::wstring(L"select(2,3) "), takeCalls());

        // Clicking an item selects it through the source; a Shift+click extends from that anchor while the source reports
        // the anchor as selected and shrinks from it (deselects the range) once the source no longer reports it as selected.
        RunOnUIThread([&]() { source->ForgetSelection(); });
        auto click = [&](int index, bool shift)
        {
            xaml::FrameworkElement^ container = nullptr;
            RunOnUIThread([&]() { container = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(index)); });
            VERIFY_IS_NOT_NULL(container);
            if (!container)
            {
                return;
            }
            if (shift)
            {
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_shift#");
            }
            auto releaseShift = wil::scope_exit([shift]()
            {
                if (shift)
                {
                    try { TestServices::KeyboardHelper->PressKeySequence(L"$u$_shift#"); } catch (...) {}
                }
            });
            TestServices::InputHelper->LeftMouseClick(container);
            Idle();
        };
        click(1, false);
        VERIFY_ARE_EQUAL(std::wstring(L"select(1,1) "), takeCalls());
        click(4, true);
        VERIFY_ARE_EQUAL(std::wstring(L"select(1,4) "), takeCalls());
        RunOnUIThread([&]() { source->ForgetSelection(); });
        click(6, true);
        VERIFY_ARE_EQUAL(std::wstring(L"deselect(1,6) "), takeCalls());
    }

    void SelectorCoverageIntegrationTests::VerifyListBoxNavigationSkipsDisabledContainersOfDataItems()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList<xaml_controls::ListBox>(
            L"<ListBox x:Name='list' Width='200' Height='300' Padding='0' BorderThickness='0'>"
            L"<ListBox.ItemContainerStyle><Style TargetType='ListBoxItem'><Setter Property='Height' Value='30'/><Setter Property='Padding' Value='0'/>"
            L"<Setter Property='Margin' Value='0'/><Setter Property='MinHeight' Value='0'/></Style></ListBox.ItemContainerStyle></ListBox>",
            SetItemsSource(Numbered(5)));
        if (!scene.list)
        {
            return;
        }
        // The data items are strings (always focusable), so only the disabled container makes item 1 unselectable.
        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml_controls::Control^>(scene.list->ContainerFromIndex(1));
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                container->IsEnabled = false;
            }
            scene.list->SelectedIndex = 0;
        });
        FocusItem(scene.list, 0);

        TestServices::KeyboardHelper->Down();
        Idle();
        VerifySelectedAndFocused(scene.list, 2);

        TestServices::KeyboardHelper->Up();
        Idle();
        VerifySelectedAndFocused(scene.list, 0);
        RunOnUIThread([&]() { VerifyText(L"10000", SelectionStates(scene.list)); });
    }

    void SelectorCoverageIntegrationTests::VerifyHorizontalVirtualizingListBoxHomeKey()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(L"Width='150' Height='80'" + c_horizontalScrolling, 60, L"Width='30'",
            ItemsPanel(L"ListBox", L"<VirtualizingStackPanel Orientation='Horizontal'/>")));
        if (!scene.viewer)
        {
            return;
        }
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::VirtualizingStackPanel^>(scene.list->ItemsPanelRoot));
            scene.list->SelectedIndex = 40;
            scene.list->ScrollIntoView(scene.list->Items->GetAt(40));
        });
        Idle();
        FocusItem(scene.list, 40);
        VERIFY_IS_GREATER_THAN(OffsetsOf(scene.viewer).h, 0.0);

        // Like the vertical case, only selection and focus are asserted (the item may stay off-screen).
        TestServices::KeyboardHelper->Home();
        Idle();
        VerifySelectedAndFocused(scene.list, 0);

        TestServices::KeyboardHelper->End();
        Idle();
        VerifySelectedAndFocused(scene.list, 59);
    }

    void SelectorCoverageIntegrationTests::VerifyPageDownWithScrollViewerTemplateWithoutPresenter()
    {
        TestCleanupWrapper cleanup;
        // The ScrollViewer template has no ScrollContentPresenter, so the ScrollViewer itself bounds the current page:
        // the 150px viewer fully shows items 0-4 of the 30px items.
        auto scene = LoadList<xaml_controls::ListBox>(ListBoxBody(L"Width='200'", 20, L"Height='30'",
            ItemsPanel(L"ListBox", L"<StackPanel/>") +
            L"<ListBox.Template><ControlTemplate TargetType='ListBox'><ScrollViewer x:Name='ScrollViewer' Height='150'>"
            L"<ScrollViewer.Template><ControlTemplate TargetType='ScrollViewer'><ContentPresenter Content='{TemplateBinding Content}'/></ControlTemplate></ScrollViewer.Template>"
            L"<ItemsPresenter/></ScrollViewer></ControlTemplate></ListBox.Template>"));
        if (!scene.viewer)
        {
            return;
        }
        RunOnUIThread([&]() { scene.list->SelectedIndex = 0; });
        FocusItem(scene.list, 0);

        TestServices::KeyboardHelper->PageDown();
        Idle();
        VerifySelectedAndFocused(scene.list, 4);

        TestServices::KeyboardHelper->PageUp();
        Idle();
        VerifySelectedAndFocused(scene.list, 0);
    }

    void SelectorCoverageIntegrationTests::VerifyNullItemContainersShowDataPlaceholderState()
    {
        TestCleanupWrapper cleanup;
        // Must run on the UI thread. Current state of the container's DataVirtualizationStates group.
        auto dataState = [](xaml_controls::ItemsControl^ list, int index)
        {
            auto container = dynamic_cast<xaml_controls::Control^>(list->ContainerFromIndex(index));
            if (!container || xaml_media::VisualTreeHelper::GetChildrenCount(container) == 0)
            {
                return std::wstring(L"<no container>");
            }
            auto root = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(container, 0));
            if (root)
            {
                for (auto group : xaml::VisualStateManager::GetVisualStateGroups(root))
                {
                    if (group->Name == L"DataVirtualizationStates")
                    {
                        return group->CurrentState ? std::wstring(group->CurrentState->Name->Data()) : std::wstring(L"<no state>");
                    }
                }
            }
            return std::wstring(L"<no group>");
        };

        // A null data item is a data-virtualization placeholder: its container shows DataPlaceholder, every other one DataAvailable.
        for (const wchar_t* panel : { L"<StackPanel/>", L"<ItemsStackPanel/>" })
        {
            LOG_OUTPUT(L"Items panel %s.", panel);
            auto items = Numbered(5);
            auto scene = LoadList<xaml_controls::ListView>(
                L"<ListView x:Name='list' Width='200' Height='300' Padding='0' BorderThickness='0'>"
                L"<ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='Height' Value='30'/><Setter Property='MinHeight' Value='0'/>"
                L"<Setter Property='Template'><Setter.Value><ControlTemplate TargetType='ListViewItem'><Grid>"
                L"<VisualStateManager.VisualStateGroups><VisualStateGroup x:Name='DataVirtualizationStates'>"
                L"<VisualState x:Name='DataAvailable'/><VisualState x:Name='DataPlaceholder'/></VisualStateGroup></VisualStateManager.VisualStateGroups>"
                L"<ContentPresenter/></Grid></ControlTemplate></Setter.Value></Setter></Style></ListView.ItemContainerStyle>"
                + ItemsPanel(L"ListView", panel) + L"</ListView>",
                SetItemsSource(items));
            if (!scene.list)
            {
                return;
            }
            auto verifyStates = [&](const wchar_t* expected)
            {
                RunOnUIThread([&]()
                {
                    std::wstring actual;
                    for (int i = 0; i < static_cast<int>(scene.list->Items->Size); ++i)
                    {
                        const auto state = dataState(scene.list, i);
                        actual += state == L"DataPlaceholder" ? L'P' : (state == L"DataAvailable" ? L'A' : L'?');
                        if (state != L"DataPlaceholder" && state != L"DataAvailable")
                        {
                            LOG_OUTPUT(L"Container %d: '%s'", i, state.c_str());
                        }
                    }
                    LOG_OUTPUT(L"Data states: %s (expected %s)", actual.c_str(), expected);
                    VERIFY_ARE_EQUAL(std::wstring(expected), actual);
                });
            };
            verifyStates(L"AAAAA");

            RunOnUIThread([&]() { items->SetAt(1, nullptr); });
            Idle();
            verifyStates(L"APAAA");

            RunOnUIThread([&]() { items->SetAt(1, Str(L"back")); });
            Idle();
            verifyStates(L"AAAAA");

            RunOnUIThread([&]() { items->InsertAt(3, nullptr); });
            Idle();
            verifyStates(L"AAAPAA");
        }
    }

    void SelectorCoverageIntegrationTests::VerifySelectAllInListBox()
    {
        TestCleanupWrapper cleanup;
        auto scene = LoadList<xaml_controls::ListBox>(L"<ListBox x:Name='list' Width='200' Height='300'>"
            L"<x:String>a</x:String><x:String>b</x:String><x:String>c</x:String><x:String>d</x:String></ListBox>");
        if (!scene.list)
        {
            return;
        }
        auto list = scene.list;
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        auto log = TrackSelection(selectionRegistration, list);

        struct Result
        {
            int hr = S_OK;
            int events = 0;
            int selectedIndex = -2;
            std::wstring states;
            std::wstring added;
            std::wstring removed;
        };
        // Runs 'action' on the UI thread after resetting the event log; catches the expected failure inside the callback.
        auto run = [&](const std::function<void()>& action)
        {
            Result result;
            RunOnUIThread([&]()
            {
                log->count = 0;
                log->added = L"";
                log->removed = L"";
                try
                {
                    action();
                }
                catch (Platform::Exception^ e)
                {
                    result.hr = e->HResult;
                }
                result.events = log->count;
                result.selectedIndex = list->SelectedIndex;
                result.states = SelectionStates(list)->Data();
                result.added = log->added->Data();
                result.removed = log->removed->Data();
            });
            LOG_OUTPUT(L"hr=0x%08x events=%d SelectedIndex=%d states=%s added='%s' removed='%s'",
                result.hr, result.events, result.selectedIndex, result.states.c_str(), result.added.c_str(), result.removed.c_str());
            return result;
        };

        LOG_OUTPUT(L"Single mode: SelectAll fails with E_NOT_SUPPORTED and keeps the selection.");
        RunOnUIThread([&]() { list->SelectedIndex = 1; });
        auto result = run([&]() { list->SelectAll(); });
        VERIFY_ARE_EQUAL(static_cast<int>(0x80131515), result.hr); // E_NOT_SUPPORTED (xcperror.h)
        VERIFY_ARE_EQUAL(0, result.events);
        VERIFY_ARE_EQUAL(1, result.selectedIndex);
        VERIFY_ARE_EQUAL(std::wstring(L"0100"), result.states);

        for (auto mode : { xaml_controls::SelectionMode::Multiple, xaml_controls::SelectionMode::Extended })
        {
            LOG_OUTPUT(L"SelectionMode %d: SelectAll from an empty selection adds every item in one SelectionChanged.", static_cast<int>(mode));
            RunOnUIThread([&]()
            {
                list->SelectionMode = mode;
                list->SelectedItems->Clear();
            });
            result = run([&]() { list->SelectAll(); });
            VERIFY_ARE_EQUAL(0, result.hr);
            VERIFY_ARE_EQUAL(1, result.events);
            VERIFY_ARE_EQUAL(std::wstring(L"a,b,c,d"), result.added);
            VERIFY_ARE_EQUAL(std::wstring(L""), result.removed);
            VERIFY_ARE_EQUAL(0, result.selectedIndex);
            VERIFY_ARE_EQUAL(std::wstring(L"1111"), result.states);
        }

        // Product bug: ListBox::OnSelectionModeChanged calls MakeSingleSelection(SelectedIndex) when the mode becomes
        // Single, which is meant to keep only the item at SelectedIndex selected, but a second SelectionChanged then also
        // removes that item, so SelectedIndex ends at -1 even when a single item was selected. Once fixed, add: switching a
        // Multiple ListBox with a and c selected to Single leaves SelectedIndex 0, states "1000" and one SelectionChanged
        // whose RemovedItems is "c".
    }

    void SelectorCoverageIntegrationTests::VerifySelectionAnchorFollowsItemsChangesInListBox()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scene = LoadList<xaml_controls::ListBox>(FixedHeightListBox(L"Extended", c_letterItems));
        if (!scene.list)
        {
            return;
        }
        auto list = scene.list;
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        auto changed = SignalSelectionChanged(selectionRegistration, list);
        auto click = [&](int index)
        {
            VERIFY_IS_TRUE(WithModifiers({}, [&]() { ClickContainer(list, index); }, changed));
        };
        auto shiftKey = [&](bool down)
        {
            VERIFY_IS_TRUE(WithModifiers({ L"shift" }, [down]()
            {
                if (down)
                {
                    TestServices::KeyboardHelper->Down();
                }
                else
                {
                    TestServices::KeyboardHelper->Up();
                }
            }, changed));
        };
        auto mutate = [&](const std::function<void(wfc::IVector<Platform::Object^>^)>& change)
        {
            RunOnUIThread([&]() { change(list->Items); });
            Idle();
        };

        LOG_OUTPUT(L"An insertion before the anchor moves the anchor with its item: Shift+Down selects c..d.");
        click(2);
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->InsertAt(0, Str(L"z")); });
        VERIFY_ARE_EQUAL(std::wstring(L"000100000"), StatesOf(list));
        shiftKey(true);
        VERIFY_ARE_EQUAL(std::wstring(L"000110000"), StatesOf(list));

        LOG_OUTPUT(L"A removal before the anchor moves the anchor with its item: Shift+Down selects c..e.");
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->RemoveAt(0); });
        VERIFY_ARE_EQUAL(std::wstring(L"00110000"), StatesOf(list));
        shiftKey(true);
        VERIFY_ARE_EQUAL(std::wstring(L"00111000"), StatesOf(list));

        LOG_OUTPUT(L"Shift+Up above the anchor selects from the focused item down to the anchor.");
        click(4);
        VERIFY_ARE_EQUAL(std::wstring(L"00001000"), StatesOf(list));
        shiftKey(false);
        VERIFY_ARE_EQUAL(std::wstring(L"00011000"), StatesOf(list));

        LOG_OUTPUT(L"An insertion after the anchor keeps the anchor: Shift+Up selects c..e.");
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->InsertAt(6, Str(L"x")); });
        shiftKey(false);
        VERIFY_ARE_EQUAL(std::wstring(L"001110000"), StatesOf(list));

        LOG_OUTPUT(L"Replacing an unselected item keeps the selection; replacing the selected anchor item drops it from the selection.");
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->SetAt(0, Str(L"y")); });
        VERIFY_ARE_EQUAL(std::wstring(L"001110000"), StatesOf(list));
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->SetAt(4, Str(L"q")); });
        VERIFY_ARE_EQUAL(std::wstring(L"001100000"), StatesOf(list));

        LOG_OUTPUT(L"Removing the selected anchor item clears the selection.");
        click(1);
        VERIFY_ARE_EQUAL(std::wstring(L"010000000"), StatesOf(list));
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->RemoveAt(1); });
        VERIFY_ARE_EQUAL(std::wstring(L"00000000"), StatesOf(list));

        LOG_OUTPUT(L"After Clear and new items, a click and Shift+Down select a fresh range.");
        click(2);
        mutate([](wfc::IVector<Platform::Object^>^ items)
        {
            items->Clear();
            for (auto text : { L"a", L"b", L"c", L"d" })
            {
                items->Append(Str(text));
            }
        });
        int selectedIndex = 0;
        RunOnUIThread([&]() { selectedIndex = list->SelectedIndex; });
        VERIFY_ARE_EQUAL(-1, selectedIndex);
        VERIFY_ARE_EQUAL(std::wstring(L"0000"), StatesOf(list));
        click(1);
        shiftKey(true);
        VERIFY_ARE_EQUAL(std::wstring(L"0110"), StatesOf(list));

        // The anchor is b and keyboard focus c. Without an anchor, a Shift range starts at the first item.
        LOG_OUTPUT(L"An insertion at the anchor index moves the anchor with its item: Shift+Down selects b..d.");
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->InsertAt(1, Str(L"x")); });
        shiftKey(true);
        VERIFY_ARE_EQUAL(std::wstring(L"00111"), StatesOf(list));

        LOG_OUTPUT(L"Replacing an item other than the anchor keeps the anchor: Shift+Up selects b..c.");
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->SetAt(0, Str(L"y")); });
        shiftKey(false);
        VERIFY_ARE_EQUAL(std::wstring(L"00110"), StatesOf(list));

        LOG_OUTPUT(L"Replacing the anchor item drops the anchor: Shift+Down selects from the first item to d.");
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->SetAt(2, Str(L"q")); });
        shiftKey(true);
        VERIFY_ARE_EQUAL(std::wstring(L"11111"), StatesOf(list));

        LOG_OUTPUT(L"Removing the anchor item drops the anchor: Shift+Down selects from the first item to d.");
        click(1);
        shiftKey(true);
        shiftKey(true);
        VERIFY_ARE_EQUAL(std::wstring(L"01110"), StatesOf(list));
        mutate([](wfc::IVector<Platform::Object^>^ items) { items->RemoveAt(1); });
        shiftKey(true);
        VERIFY_ARE_EQUAL(std::wstring(L"1111"), StatesOf(list));
    }

    void SelectorCoverageIntegrationTests::VerifyKeyboardSelectionModifiersInListBox()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto scene = LoadList<xaml_controls::ListBox>(FixedHeightListBox(L"Multiple",
            L"<x:String>a</x:String><x:String>b</x:String><x:String>c</x:String><x:String>d</x:String><x:String>e</x:String>"));
        if (!scene.list)
        {
            return;
        }
        auto list = scene.list;
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        auto changed = SignalSelectionChanged(selectionRegistration, list);
        auto selectedIndex = [&]()
        {
            int index = -2;
            RunOnUIThread([&]() { index = list->SelectedIndex; });
            return index;
        };

        LOG_OUTPUT(L"Multiple mode: Enter on the focused item toggles it like Space.");
        FocusItem(list, 1);
        VERIFY_IS_TRUE(WithModifiers({}, []() { TestServices::KeyboardHelper->Enter(); }, changed));
        VERIFY_ARE_EQUAL(std::wstring(L"01000"), StatesOf(list));
        VERIFY_IS_TRUE(WithModifiers({}, []() { TestServices::KeyboardHelper->Enter(); }, changed));
        VERIFY_ARE_EQUAL(std::wstring(L"00000"), StatesOf(list));

        LOG_OUTPUT(L"Single mode: Ctrl+Space toggles the focused item.");
        RunOnUIThread([&]()
        {
            list->SelectionMode = xaml_controls::SelectionMode::Single;
            list->SelectedIndex = 2;
        });
        FocusItem(list, 2);
        VERIFY_IS_TRUE(WithModifiers({ L"ctrl" }, []() { TestServices::KeyboardHelper->Space(); }, changed));
        VERIFY_ARE_EQUAL(-1, selectedIndex());
        VERIFY_ARE_EQUAL(std::wstring(L"00000"), StatesOf(list));
        VERIFY_IS_TRUE(WithModifiers({ L"ctrl" }, []() { TestServices::KeyboardHelper->Space(); }, changed));
        VERIFY_ARE_EQUAL(2, selectedIndex());
        VERIFY_ARE_EQUAL(std::wstring(L"00100"), StatesOf(list));

        LOG_OUTPUT(L"Extended mode: Ctrl+Shift+click adds the range from the anchor to the clicked item to the selection.");
        RunOnUIThread([&]()
        {
            list->SelectionMode = xaml_controls::SelectionMode::Extended;
            list->SelectedItems->Clear();
        });
        VERIFY_IS_TRUE(WithModifiers({}, [&]() { ClickContainer(list, 1); }, changed));
        VERIFY_IS_TRUE(WithModifiers({ L"ctrl" }, [&]() { ClickContainer(list, 4); }, changed));
        VERIFY_ARE_EQUAL(std::wstring(L"01001"), StatesOf(list));
        VERIFY_IS_TRUE(WithModifiers({ L"ctrl", L"shift" }, [&]() { ClickContainer(list, 2); }, changed));
        VERIFY_ARE_EQUAL(std::wstring(L"01111"), StatesOf(list));

        // The focused item (2) and the anchor (4) bound an already selected range, so Ctrl+Shift+Space cannot change it.
        LOG_OUTPUT(L"Extended mode: Ctrl+Shift+Space inside the selected anchor range changes nothing.");
        changed->Reset();
        WithModifiers({ L"ctrl", L"shift" }, []() { TestServices::KeyboardHelper->Space(); }, nullptr);
        VERIFY_IS_FALSE(changed->HasFired());
        VERIFY_ARE_EQUAL(std::wstring(L"01111"), StatesOf(list));

        LOG_OUTPUT(L"Extended mode: Shift+Up replaces the selection with the anchor range; Ctrl+Shift+Up adds the range to it.");
        auto selectOutsideItem = [&]()
        {
            RunOnUIThread([&]() { list->SelectedItems->Append(list->Items->GetAt(4)); });
            Idle();
        };
        VERIFY_IS_TRUE(WithModifiers({}, [&]() { ClickContainer(list, 2); }, changed));
        VERIFY_ARE_EQUAL(std::wstring(L"00100"), StatesOf(list));
        selectOutsideItem();
        VERIFY_ARE_EQUAL(std::wstring(L"00101"), StatesOf(list));
        VERIFY_IS_TRUE(WithModifiers({ L"shift" }, []() { TestServices::KeyboardHelper->Up(); }, changed));
        VERIFY_ARE_EQUAL(std::wstring(L"01100"), StatesOf(list));
        selectOutsideItem();
        VERIFY_ARE_EQUAL(std::wstring(L"01101"), StatesOf(list));
        VERIFY_IS_TRUE(WithModifiers({ L"ctrl", L"shift" }, []() { TestServices::KeyboardHelper->Up(); }, changed));
        VERIFY_ARE_EQUAL(std::wstring(L"11101"), StatesOf(list));
    }

    void SelectorCoverageIntegrationTests::VerifyHandledKeyDownIsIgnoredByListBox()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        PreHandlingListBox^ list = nullptr;
        auto items = Numbered(5);
        // A derived control is hosted in a Grid; it fails as direct window content.
        auto root = Load(L"", [&list, items](xaml::FrameworkElement^ grid)
        {
            list = ref new PreHandlingListBox();
            list->Width = 200;
            list->Height = 300;
            list->ItemsSource = items;
            safe_cast<xaml_controls::Grid^>(grid)->Children->Append(list);
        });
        if (!root || !list)
        {
            return;
        }
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        RunOnUIThread([&]() { list->SelectedIndex = 1; });
        auto log = TrackSelection(selectionRegistration, list);
        FocusItem(list, 1);

        RunOnUIThread([&]() { list->HandleFirst = true; });
        TestServices::KeyboardHelper->Down();
        Idle();
        VerifySelectedAndFocused(list, 1);
        int events = -1;
        RunOnUIThread([&]() { events = log->count; });
        VERIFY_ARE_EQUAL(0, events);

        LOG_OUTPUT(L"Positive control: the same key without pre-handling moves the selection.");
        RunOnUIThread([&]() { list->HandleFirst = false; });
        TestServices::KeyboardHelper->Down();
        Idle();
        VerifySelectedAndFocused(list, 2);
        std::wstring added;
        RunOnUIThread([&]()
        {
            events = log->count;
            added = log->added->Data();
        });
        VERIFY_ARE_EQUAL(1, events);
        VERIFY_ARE_EQUAL(std::wstring(L"i2"), added);
    }

    void SelectorCoverageIntegrationTests::VerifyClickOnForeignSelectorItemContainerInListBox()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        SelectorItemHostListBox^ list = nullptr;
        auto root = Load(L"", [&list](xaml::FrameworkElement^ grid)
        {
            list = ref new SelectorItemHostListBox();
            list->Width = 200;
            for (int i = 0; i < 3; ++i)
            {
                auto item = ref new xaml_controls::ComboBoxItem();
                item->Content = ref new Platform::String((L"c" + std::to_wstring(i)).c_str());
                item->Height = 30;
                list->Items->Append(item);
            }
            safe_cast<xaml_controls::Grid^>(grid)->Children->Append(list);
        });
        if (!root || !list)
        {
            return;
        }
        auto selectionRegistration = CreateSafeEventRegistration(xaml_primitives::Selector, SelectionChanged);
        auto changed = SignalSelectionChanged(selectionRegistration, list);
        struct State
        {
            bool ownContainer = false;
            int selectedIndex = -2;
            bool isSelected = false;
            xaml::FocusState focus = xaml::FocusState::Unfocused;
        };
        auto read = [&]()
        {
            State state;
            RunOnUIThread([&]()
            {
                auto item = dynamic_cast<xaml_controls::ComboBoxItem^>(list->Items->GetAt(1));
                state.ownContainer = item && ControlHelper::AreSameObject(item, list->ContainerFromIndex(1));
                state.selectedIndex = list->SelectedIndex;
                state.isSelected = item && item->IsSelected;
                state.focus = item ? item->FocusState : xaml::FocusState::Unfocused;
            });
            LOG_OUTPUT(L"Own container=%d SelectedIndex=%d IsSelected=%d FocusState=%d", state.ownContainer, state.selectedIndex, state.isSelected, static_cast<int>(state.focus));
            return state;
        };
        VERIFY_IS_TRUE(read().ownContainer);

        LOG_OUTPUT(L"A click on the ComboBoxItem container focuses and selects it.");
        VERIFY_IS_TRUE(WithModifiers({}, [&]() { ClickContainer(list, 1); }, changed));
        auto state = read();
        VERIFY_ARE_EQUAL(1, state.selectedIndex);
        VERIFY_IS_TRUE(state.isSelected);
        VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, state.focus);

        LOG_OUTPUT(L"A Ctrl+click on the selected container deselects it.");
        VERIFY_IS_TRUE(WithModifiers({ L"ctrl" }, [&]() { ClickContainer(list, 1); }, changed));
        state = read();
        VERIFY_ARE_EQUAL(-1, state.selectedIndex);
        VERIFY_IS_FALSE(state.isSelected);
    }

    void SelectorCoverageIntegrationTests::VerifyPointerHandledByItemContentIsIgnoredByComboBox()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        auto root = Load(L"<ComboBox x:Name='combo' Width='200' SelectedIndex='0'>"
            L"<ComboBoxItem Content='a'/><ComboBoxItem><Button x:Name='inner' Content='b' Width='150'/></ComboBoxItem><ComboBoxItem Content='c'/></ComboBox>");
        if (!root)
        {
            return;
        }
        xaml_controls::ComboBox^ combo = nullptr;
        xaml_controls::Button^ inner = nullptr;
        ReleaseHandlingComboBoxItem^ handlingItem = nullptr;
        RunOnUIThread([&]()
        {
            combo = dynamic_cast<xaml_controls::ComboBox^>(root->FindName(L"combo"));
            inner = dynamic_cast<xaml_controls::Button^>(root->FindName(L"inner"));
            if (combo)
            {
                handlingItem = ref new ReleaseHandlingComboBoxItem();
                handlingItem->Content = L"d";
                combo->Items->Append(handlingItem);
            }
        });
        VERIFY_IS_NOT_NULL(combo);
        VERIFY_IS_NOT_NULL(inner);
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto clicks = std::make_shared<int>(0);
        auto clicked = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownOpened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownClosed);
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);
        openedRegistration.Attach(combo, [opened]() { opened->Set(); });
        closedRegistration.Attach(combo, [closed]() { closed->Set(); });
        clickRegistration.Attach(inner, [clicks, clicked]() { ++(*clicks); clicked->Set(); });
        auto closeOnExit = wil::scope_exit([combo]()
        {
            try
            {
                RunOnUIThread([combo]() { try { combo->IsDropDownOpen = false; } catch (...) {} });
                Idle();
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]() { combo->IsDropDownOpen = true; });
        VERIFY_IS_TRUE(opened->WaitForNoThrow(std::chrono::milliseconds(5000)));
        Idle();

        LOG_OUTPUT(L"A click on a Button inside an item is handled by the Button: the item is not selected and the drop-down stays open.");
        TestServices::InputHelper->LeftMouseClick(inner);
        VERIFY_IS_TRUE(clicked->WaitForNoThrow(std::chrono::milliseconds(5000)));
        Idle();
        int clickCount = -1;
        int selectedIndex = -2;
        bool isOpen = false;
        RunOnUIThread([&]()
        {
            clickCount = *clicks;
            selectedIndex = combo->SelectedIndex;
            isOpen = combo->IsDropDownOpen;
        });
        VERIFY_ARE_EQUAL(1, clickCount);
        VERIFY_ARE_EQUAL(0, selectedIndex);
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_FALSE(closed->HasFired());

        LOG_OUTPUT(L"A click on an item whose own PointerReleased handling marks the release handled neither selects it nor closes the drop-down.");
        auto pointerReleased = std::make_shared<Event>();
        auto releasedRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, PointerReleasedEvent);
        releasedRegistration.Attach(handlingItem, ref new xaml_input::PointerEventHandler([pointerReleased](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
        {
            pointerReleased->Set();
        }));
        TestServices::InputHelper->LeftMouseClick(handlingItem);
        VERIFY_IS_TRUE(pointerReleased->WaitForNoThrow(std::chrono::milliseconds(5000)));
        Idle();
        bool handlingItemSelected = true;
        RunOnUIThread([&]()
        {
            selectedIndex = combo->SelectedIndex;
            isOpen = combo->IsDropDownOpen;
            handlingItemSelected = handlingItem->IsSelected;
        });
        VERIFY_ARE_EQUAL(0, selectedIndex);
        VERIFY_IS_FALSE(handlingItemSelected);
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_FALSE(closed->HasFired());

        LOG_OUTPUT(L"Positive control: a click on a plain item selects it and closes the drop-down.");
        xaml::FrameworkElement^ plain = nullptr;
        RunOnUIThread([&]() { plain = dynamic_cast<xaml::FrameworkElement^>(combo->Items->GetAt(2)); });
        VERIFY_IS_NOT_NULL(plain);
        TestServices::InputHelper->LeftMouseClick(plain);
        VERIFY_IS_TRUE(closed->WaitForNoThrow(std::chrono::milliseconds(5000)));
        Idle();
        RunOnUIThread([&]()
        {
            selectedIndex = combo->SelectedIndex;
            isOpen = combo->IsDropDownOpen;
        });
        VERIFY_ARE_EQUAL(2, selectedIndex);
        VERIFY_IS_FALSE(isOpen);
    }

    void SelectorCoverageIntegrationTests::VerifyPressAndHoldOnItemSelectsInComboBox()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        auto root = Load(L"<ComboBox x:Name='combo' Width='200' SelectedIndex='0'>"
            L"<ComboBoxItem Content='a'/><ComboBoxItem x:Name='held' Content='b'/><ComboBoxItem x:Name='handledHeld' Content='c'/>"
            L"<ComboBoxItem><MenuFlyoutItem x:Name='nested' Text='d' Width='150'/></ComboBoxItem></ComboBox>");
        if (!root)
        {
            return;
        }
        xaml_controls::ComboBox^ combo = nullptr;
        xaml_controls::ComboBoxItem^ held = nullptr;
        xaml_controls::ComboBoxItem^ handledHeld = nullptr;
        xaml_controls::MenuFlyoutItem^ nested = nullptr;
        RunOnUIThread([&]()
        {
            combo = dynamic_cast<xaml_controls::ComboBox^>(root->FindName(L"combo"));
            nested = dynamic_cast<xaml_controls::MenuFlyoutItem^>(root->FindName(L"nested"));
            held = dynamic_cast<xaml_controls::ComboBoxItem^>(root->FindName(L"held"));
            handledHeld = dynamic_cast<xaml_controls::ComboBoxItem^>(root->FindName(L"handledHeld"));
        });
        VERIFY_IS_NOT_NULL(combo);
        VERIFY_IS_NOT_NULL(held);
        VERIFY_IS_NOT_NULL(handledHeld);
        VERIFY_IS_NOT_NULL(nested);
        auto opened = std::make_shared<Event>();
        auto closed = std::make_shared<Event>();
        auto rightTapped = std::make_shared<Event>();
        auto handledRightTapped = std::make_shared<Event>();
        auto nestedRightTapped = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownOpened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownClosed);
        auto rightTappedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBoxItem, RightTapped);
        auto handledRightTappedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBoxItem, RightTapped);
        auto nestedRightTappedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyoutItem, RightTapped);
        openedRegistration.Attach(combo, [opened]() { opened->Set(); });
        closedRegistration.Attach(combo, [closed]() { closed->Set(); });
        rightTappedRegistration.Attach(held, ref new xaml_input::RightTappedEventHandler([rightTapped](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^)
        {
            rightTapped->Set();
        }));
        handledRightTappedRegistration.Attach(handledHeld, ref new xaml_input::RightTappedEventHandler([handledRightTapped](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^ args)
        {
            args->Handled = true;
            handledRightTapped->Set();
        }));
        nestedRightTappedRegistration.Attach(nested, ref new xaml_input::RightTappedEventHandler([nestedRightTapped](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^)
        {
            nestedRightTapped->Set();
        }));
        auto closeOnExit = wil::scope_exit([combo]()
        {
            try
            {
                RunOnUIThread([combo]() { try { combo->IsDropDownOpen = false; } catch (...) {} });
                Idle();
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]() { combo->IsDropDownOpen = true; });
        VERIFY_IS_TRUE(opened->WaitForNoThrow(std::chrono::milliseconds(5000)));
        Idle();

        int selectedIndex = -2;
        bool isOpen = false;
        auto read = [&]()
        {
            RunOnUIThread([&]()
            {
                selectedIndex = combo->SelectedIndex;
                isOpen = combo->IsDropDownOpen;
            });
            LOG_OUTPUT(L"SelectedIndex=%d IsDropDownOpen=%d", selectedIndex, isOpen);
        };

        LOG_OUTPUT(L"A press-and-hold whose RightTapped an app handler marks handled neither selects the item nor closes the drop-down.");
        TestServices::InputHelper->Hold(handledHeld);
        VERIFY_IS_TRUE(handledRightTapped->WaitForNoThrow(std::chrono::milliseconds(5000)));
        Idle();
        read();
        VERIFY_ARE_EQUAL(0, selectedIndex);
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_FALSE(closed->HasFired());

        LOG_OUTPUT(L"A press-and-hold on a MenuFlyoutItem inside an item is taken by the MenuFlyoutItem (its unhandled right tap marks the event handled): the item is not selected and the drop-down stays open.");
        TestServices::InputHelper->Hold(nested);
        VERIFY_IS_TRUE(nestedRightTapped->WaitForNoThrow(std::chrono::milliseconds(5000)));
        Idle();
        read();
        VERIFY_ARE_EQUAL(0, selectedIndex);
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_FALSE(closed->HasFired());

        LOG_OUTPUT(L"A press-and-hold (right tap) on an item selects it and closes the drop-down, like a tap.");
        TestServices::InputHelper->Hold(held);
        VERIFY_IS_TRUE(rightTapped->WaitForNoThrow(std::chrono::milliseconds(5000)));
        VERIFY_IS_TRUE(closed->WaitForNoThrow(std::chrono::milliseconds(5000)));
        Idle();
        read();
        VERIFY_ARE_EQUAL(1, selectedIndex);
        VERIFY_IS_FALSE(isOpen);
    }

    void SelectorCoverageIntegrationTests::VerifyListViewSelectedValueSetBeforeItemsSourceSelectsItem()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ListView^ list = nullptr;
        RunOnUIThread([&]()
        {
            list = ref new xaml_controls::ListView();
            TestServices::WindowHelper->WindowContent = list;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            list->SelectedValue = Str(L"c");

            auto items = ref new Platform::Collections::Vector<Platform::String^>();
            items->Append(L"a");
            items->Append(L"b");
            items->Append(L"c");
            list->ItemsSource = items;

            VERIFY_ARE_EQUAL(2, list->SelectedIndex);
            VerifyText(L"c", ItemText(list->SelectedItem));
            VerifyText(L"c", ItemText(list->SelectedValue));
        });
    }

    void SelectorCoverageIntegrationTests::VerifySelectedValueSetBeforeSelectionInfoSourceSelectsThroughSource()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ListView^ list = nullptr;
        ObservableSelectionSource^ source = nullptr;
        auto releaseSource = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { source = nullptr; list = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            list = ref new xaml_controls::ListView();
            list->Width = 200;
            list->Height = 300;
            TestServices::WindowHelper->WindowContent = list;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // SelectedValue first, then the first ItemsSource, which owns the selection (ISelectionInfo).
            list->SelectedValue = Str(L"b");
            source = ref new ObservableSelectionSource();
            source->Append(Str(L"a"));
            source->Append(Str(L"b"));
            source->Append(Str(L"c"));
            list->ItemsSource = source;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"SelectedIndex=%d, SelectedRanges=%u, source selects item 1: %d", list->SelectedIndex, list->SelectedRanges->Size, source->IsSelected(1));
            VERIFY_ARE_EQUAL(1, list->SelectedIndex);
            VERIFY_IS_TRUE(source->IsSelected(1), L"The source that owns the selection selected the item.");
            VERIFY_ARE_EQUAL(1u, list->SelectedRanges->Size);
            VERIFY_ARE_EQUAL(1, list->SelectedRanges->GetAt(0)->FirstIndex);
        });
    }

    void SelectorCoverageIntegrationTests::VerifyPendingSelectedIndexWinsOverPendingSelectedValueWithSelectionInfoSource()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ListView^ list = nullptr;
        ObservableSelectionSource^ source = nullptr;
        auto releaseSource = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { source = nullptr; list = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            list = ref new xaml_controls::ListView();
            list->Width = 200;
            list->Height = 300;
            TestServices::WindowHelper->WindowContent = list;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Both are set before the items; the index waits for item 5, as it does without a pending value.
            list->SelectedIndex = 5;
            list->SelectedValue = Str(L"b");
            source = ref new ObservableSelectionSource();
            source->Append(Str(L"a"));
            source->Append(Str(L"b"));
            source->Append(Str(L"c"));
            list->ItemsSource = source;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"With 3 items: SelectedIndex=%d, source selects item 1: %d", list->SelectedIndex, source->IsSelected(1));
            VERIFY_ARE_EQUAL(-1, list->SelectedIndex, L"The pending index 5 keeps priority over the pending value.");
            VERIFY_IS_FALSE(source->IsSelected(1));

            source->Append(Str(L"d"));
            source->Append(Str(L"e"));
            source->Append(Str(L"f"));
            LOG_OUTPUT(L"With 6 items: SelectedIndex=%d, source selects item 5: %d", list->SelectedIndex, source->IsSelected(5));
            VERIFY_ARE_EQUAL(5, list->SelectedIndex, L"The pending index is selected once item 5 exists.");
            VERIFY_IS_TRUE(source->IsSelected(5));
        });
    }

    void SelectorCoverageIntegrationTests::VerifySelectionInfoPathSelectionClearsPendingSelectedValue()
    {
        TestCleanupWrapper cleanup;

        auto makeItem = [](const wchar_t* value)
        {
            auto item = ref new wfc::PropertySet();
            item->Insert(L"Value", ref new Platform::String(value));
            return item;
        };

        xaml_controls::ListView^ list = nullptr;
        ObservableSelectionSource^ source = nullptr;
        auto releaseSource = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { source = nullptr; list = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            list = ref new xaml_controls::ListView();
            list->Width = 200;
            list->Height = 300;
            TestServices::WindowHelper->WindowContent = list;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // SelectedValue first, then an ISelectionInfo ItemsSource whose items match only through SelectedValuePath.
            list->SelectedValue = Str(L"b");
            source = ref new ObservableSelectionSource();
            source->Append(makeItem(L"a"));
            source->Append(makeItem(L"b"));
            source->Append(makeItem(L"c"));
            list->ItemsSource = source;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(-1, list->SelectedIndex);
            list->SelectedValuePath = L"Value";
            LOG_OUTPUT(L"After SelectedValuePath: SelectedIndex=%d", list->SelectedIndex);
            VERIFY_ARE_EQUAL(1, list->SelectedIndex);

            // The source selected the item for the value, so another item with that value must not take the selection.
            source->Append(makeItem(L"b"));
            LOG_OUTPUT(L"After inserting a match: SelectedIndex=%d", list->SelectedIndex);
            VERIFY_ARE_EQUAL(1, list->SelectedIndex);
            VERIFY_IS_TRUE(source->IsSelected(1));
            VERIFY_IS_FALSE(source->IsSelected(3));
        });
    }

} } } } } }
