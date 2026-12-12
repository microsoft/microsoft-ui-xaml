// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SelectorAutomationCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <AutomationClient\AutomationClientManager.h>
#include <UIAutomationHelper.h>
#include <collection.h>
#include <algorithm>
#include <mutex>
#include <set>

#undef GetClassName // Conflicts with the automation peer method of the same name.

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SelectorAutomationCoverage {

    // Derived peers (aggregated activation of the composable selector peer classes).
    ref class PlainSelectorItemPeer sealed : public xaml_automation_peers::SelectorItemAutomationPeer
    {
    public:
        PlainSelectorItemPeer(Platform::Object^ item, xaml_automation_peers::SelectorAutomationPeer^ parent)
            : xaml_automation_peers::SelectorItemAutomationPeer(item, parent) {}
    };

    ref class PlainSelectorPeer sealed : public xaml_automation_peers::SelectorAutomationPeer
    {
    public:
        PlainSelectorPeer(xaml_primitives::Selector^ owner) : xaml_automation_peers::SelectorAutomationPeer(owner) {}

    protected:
        xaml_automation_peers::ItemAutomationPeer^ OnCreateItemAutomationPeer(Platform::Object^ item) override
        {
            return ref new PlainSelectorItemPeer(item, this);
        }
    };

    ref class PlainPeerListView sealed : public xaml_controls::ListView
    {
    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new PlainSelectorPeer(this);
        }
    };

    // PeerFromProvider is protected; this peer only exposes it.
    ref class ProviderBridge sealed : public xaml_automation_peers::AutomationPeer
    {
    public:
        xaml_automation_peers::AutomationPeer^ Resolve(xaml_automation::Provider::IRawElementProviderSimple^ provider)
        {
            return PeerFromProvider(provider);
        }
    };

    namespace
    {
        const wchar_t c_xmlns[] = L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        Platform::Collections::Vector<Platform::Object^>^ MakeItems(unsigned int count, const wchar_t* prefix)
        {
            auto items = ref new Platform::Collections::Vector<Platform::Object^>();
            for (unsigned int i = 0; i < count; ++i)
            {
                items->Append(ref new Platform::String((std::wstring(prefix) + std::to_wstring(i)).c_str()));
            }
            return items;
        }

        std::wstring Text(Platform::Object^ item)
        {
            auto text = dynamic_cast<Platform::String^>(item);
            return text ? std::wstring(text->Data()) : std::wstring(L"<not a string>");
        }

        std::wstring Join(std::vector<std::wstring> values, bool sort)
        {
            if (sort)
            {
                std::sort(values.begin(), values.end());
            }
            std::wstring result;
            for (const auto& value : values)
            {
                result += (result.empty() ? L"" : L",") + value;
            }
            return result;
        }

        // Must run on the UI thread. Sorted texts of the selected items.
        std::wstring SelectedTexts(xaml_controls::ListViewBase^ list)
        {
            std::vector<std::wstring> texts;
            for (auto item : list->SelectedItems)
            {
                texts.push_back(Text(item));
            }
            return Join(texts, true);
        }

        // Loads the markup as window content and waits (bounded) for Loaded and idle; returns null on failure.
        xaml::FrameworkElement^ LoadContent(const std::wstring& markup, const std::function<void(xaml::FrameworkElement^)>& prepare = nullptr)
        {
            xaml::FrameworkElement^ root = nullptr;
            auto loadedEvent = std::make_shared<Event>();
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

        // A ListView (Width 200, Height 300) named 'list' with the given UIA name and extra attributes.
        std::wstring ListViewMarkup(const wchar_t* name, const wchar_t* attributes, bool stackPanel)
        {
            return std::wstring(L"<Grid ") + c_xmlns + L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<ListView x:Name='list' AutomationProperties.Name='" + name + L"' Width='200' Height='300' HorizontalAlignment='Left' " + attributes + L">"
                + (stackPanel ? L"<ListView.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ListView.ItemsPanel>" : L"")
                + L"</ListView></Grid>";
        }

        HRESULT HResultOf(const std::function<void()>& call)
        {
            try
            {
                call();
                return S_OK;
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
        }

        // Releases test-held XAML references on the UI thread; never throws (used from scope_exit).
        void ReleaseOnUIThread(const std::function<void()>& release) noexcept
        {
            try
            {
                RunOnUIThread(release);
            }
            catch (...)
            {
            }
        }

        xaml_automation::Provider::ISelectionItemProvider^ SelectionItem(Platform::Object^ peer)
        {
            return safe_cast<xaml_automation::Provider::ISelectionItemProvider^>(peer);
        }

        // Records "<event>:<sender name>" for every UIA selection event it receives (on UIA worker threads).
        struct EventLog
        {
            std::mutex lock;
            std::vector<std::wstring> entries;
        };

        const EVENTID c_selectionEvents[] = {
            UIA_SelectionItem_ElementSelectedEventId,
            UIA_SelectionItem_ElementAddedToSelectionEventId,
            UIA_SelectionItem_ElementRemovedFromSelectionEventId,
            UIA_Selection_InvalidatedEventId };

        const wchar_t* EventLabel(EVENTID id)
        {
            switch (id)
            {
            case UIA_SelectionItem_ElementSelectedEventId: return L"Selected";
            case UIA_SelectionItem_ElementAddedToSelectionEventId: return L"Added";
            case UIA_SelectionItem_ElementRemovedFromSelectionEventId: return L"Removed";
            case UIA_Selection_InvalidatedEventId: return L"Invalidated";
            case UIA_AsyncContentLoadedEventId: return L"End";
            default: return L"Other";
            }
        }

        class SelectionEventRecorder : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, IUIAutomationEventHandler>
        {
        public:
            SelectionEventRecorder(std::shared_ptr<EventLog> log) : m_log(std::move(log)) {}

            IFACEMETHODIMP HandleAutomationEvent(__RPC__in_opt IUIAutomationElement* sender, EVENTID eventId) override
            {
                BSTR name = nullptr;
                if (sender)
                {
                    sender->get_CachedName(&name);
                }
                std::wstring entry = std::wstring(EventLabel(eventId)) + L":" + (name ? name : L"?");
                ::SysFreeString(name);
                std::lock_guard<std::mutex> guard(m_log->lock);
                m_log->entries.push_back(std::move(entry));
                return S_OK;
            }

        private:
            std::shared_ptr<EventLog> m_log;
        };

        size_t CountEntries(const std::shared_ptr<EventLog>& log, const std::wstring& entry)
        {
            std::lock_guard<std::mutex> guard(log->lock);
            return static_cast<size_t>(std::count(log->entries.begin(), log->entries.end(), entry));
        }

        // Each step ends with an AsyncContentLoaded event raised by that step's own marker element, after its selection change.
        // The test host delivers each UIA event once or more, in independent in-order streams, and an extra copy can lag by
        // several seconds (seen on the VM: more than 8 s), so the number of copies cannot be calibrated. Every stream that has
        // delivered the step's marker has delivered all of the step's events, so the step takes everything received up to the
        // FIRST copy of its marker (bounded wait); later copies stay in the log. Returns the distinct non-marker events, or
        // false if the marker never arrived.
        bool TakeStepEvents(const std::shared_ptr<EventLog>& log, const std::wstring& marker, std::set<std::wstring>& events)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(10000);
            while (CountEntries(log, marker) == 0 && std::chrono::steady_clock::now() < deadline)
            {
                ::Sleep(20);
            }
            std::vector<std::wstring> taken;
            {
                std::lock_guard<std::mutex> guard(log->lock);
                auto& entries = log->entries;
                auto end = std::find(entries.begin(), entries.end(), marker);
                if (end == entries.end())
                {
                    return false;
                }
                ++end;
                taken.assign(entries.begin(), end);
                entries.erase(entries.begin(), end);
            }
            LOG_OUTPUT(L"Received: %s", Join(taken, false).c_str());
            events.clear();
            for (const auto& entry : taken)
            {
                if (entry.compare(0, 4, L"End:") != 0)
                {
                    events.insert(entry);
                }
            }
            return true;
        }

        std::vector<std::wstring> ItemEvents(const wchar_t* label, int first, int count)
        {
            std::vector<std::wstring> events;
            for (int i = first; i < first + count; ++i)
            {
                events.push_back(std::wstring(label) + L":item" + std::to_wstring(i));
            }
            return events;
        }

        // Must run on the UI thread. Top/bottom of the element in the coordinate space of the viewer.
        std::pair<double, double> VerticalSpan(xaml::FrameworkElement^ element, xaml::UIElement^ viewer)
        {
            const auto origin = element->TransformToVisual(viewer)->TransformPoint(wf::Point(0, 0));
            return { origin.Y, origin.Y + element->ActualHeight };
        }
    }

    bool SelectorAutomationCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SelectorAutomationCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SelectorAutomationCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void SelectorAutomationCoverageIntegrationTests::VerifySelectionEventsRaisedForUiaListeners()
    {
        TestCleanupWrapper cleanup;
        using xaml_controls::ListViewSelectionMode;
        auto range = [](int first, unsigned int length) { return ref new xaml_data::ItemIndexRange(first, length); };

        // Every step runs on its own ListView, so every event names the step it belongs to: step k's list is 's<k>.list', its
        // items are 's<k>.item<n>' and its end-of-step marker is 's<k>.end'. A late copy of an earlier step's event therefore
        // can't be mistaken for (or hide) a wrong event of the current step. Each list's starting selection is set before the
        // UIA listeners exist. Expected events are written without the step prefix.
        struct Step
        {
            const wchar_t* description;
            unsigned int itemCount;
            ListViewSelectionMode mode;
            std::vector<int> selectedBefore;
            std::function<void(xaml_controls::ListView^)> change;
            std::vector<std::wstring> expected;
        };
        const auto single = ListViewSelectionMode::Single;
        const auto multiple = ListViewSelectionMode::Multiple;
        std::vector<Step> steps = {
            { L"Single: select item0 again (no change).", 8, single, { 0 }, [](xaml_controls::ListView^ list) { list->SelectedIndex = 0; }, {} },
            { L"Single: replace item0 with item1.", 8, single, { 0 }, [](xaml_controls::ListView^ list) { list->SelectedIndex = 1; }, { L"Selected:item1", L"Removed:item0" } },
            { L"Single: replace item1 with item2.", 8, single, { 1 }, [](xaml_controls::ListView^ list) { list->SelectedIndex = 2; }, { L"Selected:item2", L"Removed:item1" } },
            { L"Single: clear the selection.", 8, single, { 2 }, [](xaml_controls::ListView^ list) { list->SelectedIndex = -1; }, { L"Removed:item2" } },
            { L"Switch to Multiple with nothing selected.", 8, single, {}, [](xaml_controls::ListView^ list) { list->SelectionMode = ListViewSelectionMode::Multiple; }, {} },
            { L"Multiple: select item3..item5.", 8, multiple, {}, [&](xaml_controls::ListView^ list) { list->SelectRange(range(3, 3)); }, ItemEvents(L"Added", 3, 3) },
            { L"Multiple: deselect item4.", 8, multiple, { 3, 4, 5 }, [&](xaml_controls::ListView^ list) { list->DeselectRange(range(4, 1)); }, { L"Removed:item4" } },
            { L"Multiple: add item6 while two items are selected.", 8, multiple, { 3, 5 }, [&](xaml_controls::ListView^ list) { list->SelectRange(range(6, 1)); }, { L"Added:item6" } },
            { L"Multiple: deselect item3, then item5 and item6.", 8, multiple, { 3, 5, 6 }, [&](xaml_controls::ListView^ list) { list->DeselectRange(range(3, 1)); list->DeselectRange(range(5, 2)); }, { L"Removed:item3", L"Removed:item5", L"Removed:item6" } },
            { L"Multiple: select item7 into an empty selection.", 8, multiple, {}, [&](xaml_controls::ListView^ list) { list->SelectRange(range(7, 1)); }, { L"Selected:item7" } },
            { L"Multiple: deselect item7.", 8, multiple, { 7 }, [&](xaml_controls::ListView^ list) { list->DeselectRange(range(7, 1)); }, { L"Removed:item7" } },
            { L"Multiple: select 20 items (the bulk limit) at once.", 21, multiple, {}, [&](xaml_controls::ListView^ list) { list->SelectRange(range(0, 20)); }, ItemEvents(L"Added", 0, 20) },
            { L"Multiple: deselect those 20 items at once.", 21, multiple, {}, [&](xaml_controls::ListView^ list) { list->DeselectRange(range(0, 20)); }, ItemEvents(L"Removed", 0, 20) },
            { L"Multiple: select 21 items at once.", 21, multiple, {}, [&](xaml_controls::ListView^ list) { list->SelectRange(range(0, 21)); }, { L"Invalidated:list" } },
        };
        for (int i = 0; i < 20; ++i)
        {
            steps[12].selectedBefore.push_back(i);
        }

        const auto prefix = [](size_t step) { return L"s" + std::to_wstring(step) + L"."; };
        // "<event>:<name>" -> "<event>:s<k>.<name>".
        const auto inStep = [&](const std::wstring& entry, size_t step)
        {
            const auto colon = entry.find(L':');
            return entry.substr(0, colon + 1) + prefix(step) + entry.substr(colon + 1);
        };
        // The step named by an event's sender, or -1 for a sender without a step prefix.
        const auto stepOf = [](const std::wstring& entry) -> int
        {
            const auto colon = entry.find(L':');
            if (colon == std::wstring::npos || entry.compare(colon + 1, 1, L"s") != 0)
            {
                return -1;
            }
            size_t digits = 0;
            int step = 0;
            for (size_t i = colon + 2; i < entry.size() && iswdigit(entry[i]); ++i, ++digits)
            {
                step = step * 10 + (entry[i] - L'0');
            }
            return (digits > 0 && colon + 2 + digits < entry.size() && entry[colon + 2 + digits] == L'.') ? step : -1;
        };
        std::vector<std::set<std::wstring>> expectedByStep;
        for (size_t i = 0; i < steps.size(); ++i)
        {
            std::set<std::wstring> expected;
            for (const auto& entry : steps[i].expected)
            {
                expected.insert(inStep(entry, i));
            }
            expectedByStep.push_back(std::move(expected));
        }

        std::wstring markup = std::wstring(L"<StackPanel ") + c_xmlns + L" Orientation='Horizontal' HorizontalAlignment='Left' VerticalAlignment='Top'>";
        for (size_t i = 0; i < steps.size(); ++i)
        {
            markup += L"<ListView x:Name='list" + std::to_wstring(i) + L"' AutomationProperties.Name='" + prefix(i) + L"list' Width='60' Height='300'>"
                L"<ListView.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ListView.ItemsPanel></ListView>";
        }
        markup += L"</StackPanel>";

        std::vector<xaml_controls::ListView^> lists;
        std::vector<xaml::UIElement^> markers;
        auto releaseElements = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { markers.clear(); lists.clear(); }); });
        auto root = LoadContent(markup, [&](xaml::FrameworkElement^ content)
        {
            for (size_t i = 0; i < steps.size(); ++i)
            {
                auto list = safe_cast<xaml_controls::ListView^>(content->FindName(ref new Platform::String((L"list" + std::to_wstring(i)).c_str())));
                list->ItemsSource = MakeItems(steps[i].itemCount, (prefix(i) + L"item").c_str());
                // The end-of-step marker, inside the list's UIA subtree.
                auto marker = ref new xaml_controls::TextBlock();
                marker->Text = L"m";
                marker->FontSize = 4;
                xaml_automation::AutomationProperties::SetName(marker, ref new Platform::String((prefix(i) + L"end").c_str()));
                list->Header = marker;
                lists.push_back(list);
                markers.push_back(marker);
            }
        });
        if (!root || lists.size() != steps.size())
        {
            return;
        }

        // Starting selections, set while no UIA client listens (no events are raised for them).
        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < steps.size(); ++i)
            {
                auto list = lists[i];
                list->SelectionMode = steps[i].mode;
                for (int index : steps[i].selectedBefore)
                {
                    if (steps[i].mode == ListViewSelectionMode::Single)
                    {
                        list->SelectedIndex = index;
                    }
                    else
                    {
                        list->SelectRange(range(index, 1));
                    }
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        bool prepared = true;
        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < steps.size(); ++i)
            {
                std::vector<std::wstring> before;
                for (int index : steps[i].selectedBefore)
                {
                    before.push_back(prefix(i) + L"item" + std::to_wstring(index));
                }
                const auto expected = Join(before, true);
                const auto actual = SelectedTexts(lists[i]);
                VERIFY_ARE_EQUAL(expected, actual, steps[i].description);
                prepared = prepared && expected == actual;
            }
        });
        if (!prepared)
        {
            return;
        }

        auto log = std::make_shared<EventLog>();
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            // One subscription on the XAML window covers every list.
            auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();
            wrl::ComPtr<IUIAutomation> automation;
            wrl::ComPtr<IUIAutomationElement> windowElement;
            manager->GetAutomation(&automation);
            manager->GetCurrentUIAutomationElement(&windowElement);
            VERIFY_IS_NOT_NULL(windowElement.Get());
            wrl::ComPtr<IUIAutomationCacheRequest> cacheRequest;
            VERIFY_SUCCEEDED(automation->CreateCacheRequest(&cacheRequest));
            VERIFY_SUCCEEDED(cacheRequest->AddProperty(UIA_NamePropertyId));
            if (!windowElement || !cacheRequest)
            {
                return;
            }

            auto recorder = wrl::Make<SelectionEventRecorder>(log);
            std::vector<EVENTID> registered;
            auto unregister = wil::scope_exit([&]()
            {
                for (auto id : registered)
                {
                    automation->RemoveAutomationEventHandler(id, windowElement.Get(), recorder.Get());
                }
            });
            for (auto id : c_selectionEvents)
            {
                VERIFY_SUCCEEDED(automation->AddAutomationEventHandler(id, windowElement.Get(), TreeScope_Subtree, cacheRequest.Get(), recorder.Get()));
                registered.push_back(id);
            }
            VERIFY_SUCCEEDED(automation->AddAutomationEventHandler(UIA_AsyncContentLoadedEventId, windowElement.Get(), TreeScope_Subtree, cacheRequest.Get(), recorder.Get()));
            registered.push_back(UIA_AsyncContentLoadedEventId);

            bool listening = false;
            for (int i = 0; i < 50 && !listening; ++i)
            {
                RunOnUIThread([&]()
                {
                    using xaml_automation_peers::AutomationEvents;
                    listening = xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::SelectionItemPatternOnElementSelected)
                        && xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::SelectionItemPatternOnElementAddedToSelection)
                        && xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::SelectionItemPatternOnElementRemovedFromSelection)
                        && xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::SelectionPatternOnInvalidated)
                        && xaml_automation_peers::AutomationPeer::ListenerExists(AutomationEvents::AsyncContentLoaded);
                });
                if (!listening)
                {
                    ::Sleep(100);
                }
            }
            VERIFY_IS_TRUE(listening);
            if (!listening)
            {
                return;
            }

            for (size_t i = 0; i < steps.size(); ++i)
            {
                const auto& step = steps[i];
                LOG_OUTPUT(L"Step %u: %s", static_cast<unsigned int>(i), step.description);
                RunOnUIThread([&]() { step.change(lists[i]); });
                RunOnUIThread([&]()
                {
                    auto markerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(markers[i]);
                    VERIFY_IS_NOT_NULL(markerPeer);
                    if (markerPeer)
                    {
                        markerPeer->RaiseAutomationEvent(xaml_automation_peers::AutomationEvents::AsyncContentLoaded);
                    }
                });
                std::set<std::wstring> received;
                const bool ended = TakeStepEvents(log, L"End:" + prefix(i) + L"end", received);
                VERIFY_IS_TRUE(ended, step.description);
                if (!ended)
                {
                    return;
                }
                // Events from this step's list must be exactly the expected ones. An event from an earlier step's list is
                // accepted only as a late copy of one of that step's expected events; anything else is unexpected.
                std::vector<std::wstring> actual;
                std::vector<std::wstring> unexpected;
                for (const auto& entry : received)
                {
                    const int owner = stepOf(entry);
                    if (owner == static_cast<int>(i))
                    {
                        actual.push_back(entry);
                    }
                    else if (owner >= 0 && owner < static_cast<int>(i) && expectedByStep[owner].count(entry) != 0)
                    {
                        LOG_OUTPUT(L"Late copy of step %d: %s", owner, entry.c_str());
                    }
                    else
                    {
                        unexpected.push_back(entry);
                    }
                }
                const std::vector<std::wstring> expected(expectedByStep[i].begin(), expectedByStep[i].end());
                VERIFY_ARE_EQUAL(Join(expected, true), Join(actual, true), step.description);
                VERIFY_ARE_EQUAL(std::wstring(), Join(unexpected, true), step.description);
            }
        });

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(21u, lists.back()->SelectedItems->Size);
            VERIFY_IS_TRUE(lists.back()->SelectionMode == ListViewSelectionMode::Multiple);
            VERIFY_IS_TRUE(lists[4]->SelectionMode == ListViewSelectionMode::Multiple);
        });
    }

    void SelectorAutomationCoverageIntegrationTests::VerifyBaseSelectorAutomationPeerOverListBox()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        xaml_controls::ListBox^ listBox = nullptr;
        PlainPeerListView^ listView = nullptr;
        auto root = LoadContent(std::wstring(L"<Grid ") + c_xmlns + L" Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<Grid.ColumnDefinitions><ColumnDefinition Width='200'/><ColumnDefinition Width='200'/></Grid.ColumnDefinitions>"
            L"<ListBox x:Name='listBox' SelectionMode='Multiple' Height='250' VerticalAlignment='Top'/></Grid>",
            [&](xaml::FrameworkElement^ content)
        {
            listBox = safe_cast<xaml_controls::ListBox^>(content->FindName(L"listBox"));
            listBox->ItemsSource = MakeItems(3, L"box");
            // A C++/CX-derived control can't be the window content itself, so it's a child of the Grid.
            listView = ref new PlainPeerListView();
            listView->Height = 250;
            listView->VerticalAlignment = xaml::VerticalAlignment::Top;
            listView->SelectionMode = xaml_controls::ListViewSelectionMode::Multiple;
            listView->ItemsSource = MakeItems(4, L"item");
            xaml_controls::Grid::SetColumn(listView, 1);
            safe_cast<xaml_controls::Grid^>(content)->Children->Append(listView);
        });
        if (!root || !listBox || !listView)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A SelectorAutomationPeer constructed directly for the ListBox.");
            auto peer = ref new xaml_automation_peers::SelectorAutomationPeer(listBox);
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::List, peer->GetAutomationControlType());
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(listBox, peer->Owner));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, peer->GetPattern(xaml_automation_peers::PatternInterface::Selection)));
            auto selection = safe_cast<xaml_automation::Provider::ISelectionProvider^>(peer);
            VERIFY_IS_TRUE(selection->CanSelectMultiple);
            VERIFY_IS_FALSE(selection->IsSelectionRequired);
            listBox->SelectionMode = xaml_controls::SelectionMode::Single;
            VERIFY_IS_FALSE(selection->CanSelectMultiple);
            VERIFY_IS_FALSE(selection->IsSelectionRequired);

            LOG_OUTPUT(L"A null owner is rejected.");
            VERIFY_THROWS_WINRT(ref new xaml_automation_peers::SelectorAutomationPeer(nullptr), Platform::InvalidArgumentException^);

            listView->SelectedItems->Append(listView->Items->GetAt(3));
            listView->SelectedItems->Append(listView->Items->GetAt(1));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The ListView subclass's derived SelectorAutomationPeer.");
            auto peer = dynamic_cast<PlainSelectorPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(listView));
            VERIFY_IS_NOT_NULL(peer);
            if (!peer)
            {
                return;
            }
            VERIFY_ARE_EQUAL(xaml_automation_peers::AutomationControlType::List, peer->GetAutomationControlType());
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, peer->GetPattern(xaml_automation_peers::PatternInterface::Selection)));
            VERIFY_IS_TRUE(safe_cast<xaml_automation::Provider::ISelectionProvider^>(peer)->CanSelectMultiple);

            LOG_OUTPUT(L"GetSelection returns the derived item peers of item1 and item3.");
            auto bridge = ref new ProviderBridge();
            auto providers = safe_cast<xaml_automation::Provider::ISelectionProvider^>(peer)->GetSelection();
            VERIFY_IS_NOT_NULL(providers);
            std::vector<std::wstring> selected;
            for (unsigned int i = 0; providers && i < providers->Length; ++i)
            {
                auto itemPeer = dynamic_cast<PlainSelectorItemPeer^>(bridge->Resolve(providers[i]));
                VERIFY_IS_NOT_NULL(itemPeer);
                if (itemPeer)
                {
                    VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, itemPeer->ItemsControlAutomationPeer));
                    selected.push_back(Text(itemPeer->Item));
                }
            }
            VERIFY_ARE_EQUAL(std::wstring(L"item1,item3"), Join(selected, true));

            LOG_OUTPUT(L"The children are the derived item peers of all items, in order.");
            auto children = peer->GetChildren();
            VERIFY_IS_NOT_NULL(children);
            std::vector<std::wstring> childItems;
            for (unsigned int i = 0; children && i < children->Size; ++i)
            {
                auto child = children->GetAt(i);
                if (auto itemPeer = dynamic_cast<xaml_automation_peers::ItemAutomationPeer^>(child))
                {
                    VERIFY_IS_NOT_NULL(dynamic_cast<PlainSelectorItemPeer^>(itemPeer));
                    childItems.push_back(Text(itemPeer->Item));
                }
            }
            VERIFY_ARE_EQUAL(std::wstring(L"item0,item1,item2,item3"), Join(childItems, false));
        });
    }

    void SelectorAutomationCoverageIntegrationTests::VerifySelectorItemAutomationPeerPublicConstructor()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        xaml_controls::ListView^ list = nullptr;
        auto root = LoadContent(ListViewMarkup(L"ItemPeerList", L"SelectionMode='Multiple'", false), [&](xaml::FrameworkElement^ content)
        {
            list = safe_cast<xaml_controls::ListView^>(content->FindName(L"list"));
            list->ItemsSource = MakeItems(4, L"item");
        });
        if (!root || !list)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            list->SelectedItems->Append(list->Items->GetAt(0));
            list->SelectedItems->Append(list->Items->GetAt(3));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto listPeer = safe_cast<xaml_automation_peers::SelectorAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list));
            auto peer0 = ref new xaml_automation_peers::SelectorItemAutomationPeer(list->Items->GetAt(0), listPeer);
            auto peer1 = ref new xaml_automation_peers::SelectorItemAutomationPeer(list->Items->GetAt(1), listPeer);
            auto peer2 = ref new xaml_automation_peers::SelectorItemAutomationPeer(list->Items->GetAt(2), listPeer);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(listPeer, peer2->ItemsControlAutomationPeer));
            VERIFY_ARE_EQUAL(std::wstring(L"item2"), Text(peer2->Item));

            LOG_OUTPUT(L"Select replaces {item0, item3} with item2.");
            VERIFY_IS_FALSE(SelectionItem(peer2)->IsSelected);
            SelectionItem(peer2)->Select();
            VERIFY_ARE_EQUAL(std::wstring(L"item2"), SelectedTexts(list));
            VERIFY_IS_TRUE(SelectionItem(peer2)->IsSelected);
            VERIFY_IS_FALSE(SelectionItem(peer0)->IsSelected);

            LOG_OUTPUT(L"AddToSelection keeps item2 in Multiple mode.");
            SelectionItem(peer1)->AddToSelection();
            VERIFY_ARE_EQUAL(std::wstring(L"item1,item2"), SelectedTexts(list));
            auto container1 = dynamic_cast<xaml_controls::ListViewItem^>(list->ContainerFromIndex(1));
            VERIFY_IS_TRUE(container1 != nullptr && container1->IsSelected);
            VERIFY_IS_TRUE(SelectionItem(peer1)->IsSelected);

            LOG_OUTPUT(L"RemoveFromSelection removes only item2.");
            SelectionItem(peer2)->RemoveFromSelection();
            VERIFY_ARE_EQUAL(std::wstring(L"item1"), SelectedTexts(list));
            VERIFY_IS_FALSE(SelectionItem(peer2)->IsSelected);
            VERIFY_IS_TRUE(SelectionItem(peer1)->IsSelected);

            LOG_OUTPUT(L"SelectionContainer is the list's peer.");
            auto container = SelectionItem(peer1)->SelectionContainer;
            VERIFY_IS_NOT_NULL(container);
            if (container)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(listPeer, (ref new ProviderBridge())->Resolve(container)));
            }

            // UIA allows AddToSelection on a single-selection container only while nothing is selected, so start from an empty selection.
            LOG_OUTPUT(L"In Single mode AddToSelection selects the item when nothing is selected.");
            list->SelectionMode = xaml_controls::ListViewSelectionMode::Single;
            list->SelectedIndex = -1;
            VERIFY_ARE_EQUAL(std::wstring(L""), SelectedTexts(list));
            VERIFY_IS_FALSE(SelectionItem(peer1)->IsSelected);
            SelectionItem(peer0)->AddToSelection();
            VERIFY_ARE_EQUAL(std::wstring(L"item0"), SelectedTexts(list));
            VERIFY_ARE_EQUAL(0, list->SelectedIndex);
            VERIFY_IS_FALSE(SelectionItem(peer1)->IsSelected);

            LOG_OUTPUT(L"A null item or parent is rejected.");
            VERIFY_THROWS_WINRT(ref new xaml_automation_peers::SelectorItemAutomationPeer(nullptr, listPeer), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(ref new xaml_automation_peers::SelectorItemAutomationPeer(list->Items->GetAt(0), nullptr), Platform::InvalidArgumentException^);
        });
    }

    void SelectorAutomationCoverageIntegrationTests::VerifySelectionItemPatternRejectedWhenDisabled()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        xaml_controls::ListView^ list = nullptr;
        auto root = LoadContent(ListViewMarkup(L"DisabledList", L"SelectionMode='Multiple'", false), [&](xaml::FrameworkElement^ content)
        {
            list = safe_cast<xaml_controls::ListView^>(content->FindName(L"list"));
            list->ItemsSource = MakeItems(4, L"item");
        });
        if (!root || !list)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            list->SelectedItems->Append(list->Items->GetAt(1));
            list->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_automation_peers::ItemsControlAutomationPeer^ listPeer = nullptr; // Item peers hold their parent weakly.
        xaml_automation_peers::ItemAutomationPeer^ peer1 = nullptr;
        xaml_automation_peers::ItemAutomationPeer^ peer2 = nullptr;
        auto releasePeers = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { listPeer = nullptr; peer1 = nullptr; peer2 = nullptr; }); });
        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml_controls::Control^>(list->ContainerFromIndex(2));
            VERIFY_IS_TRUE(container != nullptr && !container->IsEnabled);
            listPeer = safe_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list));
            peer1 = listPeer->CreateItemAutomationPeer(list->Items->GetAt(1));
            peer2 = listPeer->CreateItemAutomationPeer(list->Items->GetAt(2));
            VERIFY_IS_NOT_NULL(peer1);
            VERIFY_IS_NOT_NULL(peer2);
            if (!peer1 || !peer2)
            {
                return;
            }

            VERIFY_IS_FALSE(peer2->IsEnabled());
            VERIFY_ARE_EQUAL(static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED), HResultOf([&]() { SelectionItem(peer2)->Select(); }));
            VERIFY_ARE_EQUAL(static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED), HResultOf([&]() { SelectionItem(peer2)->AddToSelection(); }));
            VERIFY_ARE_EQUAL(static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED), HResultOf([&]() { SelectionItem(peer1)->RemoveFromSelection(); }));
            // Reading IsSelected may either fail as not enabled or report the real state; both are acceptable.
            bool isSelected = false;
            const HRESULT isSelectedHr = HResultOf([&]() { isSelected = SelectionItem(peer1)->IsSelected; });
            if (SUCCEEDED(isSelectedHr))
            {
                VERIFY_IS_TRUE(isSelected);
            }
            else
            {
                VERIFY_ARE_EQUAL(static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED), isSelectedHr);
            }
            VERIFY_ARE_EQUAL(std::wstring(L"item1"), SelectedTexts(list));

            list->IsEnabled = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (!peer1 || !peer2)
            {
                return;
            }
            LOG_OUTPUT(L"After re-enabling the list, AddToSelection works.");
            VERIFY_IS_TRUE(peer2->IsEnabled());
            SelectionItem(peer2)->AddToSelection();
            VERIFY_ARE_EQUAL(std::wstring(L"item1,item2"), SelectedTexts(list));
            VERIFY_IS_TRUE(SelectionItem(peer1)->IsSelected);
            VERIFY_IS_TRUE(SelectionItem(peer2)->IsSelected);
        });
    }

    void SelectorAutomationCoverageIntegrationTests::VerifyGridViewItemDataPeerScrollIntoView()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        const std::wstring itemTemplate = L"<GridView.ItemTemplate><DataTemplate><Border Width='100' Height='100' Background='Gray'/></DataTemplate></GridView.ItemTemplate>";

        LOG_OUTPUT(L"Scrollable GridView: ScrollIntoView of an item without a container.");
        xaml_controls::GridView^ grid = nullptr;
        auto root = LoadContent(std::wstring(L"<Grid ") + c_xmlns + L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<GridView x:Name='grid' Width='330' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>" + itemTemplate + L"</GridView></Grid>",
            [&](xaml::FrameworkElement^ content)
        {
            grid = safe_cast<xaml_controls::GridView^>(content->FindName(L"grid"));
            grid->ItemsSource = MakeItems(200, L"item");
        });
        if (!root || !grid)
        {
            return;
        }

        xaml_automation_peers::ItemAutomationPeer^ dataPeer = nullptr;
        xaml_controls::ScrollViewer^ viewer = nullptr;
        auto releasePeer = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { dataPeer = nullptr; }); });
        RunOnUIThread([&]()
        {
            viewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(grid, L"ScrollViewer"));
            VERIFY_IS_NOT_NULL(viewer);
            if (!viewer)
            {
                return;
            }
            VERIFY_IS_NULL(grid->ContainerFromIndex(150));
            VERIFY_ARE_EQUAL(0.0, viewer->VerticalOffset);
            auto gridPeer = safe_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(grid));
            dataPeer = gridPeer->CreateItemAutomationPeer(grid->Items->GetAt(150));
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_automation_peers::GridViewItemDataAutomationPeer^>(dataPeer));
            if (!dataPeer)
            {
                return;
            }
            // Without a container the data peer provides ScrollItem itself.
            auto pattern = dataPeer->GetPattern(xaml_automation_peers::PatternInterface::ScrollItem);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(dataPeer, pattern));
            if (pattern)
            {
                safe_cast<xaml_automation::Provider::IScrollItemProvider^>(pattern)->ScrollIntoView();
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        double offset = 0.0;
        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml::FrameworkElement^>(grid->ContainerFromIndex(150));
            VERIFY_IS_NOT_NULL(container);
            if (!container || !dataPeer || !viewer)
            {
                return;
            }
            offset = viewer->VerticalOffset;
            const auto span = VerticalSpan(container, viewer);
            LOG_OUTPUT(L"Offset %f, item 150 spans %f..%f of viewport %f.", offset, span.first, span.second, viewer->ViewportHeight);
            VERIFY_IS_GREATER_THAN(offset, 0.0);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(span.first, -0.5);
            VERIFY_IS_LESS_THAN_OR_EQUAL(span.second, viewer->ViewportHeight + 0.5);
            // Default alignment scrolls an item that is below the viewport only until it is fully visible (near the bottom edge).
            VERIFY_IS_GREATER_THAN(span.second, viewer->ViewportHeight - container->ActualHeight);

            LOG_OUTPUT(L"A repeated ScrollIntoView of the now visible item keeps the offset.");
            safe_cast<xaml_automation::Provider::IScrollItemProvider^>(dataPeer)->ScrollIntoView();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            if (viewer)
            {
                VERIFY_ARE_EQUAL(offset, viewer->VerticalOffset);
            }
            dataPeer = nullptr;
        });

        LOG_OUTPUT(L"Non-scrollable GridView inside a ScrollViewer: ScrollIntoView brings the container into the outer viewport.");
        xaml_controls::ScrollViewer^ outer = nullptr;
        root = LoadContent(std::wstring(L"<Grid ") + c_xmlns + L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<ScrollViewer x:Name='outer' Width='330' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<GridView x:Name='grid'>" + itemTemplate + L"</GridView></ScrollViewer></Grid>",
            [&](xaml::FrameworkElement^ content)
        {
            outer = safe_cast<xaml_controls::ScrollViewer^>(content->FindName(L"outer"));
            grid = safe_cast<xaml_controls::GridView^>(content->FindName(L"grid"));
            grid->ItemsSource = MakeItems(12, L"item");
        });
        if (!root || !outer || !grid)
        {
            return;
        }

        auto viewChanged = std::make_shared<Event>();
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        bool scrolled = false;
        RunOnUIThread([&]()
        {
            viewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(grid, L"ScrollViewer"));
            auto container = dynamic_cast<xaml::FrameworkElement^>(grid->ContainerFromIndex(11));
            VERIFY_IS_NOT_NULL(viewer);
            VERIFY_IS_NOT_NULL(container);
            if (!container || !viewer)
            {
                return;
            }
            VERIFY_ARE_EQUAL(0.0, viewer->ScrollableHeight);
            VERIFY_ARE_EQUAL(0.0, viewer->ScrollableWidth);
            VERIFY_ARE_EQUAL(0.0, outer->VerticalOffset);
            VERIFY_IS_GREATER_THAN(VerticalSpan(container, outer).second, outer->ViewportHeight);

            viewChangedRegistration.Attach(outer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [viewChanged](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
            {
                if (!args->IsIntermediate)
                {
                    viewChanged->Set();
                }
            }));
            auto gridPeer = safe_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(grid));
            auto peer = gridPeer->CreateItemAutomationPeer(grid->Items->GetAt(11));
            VERIFY_IS_NOT_NULL(peer);
            if (peer)
            {
                safe_cast<xaml_automation::Provider::IScrollItemProvider^>(peer)->ScrollIntoView();
                scrolled = true;
            }
        });
        VERIFY_IS_TRUE(scrolled && viewChanged->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto container = dynamic_cast<xaml::FrameworkElement^>(grid->ContainerFromIndex(11));
            VERIFY_IS_NOT_NULL(container);
            if (!container || !viewer)
            {
                return;
            }
            const auto span = VerticalSpan(container, outer);
            LOG_OUTPUT(L"Outer offset %f, item 11 spans %f..%f of viewport %f.", outer->VerticalOffset, span.first, span.second, outer->ViewportHeight);
            VERIFY_IS_GREATER_THAN(outer->VerticalOffset, 0.0);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(span.first, -0.5);
            VERIFY_IS_LESS_THAN_OR_EQUAL(span.second, outer->ViewportHeight + 0.5);
            VERIFY_ARE_EQUAL(0.0, viewer->VerticalOffset);
            VERIFY_ARE_EQUAL(0.0, viewer->HorizontalOffset);
        });
    }

    void SelectorAutomationCoverageIntegrationTests::VerifyListBoxItemDataPeerScrollIntoViewAndRealize()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));
        xaml_controls::ListBox^ list = nullptr;
        auto root = LoadContent(std::wstring(L"<Grid ") + c_xmlns + L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<ListBox x:Name='list' Width='200' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'/></Grid>",
            [&](xaml::FrameworkElement^ content)
        {
            list = safe_cast<xaml_controls::ListBox^>(content->FindName(L"list"));
            list->ItemsSource = MakeItems(200, L"item");
        });
        if (!root || !list)
        {
            return;
        }

        struct Observed
        {
            bool containerPeerIsListBoxItemPeer = false;
            std::wstring className;
            int controlType = -1;
            bool dataPeersCreated = false;
            bool unrealizedBefore = false;
            bool scrollItemIsPeer = false;
            bool virtualizedItemIsPeer = false;
            HRESULT scrollHr = E_PENDING;
        } observed;
        xaml_automation_peers::ItemAutomationPeer^ scrollPeer = nullptr;
        xaml_automation_peers::ItemAutomationPeer^ realizePeer = nullptr;
        auto releasePeers = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { scrollPeer = nullptr; realizePeer = nullptr; }); });
        RunOnUIThread([&]()
        {
            auto containerPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(
                safe_cast<xaml::UIElement^>(list->ContainerFromIndex(0)));
            observed.containerPeerIsListBoxItemPeer = dynamic_cast<xaml_automation_peers::ListBoxItemAutomationPeer^>(containerPeer) != nullptr;
            if (containerPeer)
            {
                observed.className = containerPeer->GetClassName()->Data();
                observed.controlType = static_cast<int>(containerPeer->GetAutomationControlType());
            }

            auto listPeer = safe_cast<xaml_automation_peers::ItemsControlAutomationPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(list));
            scrollPeer = listPeer->CreateItemAutomationPeer(list->Items->GetAt(150));
            realizePeer = listPeer->CreateItemAutomationPeer(list->Items->GetAt(190));
            observed.dataPeersCreated = dynamic_cast<xaml_automation_peers::ListBoxItemDataAutomationPeer^>(scrollPeer) != nullptr
                && dynamic_cast<xaml_automation_peers::ListBoxItemDataAutomationPeer^>(realizePeer) != nullptr;
            observed.unrealizedBefore = !list->ContainerFromIndex(150) && !list->ContainerFromIndex(190);
            if (!observed.dataPeersCreated || !observed.unrealizedBefore)
            {
                return;
            }
            // Without a container the data peer provides ScrollItem itself; VirtualizedItem always.
            auto scrollPattern = scrollPeer->GetPattern(xaml_automation_peers::PatternInterface::ScrollItem);
            observed.scrollItemIsPeer = ControlHelper::AreSameObject(scrollPeer, scrollPattern);
            auto virtualizedPattern = realizePeer->GetPattern(xaml_automation_peers::PatternInterface::VirtualizedItem);
            observed.virtualizedItemIsPeer = ControlHelper::AreSameObject(realizePeer, virtualizedPattern);
            if (observed.scrollItemIsPeer)
            {
                try
                {
                    safe_cast<xaml_automation::Provider::IScrollItemProvider^>(scrollPattern)->ScrollIntoView();
                    observed.scrollHr = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    observed.scrollHr = e->HResult;
                }
            }
        });
        VERIFY_IS_TRUE(observed.containerPeerIsListBoxItemPeer);
        VERIFY_ARE_EQUAL(std::wstring(L"ListBoxItem"), observed.className);
        VERIFY_ARE_EQUAL(static_cast<int>(xaml_automation_peers::AutomationControlType::ListItem), observed.controlType);
        VERIFY_IS_TRUE(observed.dataPeersCreated);
        VERIFY_IS_TRUE(observed.unrealizedBefore);
        VERIFY_IS_TRUE(observed.scrollItemIsPeer);
        VERIFY_IS_TRUE(observed.virtualizedItemIsPeer);
        VERIFY_ARE_EQUAL(S_OK, observed.scrollHr);
        TestServices::WindowHelper->WaitForIdle();

        // Must run on the UI thread. Whether the item's container exists and lies inside the ListBox bounds.
        auto isShown = [list](int index)
        {
            auto container = dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(index));
            if (!container)
            {
                LOG_OUTPUT(L"Item %d has no container.", index);
                return false;
            }
            const auto span = VerticalSpan(container, list);
            LOG_OUTPUT(L"Item %d spans %f..%f of %f.", index, span.first, span.second, list->ActualHeight);
            return span.first >= -0.5 && span.second <= list->ActualHeight + 0.5;
        };
        bool scrolledShown = false;
        bool realizedBefore = true;
        HRESULT realizeHr = E_PENDING;
        RunOnUIThread([&]()
        {
            scrolledShown = isShown(150);
            realizedBefore = list->ContainerFromIndex(190) != nullptr;
            if (!realizedBefore)
            {
                try
                {
                    safe_cast<xaml_automation::Provider::IVirtualizedItemProvider^>(realizePeer)->Realize();
                    realizeHr = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    realizeHr = e->HResult;
                }
            }
        });
        VERIFY_IS_TRUE(scrolledShown);
        VERIFY_IS_FALSE(realizedBefore);
        VERIFY_ARE_EQUAL(S_OK, realizeHr);
        TestServices::WindowHelper->WaitForIdle();

        bool realizedShown = false;
        RunOnUIThread([&]() { realizedShown = isShown(190); });
        VERIFY_IS_TRUE(realizedShown);
    }

} } } } } }
