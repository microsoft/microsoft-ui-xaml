// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class TextInheritedPropertiesIntegrationTests : public WEX::TestClass<TextInheritedPropertiesIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextInheritedPropertiesIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyTypographyMetadataDefaultsAndStyleFallback)
            TEST_METHOD_PROPERTY(L"Description", L"Every Typography property reports its documented default through DependencyProperty metadata, and removing the Style that set a Typography value falls back to the inherited value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInheritedTextPropertiesPropagateToVisualChildren)
            TEST_METHOD_PROPERTY(L"Description", L"Changing inherited text properties on an ancestor updates RichTextBlock, TextBlock and Control descendants (also inside an InlineUIContainer), while a locally set value keeps precedence.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInheritedChangesRaiseChildPropertyChangedCallbacks)
            TEST_METHOD_PROPERTY(L"Description", L"A runtime change of an inherited text property on an ancestor raises, exactly once, the property-changed callbacks that descendants registered for their own corresponding property (TextBlock, RichTextBlock, Control, IconElement, and elements inside an InlineUIContainer), but not on a descendant with a local value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextOptionsDefaultsAndClearValue)
            TEST_METHOD_PROPERTY(L"Description", L"TextOptions attached properties set in markup read back locally and report their defaults through metadata; a cleared TextHintingMode returns to its default.")
        END_TEST_METHOD()
    };

}}}}}}
