// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Styles {

    class DefaultStyleKeyResolutionIntegrationTests : public WEX::TestClass<DefaultStyleKeyResolutionIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(DefaultStyleKeyResolutionIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(BuiltInTypeNameDefaultStyleKeyUsesFrameworkStyle)
            TEST_METHOD_PROPERTY(L"Description", L"A Button subclass whose DefaultStyleKey is the boxed TypeName of Button gets the framework Button default style: the same ControlTemplate target type, template root type and default Background as a plain Button.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnusableGenericXamlOverrideFallsBackToBuiltInStyles)
            TEST_METHOD_PROPERTY(L"Description", L"When the generic.xaml override path (the hook behind the Microsoft.UI.Xaml.Controls generic.xaml lookup) names a package resource-index entry that has no readable file (an entry whose file is not deployed with the test package, and an entry embedded in the resource index without a file path; precondition: no package file exists at either URI), controls still get the built-in default style: same template target type, template root type and default Background as before the override.")
        END_TEST_METHOD()
    };

} } } } } }
