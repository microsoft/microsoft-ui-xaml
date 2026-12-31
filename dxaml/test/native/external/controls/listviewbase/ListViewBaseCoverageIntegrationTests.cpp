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
#include <KeyboardInjectionOverride.h>
#include <AutomationClient\AutomationClientManager.h>
#include <AutomationClient\AutomationEventHandler.h>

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

    // ListView that prepares a container when the test asks for it, so that an error comes back to the test. In a layout it
    // ends the process.
    ref class PreparingListView sealed : public xaml_controls::ListView
    {
    public:
        void Prepare(xaml::DependencyObject^ container, Platform::Object^ item)
        {
            xaml_controls::ListView::PrepareContainerForItemOverride(container, item);
        }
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

    // An iterator that fails every call with E_NOINTERFACE.
    ref class NoInterfaceIterator sealed : public wfc::IIterator<Platform::Object^>
    {
    public:
        virtual property Platform::Object^ Current { Platform::Object^ get() { throw ref new Platform::InvalidCastException(); } }
        virtual property bool HasCurrent { bool get() { throw ref new Platform::InvalidCastException(); } }
        virtual bool MoveNext() { throw ref new Platform::InvalidCastException(); }
        virtual unsigned int GetMany(Platform::WriteOnlyArray<Platform::Object^>^) { throw ref new Platform::InvalidCastException(); }
    };

    // An iterable of objects whose iterator does not work.
    ref class NoInterfaceIterable sealed : public wfc::IIterable<Platform::Object^>
    {
    public:
        virtual wfc::IIterator<Platform::Object^>^ First() { return ref new NoInterfaceIterator(); }
    };

    namespace
    {

        // Must run on the UI thread. Returns the IIDs reported by GetIids after verifying that each one can be queried.
        std::vector<GUID> VerifyIidsAreQueryable(IInspectable* inspectable)
        {
            ULONG count = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(inspectable->GetIids(&count, &iids));
            auto freeIids = wil::scope_exit([&]() { ::CoTaskMemFree(iids); });
            VERIFY_IS_GREATER_THAN(count, static_cast<ULONG>(0));
            std::vector<GUID> result(iids, iids + count);
            for (const auto& iid : result)
            {
                Microsoft::WRL::ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(inspectable->QueryInterface(iid, reinterpret_cast<void**>(queried.GetAddressOf())));
            }
            return result;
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
            wf::IAsyncAction^ action = nullptr;
            RunOnUIThread([&]()
            {
                action = xaml_controls::ListViewPersistenceHelper::SetRelativeScrollPositionAsync(list, position,
                    ref new xaml_controls::ListViewKeyToItemHandler([requestedKeys, itemForAnyKey](Platform::String^ key) -> wf::IAsyncOperation<Platform::Object^>^
                    {
                        requestedKeys->push_back(key);
                        return ref new UiThreadObjectOperation(itemForAnyKey);
                    }));
                action->Completed = ref new wf::AsyncActionCompletedHandler([completed](wf::IAsyncAction^, wf::AsyncStatus) { completed->Set(); });
            });
            VERIFY_IS_TRUE(completed->WaitForNoThrow(std::chrono::milliseconds(10000)));
            RunOnUIThread([&]() { VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, action->Status); });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    namespace
    {
        namespace AC = Microsoft::UI::Xaml::Tests::Automation::AutomationClient;
        using ContainerContentChangingHandler = wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^>;

        // Layout-compatible with Windows.Foundation.Point for the internal interfaces below.
        struct PointAbi
        {
            float X;
            float Y;
        };

        // Internal XAML interfaces, declared as generated in dxaml\xcp\dxaml\lib\winrtgeneratedclasses (IGeneratorHost.g.h,
        // ITransitionContextProvider.g.h); they are in no public header. Only the leading methods are
        // declared, and parameters of internal types are declared as opaque pointers.
        MIDL_INTERFACE("e1430e36-404a-4696-9f0f-7654bb708a1b")
        IGeneratorHostPrivate : public IInspectable
        {
        public:
            virtual HRESULT STDMETHODCALLTYPE get_View(_Outptr_result_maybenull_ IInspectable** value) = 0;
            virtual HRESULT STDMETHODCALLTYPE get_CollectionView(_Outptr_result_maybenull_ IInspectable** value) = 0;
            virtual HRESULT STDMETHODCALLTYPE IsItemItsOwnContainer(_In_ IInspectable* item, _Out_ ::boolean* result) = 0;
            virtual HRESULT STDMETHODCALLTYPE GetContainerForItem(_In_ IInspectable* item, _In_opt_ IInspectable* recycledContainer, _Outptr_ IInspectable** container) = 0;
            virtual HRESULT STDMETHODCALLTYPE PrepareItemContainer(_In_ IInspectable* container, _In_ IInspectable* item) = 0;
            virtual HRESULT STDMETHODCALLTYPE ClearContainerForItem(_In_ IInspectable* container, _In_ IInspectable* item) = 0;
            virtual HRESULT STDMETHODCALLTYPE IsHostForItemContainer(_In_ IInspectable* container, _Out_ ::boolean* result) = 0;
            virtual HRESULT STDMETHODCALLTYPE GetGroupStyle(_In_opt_ IInspectable* group, UINT level, _Outptr_result_maybenull_ IInspectable** groupStyle) = 0;
            virtual HRESULT STDMETHODCALLTYPE SetIsGrouping(::boolean isGrouping) = 0;
            virtual HRESULT STDMETHODCALLTYPE GetHeaderForGroup(_In_ IInspectable* group, _Outptr_ IInspectable** container) = 0;
            virtual HRESULT STDMETHODCALLTYPE PrepareGroupContainer(_In_ IInspectable* container, _In_ IInspectable* group) = 0;
            virtual HRESULT STDMETHODCALLTYPE ClearGroupContainerForGroup(_In_ IInspectable* container, _In_opt_ IInspectable* group) = 0;
        };

        MIDL_INTERFACE("fede5b34-83bd-4bd7-9930-02e6a9f48cff")
        ITransitionContextProviderPrivate : public IInspectable
        {
        public:
            virtual HRESULT STDMETHODCALLTYPE GetCurrentTransitionContext(INT layoutTickId, _Out_ uint8_t* context) = 0;
            virtual HRESULT STDMETHODCALLTYPE GetDropOffsetToRoot(_Out_ PointAbi* offset) = 0;
        };

        template <class TInterface>
        wrl::ComPtr<TInterface> QueryPrivate(Platform::Object^ object)
        {
            wrl::ComPtr<TInterface> result;
            if (object)
            {
                (void)reinterpret_cast<IUnknown*>(object)->QueryInterface(__uuidof(TInterface), reinterpret_cast<void**>(result.GetAddressOf()));
            }
            return result;
        }

        // Focus assertions require the test window to be the foreground window.
        void EnsureForegroundWindow()
        {
            if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
            {
                TestServices::WindowHelper->RestoreForegroundWindow();
                TestServices::WindowHelper->WaitForIdle();
            }
        }

        // Must run on the UI thread. Collection index of the focused item container, or -1.
        int FocusedItemIndex(xaml_controls::ListViewBase^ list)
        {
            auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(list->XamlRoot));
            return focused ? list->IndexFromContainer(focused) : -1;
        }

        // Alt+Shift+Down on the given (focused, selected) item: ListView's keyboard reorder.
        void KeyboardReorderDown(xaml_controls::ListView^ list, int index)
        {
            RunOnUIThread([&]() { list->SelectedIndex = index; });
            FocusContainer(list, index);
            {
                KeyboardInjectionIgnoreEventWaitOverride kbdInjectionOverride(KeyboardWaitKind::None);
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_alt#$d$_shift");
            }
            auto releaseModifiers = wil::scope_exit([]()
            {
                try
                {
                    KeyboardInjectionIgnoreEventWaitOverride kbdInjectionOverride(KeyboardWaitKind::None);
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_shift#$u$_alt");
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release Alt+Shift.");
                }
            });
            TestServices::KeyboardHelper->Down();
            TestServices::WindowHelper->WaitForIdle();
        }

        // A UIA property-changed listener (any property-changed listener makes XAML compute drop-effect strings).
        struct UiaPropertyListener
        {
            std::shared_ptr<AC::AutomationClientManager> clientManager;
            wrl::ComPtr<AC::AutomationPropertyChangedHandler<1>> handler;
            std::shared_ptr<Event> changed = std::make_shared<Event>();

            UiaPropertyListener(const wchar_t* elementName, PROPERTYID propertyId)
            {
                AC::UIAElementInfo uiaInfo{};
                uiaInfo.m_Name = elementName;
                UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                {
                    const std::array<PROPERTYID, 1> propertyIds = { propertyId };
                    clientManager = AC::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
                    handler.Attach(new AC::AutomationPropertyChangedHandler<1>(clientManager, changed, TreeScope_Subtree, propertyIds));
                    handler->AttachEventHandler();
                });
                // When the setup is dispatched to the UI thread, a failure there is logged and swallowed, so check what it produced.
                VERIFY_IS_NOT_NULL(clientManager.get());
                VERIFY_IS_NOT_NULL(handler.Get());
            }

            ~UiaPropertyListener()
            {
                try
                {
                    UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                    {
                        if (handler)
                        {
                            handler->RemoveEventHandler();
                        }
                        handler.Reset();
                        clientManager.reset();
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to remove the UIA property-changed handler.");
                }
            }

            UiaPropertyListener(const UiaPropertyListener&) = delete;
            UiaPropertyListener& operator=(const UiaPropertyListener&) = delete;
            UiaPropertyListener(UiaPropertyListener&&) = delete;
            UiaPropertyListener& operator=(UiaPropertyListener&&) = delete;
        };

        // Shared with the drag event handlers through a shared_ptr so that a late event never touches the test stack.
        struct DragLog
        {
            int starting = 0;
            int completed = 0;
            int dragOvers = 0;
            int focusIndexOnStart = -1;
            bool appendOnDragOver = false;
            Platform::Collections::Vector<Platform::Object^>^ items = nullptr;
            std::shared_ptr<Event> completedEvent = std::make_shared<Event>();
        };

        // Presses the left button on the element, moves the mouse along the path, runs whileHeld (if any) with the
        // button still down over the last point, and releases it at the last point; then waits (bounded) for
        // DragItemsCompleted. The button is released even if a step fails.
        bool DragAlongPath(xaml::FrameworkElement^ pressOn, const std::vector<wf::Point>& path, std::shared_ptr<DragLog> log, const std::function<void()>& whileHeld = nullptr)
        {
            log->completedEvent->Reset();
            const wf::Point releasePoint = path.back();
            bool released = false;
            auto releaseButton = wil::scope_exit([&]()
            {
                if (!released)
                {
                    try
                    {
                        TestServices::InputHelper->MouseButtonUp(releasePoint, test_infra::MouseButton::Left);
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Failed to release the mouse button.");
                    }
                }
            });
            TestServices::InputHelper->MouseButtonDown(pressOn, 0, 0, test_infra::MouseButton::Left);
            for (const auto& point : path)
            {
                TestServices::InputHelper->MoveMouse(point);
                // WaitForIdle also waits for animations, and live reorder keeps animating while the button is down.
                TestServices::WindowHelper->SynchronouslyTickUIThread(10);
            }
            if (whileHeld)
            {
                whileHeld();
            }
            // A last small move at the release point, so the drag has processed the final position before the drop.
            TestServices::InputHelper->MoveMouse(wf::Point(releasePoint.X + 1.0f, releasePoint.Y));
            TestServices::WindowHelper->SynchronouslyTickUIThread(10);
            TestServices::InputHelper->MouseButtonUp(releasePoint, test_infra::MouseButton::Left);
            released = true;
            const bool completed = log->completedEvent->WaitForNoThrow(std::chrono::milliseconds(10000));
            TestServices::WindowHelper->WaitForIdle();
            return completed;
        }

        // Must run on the UI thread. Attaches drag logging (and, while appendOnDragOver is set, appends one item on
        // the first DragOver) to the list.
        void AttachDragLog(
            xaml_controls::ListView^ list,
            std::shared_ptr<DragLog> log,
            SafeEventRegistrationType(xaml_controls::ListViewBase, DragItemsStarting)& startingRegistration,
            SafeEventRegistrationType(xaml_controls::ListViewBase, DragItemsCompleted)& completedRegistration,
            xaml::DragEventHandler^* dragOverHandler)
        {
            std::weak_ptr<DragLog> weakLog = log;
            startingRegistration.Attach(list, ref new xaml_controls::DragItemsStartingEventHandler([weakLog](Platform::Object^ sender, xaml_controls::DragItemsStartingEventArgs^)
            {
                auto strongLog = weakLog.lock();
                if (!strongLog)
                {
                    return;
                }
                ++strongLog->starting;
                // Keep keyboard focus on the item it was on, so the reorder has to track a focused item that is not dragged.
                auto senderList = dynamic_cast<xaml_controls::ListView^>(sender);
                auto focusTarget = senderList && strongLog->focusIndexOnStart >= 0 ? dynamic_cast<xaml_controls::Control^>(senderList->ContainerFromIndex(strongLog->focusIndexOnStart)) : nullptr;
                if (focusTarget)
                {
                    focusTarget->Focus(xaml::FocusState::Keyboard);
                }
            }));
            completedRegistration.Attach(list, ref new wf::TypedEventHandler<xaml_controls::ListViewBase^, xaml_controls::DragItemsCompletedEventArgs^>(
                [weakLog](xaml_controls::ListViewBase^, xaml_controls::DragItemsCompletedEventArgs^)
            {
                auto strongLog = weakLog.lock();
                if (strongLog)
                {
                    ++strongLog->completed;
                    strongLog->completedEvent->Set();
                }
            }));
            *dragOverHandler = ref new xaml::DragEventHandler([weakLog](Platform::Object^, xaml::DragEventArgs^)
            {
                auto strongLog = weakLog.lock();
                if (!strongLog)
                {
                    return;
                }
                ++strongLog->dragOvers;
                if (strongLog->appendOnDragOver && strongLog->items)
                {
                    strongLog->appendOnDragOver = false;
                    strongLog->items->Append(ref new Platform::String(L"appended"));
                }
            });
            list->AddHandler(xaml::UIElement::DragOverEvent, *dragOverHandler, true /*handledEventsToo*/);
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
            VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(derived));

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

    void ListViewBaseCoverageIntegrationTests::DisplayMemberPathWithItemTemplateHasHelpfulError()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]()
        {
            auto list = ref new PreparingListView();
            const wchar_t* expected = L"DisplayMemberPath cannot be used together with ItemTemplate or ItemTemplateSelector. "
                L"Clear DisplayMemberPath, or clear both ItemTemplate and ItemTemplateSelector.";

            // The message of the error that comes when the list prepares a container. Empty if there is none.
            auto prepareError = [&]() -> std::wstring
            {
                try
                {
                    list->Prepare(ref new xaml_controls::ListViewItem(), ref new Platform::String(L"item"));
                }
                catch (Platform::Exception^ exception)
                {
                    VERIFY_ARE_EQUAL(E_UNEXPECTED, exception->HResult);
                    const std::wstring message = exception->Message ? exception->Message->Data() : L"(null)";
                    LOG_OUTPUT(L"Error message: \"%s\"", message.c_str());
                    return message;
                }
                return std::wstring();
            };

            // The test holds the template, because a list outside of a window doesn't.
            auto itemTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(L"<DataTemplate " XAML_NAMESPACES L"><TextBlock/></DataTemplate>"));

            // Setting the second property is no error yet: an app can set the new one before it clears the old one.
            list->DisplayMemberPath = L"Name";
            list->ItemTemplate = itemTemplate;
            VERIFY_IS_TRUE(prepareError().find(expected) != std::wstring::npos, L"The message names DisplayMemberPath and ItemTemplate");
            list->DisplayMemberPath = nullptr;
            VERIFY_IS_TRUE(prepareError().empty(), L"ItemTemplate alone works");

            list->ItemTemplate = nullptr;
            list->ItemTemplateSelector = ref new xaml_controls::DataTemplateSelector();
            list->DisplayMemberPath = L"Name";
            VERIFY_IS_TRUE(prepareError().find(expected) != std::wstring::npos, L"The message names DisplayMemberPath and ItemTemplateSelector");
            list->ItemTemplateSelector = nullptr;
            VERIFY_IS_TRUE(prepareError().empty(), L"DisplayMemberPath alone works");

            // With all three set, clearing only one of the template properties is not enough.
            list->ItemTemplate = itemTemplate;
            list->ItemTemplateSelector = ref new xaml_controls::DataTemplateSelector();
            VERIFY_IS_TRUE(prepareError().find(expected) != std::wstring::npos, L"All three are set");
            list->ItemTemplate = nullptr;
            VERIFY_IS_TRUE(prepareError().find(expected) != std::wstring::npos, L"ItemTemplateSelector is still set");
            list->ItemTemplateSelector = nullptr;
            VERIFY_IS_TRUE(prepareError().empty(), L"Clearing both template properties works");

            list->ItemTemplate = itemTemplate;
            list->ItemTemplateSelector = ref new xaml_controls::DataTemplateSelector();
            list->DisplayMemberPath = nullptr;
            VERIFY_IS_TRUE(prepareError().empty(), L"Clearing only DisplayMemberPath works");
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
            VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(peer));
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
        // Focus assertions require the test window to be the foreground window.
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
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
            VERIFY_IS_TRUE(contains(VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(listView)), __uuidof(xaml_controls::ISemanticZoomInformation^)));
            VERIFY_IS_TRUE(contains(VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(hub)), __uuidof(xaml_controls::ISemanticZoomInformation^)));
            VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(semanticZoom));
            VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(scrollBar));
            VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(groupStyleSelector));

            LOG_OUTPUT(L"Automation peers.");
            VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(ref new xaml_automation_peers::ListViewAutomationPeer(listView)));
            VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(ref new xaml_automation_peers::HubAutomationPeer(hub)));
            VERIFY_IS_TRUE(contains(VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(ref new xaml_automation_peers::SemanticZoomAutomationPeer(semanticZoom))),
                __uuidof(Microsoft::UI::Xaml::Automation::Provider::IToggleProvider^)));
            VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(ref new xaml_automation_peers::ScrollBarAutomationPeer(scrollBar)));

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
                    VerifyIidsAreQueryable(factory.Get());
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

    void ListViewBaseCoverageIntegrationTests::InternalItemsInterfacesAndUnsupportedViewSourceSweep()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorGuard;
        auto items = MakeItems(3);
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'", L""), items);

        struct Row
        {
            const wchar_t* name;
            HRESULT expected;
            std::function<HRESULT()> call;
        };
        struct Result
        {
            std::wstring name;
            HRESULT expected;
            HRESULT actual;
        };
        std::vector<Result> results;

        RunOnUIThread([&]()
        {
            auto container = list->ContainerFromIndex(0);
            auto hub = ref new xaml_controls::Hub();
            auto hubSection = ref new xaml_controls::HubSection();
            auto hubHost = QueryPrivate<IGeneratorHostPrivate>(hub);
            VERIFY_IS_NOT_NULL(container);
            VERIFY_IS_NOT_NULL(hubHost.Get());
            if (!container || !hubHost)
            {
                return;
            }
            auto sectionAsInspectable = reinterpret_cast<IInspectable*>(hubSection);

            const std::vector<Row> rows =
            {
                { L"ListViewItem.ITransitionContextProvider.GetDropOffsetToRoot", S_OK, [&]()
                    {
                        auto provider = QueryPrivate<ITransitionContextProviderPrivate>(container);
                        PointAbi offset{ -1.0f, -1.0f };
                        return provider ? provider->GetDropOffsetToRoot(&offset) : E_NOINTERFACE;
                    } },
                { L"Hub.IGeneratorHost.GetContainerForItem", E_NOTIMPL, [&]()
                    {
                        wrl::ComPtr<IInspectable> result;
                        return hubHost->GetContainerForItem(sectionAsInspectable, nullptr, &result);
                    } },
                { L"Hub.IGeneratorHost.IsHostForItemContainer", E_NOTIMPL, [&]()
                    {
                        ::boolean isHost = false;
                        return hubHost->IsHostForItemContainer(sectionAsInspectable, &isHost);
                    } },
                { L"Hub.IGeneratorHost.GetHeaderForGroup", E_NOTIMPL, [&]()
                    {
                        wrl::ComPtr<IInspectable> result;
                        return hubHost->GetHeaderForGroup(sectionAsInspectable, &result);
                    } },
                { L"Hub.IGeneratorHost.PrepareGroupContainer", E_NOTIMPL, [&]()
                    {
                        return hubHost->PrepareGroupContainer(sectionAsInspectable, nullptr);
                    } },
                { L"Hub.IGeneratorHost.ClearGroupContainerForGroup", E_NOTIMPL, [&]()
                    {
                        return hubHost->ClearGroupContainerForGroup(sectionAsInspectable, nullptr);
                    } },
                { L"CollectionViewSource.Source=IterableWithoutWorkingIterator", E_INVALIDARG, [&]()
                    {
                        // An iterable whose iterator answers E_NOINTERFACE (like a CLR-provided iterable) and that is not
                        // a bindable iterable either: no collection view can be created for it.
                        auto cvs = ref new xaml_data::CollectionViewSource();
                        cvs->Source = ref new NoInterfaceIterable();
                        return S_OK;
                    } },
            };

            for (const auto& row : rows)
            {
                HRESULT hr = S_OK;
                try
                {
                    hr = row.call();
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                catch (...)
                {
                    hr = E_FAIL;
                }
                results.push_back({ row.name, row.expected, hr });
            }
        });

        VERIFY_ARE_EQUAL(7u, static_cast<unsigned int>(results.size()));
        for (const auto& result : results)
        {
            LOG_OUTPUT(L"%s: 0x%08x (expected 0x%08x)", result.name.c_str(), result.actual, result.expected);
            VERIFY_ARE_EQUAL(result.expected, result.actual);
        }
    }

    void ListViewBaseCoverageIntegrationTests::ContainerContentChangingRecycleRegistrationAndLowerPhase()
    {
        TestCleanupWrapper cleanup;

        // Part 1: the app asks for another phase for every container that enters the recycle queue.
        struct RecycleLog
        {
            int recycled = 0;
            int registered = 0;
            ContainerContentChangingHandler^ handler;
        };
        auto recycleLog = std::make_shared<RecycleLog>();
        std::weak_ptr<RecycleLog> weakRecycleLog = recycleLog;
        auto items = MakeItems(4);
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'", L""), nullptr);
        RunOnUIThread([&]()
        {
            recycleLog->handler = ref new ContainerContentChangingHandler(
                [weakRecycleLog](xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^ args)
                {
                    auto strongLog = weakRecycleLog.lock();
                    if (!strongLog || !args->InRecycleQueue)
                    {
                        return;
                    }
                    ++strongLog->recycled;
                    if (strongLog->registered < 4)
                    {
                        ++strongLog->registered;
                        args->RegisterUpdateCallback(strongLog->handler);
                    }
                });
            list->ContainerContentChanging += recycleLog->handler;
            list->ItemsSource = items;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { items->RemoveAt(0); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { items->Clear(); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Recycled containers reported: %d, callbacks registered: %d", recycleLog->recycled, recycleLog->registered);
            VERIFY_IS_GREATER_THAN(recycleLog->registered, 0);
            VERIFY_ARE_EQUAL(0u, list->Items->Size);
            recycleLog->handler = nullptr;
        });

        // Part 2: even items ask for phase 3 and then, from phase 3, for the lower phase 2; odd items ask for phase 1.
        struct PhaseLog
        {
            std::map<std::wstring, std::wstring> phases;
            int finished = 0;
            std::shared_ptr<Event> allFinished = std::make_shared<Event>();
            ContainerContentChangingHandler^ handler;
        };
        auto phaseLog = std::make_shared<PhaseLog>();
        std::weak_ptr<PhaseLog> weakPhaseLog = phaseLog;
        auto list2 = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'", L""), nullptr);
        RunOnUIThread([&]()
        {
            phaseLog->handler = ref new ContainerContentChangingHandler(
                [weakPhaseLog](xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^ args)
                {
                    auto strongLog = weakPhaseLog.lock();
                    if (!strongLog || args->InRecycleQueue)
                    {
                        return;
                    }
                    const std::wstring item = safe_cast<Platform::String^>(args->Item)->Data();
                    auto& sequence = strongLog->phases[item];
                    sequence += (sequence.empty() ? L"" : L",") + std::to_wstring(args->Phase);
                    const bool isEven = (_wtoi(item.c_str() + 1) % 2) == 0;
                    if (args->Phase == 0)
                    {
                        args->RegisterUpdateCallback(isEven ? 3u : 1u, strongLog->handler);
                    }
                    else if (args->Phase == 3)
                    {
                        args->RegisterUpdateCallback(2u, strongLog->handler);
                    }
                    else if (++strongLog->finished == 4)
                    {
                        strongLog->allFinished->Set();
                    }
                });
            list2->ContainerContentChanging += phaseLog->handler;
            list2->ItemsSource = MakeItems(4);
        });
        const bool finished = phaseLog->allFinished->WaitForNoThrow(std::chrono::milliseconds(10000));
        VERIFY_IS_TRUE(finished);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            for (const auto& entry : phaseLog->phases)
            {
                LOG_OUTPUT(L"%s phases: %s", entry.first.c_str(), entry.second.c_str());
            }
            if (finished)
            {
                VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(phaseLog->phases.size()));
                VERIFY_ARE_EQUAL(std::wstring(L"0,3,2"), phaseLog->phases[L"i0"]);
                VERIFY_ARE_EQUAL(std::wstring(L"0,1"), phaseLog->phases[L"i1"]);
                VERIFY_ARE_EQUAL(std::wstring(L"0,3,2"), phaseLog->phases[L"i2"]);
                VERIFY_ARE_EQUAL(std::wstring(L"0,1"), phaseLog->phases[L"i3"]);
            }
            phaseLog->handler = nullptr;
        });

        // Part 3: insertion indexes asked for while Items.Clear() recycles the still-realized containers one by one
        // (the panel already has no items but still has valid containers).
        struct InsertionLog
        {
            bool armed = false;
            bool probed = false;
            HRESULT result = E_PENDING;
            int first = -2;
            int second = -2;
            ContainerContentChangingHandler^ handler;
        };
        auto insertionLog = std::make_shared<InsertionLog>();
        std::weak_ptr<InsertionLog> weakInsertionLog = insertionLog;
        auto items3 = MakeItems(5);
        auto list3 = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='300'", L""), items3);
        RunOnUIThread([&]()
        {
            insertionLog->handler = ref new ContainerContentChangingHandler(
                [weakInsertionLog](xaml_controls::ListViewBase^ sender, xaml_controls::ContainerContentChangingEventArgs^ args)
                {
                    auto strongLog = weakInsertionLog.lock();
                    if (!strongLog || !strongLog->armed || strongLog->probed || !args->InRecycleQueue)
                    {
                        return;
                    }
                    strongLog->probed = true;
                    try
                    {
                        safe_cast<xaml_controls::IInsertionPanel^>(sender->ItemsPanelRoot)->GetInsertionIndexes(wf::Point(10, 10), &strongLog->first, &strongLog->second);
                        strongLog->result = S_OK;
                    }
                    catch (Platform::Exception^ e)
                    {
                        strongLog->result = e->HResult;
                    }
                });
            list3->ContainerContentChanging += insertionLog->handler;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            insertionLog->armed = true;
            items3->Clear();
            insertionLog->armed = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Insertion indexes during the clear: probed %d, 0x%08x, first=%d second=%d",
                insertionLog->probed, insertionLog->result, insertionLog->first, insertionLog->second);
            VERIFY_IS_TRUE(insertionLog->probed);
            VERIFY_ARE_EQUAL(S_OK, insertionLog->result);
            VERIFY_ARE_EQUAL(0u, list3->Items->Size);
            insertionLog->handler = nullptr;
        });

        // Part 4: from the first phase-1 callback the app removes the last item. The build pass has not fetched that
        // position yet, so it finds no container there and skips it.
        struct RemovalLog
        {
            bool removed = false;
            HRESULT removeResult = E_PENDING;
            int phase1Calls = 0;
            std::shared_ptr<Event> fiveCalls = std::make_shared<Event>();
            Platform::Collections::Vector<Platform::Object^>^ items;
            ContainerContentChangingHandler^ handler;
        };
        auto removalLog = std::make_shared<RemovalLog>();
        std::weak_ptr<RemovalLog> weakRemovalLog = removalLog;
        removalLog->items = MakeItems(6);
        auto list4 = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='400' ShowsScrollingPlaceholders='False'", L""), nullptr);
        RunOnUIThread([&]()
        {
            removalLog->handler = ref new ContainerContentChangingHandler(
                [weakRemovalLog](xaml_controls::ListViewBase^, xaml_controls::ContainerContentChangingEventArgs^ args)
                {
                    auto strongLog = weakRemovalLog.lock();
                    if (!strongLog || args->InRecycleQueue)
                    {
                        return;
                    }
                    if (args->Phase == 0)
                    {
                        args->RegisterUpdateCallback(1u, strongLog->handler);
                        return;
                    }
                    if (!strongLog->removed)
                    {
                        strongLog->removed = true;
                        try
                        {
                            strongLog->items->RemoveAt(strongLog->items->Size - 1);
                            strongLog->removeResult = S_OK;
                        }
                        catch (Platform::Exception^ e)
                        {
                            strongLog->removeResult = e->HResult;
                        }
                    }
                    if (++strongLog->phase1Calls == 5)
                    {
                        strongLog->fiveCalls->Set();
                    }
                });
            list4->ContainerContentChanging += removalLog->handler;
            // A one-second budget keeps the whole phase-1 pass in one build call.
            list4->SetDesiredContainerUpdateDuration(wf::TimeSpan{ 10000000 });
            list4->ItemsSource = removalLog->items;
        });
        const bool removalPassDone = removalLog->fiveCalls->WaitForNoThrow(std::chrono::milliseconds(10000));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Last item removed from the first phase-1 callback: %d (0x%08x); phase-1 callbacks: %d; items left: %u",
                removalLog->removed, removalLog->removeResult, removalLog->phase1Calls, list4->Items->Size);
            VERIFY_IS_TRUE(removalPassDone);
            VERIFY_ARE_EQUAL(S_OK, removalLog->removeResult);
            VERIFY_ARE_EQUAL(5, removalLog->phase1Calls);
            VERIFY_ARE_EQUAL(5u, list4->Items->Size);
            for (int i = 0; i < 5; ++i)
            {
                VERIFY_IS_NOT_NULL(list4->ContainerFromIndex(i));
            }
            removalLog->handler = nullptr;
            removalLog->items = nullptr;
        });

        // Part 5: after a jump, the phase-1 callback of the first visible container scrolls far away and updates the
        // layout. All containers are recycled and prepared again (as placeholders) for the new window, including the one
        // whose callback is running.
        struct JumpLog
        {
            bool armed = false;
            bool jumped = false;
            HRESULT jumpResult = E_PENDING;
            int phase1Calls = 0;
            Platform::Object^ target;
            ContainerContentChangingHandler^ handler;
        };
        auto jumpLog = std::make_shared<JumpLog>();
        std::weak_ptr<JumpLog> weakJumpLog = jumpLog;
        auto items5 = MakeItems(100);
        jumpLog->target = items5->GetAt(60);
        auto list5 = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='210'",
            L"<ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel CacheLength='0'/></ItemsPanelTemplate></ListView.ItemsPanel>"), items5);
        xaml_controls::ScrollViewer^ viewer5 = nullptr;
        RunOnUIThread([&]()
        {
            viewer5 = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list5);
            jumpLog->handler = ref new ContainerContentChangingHandler(
                [weakJumpLog](xaml_controls::ListViewBase^ sender, xaml_controls::ContainerContentChangingEventArgs^ args)
                {
                    auto strongLog = weakJumpLog.lock();
                    if (!strongLog || args->InRecycleQueue)
                    {
                        return;
                    }
                    if (args->Phase == 0)
                    {
                        args->RegisterUpdateCallback(1u, strongLog->handler);
                        return;
                    }
                    ++strongLog->phase1Calls;
                    if (strongLog->armed && !strongLog->jumped)
                    {
                        strongLog->jumped = true;
                        try
                        {
                            sender->ScrollIntoView(strongLog->target);
                            sender->UpdateLayout();
                            strongLog->jumpResult = S_OK;
                        }
                        catch (Platform::Exception^ e)
                        {
                            strongLog->jumpResult = e->HResult;
                        }
                    }
                });
            list5->ContainerContentChanging += jumpLog->handler;
            list5->SetDesiredContainerUpdateDuration(wf::TimeSpan{ 10000000 });
        });
        VERIFY_IS_NOT_NULL(viewer5);
        RunOnUIThread([&]()
        {
            jumpLog->armed = true;
            viewer5->ChangeView(nullptr, 1000.0, nullptr, true /*disableAnimation*/);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            jumpLog->armed = false;
            LOG_OUTPUT(L"Jump from a phase-1 callback: %d (0x%08x); phase-1 callbacks: %d; offset %.1f; item 60 realized %d",
                jumpLog->jumped, jumpLog->jumpResult, jumpLog->phase1Calls, viewer5->VerticalOffset, list5->ContainerFromIndex(60) != nullptr);
            VERIFY_IS_TRUE(jumpLog->jumped);
            VERIFY_ARE_EQUAL(S_OK, jumpLog->jumpResult);
            VERIFY_IS_NOT_NULL(list5->ContainerFromIndex(60));
            VERIFY_ARE_EQUAL(100u, list5->Items->Size);
            jumpLog->handler = nullptr;
            jumpLog->target = nullptr;
        });
    }

    void ListViewBaseCoverageIntegrationTests::KeyboardAndGamepadNavigationEdgeCases()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        LOG_OUTPUT(L"Tab from an element of a ListView template that has no ItemsPresenter (TabNavigation Local).");
        {
            auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='100' TabNavigation='Local'",
                L"<ListView.Template><ControlTemplate TargetType='ListView'><Border><Button x:Name='inner' Content='inner'/></Border></ControlTemplate></ListView.Template>"), MakeItems(3));
            xaml_controls::Button^ inner = nullptr;
            RunOnUIThread([&]()
            {
                inner = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(list, L"inner"));
                VERIFY_IS_NULL(list->ItemsPanelRoot);
            });
            VERIFY_IS_NOT_NULL(inner);
            if (inner)
            {
                FocusTestHelper::EnsureFocus(inner, xaml::FocusState::Keyboard, 3);
                // A gamepad page key has no items host to navigate in, so focus stays where it is.
                TestServices::KeyboardHelper->GamepadRightTrigger();
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    auto focused = xaml_input::FocusManager::GetFocusedElement(list->XamlRoot);
                    VERIFY_IS_TRUE(ControlHelper::AreSameObject(focused, inner));
                });
                PressKeys(L"$d$_tab#$u$_tab");
                RunOnUIThread([&]()
                {
                    auto focused = dynamic_cast<xaml::FrameworkElement^>(xaml_input::FocusManager::GetFocusedElement(list->XamlRoot));
                    LOG_OUTPUT(L"Focus after Tab: %s", focused && focused->Name ? focused->Name->Data() : L"<none>");
                    VERIFY_IS_NOT_NULL(focused);
                    VERIFY_IS_FALSE(ControlHelper::AreSameObject(focused, inner));
                });
            }
        }

        LOG_OUTPUT(L"Tab into an empty ListView (TabNavigation Local) whose only focusable element is a Button in its Footer.");
        {
            auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='100' TabNavigation='Local'",
                L"<ListView.Footer><Button x:Name='footerButton' Content='footer'/></ListView.Footer>"));
            xaml_controls::Button^ other = nullptr;
            RunOnUIThread([&]()
            {
                other = safe_cast<xaml_controls::Button^>(list->FindName(L"other"));
                VERIFY_ARE_EQUAL(0u, list->Items->Size);
            });
            FocusTestHelper::EnsureFocus(other, xaml::FocusState::Keyboard, 3);
            PressKeys(L"$d$_tab#$u$_tab");
            RunOnUIThread([&]()
            {
                auto focused = dynamic_cast<xaml::FrameworkElement^>(xaml_input::FocusManager::GetFocusedElement(list->XamlRoot));
                LOG_OUTPUT(L"Focus after Tab: %s", focused && focused->Name ? focused->Name->Data() : L"<none>");
                VERIFY_IS_NOT_NULL(focused);
                VERIFY_ARE_EQUAL(Platform::StringReference(L"footerButton"), focused ? focused->Name : nullptr);
            });
        }

        LOG_OUTPUT(L"Gamepad Up from a focused item that was scrolled out of view.");
        {
            auto items = MakeItems(30);
            auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'", L""), items);
            FocusContainer(list, 0);
            {
                RunOnUIThread([&]() { list->ScrollIntoView(items->GetAt(29)); });
                TestServices::WindowHelper->WaitForIdle();
                int firstVisible = -1;
                RunOnUIThread([&]()
                {
                    auto panel = safe_cast<xaml_controls::ItemsStackPanel^>(list->ItemsPanelRoot);
                    firstVisible = panel->FirstVisibleIndex;
                    VERIFY_ARE_EQUAL(0, FocusedItemIndex(list));
                });
                LOG_OUTPUT(L"First visible item: %d", firstVisible);
                VERIFY_IS_GREATER_THAN(firstVisible, 0);
                TestServices::KeyboardHelper->GamepadDpadUp();
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    const int focusedIndex = FocusedItemIndex(list);
                    LOG_OUTPUT(L"Focused item after gamepad Up: %d", focusedIndex);
                    VERIFY_ARE_EQUAL(firstVisible, focusedIndex);
                });
            }
        }

        LOG_OUTPUT(L"Gamepad Up from the first item into a Hyperlink of the ListView Header.");
        {
            auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='300'",
                L"<ListView.Header><TextBlock x:Name='headerText'><Hyperlink x:Name='link'>header link</Hyperlink></TextBlock></ListView.Header>"), MakeItems(5));
            FocusContainer(list, 0);
            TestServices::KeyboardHelper->GamepadDpadUp();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto focused = xaml_input::FocusManager::GetFocusedElement(list->XamlRoot);
                LOG_OUTPUT(L"Focus after gamepad Up: %s", focused ? focused->GetType()->FullName->Data() : L"<none>");
                VERIFY_IS_NOT_NULL(dynamic_cast<Microsoft::UI::Xaml::Documents::Hyperlink^>(focused));
            });
        }
    }

    void ListViewBaseCoverageIntegrationTests::UiaDropTargetEffectAndItemPeerRelease()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto namedItems = MakeItems(4);
        auto unnamedItems = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int i = 0; i < 4; ++i)
        {
            // A PropertySet has no string form, so its item peer has no name.
            unnamedItems->Append(ref new ::Windows::Foundation::Collections::PropertySet());
        }
        auto firstUnnamed = unnamedItems->GetAt(0);
        auto list = LoadNamed<xaml_controls::ListView>(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <StackPanel>"
            L"    <ListView x:Name='list' AutomationProperties.Name='reorderList' Width='300' Height='170' CanReorderItems='True' AllowDrop='True' CanDragItems='True'>"
            L"      <ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/></Style></ListView.ItemContainerStyle>"
            L"    </ListView>"
            L"    <ListView x:Name='unnamedList' AutomationProperties.Name='unnamedList' Width='300' Height='170' CanReorderItems='True' AllowDrop='True'>"
            L"      <ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/></Style></ListView.ItemContainerStyle>"
            L"      <ListView.ItemTemplate><DataTemplate><Border Width='20' Height='20'/></DataTemplate></ListView.ItemTemplate>"
            L"    </ListView>"
            L"    <ListView x:Name='rawList' AutomationProperties.Name='rawList' Width='300' Height='170' SelectionMode='None'>"
            L"      <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
            L"        <Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/><Setter Property='AutomationProperties.AccessibilityView' Value='Raw'/>"
            L"      </Style></ListView.ItemContainerStyle>"
            L"      <ListView.ItemTemplate><DataTemplate><Button Content='{Binding}'/></DataTemplate></ListView.ItemTemplate>"
            L"    </ListView>"
            L"  </StackPanel>"
            L"</Grid>"), namedItems);
        xaml_controls::ListView^ unnamedList = nullptr;
        RunOnUIThread([&]()
        {
            unnamedList = safe_cast<xaml_controls::ListView^>(list->FindName(L"unnamedList"));
            unnamedList->ItemsSource = unnamedItems;
            safe_cast<xaml_controls::ListView^>(list->FindName(L"rawList"))->ItemsSource = MakeItems(3, L"raw");
        });
        TestServices::WindowHelper->WaitForIdle();

        {
            UiaPropertyListener listener(L"reorderList", UIA_DropTargetDropTargetEffectPropertyId);
            if (!listener.clientManager || !listener.handler)
            {
                return;
            }
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Keyboard reorder of a named item.");
            KeyboardReorderDown(list, 0);
            const bool effectChanged = listener.changed->WaitForNoThrow(std::chrono::milliseconds(5000));
            LOG_OUTPUT(L"Drop-target effect change seen by the UIA client: %d", effectChanged);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(Platform::StringReference(L"i1"), safe_cast<Platform::String^>(namedItems->GetAt(0)));
                VERIFY_ARE_EQUAL(Platform::StringReference(L"i0"), safe_cast<Platform::String^>(namedItems->GetAt(1)));

                // The moved item's drag provider: no drag is in progress, so no items are grabbed.
                auto container = safe_cast<xaml::UIElement^>(list->ContainerFromIndex(1));
                auto drag = dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IDragProvider^>(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(container));
                VERIFY_IS_NOT_NULL(drag);
                if (drag)
                {
                    auto grabbed = drag->GetGrabbedItems();
                    VERIFY_ARE_EQUAL(0u, grabbed ? grabbed->Length : 0u);
                }
            });

            LOG_OUTPUT(L"Keyboard reorder of an item whose peer has no name.");
            KeyboardReorderDown(unnamedList, 0);
            RunOnUIThread([&]()
            {
                unsigned int index = 0;
                VERIFY_IS_TRUE(unnamedItems->IndexOf(firstUnnamed, &index));
                VERIFY_ARE_EQUAL(1u, index);
            });
        }

        LOG_OUTPUT(L"A UIA client walks and releases the item peers of a list whose containers are Raw with a focusable child.");
        int childCount = -1;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            AC::UIAElementInfo uiaInfo{};
            uiaInfo.m_Name = L"rawList";
            auto clientManager = AC::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
            wrl::ComPtr<IUIAutomation> automation;
            wrl::ComPtr<IUIAutomationElement> listElement;
            wrl::ComPtr<IUIAutomationCondition> trueCondition;
            wrl::ComPtr<IUIAutomationElementArray> children;
            clientManager->GetAutomation(&automation);
            clientManager->GetCurrentUIAutomationElement(&listElement);
            if (automation && listElement &&
                SUCCEEDED(automation->CreateTrueCondition(&trueCondition)) &&
                SUCCEEDED(listElement->FindAll(TreeScope_Children, trueCondition.Get(), &children)) && children)
            {
                int length = 0;
                VERIFY_SUCCEEDED(children->get_Length(&length));
                childCount = length;
                for (int i = 0; i < length; ++i)
                {
                    wrl::ComPtr<IUIAutomationElement> child;
                    if (SUCCEEDED(children->GetElement(i, &child)) && child)
                    {
                        BSTR name = nullptr;
                        if (SUCCEEDED(child->get_CurrentName(&name)))
                        {
                            ::SysFreeString(name);
                        }
                    }
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"Children of the Raw-container list seen by the UIA client: %d", childCount);
        VERIFY_ARE_EQUAL(3, childCount);
    }

    void ListViewBaseCoverageIntegrationTests::PendingScrollIntoViewSuppliesTabStopCandidate()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        // 0: plain list, item target; 1: grouped list, item target; 2: grouped list, group target (the panel's
        // candidate is then that group's header).
        for (int mode = 0; mode <= 2; ++mode)
        {
            const bool grouped = mode >= 1;
            LOG_OUTPUT(L"Tab right after ScrollIntoView(%s) into a %s list.", mode == 2 ? L"group" : L"item", grouped ? L"grouped" : L"plain");
            Platform::Collections::Vector<Platform::Object^>^ groups = nullptr;
            Platform::Object^ target = nullptr;
            xaml_controls::ListView^ list = nullptr;
            xaml_data::CollectionViewSource^ cvs = nullptr;
            if (grouped)
            {
                groups = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int g = 0; g < 6; ++g)
                {
                    groups->Append(MakeItems(5, (L"g" + std::to_wstring(g) + L"i").c_str()));
                }
                target = safe_cast<Platform::Collections::Vector<Platform::Object^>^>(groups->GetAt(4))->GetAt(2);
                list = LoadNamed<xaml_controls::ListView>(ref new Platform::String(
                    L"<Grid " XAML_NAMESPACES L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                    L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
                    L"  <StackPanel>"
                    L"    <Button x:Name='other' Content='other'/>"
                    L"    <ListView x:Name='list' ItemsSource='{Binding Source={StaticResource cvs}}' Width='300' Height='200'>"
                    L"      <ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/></Style></ListView.ItemContainerStyle>"
                    L"      <ListView.GroupStyle><GroupStyle><GroupStyle.HeaderTemplate><DataTemplate><Border Height='20'/></DataTemplate></GroupStyle.HeaderTemplate></GroupStyle></ListView.GroupStyle>"
                    L"    </ListView>"
                    L"  </StackPanel>"
                    L"</Grid>"));
                RunOnUIThread([&]()
                {
                    cvs = safe_cast<xaml_data::CollectionViewSource^>(list->FindName(L"cvs"));
                    cvs->Source = groups;
                });
                TestServices::WindowHelper->WaitForIdle();
                if (mode == 2)
                {
                    RunOnUIThread([&]() { VERIFY_ARE_EQUAL(6u, cvs->View->CollectionGroups->Size); });
                    // ScrollIntoView recognizes a group by its source data (ICollectionViewGroup.Group), not by the
                    // CollectionViewGroup object.
                    target = groups->GetAt(4);
                }
            }
            else
            {
                auto items = MakeItems(30);
                target = items->GetAt(20);
                list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='200'", L""), items);
            }

            xaml_controls::Button^ other = nullptr;
            RunOnUIThread([&]() { other = safe_cast<xaml_controls::Button^>(list->FindName(L"other")); });
            FocusTestHelper::EnsureFocus(other, xaml::FocusState::Keyboard, 3);

            bool moved = false;
            RunOnUIThread([&]()
            {
                // Same UI tick: the scroll is still pending when the ListView is asked for its tab stop.
                list->ScrollIntoView(target);
                auto options = ref new xaml_input::FindNextElementOptions();
                options->SearchRoot = list->XamlRoot->Content;
                moved = xaml_input::FocusManager::TryMoveFocus(xaml_input::FocusNavigationDirection::Next, options);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                const int focusedIndex = FocusedItemIndex(list);
                auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(xaml_input::FocusManager::GetFocusedElement(list->XamlRoot));
                LOG_OUTPUT(L"TryMoveFocus(Next): %d, focused item: %d, group header focused: %d", moved, focusedIndex, header != nullptr);
                VERIFY_IS_TRUE(moved);
                if (mode == 2)
                {
                    VERIFY_IS_TRUE(header != nullptr || focusedIndex >= 0);
                }
                else
                {
                    VERIFY_IS_GREATER_THAN_OR_EQUAL(focusedIndex, 0);
                }
            });
        }

        LOG_OUTPUT(L"ScrollIntoView of the last item from a ViewChanging handler, while the focused first item is outside the new window.");
        {
            auto items = MakeItems(100);
            auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='400'", L""), items);
            FocusContainer(list, 0);
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
            int lastRealized = -1;
            RunOnUIThread([&]()
            {
                scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
                for (unsigned int i = 0; i < items->Size; ++i)
                {
                    if (list->ContainerFromIndex(i))
                    {
                        lastRealized = static_cast<int>(i);
                    }
                }
            });
            LOG_OUTPUT(L"Last realized item at offset 0: %d", lastRealized);
            VERIFY_IS_NOT_NULL(scrollViewer);
            // The jump below must leave items 0 and 1 above the new 400px window while that window still ends inside
            // the last realized item.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(lastRealized, 13);

            // The panel updates its realization window (without the cache) in its own ViewChanging handler, which was
            // registered first; a ScrollIntoView from this later handler runs before the next measure, so the focused
            // item 0 and item 1 are still valid containers outside that window.
            struct ViewChangingLog
            {
                bool armed = false;
                int calls = 0;
                HRESULT result = E_PENDING;
            };
            auto viewChangingLog = std::make_shared<ViewChangingLog>();
            auto viewChangingRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanging);
            Platform::WeakReference weakList(list);
            Platform::Object^ lastItem = items->GetAt(99);
            RunOnUIThread([&]()
            {
                viewChangingRegistration.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangingEventArgs^>(
                    [viewChangingLog, weakList, lastItem](Platform::Object^, xaml_controls::ScrollViewerViewChangingEventArgs^)
                    {
                        if (!viewChangingLog->armed)
                        {
                            return;
                        }
                        viewChangingLog->armed = false;
                        ++viewChangingLog->calls;
                        try
                        {
                            auto strongList = weakList.Resolve<xaml_controls::ListView>();
                            if (strongList)
                            {
                                strongList->ScrollIntoView(lastItem);
                                viewChangingLog->result = S_OK;
                            }
                        }
                        catch (Platform::Exception^ e)
                        {
                            viewChangingLog->result = e->HResult;
                        }
                    }));
            });
            const double jumpOffset = lastRealized * 40.0 + 30.0 - 400.0;
            RunOnUIThread([&]()
            {
                viewChangingLog->armed = true;
                scrollViewer->ChangeView(nullptr, jumpOffset, nullptr, true /*disableAnimation*/);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                viewChangingLog->armed = false;
                LOG_OUTPUT(L"Jump to %.1f: ScrollIntoView from ViewChanging called %d time(s), 0x%08x; offset now %.1f, item 99 realized %d, focused item %d",
                    jumpOffset, viewChangingLog->calls, viewChangingLog->result, scrollViewer->VerticalOffset,
                    list->ContainerFromIndex(99) != nullptr, FocusedItemIndex(list));
                VERIFY_ARE_EQUAL(1, viewChangingLog->calls);
                VERIFY_ARE_EQUAL(S_OK, viewChangingLog->result);
                VERIFY_IS_NOT_NULL(list->ContainerFromIndex(99));
                VERIFY_ARE_EQUAL(100u, list->Items->Size);
            });
            viewChangingRegistration.Detach();
        }
    }

    void ListViewBaseCoverageIntegrationTests::MouseReorderTracksFocusedItemAndItemChangesDuringDrag()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto items = MakeItems(6);
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='300' AutomationProperties.Name='dragList' CanReorderItems='True' AllowDrop='True' CanDragItems='True'", L""), items);
        auto log = std::make_shared<DragLog>();
        log->items = items;
        auto startingRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsStarting);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsCompleted);
        xaml::DragEventHandler^ dragOverHandler = nullptr;
        RunOnUIThread([&]() { AttachDragLog(list, log, startingRegistration, completedRegistration, &dragOverHandler); });
        auto removeDragOverHandler = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (dragOverHandler)
                    {
                        list->RemoveHandler(xaml::UIElement::DragOverEvent, dragOverHandler);
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to remove the DragOver handler.");
            }
        });
        UiaPropertyListener listener(L"dragList", UIA_DropTargetDropTargetEffectPropertyId);
        TestServices::WindowHelper->WaitForIdle();

        auto containerAt = [&](int index)
        {
            xaml::FrameworkElement^ container = nullptr;
            RunOnUIThread([&]() { container = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(index)); });
            VERIFY_IS_NOT_NULL(container);
            return container;
        };

        LOG_OUTPUT(L"Drag item 0 below item 3 while item 1 has keyboard focus.");
        FocusContainer(list, 1);
        log->focusIndexOnStart = 1;
        auto item0 = containerAt(0);
        auto item3 = containerAt(3);
        if (!item0 || !item3)
        {
            return;
        }
        const auto overItem2 = ControlHelper::GetCenterOfElement(containerAt(2));
        const auto belowItem3 = ControlHelper::GetOffsetCenterOfElement(containerAt(4), wf::Point(0, -10));
        VERIFY_IS_TRUE(DragAlongPath(item0, { overItem2, belowItem3 }, log));
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Drags started %d, completed %d; items: %s %s %s %s %s %s", log->starting, log->completed,
                safe_cast<Platform::String^>(items->GetAt(0))->Data(), safe_cast<Platform::String^>(items->GetAt(1))->Data(),
                safe_cast<Platform::String^>(items->GetAt(2))->Data(), safe_cast<Platform::String^>(items->GetAt(3))->Data(),
                safe_cast<Platform::String^>(items->GetAt(4))->Data(), safe_cast<Platform::String^>(items->GetAt(5))->Data());
            VERIFY_ARE_EQUAL(1, log->starting);
            VERIFY_ARE_EQUAL(6u, items->Size);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"i1"), safe_cast<Platform::String^>(items->GetAt(0)));
            int movedIndex = -1;
            for (unsigned int i = 0; i < items->Size; ++i)
            {
                if (safe_cast<Platform::String^>(items->GetAt(i)) == L"i0")
                {
                    movedIndex = static_cast<int>(i);
                }
            }
            VERIFY_IS_GREATER_THAN_OR_EQUAL(movedIndex, 2);
        });

        LOG_OUTPUT(L"An item is appended during a drag.");
        log->focusIndexOnStart = -1;
        log->appendOnDragOver = true;
        VERIFY_IS_TRUE(DragAlongPath(containerAt(1), { ControlHelper::GetCenterOfElement(containerAt(3)), ControlHelper::GetCenterOfElement(containerAt(1)) }, log));
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"DragOver events: %d, items: %u", log->dragOvers, items->Size);
            VERIFY_IS_FALSE(log->appendOnDragOver);
            VERIFY_ARE_EQUAL(7u, items->Size);
        });

        LOG_OUTPUT(L"A drag over the middle of containers that accept drops.");
        RunOnUIThread([&]()
        {
            for (unsigned int i = 0; i < items->Size; ++i)
            {
                auto container = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(i));
                if (container)
                {
                    container->AllowDrop = true;
                }
            }
        });
        VERIFY_IS_TRUE(DragAlongPath(containerAt(0), { ControlHelper::GetCenterOfElement(containerAt(2)), ControlHelper::GetCenterOfElement(containerAt(3)) }, log));
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Drags started %d, completed %d", log->starting, log->completed);
            VERIFY_ARE_EQUAL(3, log->completed);
            VERIFY_ARE_EQUAL(7u, items->Size);
        });
    }

    void ListViewBaseCoverageIntegrationTests::HorizontalReorderDragNearLeftEdgeScrollsBack()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto list = LoadNamed<xaml_controls::ListView>(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <ListView x:Name='list' Width='300' Height='120' HorizontalAlignment='Left' VerticalAlignment='Top' CanReorderItems='True' AllowDrop='True' CanDragItems='True'"
            L"            ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.HorizontalScrollBarVisibility='Auto'"
            L"            ScrollViewer.VerticalScrollMode='Disabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'>"
            L"    <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel Orientation='Horizontal' CacheLength='0'/></ItemsPanelTemplate></ListView.ItemsPanel>"
            L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'>"
            L"      <Setter Property='Width' Value='100'/><Setter Property='Height' Value='100'/><Setter Property='MinWidth' Value='0'/><Setter Property='Padding' Value='0'/>"
            L"    </Style></ListView.ItemContainerStyle>"
            L"  </ListView>"
            L"</Grid>"), MakeItems(40));
        auto log = std::make_shared<DragLog>();
        auto startingRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsStarting);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsCompleted);
        xaml::DragEventHandler^ dragOverHandler = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        RunOnUIThread([&]()
        {
            AttachDragLog(list, log, startingRegistration, completedRegistration, &dragOverHandler);
            scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (scrollViewer)
            {
                scrollViewer->ChangeView(1500.0, nullptr, nullptr, true /*disableAnimation*/);
            }
        });
        auto removeDragOverHandler = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (dragOverHandler)
                    {
                        list->RemoveHandler(xaml::UIElement::DragOverEvent, dragOverHandler);
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to remove the DragOver handler.");
            }
        });
        if (!scrollViewer)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        double startOffset = 0;
        xaml::FrameworkElement^ dragged = nullptr;
        RunOnUIThread([&]()
        {
            startOffset = scrollViewer->HorizontalOffset;
            dragged = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(16));
        });
        LOG_OUTPUT(L"Offset before the drag: %f", startOffset);
        VERIFY_IS_GREATER_THAN(startOffset, 1000.0);
        VERIFY_IS_NOT_NULL(dragged);
        if (!dragged)
        {
            return;
        }

        // Hold the dragged item 5px inside the list's left edge until the list has scrolled back by at least two items.
        const auto nearLeftEdge = ControlHelper::GetOffsetCenterOfElement(list, wf::Point(-145, 0));
        const auto center = ControlHelper::GetCenterOfElement(list);
        log->completedEvent->Reset();
        bool released = false;
        auto releaseButton = wil::scope_exit([&]()
        {
            if (!released)
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(center, test_infra::MouseButton::Left);
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release the mouse button.");
                }
            }
        });
        TestServices::InputHelper->MouseButtonDown(dragged, 0, 0, test_infra::MouseButton::Left);
        TestServices::InputHelper->MoveMouse(ControlHelper::GetOffsetCenterOfElement(list, wf::Point(-60, 0)));
        TestServices::WindowHelper->SynchronouslyTickUIThread(10);
        // Every DragOver next to the edge advances the edge scroll, so keep moving by a pixel at the edge.
        double offset = startOffset;
        for (int step = 0; step < 60 && offset > startOffset - 400.0; ++step)
        {
            TestServices::InputHelper->MoveMouse(wf::Point(nearLeftEdge.X + static_cast<float>(step % 2), nearLeftEdge.Y));
            TestServices::WindowHelper->SynchronouslyTickUIThread(5);
            RunOnUIThread([&]() { offset = scrollViewer->HorizontalOffset; });
        }
        TestServices::InputHelper->MoveMouse(center);
        TestServices::WindowHelper->SynchronouslyTickUIThread(10);
        TestServices::InputHelper->MouseButtonUp(center, test_infra::MouseButton::Left);
        released = true;
        const bool completed = log->completedEvent->WaitForNoThrow(std::chrono::milliseconds(10000));
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(completed);
        LOG_OUTPUT(L"Offset while held at the left edge: %f; drags started %d, completed %d", offset, log->starting, log->completed);
        VERIFY_ARE_EQUAL(1, log->starting);
        VERIFY_IS_LESS_THAN_OR_EQUAL(offset, startOffset - 200.0);
    }

    void ListViewBaseCoverageIntegrationTests::UiaReorderDragHeldOverItemReportsEffectAndGrabbedItems()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        // No UIA property-changed listener here: without one, XAML computes the drop-effect strings only when a client asks.
        auto items = MakeItems(6);
        auto list = LoadNamed<xaml_controls::ListView>(ListMarkup(L"Height='300' AutomationProperties.Name='heldDragList' CanReorderItems='True' AllowDrop='True' CanDragItems='True'", L""), items);
        auto log = std::make_shared<DragLog>();
        auto startingRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsStarting);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsCompleted);
        xaml::DragEventHandler^ dragOverHandler = nullptr;
        xaml::FrameworkElement^ item0 = nullptr;
        xaml::FrameworkElement^ item2 = nullptr;
        RunOnUIThread([&]()
        {
            AttachDragLog(list, log, startingRegistration, completedRegistration, &dragOverHandler);
            for (unsigned int i = 0; i < items->Size; ++i)
            {
                auto container = dynamic_cast<xaml::UIElement^>(list->ContainerFromIndex(i));
                if (container)
                {
                    container->AllowDrop = true;
                }
            }
            item0 = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(0));
            item2 = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(2));
        });
        auto removeDragOverHandler = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (dragOverHandler)
                    {
                        list->RemoveHandler(xaml::UIElement::DragOverEvent, dragOverHandler);
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to remove the DragOver handler.");
            }
        });
        VERIFY_IS_NOT_NULL(item0);
        VERIFY_IS_NOT_NULL(item2);
        if (!item0 || !item2)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        const auto overItem2 = ControlHelper::GetCenterOfElement(item2);
        Platform::String^ dropEffect = nullptr;
        unsigned int grabbedCount = 0;
        bool providersFound = false;
        const bool completed = DragAlongPath(item0, { overItem2, wf::Point(overItem2.X + 2.0f, overItem2.Y) }, log, [&]()
        {
            RunOnUIThread([&]()
            {
                // Read on the UI thread and verified on the test thread.
                auto dropTarget = dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IDropTargetProvider^>(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list));
                auto drag = dynamic_cast<Microsoft::UI::Xaml::Automation::Provider::IDragProvider^>(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(item0));
                providersFound = dropTarget && drag;
                if (providersFound)
                {
                    auto grabbed = drag->GetGrabbedItems();
                    grabbedCount = grabbed ? grabbed->Length : 0u;
                    dropEffect = dropTarget->DropEffect;
                }
            });
        });
        LOG_OUTPUT(L"Drop effect while held over item 2: '%s'; grabbed items: %u; drags started %d, completed %d",
            dropEffect ? dropEffect->Data() : L"<null>", grabbedCount, log->starting, log->completed);
        VERIFY_IS_TRUE(completed);
        VERIFY_IS_TRUE(providersFound);
        VERIFY_ARE_EQUAL(1, log->starting);
        VERIFY_IS_TRUE(dropEffect != nullptr && dropEffect->Length() > 0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(grabbedCount, 1u);
    }

    void ListViewBaseCoverageIntegrationTests::GroupedReorderDragOverHeaderAndGroupPadding()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        groups->Append(MakeItems(2, L"a"));
        groups->Append(MakeItems(2, L"b"));
        groups->Append(MakeItems(1, L"c"));
        auto list = LoadNamed<xaml_controls::ListView>(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
            L"  <ListView x:Name='list' ItemsSource='{Binding Source={StaticResource cvs}}' Width='300' Height='450' HorizontalAlignment='Left' VerticalAlignment='Top'"
            L"            CanReorderItems='True' AllowDrop='True' CanDragItems='True'>"
            L"    <ListView.ItemsPanel><ItemsPanelTemplate><ItemsStackPanel AreStickyGroupHeadersEnabled='False' GroupPadding='0,0,0,40'/></ItemsPanelTemplate></ListView.ItemsPanel>"
            L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/></Style></ListView.ItemContainerStyle>"
            L"    <ListView.GroupStyle><GroupStyle HidesIfEmpty='False'>"
            L"      <GroupStyle.HeaderContainerStyle><Style TargetType='ListViewHeaderItem'><Setter Property='Height' Value='30'/><Setter Property='MinHeight' Value='0'/></Style></GroupStyle.HeaderContainerStyle>"
            L"      <GroupStyle.HeaderTemplate><DataTemplate><TextBlock Text='header'/></DataTemplate></GroupStyle.HeaderTemplate>"
            L"    </GroupStyle></ListView.GroupStyle>"
            L"  </ListView>"
            L"</Grid>"));
        RunOnUIThread([&]() { safe_cast<xaml_data::CollectionViewSource^>(list->FindName(L"cvs"))->Source = groups; });
        TestServices::WindowHelper->WaitForIdle();

        auto log = std::make_shared<DragLog>();
        auto startingRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsStarting);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsCompleted);
        xaml::DragEventHandler^ dragOverHandler = nullptr;
        xaml::FrameworkElement^ a0 = nullptr;
        xaml::FrameworkElement^ b1 = nullptr;
        xaml::FrameworkElement^ headerB = nullptr;
        RunOnUIThread([&]()
        {
            AttachDragLog(list, log, startingRegistration, completedRegistration, &dragOverHandler);
            VERIFY_ARE_EQUAL(5u, list->Items->Size);
            a0 = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(0));
            auto b0 = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(2));
            b1 = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(3));
            headerB = b0 ? dynamic_cast<xaml::FrameworkElement^>(list->GroupHeaderContainerFromItemContainer(b0)) : nullptr;
        });
        auto removeDragOverHandler = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (dragOverHandler)
                    {
                        list->RemoveHandler(xaml::UIElement::DragOverEvent, dragOverHandler);
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to remove the DragOver handler.");
            }
        });
        VERIFY_IS_NOT_NULL(a0);
        VERIFY_IS_NOT_NULL(b1);
        VERIFY_IS_NOT_NULL(headerB);
        if (!a0 || !b1 || !headerB)
        {
            return;
        }

        // Hover over group b's header, then over the 40px group padding below its last item (b1 is 40px high).
        const auto overHeaderB = ControlHelper::GetCenterOfElement(headerB);
        const auto inPaddingBelowB1 = ControlHelper::GetOffsetCenterOfElement(b1, wf::Point(0, 40));
        const bool completed = DragAlongPath(a0, {
            overHeaderB, wf::Point(overHeaderB.X + 2.0f, overHeaderB.Y),
            inPaddingBelowB1, wf::Point(inPaddingBelowB1.X + 2.0f, inPaddingBelowB1.Y) }, log);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"DragOver events: %d; drags started %d, completed %d; items %u", log->dragOvers, log->starting, log->completed, list->Items->Size);
            VERIFY_ARE_EQUAL(5u, list->Items->Size);
        });
        VERIFY_IS_TRUE(completed);
        VERIFY_ARE_EQUAL(1, log->starting);
        VERIFY_IS_GREATER_THAN(log->dragOvers, 0);
    }

    void ListViewBaseCoverageIntegrationTests::GroupedVirtualizingStackPanelReorderDragWhileScrolling()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        for (int g = 0; g < 20; ++g)
        {
            groups->Append(MakeItems(3, (L"g" + std::to_wstring(g) + L"i").c_str()));
        }
        auto list = LoadNamed<xaml_controls::ListView>(ref new Platform::String(
            L"<Grid " XAML_NAMESPACES L" Width='400' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Grid.Resources><CollectionViewSource x:Name='cvs' IsSourceGrouped='True'/></Grid.Resources>"
            L"  <ListView x:Name='list' ItemsSource='{Binding Source={StaticResource cvs}}' Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'"
            L"            CanReorderItems='True' AllowDrop='True' CanDragItems='True'>"
            L"    <ListView.ItemsPanel><ItemsPanelTemplate><VirtualizingStackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>"
            L"    <ListView.ItemContainerStyle><Style TargetType='ListViewItem'><Setter Property='Height' Value='40'/><Setter Property='MinHeight' Value='0'/></Style></ListView.ItemContainerStyle>"
            L"    <ListView.GroupStyle><GroupStyle HidesIfEmpty='False'>"
            L"      <GroupStyle.HeaderTemplate><DataTemplate><Border Height='20'/></DataTemplate></GroupStyle.HeaderTemplate>"
            L"    </GroupStyle></ListView.GroupStyle>"
            L"  </ListView>"
            L"</Grid>"));
        RunOnUIThread([&]() { safe_cast<xaml_data::CollectionViewSource^>(list->FindName(L"cvs"))->Source = groups; });
        TestServices::WindowHelper->WaitForIdle();

        auto log = std::make_shared<DragLog>();
        auto startingRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsStarting);
        auto completedRegistration = CreateSafeEventRegistration(xaml_controls::ListViewBase, DragItemsCompleted);
        xaml::DragEventHandler^ dragOverHandler = nullptr;
        xaml::FrameworkElement^ first = nullptr;
        xaml::FrameworkElement^ second = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        RunOnUIThread([&]()
        {
            AttachDragLog(list, log, startingRegistration, completedRegistration, &dragOverHandler);
            VERIFY_ARE_EQUAL(60u, list->Items->Size);
            LOG_OUTPUT(L"Items panel: %s", list->ItemsPanelRoot ? list->ItemsPanelRoot->GetType()->FullName->Data() : L"<none>");
            first = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(0));
            second = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(1));
            scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list);
        });
        auto removeDragOverHandler = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (dragOverHandler)
                    {
                        list->RemoveHandler(xaml::UIElement::DragOverEvent, dragOverHandler);
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to remove the DragOver handler.");
            }
        });
        VERIFY_IS_NOT_NULL(first);
        VERIFY_IS_NOT_NULL(second);
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!first || !second || !scrollViewer)
        {
            return;
        }

        // While the drag of the first item is held, scroll the list far down (the groups before the viewport are
        // cleaned up, except the one that holds the dragged item) and back to the top before the drop.
        const auto overSecond = ControlHelper::GetCenterOfElement(second);
        double scrolledOffset = -1;
        const bool completed = DragAlongPath(first, { overSecond, wf::Point(overSecond.X + 2.0f, overSecond.Y) }, log, [&]()
        {
            {
                // A key press during the drag (the list is in an exclusive interaction); no event wait, the drag may consume it.
                KeyboardInjectionIgnoreEventWaitOverride kbdInjectionOverride(KeyboardWaitKind::None);
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_down#$u$_down");
            }
            TestServices::WindowHelper->SynchronouslyTickUIThread(10);
            // VirtualizingStackPanel scrolls in item (here: group) units, so the offset is clamped to the last group.
            RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, 1500.0, nullptr, true /*disableAnimation*/); });
            for (int tick = 0; tick < 40 && scrolledOffset < 10.0; ++tick)
            {
                TestServices::WindowHelper->SynchronouslyTickUIThread(5);
                RunOnUIThread([&]() { scrolledOffset = scrollViewer->VerticalOffset; });
            }
            RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, 0.0, nullptr, true /*disableAnimation*/); });
            TestServices::WindowHelper->SynchronouslyTickUIThread(10);
            TestServices::InputHelper->MoveMouse(wf::Point(overSecond.X + 1.0f, overSecond.Y));
            TestServices::WindowHelper->SynchronouslyTickUIThread(10);
        });
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Offset while scrolled during the drag: %.1f; drags started %d, completed %d; items %u", scrolledOffset, log->starting, log->completed, list->Items->Size);
            VERIFY_ARE_EQUAL(60u, list->Items->Size);
        });
        VERIFY_IS_TRUE(completed);
        VERIFY_ARE_EQUAL(1, log->starting);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(scrolledOffset, 10.0);
    }

} } } } } }
