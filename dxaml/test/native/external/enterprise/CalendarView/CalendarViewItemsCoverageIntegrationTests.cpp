// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CalendarViewItemsCoverageIntegrationTests.h"

#include <atomic>
#include <map>
#include <XamlTailored.h>
#include <collection.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <FocusTestHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include "CalendarHelper.h"

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::CalendarHelper;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace CalendarViewItemsCoverageMocks
{
    // PeerFromProvider is protected; this peer exposes it to the test.
    ref class ProviderBridgePeer : public xaml_automation_peers::AutomationPeer
    {
    public:
        xaml_automation_peers::AutomationPeer^ CallPeerFromProvider(xaml_automation::Provider::IRawElementProviderSimple^ provider)
        {
            return PeerFromProvider(provider);
        }
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarView {

    namespace
    {
        typedef wf::TypedEventHandler<xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^> DayItemHandler;

        const INT64 c_ticksPerDay = 864000000000LL;
        const HRESULT c_notSupported = static_cast<HRESULT>(0x80131515L); // E_NOT_SUPPORTED as defined by XAML (xcperror.h)

        const wchar_t* c_templatedDayItemStyle =
            L"<Style " XAML_NAMESPACES L" TargetType='CalendarViewDayItem'>"
            L"  <Setter Property='Template'>"
            L"    <Setter.Value>"
            L"      <ControlTemplate TargetType='CalendarViewDayItem'>"
            L"        <Grid x:Name='DayItemRoot' Background='Transparent'>"
            L"          <VisualStateManager.VisualStateGroups>"
            L"            <VisualStateGroup x:Name='CommonStates'>"
            L"              <VisualState x:Name='Normal'/>"
            L"              <VisualState x:Name='PointerOver'/>"
            L"              <VisualState x:Name='Pressed'/>"
            L"            </VisualStateGroup>"
            L"          </VisualStateManager.VisualStateGroups>"
            L"        </Grid>"
            L"      </ControlTemplate>"
            L"    </Setter.Value>"
            L"  </Setter>"
            L"</Style>";

        HRESULT CaptureHResult(std::function<void()> action)
        {
            try
            {
                action();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }

        xaml_controls::CalendarView^ CreatePinnedCalendarView(wf::DateTime minDate, wf::DateTime maxDate, wf::DateTime displayDate)
        {
            auto calendarView = ref new xaml_controls::CalendarView();
            calendarView->Language = L"en-US";
            calendarView->CalendarIdentifier = wg::CalendarIdentifiers::Gregorian;
            calendarView->FirstDayOfWeek = wg::DayOfWeek::Sunday;
            calendarView->MinDate = minDate;
            calendarView->MaxDate = maxDate;
            calendarView->SetDisplayDate(displayDate);
            return calendarView;
        }

        std::vector<xaml_controls::CalendarViewDayItem^> GetRealizedDayItems(xaml_controls::CalendarView^ calendarView)
        {
            auto dayItems = ref new Platform::Collections::Vector<xaml_controls::CalendarViewDayItem^>();
            TreeHelper::GetVisualChildrenByType(calendarView, dayItems);
            std::vector<xaml_controls::CalendarViewDayItem^> result;
            for (auto dayItem : dayItems)
            {
                result.push_back(dayItem);
            }
            return result;
        }

        xaml_controls::CalendarViewDayItem^ FindRealizedDayItem(xaml_controls::CalendarView^ calendarView, wf::DateTime date)
        {
            for (auto dayItem : GetRealizedDayItems(calendarView))
            {
                if (IsSameEnUsGregorianDay(dayItem->Date, date))
                {
                    return dayItem;
                }
            }
            return nullptr;
        }

        xaml::FrameworkElement^ GetMonthViewport(xaml_controls::CalendarView^ calendarView)
        {
            return dynamic_cast<xaml::FrameworkElement^>(GetTemplateChild(calendarView, L"MonthViewScrollViewer"));
        }

        // Vertical position of the item's top relative to the month view viewport.
        double GetTop(xaml::FrameworkElement^ item, xaml::FrameworkElement^ viewport)
        {
            return item->TransformToVisual(viewport)->TransformPoint(wf::Point(0, 0)).Y;
        }

        bool IsFullyInViewport(xaml::FrameworkElement^ item, xaml::FrameworkElement^ viewport)
        {
            double top = GetTop(item, viewport);
            return top >= -0.5 && top + item->ActualHeight <= viewport->ActualHeight + 0.5;
        }

        int DaysBetween(wf::DateTime from, wf::DateTime to)
        {
            double days = static_cast<double>(to.UniversalTime - from.UniversalTime) / c_ticksPerDay;
            return static_cast<int>(days < 0 ? days - 0.5 : days + 0.5);
        }

        int GetDayKey(wf::DateTime date)
        {
            auto calendar = CreateEnUsGregorianCalendar();
            calendar->SetDateTime(date);
            return calendar->Year * 10000 + calendar->Month * 100 + calendar->Day;
        }

        xaml_automation_peers::AutomationPeer^ PeerFromProvider(xaml_automation::Provider::IRawElementProviderSimple^ provider)
        {
            VERIFY_IS_NOT_NULL(provider);
            return provider ? (ref new CalendarViewItemsCoverageMocks::ProviderBridgePeer())->CallPeerFromProvider(provider) : nullptr;
        }

        Platform::String^ GetCommonState(xaml::FrameworkElement^ templateRoot)
        {
            for (auto group : xaml::VisualStateManager::GetVisualStateGroups(templateRoot))
            {
                if (group->Name == L"CommonStates")
                {
                    return group->CurrentState ? group->CurrentState->Name : nullptr;
                }
            }
            return nullptr;
        }

        xaml_controls::CalendarView^ LoadCalendarView(std::function<xaml_controls::CalendarView^()> create, xaml_controls::StackPanel^* rootOut = nullptr)
        {
            xaml_controls::CalendarView^ calendarView = nullptr;
            RunOnUIThread([&]()
            {
                calendarView = create();
                auto root = ref new xaml_controls::StackPanel();
                root->Children->Append(calendarView);
                if (rootOut)
                {
                    *rootOut = root;
                }
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return calendarView;
        }

        // Day items and the phases their update callbacks requested and received, keyed by yyyymmdd.
        struct PhaseLog
        {
            std::map<int, std::vector<unsigned int>> requested;
            std::map<int, std::vector<unsigned int>> received;
            int firstKey = 0;
            int recycleEvents = 0;
            std::vector<unsigned int> recycleCallbackPhases;
            DayItemHandler^ callback;
            DayItemHandler^ recycleCallback;
        };

        void Request(PhaseLog& log, xaml_controls::CalendarViewDayItemChangingEventArgs^ args, unsigned int phase)
        {
            log.requested[GetDayKey(args->Item->Date)].push_back(phase);
            args->RegisterUpdateCallback(phase, log.callback);
        }

        // Waits until every requested phase of the visible (or all, when viewport is null) day items has been delivered.
        void WaitForRequestedPhases(xaml_controls::CalendarView^ calendarView, std::shared_ptr<PhaseLog> log, bool visibleOnly)
        {
            for (int attempt = 0; attempt < 10; ++attempt)
            {
                TestServices::WindowHelper->WaitForIdle();
                bool complete = true;
                RunOnUIThread([&]()
                {
                    auto viewport = GetMonthViewport(calendarView);
                    for (auto dayItem : GetRealizedDayItems(calendarView))
                    {
                        if (visibleOnly && !(viewport && IsFullyInViewport(dayItem, viewport)))
                        {
                            continue;
                        }
                        int key = GetDayKey(dayItem->Date);
                        complete = complete && log->received[key] == log->requested[key];
                    }
                });
                if (complete)
                {
                    return;
                }
            }
        }
    }

    bool CalendarViewItemsCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CalendarViewItemsCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CalendarViewItemsCoverageIntegrationTests::VerifyDayItemPeerGridSelectionAndScrollItems()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        const auto november15 = MakeEnUsGregorianDate(2000, 11, 15);
        const auto november16 = MakeEnUsGregorianDate(2000, 11, 16);
        const auto blackoutDate = MakeEnUsGregorianDate(2000, 11, 22);
        auto cicRegistration = CreateSafeEventRegistration(xaml_controls::CalendarView, CalendarViewDayItemChanging);

        auto calendarView = LoadCalendarView([&]()
        {
            auto view = CreatePinnedCalendarView(MakeEnUsGregorianDate(2000, 1, 1), MakeEnUsGregorianDate(2001, 12, 31), november15);
            cicRegistration.Attach(view, ref new DayItemHandler([blackoutDate](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                if (!args->InRecycleQueue && args->Phase == 0)
                {
                    args->Item->IsBlackout = IsSameEnUsGregorianDay(args->Item->Date, blackoutDate);
                }
            }));
            return view;
        });

        wf::DateTime scrollTarget = {};
        RunOnUIThread([&]()
        {
            auto calendarPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(calendarView);
            auto dayItem = FindRealizedDayItem(calendarView, november16);
            auto blackoutItem = FindRealizedDayItem(calendarView, blackoutDate);
            auto viewport = GetMonthViewport(calendarView);
            VERIFY_IS_NOT_NULL(dayItem);
            VERIFY_IS_NOT_NULL(blackoutItem);
            VERIFY_IS_NOT_NULL(viewport);
            if (!dayItem || !blackoutItem || !viewport)
            {
                return;
            }

            auto dayPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(dayItem);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"CalendarViewDayItem"), dayPeer->GetClassName());
            VERIFY_IS_TRUE(dayPeer->IsEnabled());

            LOG_OUTPUT(L"A visible day item spans one cell of the calendar grid.");
            auto gridItem = dynamic_cast<xaml_automation::Provider::IGridItemProvider^>(dayPeer->GetPattern(xaml_automation_peers::PatternInterface::GridItem));
            VERIFY_IS_NOT_NULL(gridItem);
            if (gridItem)
            {
                VERIFY_ARE_EQUAL(1, gridItem->ColumnSpan);
                VERIFY_ARE_EQUAL(1, gridItem->RowSpan);
                VERIFY_IS_TRUE(AreSameObject(calendarPeer, PeerFromProvider(gridItem->ContainingGrid)));
            }
            auto selectionItem = dynamic_cast<xaml_automation::Provider::ISelectionItemProvider^>(dayPeer->GetPattern(xaml_automation_peers::PatternInterface::SelectionItem));
            VERIFY_IS_NOT_NULL(selectionItem);
            if (selectionItem)
            {
                VERIFY_IS_TRUE(AreSameObject(calendarPeer, PeerFromProvider(selectionItem->SelectionContainer)));
            }

            LOG_OUTPUT(L"A blackout day item is reported as disabled.");
            VERIFY_IS_TRUE(blackoutItem->IsBlackout);
            VERIFY_IS_FALSE(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(blackoutItem)->IsEnabled());

            LOG_OUTPUT(L"Realized items above the viewport still report their weekday as column.");
            wf::DateTime firstVisibleDate = {};
            bool hasFirstVisible = false;
            std::vector<xaml_controls::CalendarViewDayItem^> cachedAbove;
            for (auto item : GetRealizedDayItems(calendarView))
            {
                double top = GetTop(item, viewport);
                if (top + item->ActualHeight <= 0.5)
                {
                    cachedAbove.push_back(item);
                }
                else if (!hasFirstVisible || item->Date.UniversalTime < firstVisibleDate.UniversalTime)
                {
                    firstVisibleDate = item->Date;
                    hasFirstVisible = true;
                }
            }
            LOG_OUTPUT(L"%d realized items are above the viewport.", static_cast<int>(cachedAbove.size()));
            VERIFY_IS_TRUE(hasFirstVisible);
            VERIFY_IS_TRUE(cachedAbove.size() >= 7);

            bool checkedRow = false;
            wf::DateTime earliest = {};
            for (auto item : cachedAbove)
            {
                auto itemGrid = dynamic_cast<xaml_automation::Provider::IGridItemProvider^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(item));
                VERIFY_IS_NOT_NULL(itemGrid);
                if (!itemGrid)
                {
                    continue;
                }
                VERIFY_ARE_EQUAL(static_cast<int>(GetEnUsGregorianDayOfWeek(item->Date)), itemGrid->Column);
                if (DaysBetween(item->Date, firstVisibleDate) >= 14)
                {
                    LOG_OUTPUT(L"An item two weeks before the first visible row has no defined row.");
                    VERIFY_ARE_EQUAL(c_notSupported, CaptureHResult([&]() { auto row = itemGrid->Row; UNREFERENCED_PARAMETER(row); }));
                    checkedRow = true;
                }
                if (earliest.UniversalTime == 0 || item->Date.UniversalTime < earliest.UniversalTime)
                {
                    earliest = item->Date;
                }
            }
            VERIFY_IS_TRUE(checkedRow);

            LOG_OUTPUT(L"ScrollIntoView on the earliest realized item brings it into view.");
            scrollTarget = earliest;
            auto earliestItem = FindRealizedDayItem(calendarView, earliest);
            VERIFY_IS_NOT_NULL(earliestItem);
            if (!earliestItem)
            {
                return;
            }
            VERIFY_IS_FALSE(IsFullyInViewport(earliestItem, viewport));
            auto scrollItem = dynamic_cast<xaml_automation::Provider::IScrollItemProvider^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(earliestItem)->GetPattern(xaml_automation_peers::PatternInterface::ScrollItem));
            VERIFY_IS_NOT_NULL(scrollItem);
            if (scrollItem)
            {
                scrollItem->ScrollIntoView();
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto item = FindRealizedDayItem(calendarView, scrollTarget);
            auto viewport = GetMonthViewport(calendarView);
            VERIFY_IS_NOT_NULL(item);
            if (item && viewport)
            {
                VERIFY_IS_TRUE(IsFullyInViewport(item, viewport));
                VERIFY_IS_NOT_NULL(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(item)->GetPattern(xaml_automation_peers::PatternInterface::GridItem));
            }
        });
    }

    void CalendarViewItemsCoverageIntegrationTests::VerifyYearViewItemPeerNameAndScrollIntoView()
    {
        TestCleanupWrapper cleanup;
        const auto november = MakeEnUsGregorianDate(2000, 11, 15);
        const auto march = MakeEnUsGregorianDate(2001, 3, 15);

        auto calendarView = LoadCalendarView([&]()
        {
            auto view = CreatePinnedCalendarView(november, march, november);
            view->DisplayMode = xaml_controls::CalendarViewDisplayMode::Year;
            return view;
        });
        RunOnUIThread([&]() { calendarView->SetYearDecadeDisplayDimensions(3 /*columns*/, 2 /*rows*/); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Five months (Nov 2000 - Mar 2001) on a 3 x 2 year view: November is the first item, March the fifth.
            auto gridProvider = safe_cast<xaml_automation::Provider::IGridProvider^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(calendarView)->GetPattern(xaml_automation_peers::PatternInterface::Grid));
            auto novemberPeer = PeerFromProvider(gridProvider->GetItem(0, 0));
            auto marchPeer = PeerFromProvider(gridProvider->GetItem(1, 1));
            VERIFY_IS_NOT_NULL(novemberPeer);
            VERIFY_IS_NOT_NULL(marchPeer);
            if (!novemberPeer || !marchPeer)
            {
                return;
            }

            LOG_OUTPUT(L"A month item is named after the full month.");
            VERIFY_ARE_EQUAL(FormatEnUsGregorian(L"{month.full}", november), novemberPeer->GetName());
            VERIFY_ARE_EQUAL(FormatEnUsGregorian(L"{month.full}", march), marchPeer->GetName());

            LOG_OUTPUT(L"Without an automation name the peer uses the item's text, the abbreviated month.");
            auto owner = safe_cast<xaml_automation_peers::FrameworkElementAutomationPeer^>(novemberPeer)->Owner;
            owner->ClearValue(xaml_automation::AutomationProperties::NameProperty);
            VERIFY_ARE_EQUAL(FormatEnUsGregorian(L"{month.abbreviated}", november), novemberPeer->GetName());

            LOG_OUTPUT(L"ScrollIntoView on a visible month keeps it at the same grid position.");
            auto scrollItem = safe_cast<xaml_automation::Provider::IScrollItemProvider^>(marchPeer->GetPattern(xaml_automation_peers::PatternInterface::ScrollItem));
            scrollItem->ScrollIntoView();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(xaml_controls::CalendarViewDisplayMode::Year, calendarView->DisplayMode);
            auto gridProvider = safe_cast<xaml_automation::Provider::IGridProvider^>(
                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(calendarView)->GetPattern(xaml_automation_peers::PatternInterface::Grid));
            auto marchPeer = PeerFromProvider(gridProvider->GetItem(1, 1));
            VERIFY_IS_NOT_NULL(marchPeer);
            if (marchPeer)
            {
                VERIFY_ARE_EQUAL(FormatEnUsGregorian(L"{month.full}", march), marchPeer->GetName());
            }
        });
    }

    void CalendarViewItemsCoverageIntegrationTests::VerifyTemplatedDayItemVisualStatesFollowPointer()
    {
        TestCleanupWrapper cleanup;
        const auto november16 = MakeEnUsGregorianDate(2000, 11, 16);
        auto captureLostCount = std::make_shared<int>(0);
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Border^ outside = nullptr;

        auto calendarView = LoadCalendarView([&]()
        {
            auto view = CreatePinnedCalendarView(MakeEnUsGregorianDate(2000, 11, 1), MakeEnUsGregorianDate(2000, 12, 31), november16);
            view->CalendarViewDayItemStyle = safe_cast<xaml::Style^>(xaml_markup::XamlReader::Load(ref new Platform::String(c_templatedDayItemStyle)));
            return view;
        }, &root);

        xaml_controls::CalendarViewDayItem^ dayItem = nullptr;
        xaml::FrameworkElement^ templateRoot = nullptr;
        RunOnUIThread([&]()
        {
            outside = ref new xaml_controls::Border();
            outside->Height = 40;
            outside->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Gray);
            root->Children->InsertAt(0, outside);
            dayItem = FindRealizedDayItem(calendarView, november16);
            VERIFY_IS_NOT_NULL(dayItem);
            if (!dayItem)
            {
                return;
            }
            templateRoot = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(dayItem, L"DayItemRoot"));
            dayItem->AddHandler(xaml::UIElement::PointerPressedEvent, ref new xaml_input::PointerEventHandler(
                [](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
            {
                safe_cast<xaml::UIElement^>(sender)->CapturePointer(args->Pointer);
            }), true);
            dayItem->AddHandler(xaml::UIElement::PointerCaptureLostEvent, ref new xaml_input::PointerEventHandler(
                [captureLostCount](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                ++(*captureLostCount);
            }), true);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(templateRoot);
        if (!dayItem || !templateRoot)
        {
            return;
        }

        auto verifyState = [&](const wchar_t* expected)
        {
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(ref new Platform::String(expected), GetCommonState(templateRoot));
            });
        };

        TestServices::InputHelper->MoveMouse(outside);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            // Before any pointer input the template may not have entered a CommonStates state yet (no current state).
            auto state = GetCommonState(templateRoot);
            VERIFY_IS_TRUE(state == nullptr || state == L"Normal");
        });

        LOG_OUTPUT(L"Hovering the templated day item goes to PointerOver.");
        TestServices::InputHelper->MoveMouse(dayItem);
        TestServices::WindowHelper->WaitForIdle();
        verifyState(L"PointerOver");

        bool buttonDown = true;
        auto releaseButton = wil::scope_exit([&]()
        {
            if (buttonDown)
            {
                try { TestServices::InputHelper->MouseButtonUp(dayItem, 0, 0, MouseButton::Left); } catch (...) {}
            }
        });
        TestServices::InputHelper->MouseButtonDown(dayItem, 0, 0, MouseButton::Left);
        TestServices::WindowHelper->WaitForIdle();
        verifyState(L"Pressed");

        LOG_OUTPUT(L"Losing the pointer capture while pressed returns to Normal.");
        RunOnUIThread([&]() { dayItem->ReleasePointerCaptures(); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1, *captureLostCount); });
        verifyState(L"Normal");

        TestServices::InputHelper->MouseButtonUp(dayItem, 0, 0, MouseButton::Left);
        buttonDown = false;
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Leaving and entering again goes back to PointerOver; leaving goes to Normal.");
        TestServices::InputHelper->MoveMouse(outside);
        TestServices::WindowHelper->WaitForIdle();
        verifyState(L"Normal");
        TestServices::InputHelper->MoveMouse(dayItem);
        TestServices::WindowHelper->WaitForIdle();
        verifyState(L"PointerOver");
        TestServices::InputHelper->MoveMouse(outside);
        TestServices::WindowHelper->WaitForIdle();
        verifyState(L"Normal");
    }

    void CalendarViewItemsCoverageIntegrationTests::VerifyRightClickFocusesDayItem()
    {
        TestCleanupWrapper cleanup;
        const auto november16 = MakeEnUsGregorianDate(2000, 11, 16);
        auto handledFlags = std::make_shared<std::vector<bool>>();
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ button = nullptr;

        auto calendarView = LoadCalendarView([&]()
        {
            return CreatePinnedCalendarView(MakeEnUsGregorianDate(2000, 11, 1), MakeEnUsGregorianDate(2000, 12, 31), november16);
        }, &root);

        xaml_controls::CalendarViewDayItem^ dayItem = nullptr;
        RunOnUIThread([&]()
        {
            button = ref new xaml_controls::Button();
            button->Content = L"Before";
            root->Children->InsertAt(0, button);
            calendarView->AddHandler(xaml::UIElement::RightTappedEvent, ref new xaml_input::RightTappedEventHandler(
                [handledFlags](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^ args)
            {
                handledFlags->push_back(args->Handled);
            }), true);
            dayItem = FindRealizedDayItem(calendarView, november16);
            VERIFY_IS_NOT_NULL(dayItem);
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!dayItem)
        {
            return;
        }
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);

        for (int click = 1; click <= 2; ++click)
        {
            LOG_OUTPUT(L"Right-click %d on the day item.", click);
            TestServices::InputHelper->ClickMouseButton(MouseButton::Right, dayItem);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto focused = xaml_input::FocusManager::GetFocusedElement(calendarView->XamlRoot);
                VERIFY_IS_TRUE(AreSameObject(dayItem, focused));
                VERIFY_ARE_EQUAL(xaml::FocusState::Pointer, dayItem->FocusState);
                VERIFY_ARE_EQUAL(static_cast<size_t>(click), handledFlags->size());
                VERIFY_IS_TRUE(!handledFlags->empty() && handledFlags->back());
                VERIFY_ARE_EQUAL(0u, calendarView->SelectedDates->Size);
            });
        }
    }

    void CalendarViewItemsCoverageIntegrationTests::VerifyPhasedDayItemCallbacksHonorRequestedPhases()
    {
        TestCleanupWrapper cleanup;
        auto log = std::make_shared<PhaseLog>();
        std::weak_ptr<PhaseLog> weakLog = log;
        auto cicRegistration = CreateSafeEventRegistration(xaml_controls::CalendarView, CalendarViewDayItemChanging);

        RunOnUIThread([&]()
        {
            log->callback = ref new DayItemHandler([weakLog](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                auto state = weakLog.lock();
                if (!state)
                {
                    return;
                }
                state->received[GetDayKey(args->Item->Date)].push_back(args->Phase);
                if (args->Phase == 3)
                {
                    // Ask for a phase lower than the one being processed.
                    Request(*state, args, 2);
                }
            });
        });

        auto calendarView = LoadCalendarView([&]()
        {
            auto view = CreatePinnedCalendarView(MakeEnUsGregorianDate(2000, 11, 1), MakeEnUsGregorianDate(2000, 12, 31), MakeEnUsGregorianDate(2000, 11, 15));
            cicRegistration.Attach(view, ref new DayItemHandler([weakLog](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                auto state = weakLog.lock();
                if (!state || args->InRecycleQueue || args->Phase != 0)
                {
                    return;
                }
                int key = GetDayKey(args->Item->Date);
                state->requested[key].clear();
                state->received[key].clear();
                if (state->firstKey == 0)
                {
                    // The first container asks for a high phase, so later containers queue lower ones.
                    state->firstKey = key;
                    Request(*state, args, 5);
                }
                else
                {
                    Request(*state, args, (key % 2) ? 3 : 1);
                }
            }));
            return view;
        });
        WaitForRequestedPhases(calendarView, log, false);

        RunOnUIThread([&]()
        {
            int oddItems = 0, evenItems = 0;
            for (auto dayItem : GetRealizedDayItems(calendarView))
            {
                int key = GetDayKey(dayItem->Date);
                std::vector<unsigned int> expected;
                if (key == log->firstKey)
                {
                    expected = { 5 };
                }
                else if (key % 2)
                {
                    expected = { 3, 2 };
                    ++oddItems;
                }
                else
                {
                    expected = { 1 };
                    ++evenItems;
                }
                VERIFY_IS_TRUE(log->requested[key] == expected);
                VERIFY_IS_TRUE(log->received[key] == expected);
                if (log->received[key] != expected)
                {
                    LOG_OUTPUT(L"Day %d received %d callbacks.", key, static_cast<int>(log->received[key].size()));
                }
            }
            LOG_OUTPUT(L"%d odd and %d even realized days.", oddItems, evenItems);
            VERIFY_IS_TRUE(log->firstKey != 0);
            VERIFY_IS_TRUE(oddItems >= 7 && evenItems >= 7);
        });
    }

    void CalendarViewItemsCoverageIntegrationTests::VerifyPhasedCallbacksDuringBackwardScrollAndRecycle()
    {
        TestCleanupWrapper cleanup;
        const auto november15 = MakeEnUsGregorianDate(2000, 11, 15);
        const auto november16 = MakeEnUsGregorianDate(2000, 11, 16);
        auto log = std::make_shared<PhaseLog>();
        std::weak_ptr<PhaseLog> weakLog = log;
        auto cicRegistration = CreateSafeEventRegistration(xaml_controls::CalendarView, CalendarViewDayItemChanging);

        RunOnUIThread([&]()
        {
            log->callback = ref new DayItemHandler([weakLog](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                auto state = weakLog.lock();
                if (!state)
                {
                    return;
                }
                state->received[GetDayKey(args->Item->Date)].push_back(args->Phase);
                if (args->Phase == 1)
                {
                    Request(*state, args, 2);
                }
            });
            log->recycleCallback = ref new DayItemHandler([weakLog](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                auto state = weakLog.lock();
                if (state)
                {
                    state->recycleCallbackPhases.push_back(args->Phase);
                }
            });
        });

        auto calendarView = LoadCalendarView([&]()
        {
            auto view = CreatePinnedCalendarView(MakeEnUsGregorianDate(2000, 1, 1), MakeEnUsGregorianDate(2001, 12, 31), november15);
            cicRegistration.Attach(view, ref new DayItemHandler([weakLog](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                auto state = weakLog.lock();
                if (!state)
                {
                    return;
                }
                if (args->InRecycleQueue)
                {
                    // A callback requested for an item that is being recycled.
                    ++state->recycleEvents;
                    args->RegisterUpdateCallback(1, state->recycleCallback);
                }
                else if (args->Phase == 0)
                {
                    int key = GetDayKey(args->Item->Date);
                    state->requested[key].clear();
                    state->received[key].clear();
                    Request(*state, args, 1);
                }
            }));
            return view;
        });
        WaitForRequestedPhases(calendarView, log, true);

        auto verifyVisibleItems = [&]()
        {
            RunOnUIThread([&]()
            {
                auto viewport = GetMonthViewport(calendarView);
                VERIFY_IS_NOT_NULL(viewport);
                int visible = 0;
                for (auto dayItem : GetRealizedDayItems(calendarView))
                {
                    if (viewport && IsFullyInViewport(dayItem, viewport))
                    {
                        int key = GetDayKey(dayItem->Date);
                        VERIFY_IS_TRUE(log->requested[key] == std::vector<unsigned int>({ 1, 2 }));
                        VERIFY_IS_TRUE(log->received[key] == std::vector<unsigned int>({ 1, 2 }));
                        ++visible;
                    }
                }
                LOG_OUTPUT(L"%d visible day items received phases 1 and 2.", visible);
                VERIFY_IS_TRUE(visible >= 7);
                for (auto phase : log->recycleCallbackPhases)
                {
                    VERIFY_ARE_EQUAL(1u, phase);
                }
            });
        };
        verifyVisibleItems();

        LOG_OUTPUT(L"Focus 2000-11-16 so its container is kept while it is scrolled away.");
        RunOnUIThread([&]()
        {
            auto dayItem = FindRealizedDayItem(calendarView, november16);
            VERIFY_IS_NOT_NULL(dayItem);
            if (dayItem)
            {
                VERIFY_IS_TRUE(dayItem->Focus(xaml::FocusState::Keyboard));
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Scroll backward to March 2000.");
        RunOnUIThread([&]() { calendarView->SetDisplayDate(MakeEnUsGregorianDate(2000, 3, 15)); });
        WaitForRequestedPhases(calendarView, log, true);
        verifyVisibleItems();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"%d recycle events, %d recycle callbacks.", log->recycleEvents, static_cast<int>(log->recycleCallbackPhases.size()));
            VERIFY_IS_TRUE(log->recycleEvents > 0);
        });

        LOG_OUTPUT(L"Scroll back to November 2000.");
        RunOnUIThread([&]() { calendarView->SetDisplayDate(november15); });
        WaitForRequestedPhases(calendarView, log, true);
        verifyVisibleItems();
        RunOnUIThread([&]()
        {
            auto focused = dynamic_cast<xaml_controls::CalendarViewDayItem^>(xaml_input::FocusManager::GetFocusedElement(calendarView->XamlRoot));
            VERIFY_IS_NOT_NULL(focused);
            VERIFY_IS_TRUE(focused && IsSameEnUsGregorianDay(november16, focused->Date));
        });
    }

    void CalendarViewItemsCoverageIntegrationTests::VerifyPhasedCallbacksAfterBackwardPanWithinOneFrame()
    {
        TestCleanupWrapper cleanup;
        auto log = std::make_shared<PhaseLog>();
        std::weak_ptr<PhaseLog> weakLog = log;
        auto cicRegistration = CreateSafeEventRegistration(xaml_controls::CalendarView, CalendarViewDayItemChanging);

        RunOnUIThread([&]()
        {
            log->callback = ref new DayItemHandler([weakLog](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                auto state = weakLog.lock();
                if (!state)
                {
                    return;
                }
                state->received[GetDayKey(args->Item->Date)].push_back(args->Phase);
                if (args->Phase == 1)
                {
                    Request(*state, args, 2);
                }
            });
        });

        auto calendarView = LoadCalendarView([&]()
        {
            auto view = CreatePinnedCalendarView(MakeEnUsGregorianDate(2000, 1, 1), MakeEnUsGregorianDate(2001, 12, 31), MakeEnUsGregorianDate(2000, 11, 15));
            cicRegistration.Attach(view, ref new DayItemHandler([weakLog](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                auto state = weakLog.lock();
                if (state && !args->InRecycleQueue && args->Phase == 0)
                {
                    int key = GetDayKey(args->Item->Date);
                    state->requested[key].clear();
                    state->received[key].clear();
                    Request(*state, args, 1);
                }
            }));
            return view;
        });
        WaitForRequestedPhases(calendarView, log, true);

        auto verifyVisibleItems = [&](const wchar_t* stage)
        {
            RunOnUIThread([&]()
            {
                auto viewport = GetMonthViewport(calendarView);
                VERIFY_IS_NOT_NULL(viewport);
                int visible = 0;
                for (auto dayItem : GetRealizedDayItems(calendarView))
                {
                    if (viewport && IsFullyInViewport(dayItem, viewport))
                    {
                        int key = GetDayKey(dayItem->Date);
                        VERIFY_IS_TRUE(log->requested[key] == std::vector<unsigned int>({ 1, 2 }));
                        VERIFY_IS_TRUE(log->received[key] == std::vector<unsigned int>({ 1, 2 }));
                        if (log->received[key] != std::vector<unsigned int>({ 1, 2 }))
                        {
                            LOG_OUTPUT(L"Day %d received %d callbacks.", key, static_cast<int>(log->received[key].size()));
                        }
                        ++visible;
                    }
                }
                LOG_OUTPUT(L"%s: %d visible day items received phases 1 and 2.", stage, visible);
                VERIFY_IS_TRUE(visible >= 7);
            });
        };
        verifyVisibleItems(L"Loaded");

        LOG_OUTPUT(L"Pan backward two rows at a time, laying out after each step, within one UI thread callback (one frame).");
        double startOffset = 0;
        double firstOffset = 0;
        double secondOffset = 0;
        double rowHeight = 0;
        RunOnUIThread([&]()
        {
            auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(GetMonthViewport(calendarView));
            auto dayItem = FindRealizedDayItem(calendarView, MakeEnUsGregorianDate(2000, 11, 15));
            VERIFY_IS_NOT_NULL(scrollViewer);
            VERIFY_IS_NOT_NULL(dayItem);
            if (!scrollViewer || !dayItem)
            {
                return;
            }
            rowHeight = dayItem->ActualHeight;
            startOffset = scrollViewer->VerticalOffset;
            scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(startOffset - 2 * rowHeight), nullptr, true);
            calendarView->UpdateLayout();
            firstOffset = scrollViewer->VerticalOffset;
            scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(firstOffset - 2 * rowHeight), nullptr, true);
            calendarView->UpdateLayout();
            secondOffset = scrollViewer->VerticalOffset;
        });
        LOG_OUTPUT(L"Row height %f; vertical offsets %f -> %f -> %f.", rowHeight, startOffset, firstOffset, secondOffset);
        VERIFY_IS_TRUE(rowHeight > 0);
        VERIFY_IS_TRUE(startOffset > 4 * rowHeight);
        VERIFY_IS_TRUE(firstOffset < startOffset - rowHeight);
        VERIFY_IS_TRUE(secondOffset < firstOffset - rowHeight);
        WaitForRequestedPhases(calendarView, log, true);
        verifyVisibleItems(L"After the two-step pan");

        LOG_OUTPUT(L"Animated pan backward by a few more rows.");
        double animatedTarget = 0;
        auto viewChangedEvent = std::make_shared<Event>();
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        RunOnUIThread([&]()
        {
            auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(GetMonthViewport(calendarView));
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (scrollViewer)
            {
                viewChangedRegistration.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                    [viewChangedEvent](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                {
                    if (!args->IsIntermediate)
                    {
                        viewChangedEvent->Set();
                    }
                }));
                animatedTarget = scrollViewer->VerticalOffset - 5 * rowHeight;
                scrollViewer->ChangeView(nullptr, ref new Platform::Box<double>(animatedTarget), nullptr, false);
            }
        });
        viewChangedEvent->WaitForDefault();
        WaitForRequestedPhases(calendarView, log, true);
        RunOnUIThread([&]()
        {
            auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(GetMonthViewport(calendarView));
            double finalOffset = scrollViewer ? scrollViewer->VerticalOffset : 0;
            LOG_OUTPUT(L"Animated pan target %f, final offset %f.", animatedTarget, finalOffset);
            VERIFY_IS_TRUE(finalOffset < secondOffset - rowHeight);
        });
        verifyVisibleItems(L"After the animated pan");
    }

    void CalendarViewItemsCoverageIntegrationTests::VerifyPendingPhaseWorkIsDiscardedOnXamlShutdown()
    {
        TestCleanupWrapper cleanup;
        // Every callback registers the next phase, so each realized item always has phase work pending until shutdown.
        // The work is processed within the per-tick budget (no UI-thread spin); the cap and the stop flag only guarantee
        // termination and are unreachable/unused before the shutdown.
        const unsigned int safetyPhaseCap = 1000000;
        auto callbackCount = std::make_shared<std::atomic<int>>(0);
        auto registeredItems = std::make_shared<std::atomic<int>>(0);
        auto itemsAtCap = std::make_shared<std::atomic<int>>(0);
        auto stopRegistering = std::make_shared<std::atomic<bool>>(false);
        auto phaseZeroCount = std::make_shared<std::atomic<int>>(0);
        auto loadedEvent = std::make_shared<Event>();
        auto callback = std::make_shared<DayItemHandler^>(nullptr);
        std::weak_ptr<DayItemHandler^> weakCallback = callback;

        RunOnUIThread([&]()
        {
            *callback = ref new DayItemHandler([callbackCount, itemsAtCap, stopRegistering, weakCallback, safetyPhaseCap](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                ++(*callbackCount);
                auto next = weakCallback.lock();
                if (args->Phase >= safetyPhaseCap)
                {
                    ++(*itemsAtCap);
                }
                else if (next && !stopRegistering->load())
                {
                    args->RegisterUpdateCallback(args->Phase + 1, *next);
                }
            });

            auto calendarView = CreatePinnedCalendarView(MakeEnUsGregorianDate(2000, 1, 1), MakeEnUsGregorianDate(2001, 12, 31), MakeEnUsGregorianDate(2000, 11, 15));
            calendarView->CalendarViewDayItemChanging += ref new DayItemHandler([weakCallback, registeredItems](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                auto next = weakCallback.lock();
                if (next && !args->InRecycleQueue && args->Phase == 0)
                {
                    ++(*registeredItems);
                    args->RegisterUpdateCallback(1, *next);
                }
            });
            calendarView->Loaded += ref new xaml::RoutedEventHandler([loadedEvent](Platform::Object^, xaml::RoutedEventArgs^) { loadedEvent->Set(); });
            TestServices::WindowHelper->WindowContent = calendarView;
        });
        loadedEvent->WaitForDefault();

        LOG_OUTPUT(L"Let the phase work run for a while (bounded wait; no VERIFY until XAML is initialized again).");
        for (int i = 0; i < 100 && callbackCount->load() <= 2 * registeredItems->load(); ++i)
        {
            Sleep(50);
        }
        int countBeforeShutdown = callbackCount->load();

        LOG_OUTPUT(L"Shut down XAML while every day item still has a pending phase.");
        int countAtShutdown = 0;
        int registered = 0;
        int atCap = 0;
        {
            // XAML is initialized again even if the shutdown throws, so no failure leaves the host without XAML.
            auto reinitializeXaml = wil::scope_exit([stopRegistering]()
            {
                stopRegistering->store(true);
                try
                {
                    TestServices::WindowHelper->InitializeXaml();
                }
                catch (...)
                {
                    LOG_OUTPUT(L"InitializeXaml after the shutdown failed.");
                }
            });
            TestServices::WindowHelper->ShutdownXaml();
            countAtShutdown = callbackCount->load();
            registered = registeredItems->load();
            atCap = itemsAtCap->load();
        }
        LOG_OUTPUT(L"%d items registered phase work; %d callbacks ran before shutdown was requested, %d when it returned; %d items reached the safety cap.",
            registered, countBeforeShutdown, countAtShutdown, atCap);

        LOG_OUTPUT(L"Precondition: phase work was running and still pending for every item at shutdown.");
        VERIFY_IS_TRUE(registered > 0);
        VERIFY_IS_TRUE(countBeforeShutdown > registered);
        VERIFY_ARE_EQUAL(0, atCap);
        if (registered == 0 || countBeforeShutdown <= registered || atCap != 0)
        {
            return;
        }

        LOG_OUTPUT(L"A new CalendarView loads and realizes its day items after XAML is initialized again.");
        auto calendarView = LoadCalendarView([&]()
        {
            auto view = CreatePinnedCalendarView(MakeEnUsGregorianDate(2000, 1, 1), MakeEnUsGregorianDate(2001, 12, 31), MakeEnUsGregorianDate(2000, 11, 15));
            view->CalendarViewDayItemChanging += ref new DayItemHandler([phaseZeroCount](xaml_controls::CalendarView^, xaml_controls::CalendarViewDayItemChangingEventArgs^ args)
            {
                if (!args->InRecycleQueue && args->Phase == 0)
                {
                    ++(*phaseZeroCount);
                }
            });
            return view;
        });

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(phaseZeroCount->load() >= 28);
            VERIFY_IS_NOT_NULL(FindRealizedDayItem(calendarView, MakeEnUsGregorianDate(2000, 11, 15)));
            LOG_OUTPUT(L"No callback of the discarded work ran after shutdown.");
            VERIFY_ARE_EQUAL(countAtShutdown, callbackCount->load());
        });
    }

} } } } } }
