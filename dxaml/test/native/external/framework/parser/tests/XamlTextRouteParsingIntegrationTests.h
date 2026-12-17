// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    // Covers ObjectWriter behaviors of the direct text-parsing route (EnforceXbfV2Stream off, the product
    // default) and the XBFv2 route used by the test infrastructure: collection initialization and
    // implicit collections, root dictionaries loaded through Application.LoadComponent, directives applied
    // after x:Uid, resource dictionary keys, conditional XAML namespaces and XAML name parsing.
    class XamlTextRouteParsingIntegrationTests : public WEX::TestClass<XamlTextRouteParsingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlTextRouteParsingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyCollectionInitializationWithoutItemTypeConverter)
            TEST_METHOD_PROPERTY(L"Description", L"A string assigned to a collection property whose item type has no type converter (Panel.ChildrenTransitions) raises a XAML parse error naming the collection and item types; the explicit collection element form loads.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLoadComponentWithDictionaryRoot)
            TEST_METHOD_PROPERTY(L"Description", L"Application.LoadComponent on the text-parsing route loads a ResourceDictionary or ColorPaletteResources root file into an existing dictionary instance, including its keyed items and properties.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDirectivesAfterUidCreatedInstance)
            TEST_METHOD_PROPERTY(L"Description", L"x:Name and x:FieldModifier that follow x:Uid are applied to the instance x:Uid created; a nested x:Class is rejected; an x:Uid resource value replaces a property whose markup value is a markup extension and adds properties not present in markup.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyResourceDictionaryKeyRulesOnTextRoute)
            TEST_METHOD_PROPERTY(L"Description", L"On the text-parsing route, dictionary items are keyed by x:Key, x:Name or the element's Name, keyed items can be looked up, and an item without any key raises a XAML parse error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyConditionalNamespaceEdgeCases)
            TEST_METHOD_PROPERTY(L"Description", L"Content under a false conditional namespace (including nested xmlns declarations) never reaches the tree; a conditional namespace whose predicate type is not an IXamlCondition raises a XAML parse error, while a true condition loads its content.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCollectionElementsFromText)
            TEST_METHOD_PROPERTY(L"Description", L"A PointCollection element initialized from text contains exactly the listed points, and items written directly under a create-on-demand collection property element (Panel.ChildrenTransitions) are added to that collection, on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDottedPrefixAndPropertyNameParsing)
            TEST_METHOD_PROPERTY(L"Description", L"An xmlns prefix containing a dot is accepted, and an attribute name with two dots is rejected with a XAML parse error, on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInitializationTextWithLocalNamespace)
            TEST_METHOD_PROPERTY(L"Description", L"x:Double and x:String elements that declare their own xmlns prefix are still created from their initialization text (Tag 5.0, DataContext 'Hello') on repeated loads.")
        END_TEST_METHOD()
    };

} } } } } }
