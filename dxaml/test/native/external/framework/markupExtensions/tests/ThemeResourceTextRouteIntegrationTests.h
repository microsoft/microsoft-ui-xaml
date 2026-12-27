// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace MarkupExtensions {

    class ThemeResourceTextRouteIntegrationTests : public WEX::TestClass<ThemeResourceTextRouteIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ThemeResourceTextRouteIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ThemeResourceLookupOnTextRoute)
            TEST_METHOD_PROPERTY(L"Description", L"On the text parser route, a {ThemeResource} whose key cannot be found fails XamlReader.Load with E_XAMLPARSEFAILED at the attribute's line/position, naming the missing key, and fails Application.LoadComponent with E_XAMLPARSEFAILED, while a value-type resource inserted into Application.Resources resolves through {ThemeResource} (and fails again once removed).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetterThemeResourceValueCanBeAssignedToObjectProperty)
            TEST_METHOD_PROPERTY(L"Description", L"On both parser routes, the Value read from a Style setter defined with {ThemeResource} can be assigned to an Object-typed property (FrameworkElement.Tag) and reads back as the same object.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ThemeResourceInTemplateResolvesFromDefinitionScope)
            TEST_METHOD_PROPERTY(L"Description", L"On both parser routes, a DataTemplate whose content uses {ThemeResource} for resources defined next to the template (a Style, a RotateTransform and a brush) still resolves them when the template is applied in another tree where those keys are not in scope: the template content gets the defining dictionary's own resource objects, and the resolved Style is applied.")
        END_TEST_METHOD()
    };

} } } } } }
