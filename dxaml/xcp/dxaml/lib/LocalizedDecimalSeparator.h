// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <locale.h>

namespace DirectUI
{
    // The "C" locale always writes a '.'. An app can give the C runtime another locale with setlocale.
    inline _locale_t GetCLocale()
    {
        static const _locale_t cLocale = _wcreate_locale(LC_ALL, L"C");
        return cLocale;
    }

    // Gives a number that was written with a '.' the decimal separator of the user's regional format.
    // The text will be drawn in the given language.
    inline _Check_return_ HRESULT LocalizeDecimalSeparator(
        _In_z_ const WCHAR* number,
        _In_opt_ HSTRING language,
        _Outptr_ HSTRING* localizedNumber)
    {
        std::wstring text(number);
        const size_t decimalPoint = text.find(L'.');
        if (decimalPoint != std::wstring::npos)
        {
            const LCID regionalFormat = GetThreadLocale(); // the user's, unless the app gives the thread another one
            DWORD formatDigitSubstitution = 1;
            DWORD languageDigitSubstitution = 1;
            WCHAR decimalSeparator[4];

            GetLocaleInfo(regionalFormat, LOCALE_IDIGITSUBSTITUTION | LOCALE_RETURN_NUMBER,
                reinterpret_cast<LPWSTR>(&formatDigitSubstitution), sizeof(formatDigitSubstitution) / sizeof(WCHAR));
            GetLocaleInfoEx(HStringUtil::GetRawBuffer(language, nullptr), LOCALE_IDIGITSUBSTITUTION | LOCALE_RETURN_NUMBER,
                reinterpret_cast<LPWSTR>(&languageDigitSubstitution), sizeof(languageDigitSubstitution) / sizeof(WCHAR));

            // LOCALE_IDIGITSUBSTITUTION 1 means that digits are never substituted, also for a language that Windows doesn't know.
            // Otherwise the '.' stays: where TextBlock draws other digits for the language, always (2) or only in a right-to-left
            // text (0), it replaces the '.' too, and would draw a ',' as the thousands separator. The separator of such a regional
            // format belongs to its own digits.
            if (formatDigitSubstitution == 1 && languageDigitSubstitution == 1 &&
                GetLocaleInfo(regionalFormat, LOCALE_SDECIMAL, decimalSeparator, ARRAYSIZE(decimalSeparator)) > 1 /* not empty */)
            {
                text.replace(decimalPoint, 1, decimalSeparator);
            }
        }

        return WindowsCreateString(text.c_str(), static_cast<UINT32>(text.length()), localizedNumber);
    }
}
