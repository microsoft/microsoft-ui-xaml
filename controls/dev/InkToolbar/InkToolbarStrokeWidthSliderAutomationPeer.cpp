// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"

#include "InkToolbarStrokeWidthSliderAutomationPeer.h"

#include <algorithm>
#include <cerrno>
#include <clocale>
#include <cmath>
#include <cstdlib>
#include <format>
#include <string>

#include "ResourceAccessor.h"
#include "Utils.h"

#include "InkToolbarStrokeWidthSliderAutomationPeer.properties.cpp"

namespace
{
    // The decimal symbol of the thread's locale: the user's regional format, unless the app sets another one.
    std::wstring GetDecimalSymbol()
    {
        const LCID locale = GetThreadLocale();
        DWORD digitSubstitution = 1;
        GetLocaleInfoW(locale, LOCALE_IDIGITSUBSTITUTION | LOCALE_RETURN_NUMBER,
            reinterpret_cast<LPWSTR>(&digitSubstitution), sizeof(digitSubstitution) / sizeof(WCHAR));

        // A format with digits of its own has a symbol for those digits. Between the digits 0 to 9 it can mean
        // something else (Persian 1/5 is read as one fifth), so the '.' stays there.
        WCHAR symbol[4];
        if (digitSubstitution == 1 && GetLocaleInfoW(locale, LOCALE_SDECIMAL, symbol, ARRAYSIZE(symbol)) > 1)
        {
            return symbol;
        }

        return L".";
    }
}

InkToolbarStrokeWidthSliderAutomationPeer::InkToolbarStrokeWidthSliderAutomationPeer(winrt::InkToolbarStrokeWidthSlider const& owner)
    : ReferenceTracker(owner)
{
    // Resolve here (peer creation, UI thread) and cache; the same lookup from the GetHelpTextCore UIA
    // callback can escape as a fail-fast.
    try { m_rangeFormat = ResourceAccessor::GetLocalizedStringResource(SR_InkToolbarStrokeWidthSliderRangeFormat); }
    catch (...) { m_rangeFormat = L"Minimum %1!s!, maximum %2!s!"; }
    try { m_nameFormat = ResourceAccessor::GetLocalizedStringResource(SR_InkToolbarStrokeWidthSliderNameFormat); }
    catch (...) { m_nameFormat = L"%1!s!, %2!s!"; }
}

winrt::IInspectable InkToolbarStrokeWidthSliderAutomationPeer::GetPatternCore(winrt::PatternInterface const& patternInterface)
{
    // Narrator reads a plain Slider's RangeValue as a percentage of (Maximum - Minimum). Exposing a
    // Value pattern makes it announce the absolute stroke width (e.g. "2") instead.
    if (patternInterface == winrt::PatternInterface::Value)
    {
        return *this;
    }

    return __super::GetPatternCore(patternInterface);
}

winrt::hstring InkToolbarStrokeWidthSliderAutomationPeer::GetNameCore()
{
    // Narrator reads the name on every focus but does not reliably speak HelpText or the RangeValue
    // bounds for a Value-pattern slider, so fold the absolute minimum and maximum stroke width into
    // the name to guarantee they are announced.
    auto baseName = __super::GetNameCore();
    if (auto owner = Owner().try_as<winrt::Microsoft::UI::Xaml::Controls::Primitives::RangeBase>())
    {
        auto range = StringUtil::FormatString(
            m_rangeFormat, ValueToString(owner.Minimum()).c_str(), ValueToString(owner.Maximum()).c_str());
        if (!range.empty())
        {
            if (baseName.empty())
            {
                return range;
            }
            return StringUtil::FormatString(m_nameFormat, baseName.c_str(), range.c_str());
        }
    }

    return baseName;
}

bool InkToolbarStrokeWidthSliderAutomationPeer::IsReadOnly()
{
    return false;
}

winrt::hstring InkToolbarStrokeWidthSliderAutomationPeer::Value()
{
    if (auto owner = Owner().try_as<winrt::Microsoft::UI::Xaml::Controls::Primitives::RangeBase>())
    {
        return ValueToString(owner.Value());
    }

    return L"";
}

void InkToolbarStrokeWidthSliderAutomationPeer::SetValue(winrt::hstring const& value)
{
    auto owner = Owner().try_as<winrt::Microsoft::UI::Xaml::Controls::Primitives::RangeBase>();
    if (!owner)
    {
        return;
    }

    // Read the decimal symbol that Value writes. A '.' is read in every regional format.
    std::wstring text{ value };
    const auto decimalSymbol = GetDecimalSymbol();
    if (const auto position = text.find(decimalSymbol); position != std::wstring::npos)
    {
        text.replace(position, decimalSymbol.size(), L".");
    }

    // The "C" locale always reads a '.'. An app can give the C runtime another locale with setlocale, and std::stod follows it.
    static const _locale_t cLocale = _wcreate_locale(LC_ALL, L"C");
    const auto number = winrt::to_string(text);
    char* end = nullptr;
    errno = 0;
    const double parsed = _strtod_l(number.c_str(), &end, cLocale);
    if (end == number.c_str() || errno == ERANGE)
    {
        // UIA SetValue contract: a value that is not a number is rejected.
        throw winrt::hresult_invalid_argument();
    }

    owner.Value(std::clamp(parsed, owner.Minimum(), owner.Maximum()));
}

void InkToolbarStrokeWidthSliderAutomationPeer::RaiseValueChanged(double oldValue, double newValue)
{
    __super::RaisePropertyChangedEvent(
        winrt::ValuePatternIdentifiers::ValueProperty(),
        box_value(ValueToString(oldValue)),
        box_value(ValueToString(newValue)));
}

winrt::hstring InkToolbarStrokeWidthSliderAutomationPeer::ValueToString(double value)
{
    // Report the actual stroke width, not a rounded integer, so fractional widths are announced
    // accurately. Whole widths read as "2" rather than "2.0".
    if (value == std::floor(value))
    {
        return winrt::to_hstring(static_cast<int>(value));
    }

    std::wstring text = std::format(L"{:f}", value); // always with a '.', std::to_wstring follows the C runtime's locale
    text.erase(text.find_last_not_of(L'0') + 1);
    if (!text.empty() && text.back() == L'.')
    {
        text.pop_back();
    }
    if (const auto position = text.find(L'.'); position != std::wstring::npos)
    {
        text.replace(position, 1, GetDecimalSymbol());
    }
    return winrt::hstring{ text };
}
