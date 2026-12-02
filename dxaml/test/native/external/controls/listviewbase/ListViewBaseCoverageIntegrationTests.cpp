// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ListViewBaseCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <BackButtonHelper.h>

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBase {

    // Minimal class deriving from the composable ListViewBase.
    ref class MinimalListViewBase sealed : public xaml_controls::ListViewBase
    {
    public:
        MinimalListViewBase() {}
    };

    // ListViewBaseAutomationPeer subclass (aggregated activation) with its own class name.
    ref class NamedListViewBasePeer sealed : public xaml_automation_peers::ListViewBaseAutomationPeer
    {
    public:
        NamedListViewBasePeer(xaml_controls::ListViewBase^ owner) : xaml_automation_peers::ListViewBaseAutomationPeer(owner) {}

    protected:
        Platform::String^ GetClassNameCore() override { return L"NamedListViewBase"; }
    };

    // An IAsyncOperation that completes later on the UI thread with a fixed result, the way an app's
    // ListViewKeyToItemHandler normally completes (an async lookup resumed on the UI thread).
    ref class UiThreadObjectOperation sealed : public wf::IAsyncOperation<Platform::Object^>
    {
    public:
        UiThreadObjectOperation(Platform::Object^ result) : m_result(result), m_status(wf::AsyncStatus::Started) {}

        virtual property wf::AsyncOperationCompletedHandler<Platform::Object^>^ Completed
        {
            wf::AsyncOperationCompletedHandler<Platform::Object^>^ get() { return m_completed; }
            void set(wf::AsyncOperationCompletedHandler<Platform::Object^>^ value)
            {
                m_completed = value;
                UiThreadObjectOperation^ self = this;
                TestServices::WindowHelper->CurrentDispatcher->TryEnqueue(
                    Microsoft::UI::Dispatching::DispatcherQueuePriority::Normal,
                    ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([self]() { self->Complete(); }));
            }
        }

        virtual Platform::Object^ GetResults() { return m_result; }
        virtual property unsigned int Id { unsigned int get() { return 1; } }
        virtual property wf::AsyncStatus Status { wf::AsyncStatus get() { return m_status; } }
        virtual property wf::HResult ErrorCode { wf::HResult get() { wf::HResult result; result.Value = S_OK; return result; } }
        virtual void Cancel() {}
        virtual void Close() {}

    private:
        void Complete()
        {
            m_status = wf::AsyncStatus::Completed;
            auto completed = m_completed;
            m_completed = nullptr;
            if (completed)
            {
                completed->Invoke(this, wf::AsyncStatus::Completed);
            }
        }

        Platform::Object^ m_result;
        wf::AsyncStatus m_status;
        wf::AsyncOperationCompletedHandler<Platform::Object^>^ m_completed;
    };

    namespace
    {

        // Must run on the UI thread. Verifies every IID reported by GetIids can be queried.
        void VerifyIidsAreQueryable(Platform::Object^ object)
        {
            auto inspectable = reinterpret_cast<IInspectable*>(object);
            ULONG count = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(inspectable->GetIids(&count, &iids));
            VERIFY_IS_GREATER_THAN(count, static_cast<ULONG>(0));
            for (ULONG i = 0; i < count; ++i)
            {
                Microsoft::WRL::ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(inspectable->QueryInterface(iids[i], reinterpret_cast<void**>(queried.GetAddressOf())));
            }
            CoTaskMemFree(iids);
        }

        Platform::Collections::Vector<Platform::Object^>^ MakeItems(unsigned int count, const wchar_t* prefix = L"i")
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (unsigned int i = 0; i < count; ++i)
            {
                items->Append(ref new Platform::String((prefix + std::to_wstring(i)).c_str()));
            }
            return items;
        }

        // Loads the markup as window content, waits for Loaded and returns the element named 'list'.
        template <class T>
        T^ LoadNamed(Platform::String^ markup, Platform::Object^ itemsSource = nullptr)
        {
            T^ result = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            RunOnUIThread([&]()
            {
                try
                {
                    auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(markup));
                    result = safe_cast<T^>(root->FindName(L"list"));
                    if (itemsSource)
                    {
                        result->ItemsSource = itemsSource;
                    }
                    loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                    TestServices::WindowHelper->WindowContent = root;
                }
                catch (Platform::Exception^ e)
                {
                    // A load failure must fail the test (the Loaded wait times out), not escape the UI-thread callback.
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                }
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return result;
        }

        // A plain ListView of 40px items in a 300x200 viewport (no ScrollViewer animations needed).
        Platform::String^ ListMarkup(const wchar_t* listAttributes, const wchar_t* extraContent, bool defaultItemTemplate = true)
        {
            return ref new Platform::String((std::wstring(
                L"<Grid " XAML_NAMESPACES L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <StackPanel>"
                L"    <Button x:Name='other' Content='other'/>"
                L"    <ListView x:Name='list' Width='300' ") + listAttributes + L">"
                L"      <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
                L"        <Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/><Setter Property='Padding' Value='0'/>"
                L"      </Style></ListView.ItemContainerStyle>"
                + std::wstring(defaultItemTemplate ? L"<ListView.ItemTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ListView.ItemTemplate>" : L"")
                + extraContent +
                L"    </ListView>"
                L"  </StackPanel>"
                L"</Grid>").c_str());
        }

        // Must run on the UI thread. Sorted collection indices of the selected items, e.g. "1,2,3".
        std::wstring SelectedIndices(xaml_controls::ListView^ list)
        {
            std::vector<unsigned int> indices;
            for (auto item : list->SelectedItems)
            {
                unsigned int index = 0;
                if (list->Items->IndexOf(item, &index))
                {
                    indices.push_back(index);
                }
            }
            std::sort(indices.begin(), indices.end());
            std::wstring result;
            for (auto index : indices)
            {
                result += (result.empty() ? L"" : L",") + std::to_wstring(index);
            }
            return result;
        }

        void PressKeys(const wchar_t* sequence)
        {
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(sequence));
            TestServices::WindowHelper->WaitForIdle();
        }

        void VerifySelection(xaml_controls::ListView^ list, const wchar_t* expected)
        {
            RunOnUIThread([&]()
            {
                const auto actual = SelectedIndices(list);
                LOG_OUTPUT(L"Selected indices: '%s' (expected '%s')", actual.c_str(), expected);
                VERIFY_ARE_EQUAL(std::wstring(expected), actual);
            });
        }

        void FocusContainer(xaml_controls::ListView^ list, int index)
        {
            xaml_controls::ListViewItem^ container = nullptr;
            RunOnUIThread([&]() { container = dynamic_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(index)); });
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                FocusTestHelper::EnsureFocus(container, xaml::FocusState::Keyboard, 3);
            }
        }

        // Must run on the UI thread. Returns the relative scroll position, counting key-handler calls.
        Platform::String^ GetPosition(xaml_controls::ListView^ list, std::shared_ptr<std::vector<Platform::Object^>> keyRequests, bool returnKeys)
        {
            return xaml_controls::ListViewPersistenceHelper::GetRelativeScrollPosition(list,
                ref new xaml_controls::ListViewItemToKeyHandler([keyRequests, returnKeys](Platform::Object^ item) -> Platform::String^
                {
                    keyRequests->push_back(item);
                    return returnKeys ? ref new Platform::String((L"key" + std::to_wstring(keyRequests->size())).c_str()) : nullptr;
                }));
        }

        void ChangeVerticalOffset(xaml_controls::ScrollViewer^ scrollViewer, double offset)
        {
            RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, offset, nullptr, true /*disableAnimation*/); });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { VERIFY_IS_LESS_THAN(std::abs(offset - scrollViewer->VerticalOffset), 0.5); });
        }

        // Applies the relative scroll position and waits (bounded) for the operation to complete.
        void SetPosition(xaml_controls::ListView^ list, Platform::String^ position, std::shared_ptr<std::vector<Platform::String^>> requestedKeys, Platform::Object^ itemForAnyKey)
        {
            auto completed = std::make_shared<Event>();
            RunOnUIThread([&]()
            {
                auto action = xaml_controls::ListViewPersistenceHelper::SetRelativeScrollPositionAsync(list, position,
                    ref new xaml_controls::ListViewKeyToItemHandler([requestedKeys, itemForAnyKey](Platform::String^ key) -> wf::IAsyncOperation<Platform::Object^>^
                    {
                        requestedKeys->push_back(key);
                        return ref new UiThreadObjectOperation(itemForAnyKey);
                    }));
                action->Completed = ref new wf::AsyncActionCompletedHandler([completed](wf::IAsyncAction^, wf::AsyncStatus) { completed->Set(); });
            });
            VERIFY_IS_TRUE(completed->WaitForNoThrow(std::chrono::milliseconds(10000)));
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool ListViewBaseCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ListViewBaseCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ListViewBaseCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ListViewBaseCoverageIntegrationTests::RelativeScrollPositionDistinguishesHeaderFooterGroupHeaderAndKeylessItem()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 600));

        // Header 100 + 10 items x 40 + footer 300 in a 200 high viewport.
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'",
            L"<ListView.Header><Border x:Name='headerBorder' Height='100'/></ListView.Header>"
            L"<ListView.Footer><Border x:Name='footerBorder' Height='300'/></ListView.Footer>"), MakeItems(10));
        auto keyRequests = std::make_shared<std::vector<Platform::Object^>>();
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        Platform::String^ headerPosition = nullptr;
        Platform::String^ footerPosition = nullptr;
        Platform::String^ keylessPosition = nullptr;
        double item1Top = 0, item5Top = 0;

        RunOnUIThread([&]()
        {
            scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
            VERIFY_IS_NOT_NULL(scrollViewer);
            // Item positions at offset 0 (= the offsets that bring them to the top of the viewport).
            item1Top = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(1))->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            item5Top = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(5))->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"item 1 top %f, item 5 top %f", item1Top, item5Top);
            VERIFY_ARE_EQUAL(140.0, item1Top);
            VERIFY_ARE_EQUAL(300.0, item5Top);

            headerPosition = GetPosition(list, keyRequests, true);
            VERIFY_IS_NOT_NULL(headerPosition);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(keyRequests->size()));  // a header has no item key
        });

        // Scroll to the end (the footer is laid out once it comes into view): only the footer is visible there.
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, scrollViewer->ScrollableHeight, nullptr, true /*disableAnimation*/); });
            TestServices::WindowHelper->WaitForIdle();
        }
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml::FrameworkElement^>(TestServices::WindowHelper->WindowContent);
            auto footer = safe_cast<xaml::UIElement^>(root->FindName(L"footerBorder"));
            const float footerTop = footer->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"At the end: offset %f, extent %f, footer top %f", scrollViewer->VerticalOffset, scrollViewer->ExtentHeight, footerTop);
            // Header 100 + items 400 + footer 300 in a 200 high viewport: the end offset is 600 and the footer
            // starts 100 above the viewport.
            VERIFY_IS_LESS_THAN(std::abs(scrollViewer->ExtentHeight - 800.0), 0.5);
            VERIFY_IS_LESS_THAN(std::abs(scrollViewer->VerticalOffset - 600.0), 0.5);
            VERIFY_IS_LESS_THAN(std::abs(footerTop + 100.0f), 0.5f);

            footerPosition = GetPosition(list, keyRequests, true);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(keyRequests->size()));
            VERIFY_IS_FALSE(headerPosition->Equals(footerPosition));
        });

        ChangeVerticalOffset(scrollViewer, item1Top);
        RunOnUIThread([&]()
        {
            keylessPosition = GetPosition(list, keyRequests, false);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(keyRequests->size()));
            if (keyRequests->size() == 1)
            {
                VERIFY_ARE_EQUAL(Platform::StringReference(L"i1"), dynamic_cast<Platform::String^>(keyRequests->at(0)));
            }
            auto keyedPosition = GetPosition(list, keyRequests, true);
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(keyRequests->size()));
            VERIFY_IS_FALSE(keyedPosition->Equals(keylessPosition));
            VERIFY_IS_FALSE(keylessPosition->Equals(headerPosition));
            VERIFY_IS_FALSE(keylessPosition->Equals(footerPosition));
        });

        // A position without a key carries no item: the lookup can only be asked for an empty key, finds
        // nothing (null), and the list does not scroll.
        ChangeVerticalOffset(scrollViewer, item5Top);
        auto requestedKeys = std::make_shared<std::vector<Platform::String^>>();
        SetPosition(list, keylessPosition, requestedKeys, nullptr);
        RunOnUIThread([&]()
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(static_cast<unsigned int>(requestedKeys->size()), 1u);
            for (const auto& key : *requestedKeys)
            {
                VERIFY_IS_TRUE(key == nullptr || key->IsEmpty());
            }
            VERIFY_IS_LESS_THAN(std::abs(scrollViewer->VerticalOffset - item5Top), 0.5);
        });

        // Restoring the header position brings the list back to its start; no key is looked up.
        requestedKeys->clear();
        SetPosition(list, headerPosition, requestedKeys, nullptr);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Offset after restoring the header position: %f", scrollViewer->VerticalOffset);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(requestedKeys->size()));
            VERIFY_IS_LESS_THAN(std::abs(scrollViewer->VerticalOffset), 0.5);
        });

        // Restoring the footer position brings the footer back to where it was (the end of the list).
        SetPosition(list, footerPosition, requestedKeys, nullptr);
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml::FrameworkElement^>(TestServices::WindowHelper->WindowContent);
            auto footer = safe_cast<xaml::UIElement^>(root->FindName(L"footerBorder"));
            const float footerTop = footer->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"Offset after restoring the footer position: %f, footer top %f", scrollViewer->VerticalOffset, footerTop);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(requestedKeys->size()));
            VERIFY_IS_LESS_THAN(std::abs(scrollViewer->VerticalOffset - 600.0), 0.5);
            VERIFY_IS_LESS_THAN(std::abs(footerTop + 100.0f), 0.5f);
        });

        // Grouped list without sticky headers: 4 groups of 3 items.
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        for (unsigned int g = 0; g < 4; ++g)
        {
            groups->Append(MakeItems(3, std::wstring(1, static_cast<wchar_t>(L'a' + g)).c_str()));
        }
        std::wstring groupedMarkup = ListMarkup(L"Height='200' ItemsSource='{Binding Source={StaticResource cvs}}'",
            L"<ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel AreStickyGroupHeadersEnabled='False'/></ItemsPanelTemplate></ListView.ItemsPanel>"
            L"<ListView.GroupStyle><GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><Border Height='40'/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle></ListView.GroupStyle>")->Data();
        groupedMarkup.insert(groupedMarkup.find(L"<StackPanel>"), L"<Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>");

        // Loads a fresh grouped list and returns it with its ScrollViewer and group 2's header container.
        auto loadGrouped = [&](xaml_controls::ScrollViewer^* groupedScrollViewer, xaml::UIElement^* group2Header)
        {
            xaml_controls::ListView^ groupedList = nullptr;
            RunOnUIThread([&]()
            {
                try
                {
                    auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String(groupedMarkup.c_str())));
                    safe_cast<xaml_data::CollectionViewSource^>(root->FindName(L"cvs"))->Source = groups;
                    groupedList = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
                    TestServices::WindowHelper->WindowContent = root;
                }
                catch (Platform::Exception^ e)
                {
                    // A load failure must fail the test (groupedList stays null), not escape the UI-thread callback.
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_NOT_NULL(groupedList);
                if (!groupedList)
                {
                    return;
                }
                VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::ItemsStackPanel^>(groupedList->ItemsPanelRoot));
                *groupedScrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(groupedList);
                auto firstItemOfGroup2 = groupedList->ContainerFromIndex(6);
                *group2Header = firstItemOfGroup2 ? dynamic_cast<xaml::UIElement^>(groupedList->GroupHeaderContainerFromItemContainer(firstItemOfGroup2)) : nullptr;
                VERIFY_IS_NOT_NULL(*groupedScrollViewer);
                VERIFY_IS_NOT_NULL(*group2Header);
            });
            return groupedList;
        };

        xaml_controls::ScrollViewer^ groupedScrollViewer = nullptr;
        xaml::UIElement^ group2Header = nullptr;
        auto groupedList = loadGrouped(&groupedScrollViewer, &group2Header);
        if (!groupedScrollViewer || !group2Header)
        {
            return;
        }
        double group2HeaderTop = 0;
        RunOnUIThread([&]() { group2HeaderTop = group2Header->TransformToVisual(groupedScrollViewer)->TransformPoint(wf::Point(0, 0)).Y; });
        ChangeVerticalOffset(groupedScrollViewer, group2HeaderTop);
        Platform::String^ groupPosition = nullptr;
        keyRequests->clear();
        RunOnUIThread([&]()
        {
            groupPosition = GetPosition(groupedList, keyRequests, true);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(keyRequests->size()));
            // The key is requested for the group itself, not for one of its items.
            VERIFY_IS_TRUE(keyRequests->size() == 1 && ControlHelper::AreSameObject(groups->GetAt(2), keyRequests->at(0)));
        });

        // Restoring the group-header position on a fresh list brings group 2's header back to the top.
        groupedList = loadGrouped(&groupedScrollViewer, &group2Header);
        if (!groupedScrollViewer || !group2Header)
        {
            return;
        }
        requestedKeys->clear();
        SetPosition(groupedList, groupPosition, requestedKeys, groups->GetAt(2));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(requestedKeys->size()));
            if (requestedKeys->size() == 1)
            {
                VERIFY_ARE_EQUAL(Platform::StringReference(L"key1"), requestedKeys->at(0));
            }
            const float headerTop = group2Header->TransformToVisual(groupedScrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
            LOG_OUTPUT(L"Restored vertical offset %f; group 2 header at %f", groupedScrollViewer->VerticalOffset, headerTop);
            VERIFY_IS_LESS_THAN(std::abs(headerTop), 1.0f);
            VERIFY_IS_GREATER_THAN(groupedScrollViewer->VerticalOffset, 0.0);
        });
    }

    void ListViewBaseCoverageIntegrationTests::RelativeScrollPositionRejectsLegacyPanelAndUnloadedList()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        auto keyRequests = std::make_shared<std::vector<Platform::Object^>>();

        RunOnUIThread([&]()
        {
            auto detached = ref new xaml_controls::ListView();
            detached->ItemsSource = MakeItems(3);
            HRESULT hr = S_OK;
            try
            {
                GetPosition(detached, keyRequests, true);
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
        });

        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'",
            L"<ListView.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>"), MakeItems(10));
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::StackPanel^>(list->ItemsPanelRoot));
            HRESULT hr = S_OK;
            try
            {
                GetPosition(list, keyRequests, true);
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_FAIL, hr);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(keyRequests->size()));
        });
    }

    void ListViewBaseCoverageIntegrationTests::TypedPropertiesMatchDependencyPropertyIdentifiers()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]()
        {
            auto list = ref new xaml_controls::ListView();
            typedef xaml_controls::ListViewBase LVB;

            // Documented defaults.
            VERIFY_ARE_EQUAL(3.0, list->DataFetchSize);
            VERIFY_IS_TRUE(list->ReorderMode == xaml_controls::ListViewReorderMode::Disabled);
            VERIFY_IS_TRUE(list->IsMultiSelectCheckBoxEnabled);
            VERIFY_IS_NULL(list->HeaderTemplate);
            VERIFY_IS_NULL(list->FooterTemplate);

            // Typed setter -> identifier read.
            list->DataFetchSize = 7.5;
            VERIFY_ARE_EQUAL(7.5, safe_cast<double>(list->GetValue(LVB::DataFetchSizeProperty)));
            list->ReorderMode = xaml_controls::ListViewReorderMode::Enabled;
            VERIFY_IS_TRUE(safe_cast<xaml_controls::ListViewReorderMode>(list->GetValue(LVB::ReorderModeProperty)) == xaml_controls::ListViewReorderMode::Enabled);
            list->IsMultiSelectCheckBoxEnabled = false;
            VERIFY_IS_FALSE(safe_cast<bool>(list->GetValue(LVB::IsMultiSelectCheckBoxEnabledProperty)));
            auto headerTransitions = ref new xaml_animation::TransitionCollection();
            auto footerTransitions = ref new xaml_animation::TransitionCollection();
            list->HeaderTransitions = headerTransitions;
            list->FooterTransitions = footerTransitions;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(headerTransitions, list->GetValue(LVB::HeaderTransitionsProperty)));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(footerTransitions, list->GetValue(LVB::FooterTransitionsProperty)));

            // Identifier write -> typed getter.
            auto headerTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(L"<DataTemplate " XAML_NAMESPACES L"><Border/></DataTemplate>"));
            auto footerTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(L"<DataTemplate " XAML_NAMESPACES L"><Grid/></DataTemplate>"));
            list->SetValue(LVB::HeaderTemplateProperty, headerTemplate);
            list->SetValue(LVB::FooterTemplateProperty, footerTemplate);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(headerTemplate, list->HeaderTemplate));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(footerTemplate, list->FooterTemplate));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(headerTransitions, list->HeaderTransitions));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(footerTransitions, list->FooterTransitions));
            list->SetValue(LVB::DataFetchSizeProperty, 2.0);
            VERIFY_ARE_EQUAL(2.0, list->DataFetchSize);
            list->SetValue(LVB::ReorderModeProperty, xaml_controls::ListViewReorderMode::Disabled);
            VERIFY_IS_TRUE(list->ReorderMode == xaml_controls::ListViewReorderMode::Disabled);

            // Boolean properties: flip each through its identifier and check only that typed property changed.
            struct BoolProperty
            {
                const wchar_t* name;
                xaml::DependencyProperty^ property;
                std::function<bool()> get;
            };
            const BoolProperty boolProperties[] =
            {
                { L"IsSwipeEnabled", LVB::IsSwipeEnabledProperty, [list]() { return list->IsSwipeEnabled; } },
                { L"CanDragItems", LVB::CanDragItemsProperty, [list]() { return list->CanDragItems; } },
                { L"IsItemClickEnabled", LVB::IsItemClickEnabledProperty, [list]() { return list->IsItemClickEnabled; } },
                { L"ShowsScrollingPlaceholders", LVB::ShowsScrollingPlaceholdersProperty, [list]() { return list->ShowsScrollingPlaceholders; } },
                { L"IsMultiSelectCheckBoxEnabled", LVB::IsMultiSelectCheckBoxEnabledProperty, [list]() { return list->IsMultiSelectCheckBoxEnabled; } },
                { L"SingleSelectionFollowsFocus", LVB::SingleSelectionFollowsFocusProperty, [list]() { return list->SingleSelectionFollowsFocus; } },
                { L"IsActiveView", LVB::IsActiveViewProperty, [list]() { return list->IsActiveView; } },
                { L"IsZoomedInView", LVB::IsZoomedInViewProperty, [list]() { return list->IsZoomedInView; } },
            };
            for (const auto& target : boolProperties)
            {
                VERIFY_IS_NOT_NULL(target.property);
                std::vector<bool> before;
                for (const auto& other : boolProperties)
                {
                    before.push_back(other.get());
                }
                const bool oldValue = target.get();
                VERIFY_ARE_EQUAL(oldValue, safe_cast<bool>(list->GetValue(target.property)));
                list->SetValue(target.property, !oldValue);
                for (size_t i = 0; i < ARRAYSIZE(boolProperties); ++i)
                {
                    const bool expected = (&boolProperties[i] == &target) ? !oldValue : before[i];
                    if (boolProperties[i].get() != expected)
                    {
                        LOG_OUTPUT(L"Setting %s changed %s.", target.name, boolProperties[i].name);
                    }
                    VERIFY_ARE_EQUAL(expected, boolProperties[i].get());
                }
            }

            // Remaining identifiers address their own typed properties.
            list->SetValue(LVB::SelectionModeProperty, xaml_controls::ListViewSelectionMode::Extended);
            VERIFY_IS_TRUE(list->SelectionMode == xaml_controls::ListViewSelectionMode::Extended);
            list->SetValue(LVB::IncrementalLoadingThresholdProperty, 4.0);
            VERIFY_ARE_EQUAL(4.0, list->IncrementalLoadingThreshold);
            list->SetValue(LVB::IncrementalLoadingTriggerProperty, xaml_controls::IncrementalLoadingTrigger::None);
            VERIFY_IS_TRUE(list->IncrementalLoadingTrigger == xaml_controls::IncrementalLoadingTrigger::None);
            VERIFY_ARE_EQUAL(2.0, list->DataFetchSize);
        });
    }

    void ListViewBaseCoverageIntegrationTests::DerivedListViewBaseAndRetemplatedListViewKeepScrolling()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]()
        {
            auto derived = ref new MinimalListViewBase();
            xaml_controls::ListViewBase^ asBase = derived;
            VERIFY_IS_NOT_NULL(asBase);
            VERIFY_IS_NULL(dynamic_cast<xaml_controls::ListView^>(asBase));
            VERIFY_IS_TRUE(asBase->SelectionMode == xaml_controls::ListViewSelectionMode::Single);
            asBase->SelectionMode = xaml_controls::ListViewSelectionMode::Multiple;
            VERIFY_IS_TRUE(safe_cast<xaml_controls::ListViewSelectionMode>(asBase->GetValue(xaml_controls::ListViewBase::SelectionModeProperty)) == xaml_controls::ListViewSelectionMode::Multiple);
            asBase->Items->Append(ref new Platform::String(L"x"));
            VERIFY_ARE_EQUAL(1u, asBase->Items->Size);
            VerifyIidsAreQueryable(derived);

            // The runtime class name is the derived class, not ListViewBase.
            auto className = derived->GetType()->FullName;
            LOG_OUTPUT(L"Derived runtime class: %s", className->Data());
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Microsoft.UI.Xaml.Tests.Controls.ListViewBase.MinimalListViewBase"), className);
        });

        const wchar_t* templateMarkup =
            L"<ControlTemplate " XAML_NAMESPACES L" TargetType='ListView'>"
            L"  <ScrollViewer x:Name='ScrollViewer'><ItemsPresenter/></ScrollViewer>"
            L"</ControlTemplate>";
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'", L""), MakeItems(30));
        xaml_controls::ScrollViewer^ firstScrollViewer = nullptr;
        xaml_controls::ScrollViewer^ secondScrollViewer = nullptr;
        RunOnUIThread([&]()
        {
            list->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(templateMarkup)));
            list->UpdateLayout();
            firstScrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
            VERIFY_IS_NOT_NULL(firstScrollViewer);
            list->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(templateMarkup)));
            list->UpdateLayout();
            secondScrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
            VERIFY_IS_NOT_NULL(secondScrollViewer);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(firstScrollViewer, secondScrollViewer));
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(firstScrollViewer));
            list->ScrollIntoView(list->Items->GetAt(29));
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Offsets: old %f, new %f", firstScrollViewer->VerticalOffset, secondScrollViewer->VerticalOffset);
            // 30 x 40 = 1200 in a 200 viewport: the last item is brought into view by the new ScrollViewer.
            VERIFY_IS_LESS_THAN(std::abs(secondScrollViewer->VerticalOffset - 1000.0), 1.0);
            VERIFY_ARE_EQUAL(0.0, firstScrollViewer->VerticalOffset);
        });
    }

    void ListViewBaseCoverageIntegrationTests::ContainerUpdateBudgetAndConnectedAnimationValidation()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;

        // Highest phase delivered per item; the handler asks for phases 1 and 2 of every container.
        struct PhaseLog
        {
            std::map<std::wstring, unsigned int> maxPhase;
            unsigned int itemsAtLastPhase = 0;
            std::shared_ptr<Event> allPhasesDelivered = std::make_shared<Event>();
            wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^>^ handler;
        };
        auto log = std::make_shared<PhaseLog>();
        std::weak_ptr<PhaseLog> weakLog = log;
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'",
            L"<ListView.ItemTemplate><DataTemplate><Border x:Name='photo' Width='20' Height='20'/></DataTemplate></ListView.ItemTemplate>", false), nullptr);

        RunOnUIThread([&]()
        {
            // A 1 s budget per frame: generous enough that container building always progresses (a budget shorter
            // than the time already spent in a UI tick lets no container work run at all on a slow machine).
            list->SetDesiredContainerUpdateDuration(wf::TimeSpan{ 10000000 });
            log->handler = ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^>(
                [weakLog](xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^ args)
                {
                    auto strongLog = weakLog.lock();
                    if (!strongLog || args->InRecycleQueue)
                    {
                        return;
                    }
                    auto& phase = strongLog->maxPhase[safe_cast<Platform::String^>(args->Item)->Data()];
                    if (args->Phase == 2 && phase < 2 && ++strongLog->itemsAtLastPhase == 5)
                    {
                        strongLog->allPhasesDelivered->Set();
                    }
                    phase = (std::max)(phase, args->Phase);
                    if (args->Phase < 2)
                    {
                        args->RegisterUpdateCallback(args->Phase + 1, strongLog->handler);
                    }
                });
            list->ContainerContentChanging += log->handler;
            list->ItemsSource = MakeItems(5);
        });
        // Bounded: every container reaches phase 2 before the UI thread is asked to go idle.
        const bool delivered = log->allPhasesDelivered->WaitForNoThrow(std::chrono::milliseconds(10000));
        VERIFY_IS_TRUE(delivered);
        if (!delivered)
        {
            RunOnUIThread([&]() { log->handler = nullptr; });
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(5u, static_cast<unsigned int>(log->maxPhase.size()));
            for (const auto& entry : log->maxPhase)
            {
                LOG_OUTPUT(L"%s reached phase %u", entry.first.c_str(), entry.second);
                VERIFY_ARE_EQUAL(2u, entry.second);
            }
            HRESULT hr = S_OK;
            try
            {
                list->PrepareConnectedAnimation(L"key", list->Items->GetAt(0), L"noSuchElement");
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
            log->handler = nullptr;
        });
    }

    void ListViewBaseCoverageIntegrationTests::ListViewBaseAutomationPeerCanBeConstructedAndDerived()
    {
        TestCleanupWrapper cleanup;
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'", L""), MakeItems(3));
        RunOnUIThread([&]()
        {
            auto peer = ref new xaml_automation_peers::ListViewBaseAutomationPeer(list);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(list, peer->Owner));
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Microsoft.UI.Xaml.Automation.Peers.ListViewBaseAutomationPeer"), peer->GetType()->FullName);
            VerifyIidsAreQueryable(peer);
            VERIFY_IS_TRUE(peer->GetAutomationControlType() == xaml_automation_peers::AutomationControlType::List);

            auto namedPeer = ref new NamedListViewBasePeer(list);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"NamedListViewBase"), namedPeer->GetClassName());
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(list, namedPeer->Owner));
            VERIFY_IS_TRUE(namedPeer->GetAutomationControlType() == xaml_automation_peers::AutomationControlType::List);

            DisableErrorReportingScopeGuard errorGuard;
            HRESULT hr = S_OK;
            try
            {
                auto unused = ref new xaml_automation_peers::ListViewBaseAutomationPeer(nullptr);
                (void)unused;
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
        });
    }

    void ListViewBaseCoverageIntegrationTests::BackButtonEndsReorderMode()
    {
        TestCleanupWrapper cleanup;
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200' CanReorderItems='True' AllowDrop='True' ReorderMode='Enabled'", L""), MakeItems(3));
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(list->ReorderMode == xaml_controls::ListViewReorderMode::Enabled);
            VERIFY_IS_TRUE(BackButtonHelper::PressBackButton(list));
            VERIFY_IS_TRUE(list->ReorderMode == xaml_controls::ListViewReorderMode::Disabled);
            VERIFY_ARE_EQUAL(3u, list->Items->Size);
        });
    }

    void ListViewBaseCoverageIntegrationTests::ModifierKeysUpdateSelectionInMultipleAndExtendedModes()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 600));

        // Multiple mode. Focus is moved programmatically here because arrow keys also move the anchor.
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='500' SelectionMode='Multiple'", L""), MakeItems(10));
        FocusContainer(list, 2);
        PressKeys(L"$d$_ctrl#$d$_ #$u$_ #$u$_ctrl");                       // toggle on 2, anchor 2
        VerifySelection(list, L"2");
        FocusContainer(list, 5);
        PressKeys(L"$d$_ctrl#$d$_shift#$d$_ #$u$_ #$u$_shift#$u$_ctrl");     // anchor selected: select 2..5
        VerifySelection(list, L"2,3,4,5");
        PressKeys(L"$d$_ctrl#$d$_ #$u$_ #$u$_ctrl");                       // toggle off 5, anchor 5
        VerifySelection(list, L"2,3,4");
        FocusContainer(list, 1);
        PressKeys(L"$d$_ctrl#$d$_shift#$d$_ #$u$_ #$u$_shift#$u$_ctrl");     // anchor unselected: deselect 1..5
        VerifySelection(list, L"");

        // Multiple mode arrows move focus and the anchor without selecting; Shift+arrow extends from that anchor.
        PressKeys(L"$d$_down#$u$_down#$d$_down#$u$_down");                 // focus and anchor 3
        VerifySelection(list, L"");
        PressKeys(L"$d$_ctrl#$d$_ #$u$_ #$u$_ctrl");                       // toggle on 3
        VerifySelection(list, L"3");
        PressKeys(L"$d$_shift#$d$_down#$u$_down#$d$_down#$u$_down#$u$_shift"); // select 3..5 from the selected anchor
        VerifySelection(list, L"3,4,5");

        // Extended mode.
        list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='500' SelectionMode='Extended'", L""), MakeItems(10));
        FocusContainer(list, 1);
        PressKeys(L"$d$_ #$u$_ ");                                           // single selection, anchor 1
        VerifySelection(list, L"1");
        PressKeys(L"$d$_ctrl#$d$_down#$u$_down#$d$_down#$u$_down#$d$_down#$u$_down#$u$_ctrl"); // focus 4
        VerifySelection(list, L"1");
        PressKeys(L"$d$_shift#$d$_ #$u$_ #$u$_shift");                      // replace with 1..4
        VerifySelection(list, L"1,2,3,4");
        PressKeys(L"$d$_ctrl#$d$_down#$u$_down#$d$_down#$u$_down#$d$_ #$u$_ #$u$_ctrl"); // focus 6, toggle on, anchor 6
        VerifySelection(list, L"1,2,3,4,6");
        PressKeys(L"$d$_ctrl#$d$_down#$u$_down#$d$_down#$u$_down#$d$_shift#$d$_ #$u$_ #$u$_shift#$u$_ctrl"); // add 6..8
        VerifySelection(list, L"1,2,3,4,6,7,8");
        PressKeys(L"$d$_ctrl#$d$_up#$u$_up#$u$_ctrl#$d$_shift#$d$_ #$u$_ #$u$_shift"); // focus 7; Shift+Space replaces with 6..7
        VerifySelection(list, L"6,7");

        // ItemClick from a legacy (StackPanel) panel reports the item, not the container.
        list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='500' SelectionMode='None' IsItemClickEnabled='True'",
            L"<ListView.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>"), MakeItems(4));
        auto clicked = std::make_shared<std::vector<Platform::Object^>>();
        RunOnUIThread([&]()
        {
            list->ItemClick += ref new xaml_controls::ItemClickEventHandler([clicked](Platform::Object^, xaml_controls::ItemClickEventArgs^ args)
            {
                clicked->push_back(args->ClickedItem);
            });
        });
        FocusContainer(list, 2);
        PressKeys(L"$d$_ #$u$_ ");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(clicked->size()));
            if (!clicked->empty())
            {
                VERIFY_ARE_EQUAL(Platform::StringReference(L"i2"), dynamic_cast<Platform::String^>(clicked->at(0)));
            }
            VERIFY_ARE_EQUAL(0u, list->SelectedItems->Size);
        });
    }

    void ListViewBaseCoverageIntegrationTests::SelectionActiveTracksFocusWithSelectedItems()
    {
        TestCleanupWrapper cleanup;
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='300' SelectionMode='Multiple' IsTabStop='True'", L""), MakeItems(5));
        RunOnUIThread([&]()
        {
            list->SelectRange(ref new xaml_data::ItemIndexRange(1, 1));
            list->SelectRange(ref new xaml_data::ItemIndexRange(3, 1));
            // Nothing has focus yet.
            VERIFY_IS_FALSE(xaml_primitives::Selector::GetIsSelectionActive(list));
            VERIFY_ARE_EQUAL(std::wstring(L"1,3"), SelectedIndices(list));
        });

        // The ListView itself receives focus (it is a tab stop here); it hands focus on to an item.
        RunOnUIThread([&]() { VERIFY_IS_TRUE(list->Focus(xaml::FocusState::Keyboard)); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(xaml_primitives::Selector::GetIsSelectionActive(list));
            auto focused = dynamic_cast<xaml_controls::ListViewItem^>(xaml_input::FocusManager::GetFocusedElement(list->XamlRoot));
            VERIFY_IS_NOT_NULL(focused);
            VERIFY_IS_TRUE(focused && ControlHelper::AreSameObject(list, xaml_controls::ItemsControl::ItemsControlFromItemContainer(focused)));
            // Becoming active changes no selection.
            VERIFY_ARE_EQUAL(std::wstring(L"1,3"), SelectedIndices(list));
            VERIFY_IS_TRUE(safe_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(1))->IsSelected);
            VERIFY_IS_TRUE(safe_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(3))->IsSelected);
            VERIFY_IS_FALSE(safe_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(0))->IsSelected);
        });
    }

    void ListViewBaseCoverageIntegrationTests::RemovingOrReplacingAnchorItemRestartsShiftRangeAtFirstItem()
    {
        TestCleanupWrapper cleanup;
        auto items = MakeItems(10);
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='500' SelectionMode='Extended'", L""), items);

        FocusContainer(list, 3);
        PressKeys(L"$d$_ #$u$_ ");                       // select i3, anchor 3
        VerifySelection(list, L"3");
        RunOnUIThread([&]() { items->RemoveAt(3); });    // the anchor item goes away
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(-1, list->SelectedIndex); });
        FocusContainer(list, 5);
        PressKeys(L"$d$_shift#$d$_ #$u$_ #$u$_shift");  // no anchor and no selection: range starts at 0
        VerifySelection(list, L"0,1,2,3,4,5");

        FocusContainer(list, 2);
        PressKeys(L"$d$_ #$u$_ ");                       // select index 2, anchor 2
        VerifySelection(list, L"2");
        RunOnUIThread([&]() { items->SetAt(2, ref new Platform::String(L"replaced")); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(-1, list->SelectedIndex); });
        FocusContainer(list, 4);
        PressKeys(L"$d$_shift#$d$_ #$u$_ #$u$_shift");
        VerifySelection(list, L"0,1,2,3,4");
    }

    void ListViewBaseCoverageIntegrationTests::ControlsPeersAndFactoriesListQueryableInterfaces()
    {
        TestCleanupWrapper cleanup;

        // Must run on the UI thread. Returns the IIDs GetIids reports after checking that each one can be queried.
        auto verifiedIids = [](IInspectable* object)
        {
            ULONG count = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(object->GetIids(&count, &iids));
            auto freeIids = wil::scope_exit([&]() { ::CoTaskMemFree(iids); });
            std::vector<GUID> result(iids, iids + count);
            VERIFY_IS_FALSE(result.empty());
            for (const auto& iid : result)
            {
                Microsoft::WRL::ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(object->QueryInterface(iid, reinterpret_cast<void**>(queried.GetAddressOf())));
            }
            return result;
        };
        auto contains = [](const std::vector<GUID>& iids, const GUID& iid)
        {
            return std::find(iids.begin(), iids.end(), iid) != iids.end();
        };

        RunOnUIThread([&]()
        {
            auto listView = ref new xaml_controls::ListView();
            auto hub = ref new xaml_controls::Hub();
            auto semanticZoom = ref new xaml_controls::SemanticZoom();
            auto scrollBar = ref new xaml_primitives::ScrollBar();
            auto groupStyleSelector = ref new xaml_controls::GroupStyleSelector();

            LOG_OUTPUT(L"Control instances.");
            VERIFY_IS_TRUE(contains(verifiedIids(reinterpret_cast<IInspectable*>(listView)), __uuidof(xaml_controls::ISemanticZoomInformation^)));
            VERIFY_IS_TRUE(contains(verifiedIids(reinterpret_cast<IInspectable*>(hub)), __uuidof(xaml_controls::ISemanticZoomInformation^)));
            verifiedIids(reinterpret_cast<IInspectable*>(semanticZoom));
            verifiedIids(reinterpret_cast<IInspectable*>(scrollBar));
            verifiedIids(reinterpret_cast<IInspectable*>(groupStyleSelector));

            LOG_OUTPUT(L"Automation peers.");
            verifiedIids(reinterpret_cast<IInspectable*>(ref new xaml_automation_peers::ListViewAutomationPeer(listView)));
            verifiedIids(reinterpret_cast<IInspectable*>(ref new xaml_automation_peers::HubAutomationPeer(hub)));
            VERIFY_IS_TRUE(contains(verifiedIids(reinterpret_cast<IInspectable*>(ref new xaml_automation_peers::SemanticZoomAutomationPeer(semanticZoom))),
                __uuidof(Microsoft::UI::Xaml::Automation::Provider::IToggleProvider^)));
            verifiedIids(reinterpret_cast<IInspectable*>(ref new xaml_automation_peers::ScrollBarAutomationPeer(scrollBar)));

            LOG_OUTPUT(L"Activation factories.");
            for (auto className : {
                L"Microsoft.UI.Xaml.Controls.ListViewBase",
                L"Microsoft.UI.Xaml.Controls.Hub",
                L"Microsoft.UI.Xaml.Controls.SemanticZoom",
                L"Microsoft.UI.Xaml.Controls.Primitives.ScrollBar",
                L"Microsoft.UI.Xaml.Controls.GroupStyleSelector",
                L"Microsoft.UI.Xaml.Automation.Peers.ListViewBaseAutomationPeer",
                L"Microsoft.UI.Xaml.Automation.Peers.HubAutomationPeer",
                L"Microsoft.UI.Xaml.Automation.Peers.SemanticZoomAutomationPeer",
                L"Microsoft.UI.Xaml.Automation.Peers.ScrollBarAutomationPeer" })
            {
                LOG_OUTPUT(L"Factory of %s", className);
                Microsoft::WRL::ComPtr<IInspectable> factory;
                VERIFY_SUCCEEDED(::RoGetActivationFactory(
                    Microsoft::WRL::Wrappers::HStringReference(className).Get(),
                    __uuidof(IInspectable),
                    reinterpret_cast<void**>(factory.GetAddressOf())));
                if (factory)
                {
                    verifiedIids(factory.Get());
                }
            }
        });
    }

    void ListViewBaseCoverageIntegrationTests::SemanticZoomInformationMakeVisibleHonorsBoundsAndWaitsForLoad()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 600));
        auto items = MakeItems(20);

        // A horizontal list with 100px items in a 300px viewport: MakeVisible places the item at the requested X.
        auto horizontal = LoadNamed<xaml_controls::ListView>(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <ListView x:Name='list' Width='300' Height='60' Padding='0' BorderThickness='0' HorizontalAlignment='Left' VerticalAlignment='Top'"
            L"            ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Hidden'"
            L"            ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'>"
            L"    <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel Orientation='Horizontal'/></ItemsPanelTemplate></ListView.ItemsPanel>"
            L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
            L"      <Setter Property='Width' Value='100'/><Setter Property='MinWidth' Value='0'/><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/>"
            L"      <Setter Property='Padding' Value='0'/><Setter Property='Margin' Value='0'/>"
            L"    </Style></ListView.ItemContainerStyle>"
            L"  </ListView>"
            L"</Grid>"), items);
        VERIFY_IS_NOT_NULL(horizontal);
        if (!horizontal)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto location = ref new xaml_controls::SemanticZoomLocation();
            location->Item = items->GetAt(8);
            location->Bounds = wf::Rect(100, 0, 100, 40);
            safe_cast<xaml_controls::ISemanticZoomInformation^>(horizontal)->MakeVisible(location);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml::UIElement^>(horizontal->ContainerFromIndex(8));
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                const auto position = container->TransformToVisual(horizontal)->TransformPoint(wf::Point(0, 0));
                LOG_OUTPUT(L"Item 8 is at (%f, %f) in the horizontal list", position.X, position.Y);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(position.X - 100.0f), 1.0f);
            }
        });

        // MakeVisible on a list that has no template yet is deferred until its items panel exists, then the
        // item is scrolled to the top (leading alignment).
        xaml_controls::ListView^ vertical = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            try
            {
                auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ListMarkup(L"Height='200' Padding='0' BorderThickness='0'", L"")));
                vertical = safe_cast<xaml_controls::ListView^>(root->FindName(L"list"));
                vertical->ItemsSource = MakeItems(30, L"v");
                auto location = ref new xaml_controls::SemanticZoomLocation();
                location->Item = vertical->Items->GetAt(15);
                safe_cast<xaml_controls::ISemanticZoomInformation^>(vertical)->MakeVisible(location);
                loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                TestServices::WindowHelper->WindowContent = root;
            }
            catch (Platform::Exception^ e)
            {
                // A failure must fail the test (the Loaded wait times out), not escape the UI-thread callback.
                LOG_OUTPUT(L"Loading the deferred list failed: 0x%08x", e->HResult);
            }
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            auto scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(vertical);
            auto container = dynamic_cast<xaml::UIElement^>(vertical->ContainerFromIndex(15));
            VERIFY_IS_NOT_NULL(scrollViewer);
            VERIFY_IS_NOT_NULL(container);
            if (scrollViewer && container)
            {
                const auto top = container->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
                LOG_OUTPUT(L"Vertical offset %f; item 15 top %f", scrollViewer->VerticalOffset, top);
                VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(top), 1.0f);
            }
        });
    }

    void ListViewBaseCoverageIntegrationTests::GridViewDataItemScrollItemScrollsUnrealizedItemIntoView()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        auto grid = LoadNamed<xaml_controls::GridView>(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <GridView x:Name='list' Width='330' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <GridView.ItemContainerStyle><Style TargetType='GridViewItem'>"
            L"      <Setter Property='Width' Value='100'/><Setter Property='Height' Value='100'/><Setter Property='Margin' Value='0'/>"
            L"    </Style></GridView.ItemContainerStyle>"
            L"    <GridView.ItemsPanel><ItemsPanelTemplate><ItemsWrapGrid Orientation='Horizontal' CacheLength='0'/></ItemsPanelTemplate></GridView.ItemsPanel>"
            L"  </GridView>"
            L"</Grid>"), MakeItems(90));
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        const unsigned int target = 75;

        RunOnUIThread([&]()
        {
            scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(grid);
            VERIFY_IS_NOT_NULL(scrollViewer);
            VERIFY_ARE_EQUAL(0.0, scrollViewer->VerticalOffset);
            VERIFY_IS_NULL(grid->ContainerFromIndex(target));

            auto gridPeer = dynamic_cast<xaml_automation_peers::GridViewAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(grid));
            VERIFY_IS_NOT_NULL(gridPeer);
            auto dataPeer = ref new xaml_automation_peers::GridViewItemDataAutomationPeer(grid->Items->GetAt(target), gridPeer);
            auto scrollItem = dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IScrollItemProvider^>(dataPeer->GetPattern(xaml_automation_peers::PatternInterface::ScrollItem));
            VERIFY_IS_NOT_NULL(scrollItem);
            scrollItem->ScrollIntoView();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Vertical offset after ScrollIntoView: %f", scrollViewer->VerticalOffset);
            VERIFY_IS_GREATER_THAN(scrollViewer->VerticalOffset, 0.0);
            auto container = dynamic_cast<xaml::FrameworkElement^>(grid->ContainerFromIndex(target));
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                // Item 75 is in row 25 (3 per row); it is fully inside the 300 high viewport.
                const auto top = container->TransformToVisual(scrollViewer)->TransformPoint(wf::Point(0, 0)).Y;
                VERIFY_IS_GREATER_THAN_OR_EQUAL(top, -0.5f);
                VERIFY_IS_LESS_THAN_OR_EQUAL(top + 100.0f, static_cast<float>(scrollViewer->ViewportHeight) + 0.5f);
            }
        });
    }

} } } } } }
