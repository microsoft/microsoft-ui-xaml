// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "DatePickerCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <collection.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace DatePicker {

    namespace
    {
        // Legacy template: ComboBox parts that DatePicker moves into the hosts in the order of the date pattern.
        const wchar_t* c_selectorTemplate =
            L"<ControlTemplate " XAML_NAMESPACES L" TargetType='DatePicker'>"
            L"  <Border x:Name='LayoutRoot'>"
            L"    <StackPanel Orientation='Horizontal'>"
            L"      <Border x:Name='FirstPickerHost'><ComboBox x:Name='DayPicker'/></Border>"
            L"      <Border x:Name='SecondPickerHost'><ComboBox x:Name='MonthPicker'/></Border>"
            L"      <Border x:Name='ThirdPickerHost'><ComboBox x:Name='YearPicker' AutomationProperties.Name='CustomYear'/></Border>"
            L"    </StackPanel>"
            L"  </Border>"
            L"</ControlTemplate>";

        // Same parts, none of them named for automation.
        const wchar_t* c_unnamedSelectorTemplate =
            L"<ControlTemplate " XAML_NAMESPACES L" TargetType='DatePicker'>"
            L"  <Border x:Name='LayoutRoot'>"
            L"    <StackPanel Orientation='Horizontal'>"
            L"      <Border x:Name='FirstPickerHost'><ComboBox x:Name='DayPicker'/></Border>"
            L"      <Border x:Name='SecondPickerHost'><ComboBox x:Name='MonthPicker'/></Border>"
            L"      <Border x:Name='ThirdPickerHost'><ComboBox x:Name='YearPicker'/></Border>"
            L"    </StackPanel>"
            L"  </Border>"
            L"</ControlTemplate>";

        const wchar_t* c_flyoutButtonTemplate =
            L"<ControlTemplate " XAML_NAMESPACES L" TargetType='DatePicker'><Button x:Name='FlyoutButton'/></ControlTemplate>";

        const wchar_t* c_hostNames[] = { L"FirstPickerHost", L"SecondPickerHost", L"ThirdPickerHost" };

        xaml_controls::ControlTemplate^ LoadTemplate(const wchar_t* markup)
        {
            return safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup)));
        }

        // Pins the language DatePicker formats with until the returned guard restores the previous override.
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

        wg::Calendar^ CreateGregorianCalendar()
        {
            auto languages = ref new Platform::Collections::Vector<Platform::String^>();
            languages->Append(L"en-US");
            return ref new wg::Calendar(languages, wg::CalendarIdentifiers::Gregorian, wg::ClockIdentifiers::TwentyFourHour);
        }

        wf::DateTime MakeDate(int year, int month, int day, int hour = 13, int minute = 45)
        {
            auto calendar = CreateGregorianCalendar();
            calendar->Day = 1;
            calendar->Year = year;
            calendar->Month = month;
            calendar->Day = day;
            calendar->Hour = hour;
            calendar->Minute = minute;
            calendar->Second = 0;
            calendar->Nanosecond = 0;
            return calendar->GetDateTime();
        }

        void VerifyDate(wf::DateTime actual, int year, int month, int day, int hour = 13, int minute = 45)
        {
            auto calendar = CreateGregorianCalendar();
            calendar->SetDateTime(actual);
            LOG_OUTPUT(L"Date: %d-%d-%d %d:%d", calendar->Year, calendar->Month, calendar->Day, calendar->Hour, calendar->Minute);
            VERIFY_ARE_EQUAL(year, calendar->Year);
            VERIFY_ARE_EQUAL(month, calendar->Month);
            VERIFY_ARE_EQUAL(day, calendar->Day);
            VERIFY_ARE_EQUAL(hour, calendar->Hour);
            VERIFY_ARE_EQUAL(minute, calendar->Minute);
        }

        Platform::String^ FormatShortDate(wf::DateTime date)
        {
            auto formatter = ref new wg::DateTimeFormatting::DateTimeFormatter(L"shortdate");
            formatter = ref new wg::DateTimeFormatting::DateTimeFormatter(L"shortdate", formatter->Languages, formatter->GeographicRegion, wg::CalendarIdentifiers::Gregorian, formatter->Clock);
            return formatter->Format(date);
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

        // Returns the x:Name of the element a host Border currently holds (null when it holds nothing).
        Platform::String^ GetHostedName(xaml_controls::DatePicker^ picker, const wchar_t* hostName)
        {
            auto host = dynamic_cast<xaml_controls::Border^>(TreeHelper::GetVisualChildByName(picker, ref new Platform::String(hostName)));
            VERIFY_IS_NOT_NULL(host);
            auto child = host ? dynamic_cast<xaml::FrameworkElement^>(host->Child) : nullptr;
            return child ? child->Name : nullptr;
        }

        xaml_controls::ComboBox^ FindSelector(xaml_controls::DatePicker^ picker, const wchar_t* selectorName)
        {
            for (auto hostName : c_hostNames)
            {
                auto host = dynamic_cast<xaml_controls::Border^>(TreeHelper::GetVisualChildByName(picker, ref new Platform::String(hostName)));
                auto comboBox = host ? dynamic_cast<xaml_controls::ComboBox^>(host->Child) : nullptr;
                if (comboBox && comboBox->Name == ref new Platform::String(selectorName))
                {
                    return comboBox;
                }
            }
            return nullptr;
        }

        // The items are generated with the numeric "{x.integer}"/"{year.full}" formats, so each item is first + index.
        void VerifyNumericItems(xaml_controls::ComboBox^ comboBox, int first, unsigned int count)
        {
            VERIFY_IS_NOT_NULL(comboBox);
            if (!comboBox)
            {
                return;
            }
            VERIFY_ARE_EQUAL(count, comboBox->Items->Size);
            for (unsigned int i = 0; i < count && i < comboBox->Items->Size; ++i)
            {
                auto text = dynamic_cast<Platform::String^>(comboBox->Items->GetAt(i));
                VERIFY_ARE_EQUAL(ref new Platform::String(std::to_wstring(first + static_cast<int>(i)).c_str()), text);
            }
        }

        void ConfigureSelectorPicker(xaml_controls::DatePicker^ picker)
        {
            picker->Template = LoadTemplate(c_selectorTemplate);
            picker->CalendarIdentifier = wg::CalendarIdentifiers::Gregorian;
            picker->DayFormat = L"{day.integer}";
            picker->MonthFormat = L"{month.integer}";
            picker->YearFormat = L"{year.full}";
            picker->MinYear = MakeDate(2018, 6, 1);
            picker->MaxYear = MakeDate(2022, 6, 1);
            picker->SelectedDate = ref new Platform::Box<wf::DateTime>(MakeDate(2020, 2, 10));
        }

        xaml_controls::DatePicker^ LoadDatePicker(std::function<void(xaml_controls::DatePicker^)> configure)
        {
            xaml_controls::DatePicker^ picker = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::DatePicker, Loaded);

            RunOnUIThread([&]()
            {
                picker = ref new xaml_controls::DatePicker();
                configure(picker);
                loadedRegistration.Attach(picker, [loadedEvent]() { loadedEvent->Set(); });
                auto root = ref new xaml_controls::StackPanel();
                root->Children->Append(picker);
                TestServices::WindowHelper->WindowContent = root;
            });

            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return picker;
        }

        typedef std::vector<std::pair<wf::DateTime, wf::DateTime>> DateChanges;
    }

    bool DatePickerCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DatePickerCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DatePickerCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DatePickerCoverageIntegrationTests::VerifySelectorTemplatePopulatesSelectorsAndAutomationNames()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadDatePicker([](xaml_controls::DatePicker^ datePicker)
        {
            ConfigureSelectorPicker(datePicker);
            datePicker->Header = L"Birth";
        });

        Platform::String^ dayName = nullptr;
        Platform::String^ monthName = nullptr;
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"en-US writes month, day, year: the parts are hosted in that order.");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"MonthPicker"), GetHostedName(picker, L"FirstPickerHost"));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"DayPicker"), GetHostedName(picker, L"SecondPickerHost"));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"YearPicker"), GetHostedName(picker, L"ThirdPickerHost"));
            auto layoutRoot = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(picker, L"LayoutRoot"));
            VERIFY_IS_NOT_NULL(layoutRoot);
            VERIFY_ARE_EQUAL(xaml::FlowDirection::LeftToRight, layoutRoot->FlowDirection);

            auto dayPicker = FindSelector(picker, L"DayPicker");
            auto monthPicker = FindSelector(picker, L"MonthPicker");
            auto yearPicker = FindSelector(picker, L"YearPicker");
            VERIFY_IS_NOT_NULL(dayPicker);
            VERIFY_IS_NOT_NULL(monthPicker);
            VERIFY_IS_NOT_NULL(yearPicker);
            if (!dayPicker || !monthPicker || !yearPicker)
            {
                return;
            }

            LOG_OUTPUT(L"Years 2018-2022, the 12 Gregorian months and the 29 days of February 2020.");
            VerifyNumericItems(yearPicker, 2018, 5);
            VerifyNumericItems(monthPicker, 1, 12);
            VerifyNumericItems(dayPicker, 1, 29);

            LOG_OUTPUT(L"The selected items represent 2020-02-10.");
            VERIFY_ARE_EQUAL(2, yearPicker->SelectedIndex);
            VERIFY_ARE_EQUAL(1, monthPicker->SelectedIndex);
            VERIFY_ARE_EQUAL(9, dayPicker->SelectedIndex);

            LOG_OUTPUT(L"Unnamed parts get a localized field name combined with the Header; a part with a Name keeps it.");
            dayName = xaml_automation::AutomationProperties::GetName(dayPicker);
            monthName = xaml_automation::AutomationProperties::GetName(monthPicker);
            LOG_OUTPUT(L"Day part name '%s', month part name '%s'", dayName->Data(), monthName->Data());
            VERIFY_IS_TRUE(Contains(dayName, L"Birth"));
            VERIFY_IS_TRUE(Contains(monthName, L"Birth"));
            VERIFY_IS_TRUE(dayName->Length() > 5);
            VERIFY_IS_TRUE(monthName->Length() > 5);
            VERIFY_ARE_NOT_EQUAL(dayName, monthName);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"CustomYear"), xaml_automation::AutomationProperties::GetName(yearPicker));

            LOG_OUTPUT(L"Populating the parts doesn't change the date.");
            VerifyDate(picker->Date, 2020, 2, 10);
            VERIFY_IS_NOT_NULL(picker->SelectedDate);
            VerifyDate(picker->SelectedDate->Value, 2020, 2, 10);
        });

        LOG_OUTPUT(L"Without a Header a part's name is just its field name, so with a Header the field name comes first.");
        auto plainPicker = LoadDatePicker([](xaml_controls::DatePicker^ datePicker)
        {
            ConfigureSelectorPicker(datePicker);
            datePicker->Template = LoadTemplate(c_unnamedSelectorTemplate);
        });
        RunOnUIThread([&]()
        {
            auto plainDay = FindSelector(plainPicker, L"DayPicker");
            auto plainMonth = FindSelector(plainPicker, L"MonthPicker");
            auto plainYear = FindSelector(plainPicker, L"YearPicker");
            VERIFY_IS_NOT_NULL(plainDay);
            VERIFY_IS_NOT_NULL(plainMonth);
            VERIFY_IS_NOT_NULL(plainYear);
            if (!plainDay || !plainMonth || !plainYear)
            {
                return;
            }
            auto dayField = xaml_automation::AutomationProperties::GetName(plainDay);
            auto monthField = xaml_automation::AutomationProperties::GetName(plainMonth);
            auto yearField = xaml_automation::AutomationProperties::GetName(plainYear);
            LOG_OUTPUT(L"Field names '%s', '%s' and '%s'", dayField->Data(), monthField->Data(), yearField->Data());
            VERIFY_IS_TRUE(dayField->Length() > 0 && !Contains(dayField, L"Birth"));
            VERIFY_IS_TRUE(monthField->Length() > 0 && !Contains(monthField, L"Birth"));
            VERIFY_IS_TRUE(yearField->Length() > 0 && !Contains(yearField, L"Birth"));
            VERIFY_ARE_NOT_EQUAL(dayField, monthField);
            VERIFY_ARE_NOT_EQUAL(yearField, dayField);
            VERIFY_ARE_NOT_EQUAL(yearField, monthField);
            VERIFY_ARE_NOT_EQUAL(ref new Platform::String(L"CustomYear"), yearField);
            VERIFY_ARE_EQUAL(Platform::String::Concat(dayField, ref new Platform::String(L"Birth")), dayName);
            VERIFY_ARE_EQUAL(Platform::String::Concat(monthField, ref new Platform::String(L"Birth")), monthName);
        });
    }

    void DatePickerCoverageIntegrationTests::VerifySelectorSelectionChangesUpdateDate()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");
        auto changes = std::make_shared<DateChanges>();
        auto dateChangedRegistration = CreateSafeEventRegistration(xaml_controls::DatePicker, DateChanged);

        auto picker = LoadDatePicker(ConfigureSelectorPicker);

        RunOnUIThread([&]()
        {
            dateChangedRegistration.Attach(picker, ref new wf::EventHandler<xaml_controls::DatePickerValueChangedEventArgs^>(
                [changes](Platform::Object^, xaml_controls::DatePickerValueChangedEventArgs^ args)
            {
                changes->emplace_back(args->OldDate, args->NewDate);
            }));
        });

        struct Step
        {
            const wchar_t* selector;
            int index;
            int year, month, day;
            unsigned int dayCount;
        };
        const Step steps[] =
        {
            { L"MonthPicker", 0, 2020, 1, 10, 31 },  // month change keeps the day
            { L"DayPicker", 30, 2020, 1, 31, 31 },   // day change in the same month
            { L"MonthPicker", 1, 2020, 2, 29, 29 },  // January 31 is clamped to the last day of February 2020
            { L"YearPicker", 3, 2021, 2, 28, 28 },   // February 29 is clamped to February 28 2021
        };

        int previousYear = 2020, previousMonth = 2, previousDay = 10;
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
                VerifyDate(picker->Date, step.year, step.month, step.day);
                VERIFY_IS_NOT_NULL(picker->SelectedDate);
                VERIFY_ARE_EQUAL(picker->Date.UniversalTime, picker->SelectedDate->Value.UniversalTime);
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(changes->size()));
                if (changes->size() == 1)
                {
                    VerifyDate((*changes)[0].first, previousYear, previousMonth, previousDay);
                    VerifyDate((*changes)[0].second, step.year, step.month, step.day);
                }

                auto dayPicker = FindSelector(picker, L"DayPicker");
                auto monthPicker = FindSelector(picker, L"MonthPicker");
                auto yearPicker = FindSelector(picker, L"YearPicker");
                VERIFY_IS_NOT_NULL(dayPicker);
                VERIFY_IS_NOT_NULL(monthPicker);
                VERIFY_IS_NOT_NULL(yearPicker);
                if (dayPicker && monthPicker && yearPicker)
                {
                    VerifyNumericItems(dayPicker, 1, step.dayCount);
                    VERIFY_ARE_EQUAL(step.day - 1, dayPicker->SelectedIndex);
                    VERIFY_ARE_EQUAL(step.month - 1, monthPicker->SelectedIndex);
                    VERIFY_ARE_EQUAL(step.year - 2018, yearPicker->SelectedIndex);
                }
            });
            previousYear = step.year;
            previousMonth = step.month;
            previousDay = step.day;
        }

        LOG_OUTPUT(L"Setting Date within the same month moves the day selection.");
        RunOnUIThread([&]()
        {
            changes->clear();
            picker->Date = MakeDate(2021, 2, 5);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(changes->size()));
            auto dayPicker = FindSelector(picker, L"DayPicker");
            auto monthPicker = FindSelector(picker, L"MonthPicker");
            auto yearPicker = FindSelector(picker, L"YearPicker");
            VERIFY_IS_NOT_NULL(dayPicker);
            if (dayPicker && monthPicker && yearPicker)
            {
                VERIFY_ARE_EQUAL(4, dayPicker->SelectedIndex);
                VerifyNumericItems(dayPicker, 1, 28);
                VERIFY_ARE_EQUAL(1, monthPicker->SelectedIndex);
                VERIFY_ARE_EQUAL(3, yearPicker->SelectedIndex);
            }
            VerifyDate(picker->Date, 2021, 2, 5);
        });
    }

    void DatePickerCoverageIntegrationTests::VerifySelectorTemplateHostOrderFollowsLocale()
    {
        TestCleanupWrapper cleanup;

        struct Case
        {
            const wchar_t* language;
            const wchar_t* first;
            const wchar_t* second;
            const wchar_t* third;
        };
        const Case cases[] =
        {
            { L"en-GB", L"DayPicker", L"MonthPicker", L"YearPicker" },
            { L"ja-JP", L"YearPicker", L"MonthPicker", L"DayPicker" },
        };

        for (const auto& testCase : cases)
        {
            LOG_OUTPUT(L"Language %s", testCase.language);
            auto languageGuard = OverrideLanguage(ref new Platform::String(testCase.language));
            auto picker = LoadDatePicker(ConfigureSelectorPicker);

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(ref new Platform::String(testCase.first), GetHostedName(picker, L"FirstPickerHost"));
                VERIFY_ARE_EQUAL(ref new Platform::String(testCase.second), GetHostedName(picker, L"SecondPickerHost"));
                VERIFY_ARE_EQUAL(ref new Platform::String(testCase.third), GetHostedName(picker, L"ThirdPickerHost"));
                VerifyDate(picker->Date, 2020, 2, 10);
            });
        }

        LOG_OUTPUT(L"en-US with DayVisible=false: the day part is not hosted and its host stays empty.");
        auto languageGuard = OverrideLanguage(L"en-US");
        auto picker = LoadDatePicker([](xaml_controls::DatePicker^ datePicker)
        {
            ConfigureSelectorPicker(datePicker);
            datePicker->DayVisible = false;
        });

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"MonthPicker"), GetHostedName(picker, L"FirstPickerHost"));
            VERIFY_IS_NULL(GetHostedName(picker, L"SecondPickerHost"));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"YearPicker"), GetHostedName(picker, L"ThirdPickerHost"));
            VERIFY_IS_NULL(FindSelector(picker, L"DayPicker"));

            LOG_OUTPUT(L"Showing the day again hosts it in the middle.");
            picker->DayVisible = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"DayPicker"), GetHostedName(picker, L"SecondPickerHost"));
            auto dayPicker = FindSelector(picker, L"DayPicker");
            VERIFY_IS_NOT_NULL(dayPicker);
            if (dayPicker)
            {
                VERIFY_ARE_EQUAL(9, dayPicker->SelectedIndex);
            }
        });
    }

    void DatePickerCoverageIntegrationTests::VerifyInvalidYearRangeClearsSelectors()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");
        auto changes = std::make_shared<DateChanges>();
        auto dateChangedRegistration = CreateSafeEventRegistration(xaml_controls::DatePicker, DateChanged);

        auto picker = LoadDatePicker(ConfigureSelectorPicker);

        RunOnUIThread([&]()
        {
            dateChangedRegistration.Attach(picker, ref new wf::EventHandler<xaml_controls::DatePickerValueChangedEventArgs^>(
                [changes](Platform::Object^, xaml_controls::DatePickerValueChangedEventArgs^ args)
            {
                changes->emplace_back(args->OldDate, args->NewDate);
            }));

            LOG_OUTPUT(L"MinYear 2023 is later than MaxYear 2022.");
            picker->MinYear = MakeDate(2023, 6, 1);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            for (auto name : { L"DayPicker", L"MonthPicker", L"YearPicker" })
            {
                auto selector = FindSelector(picker, name);
                VERIFY_IS_NOT_NULL(selector);
                if (selector)
                {
                    LOG_OUTPUT(L"%s has no items source and no items.", name);
                    VERIFY_IS_TRUE(selector->ReadLocalValue(xaml_controls::ItemsControl::ItemsSourceProperty) == xaml::DependencyProperty::UnsetValue);
                    VERIFY_ARE_EQUAL(0u, selector->Items->Size);
                    VERIFY_ARE_EQUAL(-1, selector->SelectedIndex);
                }
            }
            VerifyDate(picker->Date, 2020, 2, 10);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(changes->size()));

            LOG_OUTPUT(L"Restore a valid range.");
            picker->MinYear = MakeDate(2018, 6, 1);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyNumericItems(FindSelector(picker, L"YearPicker"), 2018, 5);
            VerifyNumericItems(FindSelector(picker, L"MonthPicker"), 1, 12);
            VerifyNumericItems(FindSelector(picker, L"DayPicker"), 1, 29);
            auto yearPicker = FindSelector(picker, L"YearPicker");
            auto dayPicker = FindSelector(picker, L"DayPicker");
            if (yearPicker && dayPicker)
            {
                VERIFY_ARE_EQUAL(2, yearPicker->SelectedIndex);
                VERIFY_ARE_EQUAL(9, dayPicker->SelectedIndex);
            }
            VerifyDate(picker->Date, 2020, 2, 10);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(changes->size()));
        });
    }

    void DatePickerCoverageIntegrationTests::VerifyInvalidStringPropertiesRevertToLastValidValue()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadDatePicker([](xaml_controls::DatePicker^ datePicker)
        {
            datePicker->CalendarIdentifier = wg::CalendarIdentifiers::Gregorian;
            datePicker->DayFormat = L"{day.integer}";
            datePicker->MonthFormat = L"{month.integer}";
            datePicker->YearFormat = L"{year.full}";
            datePicker->SelectedDate = ref new Platform::Box<wf::DateTime>(MakeDate(2020, 2, 10));
        });

        RunOnUIThread([&]()
        {
            auto dayText = dynamic_cast<xaml_controls::TextBlock^>(TreeHelper::GetVisualChildByName(picker, L"DayTextBlock"));
            auto monthText = dynamic_cast<xaml_controls::TextBlock^>(TreeHelper::GetVisualChildByName(picker, L"MonthTextBlock"));
            auto yearText = dynamic_cast<xaml_controls::TextBlock^>(TreeHelper::GetVisualChildByName(picker, L"YearTextBlock"));
            VERIFY_IS_NOT_NULL(dayText);
            VERIFY_IS_NOT_NULL(monthText);
            VERIFY_IS_NOT_NULL(yearText);
            if (!dayText || !monthText || !yearText)
            {
                return;
            }
            VERIFY_ARE_EQUAL(ref new Platform::String(L"10"), dayText->Text);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"2"), monthText->Text);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"2020"), yearText->Text);

            auto verifyRejected = [&](const wchar_t* propertyName, std::function<void()> setInvalidValue, std::function<Platform::String^()> getValue, Platform::String^ lastValidValue)
            {
                HRESULT hr = S_OK;
                try
                {
                    setInvalidValue();
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                LOG_OUTPUT(L"%s: assigning the invalid value returned 0x%08x", propertyName, hr);
                VERIFY_IS_TRUE(FAILED(hr));
                VERIFY_ARE_EQUAL(lastValidValue, getValue());
                VERIFY_ARE_EQUAL(ref new Platform::String(L"10"), dayText->Text);
                VERIFY_ARE_EQUAL(ref new Platform::String(L"2"), monthText->Text);
                VERIFY_ARE_EQUAL(ref new Platform::String(L"2020"), yearText->Text);
            };

            verifyRejected(L"CalendarIdentifier", [&]() { picker->CalendarIdentifier = L"NotACalendar"; }, [&]() { return picker->CalendarIdentifier; }, wg::CalendarIdentifiers::Gregorian);
            verifyRejected(L"DayFormat", [&]() { picker->DayFormat = L"{bogus}"; }, [&]() { return picker->DayFormat; }, L"{day.integer}");
            verifyRejected(L"MonthFormat", [&]() { picker->MonthFormat = L"{bogus}"; }, [&]() { return picker->MonthFormat; }, L"{month.integer}");
            verifyRejected(L"YearFormat", [&]() { picker->YearFormat = L"{bogus}"; }, [&]() { return picker->YearFormat; }, L"{year.full}");

            LOG_OUTPUT(L"A valid format still applies after the rejected ones.");
            picker->DayFormat = L"{day.integer(2)}";
            VERIFY_ARE_EQUAL(ref new Platform::String(L"10"), dayText->Text);
            picker->SelectedDate = ref new Platform::Box<wf::DateTime>(MakeDate(2020, 2, 3));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"03"), dayText->Text);
            VerifyDate(picker->Date, 2020, 2, 3);
        });
    }

    void DatePickerCoverageIntegrationTests::VerifyFlyoutButtonOnlyTemplateAndRetemplating()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");

        auto picker = LoadDatePicker(ConfigureSelectorPicker);
        xaml_controls::ComboBox^ oldMonthPicker = nullptr;

        RunOnUIThread([&]()
        {
            oldMonthPicker = FindSelector(picker, L"MonthPicker");
            VERIFY_IS_NOT_NULL(oldMonthPicker);
            LOG_OUTPUT(L"Replace the ComboBox template with a template that only has a FlyoutButton.");
            picker->Template = LoadTemplate(c_flyoutButtonTemplate);
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::Button^ flyoutButton = nullptr;
        RunOnUIThread([&]()
        {
            flyoutButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(picker, L"FlyoutButton"));
            VERIFY_IS_NOT_NULL(flyoutButton);
            VERIFY_IS_NULL(FindSelector(picker, L"MonthPicker"));
            if (!flyoutButton || !oldMonthPicker)
            {
                return;
            }

            LOG_OUTPUT(L"The button shows the short date.");
            VERIFY_ARE_EQUAL(FormatShortDate(MakeDate(2020, 2, 10)), dynamic_cast<Platform::String^>(flyoutButton->Content));

            LOG_OUTPUT(L"The ComboBox of the replaced template no longer changes Date.");
            VERIFY_IS_TRUE(oldMonthPicker->Items->Size > 5);
            if (oldMonthPicker->Items->Size > 5)
            {
                oldMonthPicker->SelectedIndex = 5;
            }
            VerifyDate(picker->Date, 2020, 2, 10);

            picker->SelectedDate = ref new Platform::Box<wf::DateTime>(MakeDate(2021, 7, 4));
            VERIFY_ARE_EQUAL(FormatShortDate(MakeDate(2021, 7, 4)), dynamic_cast<Platform::String^>(flyoutButton->Content));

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
            VERIFY_IS_NOT_NULL(TreeHelper::GetVisualChildByName(picker, L"DayTextBlock"));

            LOG_OUTPUT(L"The FlyoutButton of the replaced template is no longer updated.");
            picker->SelectedDate = ref new Platform::Box<wf::DateTime>(MakeDate(2022, 3, 3));
            VERIFY_ARE_EQUAL(oldContent, dynamic_cast<Platform::String^>(flyoutButton->Content));
            VerifyDate(picker->Date, 2022, 3, 3);
        });
    }

    void DatePickerCoverageIntegrationTests::VerifyFlyoutButtonNameFollowsHeaderAndAutomationName()
    {
        TestCleanupWrapper cleanup;
        auto languageGuard = OverrideLanguage(L"en-US");

        LOG_OUTPUT(L"The Header is changed before the template is applied.");
        auto picker = LoadDatePicker([](xaml_controls::DatePicker^ datePicker)
        {
            datePicker->Header = L"Draft";
            datePicker->Header = L"Start";
        });

        RunOnUIThread([&]()
        {
            auto button = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(picker, L"FlyoutButton"));
            VERIFY_IS_NOT_NULL(button);
            if (!button)
            {
                return;
            }
            auto verifyNameStartsWith = [&](const wchar_t* label)
            {
                auto name = xaml_automation::AutomationProperties::GetName(button);
                LOG_OUTPUT(L"FlyoutButton name '%s', expected label '%s'", name->Data(), label);
                VERIFY_IS_TRUE(std::wstring(name->Data()).find(label) == 0);
            };

            verifyNameStartsWith(L"Start ");

            picker->Header = L"End";
            verifyNameStartsWith(L"End ");

            picker->Header = nullptr;
            auto name = xaml_automation::AutomationProperties::GetName(button);
            LOG_OUTPUT(L"FlyoutButton name without a Header '%s'", name->Data());
            VERIFY_IS_TRUE(name->Length() > 0);
            VERIFY_IS_FALSE(Contains(name, L"Start"));
            VERIFY_IS_FALSE(Contains(name, L"End"));

            LOG_OUTPUT(L"AutomationProperties.Name wins over the Header until it is cleared.");
            picker->Header = L"End";
            xaml_automation::AutomationProperties::SetName(picker, L"Check-in");
            verifyNameStartsWith(L"Check-in ");
            picker->Header = L"Departure";
            verifyNameStartsWith(L"Check-in ");
            picker->ClearValue(xaml_automation::AutomationProperties::NameProperty);
            verifyNameStartsWith(L"Departure ");
        });
    }

} } } } } }
