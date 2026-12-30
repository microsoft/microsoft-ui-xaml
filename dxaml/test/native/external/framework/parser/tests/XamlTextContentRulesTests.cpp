// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <string>
#include <vector>
#include "XamlTextContentRulesTests.h"

using namespace Platform;
using namespace ::Windows::Foundation::Collections;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    namespace
    {
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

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
            VERIFY_IS_TRUE(outcome.threw, L"Invalid markup must not load.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, outcome.hr);
            VERIFY_IS_TRUE(outcome.message.find(expectedLocation) != std::wstring::npos, expectedLocation);
            return outcome.message;
        }

        template <typename T>
        T^ LoadAs(const std::wstring& markup)
        {
            auto outcome = TryLoad(markup);
            VERIFY_IS_FALSE(outcome.threw, L"Valid markup must load.");
            auto root = dynamic_cast<T^>(outcome.root);
            VERIFY_IS_NOT_NULL(root, L"The load must return a root of the expected type.");
            return root;
        }

        std::wstring ToStdString(String^ value)
        {
            return (value == nullptr) ? std::wstring() : std::wstring(value->Data(), value->Length());
        }

        void VerifyText(const wchar_t* expected, String^ actual, const wchar_t* what)
        {
            const std::wstring actualText = ToStdString(actual);
            LOG_OUTPUT(L"  %s: [%s] (length %u)", what, actualText.c_str(), static_cast<unsigned int>(actualText.size()));
            VERIFY_IS_TRUE(actualText == expected, what);
        }
    }

    bool XamlTextContentRulesTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlTextContentRulesTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlTextContentRulesTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlTextContentRulesTests::VerifyXmlNamespaceSpecialNames()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Control: xml:lang is the language directive.
            auto textBlock = LoadAs<TextBlock>(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xml:lang='fr-FR' />");
            VERIFY_ARE_EQUAL(StringReference(L"fr-FR"), textBlock->Language);

            // A prefix bound to the xml namespace with a (true) condition: directives may not be conditionally declared.
            // The attribute starts on line 2, column 5.
            VerifyLoadFails(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:cx='http://www.w3.org/XML/1998/namespace?IsApiContractPresent(Microsoft.UI.Xaml.WinUIContract,8)'\n"
                L"    cx:lang='fr-FR' />",
                L"[Line: 2 Position: 5]");

            // The xml namespace only defines the lang, space and base attributes and no types. An unknown xml:
            // attribute is a parse failure at the attribute (line 2, column 5).
            VerifyLoadFails(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\n    xml:foo='x' />",
                L"[Line: 2 Position: 5]");

            // The xml namespace has no types: an xml:-prefixed object element fails at the element's name (line 2,
            // column 4) and an attached property whose owner is an xml:-prefixed type fails at the attribute (line 2,
            // column 5); both diagnoses name the type that was not found.
            const std::wstring elementMessage = VerifyLoadFails(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>\n  <xml:Foo /></Grid>",
                L"[Line: 2 Position: 4]");
            VERIFY_IS_TRUE(elementMessage.find(L"'Foo'") != std::wstring::npos, L"The diagnosis must name the unknown type Foo.");
            const std::wstring attachedMessage = VerifyLoadFails(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\n    xml:Foo.Bar='x' />",
                L"[Line: 2 Position: 5]");
            VERIFY_IS_TRUE(attachedMessage.find(L"'Foo'") != std::wstring::npos, L"The diagnosis must name the unknown owner type Foo.");

            // A markup extension type in the xml namespace does not exist, so the value cannot be parsed.
            auto outcome = TryLoad(L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\n    Tag='{xml:Foo}' />");
            VERIFY_IS_TRUE(outcome.threw, L"An xml:-prefixed markup extension type must not load.");
            VERIFY_IS_NULL(outcome.root);
            VERIFY_ARE_EQUAL(c_xamlParseFailed, outcome.hr);
        });
    }

    void XamlTextContentRulesTests::VerifyXmlSpacePreserveKeepsWhitespaceOnlyContent()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            // Whitespace that is the whole content of a property element.
            {
                auto preserved = LoadAs<TextBlock>(
                    L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xml:space='preserve'>"
                    L"<TextBlock.Text>   </TextBlock.Text></TextBlock>");
                VerifyText(L"   ", preserved->Text, L"Preserved property element text");

                auto discarded = LoadAs<TextBlock>(
                    L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"<TextBlock.Text>   </TextBlock.Text></TextBlock>");
                VerifyText(L"", discarded->Text, L"Property element text without xml:space");
            }

            // Whitespace that is the whole content of an element whose content property is a string (Run.Text).
            {
                auto preserved = LoadAs<TextBlock>(
                    L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"<Run xml:space='preserve'>   </Run></TextBlock>");
                VERIFY_ARE_EQUAL(1u, preserved->Inlines->Size);
                auto preservedRun = dynamic_cast<::Microsoft::UI::Xaml::Documents::Run^>(preserved->Inlines->GetAt(0));
                VERIFY_IS_NOT_NULL(preservedRun);
                VerifyText(L"   ", preservedRun->Text, L"Preserved Run text");

                auto discarded = LoadAs<TextBlock>(
                    L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"<Run>   </Run></TextBlock>");
                VERIFY_ARE_EQUAL(1u, discarded->Inlines->Size);
                auto discardedRun = dynamic_cast<::Microsoft::UI::Xaml::Documents::Run^>(discarded->Inlines->GetAt(0));
                VERIFY_IS_NOT_NULL(discardedRun);
                VerifyText(L"", discardedRun->Text, L"Run text without xml:space");
            }

            // Whitespace that is the whole content of an element whose content property is an inline collection.
            {
                auto preserved = LoadAs<TextBlock>(
                    L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xml:space='preserve'>   </TextBlock>");
                VERIFY_ARE_EQUAL(1u, preserved->Inlines->Size);
                VerifyText(L"   ", preserved->Text, L"Preserved TextBlock content");

                auto discarded = LoadAs<TextBlock>(
                    L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>   </TextBlock>");
                VERIFY_ARE_EQUAL(0u, discarded->Inlines->Size);
                VerifyText(L"", discarded->Text, L"TextBlock content without xml:space");
            }

            // Whitespace that is the whole content of a text-convertible object element (x:String).
            {
                auto preserved = LoadAs<Border>(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' xml:space='preserve'>"
                    L"<Border.Tag><x:String>   </x:String></Border.Tag></Border>");
                VERIFY_IS_NOT_NULL(preserved->Tag, L"The x:String must be created.");
                VerifyText(L"   ", safe_cast<String^>(preserved->Tag), L"Preserved x:String");

                auto discarded = LoadAs<Border>(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<Border.Tag><x:String>   </x:String></Border.Tag></Border>");
                // An empty WinRT string is represented as null, so the discarded content reads back as a null or empty Tag.
                auto discardedText = dynamic_cast<String^>(discarded->Tag);
                LOG_OUTPUT(L"x:String without xml:space: [%s]", discardedText == nullptr ? L"<null>" : discardedText->Data());
                VERIFY_IS_TRUE(discarded->Tag == nullptr || (discardedText != nullptr && discardedText->IsEmpty()), L"Without xml:space the whitespace-only x:String content is discarded.");
            }

            // Preserved whitespace that cannot be content (the content property is a UIElement) is still ignored.
            {
                auto border = LoadAs<Border>(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xml:space='preserve'>   </Border>");
                VERIFY_IS_NULL(border->Child);
            }

            // Preserved whitespace after the value of a property element is ignored; the value stays.
            {
                auto border = LoadAs<Border>(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xml:space='preserve'>"
                    L"<Border.Child><Button/>   </Border.Child></Border>");
                VERIFY_IS_NOT_NULL(dynamic_cast<Button^>(border->Child), L"The Button must remain the Child.");
            }
        });
    }

    void XamlTextContentRulesTests::VerifyWhitespaceAndTextInCollectionContent()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // A property element in a namespace whose condition is false is ignored with all its content, including
            // the whitespace around its child element.
            {
                auto panel = LoadAs<StackPanel>(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" xmlns:bogus='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(83589481-75C4-465C-AB94-3182F13778BF,1)'>"
                    L"<TextBlock Text='kept'><bogus:TextBlock.FutureProperty>  <Border/>  </bogus:TextBlock.FutureProperty></TextBlock>"
                    L"</StackPanel>");
                VERIFY_ARE_EQUAL(1u, panel->Children->Size);
                auto textBlock = dynamic_cast<TextBlock^>(panel->Children->GetAt(0));
                VERIFY_IS_NOT_NULL(textBlock);
                VerifyText(L"kept", textBlock->Text, L"TextBlock text");
                VERIFY_ARE_EQUAL(1u, textBlock->Inlines->Size, L"Ignored property element content must not become inlines.");
            }

            // Control: an ignored conditional attribute on a collection element does not prevent real items.
            {
                auto border = LoadAs<Border>(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                    L" xmlns:bogus='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(83589481-75C4-465C-AB94-3182F13778BF,1)'>"
                    L"<Border.Tag><GradientStopCollection bogus:Foo='1'><GradientStop Offset='0.5'/></GradientStopCollection></Border.Tag></Border>");
                auto stops = dynamic_cast<IVector<GradientStop^>^>(border->Tag);
                VERIFY_IS_NOT_NULL(stops, L"Tag must be the GradientStopCollection.");
                VERIFY_ARE_EQUAL(1u, stops->Size);
                VERIFY_ARE_EQUAL(0.5, stops->GetAt(0)->Offset);
            }

            // InlineCollection is whitespace-significant: whitespace between its inline elements is kept as a Run.
            {
                auto border = LoadAs<Border>(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"<Border.Tag><InlineCollection> <Run Text='a'/> <Run Text='b'/></InlineCollection></Border.Tag></Border>");
                auto inlines = dynamic_cast<IVector<::Microsoft::UI::Xaml::Documents::Inline^>^>(border->Tag);
                VERIFY_IS_NOT_NULL(inlines, L"Tag must be the InlineCollection.");

                std::vector<std::wstring> texts;
                for (unsigned int i = 0; i < inlines->Size; i++)
                {
                    auto run = dynamic_cast<::Microsoft::UI::Xaml::Documents::Run^>(inlines->GetAt(i));
                    VERIFY_IS_NOT_NULL(run, L"Every inline of the collection must be a Run.");
                    texts.push_back(ToStdString(run->Text));
                    LOG_OUTPUT(L"  inline %u: [%s]", i, texts.back().c_str());
                }

                // The whitespace before the first Run is trimmed; the whitespace between the runs is kept.
                VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(texts.size()));
                VERIFY_IS_TRUE(texts[0] == L"a");
                VERIFY_IS_TRUE(texts[1] == L" ", L"The whitespace between the runs must be kept as a single-space Run.");
                VERIFY_IS_TRUE(texts[2] == L"b");
            }

            // Loose text is not a valid item of a dictionary or of a GradientStopCollection, also when the element
            // already has an (ignored) attribute.
            VerifyLoadFails(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:bogus='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(83589481-75C4-465C-AB94-3182F13778BF,1)'"
                L" bogus:Foo='1'>text</ResourceDictionary>",
                L"[Line: 1 Position: ");
            VerifyLoadFails(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:bogus='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(83589481-75C4-465C-AB94-3182F13778BF,1)'>"
                L"<Border.Tag><GradientStopCollection bogus:Foo='1'>text</GradientStopCollection></Border.Tag></Border>",
                L"[Line: 1 Position: 258]"); // The loose text inside the GradientStopCollection.
        });
    }

    void XamlTextContentRulesTests::VerifyInvalidElementContentIsRejected()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Controls: valid element content and a valid property element value.
            {
                auto border = LoadAs<Border>(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>\n  <Rectangle/></Border>");
                VERIFY_IS_NOT_NULL(dynamic_cast<::Microsoft::UI::Xaml::Shapes::Rectangle^>(border->Child), L"Border.Child must be the Rectangle.");

                auto grid = LoadAs<Grid>(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Grid.Tag>\n  <Border/></Grid.Tag></Grid>");
                VERIFY_IS_NOT_NULL(dynamic_cast<Border^>(grid->Tag), L"Grid.Tag must be the Border.");
            }

            // Rectangle has no content property, so it cannot take element content. The offending element's name
            // starts on line 2, column 4.
            auto contentMessage = VerifyLoadFails(
                L"<Rectangle xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>\n  <Border/></Rectangle>",
                L"[Line: 2 Position: 4]");
            // The diagnosis names both the type that has no content property and the rejected content type.
            VERIFY_IS_TRUE(contentMessage.find(L"Rectangle") != std::wstring::npos, L"The diagnosis must name the parent type Rectangle.");
            VERIFY_IS_TRUE(contentMessage.find(L"Border") != std::wstring::npos, L"The diagnosis must name the rejected content type Border.");

            // A property element cannot be the direct content of another property element.
            VerifyLoadFails(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Grid.Tag>\n  <Grid.Background/></Grid.Tag></Grid>",
                L"[Line: 2 Position: 4]");
        });
    }

    void XamlTextContentRulesTests::VerifyDuplicateNameReportsFrameworkElementName()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Control: a single Name loads.
            auto border = LoadAs<Border>(L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Name='only' />");
            VERIFY_ARE_EQUAL(StringReference(L"only"), border->Name);

            // A property can be set only once; the second assignment (the property element, whose name starts on
            // line 2, column 4) is reported.
            auto message = VerifyLoadFails(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Name='first'>\n"
                L"  <Border.Name>second</Border.Name></Border>",
                L"[Line: 2 Position: 4]");
            VERIFY_IS_TRUE(message.find(L"Microsoft.UI.Xaml.FrameworkElement.Name") != std::wstring::npos, L"The error must name the public Name property.");
        });
    }

} } } } } }
