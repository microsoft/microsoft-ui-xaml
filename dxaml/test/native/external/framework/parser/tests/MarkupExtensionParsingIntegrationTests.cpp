// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <string>
#include <vector>
#include "MarkupExtensionParsingIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    namespace
    {
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        // Test infrastructure enables EnforceXbfV2Stream for every test (text XAML is converted to an XBFv2
        // stream before loading), while the product default is disabled (text is written directly by the
        // ObjectWriter). Markup extensions are scanned before either route, so every contract here must hold
        // on both routes.
        template <typename TBody>
        void RunOnBothParserRoutes(TBody body)
        {
            for (bool enforceXbfV2Stream : { true, false })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
                RunOnUIThread(body);
            }
        }

        // Builds a TextBlock whose single attribute is the given markup extension. Attribute values are
        // single-quoted, so markup extension values use double quotes (or &apos;) for their own quoting.
        std::wstring MakeTextBlockMarkup(const wchar_t* attributeName, const std::wstring& attributeValue)
        {
            std::wstring markup(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' ");
            markup += attributeName;
            markup += L"='";
            markup += attributeValue;
            markup += L"' />";
            return markup;
        }

        TextBlock^ LoadTextBlock(const std::wstring& markup)
        {
            LOG_OUTPUT(L"Loading %s", markup.c_str());
            TextBlock^ textBlock = nullptr;
            try
            {
                textBlock = dynamic_cast<TextBlock^>(XamlReader::Load(ref new String(markup.c_str())));
            }
            catch (Exception^ e)
            {
                LOG_OUTPUT(L"Unexpected load failure 0x%08X: %s", static_cast<unsigned int>(e->HResult), e->Message ? e->Message->Data() : L"");
            }

            VERIFY_IS_NOT_NULL(textBlock, L"Valid markup must load and return the TextBlock root.");
            return textBlock;
        }

        Binding^ GetTextBinding(TextBlock^ textBlock)
        {
            if (textBlock == nullptr)
            {
                return nullptr;
            }

            auto expression = textBlock->GetBindingExpression(TextBlock::TextProperty);
            VERIFY_IS_NOT_NULL(expression, L"The Text attribute's markup extension must produce a binding expression.");
            if (expression == nullptr)
            {
                return nullptr;
            }

            auto binding = expression->ParentBinding;
            VERIFY_IS_NOT_NULL(binding);
            return binding;
        }

        String^ GetBindingPath(Binding^ binding)
        {
            return (binding != nullptr && binding->Path != nullptr) ? binding->Path->Path : nullptr;
        }

        // Loads markup that must be rejected and verifies the parse HRESULT plus every expected fragment of
        // the error message (each fragment is the offending name, quoted as the message quotes it). Returns the message.
        std::wstring VerifyLoadFails(const std::wstring& markup, std::initializer_list<const wchar_t*> expectedFragments)
        {
            LOG_OUTPUT(L"Loading %s (expected to fail)", markup.c_str());
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
            try
            {
                XamlReader::Load(ref new String(markup.c_str()));
            }
            catch (Exception^ e)
            {
                threw = true;
                hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    message = e->Message->Data();
                }
            }

            VERIFY_IS_TRUE(threw, L"Invalid markup extension syntax must not load.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, hr);
            LOG_OUTPUT(L"Error message: %s", message.c_str());
            for (auto fragment : expectedFragments)
            {
                VERIFY_IS_TRUE(message.find(fragment) != std::wstring::npos, fragment);
            }
            return message;
        }

        std::wstring ReplaceAll(std::wstring text, const std::wstring& from, const std::wstring& to)
        {
            if (from.empty())
            {
                return text;
            }

            for (size_t pos = text.find(from); pos != std::wstring::npos; pos = text.find(from, pos + to.size()))
            {
                text.replace(pos, from.size(), to);
            }
            return text;
        }

        void VerifyConverterParameter(const std::wstring& converterParameterMarkup, const wchar_t* expected)
        {
            auto textBlock = LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding ConverterParameter=" + converterParameterMarkup + L"}"));
            auto binding = GetTextBinding(textBlock);
            if (binding == nullptr)
            {
                return;
            }

            auto parameter = dynamic_cast<String^>(binding->ConverterParameter);
            VERIFY_IS_NOT_NULL(parameter, L"A markup extension argument value is passed as a string.");
            if (parameter != nullptr)
            {
                LOG_OUTPUT(L"  ConverterParameter=[%s]", parameter->Data());
                VERIFY_ARE_EQUAL(std::wstring(expected), std::wstring(parameter->Data()));
            }
        }
    }

    bool MarkupExtensionParsingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool MarkupExtensionParsingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool MarkupExtensionParsingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void MarkupExtensionParsingIntegrationTests::VerifyMarkupExtensionTypeNameErrors()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Controls: a real extension and the x:Null directive extension load, so the failures below are
            // caused by the type name alone.
            auto bound = LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding Path=Tag}"));
            VERIFY_ARE_EQUAL(StringReference(L"Tag"), GetBindingPath(GetTextBinding(bound)));

            auto nulled = LoadTextBlock(MakeTextBlockMarkup(L"Tag", L"{x:Null}"));
            if (nulled != nullptr)
            {
                // x:Null stores an explicit null local value (not "unset").
                VERIFY_IS_NULL(nulled->ReadLocalValue(FrameworkElement::TagProperty), L"{x:Null} must set Tag to a local null value.");
            }

            struct TypeNameCase
            {
                const wchar_t* extension;
                const wchar_t* expectedFragment;
            };

            const TypeNameCase cases[] =
            {
                { L"{Binding.Path}", L"'Binding.Path'" },                       // dotted names are not valid type names
                { L"{zz:Foo}", L"'zz'" },                                       // undeclared prefix on the type name
                { L"{NotAMarkupExtensionType}", L"'NotAMarkupExtensionType'" }, // no such type (nor ...Extension)
                { L"{x:NotADirectiveType}", L"'NotADirectiveType'" },           // no such type or directive in the x: namespace
                { L"{Button}", L"'Button'" },                                   // a real type that is not a markup extension
            };

            for (const auto& testCase : cases)
            {
                VerifyLoadFails(MakeTextBlockMarkup(L"Tag", testCase.extension), { testCase.expectedFragment });
            }

            // A malformed type name ({Binding.Path}) and a well-formed name of a missing type
            // ({NotAMarkupExtensionType}) are different diagnoses. Both fail at the same position, so with the
            // offending name replaced by a placeholder the two messages must still differ. No wording is assumed.
            const std::wstring malformedMessage = VerifyLoadFails(MakeTextBlockMarkup(L"Tag", L"{Binding.Path}"), { L"'Binding.Path'" });
            const std::wstring missingMessage = VerifyLoadFails(MakeTextBlockMarkup(L"Tag", L"{NotAMarkupExtensionType}"), { L"'NotAMarkupExtensionType'" });
            const std::wstring malformedName = ReplaceAll(malformedMessage, L"Binding.Path", L"<name>");
            const std::wstring missingType = ReplaceAll(missingMessage, L"NotAMarkupExtensionType", L"<name>");
            LOG_OUTPUT(L"Normalized diagnoses: [%s] vs [%s]", malformedName.c_str(), missingType.c_str());
            VERIFY_IS_TRUE(malformedName != malformedMessage, L"The malformed-name message must contain the offending name.");
            VERIFY_IS_TRUE(missingType != missingMessage, L"The missing-type message must contain the offending name.");
            VERIFY_IS_TRUE(malformedName != missingType, L"A malformed type name must not be reported as a missing type.");

            // The error reports where the failing attribute is: here it starts on the second line, in column 5
            // (line and position differ, so the two values cannot be confused).
            VerifyLoadFails(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\n    Tag='{Binding.Path}' />",
                { L"'Binding.Path'", L"[Line: 2 Position: 5]" });
        });
    }

    void MarkupExtensionParsingIntegrationTests::VerifyMarkupExtensionDottedPropertyNames()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            {
                auto binding = GetTextBinding(LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding Binding.Path=Tag}")));
                VERIFY_ARE_EQUAL(StringReference(L"Tag"), GetBindingPath(binding));
            }

            {
                // Several owner-qualified arguments; OneTime differs from the default mode (OneWay), so the
                // qualified Mode argument must really have been applied.
                auto binding = GetTextBinding(LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding Binding.Mode=OneTime, Binding.Path=Tag}")));
                VERIFY_ARE_EQUAL(StringReference(L"Tag"), GetBindingPath(binding));
                if (binding != nullptr)
                {
                    VERIFY_ARE_EQUAL(BindingMode::OneTime, binding->Mode);
                }
            }

            {
                // A positional argument followed by an owner-qualified named argument.
                auto binding = GetTextBinding(LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding Tag, Binding.ConverterParameter=qualified}")));
                VERIFY_ARE_EQUAL(StringReference(L"Tag"), GetBindingPath(binding));
                if (binding != nullptr)
                {
                    VERIFY_ARE_EQUAL(StringReference(L"qualified"), dynamic_cast<String^>(binding->ConverterParameter));
                }
            }
        });
    }

    void MarkupExtensionParsingIntegrationTests::VerifyMarkupExtensionUnknownPropertyErrors()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // An undeclared prefix on a markup extension property name ({Binding zz:Foo=1}) is deliberately not
        // covered: MeScanner::ResolvePropertyName uses the namespace looked up for that prefix without a null
        // check, so the load crashes instead of failing. Once that is fixed, add the case here expecting
        // 0x802B000A and a message naming 'zz'.
        RunOnBothParserRoutes([&]()
        {
            struct PropertyNameCase
            {
                const wchar_t* extension;
                const wchar_t* propertyFragment;
                const wchar_t* typeFragment;
            };

            const PropertyNameCase cases[] =
            {
                { L"{Binding NotAType.Foo=1}", L"'Foo'", L"'NotAType'" },               // owner type does not exist
                { L"{Binding Grid.NotAProp=1}", L"'NotAProp'", L"'Grid'" },             // owner exists, attachable property does not
                { L"{Binding NotARealProperty=1}", L"'NotARealProperty'", L"'Binding'" }, // not a property of the extension
                { L"{Binding x:NotADirective=1}", L"'NotADirective'", L"'Binding'" },   // x: prefix, but no such directive
            };

            for (const auto& testCase : cases)
            {
                VerifyLoadFails(MakeTextBlockMarkup(L"Text", testCase.extension), { testCase.propertyFragment, testCase.typeFragment });
            }

            // Control for the x: case above: a real XAML directive used as a markup extension argument is
            // resolved in the XAML namespace rather than as a property of the extension type, so it is not an
            // unknown-property error and the extension's own arguments still apply.
            for (auto extension : { L"{Binding Path=Tag, x:Name=n}", L"{Binding Path=Tag, x:Key=k}", L"{Binding Path=Tag, x:Uid=u}" })
            {
                auto binding = GetTextBinding(LoadTextBlock(MakeTextBlockMarkup(L"Text", extension)));
                VERIFY_ARE_EQUAL(StringReference(L"Tag"), GetBindingPath(binding));
            }
        });
    }

    void MarkupExtensionParsingIntegrationTests::VerifyMarkupExtensionValueLexing()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // An escaped comma does not end the value.
            VerifyConverterParameter(L"a\\,b", L"a,b");
            // A quoted value keeps commas, braces and inner spaces literally.
            VerifyConverterParameter(L"\"a, {b}\"", L"a, {b}");
            // A leading {} escape is removed from a value.
            VerifyConverterParameter(L"\"{}hello\"", L"hello");
            // Whitespace around an unquoted value is trimmed; inner whitespace is kept.
            VerifyConverterParameter(L"  a b  ", L"a b");
            // An escaped quote inside a quoted value does not end it.
            VerifyConverterParameter(L"\"a\\\"b\"", L"a\"b");
            // An escaped quote in an unquoted value is a literal character (&apos; is the XML attribute escape).
            VerifyConverterParameter(L"a\\&apos;b", L"a'b");

            {
                // Unquoted values are trimmed before escape characters are removed, so an escaped trailing space
                // does not survive (the value is "abc"); quoting is the way to keep a trailing space.
                auto binding = GetTextBinding(LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding ConverterParameter=abc\\ }")));
                auto parameter = (binding != nullptr) ? dynamic_cast<String^>(binding->ConverterParameter) : nullptr;
                VERIFY_IS_NOT_NULL(parameter);
                if (parameter != nullptr)
                {
                    LOG_OUTPUT(L"  ConverterParameter=[%s]", parameter->Data());
                    VERIFY_ARE_EQUAL(std::wstring(L"abc"), std::wstring(parameter->Data()));
                }
            }
            VerifyConverterParameter(L"\"abc \"", L"abc ");

            // Controls for the failures below: the same extensions without the malformed part load.
            VerifyConverterParameter(L"ab", L"ab");
            VerifyConverterParameter(L"\"abc\"", L"abc");
            VERIFY_IS_NOT_NULL(GetTextBinding(LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding}"))));

            // These messages carry no token from the markup, so only the XAML parse failure is asserted.
            // A quote that is not the first character of a value.
            VerifyLoadFails(MakeTextBlockMarkup(L"Text", L"{Binding ConverterParameter=a\"b}"), {});
            // The same misplaced quote is rejected even when a closing quote follows it.
            VerifyLoadFails(MakeTextBlockMarkup(L"Text", L"{Binding ConverterParameter=a\"b\"}"), {});
            // A quoted value that is never closed (it swallows the closing brace).
            VerifyLoadFails(MakeTextBlockMarkup(L"Text", L"{Binding ConverterParameter=\"abc}"), {});
            // Trailing whitespace after the closing brace.
            VerifyLoadFails(MakeTextBlockMarkup(L"Text", L"{Binding} "), {});
            // Trailing text after the closing brace.
            VerifyLoadFails(MakeTextBlockMarkup(L"Text", L"{Binding}x"), {});
        });
    }

} } } } } }
