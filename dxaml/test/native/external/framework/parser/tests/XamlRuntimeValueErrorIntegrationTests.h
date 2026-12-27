// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    class XamlRuntimeValueErrorIntegrationTests : public WEX::TestClass<XamlRuntimeValueErrorIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlRuntimeValueErrorIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(PropertyAssignmentRulesAreEnforcedOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that markup cannot set a read-only property "
                L"(ActualWidth) or assign a brush object to a Double property (E_XAMLPARSEFAILED at the offending markup; the first "
                L"rejection names ActualWidth by its full name), and that the "
                L"writable equivalents load.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InitialTemplateValidationKeepsTemplateBindingsUsable)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on the text parser route that XamlReader.LoadWithInitialTemplateValidation accepts a ControlTemplate "
                L"whose TemplateBindings target dependency properties and that the bindings apply to a templated Button and follow later changes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ThrowingCustomMarkupExtensionFailsLoadOnBothRoutes)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that a custom markup extension whose ProvideValue "
                L"throws fails the load with E_XAMLPARSEFAILED at the extension's attribute after being invoked once, while the same "
                L"extension loads when ProvideValue succeeds.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ThemeDictionaryItemsRequireUniqueKeys)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that ThemeDictionaries with Light and Dark "
                L"dictionaries load and expose both keyed dictionaries and that a duplicated theme key fails the load with E_XAMLPARSEFAILED "
                L"reported at the first attribute of the duplicate dictionary's first item, naming the key; "
                L"on the text parser route an unkeyed ThemeDictionaries item fails the load at the item's first attribute.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ImplicitStyleIsKeyedByTypeAndNullKeyIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that a Style without x:Key in a ResourceDictionary is "
                L"stored under its TargetType (found by the type, not by the type's name as a string key) and is applied to a Button "
                L"in that scope; on the text parser route a dictionary item whose x:Key is {x:Null} fails the load with "
                L"E_XAMLPARSEFAILED on the item's line.")
        END_TEST_METHOD()
    };

} } } } } }
