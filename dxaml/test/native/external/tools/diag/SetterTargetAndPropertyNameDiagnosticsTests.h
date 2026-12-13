// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "XamlDiagnosticsTestBase.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        class SetterTargetAndPropertyNameDiagnosticsTests : public BaseTestClass<SetterTargetAndPropertyNameDiagnosticsTests>
        {
        public:
            BEGIN_TEST_CLASS(SetterTargetAndPropertyNameDiagnosticsTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"ArtifactUnderTest", L"sdk\\inc\\xamlom.idl")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
                TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
                TEST_CLASS_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_CLASS_CLEANUP(ClassCleanup)

            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)
            BEGIN_TEST_METHOD(GetPropertyIndexRejectsMalformedPropertyNames)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that XAML Diagnostics rejects malformed or unknown full property names "
                    L"(no owner type, unknown owner type, empty name, missing or unknown property) in GetPropertyIndex and when creating a "
                    L"DependencyProperty instance, while a valid full name still resolves to a usable property index and to the right "
                    L"DependencyProperty, before and after the failures.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
            BEGIN_TEST_METHOD(ChangingStyleSetterTargetMovesTheStyledValue)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that setting Setter.Target through XAML Diagnostics on a setter added "
                    L"to a Style in use applies the setter's value to the targeted property of every element using the Style, and that "
                    L"retargeting the setter to another property moves the value: the new property gets it and the old one reverts.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };
    }
} } } } }