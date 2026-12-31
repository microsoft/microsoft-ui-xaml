// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TimePickerCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <algorithm>
#include <collection.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include "FocusTestHelper.h"

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TimePicker {

    namespace
    {
        // Legacy template: ComboBox parts that TimePicker moves into the hosts in the order of the time pattern.
        const wchar_t* c_selectorTemplate =
            L"<ControlTemplate " XAML_NAMESPACES L" TargetType='TimePicker'>"
            L"  <Border x:Name='LayoutRoot'>"
            L"    <StackPanel Orientation='Horizontal'>"
            L"      <Border x:Name='FirstPickerHost'><ComboBox x:Name='HourPicker'/></Border>"
            L"      <Border x:Name='SecondPickerHost'><ComboBox x:Name='MinutePicker'/></Border>"
            L"      <Border x:Name='ThirdPickerHost'><ComboBox x:Name='PeriodPicker'/></Border>"
            L"    </StackPanel>"
            L"  </Border>"
            L"</ControlTemplate>";

        const wchar_t* c_flyoutButtonTemplate =
            L"<ControlTemplate " XAML_NAMESPACES L" TargetType='TimePicker'><Button x:Name='FlyoutButton'/></ControlTemplate>";

        const wchar_t* c_noFlyoutButtonTemplate =
            L"<ControlTemplate " XAML_NAMESPACES L" TargetType='TimePicker'><Border x:Name='LayoutRoot' Width='120' Height='32' Background='Gray'/></ControlTemplate>";

        const wchar_t* c_hostNames[] = { L"FirstPickerHost", L"SecondPickerHost", L"ThirdPickerHost" };

        const INT64 c_ticksPerMinute = 600000000LL;

        wf::TimeSpan MakeTime(int hours, int minutes)
        {
            wf::TimeSpan time;
            time.Duration = (hours * 60LL + minutes) * c_ticksPerMinute;
            return time;
        }

        void VerifyTime(wf::TimeSpan actual, int hours, int minutes)
        {
            LOG_OUTPUT(L"Time: %lld minutes", actual.Duration / c_ticksPerMinute);
            VERIFY_ARE_EQUAL(MakeTime(hours, minutes).Duration, actual.Duration);
        }

        xaml_controls::ControlTemplate^ LoadTemplate(const wchar_t* markup)
        {
            return safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
        }

        // Pins the language TimePicker formats with until the returned guard restores the previous override.
        auto OverrideLanguage(Platform::String^ language)
        {
            Platform::String^ previous = wg::ApplicationLanguages::PrimaryLanguageOverride;
            wg::ApplicationLanguages::PrimaryLanguageOverride = language;
            return wil::scope_exit([previous]()
            {
                try
                {
                    wg::ApplicationLanguages::PrimaryLanguageOverride = previous;
                }
                catch (...)
                {
                    LOG_ERROR(L"Restoring PrimaryLanguageOverride failed.");
                }
            });
        }

        bool Contains(Platform::String^ text, const wchar_t* part)
        {
            return text != nullptr && std::wstring(text->Data()).find(part) != std::wstring::npos;
        }

        bool IsSameObject(Platform::Object^ lhs, Platform::Object^ rhs)
        {
            if (lhs == nullptr || rhs == nullptr)
            {
                return lhs == nullptr && rhs == nullptr;
            }
            Microsoft::WRL::ComPtr<IUnknown> lhsUnknown;
            Microsoft::WRL::ComPtr<IUnknown> rhsUnknown;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(lhs)->QueryInterface(IID_PPV_ARGS(&lhsUnknown)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(rhs)->QueryInterface(IID_PPV_ARGS(&rhsUnknown)));
            return lhsUnknown.Get() == rhsUnknown.Get();
        }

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

        xaml_controls::Border^ GetHost(xaml_controls::TimePicker^ picker, const wchar_t* hostName)
        {
            return dynamic_cast<xaml_controls::Border^>(TreeHelper::GetVisualChildByName(picker, ref new Platform::String(hostName)));
        }

        // Returns the x:Name of the element a host Border currently holds (null when it holds nothing).
        Platform::String^ GetHostedName(xaml_controls::TimePicker^ picker, const wchar_t* hostName)
        {
            auto host = GetHost(picker, hostName);
            VERIFY_IS_NOT_NULL(host);
            auto child = host ? dynamic_cast<xaml::FrameworkElement^>(host->Child) : nullptr;
            return child ? child->Name : nullptr;
        }

        int GetHostIndexOf(xaml_controls::TimePicker^ picker, const wchar_t* elementName)
        {
            for (int i = 0; i < 3; ++i)
            {
                auto name = GetHostedName(picker, c_hostNames[i]);
                if (name != nullptr && name == ref new Platform::String(elementName))
                {
                    return i;
                }
            }
            return -1;
        }

        xaml_controls::ComboBox^ FindSelector(xaml_controls::TimePicker^ picker, const wchar_t* selectorName)
        {
            for (auto hostName : c_hostNames)
            {
                auto host = GetHost(picker, hostName);
                auto comboBox = host ? dynamic_cast<xaml_controls::ComboBox^>(host->Child) : nullptr;
                if (comboBox && comboBox->Name == ref new Platform::String(selectorName))
                {
                    return comboBox;
                }
            }
            return nullptr;
        }

        void VerifyItems(xaml_controls::ComboBox^ comboBox, const std::vector<std::wstring>& expected)
        {
            VERIFY_IS_NOT_NULL(comboBox);
            if (!comboBox)
            {
                return;
            }
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(expected.size()), comboBox->Items->Size);
            for (unsigned int i = 0; i < expected.size() && i < comboBox->Items->Size; ++i)
            {
                VERIFY_ARE_EQUAL(ref new Platform::String(expected[i].c_str()), dynamic_cast<Platform::String^>(comboBox->Items->GetAt(i)));
            }
        }

        std::vector<std::wstring> NumberStrings(int first, int count, int step = 1, bool twoDigits = false)
        {
            std::vector<std::wstring> result;
            for (int i = 0; i < count; ++i)
            {
                int value = first + i * step;
                std::wstring text = std::to_wstring(value);
                result.push_back((twoDigits && value < 10) ? L"0" + text : text);
            }
            return result;
        }

        // Formats a time of day the way the en-US-pinned formatter of the app does, on an arbitrary date.
        Platform::String^ FormatTime(Platform::String^ formatTemplate, wf::TimeSpan time, Platform::String^ clock)
        {
            auto calendar = ref new wg::Calendar();
            calendar->ChangeClock(wg::ClockIdentifiers::TwentyFourHour);
            calendar->Day = 1;
            calendar->Year = 2011;
            calendar->Month = 7;
            calendar->Day = 15;
            calendar->Hour = 0;
            calendar->Minute = 0;
            calendar->Second = 0;
            calendar->Nanosecond = 0;
            auto date = calendar->GetDateTime();
            date.UniversalTime += time.Duration;

            auto formatter = ref new wg::DateTimeFormatting::DateTimeFormatter(formatTemplate);
            formatter = ref new wg::DateTimeFormatting::DateTimeFormatter(formatTemplate, formatter->Languages, formatter->GeographicRegion, formatter->Calendar, clock);
            return formatter->Format(date);
        }

        void ConfigureSelectorPicker(xaml_controls::TimePicker^ picker)
        {
            picker->Template = LoadTemplate(c_selectorTemplate);
            picker->ClockIdentifier = wg::ClockIdentifiers::TwelveHour;
            picker->MinuteIncrement = 15;
            picker->Time = MakeTime(13, 30);
        }

        xaml_controls::TimePicker^ LoadTimePicker(std::function<void(xaml_controls::TimePicker^)> configure, xaml_controls::StackPanel^* rootOut = nullptr)
        {
            xaml_controls::TimePicker^ picker = nullptr;
            xaml_controls::StackPanel^ root = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::TimePicker, Loaded);

            RunOnUIThread([&]()
            {
                picker = ref new xaml_controls::TimePicker();
                configure(picker);
                loadedRegistration.Attach(picker, [loadedEvent]() { loadedEvent->Set(); });
                root = ref new xaml_controls::StackPanel();
                root->Children->Append(picker);
                TestServices::WindowHelper->WindowContent = root;
            });

            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            if (rootOut)
            {
                *rootOut = root;
            }
            return picker;
        }

        unsigned int GetOpenPopupCount()
        {
            unsigned int count = 0;
            RunOnUIThread([&]()
            {
                count = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(TestServices::WindowHelper->WindowContent->XamlRoot)->Size;
            });
            return count;
        }

        // The text blocks in the button are hidden from screen readers. All that they get is the name of the button.
        // Returned without the direction marks of the time formatter, and with plain spaces.
        std::wstring GetFlyoutButtonName(xaml_controls::TimePicker^ picker)
        {
            auto button = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(picker, L"FlyoutButton"));
            VERIFY_IS_NOT_NULL(button);
            auto name = button ? xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button)->GetName() : nullptr;
            std::wstring result = name != nullptr ? name->Data() : L"";
            result.erase(std::remove(result.begin(), result.end(), L'\u200E'), result.end());
            std::replace(result.begin(), result.end(), L'\u00A0', L' ');
            std::replace(result.begin(), result.end(), L'\u202F', L' ');
            return result;
        }

        // Verifies that the button's name starts with the label and then the whole time. The hour may have a leading zero.
        void VerifyNameHasTime(xaml_controls::TimePicker^ picker, const std::wstring& label, const std::wstring& time)
        {
            auto name = GetFlyoutButtonName(picker);
            VERIFY_IS_TRUE(name.find(label + L" " + time + L" ") == 0 || name.find(label + L" 0" + time + L" ") == 0,
                WEX::Common::String().Format(L"The time is '%s', the button's name is '%s'", time.c_str(), name.c_str()));
        }

        // Verifies that these texts for hour, minute and period are visible in the button.
        void VerifyShownTime(xaml_controls::TimePicker^ picker, const std::vector<std::wstring>& shownTexts)
        {
            const wchar_t* textBlockNames[] = { L"HourTextBlock", L"MinuteTextBlock", L"PeriodTextBlock" };
            for (size_t i = 0; i < shownTexts.size(); ++i)
            {
                auto textBlock = dynamic_cast<xaml_controls::TextBlock^>(TreeHelper::GetVisualChildByName(picker, ref new Platform::String(textBlockNames[i])));
                VERIFY_IS_NOT_NULL(textBlock);
                if (textBlock)
                {
                    VERIFY_ARE_EQUAL(ref new Platform::String(shownTexts[i].c_str()), textBlock->Text);
                }
                for (xaml::DependencyObject^ current = textBlock; current != nullptr && !current->Equals(picker); current = xaml_media::VisualTreeHelper::GetParent(current))
                {
                    auto element = dynamic_cast<xaml::UIElement^>(current);
                    VERIFY_IS_TRUE(element != nullptr && element->Visibility == xaml::Visibility::Visible);
                }
            }
        }

        typedef std::vector<std::pair<wf::TimeSpan, wf::TimeSpan>> TimeChanges;
    }

    bool TimePickerCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TimePickerCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TimePickerCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TimePickerCoverageIntegrationTests::VerifySelectorTemplatePopulatesSelectors()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
        {
            ConfigureSelectorPicker(timePicker);
            timePicker->Header = L"Alarm";
        });

        Platform::String^ hourName = nullptr;
        Platform::String^ minuteName = nullptr;
        Platform::String^ periodName = nullptr;
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"en-US writes hour, minute, period: the parts are hosted in that order.");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"HourPicker"), GetHostedName(picker, L"FirstPickerHost"));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"MinutePicker"), GetHostedName(picker, L"SecondPickerHost"));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"PeriodPicker"), GetHostedName(picker, L"ThirdPickerHost"));
            for (auto hostName : c_hostNames)
            {
                auto host = GetHost(picker, hostName);
                VERIFY_IS_TRUE(host && host->Visibility == xaml::Visibility::Visible);
            }

            auto hourPicker = FindSelector(picker, L"HourPicker");
            auto minutePicker = FindSelector(picker, L"MinutePicker");
            auto periodPicker = FindSelector(picker, L"PeriodPicker");
            VERIFY_IS_NOT_NULL(hourPicker);
            VERIFY_IS_NOT_NULL(minutePicker);
            VERIFY_IS_NOT_NULL(periodPicker);
            if (!hourPicker || !minutePicker || !periodPicker)
            {
                return;
            }

            LOG_OUTPUT(L"A 12-hour clock lists 12, 1 ... 11; MinuteIncrement 15 lists 00, 15, 30, 45.");
            auto hours = NumberStrings(1, 11);
            hours.insert(hours.begin(), L"12");
            VerifyItems(hourPicker, hours);
            VerifyItems(minutePicker, NumberStrings(0, 4, 15, true));
            VerifyItems(periodPicker, {
                FormatTime(L"{period.abbreviated(2)}", MakeTime(1, 0), wg::ClockIdentifiers::TwelveHour)->Data(),
                FormatTime(L"{period.abbreviated(2)}", MakeTime(13, 0), wg::ClockIdentifiers::TwelveHour)->Data() });
            VERIFY_ARE_NOT_EQUAL(dynamic_cast<Platform::String^>(periodPicker->Items->GetAt(0)), dynamic_cast<Platform::String^>(periodPicker->Items->GetAt(1)));

            LOG_OUTPUT(L"13:30 selects 1, 30 and the second period.");
            VERIFY_ARE_EQUAL(1, hourPicker->SelectedIndex);
            VERIFY_ARE_EQUAL(2, minutePicker->SelectedIndex);
            VERIFY_ARE_EQUAL(1, periodPicker->SelectedIndex);
            VerifyTime(picker->Time, 13, 30);

            LOG_OUTPUT(L"Each part gets a localized field name combined with the Header.");
            hourName = xaml_automation::AutomationProperties::GetName(hourPicker);
            minuteName = xaml_automation::AutomationProperties::GetName(minutePicker);
            periodName = xaml_automation::AutomationProperties::GetName(periodPicker);
            LOG_OUTPUT(L"Names: '%s', '%s', '%s'", hourName->Data(), minuteName->Data(), periodName->Data());
            VERIFY_IS_TRUE(Contains(hourName, L"Alarm") && hourName->Length() > 5);
            VERIFY_IS_TRUE(Contains(minuteName, L"Alarm") && minuteName->Length() > 5);
            VERIFY_IS_TRUE(Contains(periodName, L"Alarm") && periodName->Length() > 5);
            VERIFY_ARE_NOT_EQUAL(hourName, minuteName);
            VERIFY_ARE_NOT_EQUAL(minuteName, periodName);

            LOG_OUTPUT(L"MinuteIncrement 7 lists 00, 07 ... 56 and coerces 13:30 down to 13:28.");
            picker->MinuteIncrement = 7;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto minutePicker = FindSelector(picker, L"MinutePicker");
            VerifyItems(minutePicker, NumberStrings(0, 9, 7, true));
            if (minutePicker)
            {
                VERIFY_ARE_EQUAL(4, minutePicker->SelectedIndex);
            }
            VerifyTime(picker->Time, 13, 28);
        });

        LOG_OUTPUT(L"Without a Header a part's name is just its field name, so with a Header the field name comes first.");
        auto plainPicker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker) { ConfigureSelectorPicker(timePicker); });
        RunOnUIThread([&]()
        {
            const wchar_t* partNames[] = { L"HourPicker", L"MinutePicker", L"PeriodPicker" };
            Platform::String^ headedNames[] = { hourName, minuteName, periodName };
            Platform::String^ fieldNames[3] = {};
            for (int i = 0; i < 3; ++i)
            {
                auto part = FindSelector(plainPicker, partNames[i]);
                VERIFY_IS_NOT_NULL(part);
                if (!part)
                {
                    return;
                }
                fieldNames[i] = xaml_automation::AutomationProperties::GetName(part);
                LOG_OUTPUT(L"Field name of %s: '%s'", partNames[i], fieldNames[i]->Data());
                VERIFY_IS_TRUE(fieldNames[i]->Length() > 0 && !Contains(fieldNames[i], L"Alarm"));
                VERIFY_ARE_EQUAL(Platform::String::Concat(fieldNames[i], ref new Platform::String(L"Alarm")), headedNames[i]);
            }
            VERIFY_ARE_NOT_EQUAL(fieldNames[0], fieldNames[1]);
            VERIFY_ARE_NOT_EQUAL(fieldNames[1], fieldNames[2]);
        });
    }

    void TimePickerCoverageIntegrationTests::VerifySelectorSelectionChangesUpdateTime()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");
        auto changes = std::make_shared<TimeChanges>();
        auto timeChangedRegistration = CreateSafeEventRegistration(xaml_controls::TimePicker, TimeChanged);

        auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
        {
            ConfigureSelectorPicker(timePicker);
            timePicker->Time = MakeTime(1, 30);
        });

        RunOnUIThread([&]()
        {
            timeChangedRegistration.Attach(picker, ref new wf::EventHandler<xaml_controls::TimePickerValueChangedEventArgs^>(
                [changes](Platform::Object^, xaml_controls::TimePickerValueChangedEventArgs^ args)
            {
                changes->emplace_back(args->OldTime, args->NewTime);
            }));
        });

        struct Step
        {
            const wchar_t* selector;
            int index;
            int hours, minutes;
        };
        const Step steps[] =
        {
            { L"HourPicker", 0, 0, 30 },     // index 0 is 12 AM: midnight
            { L"PeriodPicker", 1, 12, 30 },  // 12 PM: noon
            { L"MinutePicker", 3, 12, 45 },
        };

        int previousHours = 1, previousMinutes = 30;
        for (const auto& step : steps)
        {
            LOG_OUTPUT(L"Select index %d of %s.", step.index, step.selector);
            RunOnUIThread([&]()
            {
                changes->clear();
                auto selector = FindSelector(picker, step.selector);
                VERIFY_IS_NOT_NULL(selector);
                if (selector && static_cast<int>(selector->Items->Size) > step.index)
                {
                    selector->SelectedIndex = step.index;
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VerifyTime(picker->Time, step.hours, step.minutes);
                VERIFY_IS_NOT_NULL(picker->SelectedTime);
                VERIFY_ARE_EQUAL(picker->Time.Duration, picker->SelectedTime->Value.Duration);
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(changes->size()));
                if (changes->size() == 1)
                {
                    VerifyTime((*changes)[0].first, previousHours, previousMinutes);
                    VerifyTime((*changes)[0].second, step.hours, step.minutes);
                }
            });
            previousHours = step.hours;
            previousMinutes = step.minutes;
        }

        LOG_OUTPUT(L"Switch to a 24-hour clock.");
        RunOnUIThread([&]()
        {
            changes->clear();
            picker->ClockIdentifier = wg::ClockIdentifiers::TwentyFourHour;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto hourPicker = FindSelector(picker, L"HourPicker");
            VerifyItems(hourPicker, NumberStrings(0, 24));
            VERIFY_IS_NULL(FindSelector(picker, L"PeriodPicker"));
            int hourHost = GetHostIndexOf(picker, L"HourPicker");
            int minuteHost = GetHostIndexOf(picker, L"MinutePicker");
            VERIFY_IS_TRUE(hourHost >= 0 && minuteHost > hourHost);
            for (int i = 0; i < 3; ++i)
            {
                if (i != hourHost && i != minuteHost)
                {
                    auto host = GetHost(picker, c_hostNames[i]);
                    VERIFY_IS_NOT_NULL(host);
                    if (host)
                    {
                        VERIFY_IS_NULL(host->Child);
                        VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, host->Visibility);
                    }
                }
            }
            auto minutePicker = FindSelector(picker, L"MinutePicker");
            if (hourPicker && minutePicker)
            {
                VERIFY_ARE_EQUAL(12, hourPicker->SelectedIndex);
                VERIFY_ARE_EQUAL(3, minutePicker->SelectedIndex);
            }
            VerifyTime(picker->Time, 12, 45);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(changes->size()));

            if (hourPicker && hourPicker->Items->Size > 23)
            {
                hourPicker->SelectedIndex = 23;
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyTime(picker->Time, 23, 45);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(changes->size()));
        });
    }

    void TimePickerCoverageIntegrationTests::VerifyMinuteIncrementAndTimeCoercionBoundaries()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
        {
            timePicker->ClockIdentifier = wg::ClockIdentifiers::TwelveHour;
        });

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"00:30 on a 12-hour clock stays 00:30 (12:30 AM), not noon.");
            picker->Time = MakeTime(0, 30);
            VerifyTime(picker->Time, 0, 30);
            VERIFY_IS_NOT_NULL(picker->SelectedTime);
            VERIFY_ARE_EQUAL(MakeTime(0, 30).Duration, picker->SelectedTime->Value.Duration);

            LOG_OUTPUT(L"A Time of 24 hours or more wraps to the time of day; seconds are dropped.");
            picker->Time = MakeTime(25, 10);
            VerifyTime(picker->Time, 1, 10);
            auto withSeconds = MakeTime(10, 37);
            withSeconds.Duration += 45 * 10000000LL;
            picker->Time = withSeconds;
            VerifyTime(picker->Time, 10, 37);

            LOG_OUTPUT(L"MinuteIncrement 0 only allows whole hours.");
            picker->Time = MakeTime(10, 37);
            VerifyTime(picker->Time, 10, 37);
            picker->MinuteIncrement = 0;
            VerifyTime(picker->Time, 10, 0);
            picker->Time = MakeTime(15, 59);
            VerifyTime(picker->Time, 15, 0);
            picker->MinuteIncrement = 1;

            LOG_OUTPUT(L"MinuteIncrement outside 0-59 is rejected.");
            // TimePicker::OnMinuteIncrementChanged (TimePicker_Partial.cpp:~273) reads the "old" value from the new one, so
            // a rejected MinuteIncrement is not reverted; the value after a rejected set is neither asserted nor relied on
            // and 1 is restored explicitly. Once the product reverts it, assert MinuteIncrement stays 1 after each rejected set.
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { picker->MinuteIncrement = 60; }));
            picker->MinuteIncrement = 1;
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { picker->MinuteIncrement = -1; }));
            picker->MinuteIncrement = 1;

            LOG_OUTPUT(L"A negative Time (other than the null sentinel) is rejected.");
            picker->Time = MakeTime(8, 5);
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { picker->Time = MakeTime(0, -1); }));

            LOG_OUTPUT(L"A valid Time is still accepted afterwards.");
            picker->Time = MakeTime(9, 41);
            VerifyTime(picker->Time, 9, 41);
        });
    }

    void TimePickerCoverageIntegrationTests::VerifyInvalidClockIdentifierRevertsToLastValidValue()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
        {
            timePicker->ClockIdentifier = wg::ClockIdentifiers::TwentyFourHour;
            timePicker->Time = MakeTime(17, 5);
        });

        RunOnUIThread([&]()
        {
            auto hourText = dynamic_cast<xaml_controls::TextBlock^>(TreeHelper::GetVisualChildByName(picker, L"HourTextBlock"));
            VERIFY_IS_NOT_NULL(hourText);
            if (!hourText)
            {
                return;
            }
            VERIFY_ARE_EQUAL(ref new Platform::String(L"17"), hourText->Text);

            HRESULT hr = CaptureHResult([&]() { picker->ClockIdentifier = L"13HourClock"; });
            LOG_OUTPUT(L"Assigning 13HourClock returned 0x%08x", hr);
            VERIFY_IS_TRUE(FAILED(hr));
            VERIFY_ARE_EQUAL(wg::ClockIdentifiers::TwentyFourHour, picker->ClockIdentifier);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"17"), hourText->Text);
            VerifyTime(picker->Time, 17, 5);

            LOG_OUTPUT(L"A valid clock still applies afterwards.");
            picker->ClockIdentifier = wg::ClockIdentifiers::TwelveHour;
            VERIFY_ARE_EQUAL(ref new Platform::String(L"5"), hourText->Text);
        });
    }

    void TimePickerCoverageIntegrationTests::VerifyAltArrowKeysOpenFlyout()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");
        auto keys = std::make_shared<std::vector<std::pair<::Windows::System::VirtualKey, bool>>>();
        auto closePopups = wil::scope_exit([]()
        {
            try
            {
                RunOnUIThread([]()
                {
                    auto content = TestServices::WindowHelper->WindowContent;
                    if (content && content->XamlRoot)
                    {
                        for (auto popup : xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(content->XamlRoot))
                        {
                            popup->IsOpen = false;
                        }
                    }
                });
            }
            catch (...)
            {
            }
        });

        xaml_controls::StackPanel^ root = nullptr;
        auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
        {
            timePicker->ClockIdentifier = wg::ClockIdentifiers::TwelveHour;
            timePicker->Time = MakeTime(9, 30);
        }, &root);

        RunOnUIThread([&]()
        {
            root->AddHandler(xaml::UIElement::KeyDownEvent, ref new xaml_input::KeyEventHandler(
                [keys](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
            {
                keys->emplace_back(args->Key, args->Handled);
            }), true);
        });

        // Focus stays inside the picker (on its FlyoutButton) after the flyout closes; GotFocus doesn't fire again in that
        // case, so only ask FocusTestHelper to focus the picker when the focus is somewhere else.
        auto ensurePickerFocus = [&]()
        {
            bool hasFocus = false;
            RunOnUIThread([&]()
            {
                auto focused = dynamic_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(picker->XamlRoot));
                hasFocus = focused && (IsSameObject(focused, picker) || TreeHelper::IsAncestorOf(picker, focused));
            });
            if (!hasFocus)
            {
                FocusTestHelper::EnsureFocus(picker, xaml::FocusState::Keyboard);
            }
        };
        auto lastHandled = [&](::Windows::System::VirtualKey key) -> int
        {
            int handled = -1;
            RunOnUIThread([&]()
            {
                for (const auto& entry : *keys)
                {
                    if (entry.first == key)
                    {
                        handled = entry.second ? 1 : 0;
                    }
                }
            });
            return handled;
        };

        struct OpenCase
        {
            const wchar_t* keySequence;
            ::Windows::System::VirtualKey key;
        };
        const OpenCase openCases[] =
        {
            { L"$d$_alt#$d$_down#$u$_down#$u$_alt", ::Windows::System::VirtualKey::Down },
            { L"$d$_alt#$d$_up#$u$_up#$u$_alt", ::Windows::System::VirtualKey::Up },
        };

        for (const auto& openCase : openCases)
        {
            ensurePickerFocus();
            RunOnUIThread([&]() { keys->clear(); });

            LOG_OUTPUT(L"Press %s", openCase.keySequence);
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(openCase.keySequence));
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot);
                VERIFY_ARE_EQUAL(1u, popups->Size);
                if (popups->Size == 1)
                {
                    VERIFY_IS_NOT_NULL(dynamic_cast<xaml_controls::TimePickerFlyoutPresenter^>(popups->GetAt(0)->Child));
                }
            });
            VERIFY_ARE_EQUAL(1, lastHandled(openCase.key));

            LOG_OUTPUT(L"Escape closes the flyout without changing the time.");
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc");
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(0u, GetOpenPopupCount());
            RunOnUIThread([&]() { VerifyTime(picker->Time, 9, 30); });
        }

        LOG_OUTPUT(L"Down without Alt doesn't open the flyout and isn't handled by the TimePicker.");
        ensurePickerFocus();
        RunOnUIThread([&]() { keys->clear(); });
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_down#$u$_down");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0u, GetOpenPopupCount());
        VERIFY_ARE_EQUAL(0, lastHandled(::Windows::System::VirtualKey::Down));

        LOG_OUTPUT(L"A template without a FlyoutButton ignores Alt+Down.");
        RunOnUIThread([&]()
        {
            picker->Template = LoadTemplate(c_noFlyoutButtonTemplate);
            picker->IsTabStop = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        ensurePickerFocus();
        RunOnUIThread([&]() { keys->clear(); });
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_alt#$d$_down#$u$_down#$u$_alt");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0u, GetOpenPopupCount());
        VERIFY_ARE_EQUAL(0, lastHandled(::Windows::System::VirtualKey::Down));
    }

    void TimePickerCoverageIntegrationTests::VerifyHostOrderForRtlAndPeriodFirstLocales()
    {
        TestCleanupWrapper cleanup;

        struct Case
        {
            const wchar_t* language;
            bool isRightToLeft;
            bool expectPeriodFirst;      // ja-JP writes the period (gozen/gogo) before the time
            bool expectMinuteBeforeHour; // ar swaps hour and minute for the right-to-left layout
        };
        const Case cases[] =
        {
            { L"ja-JP", false, true, false },
            { L"ar", true, false, true },
        };

        for (const auto& testCase : cases)
        {
            LOG_OUTPUT(L"Language %s", testCase.language);
            auto languageGuard = OverrideLanguage(ref new Platform::String(testCase.language));
            auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
            {
                timePicker->ClockIdentifier = wg::ClockIdentifiers::TwelveHour;
                timePicker->Time = MakeTime(14, 20);
            });

            RunOnUIThread([&]()
            {
                // The fields follow the order of the language's 12-hour "hour minute" pattern. On a right-to-left
                // layout hour and minute are swapped so that the numerals still read left to right.
                auto formatter = ref new wg::DateTimeFormatting::DateTimeFormatter(L"hour minute");
                formatter = ref new wg::DateTimeFormatting::DateTimeFormatter(L"hour minute", formatter->Languages, formatter->GeographicRegion, formatter->Calendar, wg::ClockIdentifiers::TwelveHour);
                std::wstring pattern = formatter->Patterns->GetAt(0)->Data();
                LOG_OUTPUT(L"Pattern: %s", pattern.c_str());
                size_t positions[] = { pattern.find(L"{hour"), pattern.find(L"{minute"), pattern.find(L"{period") };
                VERIFY_IS_TRUE(positions[0] != std::wstring::npos && positions[1] != std::wstring::npos && positions[2] != std::wstring::npos);

                int ranks[3] = {};
                for (int i = 0; i < 3; ++i)
                {
                    for (int j = 0; j < 3; ++j)
                    {
                        ranks[i] += (positions[j] < positions[i]) ? 1 : 0;
                    }
                }
                if (testCase.isRightToLeft)
                {
                    std::swap(ranks[0], ranks[1]);
                }

                LOG_OUTPUT(L"Expected hosts: hour %d, minute %d, period %d", ranks[0], ranks[1], ranks[2]);
                if (testCase.expectPeriodFirst)
                {
                    VERIFY_ARE_EQUAL(0, ranks[2]);
                    VERIFY_ARE_EQUAL(ref new Platform::String(L"PeriodTextBlock"), GetHostedName(picker, L"FirstPickerHost"));
                }
                if (testCase.expectMinuteBeforeHour)
                {
                    VERIFY_IS_TRUE(ranks[1] < ranks[0]);
                    int minuteHost = GetHostIndexOf(picker, L"MinuteTextBlock");
                    int hourHost = GetHostIndexOf(picker, L"HourTextBlock");
                    VERIFY_IS_TRUE(minuteHost >= 0 && hourHost > minuteHost);
                }

                const wchar_t* fieldNames[] = { L"HourTextBlock", L"MinuteTextBlock", L"PeriodTextBlock" };
                for (int i = 0; i < 3; ++i)
                {
                    VERIFY_ARE_EQUAL(ref new Platform::String(fieldNames[i]), GetHostedName(picker, c_hostNames[ranks[i]]));
                }

                auto layoutRoot = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(picker, L"LayoutRoot"));
                VERIFY_IS_NOT_NULL(layoutRoot);
                VERIFY_ARE_EQUAL(testCase.isRightToLeft ? xaml::FlowDirection::RightToLeft : xaml::FlowDirection::LeftToRight, layoutRoot->FlowDirection);
                VerifyTime(picker->Time, 14, 20);
            });
        }
    }

    void TimePickerCoverageIntegrationTests::VerifyFlyoutButtonOnlyTemplateAndRetemplating()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadTimePicker(ConfigureSelectorPicker);
        xaml_controls::ComboBox^ oldHourPicker = nullptr;

        RunOnUIThread([&]()
        {
            oldHourPicker = FindSelector(picker, L"HourPicker");
            VERIFY_IS_NOT_NULL(oldHourPicker);
            LOG_OUTPUT(L"Replace the ComboBox template with a template that only has a FlyoutButton.");
            picker->Template = LoadTemplate(c_flyoutButtonTemplate);
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::Button^ flyoutButton = nullptr;
        RunOnUIThread([&]()
        {
            flyoutButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(picker, L"FlyoutButton"));
            VERIFY_IS_NOT_NULL(flyoutButton);
            VERIFY_IS_NULL(FindSelector(picker, L"HourPicker"));
            if (!flyoutButton || !oldHourPicker)
            {
                return;
            }

            LOG_OUTPUT(L"The button shows the short time.");
            VERIFY_ARE_EQUAL(FormatTime(L"shorttime", MakeTime(13, 30), wg::ClockIdentifiers::TwelveHour), dynamic_cast<Platform::String^>(flyoutButton->Content));

            LOG_OUTPUT(L"The ComboBox of the replaced template no longer changes Time.");
            VERIFY_IS_TRUE(oldHourPicker->Items->Size > 5);
            if (oldHourPicker->Items->Size > 5)
            {
                oldHourPicker->SelectedIndex = 5;
            }
            VerifyTime(picker->Time, 13, 30);

            picker->Time = MakeTime(9, 15);
            VERIFY_ARE_EQUAL(FormatTime(L"shorttime", MakeTime(9, 15), wg::ClockIdentifiers::TwelveHour), dynamic_cast<Platform::String^>(flyoutButton->Content));

            LOG_OUTPUT(L"Go back to the default template.");
            picker->ClearValue(xaml_controls::Control::TemplateProperty);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (!flyoutButton)
            {
                return;
            }
            auto oldContent = dynamic_cast<Platform::String^>(flyoutButton->Content);
            auto newButton = TreeHelper::GetVisualChildByName(picker, L"FlyoutButton");
            VERIFY_IS_NOT_NULL(newButton);
            VERIFY_IS_FALSE(IsSameObject(newButton, flyoutButton));
            VERIFY_IS_NOT_NULL(TreeHelper::GetVisualChildByName(picker, L"HourTextBlock"));

            LOG_OUTPUT(L"The FlyoutButton of the replaced template is no longer updated.");
            picker->Time = MakeTime(10, 45);
            VERIFY_ARE_EQUAL(oldContent, dynamic_cast<Platform::String^>(flyoutButton->Content));
            VerifyTime(picker->Time, 10, 45);
        });
    }

    void TimePickerCoverageIntegrationTests::VerifyFlyoutButtonNameHasTimeAtMidnight()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");
        xaml_controls::StackPanel^ root = nullptr;

        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel " XAML_NAMESPACES L">"
                L"  <TimePicker x:Name='TwelveHour' Header='Alarm' ClockIdentifier='12HourClock' SelectedTime='00:00'/>"
                L"  <TimePicker x:Name='TwentyFourHour' Header='Alarm' ClockIdentifier='24HourClock' SelectedTime='00:00'/>"
                L"  <TimePicker x:Name='ButtonOnly' Header='Alarm' ClockIdentifier='12HourClock' SelectedTime='00:00'>"
                L"    <TimePicker.Template><ControlTemplate TargetType='TimePicker'><Button x:Name='FlyoutButton'/></ControlTemplate></TimePicker.Template>"
                L"  </TimePicker>"
                L"</StackPanel>"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto twelveHour = safe_cast<xaml_controls::TimePicker^>(root->FindName(L"TwelveHour"));
            auto twentyFourHour = safe_cast<xaml_controls::TimePicker^>(root->FindName(L"TwentyFourHour"));

            LOG_OUTPUT(L"Midnight is set in markup.");
            VerifyShownTime(twelveHour, { L"12", L"00", L"AM" });
            VerifyNameHasTime(twelveHour, L"Alarm", L"12:00 AM");
            VerifyShownTime(twentyFourHour, { L"0", L"00" });
            VerifyNameHasTime(twentyFourHour, L"Alarm", L"0:00");
            VerifyNameHasTime(safe_cast<xaml_controls::TimePicker^>(root->FindName(L"ButtonOnly")), L"Alarm", L"12:00 AM");

            LOG_OUTPUT(L"The time changes to one minute past midnight.");
            twelveHour->SelectedTime = ref new Platform::Box<wf::TimeSpan>(MakeTime(0, 1));
            VerifyNameHasTime(twelveHour, L"Alarm", L"12:01 AM");

            LOG_OUTPUT(L"The time changes back to midnight.");
            twelveHour->SelectedTime = ref new Platform::Box<wf::TimeSpan>(MakeTime(0, 0));
            VerifyShownTime(twelveHour, { L"12", L"00", L"AM" });
            VerifyNameHasTime(twelveHour, L"Alarm", L"12:00 AM");

            LOG_OUTPUT(L"From 13:45, a Time of exactly one day wraps to midnight.");
            twentyFourHour->Time = MakeTime(13, 45);
            VerifyNameHasTime(twentyFourHour, L"Alarm", L"13:45");
            twentyFourHour->Time = MakeTime(24, 0);
            VerifyTime(twentyFourHour->Time, 0, 0);
            VERIFY_IS_NOT_NULL(twentyFourHour->SelectedTime);
            VerifyTime(twentyFourHour->SelectedTime->Value, 0, 0);
            VerifyShownTime(twentyFourHour, { L"0", L"00" });
            VerifyNameHasTime(twentyFourHour, L"Alarm", L"0:00");
        });
    }

    void TimePickerCoverageIntegrationTests::VerifyFlyoutButtonNameHasTimeAtMidnightWithLongLabel()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
        {
            timePicker->ClockIdentifier = wg::ClockIdentifiers::TwelveHour;
        });

        RunOnUIThread([&]()
        {
            // With 246 characters the name has 259 characters without a time, and more than MAX_PATH with one.
            const size_t labelLengths[] = { 246, 1000 };
            for (auto labelLength : labelLengths)
            {
                LOG_OUTPUT(L"The time changes to midnight after the label got %d characters.", static_cast<int>(labelLength));
                picker->Header = L"Alarm";
                picker->SelectedTime = ref new Platform::Box<wf::TimeSpan>(MakeTime(13, 45));
                VerifyNameHasTime(picker, L"Alarm", L"1:45 PM");

                std::wstring longLabel(labelLength, L'x');
                picker->Header = ref new Platform::String(longLabel.c_str());
                picker->SelectedTime = ref new Platform::Box<wf::TimeSpan>(MakeTime(0, 0));
                VerifyNameHasTime(picker, longLabel, L"12:00 AM");
            }
        });
    }

    void TimePickerCoverageIntegrationTests::VerifyFlyoutButtonNameHasNoTimeWithoutSelectedTime()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
        {
            timePicker->Header = L"Alarm";
            timePicker->ClockIdentifier = wg::ClockIdentifiers::TwelveHour;
        });

        RunOnUIThread([&]()
        {
            auto verifyNameHasNoTime = [&]()
            {
                VERIFY_IS_NULL(picker->SelectedTime);
                auto name = GetFlyoutButtonName(picker);
                VERIFY_IS_TRUE(name.find(L"Alarm ") == 0 && name.find_first_of(L"0123456789") == std::wstring::npos,
                    WEX::Common::String().Format(L"No time is chosen, the button's name is '%s'", name.c_str()));
            };

            LOG_OUTPUT(L"No time was chosen yet.");
            verifyNameHasNoTime();

            LOG_OUTPUT(L"Midnight is chosen, then SelectedTime is set to null.");
            picker->SelectedTime = ref new Platform::Box<wf::TimeSpan>(MakeTime(0, 0));
            VerifyNameHasTime(picker, L"Alarm", L"12:00 AM");
            picker->SelectedTime = nullptr;
            verifyNameHasNoTime();

            LOG_OUTPUT(L"Midnight is chosen, then SelectedTime is cleared.");
            picker->SelectedTime = ref new Platform::Box<wf::TimeSpan>(MakeTime(0, 0));
            VerifyNameHasTime(picker, L"Alarm", L"12:00 AM");
            picker->ClearValue(xaml_controls::TimePicker::SelectedTimeProperty);
            verifyNameHasNoTime();
        });
    }

    void TimePickerCoverageIntegrationTests::VerifyAutomationNameFallsBackWithoutHeader()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");
        xaml_controls::TimePicker^ withHeader = nullptr;

        auto withoutHeader = LoadTimePicker([&withHeader](xaml_controls::TimePicker^)
        {
            withHeader = ref new xaml_controls::TimePicker();
            withHeader->Header = L"Alarm";
        });

        RunOnUIThread([&]()
        {
            safe_cast<xaml_controls::Panel^>(xaml_media::VisualTreeHelper::GetParent(withoutHeader))->Children->Append(withHeader);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto headerName = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(withHeader)->GetName();
            auto defaultName = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(withoutHeader)->GetName();
            LOG_OUTPUT(L"Names: '%s' and '%s'", headerName->Data(), defaultName->Data());
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Alarm"), headerName);
            VERIFY_IS_TRUE(defaultName != nullptr && defaultName->Length() > 0);
            VERIFY_ARE_NOT_EQUAL(headerName, defaultName);

            LOG_OUTPUT(L"The fallback names a time picker: it differs from a header-less DatePicker's fallback name.");
            auto datePicker = ref new xaml_controls::DatePicker();
            auto datePickerName = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(datePicker)->GetName();
            LOG_OUTPUT(L"DatePicker fallback name: '%s'", datePickerName->Data());
            VERIFY_IS_TRUE(datePickerName->Length() > 0);
            VERIFY_ARE_NOT_EQUAL(datePickerName, defaultName);

            LOG_OUTPUT(L"An explicit AutomationProperties.Name wins over the fallback.");
            xaml_automation::AutomationProperties::SetName(withoutHeader, L"Wake up");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Wake up"), xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(withoutHeader)->GetName());
        });
    }

    void TimePickerCoverageIntegrationTests::VerifyFlyoutButtonNameFollowsHeaderAndAutomationName()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadTimePicker([](xaml_controls::TimePicker^ timePicker)
        {
            timePicker->Header = L"Alarm";
        });

        RunOnUIThread([&]()
        {
            auto verifyNameStartsWith = [&](const wchar_t* label)
            {
                auto name = GetFlyoutButtonName(picker);
                LOG_OUTPUT(L"FlyoutButton name '%s', expected label '%s'", name.c_str(), label);
                VERIFY_IS_TRUE(name.find(label) == 0);
            };

            verifyNameStartsWith(L"Alarm ");

            picker->Header = L"Snooze";
            verifyNameStartsWith(L"Snooze ");

            picker->Header = nullptr;
            auto name = GetFlyoutButtonName(picker);
            LOG_OUTPUT(L"FlyoutButton name without a Header '%s'", name.c_str());
            VERIFY_IS_TRUE(!name.empty() && name.find(L"Snooze") == std::wstring::npos);

            LOG_OUTPUT(L"AutomationProperties.Name wins over the Header until it is cleared.");
            picker->Header = L"Snooze";
            xaml_automation::AutomationProperties::SetName(picker, L"Wake up");
            verifyNameStartsWith(L"Wake up ");
            picker->ClearValue(xaml_automation::AutomationProperties::NameProperty);
            verifyNameStartsWith(L"Snooze ");
        });
    }

} } } } } }
