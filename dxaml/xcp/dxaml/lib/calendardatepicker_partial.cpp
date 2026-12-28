// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "CalendarView.g.h"
#include "Border.g.h"
#include "Button.g.h"
#include "FlyoutBase.g.h"
#include "TextBlock.g.h"
#include "TextBox.g.h"
#include "Grid.g.h"
#include "CalendarDatePickerDateChangedEventArgs.g.h"
#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
#include "CalendarDatePickerDateValidationErrorEventArgs.g.h"
#include "AutomationProperties.h"
#endif
#include "PointerRoutedEventArgs.g.h"
#include "RightTappedRoutedEventArgs.g.h"
#include "CalendarDatePicker.g.h"
#include "CalendarDatePickerAutomationPeer.g.h"
#include "VisualTreeHelper.h"
#include "localizedResource.h"
#include <windows.globalization.h>
#include <windows.globalization.datetimeformatting.h>
#include "ElementSoundPlayerService_Partial.h"
#include <RuntimeEnabledFeatures.h>
#include <CalendarDatePickerFallbackFormat.h>

REFERENCE_ELEMENT_NAME_IMPL(wf::DateTime, L"Windows.Foundation.DateTime");

using namespace DirectUI;
using namespace DirectUISynonyms;

#undef min
#undef max

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
namespace
{
    // Noon sentinel hour avoids DST spring-forward transitions that eliminate local midnight
    // (e.g., 24 April 2026 in Africa/Cairo), matching DatePicker's DATEPICKER_SENTINELTIME_HOUR.
    constexpr INT32 kDateSentinelHour = 12;

    bool IsBidiFormatChar(wchar_t ch)
    {
        return ch == 0x200E || // LRM
            ch == 0x200F ||    // RLM
            ch == 0x061C ||    // ALM
            (ch >= 0x202A && ch <= 0x202E) ||
            (ch >= 0x2066 && ch <= 0x2069);
    }

    std::wstring CleanDateInput(const wchar_t* raw, UINT32 length)
    {
        std::wstring cleaned;
        cleaned.reserve(length);
        for (UINT32 i = 0; i < length; ++i)
        {
            wchar_t ch = raw[i];
            if (!IsBidiFormatChar(ch))
            {
                cleaned.push_back(ch);
            }
        }

        size_t start = 0;
        while (start < cleaned.size() && iswspace(cleaned[start]))
        {
            ++start;
        }
        size_t end = cleaned.size();
        while (end > start && iswspace(cleaned[end - 1]))
        {
            --end;
        }
        return cleaned.substr(start, end - start);
    }

    bool IsLeapYearGregorian(int year)
    {
        return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    }

