// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <string>
#include <vector>
#include "MarkupExtensionGrammarErrorTests.h"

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

        // The markup extension attribute starts on line 2, column 5 (see MakeTextBlockMarkup), so the reported
        // location cannot confuse the line with the position.
        const wchar_t c_attributeLocation[] = L"[Line: 2 Position: 5]";

        // Test infrastructure enables EnforceXbfV2Stream for every test (text XAML is converted to an XBFv2
        // stream before loading), while the product default is disabled (text is written directly by the
        // ObjectWriter). Run each scenario on both routes.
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

        // Builds a TextBlock whose only attribute (on the second line, indented by four spaces) has the given value.
        std::wstring MakeTextBlockMarkup(const wchar_t* attributeName, const wchar_t* attributeValue)
        {
            std::wstring markup(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'\n    ");
            markup += attributeName;
            markup += L"='";
            markup += attributeValue;
            markup += L"' />";
            return markup;
        }

        struct LoadOutcome
        {
            Object^ root = nullptr;
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
        };

        LoadOutcome TryLoad(const std::wstring& markup)
        {
            LOG_OUTPUT(L"Loading %s", markup.c_str());
            LoadOutcome outcome;
            try
            {
                outcome.root = XamlReader::Load(ref new String(markup.c_str()));
            }
            catch (Exception^ e)
            {
                outcome.threw = true;
                outcome.hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    outcome.message = e->Message->Data();
                }
            }

            if (outcome.threw)
            {
                LOG_OUTPUT(L"  Load failed: 0x%08X %s", static_cast<unsigned int>(outcome.hr), outcome.message.c_str());
            }
            else
            {
                LOG_OUTPUT(L"  Load succeeded");
            }
            return outcome;
        }

        // Loads markup that must be rejected; verifies the parse HRESULT and the reported location. Returns the message.
        std::wstring VerifyLoadFails(const std::wstring& markup, const wchar_t* expectedLocation)
        {
            auto outcome = TryLoad(markup);
            VERIFY_IS_TRUE(outcome.threw, L"Malformed markup extension syntax must not load.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, outcome.hr);
            VERIFY_IS_TRUE(outcome.message.find(expectedLocation) != std::wstring::npos, expectedLocation);
            return outcome.message;
        }

        TextBlock^ LoadTextBlock(const std::wstring& markup)
        {
            auto outcome = TryLoad(markup);
            VERIFY_IS_FALSE(outcome.threw, L"Well-formed markup must load.");
            auto textBlock = dynamic_cast<TextBlock^>(outcome.root);
            VERIFY_IS_NOT_NULL(textBlock, L"The load must return the TextBlock root.");
            return textBlock;
        }

        Binding^ GetTextBinding(TextBlock^ textBlock)
        {
            auto expression = textBlock->GetBindingExpression(TextBlock::TextProperty);
            VERIFY_IS_NOT_NULL(expression, L"The Text attribute's markup extension must produce a binding expression.");
            auto binding = expression->ParentBinding;
            VERIFY_IS_NOT_NULL(binding);
            return binding;
        }
    }

    bool MarkupExtensionGrammarErrorTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool MarkupExtensionGrammarErrorTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool MarkupExtensionGrammarErrorTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void MarkupExtensionGrammarErrorTests::VerifyMalformedMarkupExtensionArgumentsAreRejected()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Controls: well-formed named arguments and a single positional argument load, so each failure below is
            // caused by the argument grammar alone.
            {
                auto binding = GetTextBinding(LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding Path=Tag, Mode=OneTime}")));
                VERIFY_IS_NOT_NULL(binding->Path);
                VERIFY_ARE_EQUAL(StringReference(L"Tag"), binding->Path->Path);
                VERIFY_ARE_EQUAL(BindingMode::OneTime, binding->Mode, L"The second named argument must be applied.");
            }
            {
                auto binding = GetTextBinding(LoadTextBlock(MakeTextBlockMarkup(L"Text", L"{Binding Tag}")));
                VERIFY_IS_NOT_NULL(binding->Path);
                VERIFY_ARE_EQUAL(StringReference(L"Tag"), binding->Path->Path, L"The positional argument of Binding is its Path.");
                VERIFY_ARE_EQUAL(BindingMode::OneWay, binding->Mode);
            }

            // Each case breaks one grammar rule of the markup extension syntax. The rules with their own user-facing
            // diagnosis are: a missing closing brace, a missing type name, a named argument without a value, a
            // positional argument that is not the first argument, and a comma not followed by an argument. Cases that
            // only reach an internal parser diagnosis have no rule of their own (c_noRule).
            const int c_noRule = -1;
            struct MalformedCase
            {
                const wchar_t* value;
                int rule;
                const wchar_t* mistake;
            };

            const MalformedCase cases[] =
            {
                { L"{Binding Path=Tag", 0, L"no closing brace after a named argument" },
                { L"{Binding", 0, L"no closing brace after the type name" },
                { L"{ }", 1, L"no type name" },
                { L"{", 1, L"no type name and no closing brace" },
                { L"{Binding Path=}", 2, L"named argument without a value" },
                { L"{Binding Path=Tag, Text}", 3, L"positional argument after a named argument" },
                { L"{Binding Tag, Text}", 3, L"second positional argument" },
                { L"{Binding ,Path=Tag}", c_noRule, L"comma where an argument is expected" },
                { L"{Binding =Tag}", c_noRule, L"equal sign where an argument is expected" },
                { L"{Binding Path=Tag,}", 4, L"comma not followed by an argument" },
                { L"{x:Null foo}", c_noRule, L"positional argument on an extension that has no positional parameter" },
            };

            std::vector<std::wstring> messages;
            for (const auto& testCase : cases)
            {
                LOG_OUTPUT(L"Case: %s", testCase.mistake);
                messages.push_back(VerifyLoadFails(MakeTextBlockMarkup(L"Tag", testCase.value), c_attributeLocation));

                // A missing closing brace is diagnosed with the expected symbol.
                if (testCase.rule == 0)
                {
                    VERIFY_IS_TRUE(messages.back().find(L"'}'") != std::wstring::npos, L"The diagnosis must name the expected closing brace.");
                }
            }

            // Every case fails at the same location, so breaking different rules is only distinguishable by the
            // diagnosis. No wording is assumed.
            const size_t caseCount = sizeof(cases) / sizeof(cases[0]);
            for (size_t first = 0; first < caseCount; first++)
            {
                for (size_t second = first + 1; second < caseCount; second++)
                {
                    if (cases[first].rule != c_noRule && cases[second].rule != c_noRule && cases[first].rule != cases[second].rule)
                    {
                        if (messages[first] == messages[second])
                        {
                            LOG_OUTPUT(L"Same diagnosis for '%s' and '%s'", cases[first].value, cases[second].value);
                        }
                        VERIFY_IS_TRUE(messages[first] != messages[second], L"Breaking different grammar rules must not be reported with the same diagnosis.");
                    }
                }
            }
        });
    }

    void MarkupExtensionGrammarErrorTests::VerifyNestedMarkupExtensionAsPositionalBindingPath()
    {
        TestCleanupWrapper cleanup;

        // Text parser route only: on the binary (XBFv2) route a nested markup extension in positional position
        // terminates the process on checked builds (an assert in the binary writer) instead of loading or failing.
        // Restore the binary route here once that is fixed.
        RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, false);

        RunOnUIThread([&]()
        {
            auto nested = TryLoad(MakeTextBlockMarkup(L"Text", L"{Binding {x:Null}}"));
            VERIFY_IS_FALSE(nested.threw, L"A nested markup extension is a valid positional Binding argument.");
            auto reference = TryLoad(MakeTextBlockMarkup(L"Text", L"{Binding}"));
            VERIFY_IS_FALSE(reference.threw);

            auto nestedText = dynamic_cast<TextBlock^>(nested.root);
            auto referenceText = dynamic_cast<TextBlock^>(reference.root);
            VERIFY_IS_NOT_NULL(nestedText);
            VERIFY_IS_NOT_NULL(referenceText);

            auto expression = nestedText->GetBindingExpression(TextBlock::TextProperty);
            VERIFY_IS_NOT_NULL(expression, L"Text must be bound.");
            auto path = expression->ParentBinding->Path;
            const wchar_t* pathText = (path == nullptr || path->Path == nullptr) ? L"" : path->Path->Data();
            LOG_OUTPUT(L"Path of '{Binding {x:Null}}': '%s'", pathText);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(wcslen(pathText)), L"An x:Null positional argument leaves the Binding without a path.");

            for (auto dataContext : { L"first", L"second" })
            {
                nestedText->DataContext = ref new String(dataContext);
                referenceText->DataContext = ref new String(dataContext);
                LOG_OUTPUT(L"DataContext '%s': nested '%s', reference '%s'", dataContext, nestedText->Text->Data(), referenceText->Text->Data());
                VERIFY_ARE_EQUAL(0, String::CompareOrdinal(ref new String(dataContext), nestedText->Text), L"The binding shows the DataContext itself.");
                VERIFY_ARE_EQUAL(0, String::CompareOrdinal(referenceText->Text, nestedText->Text), L"Same result as '{Binding}'.");
            }
        });
    }
} } } } } }
