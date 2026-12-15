// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WinTextCoreNumberSubstitutionIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <Microsoft.UI.Interop.h>

#include <chrono>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        // Hosts one child and counts its own MeasureOverride calls (UI thread only).
        ref class MeasureCountingPanel sealed : public xaml_controls::Panel
        {
        internal:
            int MeasureCount = 0;

        protected:
            wf::Size MeasureOverride(wf::Size availableSize) override
            {
                ++MeasureCount;
                auto child = Children->GetAt(0);
                child->Measure(availableSize);
                return child->DesiredSize;
            }

            wf::Size ArrangeOverride(wf::Size finalSize) override
            {
                Children->GetAt(0)->Arrange(wf::Rect(0, 0, finalSize.Width, finalSize.Height));
                return finalSize;
            }
        };

        // Returns the top-level window of the test's XAML content (its ContentIslandEnvironment's AppWindowId). The product
        // learns about setting changes from that window's WM_SETTINGCHANGE (ContentIslandEnvironment.SettingChanged).
        HWND GetXamlTopLevelWindow(xaml::UIElement^ element)
        {
            HWND hwnd = nullptr;
            HRESULT hr = E_PENDING;
            RunOnUIThread([&]()
            {
                const auto windowId = element->XamlRoot->ContentIslandEnvironment->AppWindowId;
                hr = ABI::Microsoft::UI::GetWindowFromWindowId(ABI::Microsoft::UI::WindowId{ windowId.Value }, &hwnd);
            });
            VERIFY_SUCCEEDED(hr);
            VERIFY_IS_TRUE(hwnd != nullptr && ::IsWindow(hwnd), L"The XAML content has a top-level window");
            return hwnd;
        }

        // What the system does after a setting changes: send WM_SETTINGCHANGE with the setting name, here only to the test's own window.
        void SendSettingChange(HWND window, const wchar_t* settingName)
        {
            DWORD_PTR result = 0;
            const LRESULT sent = ::SendMessageTimeoutW(window, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(settingName), SMTO_ABORTIFHUNG, 5000, &result);
            LOG_OUTPUT(L"WM_SETTINGCHANGE '%s' sent: %d", settingName, static_cast<int>(sent));
            VERIFY_ARE_NOT_EQUAL(static_cast<LRESULT>(0), sent, L"The WM_SETTINGCHANGE message was delivered");
        }

        int ReadMeasureCount(MeasureCountingPanel^ panel)
        {
            int count = 0;
            RunOnUIThread([&]() { count = panel->MeasureCount; });
            return count;
        }

        const wchar_t c_asciiDigits[] = L"0123456789";
        const wchar_t c_bengaliDigits[] = L"\u09E6\u09E7\u09E8\u09E9\u09EA\u09EB\u09EC\u09ED\u09EE\u09EF";

        xaml_controls::TextBlock^ MakeDigits(const wchar_t* language, const wchar_t* text)
        {
            auto textBlock = ref new xaml_controls::TextBlock();
            textBlock->FontSize = 40;
            textBlock->Language = ref new Platform::String(language);
            textBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            textBlock->Text = ref new Platform::String(text);
            return textBlock;
        }

        // Re-formats the digits (the text is cleared first so the layout is not reused) and returns the width.
        double RelayoutDigits(xaml_controls::TextBlock^ textBlock, const wchar_t* text)
        {
            double width = 0;
            RunOnUIThread([&]()
            {
                textBlock->Text = L"";
                textBlock->UpdateLayout();
                textBlock->Text = ref new Platform::String(text);
                textBlock->UpdateLayout();
                width = textBlock->ActualWidth;
            });
            return width;
        }
    }

    bool WinTextCoreNumberSubstitutionIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WinTextCoreNumberSubstitutionIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WinTextCoreNumberSubstitutionIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void WinTextCoreNumberSubstitutionIntegrationTests::VerifyIntlSettingChangeKeepsNativeDigitLayout()
    {
        TestCleanupWrapper cleanup;

        // bn-BD uses native digit substitution with Bengali digits in the system locale data.
        int digitSubstitution = -1;
        const int read = ::GetLocaleInfoEx(L"bn-BD", LOCALE_IDIGITSUBSTITUTION | LOCALE_RETURN_NUMBER,
            reinterpret_cast<LPWSTR>(&digitSubstitution), sizeof(digitSubstitution) / sizeof(wchar_t));
        wchar_t nativeDigitList[11] = {};
        ::GetLocaleInfoEx(L"bn-BD", LOCALE_SNATIVEDIGITS, nativeDigitList, ARRAYSIZE(nativeDigitList));
        LOG_OUTPUT(L"bn-BD digit substitution %d, native zero U+%04X", digitSubstitution, static_cast<unsigned int>(nativeDigitList[0]));
        if (read == 0 || digitSubstitution != 2 || nativeDigitList[0] != L'\u09E6')
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"bn-BD does not use native Bengali digits on this machine.");
            return;
        }

        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 300), 1.0f);

        MeasureCountingPanel^ panel = nullptr;
        xaml_controls::TextBlock^ nativeDigits = nullptr;
        xaml_controls::TextBlock^ asciiDigits = nullptr;
        xaml_controls::TextBlock^ literalDigits = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            nativeDigits = MakeDigits(L"bn-BD", c_asciiDigits);
            panel = ref new MeasureCountingPanel();
            panel->Children->Append(nativeDigits);
            asciiDigits = MakeDigits(L"en-US", c_asciiDigits);
            literalDigits = MakeDigits(L"en-US", c_bengaliDigits);
            root->Children->Append(panel);
            root->Children->Append(asciiDigits);
            root->Children->Append(literalDigits);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(panel);
        const HWND window = GetXamlTopLevelWindow(panel);

        const double literalWidth = RelayoutDigits(literalDigits, c_bengaliDigits);
        const double nativeWidthBefore = RelayoutDigits(nativeDigits, c_asciiDigits);
        const double asciiWidthBefore = RelayoutDigits(asciiDigits, c_asciiDigits);
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"Digit widths before: bn-BD %.2f, en-US %.2f, literal Bengali %.2f", nativeWidthBefore, asciiWidthBefore, literalWidth);
        VERIFY_IS_LESS_THAN(std::abs(nativeWidthBefore - literalWidth), 0.5, L"bn-BD lays out ASCII digits as native Bengali digits");
        VERIFY_IS_GREATER_THAN(std::abs(nativeWidthBefore - asciiWidthBefore), 1.0, L"bn-BD digits differ from en-US digits");
        // Negative control: a setting change that is not "intl" does not re-measure the tree.
        const int countBefore = ReadMeasureCount(panel);
        SendSettingChange(window, L"WinUITestUnrelatedSetting");
        TestServices::WindowHelper->WaitForIdle();
        ::Sleep(500);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(countBefore, ReadMeasureCount(panel), L"An unrelated setting change does not re-measure the tree");

        // "intl" drops the cached number substitutions and forces a measure pass over the whole tree.
        SendSettingChange(window, L"intl");
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        int countAfter = countBefore;
        do
        {
            TestServices::WindowHelper->WaitForIdle();
            countAfter = ReadMeasureCount(panel);
        } while (countAfter == countBefore && std::chrono::steady_clock::now() < deadline);
        LOG_OUTPUT(L"MeasureOverride calls: before %d, after the 'intl' change %d", countBefore, countAfter);
        VERIFY_IS_GREATER_THAN(countAfter, countBefore, L"The 'intl' setting change re-measures the tree");

        // The rebuilt number substitution lays the digits out exactly as before.
        const double nativeWidthAfter = RelayoutDigits(nativeDigits, c_asciiDigits);
        const double asciiWidthAfter = RelayoutDigits(asciiDigits, c_asciiDigits);
        LOG_OUTPUT(L"Digit widths after: bn-BD %.2f, en-US %.2f", nativeWidthAfter, asciiWidthAfter);
        VERIFY_IS_LESS_THAN(std::abs(nativeWidthAfter - nativeWidthBefore), 0.5, L"bn-BD digits keep their native width");
        VERIFY_IS_LESS_THAN(std::abs(nativeWidthAfter - literalWidth), 0.5, L"bn-BD digits still lay out as native Bengali digits");
        VERIFY_IS_LESS_THAN(std::abs(asciiWidthAfter - asciiWidthBefore), 0.5, L"en-US digits keep their width");
    }

} } } } } }
