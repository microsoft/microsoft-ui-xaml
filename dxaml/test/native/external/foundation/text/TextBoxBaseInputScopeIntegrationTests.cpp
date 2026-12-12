// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <MUX-ETWEvents.h>
#include <InputScope.h>
#include "TextBoxBaseInputScopeIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include "ETWWaiterProxy.h"

#include <functional>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        namespace mux = ::Microsoft::UI::Xaml;
        namespace muxc = ::Microsoft::UI::Xaml::Controls;
        namespace muxi = ::Microsoft::UI::Xaml::Input;

        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        struct ScopeMapping
        {
            muxi::InputScopeNameValue nameValue;
            const wchar_t* name;
            int expectedInputScope; // Win32 IS_* value (InputScope.h) that RichEdit must receive
        };

        const ScopeMapping c_mappings[] =
        {
            { muxi::InputScopeNameValue::Default, L"Default", IS_DEFAULT },
            { muxi::InputScopeNameValue::Url, L"Url", IS_URL },
            { muxi::InputScopeNameValue::EmailSmtpAddress, L"EmailSmtpAddress", IS_EMAIL_SMTPEMAILADDRESS },
            { muxi::InputScopeNameValue::PersonalFullName, L"PersonalFullName", IS_PERSONALNAME_FULLNAME },
            { muxi::InputScopeNameValue::CurrencyAmountAndSymbol, L"CurrencyAmountAndSymbol", IS_CURRENCY_AMOUNTANDSYMBOL },
            { muxi::InputScopeNameValue::CurrencyAmount, L"CurrencyAmount", IS_CURRENCY_AMOUNT },
            { muxi::InputScopeNameValue::DateMonthNumber, L"DateMonthNumber", IS_DATE_MONTH },
            { muxi::InputScopeNameValue::DateDayNumber, L"DateDayNumber", IS_DATE_DAY },
            { muxi::InputScopeNameValue::DateYear, L"DateYear", IS_DATE_YEAR },
            { muxi::InputScopeNameValue::Digits, L"Digits", IS_DIGITS },
            { muxi::InputScopeNameValue::Number, L"Number", IS_NUMBER },
            { muxi::InputScopeNameValue::Password, L"Password", IS_PASSWORD },
            { muxi::InputScopeNameValue::TelephoneNumber, L"TelephoneNumber", IS_TELEPHONE_FULLTELEPHONENUMBER },
            { muxi::InputScopeNameValue::TelephoneCountryCode, L"TelephoneCountryCode", IS_TELEPHONE_COUNTRYCODE },
            { muxi::InputScopeNameValue::TelephoneAreaCode, L"TelephoneAreaCode", IS_TELEPHONE_AREACODE },
            { muxi::InputScopeNameValue::TelephoneLocalNumber, L"TelephoneLocalNumber", IS_TELEPHONE_LOCALNUMBER },
            { muxi::InputScopeNameValue::TimeHour, L"TimeHour", IS_TIME_HOUR },
            { muxi::InputScopeNameValue::TimeMinutesOrSeconds, L"TimeMinutesOrSeconds", IS_TIME_MINORSEC },
            { muxi::InputScopeNameValue::NumberFullWidth, L"NumberFullWidth", IS_NUMBER_FULLWIDTH },
            { muxi::InputScopeNameValue::AlphanumericHalfWidth, L"AlphanumericHalfWidth", IS_ALPHANUMERIC_HALFWIDTH },
            { muxi::InputScopeNameValue::AlphanumericFullWidth, L"AlphanumericFullWidth", IS_ALPHANUMERIC_FULLWIDTH },
            { muxi::InputScopeNameValue::Hiragana, L"Hiragana", IS_HIRAGANA },
            { muxi::InputScopeNameValue::KatakanaHalfWidth, L"KatakanaHalfWidth", IS_KATAKANA_HALFWIDTH },
            { muxi::InputScopeNameValue::KatakanaFullWidth, L"KatakanaFullWidth", IS_KATAKANA_FULLWIDTH },
            { muxi::InputScopeNameValue::Hanja, L"Hanja", IS_HANJA },
            { muxi::InputScopeNameValue::HangulHalfWidth, L"HangulHalfWidth", IS_HANGUL_HALFWIDTH },
            { muxi::InputScopeNameValue::HangulFullWidth, L"HangulFullWidth", IS_HANGUL_FULLWIDTH },
            { muxi::InputScopeNameValue::Search, L"Search", IS_SEARCH },
            { muxi::InputScopeNameValue::Formula, L"Formula", IS_FORMULA },
            { muxi::InputScopeNameValue::SearchIncremental, L"SearchIncremental", IS_SEARCH_INCREMENTAL },
            { muxi::InputScopeNameValue::ChineseHalfWidth, L"ChineseHalfWidth", IS_CHINESE_HALFWIDTH },
            { muxi::InputScopeNameValue::ChineseFullWidth, L"ChineseFullWidth", IS_CHINESE_FULLWIDTH },
            { muxi::InputScopeNameValue::NativeScript, L"NativeScript", IS_NATIVE_SCRIPT },
            { muxi::InputScopeNameValue::Text, L"Text", IS_TEXT },
            { muxi::InputScopeNameValue::Chat, L"Chat", IS_CHAT },
            { muxi::InputScopeNameValue::NameOrPhoneNumber, L"NameOrPhoneNumber", IS_NAME_OR_PHONENUMBER },
            { muxi::InputScopeNameValue::EmailNameOrAddress, L"EmailNameOrAddress", IS_EMAILNAME_OR_ADDRESS },
            { muxi::InputScopeNameValue::Maps, L"Maps", IS_MAPS },
            { muxi::InputScopeNameValue::NumericPassword, L"NumericPassword", IS_NUMERIC_PASSWORD },
            { muxi::InputScopeNameValue::NumericPin, L"NumericPin", IS_NUMERIC_PIN },
            { muxi::InputScopeNameValue::AlphanumericPin, L"AlphanumericPin", IS_ALPHANUMERIC_PIN },
            { muxi::InputScopeNameValue::FormulaNumber, L"FormulaNumber", IS_FORMULA_NUMBER },
            { muxi::InputScopeNameValue::ChatWithoutEmoji, L"ChatWithoutEmoji", IS_CHAT_WITHOUT_EMOJI },
        };

        Platform::String^ WrapInPanel(const wchar_t* body)
        {
            return ref new Platform::String((std::wstring(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' Width='300'>") + body + L"</StackPanel>").c_str());
        }

        mux::FrameworkElement^ Parse(const wchar_t* body)
        {
            mux::FrameworkElement^ root = nullptr;
            RunOnUIThread([&]()
            {
                root = dynamic_cast<mux::FrameworkElement^>(mux::Markup::XamlReader::Load(WrapInPanel(body)));
            });
            VERIFY_IS_NOT_NULL(root);
            return root;
        }

        void Show(mux::FrameworkElement^ root)
        {
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        template <typename T>
        T^ Find(mux::FrameworkElement^ root, const wchar_t* name)
        {
            T^ element = nullptr;
            RunOnUIThread([&]()
            {
                element = dynamic_cast<T^>(root->FindName(ref new Platform::String(name)));
            });
            VERIFY_IS_NOT_NULL(element, name);
            return element;
        }

        muxi::InputScope^ MakeScope(muxi::InputScopeNameValue nameValue)
        {
            auto scope = ref new muxi::InputScope();
            scope->Names->Append(ref new muxi::InputScopeName(nameValue));
            return scope;
        }

        Platform::String^ InputScopeFilter(int inputScope)
        {
            wchar_t filter[32];
            VERIFY_SUCCEEDED(StringCchPrintfW(filter, ARRAYSIZE(filter), L"@InputScopeValue=%d", inputScope));
            return ref new Platform::String(filter);
        }

        // Assigns a one-name InputScope on the UI thread and returns the HRESULT of the assignment.
        HRESULT AssignScope(muxc::TextBox^ textBox, muxi::InputScopeNameValue nameValue)
        {
            HRESULT hr = E_PENDING;
            RunOnUIThread([&]()
            {
                try
                {
                    textBox->InputScope = MakeScope(nameValue);
                    hr = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
            });
            return hr;
        }

        // Assigns a one-name InputScope and returns whether a SendInputScopeToRichEditInfo event carried exactly expectedInputScope.
        // The waiter's ETW session starts asynchronously, so an event raised right after Start can be dropped. Every new
        // InputScope object re-sends the scope to RichEdit, so a UI-thread timer re-assigns a fresh scope with the same
        // name every 50 ms until the waiter matches; an event with any other IS_* value never satisfies the filter.
        bool IsScopeForwarded(muxc::TextBox^ textBox, muxi::InputScopeNameValue nameValue, int expectedInputScope)
        {
            ETWWaiterProxy waiter(WINDOWS_UI_XAML_ETW_PROVIDER, SendInputScopeToRichEditInfo_value, InputScopeFilter(expectedInputScope));
            const HRESULT assigned = AssignScope(textBox, nameValue);
            if (assigned != S_OK)
            {
                LOG_OUTPUT(L"Assigning the InputScope failed: 0x%08x", assigned);
                return false;
            }

            auto failedAssignments = std::make_shared<std::atomic<int>>(0);
            mux::DispatcherTimer^ timer = nullptr;
            RunOnUIThread([&]()
            {
                timer = ref new mux::DispatcherTimer();
                ::Windows::Foundation::TimeSpan interval;
                interval.Duration = 50 * 10000; // 50 ms in 100 ns units
                timer->Interval = interval;
                timer->Tick += ref new ::Windows::Foundation::EventHandler<Platform::Object^>(
                    [textBox, nameValue, failedAssignments](Platform::Object^, Platform::Object^)
                    {
                        try
                        {
                            textBox->InputScope = MakeScope(nameValue);
                        }
                        catch (Platform::Exception^)
                        {
                            ++*failedAssignments;
                        }
                    });
                timer->Start();
            });
            if (!timer)
            {
                return false;
            }
            auto stopTimer = wil::scope_exit([&]()
            {
                RunOnUIThread([&]()
                {
                    try { timer->Stop(); } catch (Platform::Exception^) {}
                });
            });

            bool matched = false;
            try
            {
                waiter.WaitFor(10000);
                matched = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"No matching SendInputScopeToRichEditInfo event: 0x%08x", e->HResult);
            }
            stopTimer.reset();
            if (failedAssignments->load() != 0)
            {
                LOG_OUTPUT(L"%d re-assignments of the same InputScope name failed.", failedAssignments->load());
                return false;
            }
            return matched;
        }

        HRESULT LoadHResult(const wchar_t* body)
        {
            HRESULT hr = E_PENDING;
            RunOnUIThread([&]()
            {
                try
                {
                    mux::Markup::XamlReader::Load(WrapInPanel(body));
                    hr = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
            });
            return hr;
        }

        struct SetResult
        {
            HRESULT hr = E_PENDING;
            std::wstring message;
        };

        // Runs a property assignment on the UI thread; returns S_OK or the HRESULT and message of the exception it threw.
        SetResult TrySet(const std::function<void()>& assign)
        {
            SetResult result;
            RunOnUIThread([&]()
            {
                try
                {
                    assign();
                    result.hr = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    result.hr = e->HResult;
                    result.message = e->Message ? e->Message->Data() : L"";
                }
            });
            return result;
        }
    }

    bool TextBoxBaseInputScopeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBoxBaseInputScopeIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBoxBaseInputScopeIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBoxBaseInputScopeIntegrationTests::VerifyEveryInputScopeNameValueIsForwardedToRichEdit()
    {
        TestCleanupWrapper cleanup;
        auto root = Parse(L"<TextBox x:Name='textBox' Width='200'/>");
        Show(root);
        auto textBox = Find<muxc::TextBox>(root, L"textBox");

        const auto start = GetTickCount64();
        for (const auto& mapping : c_mappings)
        {
            LOG_OUTPUT(L"InputScopeNameValue::%s must reach RichEdit as IS_* value %d.", mapping.name, mapping.expectedInputScope);
            VERIFY_IS_TRUE(IsScopeForwarded(textBox, mapping.nameValue, mapping.expectedInputScope), mapping.name);
        }
        LOG_OUTPUT(L"%u mappings verified in %llu ms.", static_cast<unsigned>(ARRAYSIZE(c_mappings)), GetTickCount64() - start);
    }

    void TextBoxBaseInputScopeIntegrationTests::VerifyPersonalFullNameScopeDisablesDefaultSpellCheck()
    {
        TestCleanupWrapper cleanup;
        auto root = Parse(
            L"<TextBox x:Name='tbName' InputScope='PersonalFullName'/>"
            L"<TextBox x:Name='tbNameExplicit' InputScope='PersonalFullName' IsSpellCheckEnabled='True'/>"
            L"<TextBox x:Name='tbPlain'/>"
            L"<RichEditBox x:Name='rebName' InputScope='PersonalFullName'/>"
            L"<RichEditBox x:Name='rebNameExplicit' InputScope='PersonalFullName' IsSpellCheckEnabled='True'/>"
            L"<RichEditBox x:Name='rebPlain'/>"
            L"<RichEditBox x:Name='rebUrlFirst'><RichEditBox.InputScope><InputScope><InputScope.Names>"
            L"<InputScopeName NameValue='Url'/><InputScopeName NameValue='PersonalFullName'/>"
            L"</InputScope.Names></InputScope></RichEditBox.InputScope></RichEditBox>");
        auto tbName = Find<muxc::TextBox>(root, L"tbName");
        auto tbNameExplicit = Find<muxc::TextBox>(root, L"tbNameExplicit");
        auto tbPlain = Find<muxc::TextBox>(root, L"tbPlain");
        auto rebName = Find<muxc::RichEditBox>(root, L"rebName");
        auto rebNameExplicit = Find<muxc::RichEditBox>(root, L"rebNameExplicit");
        auto rebPlain = Find<muxc::RichEditBox>(root, L"rebPlain");
        auto rebUrlFirst = Find<muxc::RichEditBox>(root, L"rebUrlFirst");

        bool tbNameBefore = false;
        bool rebNameBefore = false;
        RunOnUIThread([&]()
        {
            tbNameBefore = tbName->IsSpellCheckEnabled;
            rebNameBefore = rebName->IsSpellCheckEnabled;
        });
        VERIFY_IS_TRUE(tbNameBefore, L"Before its template is applied a PersonalFullName TextBox still reports the default (true).");
        VERIFY_IS_TRUE(rebNameBefore, L"Before its template is applied a PersonalFullName RichEditBox still reports the default (true).");

        Show(root);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(tbName->IsSpellCheckEnabled, L"A defaulted TextBox with a PersonalFullName scope turns spell checking off.");
            VERIFY_IS_TRUE(tbNameExplicit->IsSpellCheckEnabled, L"An explicit IsSpellCheckEnabled wins over the PersonalFullName default.");
            VERIFY_IS_TRUE(tbPlain->IsSpellCheckEnabled);
            VERIFY_IS_FALSE(rebName->IsSpellCheckEnabled, L"A defaulted RichEditBox with a PersonalFullName scope turns spell checking off.");
            VERIFY_IS_TRUE(rebNameExplicit->IsSpellCheckEnabled);
            VERIFY_IS_TRUE(rebPlain->IsSpellCheckEnabled);
            VERIFY_IS_TRUE(rebUrlFirst->IsSpellCheckEnabled, L"Only the first InputScopeName decides; a later PersonalFullName does not.");

            tbName->IsSpellCheckEnabled = true;
            rebName->IsSpellCheckEnabled = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(tbName->IsSpellCheckEnabled, L"After an explicit set the PersonalFullName default no longer applies.");
            VERIFY_IS_TRUE(rebName->IsSpellCheckEnabled);
        });
    }

    void TextBoxBaseInputScopeIntegrationTests::VerifyInvalidMaxLengthAndWrapWholeWordsAreRejected()
    {
        TestCleanupWrapper cleanup;
        auto root = Parse(
            L"<TextBox x:Name='textBox' MaxLength='5' TextWrapping='Wrap'/>"
            L"<RichEditBox x:Name='richEditBox' MaxLength='7' TextWrapping='Wrap'/>");
        Show(root);
        auto textBox = Find<muxc::TextBox>(root, L"textBox");
        auto richEditBox = Find<muxc::RichEditBox>(root, L"richEditBox");

        DisableErrorReportingScopeGuard disableErrors;
        const SetResult textBoxNegative = TrySet([&]() { textBox->MaxLength = -1; });
        const SetResult textBoxWholeWords = TrySet([&]() { textBox->TextWrapping = mux::TextWrapping::WrapWholeWords; });
        const SetResult richEditNegative = TrySet([&]() { richEditBox->MaxLength = -1; });
        LOG_OUTPUT(L"MaxLength -1 error messages: TextBox '%s', RichEditBox '%s'", textBoxNegative.message.c_str(), richEditNegative.message.c_str());
        VERIFY_ARE_EQUAL(E_INVALIDARG, textBoxNegative.hr);
        VERIFY_ARE_EQUAL(E_INVALIDARG, textBoxWholeWords.hr);
        VERIFY_ARE_EQUAL(E_INVALIDARG, richEditNegative.hr);
        // Both controls originate the same SetValue error for the rejected value, so the app sees the same message.
        VERIFY_IS_FALSE(textBoxNegative.message.empty());
        VERIFY_ARE_EQUAL(textBoxNegative.message, richEditNegative.message);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(5, textBox->MaxLength);
            VERIFY_ARE_EQUAL(mux::TextWrapping::Wrap, textBox->TextWrapping);
            VERIFY_ARE_EQUAL(7, richEditBox->MaxLength);
        });

        VERIFY_ARE_EQUAL(S_OK, TrySet([&]() { textBox->MaxLength = 0; }).hr, L"Zero is a valid MaxLength (no limit).");
        VERIFY_ARE_EQUAL(S_OK, TrySet([&]() { textBox->TextWrapping = mux::TextWrapping::NoWrap; }).hr);
        VERIFY_ARE_EQUAL(S_OK, TrySet([&]() { richEditBox->MaxLength = 0; }).hr, L"Zero is a valid RichEditBox MaxLength.");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, textBox->MaxLength);
            VERIFY_ARE_EQUAL(mux::TextWrapping::NoWrap, textBox->TextWrapping);
            VERIFY_ARE_EQUAL(0, richEditBox->MaxLength);
        });
    }

    void TextBoxBaseInputScopeIntegrationTests::VerifyOutOfRangeEnumValuesAreRejected()
    {
        TestCleanupWrapper cleanup;
        auto root = Parse(L"<TextBox x:Name='textBox' InputScope='Url' CharacterCasing='Lower'/>");
        Show(root);
        auto textBox = Find<muxc::TextBox>(root, L"textBox");

        {
            DisableErrorReportingScopeGuard disableErrors;
            // 2 is between Url (1) and EmailSmtpAddress (5) and names no InputScopeNameValue.
            const HRESULT scopeHr = TrySet([&]() { textBox->InputScope = MakeScope(static_cast<muxi::InputScopeNameValue>(2)); }).hr;
            const HRESULT casingHr = TrySet([&]() { textBox->CharacterCasing = static_cast<muxc::CharacterCasing>(7); }).hr;
            VERIFY_ARE_EQUAL(E_FAIL, scopeHr, L"An undefined InputScope name value fails with E_FAIL.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, casingHr, L"An undefined CharacterCasing fails with E_INVALIDARG.");
        }

        VERIFY_IS_TRUE(IsScopeForwarded(textBox, muxi::InputScopeNameValue::EmailSmtpAddress, IS_EMAIL_SMTPEMAILADDRESS),
            L"A valid InputScope is still forwarded to RichEdit after the rejected assignments.");
        RunOnUIThread([&]()
        {
            textBox->CharacterCasing = muxc::CharacterCasing::Upper;
            VERIFY_ARE_EQUAL(muxc::CharacterCasing::Upper, textBox->CharacterCasing);
        });
    }

    void TextBoxBaseInputScopeIntegrationTests::VerifyBoxedResourceValuesAreValidated()
    {
        TestCleanupWrapper cleanup;
        // The test infrastructure loads text XAML through an XBFv2 stream by default; cover the direct ObjectWriter route too.
        for (bool enforceXbfV2Stream : { true, false })
        {
            RuntimeEnabledFeatureOverride xbfRoute(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%d", enforceXbfV2Stream ? 1 : 0);

            auto root = Parse(
                L"<StackPanel.Resources>"
                L"<x:Int32 x:Key='five'>5</x:Int32><x:Int32 x:Key='negative'>-1</x:Int32>"
                L"<TextWrapping x:Key='wrap'>Wrap</TextWrapping><TextWrapping x:Key='wholeWords'>WrapWholeWords</TextWrapping>"
                L"</StackPanel.Resources>"
                L"<TextBox x:Name='textBox' MaxLength='{StaticResource five}' TextWrapping='{StaticResource wrap}'/>"
                L"<RichEditBox x:Name='richEditBox' MaxLength='{StaticResource five}'/>"
                L"<Button x:Name='button' TabIndex='{StaticResource negative}'/>"
                L"<TextBlock x:Name='textBlock' TextWrapping='{StaticResource wholeWords}'/>");
            auto textBox = Find<muxc::TextBox>(root, L"textBox");
            auto richEditBox = Find<muxc::RichEditBox>(root, L"richEditBox");
            auto button = Find<muxc::Button>(root, L"button");
            auto textBlock = Find<muxc::TextBlock>(root, L"textBlock");
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(5, textBox->MaxLength);
                VERIFY_ARE_EQUAL(mux::TextWrapping::Wrap, textBox->TextWrapping);
                VERIFY_ARE_EQUAL(5, richEditBox->MaxLength);
                // The same resources load where the value is legal, so a rejection below comes from the text controls.
                VERIFY_ARE_EQUAL(-1, button->TabIndex);
                VERIFY_ARE_EQUAL(mux::TextWrapping::WrapWholeWords, textBlock->TextWrapping);
            });

            DisableErrorReportingScopeGuard disableErrors;
            VERIFY_ARE_EQUAL(c_xamlParseFailed, LoadHResult(
                L"<StackPanel.Resources><x:Int32 x:Key='negative'>-1</x:Int32></StackPanel.Resources>"
                L"<TextBox MaxLength='{StaticResource negative}'/>"), L"A negative boxed MaxLength is rejected by TextBox.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, LoadHResult(
                L"<StackPanel.Resources><x:Int32 x:Key='negative'>-1</x:Int32></StackPanel.Resources>"
                L"<RichEditBox MaxLength='{StaticResource negative}'/>"), L"A negative boxed MaxLength is rejected by RichEditBox.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, LoadHResult(
                L"<StackPanel.Resources><TextWrapping x:Key='wholeWords'>WrapWholeWords</TextWrapping></StackPanel.Resources>"
                L"<TextBox TextWrapping='{StaticResource wholeWords}'/>"), L"A boxed WrapWholeWords is rejected by TextBox.");
        }
    }

} } } } } }
