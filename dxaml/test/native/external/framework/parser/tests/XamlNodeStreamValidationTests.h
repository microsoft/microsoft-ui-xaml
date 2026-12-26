// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    // Covers the XAML text parser's node-stream validation: unknown elements, unknown members and
    // content on a type without a content property must fail with a specific, actionable parse error.
    class XamlNodeStreamValidationTests : public WEX::TestClass<XamlNodeStreamValidationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlNodeStreamValidationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(UnknownElementReportsUnknownType)
            TEST_METHOD_PROPERTY(L"Description", L"An element whose type does not exist in a known namespace fails with 'The type ... was not found'.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnknownElementInUnknownNamespaceReportsUnknownNamespace)
            TEST_METHOD_PROPERTY(L"Description", L"An element in an unresolvable XML namespace fails with an unknown-namespace error naming the namespace.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnknownAttributeReportsUnknownProperty)
            TEST_METHOD_PROPERTY(L"Description", L"An attribute that is not a property of the element's type fails with 'The property ... was not found in type ...'.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnknownAttachedAttributeReportsUnknownAttachableProperty)
            TEST_METHOD_PROPERTY(L"Description", L"A dotted attribute naming a missing attached property fails with the attachable-property error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentOnTypeWithoutContentPropertyReportsCannotAddContent)
            TEST_METHOD_PROPERTY(L"Description", L"Text content after a real attribute on a type with no content property fails with 'Cannot add content to an object of type ...' (without a real property the text is treated as text initialization).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NonConstructibleNativeTypeIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A non-constructible native XAML type (UIElement) fails to load with a parse error naming the type, while a constructible element loads, on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DocumentTypeDeclarationIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A public XAML load rejects a DTD with the parser error on both parser routes, while the same markup without the DTD loads.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WhitespaceIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A text of nothing but whitespace fails with a parse error, also when the parser strips all of it before the XML reader gets it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PropertyElementAtDocumentRootIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A valid nested property element loads, while a property element at the document root fails with the specific parser error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnknownPropertyElementReportsUnknownPropertyOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A property element naming a missing property fails with a parse error that names the property, its owner type and the element position.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PropertyElementWithAttributeIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A property element without attributes loads, while a property element carrying an attribute fails with the parser error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(IgnoredNamespaceAttributeIsSkippedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"An attribute in an mc:Ignorable namespace is skipped while ordinary attributes and child content remain intact on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnknownNamespaceAttributeReportsUnknownPropertyOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"An attribute in a declared but non-ignorable unknown namespace fails with an unknown-property error naming the attribute and the element type.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnknownAttachedOwnerReportsUnknownAttachablePropertyOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A known attached property loads, while a dotted attribute with a missing owner type fails with an error naming the property and the owner.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ConditionalXamlDirectiveIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A normal x:Name directive is accepted, while x:Name from a conditional XAML namespace fails with the parser error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TemplateBindingOnSimplePropertyIsRejectedOnXbfRoute)
            TEST_METHOD_PROPERTY(L"Description", L"A TemplateBinding between dependency properties is applied, while a TemplateBinding targeting a simple property (UIElement.Rotation) fails the load on the XBF route with a parse error naming the property.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ElementWithoutNamespaceIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"An element without any XML namespace fails with a parse error at the element position.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PropertyElementOfUnknownOwnerIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A property element whose owner type does not exist fails with a parse error naming the owner.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MalformedIgnoredSubtreeIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"A well-formed mc:Ignorable subtree is skipped, while a mismatched end tag inside the ignored subtree fails the load with a positioned parse error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LooseTextWithoutContentWrapperIsRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"Loose text loads as TextBlock content, while loose text in a native collection content property (StackPanel) and in a ResourceDictionary fails with a positioned parse error (StackPanel errors also name the type).")
        END_TEST_METHOD()


        BEGIN_TEST_METHOD(ExtensionEnumAcceptsNumericAndEmptyTokensOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"An enum property of a type from the extension metadata provider (Pivot.HeaderFocusVisualPlacement) accepts a member name, a numeric value and comma-separated flags (combined with OR, in either order) with an empty token.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LegacyXbfWithUnresolvableTypeIsRejectedOnBinaryRoute)
            TEST_METHOD_PROPERTY(L"Description", L"Loading a precompiled XBF whose metadata names a type that cannot be resolved fails with a parse error naming the type.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PropertyValuesWithoutTextSyntaxAreRejectedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"An object element for Setter.Property (naming both the property and its DependencyProperty type), a Setter for a property the TargetType lacks, and a text value for a collection property (ListView.GroupStyle) each fail with a parse error.")
        END_TEST_METHOD()
    };

} } } } } }
