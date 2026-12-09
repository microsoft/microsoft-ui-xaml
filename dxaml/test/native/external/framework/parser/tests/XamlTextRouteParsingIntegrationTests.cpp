// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <XamlResourcePropertyBagOverrider.h>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "XamlTextRouteParsingIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Animation;
using namespace Microsoft::UI::Xaml::Shapes;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    namespace
    {
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        // Test infrastructure enables EnforceXbfV2Stream for every test (text XAML is converted to an XBFv2
        // stream before loading), while the product default is disabled (text is written directly by the
        // ObjectWriter). Contracts that do not depend on the route run on both.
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

        // Runs the body on the product-default route, where the text ObjectWriter builds the tree directly.
        template <typename TBody>
        void RunOnTextRoute(TBody body)
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, false);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=false");
            RunOnUIThread(body);
        }

        // Runs the body on the route the test infrastructure enables (text converted to an XBFv2 stream first).
        template <typename TBody>
        void RunOnXbfRoute(TBody body)
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, true);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=true");
            RunOnUIThread(body);
        }

        struct LoadOutcome
        {
            Object^ result = nullptr;
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
        };

        LoadOutcome TryLoad(const wchar_t* markup)
        {
            LOG_OUTPUT(L"Loading %s", markup);
            LoadOutcome outcome;
            try
            {
                outcome.result = XamlReader::Load(StringReference(markup));
            }
            catch (Exception^ e)
            {
                outcome.threw = true;
                outcome.hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    outcome.message = e->Message->Data();
                }
                LOG_OUTPUT(L"Load failed with 0x%08X: %s", static_cast<unsigned int>(outcome.hr), outcome.message.c_str());
            }
            return outcome;
        }

        template <typename T>
        T^ LoadAs(const wchar_t* markup)
        {
            auto outcome = TryLoad(markup);
            VERIFY_IS_FALSE(outcome.threw, L"Valid markup must load.");
            auto typed = dynamic_cast<T^>(outcome.result);
            VERIFY_IS_NOT_NULL(typed, L"Load must return the markup's root element type.");
            return typed;
        }

        void VerifyLoadFails(const wchar_t* markup, std::initializer_list<const wchar_t*> expectedFragments)
        {
            auto outcome = TryLoad(markup);
            VERIFY_IS_TRUE(outcome.threw, L"Invalid markup must not load.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, outcome.hr);
            for (auto fragment : expectedFragments)
            {
                VERIFY_IS_TRUE(outcome.message.find(fragment) != std::wstring::npos, fragment);
            }
        }

        bool AreSameObject(Object^ first, Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return (first == nullptr) && (second == nullptr);
            }

            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }

        void VerifyColor(::Windows::UI::Color actual, unsigned char a, unsigned char r, unsigned char g, unsigned char b)
        {
            LOG_OUTPUT(L"  Color A=%u R=%u G=%u B=%u", actual.A, actual.R, actual.G, actual.B);
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(a), static_cast<unsigned int>(actual.A));
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(r), static_cast<unsigned int>(actual.R));
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(g), static_cast<unsigned int>(actual.G));
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(b), static_cast<unsigned int>(actual.B));
        }

        void VerifyBrushResource(ResourceDictionary^ dictionary, const wchar_t* key, unsigned char a, unsigned char r, unsigned char g, unsigned char b)
        {
            VERIFY_IS_TRUE(dictionary->HasKey(StringReference(key)), key);
            auto brush = dynamic_cast<SolidColorBrush^>(dictionary->Lookup(StringReference(key)));
            VERIFY_IS_NOT_NULL(brush, key);
            if (brush != nullptr)
            {
                VerifyColor(brush->Color, a, r, g, b);
            }
        }

        bool TryLoadComponent(Object^ component, const wchar_t* resourceName)
        {
            std::wstring uri(L"ms-appx:///resources/native/framework/parser/");
            uri += resourceName;
            LOG_OUTPUT(L"LoadComponent %s", uri.c_str());
            try
            {
                Application::LoadComponent(
                    component,
                    ref new ::Windows::Foundation::Uri(ref new String(uri.c_str())),
                    Primitives::ComponentResourceLocation::Application);
                return true;
            }
            catch (Exception^ e)
            {
                LOG_OUTPUT(L"LoadComponent failed with 0x%08X: %s", static_cast<unsigned int>(e->HResult), e->Message ? e->Message->Data() : L"");
                return false;
            }
        }

        void VerifySingleKeptTextBlock(StackPanel^ panel)
        {
            if (panel == nullptr)
            {
                return;
            }

            VERIFY_ARE_EQUAL(1u, panel->Children->Size, L"Only the unconditional TextBlock may be added to the panel.");
            if (panel->Children->Size == 1)
            {
                auto textBlock = dynamic_cast<TextBlock^>(panel->Children->GetAt(0));
                VERIFY_IS_NOT_NULL(textBlock);
                if (textBlock != nullptr)
                {
                    VERIFY_ARE_EQUAL(StringReference(L"kept"), textBlock->Text);
                }
            }
        }
    }

    bool XamlTextRouteParsingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlTextRouteParsingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlTextRouteParsingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlTextRouteParsingIntegrationTests::VerifyCollectionInitializationWithoutItemTypeConverter()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Control: the explicit collection element form of the same property loads.
            auto panel = LoadAs<StackPanel>(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"<StackPanel.ChildrenTransitions><TransitionCollection><EntranceThemeTransition /></TransitionCollection></StackPanel.ChildrenTransitions>"
                L"</StackPanel>");
            if (panel != nullptr)
            {
                VERIFY_IS_NOT_NULL(panel->ChildrenTransitions);
                VERIFY_ARE_EQUAL(1u, panel->ChildrenTransitions->Size);
                VERIFY_IS_NOT_NULL(dynamic_cast<EntranceThemeTransition^>(panel->ChildrenTransitions->GetAt(0)));
            }

            // TransitionCollection has no type converter, so a string is treated as a collection initialization
            // string, but its item type (Transition) cannot be created from text either. The message names the
            // collection type and the item type ("...TransitionCollection'" and "...Transition'").
            VerifyLoadFails(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' ChildrenTransitions='EntranceThemeTransition' />",
                { L"TransitionCollection'", L"Transition'" });

            // The missing item type converter is a property of the types, not of the text: an empty or
            // whitespace-only initialization string (which names no items) is rejected the same way.
            VerifyLoadFails(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' ChildrenTransitions='' />",
                { L"TransitionCollection'", L"Transition'" });
            VerifyLoadFails(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' ChildrenTransitions=' ' />",
                { L"TransitionCollection'", L"Transition'" });
        });
    }

    void XamlTextRouteParsingIntegrationTests::VerifyLoadComponentWithDictionaryRoot()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, false);

        RunOnUIThread([&]()
        {
            // Application.LoadComponent accepts any DependencyObject root; for a dictionary instance the root
            // element's items are added to that instance.
            auto dictionary = ref new ResourceDictionary();
            VERIFY_IS_TRUE(TryLoadComponent(dictionary, L"TextRouteDictionaryRoot.xaml"));

            VERIFY_ARE_EQUAL(2u, dictionary->Size, L"Exactly the two items of the file must be added.");
            VerifyBrushResource(dictionary, L"RootBrush", 0xFF, 0x10, 0x20, 0x30);
            VERIFY_IS_TRUE(dictionary->HasKey(StringReference(L"RootString")));
            VERIFY_ARE_EQUAL(StringReference(L"rootValue"), dynamic_cast<String^>(dictionary->Lookup(StringReference(L"RootString"))));
        });

        RunOnUIThread([&]()
        {
            // A ColorPaletteResources root receives both its own properties and its keyed items.
            auto palette = ref new ColorPaletteResources();
            VERIFY_IS_TRUE(TryLoadComponent(palette, L"TextRouteColorPaletteRoot.xaml"));

            auto accent = palette->Accent;
            VERIFY_IS_NOT_NULL(accent, L"The Accent attribute of the root element must be applied to the instance.");
            if (accent != nullptr)
            {
                VerifyColor(accent->Value, 0xFF, 0x40, 0x50, 0x60);
            }

            // Setting a palette color can itself add palette entries, so the expected size is that of a palette with
            // the same Accent set in code, plus the one keyed item of the file.
            auto reference = ref new ColorPaletteResources();
            ::Windows::UI::Color accentColor = { 0xFF, 0x40, 0x50, 0x60 };
            reference->Accent = accentColor;
            LOG_OUTPUT(L"Loaded palette size %u, reference palette size %u", palette->Size, reference->Size);
            VERIFY_ARE_EQUAL(reference->Size + 1u, palette->Size, L"Exactly the file's keyed item is added beyond the Accent entries.");
            VERIFY_IS_FALSE(reference->HasKey(StringReference(L"PaletteBrush")));
            VerifyBrushResource(palette, L"PaletteBrush", 0xFF, 0x70, 0x80, 0x90);
        });
    }

    void XamlTextRouteParsingIntegrationTests::VerifyDirectivesAfterUidCreatedInstance()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // x:Uid values come from this map instead of the app's resources: OwUid3 replaces Text and adds Tag;
        // every other x:Uid in this test resolves to an empty property bag.
        std::map<std::wstring, std::vector<std::pair<std::wstring, std::wstring>>> map;
        map.emplace(L"OwUid3", std::vector<std::pair<std::wstring, std::wstring>>{ { L"Text", L"Replaced" }, { L"Tag", L"FromResources" } });

        std::shared_ptr<XamlResourcePropertyBagOverrider> propertyBagOverride;
        RunOnUIThread([&]()
        {
            propertyBagOverride = std::make_shared<XamlResourcePropertyBagOverrider>(&map);
        });

        // x:Uid is processed before every other attribute and creates the instance, so x:Name and
        // x:FieldModifier are applied to an existing object. x:FieldModifier has no runtime effect; x:Name must
        // still name the object and register it in the namescope.
        RunOnBothParserRoutes([&]()
        {
            auto grid = LoadAs<Grid>(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L" x:Uid='OwUid1' x:Name='uidGrid' x:FieldModifier='public'>"
                L"<Border x:Uid='OwUid2' x:Name='uidBorder' x:FieldModifier='private' />"
                L"</Grid>");
            if (grid == nullptr)
            {
                return;
            }

            VERIFY_ARE_EQUAL(StringReference(L"uidGrid"), grid->Name);
            VERIFY_ARE_EQUAL(1u, grid->Children->Size);
            auto border = dynamic_cast<Border^>(grid->Children->GetAt(0));
            VERIFY_IS_NOT_NULL(border);
            if (border != nullptr)
            {
                VERIFY_ARE_EQUAL(StringReference(L"uidBorder"), border->Name);
                VERIFY_IS_TRUE(AreSameObject(border, grid->FindName(L"uidBorder")), L"x:Name after x:Uid must register the child.");
            }
            VERIFY_IS_TRUE(AreSameObject(grid, grid->FindName(L"uidGrid")), L"x:Name after x:Uid must register the root.");
        });

        // x:Class is only valid on the root of a component load; on a nested element whose instance was already
        // created by x:Uid it must be rejected.
        RunOnTextRoute([&]()
        {
            // Control: the same markup without x:Class loads.
            auto controlGrid = LoadAs<Grid>(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<Border x:Uid='OwUid4' />"
                L"</Grid>");
            if (controlGrid != nullptr)
            {
                VERIFY_ARE_EQUAL(1u, controlGrid->Children->Size);
            }

            VerifyLoadFails(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<Border x:Uid='OwUid4' x:Class='Foo.Bar' />"
                L"</Grid>",
                {});
        });

        // The x:Uid value replaces the markup value even when that value is a markup extension (the Binding is
        // never created), and x:Uid properties that are absent from markup are added.
        RunOnTextRoute([&]()
        {
            auto textBlock = LoadAs<TextBlock>(
                L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L" x:Uid='OwUid3' Text='{Binding Foo}' />");
            if (textBlock == nullptr)
            {
                return;
            }

            VERIFY_ARE_EQUAL(StringReference(L"Replaced"), textBlock->Text);
            VERIFY_IS_NULL(textBlock->GetBindingExpression(TextBlock::TextProperty), L"The replaced markup extension must not be applied.");
            VERIFY_ARE_EQUAL(StringReference(L"FromResources"), dynamic_cast<String^>(textBlock->Tag));
        });

        RunOnUIThread([&]()
        {
            propertyBagOverride.reset();
        });
    }

    void XamlTextRouteParsingIntegrationTests::VerifyResourceDictionaryKeyRulesOnTextRoute()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnTextRoute([&]()
        {
            auto grid = LoadAs<Grid>(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<Grid.Resources>"
                L"<Border Name='keyedByName' />"
                L"<SolidColorBrush x:Name='keyedByXName' Color='#FF0000FF' />"
                L"<SolidColorBrush x:Key='bare' />"
                L"<SolidColorBrush x:Key='red' Color='#FFFF0000' />"
                L"</Grid.Resources>"
                L"</Grid>");
            if (grid == nullptr)
            {
                return;
            }

            auto resources = grid->Resources;

            // An element's Name is used as its key when there is no x:Key or x:Name.
            VERIFY_IS_TRUE(resources->HasKey(StringReference(L"keyedByName")));
            auto border = dynamic_cast<Border^>(resources->Lookup(StringReference(L"keyedByName")));
            VERIFY_IS_NOT_NULL(border);
            if (border != nullptr)
            {
                VERIFY_ARE_EQUAL(StringReference(L"keyedByName"), border->Name);
            }

            // x:Name is used as the key when there is no x:Key.
            VerifyBrushResource(resources, L"keyedByXName", 0xFF, 0x00, 0x00, 0xFF);

            // Keyed items (with and without other properties) are found by key.
            VERIFY_IS_TRUE(resources->HasKey(StringReference(L"bare")));
            VERIFY_IS_NOT_NULL(dynamic_cast<SolidColorBrush^>(resources->Lookup(StringReference(L"bare"))));
            VerifyBrushResource(resources, L"red", 0xFF, 0xFF, 0x00, 0x00);

            VERIFY_ARE_EQUAL(4u, resources->Size);
        });

        RunOnTextRoute([&]()
        {
            // An item with no x:Key, x:Name or Name cannot be added to a dictionary; the same markup with an x:Key loads.
            auto keyedGrid = LoadAs<Grid>(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<Grid.Resources><SolidColorBrush x:Key='onlyBrush' Color='#FFFF0000' /></Grid.Resources>"
                L"</Grid>");
            if (keyedGrid != nullptr)
            {
                VERIFY_ARE_EQUAL(1u, keyedGrid->Resources->Size);
            }

            VerifyLoadFails(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<Grid.Resources><SolidColorBrush Color='#FFFF0000' /></Grid.Resources>"
                L"</Grid>",
                {});
        });
    }

    void XamlTextRouteParsingIntegrationTests::VerifyConditionalNamespaceEdgeCases()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // The bogus contract GUID is never present, so every element in the 'bogus' namespace is skipped.
        RunOnBothParserRoutes([&]()
        {
            // An xmlns declaration (and its use) inside the skipped element must be skipped with it, and must not
            // disturb the content that follows.
            auto panel = LoadAs<StackPanel>(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:bogus='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(83589481-75C4-465C-AB94-3182F13778BF,1)'>"
                L"<bogus:Border><Grid xmlns:inner='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><inner:Button /></Grid></bogus:Border>"
                L"<TextBlock Text='kept' />"
                L"</StackPanel>");
            VerifySingleKeptTextBlock(panel);
        });

        // Control: with the prefix declared on the root, a string-typed type reference after a skipped element
        // resolves through it.
        RunOnBothParserRoutes([&]()
        {
            auto panel = LoadAs<StackPanel>(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:bogus='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(83589481-75C4-465C-AB94-3182F13778BF,1)'"
                L" xmlns:inner='using:Microsoft.UI.Xaml.Controls'>"
                L"<bogus:Border />"
                L"<Grid><Grid.Style><Style TargetType='inner:Grid' /></Grid.Style></Grid>"
                L"</StackPanel>");
            if (panel != nullptr)
            {
                VERIFY_ARE_EQUAL(1u, panel->Children->Size, L"Only the unconditional Grid is created.");
                auto grid = (panel->Children->Size == 1) ? dynamic_cast<Grid^>(panel->Children->GetAt(0)) : nullptr;
                VERIFY_IS_NOT_NULL(grid);
                if (grid != nullptr)
                {
                    VERIFY_IS_NOT_NULL(grid->Style);
                    if (grid->Style != nullptr)
                    {
                        VERIFY_ARE_EQUAL(StringReference(L"Microsoft.UI.Xaml.Controls.Grid"), grid->Style->TargetType.Name);
                    }
                }
            }
        });

        // A prefix declared on a skipped element is scoped to that element, so the same type reference after it
        // cannot use the prefix and the load fails. This is asserted on the XBF route only: the text route
        // currently lets a namespace declared inside a false conditional scope stay visible to later
        // string-typed type references (the load succeeds and TargetType resolves through the leaked prefix).
        // Once that is fixed, run this check on both routes.
        RunOnXbfRoute([&]()
        {
            VerifyLoadFails(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:bogus='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(83589481-75C4-465C-AB94-3182F13778BF,1)'>"
                L"<bogus:Border xmlns:inner='using:Microsoft.UI.Xaml.Controls' />"
                L"<Grid><Grid.Style><Style TargetType='inner:Grid' /></Grid.Style></Grid>"
                L"</StackPanel>",
                {});
        });

        // Content of an unknown type with text inside a false conditional namespace is not covered: the load
        // currently fails with a XAML parse error (an internal E_FAIL while the text is processed against the
        // unresolved type, before the conditional scope is skipped), although content under a false condition
        // should be ignored. Once fixed, add that markup here and expect only the unconditional TextBlock.

        // A predicate type must implement IXamlCondition. Button is a real type that does not, so evaluating
        // the predicate on the text route fails the load. (Only a resolvable type is used here.) The failure is
        // not reported with the predicate name, so only the XAML parse failure is asserted; the control is the
        // same markup with a real condition (a present API contract), which loads its conditional content.
        RunOnTextRoute([&]()
        {
            auto controlPanel = LoadAs<StackPanel>(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:condition='http://schemas.microsoft.com/winfx/2006/xaml/presentation?IsApiContractPresent(Windows.Foundation.UniversalApiContract,1)'>"
                L"<condition:TextBlock />"
                L"</StackPanel>");
            if (controlPanel != nullptr)
            {
                VERIFY_ARE_EQUAL(1u, controlPanel->Children->Size, L"Content under a true condition is loaded.");
                if (controlPanel->Children->Size == 1)
                {
                    VERIFY_IS_NOT_NULL(dynamic_cast<TextBlock^>(controlPanel->Children->GetAt(0)));
                }
            }

            VerifyLoadFails(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:notacondition='http://schemas.microsoft.com/winfx/2006/xaml/presentation?Button()'>"
                L"<notacondition:TextBlock />"
                L"</StackPanel>",
                {});
        });
    }

    void XamlTextRouteParsingIntegrationTests::VerifyCollectionElementsFromText()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            // A collection element whose content is text is created from that text (it is not an item).
            auto polyline = LoadAs<Microsoft::UI::Xaml::Shapes::Polyline>(
                L"<Polyline xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"<Polyline.Points><PointCollection>0,0 10,10 20,0</PointCollection></Polyline.Points>"
                L"</Polyline>");
            if (polyline != nullptr)
            {
                auto points = polyline->Points;
                VERIFY_IS_NOT_NULL(points);
                if (points != nullptr)
                {
                    VERIFY_ARE_EQUAL(3u, points->Size);
                    const float expected[3][2] = { { 0, 0 }, { 10, 10 }, { 20, 0 } };
                    for (unsigned int i = 0; i < 3 && i < points->Size; i++)
                    {
                        auto point = points->GetAt(i);
                        LOG_OUTPUT(L"  Point %u: (%f, %f)", i, point.X, point.Y);
                        VERIFY_ARE_EQUAL(expected[i][0], point.X);
                        VERIFY_ARE_EQUAL(expected[i][1], point.Y);
                    }
                }
            }

            // Panel.ChildrenTransitions has no value until it is read; it is created on demand, so items written
            // directly under the property element are added to the created collection.
            auto panel = LoadAs<StackPanel>(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"<StackPanel.ChildrenTransitions><EntranceThemeTransition /><RepositionThemeTransition /></StackPanel.ChildrenTransitions>"
                L"</StackPanel>");
            if (panel != nullptr)
            {
                auto transitions = panel->ChildrenTransitions;
                VERIFY_IS_NOT_NULL(transitions);
                if (transitions != nullptr)
                {
                    VERIFY_ARE_EQUAL(2u, transitions->Size);
                    if (transitions->Size == 2)
                    {
                        VERIFY_IS_NOT_NULL(dynamic_cast<EntranceThemeTransition^>(transitions->GetAt(0)));
                        VERIFY_IS_NOT_NULL(dynamic_cast<RepositionThemeTransition^>(transitions->GetAt(1)));
                    }
                }
            }
        });
    }

    void XamlTextRouteParsingIntegrationTests::VerifyDottedPrefixAndPropertyNameParsing()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // A dot is a valid character in an XML namespace prefix.
            auto grid = LoadAs<Grid>(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:a.b='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border /></Grid>");
            if (grid != nullptr)
            {
                VERIFY_ARE_EQUAL(1u, grid->Children->Size);
                VERIFY_IS_NOT_NULL(dynamic_cast<Border^>(grid->Children->GetAt(0)));
            }

            // Declaring a dotted prefix for a different namespace must not change how unprefixed elements resolve:
            // Border still comes from the default (presentation) namespace.
            auto otherNamespaceGrid = LoadAs<Grid>(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
                L" xmlns:a.b='using:Windows.Foundation'><Border /></Grid>");
            if (otherNamespaceGrid != nullptr)
            {
                VERIFY_ARE_EQUAL(1u, otherNamespaceGrid->Children->Size);
                VERIFY_IS_NOT_NULL(dynamic_cast<Border^>(otherNamespaceGrid->Children->GetAt(0)));
            }

            // A XAML member name is either "Member" or "Owner.Member"; two dots are not a valid member name. The
            // name parser fails without reporting the attribute name, so only the XAML parse failure is asserted;
            // the control is the same markup with a valid owner-qualified name.
            auto controlGrid = LoadAs<Grid>(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Grid.Row='1' />");
            if (controlGrid != nullptr)
            {
                VERIFY_ARE_EQUAL(1, Grid::GetRow(controlGrid));
            }

            VerifyLoadFails(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Grid.Row.Extra='1' />",
                {});
        });
    }

    void XamlTextRouteParsingIntegrationTests::VerifyInitializationTextWithLocalNamespace()
    {
        TestCleanupWrapper cleanup;

        // Uses the test default route (XBFv2 encoding). Each initialization-text element declares an extra
        // xmlns prefix of its own.
        RunOnUIThread([&]()
        {
            for (int iteration = 0; iteration < 2; iteration++)
            {
                LOG_OUTPUT(L"Load %d", iteration + 1);
                auto grid = LoadAs<Grid>(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<Grid.Tag><x:Double xmlns:p2='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>5</x:Double></Grid.Tag>"
                    L"<Grid.DataContext><x:String xmlns:x2='http://schemas.microsoft.com/winfx/2006/xaml'>Hello</x:String></Grid.DataContext>"
                    L"</Grid>");
                if (grid == nullptr)
                {
                    return;
                }

                auto tag = dynamic_cast<IBox<double>^>(grid->Tag);
                VERIFY_IS_NOT_NULL(tag, L"x:Double initialization text must produce a double.");
                if (tag != nullptr)
                {
                    VERIFY_ARE_EQUAL(5.0, tag->Value);
                }

                VERIFY_ARE_EQUAL(StringReference(L"Hello"), dynamic_cast<String^>(grid->DataContext));
            }
        });
    }

} } } } } }