    int DaysInMonthGregorian(int year, int month)
    {
        static constexpr int kDaysInMonth[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        if (month < 1 || month > 12)
        {
            return 0;
        }
        if (month == 2 && IsLeapYearGregorian(year))
        {
            return 29;
        }
        return kDaysInMonth[month - 1];
    }

    // Parse strict ISO-8601 date: YYYY-MM-DD (or YYYY-M-D) in Gregorian calendar.
    bool TryParseIsoDate(const std::wstring& s, int& year, int& month, int& day)
    {
        if (s.size() < 8 || s.size() > 10)
        {
            return false;
        }
        for (int i = 0; i < 4; ++i)
        {
            if (s[i] < L'0' || s[i] > L'9')
            {
                return false;
            }
        }
        if (s[4] != L'-')
        {
            return false;
        }

        size_t pos = 5;
        int m = 0;
        int mDigits = 0;
        while (pos < s.size() && s[pos] >= L'0' && s[pos] <= L'9' && mDigits < 2)
        {
            m = m * 10 + (s[pos] - L'0');
            ++pos;
            ++mDigits;
        }
        if (mDigits == 0 || pos >= s.size() || s[pos] != L'-')
        {
            return false;
        }
        ++pos;

        int d = 0;
        int dDigits = 0;
        while (pos < s.size() && s[pos] >= L'0' && s[pos] <= L'9' && dDigits < 2)
        {
            d = d * 10 + (s[pos] - L'0');
            ++pos;
            ++dDigits;
        }
        if (dDigits == 0 || pos != s.size())
        {
            return false;
        }

        int y = (s[0] - L'0') * 1000 + (s[1] - L'0') * 100 + (s[2] - L'0') * 10 + (s[3] - L'0');
        if (y < 1 || y > 9999 || m < 1 || m > 12)
        {
            return false;
        }
        if (d < 1 || d > DaysInMonthGregorian(y, m))
        {
            return false;
        }

        year = y;
        month = m;
        day = d;
        return true;
    }

    enum class NumericDateOrder
    {
        None,
        MDY,
        DMY,
        YMD,
    };

    NumericDateOrder ExtractDateOrderFromFormat(const std::wstring& format)
    {
        if (format.empty())
        {
            return NumericDateOrder::None;
        }

        std::wstring lower;
        lower.reserve(format.size());
        for (wchar_t ch : format)
        {
            lower.push_back(static_cast<wchar_t>(towlower(ch)));
        }

        size_t posD = std::wstring::npos;
        size_t posM = std::wstring::npos;
        size_t posY = std::wstring::npos;

        // Check DateTimeFormatter template syntax: {day...}, {month...}, {year...}
        size_t i = 0;
        while (i < lower.size())
        {
            if (lower[i] == L'{')
            {
                size_t close = lower.find(L'}', i + 1);
                if (close == std::wstring::npos)
                {
                    break;
                }
                std::wstring token = lower.substr(i + 1, close - i - 1);
                if (posD == std::wstring::npos && token.rfind(L"day", 0) == 0 && token.rfind(L"dayofweek", 0) != 0)
                {
                    posD = i;
                }
                else if (posM == std::wstring::npos && token.rfind(L"month", 0) == 0)
                {
                    posM = i;
                }
                else if (posY == std::wstring::npos && token.rfind(L"year", 0) == 0)
                {
                    posY = i;
                }
                i = close + 1;
            }
            else
            {
                ++i;
            }
        }

        if (posD == std::wstring::npos || posM == std::wstring::npos || posY == std::wstring::npos)
        {
            return NumericDateOrder::None;
        }

        if (posD < posM && posM < posY)
        {
            return NumericDateOrder::DMY;
        }
        if (posM < posD && posD < posY)
        {
            return NumericDateOrder::MDY;
        }
        if (posY < posM && posM < posD)
        {
            return NumericDateOrder::YMD;
        }
        return NumericDateOrder::None;
    }

    bool TryParseNumericDateWithOrder(
        const std::wstring& s,
        NumericDateOrder order,
        int& year,
        int& month,
        int& day)
    {
        if (order == NumericDateOrder::None || s.empty())
        {
            return false;
        }

        int parts[3] = { 0, 0, 0 };
        int partDigits[3] = { 0, 0, 0 };
        int partIndex = 0;
        size_t pos = 0;

        while (pos < s.size() && partIndex < 3)
        {
            if (s[pos] < L'0' || s[pos] > L'9')
            {
                return false;
            }
            int val = 0;
            int digits = 0;
            while (pos < s.size() && s[pos] >= L'0' && s[pos] <= L'9')
            {
                if (digits >= 4)
                {
                    return false;
                }
                val = val * 10 + (s[pos] - L'0');
                ++digits;
                ++pos;
            }
            parts[partIndex] = val;
            partDigits[partIndex] = digits;
            ++partIndex;

            if (partIndex < 3)
            {
                if (pos >= s.size())
                {
                    return false;
                }
                wchar_t sep = s[pos];
                if (sep != L'/' && sep != L'-' && sep != L'.' && sep != L' ')
                {
                    return false;
                }
                ++pos;
                while (pos < s.size() && s[pos] == L' ')
                {
                    ++pos;
                }
            }
        }

        // Allow optional trailing period (e.g., German dd.MM.yyyy.)
        if (pos < s.size() && s[pos] == L'.')
        {
            ++pos;
        }

        if (partIndex != 3 || pos != s.size())
        {
            return false;
        }

        int y = 0, m = 0, d = 0;
        int yDigits = 0;
        switch (order)
        {
        case NumericDateOrder::DMY:
            d = parts[0]; m = parts[1]; y = parts[2]; yDigits = partDigits[2];
            break;
        case NumericDateOrder::MDY:
            m = parts[0]; d = parts[1]; y = parts[2]; yDigits = partDigits[2];
            break;
        case NumericDateOrder::YMD:
            y = parts[0]; m = parts[1]; d = parts[2]; yDigits = partDigits[0];
            break;
        default:
            return false;
        }

        if (yDigits == 2)
        {
            y += (y >= 30) ? 1900 : 2000;
        }

        if (y < 1 || y > 9999 || m < 1 || m > 13 || d < 1 || d > 31)
        {
            return false;
        }

        year = y;
        month = m;
        day = d;
        return true;
    }

    using VarDateFromStrFn = HRESULT(STDAPICALLTYPE*)(LPCOLESTR, LCID, ULONG, DOUBLE*);
    using VariantTimeToSystemTimeFn = INT(STDAPICALLTYPE*)(DOUBLE, LPSYSTEMTIME);

    bool TryParseOleAutDate(const std::wstring& s, LCID lcid, int& year, int& month, int& day)
    {
        static HMODULE s_oleAut = ::LoadLibraryExW(L"OleAut32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        static auto s_varDateFromStr = s_oleAut
            ? reinterpret_cast<VarDateFromStrFn>(::GetProcAddress(s_oleAut, "VarDateFromStr"))
            : nullptr;
        static auto s_variantTimeToSystemTime = s_oleAut
            ? reinterpret_cast<VariantTimeToSystemTimeFn>(::GetProcAddress(s_oleAut, "VariantTimeToSystemTime"))
            : nullptr;

        if (!s_varDateFromStr || !s_variantTimeToSystemTime)
        {
            return false;
        }

        constexpr ULONG kVarDateValueOnly = 0x00000002;
        DOUBLE oleDate = 0.0;
        HRESULT hr = s_varDateFromStr(s.c_str(), lcid, kVarDateValueOnly, &oleDate);
        if (FAILED(hr))
        {
            return false;
        }

        SYSTEMTIME st{};
        if (!s_variantTimeToSystemTime(oleDate, &st))
        {
            return false;
        }

        if (st.wYear < 1 || st.wMonth < 1 || st.wMonth > 12 || st.wDay < 1 || st.wDay > 31)
        {
            return false;
        }

        year = st.wYear;
        month = st.wMonth;
        day = st.wDay;
        return true;
    }

    int CompareEraYmd(int era1, int y1, int m1, int d1, int era2, int y2, int m2, int d2)
    {
        if (era1 != era2) return era1 < era2 ? -1 : 1;
        if (y1 != y2) return y1 < y2 ? -1 : 1;
        if (m1 != m2) return m1 < m2 ? -1 : 1;
        if (d1 != d2) return d1 < d2 ? -1 : 1;
        return 0;
    }
}
#endif

CalendarDatePicker::CalendarDatePicker()
    : m_isYearDecadeViewDimensionRequested(false)
    , m_colsInYearDecadeView(0)
    , m_rowsInYearDecadeView(0)
    , m_isSetDisplayDateRequested(false)
    , m_displayDate({})
    , m_isPointerOverMain(false)
    , m_isPressedOnMain(false)
    , m_shouldPerformActions(false)
    , m_isSelectedDatesChangingInternally(false)
#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    , m_calendarButtonPressedPointerId(0)
    , m_dateOrTextGeneration(0)
    , m_isEditableModeConfigured(false)
    , m_isSyncingText(false)
    , m_isCommittingText(false)
    , m_hasPendingTextChange(false)
    , m_isPressedOnCalendarButton(false)
#endif
{
}

_Check_return_ HRESULT CalendarDatePicker::PrepareState()
{
    IFC_RETURN(CalendarDatePickerGenerated::PrepareState());

    // Set a default string as the PlaceholderText property value.
    wrl_wrappers::HString strDefaultPlaceholderText;
    IFC_RETURN(DXamlCore::GetCurrent()->GetLocalizedResourceString(TEXT_CALENDARDATEPICKER_DEFAULT_PLACEHOLDER_TEXT, strDefaultPlaceholderText.ReleaseAndGetAddressOf()));
    IFC_RETURN(put_PlaceholderText(strDefaultPlaceholderText.Get()));

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnPropertyChanged2(
    _In_ const PropertyChangedParams& args)
{
    IFC_RETURN(CalendarDatePickerGenerated::OnPropertyChanged2(args));

    switch (args.m_pDP->GetIndex())
    {
        case KnownPropertyIndex::CalendarDatePicker_IsCalendarOpen:
        {
            IFC_RETURN(UpdateCalendarVisibility());
            break;
        }

        case KnownPropertyIndex::CalendarDatePicker_Date:
        {
            ctl::ComPtr<wf::IReference<wf::DateTime>> spNewDateReference;
            ctl::ComPtr<wf::IReference<wf::DateTime>> spOldDateReference;
            IFC_RETURN(CValueBoxer::UnboxValue<wf::DateTime>(args.m_pOldValue, &spOldDateReference));
            IFC_RETURN(CValueBoxer::UnboxValue<wf::DateTime>(args.m_pNewValue, &spNewDateReference));
            IFC_RETURN(OnDateChanged(spOldDateReference.Get(), spNewDateReference.Get()));
            break;
        }

        case KnownPropertyIndex::FrameworkElement_Language:
        case KnownPropertyIndex::CalendarDatePicker_CalendarIdentifier:
        case KnownPropertyIndex::CalendarDatePicker_DateFormat:
        {
            IFC_RETURN(OnDateFormatChanged());
            break;
        }

        case KnownPropertyIndex::CalendarDatePicker_Header:
        case KnownPropertyIndex::CalendarDatePicker_HeaderTemplate:
        {
            IFC_RETURN(UpdateHeaderVisibility());
            break;
        }

        case KnownPropertyIndex::CalendarDatePicker_LightDismissOverlayMode:
        {
            if (m_tpFlyout)
            {
                // Forward the new property onto our flyout.
                auto overlayMode = xaml_controls::LightDismissOverlayMode_Off;
                IFC_RETURN(get_LightDismissOverlayMode(&overlayMode));
                IFC_RETURN(m_tpFlyout.Cast<FlyoutBase>()->put_LightDismissOverlayMode(overlayMode));
            }
            break;
        }

#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
        case KnownPropertyIndex::CalendarDatePicker_HeaderPlacement:
        {
            IFC_RETURN(UpdateVisualState());
            break;
        }
#endif
#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
        case KnownPropertyIndex::CalendarDatePicker_IsEditable:
        {
            IFC_RETURN(UpdateEditableMode());
            IFC_RETURN(UpdateVisualState());
            break;
        }

        case KnownPropertyIndex::CalendarDatePicker_Text:
        {
            if (m_isSyncingText)
            {
                // Clear immediately so a re-entrant RegisterPropertyChangedCallback(TextProperty)
                // that assigns another Text is not dropped.
                m_isSyncingText = false;
            }
            else
            {
                IFC_RETURN(OnTextChanged());
            }
            break;
        }

        case KnownPropertyIndex::AutomationProperties_LabeledBy:
        {
            IFC_RETURN(UpdateEditableTextAutomationProperties());
            break;
        }
#endif

        default:
            break;
    }

    return S_OK;
}

IFACEMETHODIMP
CalendarDatePicker::OnApplyTemplate()
{
    ctl::ComPtr<xaml_controls::ICalendarView> spCalendarView;
    ctl::ComPtr<xaml_controls::ITextBlock> spDateText;
    ctl::ComPtr<xaml_controls::IGrid> spRoot;

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    IFC_RETURN(DisableEditableMode());
    IFC_RETURN(DetachHandler(m_epCalendarViewPreviewKeyDownHandler, m_tpCalendarView));
    m_tpEditableText.Clear();
    m_tpCalendarButtonOverlay.Clear();
    m_isPressedOnCalendarButton = false;
    m_calendarButtonPressedPointerId = 0;
#endif

    IFC_RETURN(DetachHandler(m_epFlyoutOpenedHandler, m_tpFlyout));
    IFC_RETURN(DetachHandler(m_epFlyoutClosedHandler, m_tpFlyout));
    IFC_RETURN(DetachHandler(m_epCalendarViewCalendarViewDayItemChangingHandler, m_tpCalendarView));
    IFC_RETURN(DetachHandler(m_epCalendarViewSelectedDatesChangedHandler, m_tpCalendarView));

    m_tpCalendarView.Clear();
    m_tpHeaderContentPresenter.Clear();
    m_tpDateText.Clear();
    m_tpFlyout.Clear();
    m_tpRoot.Clear();

    IFC_RETURN(CalendarDatePickerGenerated::OnApplyTemplate());

    IFC_RETURN(GetTemplatePart<xaml_controls::ICalendarView>(STR_LEN_PAIR(L"CalendarView"), spCalendarView.ReleaseAndGetAddressOf()));
    IFC_RETURN(GetTemplatePart<xaml_controls::ITextBlock>(STR_LEN_PAIR(L"DateText"), spDateText.ReleaseAndGetAddressOf()));
    IFC_RETURN(GetTemplatePart<xaml_controls::IGrid>(STR_LEN_PAIR(L"Root"), spRoot.ReleaseAndGetAddressOf()));

    SetPtrValue(m_tpCalendarView, spCalendarView.Get());
    SetPtrValue(m_tpDateText, spDateText.Get());
    SetPtrValue(m_tpRoot, spRoot.Get());

    if (m_tpRoot)
    {
        ctl::ComPtr<xaml_primitives::IFlyoutBase> spFlyout;

        IFC_RETURN(FlyoutBaseFactory::GetAttachedFlyoutStatic(m_tpRoot.Cast<Grid>(), spFlyout.ReleaseAndGetAddressOf()));
        SetPtrValue(m_tpFlyout, spFlyout.Get());

        if (m_tpFlyout)
        {
            // by default flyoutbase will resize the presenter's content (here is the CalendarView) if there is
            // not enough space, because the content is inside a ScrollViewer.
            // however CalendarView has 3 huge ScrollViewers, put CalendarView in a ScrollViewer will have a very
            // bad user experience because user can't scroll the outer ScrollViewer until the inner ScrollViewer
            // hits the end of content.
            // we decide to remove the ScrollViewer from presenter's template and let flyoutbase not resize us.
            m_tpFlyout.Cast<FlyoutBase>()->DisablePresenterResizing();

            // Forward the value of LightDismissOverlayMode to our flyout.
            auto overlayMode = xaml_controls::LightDismissOverlayMode_Off;
            IFC_RETURN(get_LightDismissOverlayMode(&overlayMode));
            IFC_RETURN(m_tpFlyout.Cast<FlyoutBase>()->put_LightDismissOverlayMode(overlayMode));

            IFC_RETURN(m_epFlyoutOpenedHandler.AttachEventHandler(m_tpFlyout.Cast<FlyoutBase>(),
                [this](IInspectable* pSender, IInspectable* pArgs)
            {
                OpenedEventSourceType* pEventSource = nullptr;

                IFC_RETURN(GetOpenedEventSourceNoRef(&pEventSource));
                return pEventSource->Raise(ctl::as_iinspectable(this), pArgs);
            }));


            IFC_RETURN(m_epFlyoutClosedHandler.AttachEventHandler(m_tpFlyout.Cast<FlyoutBase>(),
                [this](IInspectable* pSender, IInspectable* pArgs)
            {
                OpenedEventSourceType* pEventSource = nullptr;

                IFC_RETURN(put_IsCalendarOpen(FALSE));

                IFC_RETURN(GetClosedEventSourceNoRef(&pEventSource));
                return pEventSource->Raise(ctl::as_iinspectable(this), pArgs);
            }));
        }
    }

    if (m_tpCalendarView)
    {
        // Forward CalendarViewDayItemChanging event from CalendarView to CalendarDatePicker
        IFC_RETURN(m_epCalendarViewCalendarViewDayItemChangingHandler.AttachEventHandler(m_tpCalendarView.Cast<CalendarView>(),
            [this](ICalendarView* pSender, ICalendarViewDayItemChangingEventArgs* pArgs)
        {
            CalendarViewDayItemChangingEventSourceType* pEventSource = nullptr;

            IFC_RETURN(GetCalendarViewDayItemChangingEventSourceNoRef(&pEventSource));
            return pEventSource->Raise(m_tpCalendarView.Get(), pArgs);
        }));

        // handle SelectedDatesChanged event
        IFC_RETURN(m_epCalendarViewSelectedDatesChangedHandler.AttachEventHandler(m_tpCalendarView.Cast<CalendarView>(),
            [this](ICalendarView* pSender, ICalendarViewSelectedDatesChangedEventArgs* pArgs)
        {
            return OnSelectedDatesChanged(pSender, pArgs);

        }));

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
        // Handle F4 / Alt+Down on the flyout CalendarView so the shortcut closes the flyout
        // even when focus is inside the popup and the picker is nested in a panel.
        IFC_RETURN(m_epCalendarViewPreviewKeyDownHandler.AttachEventHandler(m_tpCalendarView.Cast<CalendarView>(),
            [this](IInspectable* pSender, xaml_input::IKeyRoutedEventArgs* pArgs)
        {
            return OnCalendarViewPreviewKeyDown(pSender, pArgs);
        }));
#endif

        // check if we requested any operations that require CalendarView template part
        if (m_isYearDecadeViewDimensionRequested)
        {
            m_isYearDecadeViewDimensionRequested = false;
            IFC_RETURN(m_tpCalendarView->SetYearDecadeDisplayDimensions(m_colsInYearDecadeView, m_rowsInYearDecadeView));
        }

        if (m_isSetDisplayDateRequested)
        {
            m_isSetDisplayDateRequested = false;
            IFC_RETURN(m_tpCalendarView->SetDisplayDate(m_displayDate));
        }
    }

    // we might set IsCalendarOpen to true before template is applied.
    IFC_RETURN(UpdateCalendarVisibility());

    // Initialize header visibility
    IFC_RETURN(UpdateHeaderVisibility());

    IFC_RETURN(FormatDate());

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    if (IsEditable())
    {
        IFC_RETURN(UpdateEditableMode());
    }
#endif

    IFC_RETURN(UpdateVisualState());

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnSelectedDatesChanged(
    _In_ xaml_controls::ICalendarView* pSender,
    _In_ xaml_controls::ICalendarViewSelectedDatesChangedEventArgs* pArgs)
{
    ASSERT(m_tpCalendarView && pSender == m_tpCalendarView.Get());

    if (!m_isSelectedDatesChangingInternally)
    {
        xaml_controls::CalendarViewSelectionMode mode = xaml_controls::CalendarViewSelectionMode_None;
        IFC_RETURN(m_tpCalendarView->get_SelectionMode(&mode));

        // We only care about single selection mode.
        // In case the calendarview's selection mode is set to multiple by developer,
        // we just silently ignore this event.
        if (mode == xaml_controls::CalendarViewSelectionMode_Single)
        {
            ctl::ComPtr<wfc::IVectorView<wf::DateTime>> spAddedDates;
            unsigned addedDatesSize = 0;

            IFC_RETURN(pArgs->get_AddedDates(spAddedDates.ReleaseAndGetAddressOf()));
            IFC_RETURN(spAddedDates->get_Size(&addedDatesSize));

            ASSERT(addedDatesSize <= 1);

            if (addedDatesSize == 1)
            {
                wf::DateTime newDate;
                ctl::ComPtr<IInspectable> spNewDate;
                ctl::ComPtr<wf::IReference<wf::DateTime>> spNewDateReference;

                IFC_RETURN(spAddedDates->GetAt(0, &newDate));
                IFC_RETURN(PropertyValue::CreateFromDateTime(newDate, &spNewDate));
                IFC_RETURN(spNewDate.As(&spNewDateReference));

                IFC_RETURN(put_IsCalendarOpen(FALSE));

                IFC_RETURN(put_Date(spNewDateReference.Get()));
            }
            else // date is deselected
            {
                IFC_RETURN(put_Date(nullptr));
            }
        }
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnDateChanged(
    _In_ wf::IReference<wf::DateTime>* pOldDateReference,
    _In_ wf::IReference<wf::DateTime>* pNewDateReference)
{
#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    const UINT32 startGeneration = ++m_dateOrTextGeneration;
#endif

    if (pNewDateReference)     // new Date property is set.
    {
        wf::DateTime date;
        wf::DateTime coercedDate;
        wf::DateTime minDate;
        wf::DateTime maxDate;

        IFC_RETURN(pNewDateReference->get_Value(&date));

        // coerce dates
        IFC_RETURN(get_MinDate(&minDate));
        IFC_RETURN(get_MaxDate(&maxDate));
        coercedDate.UniversalTime = std::min(maxDate.UniversalTime, std::max(minDate.UniversalTime, date.UniversalTime));

        // if Date is not in the range of min/max date, we'll coerce it and trigger DateChanged again.
        if (coercedDate.UniversalTime != date.UniversalTime)
        {
            ctl::ComPtr<wf::IReference<wf::DateTime>> spCoercedDateReference;
            IFC_RETURN(PropertyValue::CreateFromDateTime(coercedDate, &spCoercedDateReference));
            IFC_RETURN(put_Date(spCoercedDateReference.Get()));
            return S_OK;
        }
    }

    IFC_RETURN(SyncDate());

    // Raise DateChanged event.
    IFC_RETURN(RaiseDateChanged(pOldDateReference, pNewDateReference));

    // Update the Date text unless a re-entrant DateChanged callback already mutated Date or Text.
#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    if (m_dateOrTextGeneration == startGeneration && !m_hasPendingTextChange)
    {
        IFC_RETURN(FormatDate());
    }
#else
    IFC_RETURN(FormatDate());
#endif

    IFC_RETURN(UpdateVisualState());

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::RaiseDateChanged(
    _In_ wf::IReference<wf::DateTime>* pOldDateReference,
    _In_ wf::IReference<wf::DateTime>* pNewDateReference)
{
    ctl::ComPtr<CalendarDatePickerDateChangedEventArgs> spArgs;
    DateChangedEventSourceType* pEventSource = nullptr;

    IFC_RETURN(ctl::make(&spArgs));
    IFC_RETURN(GetDateChangedEventSourceNoRef(&pEventSource));

    IFC_RETURN(spArgs->put_NewDate(pNewDateReference));
    IFC_RETURN(spArgs->put_OldDate(pOldDateReference));

    IFC_RETURN(pEventSource->Raise(this, spArgs.Get()));

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::SetYearDecadeDisplayDimensionsImpl(_In_ INT columns, _In_ INT rows)
{
    if (m_tpCalendarView)
    {
        IFC_RETURN(m_tpCalendarView->SetYearDecadeDisplayDimensions(columns, rows));
    }
    else
    {
        m_isYearDecadeViewDimensionRequested = true;
        m_colsInYearDecadeView = columns;
        m_rowsInYearDecadeView = rows;
    }

    return S_OK;
}
_Check_return_ HRESULT CalendarDatePicker::SetDisplayDateImpl(_In_ wf::DateTime date)
{
    if (m_tpCalendarView)
    {
        IFC_RETURN(m_tpCalendarView->SetDisplayDate(date));
    }
    else
    {
        m_isSetDisplayDateRequested = true;
        m_displayDate = date;
    }
    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::UpdateCalendarVisibility()
{
    if (m_tpFlyout && m_tpRoot)
    {
        BOOLEAN isCalendarOpen = false;

        IFC_RETURN(get_IsCalendarOpen(&isCalendarOpen));
        if (isCalendarOpen)
        {
            IFC_RETURN(m_tpFlyout->ShowAt(m_tpRoot.Cast<Grid>()));
            IFC_RETURN(SyncDate());
        }
        else
        {
            IFC_RETURN(m_tpFlyout->Hide());
        }
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnDateFormatChanged()
{
    ctl::ComPtr<IInspectable> spDateFormat;
    BOOLEAN isUnsetValue = FALSE;

    IFC_RETURN(ReadLocalValue(
        MetadataAPI::GetDependencyPropertyByIndex(KnownPropertyIndex::CalendarDatePicker_DateFormat),
        &spDateFormat));

    IFC_RETURN(DependencyPropertyFactory::IsUnsetValue(spDateFormat.Get(), isUnsetValue));

    m_tpDateFormatter.Clear();

    if (!isUnsetValue)   // format is set, use this format.
    {
        wrl_wrappers::HString dateFormat;

        IFC_RETURN(get_DateFormat(dateFormat.GetAddressOf()));

        if (!dateFormat.IsEmpty())
        {
            ctl::ComPtr<wg::DateTimeFormatting::IDateTimeFormatterFactory> spFormatterFactory;
            ctl::ComPtr<wg::DateTimeFormatting::IDateTimeFormatter> spFormatter;
            wrl_wrappers::HStringReference strClock(L"24HourClock");    // it doesn't matter if it is 24 or 12 hour clock
            wrl_wrappers::HStringReference strGeographicRegion(L"ZZ");    // geographicRegion doesn't really matter as we have no decimal separator or grouping
            wrl_wrappers::HString strCalendarIdentifier;
            ctl::ComPtr<wfc::IIterable<HSTRING>> spLanguages;
            wrl_wrappers::HString strLanguage;

            IFC_RETURN(get_CalendarIdentifier(strCalendarIdentifier.GetAddressOf()));
            IFC_RETURN(get_Language(strLanguage.GetAddressOf()));
            IFC_RETURN(CalendarView::CreateCalendarLanguagesStatic(std::move(strLanguage), &spLanguages));

            IFC_RETURN(ctl::GetActivationFactory(
                wrl_wrappers::HStringReference(RuntimeClass_Windows_Globalization_DateTimeFormatting_DateTimeFormatter).Get(),
                &spFormatterFactory));

            IFCPTR_RETURN(spFormatterFactory);

            IFC_RETURN(spFormatterFactory->CreateDateTimeFormatterContext(
                dateFormat,
                spLanguages.Get(),
                strGeographicRegion.Get(),
                strCalendarIdentifier.Get(),
                strClock.Get(),
                spFormatter.ReleaseAndGetAddressOf()));

            SetPtrValue(m_tpDateFormatter, spFormatter.Get());
        }
    }

    IFC_RETURN(FormatDate());

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::FormatDateValue(
    _In_ wf::DateTime date,
    _Out_ HSTRING* formattedDate)
{
    *formattedDate = nullptr;

    if (m_tpDateFormatter)  // when there is a formatter, use it
    {
        IFC_RETURN(m_tpDateFormatter->Format(date, formattedDate));
    }
    else        // else use system build-in shortdate formatter.
    {
        ctl::ComPtr<wg::DateTimeFormatting::IDateTimeFormatterStatics> spDateTimeFormatterStatics;
        ctl::ComPtr<wg::DateTimeFormatting::IDateTimeFormatter> spDateFormatter;

        IFC_RETURN(ctl::GetActivationFactory(wrl_wrappers::HStringReference(RuntimeClass_Windows_Globalization_DateTimeFormatting_DateTimeFormatter).Get(), &spDateTimeFormatterStatics));

        // The user's short date format is a user setting and can be one that
        // DateTimeFormatter rejects. Fall back to a fixed template instead of failing.
        // SimulateShortDateFormatterFailureForTest is off by default; only tests or the
        // HKLM\Software\Microsoft\WinUI\XAML registry key can turn it on.
        const bool simulateShortDateFailure = RuntimeFeatureBehavior::GetRuntimeEnabledFeatureDetector()->IsFeatureEnabled(
            RuntimeFeatureBehavior::RuntimeEnabledFeature::SimulateShortDateFormatterFailureForTest);

        const HRESULT shortDateResult = simulateShortDateFailure
            ? E_FAIL
            : spDateTimeFormatterStatics->get_ShortDate(&spDateFormatter);

        if (FAILED(shortDateResult))
        {
            // Trace the failure so it's visible that the fallback is in use.
            TRACE_HR_NORETURN(shortDateResult);

            ctl::ComPtr<wg::DateTimeFormatting::IDateTimeFormatterFactory> spFormatterFactory;

            IFC_RETURN(spDateTimeFormatterStatics.As(&spFormatterFactory));
            IFC_RETURN(spFormatterFactory->CreateDateTimeFormatter(
                wrl_wrappers::HStringReference(CalendarDatePickerFallbackDateFormat).Get(),
                spDateFormatter.ReleaseAndGetAddressOf()));
        }
        IFC_RETURN(spDateFormatter->Format(date, formattedDate));
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::FormatDate()
{
    ctl::ComPtr<wf::IReference<wf::DateTime>> spDateReference;
    wrl_wrappers::HString formattedDate;

    IFC_RETURN(get_Date(&spDateReference));

    if (spDateReference)
    {
        wf::DateTime date;
        IFC_RETURN(spDateReference->get_Value(&date));
        IFC_RETURN(FormatDateValue(date, formattedDate.GetAddressOf()));
    }

    if (m_tpDateText)
    {
        if (spDateReference)
        {
            IFC_RETURN(m_tpDateText->put_Text(formattedDate.Get()));
        }
        else
        {
            wrl_wrappers::HString placeholderText;
            IFC_RETURN(get_PlaceholderText(placeholderText.GetAddressOf()));
            IFC_RETURN(m_tpDateText->put_Text(placeholderText.Get()));
        }
    }

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    IFC_RETURN(SyncTextProperties(formattedDate.Get()));
#endif

    return S_OK;
}


_Check_return_ HRESULT CalendarDatePicker::UpdateHeaderVisibility()
{
    ctl::ComPtr<xaml::IDataTemplate> spHeaderTemplate;
    ctl::ComPtr<IInspectable> spHeader;

    IFC_RETURN(get_HeaderTemplate(&spHeaderTemplate));
    IFC_RETURN(get_Header(&spHeader));

    IFC_RETURN(ConditionallyGetTemplatePartAndUpdateVisibility(
        XSTRING_PTR_EPHEMERAL(L"HeaderContentPresenter"),
        (spHeader || spHeaderTemplate),
        m_tpHeaderContentPresenter));

    return S_OK;
}

_Check_return_ HRESULT
CalendarDatePicker::GetPlainText(
    _Out_ HSTRING* strPlainText)
{
    ctl::ComPtr<IInspectable> spHeader;
    *strPlainText = nullptr;

    IFC_RETURN(get_Header(&spHeader));
    if (spHeader != nullptr)
    {
        IFC_RETURN(FrameworkElement::GetStringFromObject(spHeader.Get(), strPlainText));
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::ChangeVisualState(_In_ bool useTransitions)
{
    BOOLEAN isEnabled = false;
    BOOLEAN ignored = false;
    xaml::FocusState focusState = xaml::FocusState_Unfocused;
    ctl::ComPtr<wf::IReference<wf::DateTime>> spDateReference;

    IFC_RETURN(get_IsEnabled(&isEnabled));
    IFC_RETURN(get_FocusState(&focusState));
    IFC_RETURN(get_Date(&spDateReference));

    // CommonStates VisualStateGroup.
    if (!isEnabled)
    {
        IFC_RETURN(GoToState(useTransitions, L"Disabled", &ignored));
    }
    else if (m_isPressedOnMain)
    {
        IFC_RETURN(GoToState(useTransitions, L"Pressed", &ignored));
    }
    else if (m_isPointerOverMain)
    {
        IFC_RETURN(GoToState(useTransitions, L"PointerOver", &ignored));
    }
    else
    {
        IFC_RETURN(GoToState(useTransitions, L"Normal", &ignored));
    }

    // FocusStates VisualStateGroup.
    if (xaml::FocusState_Unfocused != focusState && isEnabled)
    {
        if (xaml::FocusState_Pointer == focusState)
        {
            IFC_RETURN(GoToState(useTransitions, L"PointerFocused", &ignored));
        }
        else
        {
            IFC_RETURN(GoToState(useTransitions, L"Focused", &ignored));
        }
    }
    else
    {
        IFC_RETURN(GoToState(useTransitions, L"Unfocused", &ignored));
    }

    // SelectionStates VisualStateGroup.
    if (spDateReference && isEnabled)
    {
        IFC_RETURN(GoToState(useTransitions, L"Selected", &ignored));
    }
    else
    {
        IFC_RETURN(GoToState(useTransitions, L"Unselected", &ignored));
    }

#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
    // HeaderStates VisualStateGroup.
    xaml_controls::ControlHeaderPlacement headerPlacement = xaml_controls::ControlHeaderPlacement_Top;
    IFC_RETURN(get_HeaderPlacement(&headerPlacement));

    switch (headerPlacement)
    {
        case DirectUI::ControlHeaderPlacement::Top:
            IFC_RETURN(GoToState(useTransitions, L"TopHeader", &ignored));
            break;

        case DirectUI::ControlHeaderPlacement::Left:
            IFC_RETURN(GoToState(useTransitions, L"LeftHeader", &ignored));
            break;
    }
#endif

    return S_OK;
}

// Responds to the KeyDown event.
IFACEMETHODIMP CalendarDatePicker::OnKeyDown(
    _In_ xaml_input::IKeyRoutedEventArgs* pArgs)
{
    IFC_RETURN(CalendarDatePickerGenerated::OnKeyDown(pArgs));

    boolean isHandled = false;
    IFC_RETURN(pArgs->get_Handled(&isHandled));
    if (isHandled)
    {
        return S_OK;
    }

    wsy::VirtualKey key = wsy::VirtualKey_None;
    wsy::VirtualKeyModifiers modifiers = wsy::VirtualKeyModifiers_None;

    IFC_RETURN(GetKeyboardModifiers(&modifiers));
    IFC_RETURN(pArgs->get_Key(&key));

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    if (IsEditable())
    {
        if ((modifiers == wsy::VirtualKeyModifiers_Menu && key == wsy::VirtualKey_Down) ||
            (modifiers == wsy::VirtualKeyModifiers_None && key == wsy::VirtualKey_F4))
        {
            BOOLEAN isCalendarOpen = FALSE;
            IFC_RETURN(get_IsCalendarOpen(&isCalendarOpen));
            if (!isCalendarOpen && m_tpEditableText)
            {
                wrl_wrappers::HString currentText;
                IFC_RETURN(m_tpEditableText->get_Text(currentText.GetAddressOf()));
                IFC_RETURN(CommitText(currentText.Get()));
            }
            IFC_RETURN(put_IsCalendarOpen(!isCalendarOpen));
            IFC_RETURN(pArgs->put_Handled(TRUE));
        }
        return S_OK;
    }
#endif

    if (modifiers == wsy::VirtualKeyModifiers_None)
    {
        switch (key)
        {
        case wsy::VirtualKey_Enter:
        case wsy::VirtualKey_Space:
            IFC_RETURN(put_IsCalendarOpen(TRUE));
            break;
        default:
            break;
        }
    }

    return S_OK;
}

IFACEMETHODIMP CalendarDatePicker::OnPointerPressed(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    IFC_RETURN(CalendarDatePickerGenerated::OnPointerPressed(pArgs));

    boolean isHandled = false;
    IFC_RETURN(pArgs->get_Handled(&isHandled));
    if (isHandled)
    {
        return S_OK;
    }

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    if (IsEditable())
    {
        return S_OK;
    }
#endif

    boolean isEnabled = false;
    IFC_RETURN(get_IsEnabled(&isEnabled));

    if (!isEnabled)
    {
        return S_OK;
    }

    bool isEventSourceTarget = false;
    IFC_RETURN(IsEventSourceTarget(static_cast<PointerRoutedEventArgs*>(pArgs), &isEventSourceTarget));

    if (isEventSourceTarget)
    {
        boolean isLeftButtonPressed = false;

        ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
        ctl::ComPtr<ixp::IPointerPointProperties> spPointerProperties;

        IFC_RETURN(pArgs->GetCurrentPoint(this, &spPointerPoint));
        IFCPTR_RETURN(spPointerPoint);

        IFC_RETURN(spPointerPoint->get_Properties(&spPointerProperties));
        IFCPTR_RETURN(spPointerProperties);
        IFC_RETURN(spPointerProperties->get_IsLeftButtonPressed(&isLeftButtonPressed));

        if (isLeftButtonPressed)
        {
            IFC_RETURN(pArgs->put_Handled(TRUE));
            m_isPressedOnMain = true;
            // for "Pressed" visual state to render
            IFC_RETURN(UpdateVisualState());
        }
    }
    return S_OK;
}

IFACEMETHODIMP CalendarDatePicker::OnPointerReleased(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    IFC_RETURN(CalendarDatePickerGenerated::OnPointerReleased(pArgs));

    boolean isHandled = false;
    IFC_RETURN(pArgs->get_Handled(&isHandled));
    if (isHandled)
    {
        return S_OK;
    }

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    if (IsEditable())
    {
        return S_OK;
    }
#endif

    boolean isEnabled = false;
    IFC_RETURN(get_IsEnabled(&isEnabled));

    if (!isEnabled)
    {
        return S_OK;
    }

    bool isEventSourceTarget = false;
    IFC_RETURN(IsEventSourceTarget(static_cast<PointerRoutedEventArgs*>(pArgs), &isEventSourceTarget));

    if (isEventSourceTarget)
    {
        boolean isLeftButtonPressed = false;

        ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
        ctl::ComPtr<ixp::IPointerPointProperties> spPointerProperties;

        IFC_RETURN(pArgs->GetCurrentPoint(this, &spPointerPoint));
        IFCPTR_RETURN(spPointerPoint);

        IFC_RETURN(spPointerPoint->get_Properties(&spPointerProperties));
        IFCPTR_RETURN(spPointerProperties);
        IFC_RETURN(spPointerProperties->get_IsLeftButtonPressed(&isLeftButtonPressed));

        wsy::VirtualKeyModifiers modifiers = wsy::VirtualKeyModifiers_None;

        IFC_RETURN(GetKeyboardModifiers(&modifiers));

        m_shouldPerformActions = (m_isPressedOnMain && !isLeftButtonPressed
            && modifiers == wsy::VirtualKeyModifiers_None);

        if (m_shouldPerformActions)
        {
            m_isPressedOnMain = false;

            IFC_RETURN(pArgs->put_Handled(TRUE));
        }

        GestureModes gestureFollowing = GestureModes::None;
        IFC_RETURN(static_cast<PointerRoutedEventArgs*>(pArgs)->get_GestureFollowing(&gestureFollowing));
        if (gestureFollowing == GestureModes::RightTapped)
        {
            // This will be released OnRightTappedUnhandled or destructor.
            return S_OK;
        }

        IFC_RETURN(PerformPointerUpAction());

        IFC_RETURN(UpdateVisualState());
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnRightTappedUnhandled(
    _In_ xaml_input::IRightTappedRoutedEventArgs* pArgs)
{
    IFC_RETURN(CalendarDatePickerGenerated::OnRightTappedUnhandled(pArgs));

    boolean isHandled = false;
    IFC_RETURN(pArgs->get_Handled(&isHandled));
    if (isHandled)
    {
        return S_OK;
    }

    bool isEventSourceTarget = false;
    IFC_RETURN(IsEventSourceTarget(static_cast<RightTappedRoutedEventArgs*>(pArgs), &isEventSourceTarget));

    if (isEventSourceTarget)
    {
        IFC_RETURN(PerformPointerUpAction());
    }

    return S_OK;
}


IFACEMETHODIMP CalendarDatePicker::OnPointerEntered(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    bool isEventSourceTarget = false;

    IFC_RETURN(CalendarDatePickerGenerated::OnPointerEntered(pArgs));

    IFC_RETURN(IsEventSourceTarget(static_cast<PointerRoutedEventArgs*>(pArgs), &isEventSourceTarget));

    if (isEventSourceTarget)
    {
        m_isPointerOverMain = true;
        m_isPressedOnMain = false;
        IFC_RETURN(UpdateVisualState());
    }

    return S_OK;
}

IFACEMETHODIMP CalendarDatePicker::OnPointerMoved(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    bool isEventSourceTarget = false;

    IFC_RETURN(CalendarDatePickerGenerated::OnPointerMoved(pArgs));

    IFC_RETURN(IsEventSourceTarget(static_cast<PointerRoutedEventArgs*>(pArgs), &isEventSourceTarget));

    if (isEventSourceTarget)
    {
        if (!m_isPointerOverMain)
        {
            m_isPointerOverMain = true;
            IFC_RETURN(UpdateVisualState());
        }
    }
    else if (m_isPointerOverMain)
    {
        // treat as PointerExited.
        m_isPointerOverMain = false;
        m_isPressedOnMain = false;
        IFC_RETURN(UpdateVisualState());
    }
    return S_OK;
}

IFACEMETHODIMP CalendarDatePicker::OnPointerExited(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    IFC_RETURN(CalendarDatePickerGenerated::OnPointerExited(pArgs));

    m_isPointerOverMain = false;
    m_isPressedOnMain = false;

    IFC_RETURN(UpdateVisualState());

    return S_OK;
}

IFACEMETHODIMP CalendarDatePicker::OnGotFocus(_In_ xaml::IRoutedEventArgs* pArgs)
{
    IFC_RETURN(CalendarDatePickerGenerated::OnGotFocus(pArgs));
    IFC_RETURN(UpdateVisualState());

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
    // When tabbing or focusing the outer CalendarDatePicker in editable mode, forward focus
    // into EditableText so keyboard typing and commit shortcuts work immediately.
    if (IsEditable() && m_tpEditableText && !EditableTextHasFocus())
    {
        CContentRoot* contentRoot = VisualTree::GetContentRootForElement(GetHandle());
        auto lastInputDeviceType = contentRoot ? contentRoot->GetInputManager().GetLastInputDeviceType() : DirectUI::InputDeviceType::None;
        if (lastInputDeviceType != DirectUI::InputDeviceType::GamepadOrRemote)
        {
            xaml::FocusState focusState = xaml::FocusState_Programmatic;
            IFC_RETURN(get_FocusState(&focusState));
            if (focusState == xaml::FocusState_Unfocused)
            {
                focusState = xaml::FocusState_Programmatic;
            }
            BOOLEAN isFocused = FALSE;
            IFC_RETURN(m_tpEditableText.Cast<TextBox>()->Focus(focusState, &isFocused));
        }
    }
#endif

    return S_OK;
}

IFACEMETHODIMP CalendarDatePicker::OnLostFocus(_In_ xaml::IRoutedEventArgs* pArgs)
{
    return UpdateVisualState();
}

IFACEMETHODIMP CalendarDatePicker::OnPointerCaptureLost(
    _In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    ctl::ComPtr<xaml_input::IPointer> spPointer;
    ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
    mui::PointerDeviceType nPointerDeviceType = mui::PointerDeviceType_Touch;

    IFC_RETURN(CalendarDatePickerGenerated::OnPointerCaptureLost(pArgs));

    IFC_RETURN(pArgs->get_Pointer(&spPointer));

    // For touch, we can clear PointerOver when receiving PointerCaptureLost, which we get when the finger is lifted
    // or from cancellation, e.g. pinch-zoom gesture in ScrollViewer.
    // For mouse, we need to wait for PointerExited because the mouse may still be above the control when
    // PointerCaptureLost is received from clicking.
    IFC_RETURN(pArgs->GetCurrentPoint(nullptr, &spPointerPoint));
    IFCPTR_RETURN(spPointerPoint);
    IFC_RETURN(spPointerPoint->get_PointerDeviceType(&nPointerDeviceType));
    if (nPointerDeviceType == mui::PointerDeviceType_Touch)
    {
        m_isPointerOverMain = false;
    }

    m_isPressedOnMain = false;
    IFC_RETURN(UpdateVisualState());

    return S_OK;
}

// Called when the IsEnabled property changes.
_Check_return_ HRESULT CalendarDatePicker::OnIsEnabledChanged(_In_ IsEnabledChangedEventArgs* pArgs)
{
    return UpdateVisualState();
}

// Perform the primary action related to pointer up.
_Check_return_ HRESULT CalendarDatePicker::PerformPointerUpAction()
{
    if (m_shouldPerformActions)
    {
        m_shouldPerformActions = false;
        IFC_RETURN(put_IsCalendarOpen(TRUE));

        ElementSoundPlayerService* soundPlayerService = DXamlCore::GetCurrent()->GetElementSoundPlayerServiceNoRef();
        IFC_RETURN(soundPlayerService->RequestInteractionSoundForElement(xaml::ElementSoundKind_Invoke, this));
    }

    return S_OK;
}


_Check_return_ HRESULT CalendarDatePicker::IsEventSourceTarget(
    _In_ xaml::IRoutedEventArgs* pArgs,
    _Out_ bool* pIsEventSourceChildOfTarget)
{
    ctl::ComPtr<IInspectable> spOriginalSourceAsI;
    ctl::ComPtr<IDependencyObject> spOriginalSourceAsDO;

    IFC_RETURN(pArgs->get_OriginalSource(&spOriginalSourceAsI));
    IFC_RETURN(spOriginalSourceAsI.As(&spOriginalSourceAsDO));
    IFC_RETURN(IsChildOfTarget(
        spOriginalSourceAsDO.Get(),
        pIsEventSourceChildOfTarget));

    return S_OK;
}

// Used in hit-testing for the CalendarDatePicker target area, which must exclude the header
_Check_return_ HRESULT CalendarDatePicker::IsChildOfTarget(
    _In_opt_ IDependencyObject* pChild,
    _Out_ bool* pIsChildOfTarget)
{
    *pIsChildOfTarget = false;

    if (pChild)
    {
        bool result = false;
        ctl::ComPtr<IDependencyObject> spHeaderPresenterAsDO;
        ctl::ComPtr<IDependencyObject> spCurrentDO(pChild);
        ctl::ComPtr<IDependencyObject> spParentDO;
        IDependencyObject* pThisAsDONoRef = static_cast<IDependencyObject*>(this);
        bool isFound = false;

        spHeaderPresenterAsDO = m_tpHeaderContentPresenter.AsOrNull<IDependencyObject>();

        while (spCurrentDO && !isFound)
        {
            if (spCurrentDO.Get() == pThisAsDONoRef)
            {
                // meet the CalendarDatePicker itself, break;
                result = true;
                isFound = true;
            }
            else if (spHeaderPresenterAsDO && spCurrentDO.Get() == spHeaderPresenterAsDO.Get())
            {
                // meet the Header, break;
                result = false;
                isFound = true;
            }
            else
            {
                IFC_RETURN(VisualTreeHelper::GetParentStatic(spCurrentDO.Get(), &spParentDO));

                // refcounting note: Attach releases the previously stored ptr, and does not
                // addref the new one.
                spCurrentDO.Attach(spParentDO.Detach());
            }
        }

        *pIsChildOfTarget = result;
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::SyncDate()
{
    if (m_tpCalendarView)
    {
        BOOLEAN isCalendarOpen = false;

        IFC_RETURN(get_IsCalendarOpen(&isCalendarOpen));
        if (isCalendarOpen)
        {
            ctl::ComPtr<wf::IReference<wf::DateTime>> spDateReference;
            ctl::ComPtr<wfc::IVector<wf::DateTime>> spSelectedDates;

            m_isSelectedDatesChangingInternally = true;
            auto selectedDatesChangingGuard = wil::scope_exit([&] { m_isSelectedDatesChangingInternally = false; });

            IFC_RETURN(get_Date(&spDateReference));

            IFC_RETURN(m_tpCalendarView->get_SelectedDates(&spSelectedDates));
            IFC_RETURN(spSelectedDates->Clear());

            if (spDateReference)
            {
                wf::DateTime date;

                IFC_RETURN(spDateReference->get_Value(&date));
                // if Date property is being set, we should always display the Date when Calendar is open.
                IFC_RETURN(SetDisplayDate(date));
                IFC_RETURN(spSelectedDates->Append(date));
            }
        }
    }

    return S_OK;
}

IFACEMETHODIMP CalendarDatePicker::OnCreateAutomationPeer(_Outptr_result_maybenull_ xaml_automation_peers::IAutomationPeer** ppAutomationPeer)
{
    IFCPTR_RETURN(ppAutomationPeer);
    *ppAutomationPeer = nullptr;

    ctl::ComPtr<CalendarDatePickerAutomationPeer> spAutomationPeer;
    IFC_RETURN(ActivationAPI::ActivateAutomationInstance(KnownTypeIndex::CalendarDatePickerAutomationPeer, GetHandle(), spAutomationPeer.GetAddressOf()));
    IFC_RETURN(spAutomationPeer->put_Owner(this));
    *ppAutomationPeer = spAutomationPeer.Detach();
    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::GetCurrentFormattedDate(_Out_ HSTRING* value)
{
    *value = nullptr;

    if (m_tpDateText)
    {
        IFC_RETURN(m_tpDateText->get_Text(value));
    }
    return S_OK;
}

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
bool CalendarDatePicker::IsEditable()
{
    BOOLEAN isEditable = FALSE;
    IFCFAILFAST(get_IsEditable(&isEditable));
    return !!isEditable;
}

bool CalendarDatePicker::EditableTextHasFocus()
{
    if (m_tpEditableText)
    {
        const auto focusManager = VisualTree::GetFocusManagerForElement(GetHandle());
        if (focusManager)
        {
            return (m_tpEditableText.Cast<TextBox>()->GetHandle() == focusManager->GetFocusedElementNoRef());
        }
    }
    return false;
}

_Check_return_ HRESULT CalendarDatePicker::ProcessTabStopOverride(
    _In_opt_ DependencyObject* pFocusedElement,
    _In_opt_ DependencyObject* pCandidateTabStopElement,
    const bool isBackward,
    const bool didCycleFocusAtRootVisualScope,
    _Outptr_result_maybenull_ DependencyObject** ppNewTabStop,
    _Out_ BOOLEAN* pIsTabStopOverridden)
{
    *ppNewTabStop = nullptr;
    *pIsTabStopOverridden = FALSE;

    // Skip the outer CalendarDatePicker on Shift+Tab out of EditableText so reverse-tab
    // moves to the previous control instead of bouncing back into EditableText.
    if (IsEditable() && m_tpEditableText && isBackward)
    {
        CContentRoot* contentRoot = VisualTree::GetContentRootForElement(GetHandle());
        if (contentRoot && contentRoot->GetInputManager().GetLastInputDeviceType() == DirectUI::InputDeviceType::Keyboard)
        {
            xref_ptr<CDependencyObject> newTabStop;
            newTabStop = contentRoot->GetFocusManagerNoRef()->GetPreviousTabStop(GetHandle());
            if (newTabStop)
            {
                ctl::ComPtr<DependencyObject> spNewTabStop;
                IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(newTabStop, &spNewTabStop));
                IFC_RETURN(spNewTabStop.MoveTo(ppNewTabStop));
                *pIsTabStopOverridden = TRUE;
            }
        }
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::CommitTextFromAutomation(_In_opt_ HSTRING value)
{
    ++m_dateOrTextGeneration;
    IFC_RETURN(CommitText(value));
    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::UpdateEditableMode()
{
    if (IsEditable())
    {
        IFC_RETURN(SetupEditableMode());
    }
    else
    {
        IFC_RETURN(DisableEditableMode());
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::UpdateEditableTextAutomationProperties()
{
    if (!m_tpEditableText)
    {
        return S_OK;
    }

    ctl::ComPtr<xaml::IUIElement> spLabeledBy;
    IFC_RETURN(DirectUI::AutomationProperties::GetLabeledByStatic(this, spLabeledBy.ReleaseAndGetAddressOf()));
    IFC_RETURN(m_tpEditableText.Cast<TextBox>()->SetValueByKnownIndex(KnownPropertyIndex::AutomationProperties_LabeledBy, spLabeledBy.Get()));
    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::SetupEditableMode()
{
    if (!m_tpRoot)
    {
        return S_OK;
    }

    if (!m_tpEditableText)
    {
        ctl::ComPtr<xaml_controls::ITextBox> spEditableText;
        IFC_RETURN(GetTemplatePart<xaml_controls::ITextBox>(STR_LEN_PAIR(L"EditableText"), spEditableText.ReleaseAndGetAddressOf()));
        SetPtrValue(m_tpEditableText, spEditableText.Get());
    }

    if (!m_tpCalendarButtonOverlay)
    {
        ctl::ComPtr<xaml_controls::IBorder> spOverlay;
        IFC_RETURN(GetTemplatePart<xaml_controls::IBorder>(STR_LEN_PAIR(L"CalendarButtonOverlay"), spOverlay.ReleaseAndGetAddressOf()));
        SetPtrValue(m_tpCalendarButtonOverlay, spOverlay.Get());
    }

    if (!IsEditable() || !m_tpEditableText)
    {
        return S_OK;
    }

    if (m_tpDateText)
    {
        IFC_RETURN(m_tpDateText.Cast<TextBlock>()->put_Visibility(xaml::Visibility_Collapsed));
    }

    // Recheck editable state and template parts after DateText.Visibility setter, as a
    // property-changed callback could apply a new template or toggle IsEditable.
    if (!IsEditable() || !m_tpEditableText)
    {
        return S_OK;
    }

    IFC_RETURN(m_tpEditableText.Cast<TextBox>()->put_Visibility(xaml::Visibility_Visible));

    if (!IsEditable() || !m_tpEditableText)
    {
        return S_OK;
    }

    IFC_RETURN(UpdateEditableTextAutomationProperties());

    wrl_wrappers::HString currentText;
    IFC_RETURN(get_Text(currentText.GetAddressOf()));
    {
        m_isSyncingText = true;
        auto guard = wil::scope_exit([&] { m_isSyncingText = false; });
        IFC_RETURN(m_tpEditableText->put_Text(currentText.Get()));
    }

    if (!IsEditable() || !m_tpEditableText)
    {
        return S_OK;
    }

    if (m_tpCalendarButtonOverlay)
    {
        IFC_RETURN(m_tpCalendarButtonOverlay.Cast<Border>()->put_Visibility(xaml::Visibility_Visible));
    }

    if (!IsEditable() || !m_tpEditableText)
    {
        return S_OK;
    }

    if (!m_isEditableModeConfigured)
    {
        auto editableTextBox = m_tpEditableText.Cast<TextBox>();

        IFC_RETURN(m_epEditableTextTextChangedHandler.AttachEventHandler(
            editableTextBox,
            [this](IInspectable* pSender, xaml_controls::ITextChangedEventArgs* pArgs)
            {
                return OnEditableTextTextChanged(pSender, pArgs);
            }));

        // Listen to PreviewKeyDown so Alt+Down and F4 are intercepted before TextBox handles them.
        IFC_RETURN(m_epEditableTextPreviewKeyDownHandler.AttachEventHandler(
            editableTextBox,
            [this](IInspectable* pSender, xaml_input::IKeyRoutedEventArgs* pArgs)
            {
                return OnEditableTextPreviewKeyDown(pSender, pArgs);
            }));

        IFC_RETURN(m_epEditableTextKeyDownHandler.AttachEventHandler(
            editableTextBox,
            [this](IInspectable* pSender, xaml_input::IKeyRoutedEventArgs* pArgs)
            {
                return OnEditableTextKeyDown(pSender, pArgs);
            }));

        IFC_RETURN(m_epEditableTextLostFocusHandler.AttachEventHandler(
            editableTextBox,
            [this](IInspectable* pSender, xaml::IRoutedEventArgs* pArgs)
            {
                return OnEditableTextLostFocus(pSender, pArgs);
            }));

        if (m_tpCalendarButtonOverlay)
        {
            auto overlayBorder = m_tpCalendarButtonOverlay.Cast<Border>();
            IFC_RETURN(m_epCalendarButtonOverlayPointerPressedHandler.AttachEventHandler(
                overlayBorder,
                [this](IInspectable* pSender, xaml_input::IPointerRoutedEventArgs* pArgs)
                {
                    return OnCalendarButtonOverlayPointerPressed(pSender, pArgs);
                }));

            IFC_RETURN(m_epCalendarButtonOverlayPointerReleasedHandler.AttachEventHandler(
                overlayBorder,
                [this](IInspectable* pSender, xaml_input::IPointerRoutedEventArgs* pArgs)
                {
                    return OnCalendarButtonOverlayPointerReleased(pSender, pArgs);
                }));

            IFC_RETURN(m_epCalendarButtonOverlayPointerCaptureLostHandler.AttachEventHandler(
                overlayBorder,
                [this](IInspectable* pSender, xaml_input::IPointerRoutedEventArgs* pArgs)
                {
                    return OnCalendarButtonOverlayPointerCanceledOrCaptureLost(pSender, pArgs);
                }));
        }

        m_isEditableModeConfigured = true;
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::DisableEditableMode()
{
    if (m_isEditableModeConfigured)
    {
        IFC_RETURN(DetachHandler(m_epEditableTextTextChangedHandler, m_tpEditableText));
        IFC_RETURN(DetachHandler(m_epEditableTextPreviewKeyDownHandler, m_tpEditableText));
        IFC_RETURN(DetachHandler(m_epEditableTextKeyDownHandler, m_tpEditableText));
        IFC_RETURN(DetachHandler(m_epEditableTextLostFocusHandler, m_tpEditableText));
        IFC_RETURN(DetachHandler(m_epCalendarButtonOverlayPointerPressedHandler, m_tpCalendarButtonOverlay));
        IFC_RETURN(DetachHandler(m_epCalendarButtonOverlayPointerReleasedHandler, m_tpCalendarButtonOverlay));
        IFC_RETURN(DetachHandler(m_epCalendarButtonOverlayPointerCaptureLostHandler, m_tpCalendarButtonOverlay));
        m_isEditableModeConfigured = false;
    }

    if (m_tpEditableText)
    {
        IFC_RETURN(m_tpEditableText.Cast<TextBox>()->put_Visibility(xaml::Visibility_Collapsed));
    }

    if (m_tpCalendarButtonOverlay)
    {
        IFC_RETURN(m_tpCalendarButtonOverlay.Cast<Border>()->put_Visibility(xaml::Visibility_Collapsed));
    }

    if (m_tpDateText)
    {
        IFC_RETURN(m_tpDateText.Cast<TextBlock>()->put_Visibility(xaml::Visibility_Visible));
    }

    m_isPressedOnCalendarButton = false;
    m_calendarButtonPressedPointerId = 0;
    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::SyncTextProperties(_In_opt_ HSTRING text)
{
    const UINT32 startGeneration = m_dateOrTextGeneration;

    wrl_wrappers::HString existingText;
    IFC_RETURN(get_Text(existingText.GetAddressOf()));

    INT32 cmp = 0;
    IFC_RETURN(WindowsCompareStringOrdinal(existingText.Get(), text, &cmp));
    if (cmp != 0)
    {
        m_isSyncingText = true;
        auto guard = wil::scope_exit([&] { m_isSyncingText = false; });
        IFC_RETURN(put_Text(text));
    }

    // Only write EditableText if no re-entrant callback mutated Text or Date during put_Text.
    if (m_tpEditableText && m_dateOrTextGeneration == startGeneration && !m_hasPendingTextChange)
    {
        wrl_wrappers::HString existingEditableText;
        IFC_RETURN(m_tpEditableText->get_Text(existingEditableText.GetAddressOf()));
        IFC_RETURN(WindowsCompareStringOrdinal(existingEditableText.Get(), text, &cmp));
        if (cmp != 0)
        {
            m_isSyncingText = true;
            auto guard = wil::scope_exit([&] { m_isSyncingText = false; });
            IFC_RETURN(m_tpEditableText->put_Text(text));
        }
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnTextChanged()
{
    ++m_dateOrTextGeneration;

    if (m_isCommittingText)
    {
        // Retain re-entrant Text assignment and process it after the current commit finishes.
        m_hasPendingTextChange = true;
        return S_OK;
    }

    m_isCommittingText = true;
    auto commitGuard = wil::scope_exit([&]
    {
        m_isCommittingText = false;
        m_hasPendingTextChange = false;
    });

    do
    {
        m_hasPendingTextChange = false;
        const UINT32 passGeneration = m_dateOrTextGeneration;

        wrl_wrappers::HString newText;
        IFC_RETURN(get_Text(newText.GetAddressOf()));

        if (m_tpEditableText)
        {
            wrl_wrappers::HString existingEditableText;
            IFC_RETURN(m_tpEditableText->get_Text(existingEditableText.GetAddressOf()));
            INT32 cmp = 0;
            IFC_RETURN(WindowsCompareStringOrdinal(existingEditableText.Get(), newText.Get(), &cmp));
            if (cmp != 0)
            {
                m_isSyncingText = true;
                auto guard = wil::scope_exit([&] { m_isSyncingText = false; });
                IFC_RETURN(m_tpEditableText->put_Text(newText.Get()));
            }
        }

        if (m_dateOrTextGeneration != passGeneration || m_hasPendingTextChange)
        {
            continue;
        }

        IFC_RETURN(CommitText(newText.Get()));
    } while (m_hasPendingTextChange);

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::RevertEditableText()
{
    ctl::ComPtr<wf::IReference<wf::DateTime>> spDateReference;
    wrl_wrappers::HString formattedDate;

    IFC_RETURN(get_Date(&spDateReference));
    if (spDateReference)
    {
        wf::DateTime date;
        IFC_RETURN(spDateReference->get_Value(&date));
        IFC_RETURN(FormatDateValue(date, formattedDate.GetAddressOf()));
    }

    IFC_RETURN(SyncTextProperties(formattedDate.Get()));
    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::CommitText(_In_opt_ HSTRING text)
{
    const UINT32 startGeneration = m_dateOrTextGeneration;

    ctl::ComPtr<wf::IReference<wf::DateTime>> spCurrentDateReference;
    IFC_RETURN(get_Date(&spCurrentDateReference));

    if (spCurrentDateReference && text != nullptr && !WindowsIsStringEmpty(text))
    {
        wf::DateTime currentDate;
        wrl_wrappers::HString currentFormatted;
        IFC_RETURN(spCurrentDateReference->get_Value(&currentDate));
        IFC_RETURN(FormatDateValue(currentDate, currentFormatted.GetAddressOf()));

        INT32 cmp = 0;
        IFC_RETURN(WindowsCompareStringOrdinal(currentFormatted.Get(), text, &cmp));
        if (cmp == 0)
        {
            // Text already matches the formatted current Date; avoid re-parsing to prevent precision loss.
            IFC_RETURN(SyncTextProperties(currentFormatted.Get()));
            return S_OK;
        }
    }

    bool isEmpty = false;
    bool isValid = false;
    wf::DateTime parsedDate{};
    HRESULT errorHr = S_OK;

    IFC_RETURN(TryParseDate(text, &isEmpty, &isValid, &parsedDate, &errorHr));

    if (isEmpty)
    {
        if (spCurrentDateReference)
        {
            IFC_RETURN(put_Date(nullptr));
        }
        else
        {
            IFC_RETURN(SyncTextProperties(nullptr));
        }
        return S_OK;
    }

    if (isValid)
    {
        bool dateChanged = true;
        if (spCurrentDateReference)
        {
            wf::DateTime currentDate;
            IFC_RETURN(spCurrentDateReference->get_Value(&currentDate));
            dateChanged = (currentDate.UniversalTime != parsedDate.UniversalTime);
        }

        if (dateChanged)
        {
            ctl::ComPtr<IInspectable> spNewDate;
            ctl::ComPtr<wf::IReference<wf::DateTime>> spNewDateReference;
            IFC_RETURN(PropertyValue::CreateFromDateTime(parsedDate, &spNewDate));
            IFC_RETURN(spNewDate.As(&spNewDateReference));
            IFC_RETURN(put_Date(spNewDateReference.Get()));
        }
        else
        {
            IFC_RETURN(FormatDate());
        }
        return S_OK;
    }

    bool shouldThrow = false;
    IFC_RETURN(RaiseDateValidationError(text, errorHr, &shouldThrow));

    // Only revert if the DateValidationError handler didn't itself assign a new Date or Text.
    if (m_dateOrTextGeneration == startGeneration && !m_hasPendingTextChange)
    {
        IFC_RETURN(RevertEditableText());
    }

    if (shouldThrow)
    {
        return FAILED(errorHr) ? errorHr : E_INVALIDARG;
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::TryParseDate(
    _In_opt_ HSTRING text,
    _Out_ bool* isEmpty,
    _Out_ bool* isValid,
    _Out_ wf::DateTime* parsedDate,
    _Out_ HRESULT* errorHr)
{
    *isEmpty = false;
    *isValid = false;
    *parsedDate = {};
    *errorHr = S_OK;

    if (text == nullptr || WindowsIsStringEmpty(text))
    {
        *isEmpty = true;
        *isValid = true;
        return S_OK;
    }

    UINT32 rawLength = 0;
    const wchar_t* rawBuffer = WindowsGetStringRawBuffer(text, &rawLength);
    std::wstring cleaned = CleanDateInput(rawBuffer, rawLength);

    if (cleaned.empty())
    {
        *isEmpty = true;
        *isValid = true;
        return S_OK;
    }

    ctl::ComPtr<wg::ICalendarFactory> spCalendarFactory;
    ctl::ComPtr<wg::ICalendar> spCalendar;
    IFC_RETURN(ctl::GetActivationFactory(
        wrl_wrappers::HStringReference(RuntimeClass_Windows_Globalization_Calendar).Get(),
        &spCalendarFactory));

    wrl_wrappers::HString strCalendarIdentifier;
    wrl_wrappers::HString strLanguage;
    ctl::ComPtr<wfc::IIterable<HSTRING>> spLanguages;
    IFC_RETURN(get_CalendarIdentifier(strCalendarIdentifier.GetAddressOf()));
    IFC_RETURN(get_Language(strLanguage.GetAddressOf()));
    IFC_RETURN(CalendarView::CreateCalendarLanguagesStatic(std::move(strLanguage), &spLanguages));

    wrl_wrappers::HStringReference strClock(L"24HourClock");
    IFC_RETURN(spCalendarFactory->CreateCalendar(
        spLanguages.Get(),
        strCalendarIdentifier.Get(),
        strClock.Get(),
        spCalendar.ReleaseAndGetAddressOf()));

    // Clamp MinDate and MaxDate to the active calendar's supported range (e.g. UmAlQuraCalendar),
    // matching CalendarView::OnCalendarChanged.
    wf::DateTime calMinDate{};
    wf::DateTime calMaxDate{};
    IFC_RETURN(spCalendar->SetToMin());
    IFC_RETURN(spCalendar->GetDateTime(&calMinDate));
    IFC_RETURN(spCalendar->SetToMax());
    IFC_RETURN(spCalendar->GetDateTime(&calMaxDate));

    wf::DateTime minDate{};
    wf::DateTime maxDate{};
    IFC_RETURN(get_MinDate(&minDate));
    IFC_RETURN(get_MaxDate(&maxDate));

    minDate.UniversalTime = std::min(calMaxDate.UniversalTime, std::max(calMinDate.UniversalTime, minDate.UniversalTime));
    maxDate.UniversalTime = std::min(calMaxDate.UniversalTime, std::max(calMinDate.UniversalTime, maxDate.UniversalTime));

    int minEra = 0, minYear = 0, minMonth = 0, minDay = 0;
    IFC_RETURN(spCalendar->SetDateTime(minDate));
    IFC_RETURN(spCalendar->get_Era(&minEra));
    IFC_RETURN(spCalendar->get_Year(&minYear));
    IFC_RETURN(spCalendar->get_Month(&minMonth));
    IFC_RETURN(spCalendar->get_Day(&minDay));

    int maxEra = 0, maxYear = 0, maxMonth = 0, maxDay = 0;
    IFC_RETURN(spCalendar->SetDateTime(maxDate));
    IFC_RETURN(spCalendar->get_Era(&maxEra));
    IFC_RETURN(spCalendar->get_Year(&maxYear));
    IFC_RETURN(spCalendar->get_Month(&maxMonth));
    IFC_RETURN(spCalendar->get_Day(&maxDay));

    int year = 0;
    int month = 0;
    int day = 0;
    bool parsedFromIso = TryParseIsoDate(cleaned, year, month, day);

    if (parsedFromIso)
    {
        // ISO-8601 fields are always Gregorian; convert to an absolute DateTime via a Gregorian
        // calendar at noon before validating against MinDate/MaxDate in CalendarIdentifier.
        ctl::ComPtr<wg::ICalendar> spGregorianCalendar;
        wrl_wrappers::HStringReference strGregorian(L"GregorianCalendar");
        IFC_RETURN(spCalendarFactory->CreateCalendar(
            spLanguages.Get(),
            strGregorian.Get(),
            strClock.Get(),
            spGregorianCalendar.ReleaseAndGetAddressOf()));

        HRESULT hrGreg = spGregorianCalendar->put_Day(1);
        if (SUCCEEDED(hrGreg)) hrGreg = spGregorianCalendar->put_Year(year);
        if (SUCCEEDED(hrGreg)) hrGreg = spGregorianCalendar->put_Month(month);
        if (SUCCEEDED(hrGreg)) hrGreg = spGregorianCalendar->put_Day(day);
        if (SUCCEEDED(hrGreg)) hrGreg = spGregorianCalendar->put_Hour(kDateSentinelHour);
        if (SUCCEEDED(hrGreg)) hrGreg = spGregorianCalendar->put_Minute(0);
        if (SUCCEEDED(hrGreg)) hrGreg = spGregorianCalendar->put_Second(0);
        if (SUCCEEDED(hrGreg)) hrGreg = spGregorianCalendar->put_Nanosecond(0);

        if (FAILED(hrGreg))
        {
            *isValid = false;
            *errorHr = E_INVALIDARG;
            return S_OK;
        }

        wf::DateTime isoDateTime{};
        IFC_RETURN(spGregorianCalendar->GetDateTime(&isoDateTime));

        if (isoDateTime.UniversalTime < calMinDate.UniversalTime ||
            isoDateTime.UniversalTime > calMaxDate.UniversalTime)
        {
            *isValid = false;
            *errorHr = E_BOUNDS;
            return S_OK;
        }

        int targetEra = 0, targetYear = 0, targetMonth = 0, targetDay = 0;
        IFC_RETURN(spCalendar->SetDateTime(isoDateTime));
        IFC_RETURN(spCalendar->get_Era(&targetEra));
        IFC_RETURN(spCalendar->get_Year(&targetYear));
        IFC_RETURN(spCalendar->get_Month(&targetMonth));
        IFC_RETURN(spCalendar->get_Day(&targetDay));

        if (CompareEraYmd(targetEra, targetYear, targetMonth, targetDay, minEra, minYear, minMonth, minDay) < 0 ||
            CompareEraYmd(targetEra, targetYear, targetMonth, targetDay, maxEra, maxYear, maxMonth, maxDay) > 0)
        {
            *isValid = false;
            *errorHr = E_BOUNDS;
            return S_OK;
        }

        if (isoDateTime.UniversalTime < minDate.UniversalTime)
        {
            isoDateTime.UniversalTime = minDate.UniversalTime;
        }
        else if (isoDateTime.UniversalTime > maxDate.UniversalTime)
        {
            isoDateTime.UniversalTime = maxDate.UniversalTime;
        }

        *parsedDate = isoDateTime;
        *isValid = true;
        return S_OK;
    }

    // Non-ISO input: first respect explicit DateFormat field ordering (e.g. DMY vs MDY)
    // so display format and numeric parsing stay aligned regardless of control Language.
    bool parsedYmd = false;
    wrl_wrappers::HString dateFormat;
    IFC_RETURN(get_DateFormat(dateFormat.GetAddressOf()));
    if (!dateFormat.IsEmpty())
    {
        NumericDateOrder order = ExtractDateOrderFromFormat(std::wstring(dateFormat.GetRawBuffer(nullptr)));
        if (order != NumericDateOrder::None)
        {
            parsedYmd = TryParseNumericDateWithOrder(cleaned, order, year, month, day);
        }
    }

    if (!parsedYmd)
    {
        LCID lcid = LOCALE_USER_DEFAULT;
        wrl_wrappers::HString langForParse;
        IFC_RETURN(get_Language(langForParse.GetAddressOf()));
        if (!langForParse.IsEmpty())
        {
            LCID langLcid = ::LocaleNameToLCID(langForParse.GetRawBuffer(nullptr), LOCALE_ALLOW_NEUTRAL_NAMES);
            if (langLcid != 0)
            {
                lcid = langLcid;
            }
        }
        parsedYmd = TryParseOleAutDate(cleaned, lcid, year, month, day);
    }

    if (!parsedYmd)
    {
        *isValid = false;
        *errorHr = E_INVALIDARG;
        return S_OK;
    }

    // Build DateTime at noon (kDateSentinelHour) to avoid DST spring-forward days with no local midnight.
    // Set Day=1 before Year/Month to avoid intermediate invalid day-of-month clamping.
    HRESULT hrCal = spCalendar->put_Day(1);
    if (SUCCEEDED(hrCal)) hrCal = spCalendar->put_Year(year);
    if (SUCCEEDED(hrCal)) hrCal = spCalendar->put_Month(month);
    if (SUCCEEDED(hrCal)) hrCal = spCalendar->put_Day(day);
    if (SUCCEEDED(hrCal)) hrCal = spCalendar->put_Hour(kDateSentinelHour);
    if (SUCCEEDED(hrCal)) hrCal = spCalendar->put_Minute(0);
    if (SUCCEEDED(hrCal)) hrCal = spCalendar->put_Second(0);
    if (SUCCEEDED(hrCal)) hrCal = spCalendar->put_Nanosecond(0);

    if (FAILED(hrCal))
    {
        // Reject out-of-calendar-range years with E_BOUNDS if clearly outside [minYear, maxYear].
        *isValid = false;
        *errorHr = (year < minYear || year > maxYear) ? E_BOUNDS : E_INVALIDARG;
        return S_OK;
    }

    // Verify calendar didn't silently clamp day/month/year and check against MinDate/MaxDate.
    int actualEra = 0, actualYear = 0, actualMonth = 0, actualDay = 0;
    IFC_RETURN(spCalendar->get_Era(&actualEra));
    IFC_RETURN(spCalendar->get_Year(&actualYear));
    IFC_RETURN(spCalendar->get_Month(&actualMonth));
    IFC_RETURN(spCalendar->get_Day(&actualDay));

    if (actualYear != year || actualMonth != month || actualDay != day)
    {
        *isValid = false;
        *errorHr = E_INVALIDARG;
        return S_OK;
    }

    if (CompareEraYmd(actualEra, actualYear, actualMonth, actualDay, minEra, minYear, minMonth, minDay) < 0 ||
        CompareEraYmd(actualEra, actualYear, actualMonth, actualDay, maxEra, maxYear, maxMonth, maxDay) > 0)
    {
        *isValid = false;
        *errorHr = E_BOUNDS;
        return S_OK;
    }

    wf::DateTime result{};
    IFC_RETURN(spCalendar->GetDateTime(&result));

    if (result.UniversalTime < minDate.UniversalTime)
    {
        result.UniversalTime = minDate.UniversalTime;
    }
    else if (result.UniversalTime > maxDate.UniversalTime)
    {
        result.UniversalTime = maxDate.UniversalTime;
    }

    *parsedDate = result;
    *isValid = true;
    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::RaiseDateValidationError(
    _In_opt_ HSTRING text,
    _In_ HRESULT errorHr,
    _Out_ bool* shouldThrow)
{
    *shouldThrow = false;

    ctl::ComPtr<CalendarDatePickerDateValidationErrorEventArgs> spArgs;
    DateValidationErrorEventSourceType* pEventSource = nullptr;

    IFC_RETURN(ctl::make(&spArgs));
    IFC_RETURN(GetDateValidationErrorEventSourceNoRef(&pEventSource));

    IFC_RETURN(spArgs->put_Text(text));
    IFC_RETURN(spArgs->put_Exception(errorHr));
    IFC_RETURN(spArgs->put_ThrowException(FALSE));

    IFC_RETURN(pEventSource->Raise(this, spArgs.Get()));

    BOOLEAN throwException = FALSE;
    IFC_RETURN(spArgs->get_ThrowException(&throwException));
    *shouldThrow = !!throwException;

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnEditableTextTextChanged(
    _In_ IInspectable* pSender,
    _In_ xaml_controls::ITextChangedEventArgs* pArgs)
{
    if (m_isSyncingText || !m_tpEditableText)
    {
        return S_OK;
    }

    wrl_wrappers::HString editableText;
    IFC_RETURN(m_tpEditableText->get_Text(editableText.GetAddressOf()));

    wrl_wrappers::HString existingText;
    IFC_RETURN(get_Text(existingText.GetAddressOf()));
    INT32 cmp = 0;
    IFC_RETURN(WindowsCompareStringOrdinal(existingText.Get(), editableText.Get(), &cmp));
    if (cmp != 0)
    {
        m_isSyncingText = true;
        auto guard = wil::scope_exit([&] { m_isSyncingText = false; });
        IFC_RETURN(put_Text(editableText.Get()));
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnEditableTextPreviewKeyDown(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IKeyRoutedEventArgs* pArgs)
{
    boolean isHandled = false;
    IFC_RETURN(pArgs->get_Handled(&isHandled));
    if (isHandled)
    {
        return S_OK;
    }

    wsy::VirtualKey key = wsy::VirtualKey_None;
    wsy::VirtualKeyModifiers modifiers = wsy::VirtualKeyModifiers_None;
    IFC_RETURN(GetKeyboardModifiers(&modifiers));
    IFC_RETURN(pArgs->get_Key(&key));

    if ((modifiers == wsy::VirtualKeyModifiers_Menu && key == wsy::VirtualKey_Down) ||
        (modifiers == wsy::VirtualKeyModifiers_None && key == wsy::VirtualKey_F4))
    {
        BOOLEAN isCalendarOpen = FALSE;
        IFC_RETURN(get_IsCalendarOpen(&isCalendarOpen));
        if (!isCalendarOpen && m_tpEditableText)
        {
            wrl_wrappers::HString editableText;
            IFC_RETURN(m_tpEditableText->get_Text(editableText.GetAddressOf()));
            IFC_RETURN(CommitText(editableText.Get()));
        }
        IFC_RETURN(put_IsCalendarOpen(!isCalendarOpen));
        IFC_RETURN(pArgs->put_Handled(TRUE));
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnEditableTextKeyDown(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IKeyRoutedEventArgs* pArgs)
{
    boolean isHandled = false;
    IFC_RETURN(pArgs->get_Handled(&isHandled));
    if (isHandled)
    {
        return S_OK;
    }

    wsy::VirtualKey key = wsy::VirtualKey_None;
    wsy::VirtualKeyModifiers modifiers = wsy::VirtualKeyModifiers_None;
    IFC_RETURN(GetKeyboardModifiers(&modifiers));
    IFC_RETURN(pArgs->get_Key(&key));

    if (modifiers == wsy::VirtualKeyModifiers_None && key == wsy::VirtualKey_Enter)
    {
        wrl_wrappers::HString editableText;
        if (m_tpEditableText)
        {
            IFC_RETURN(m_tpEditableText->get_Text(editableText.GetAddressOf()));
        }
        IFC_RETURN(pArgs->put_Handled(TRUE));
        IFC_RETURN(CommitText(editableText.Get()));
    }
    else if (modifiers == wsy::VirtualKeyModifiers_None && key == wsy::VirtualKey_Escape)
    {
        IFC_RETURN(pArgs->put_Handled(TRUE));
        IFC_RETURN(RevertEditableText());
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnEditableTextLostFocus(
    _In_ IInspectable* pSender,
    _In_ xaml::IRoutedEventArgs* pArgs)
{
    if (!m_tpEditableText || !IsEditable())
    {
        return S_OK;
    }

    wrl_wrappers::HString editableText;
    IFC_RETURN(m_tpEditableText->get_Text(editableText.GetAddressOf()));
    IFC_RETURN(CommitText(editableText.Get()));
    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnCalendarViewPreviewKeyDown(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IKeyRoutedEventArgs* pArgs)
{
    if (!IsEditable())
    {
        return S_OK;
    }

    boolean isHandled = false;
    IFC_RETURN(pArgs->get_Handled(&isHandled));
    if (isHandled)
    {
        return S_OK;
    }

    wsy::VirtualKey key = wsy::VirtualKey_None;
    wsy::VirtualKeyModifiers modifiers = wsy::VirtualKeyModifiers_None;
    IFC_RETURN(GetKeyboardModifiers(&modifiers));
    IFC_RETURN(pArgs->get_Key(&key));

    if ((modifiers == wsy::VirtualKeyModifiers_Menu && key == wsy::VirtualKey_Down) ||
        (modifiers == wsy::VirtualKeyModifiers_None && key == wsy::VirtualKey_F4))
    {
        BOOLEAN isCalendarOpen = FALSE;
        IFC_RETURN(get_IsCalendarOpen(&isCalendarOpen));
        if (isCalendarOpen)
        {
            IFC_RETURN(put_IsCalendarOpen(FALSE));
            IFC_RETURN(pArgs->put_Handled(TRUE));
        }
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnCalendarButtonOverlayPointerPressed(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    boolean isEnabled = false;
    IFC_RETURN(get_IsEnabled(&isEnabled));
    if (!isEnabled || !m_tpCalendarButtonOverlay)
    {
        return S_OK;
    }

    ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
    ctl::ComPtr<ixp::IPointerPointProperties> spPointerProperties;
    IFC_RETURN(pArgs->GetCurrentPoint(m_tpCalendarButtonOverlay.Cast<Border>(), &spPointerPoint));
    IFCPTR_RETURN(spPointerPoint);
    IFC_RETURN(spPointerPoint->get_Properties(&spPointerProperties));
    IFCPTR_RETURN(spPointerProperties);

    mui::PointerDeviceType deviceType = mui::PointerDeviceType_Mouse;
    IFC_RETURN(spPointerPoint->get_PointerDeviceType(&deviceType));

    boolean isPrimaryPress = true;
    if (deviceType == mui::PointerDeviceType_Mouse)
    {
        IFC_RETURN(spPointerProperties->get_IsLeftButtonPressed(&isPrimaryPress));
    }

    if (isPrimaryPress)
    {
        UINT32 pointerId = 0;
        IFC_RETURN(spPointerPoint->get_PointerId(&pointerId));

        ctl::ComPtr<xaml_input::IPointer> spPointer;
        IFC_RETURN(pArgs->get_Pointer(&spPointer));
        if (spPointer)
        {
            BOOLEAN captured = FALSE;
            IFC_RETURN(m_tpCalendarButtonOverlay.Cast<Border>()->CapturePointer(spPointer.Get(), &captured));
        }

        m_isPressedOnCalendarButton = true;
        m_calendarButtonPressedPointerId = pointerId;
        IFC_RETURN(pArgs->put_Handled(TRUE));
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnCalendarButtonOverlayPointerReleased(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    boolean isEnabled = false;
    IFC_RETURN(get_IsEnabled(&isEnabled));
    if (!isEnabled || !m_tpCalendarButtonOverlay)
    {
        m_isPressedOnCalendarButton = false;
        m_calendarButtonPressedPointerId = 0;
        return S_OK;
    }

    if (!m_isPressedOnCalendarButton)
    {
        return S_OK;
    }

    ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
    ctl::ComPtr<ixp::IPointerPointProperties> spPointerProperties;
    IFC_RETURN(pArgs->GetCurrentPoint(m_tpCalendarButtonOverlay.Cast<Border>(), &spPointerPoint));
    IFCPTR_RETURN(spPointerPoint);
    IFC_RETURN(spPointerPoint->get_Properties(&spPointerProperties));
    IFCPTR_RETURN(spPointerProperties);

    UINT32 pointerId = 0;
    IFC_RETURN(spPointerPoint->get_PointerId(&pointerId));
    if (pointerId != m_calendarButtonPressedPointerId)
    {
        return S_OK;
    }

    mui::PointerDeviceType deviceType = mui::PointerDeviceType_Mouse;
    IFC_RETURN(spPointerPoint->get_PointerDeviceType(&deviceType));
    if (deviceType == mui::PointerDeviceType_Mouse)
    {
        ixp::PointerUpdateKind updateKind = ixp::PointerUpdateKind_Other;
        IFC_RETURN(spPointerProperties->get_PointerUpdateKind(&updateKind));
        if (updateKind != ixp::PointerUpdateKind_LeftButtonReleased)
        {
            return S_OK;
        }
    }

    m_isPressedOnCalendarButton = false;
    m_calendarButtonPressedPointerId = 0;

    ctl::ComPtr<xaml_input::IPointer> spPointer;
    IFC_RETURN(pArgs->get_Pointer(&spPointer));
    if (spPointer)
    {
        IFC_RETURN(m_tpCalendarButtonOverlay.Cast<Border>()->ReleasePointerCapture(spPointer.Get()));
    }

    // Only activate if released inside the overlay bounds.
    wf::Point position{};
    DOUBLE actualWidth = 0.0;
    DOUBLE actualHeight = 0.0;
    IFC_RETURN(spPointerPoint->get_Position(&position));
    IFC_RETURN(m_tpCalendarButtonOverlay.Cast<Border>()->get_ActualWidth(&actualWidth));
    IFC_RETURN(m_tpCalendarButtonOverlay.Cast<Border>()->get_ActualHeight(&actualHeight));

    const bool isInside =
        position.X >= 0.0 && position.X <= actualWidth &&
        position.Y >= 0.0 && position.Y <= actualHeight;

    IFC_RETURN(pArgs->put_Handled(TRUE));

    if (isInside)
    {
        BOOLEAN isCalendarOpen = FALSE;
        IFC_RETURN(get_IsCalendarOpen(&isCalendarOpen));
        if (!isCalendarOpen && m_tpEditableText)
        {
            wrl_wrappers::HString editableText;
            IFC_RETURN(m_tpEditableText->get_Text(editableText.GetAddressOf()));
            IFC_RETURN(CommitText(editableText.Get()));
        }

        IFC_RETURN(put_IsCalendarOpen(!isCalendarOpen));

        ElementSoundPlayerService* soundPlayerService = DXamlCore::GetCurrent()->GetElementSoundPlayerServiceNoRef();
        IFC_RETURN(soundPlayerService->RequestInteractionSoundForElement(xaml::ElementSoundKind_Invoke, this));
    }

    return S_OK;
}

_Check_return_ HRESULT CalendarDatePicker::OnCalendarButtonOverlayPointerCanceledOrCaptureLost(
    _In_ IInspectable* pSender,
    _In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    if (!m_isPressedOnCalendarButton)
    {
        return S_OK;
    }

    ctl::ComPtr<ixp::IPointerPoint> spPointerPoint;
    IFC_RETURN(pArgs->GetCurrentPoint(nullptr, &spPointerPoint));
    if (spPointerPoint)
    {
        UINT32 pointerId = 0;
        IFC_RETURN(spPointerPoint->get_PointerId(&pointerId));
        if (pointerId == m_calendarButtonPressedPointerId)
        {
            m_isPressedOnCalendarButton = false;
            m_calendarButtonPressedPointerId = 0;
        }
    }
    else
    {
        m_isPressedOnCalendarButton = false;
        m_calendarButtonPressedPointerId = 0;
    }

    return S_OK;
}
#endif