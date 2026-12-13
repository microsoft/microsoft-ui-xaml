// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "XamlDiagnosticsTestBase.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        class ResourceDictionaryDiagnosticsTests : public BaseTestClass<ResourceDictionaryDiagnosticsTests>
        {
        public:
            BEGIN_TEST_CLASS(ResourceDictionaryDiagnosticsTests)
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

            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(MergedDictionarySourceSetThroughDiagnosticsLoadsResources)
                TEST_METHOD_PROPERTY(L"Description", L"Validates the Visual Studio order of adding a merged dictionary through XAML Diagnostics (create an empty ResourceDictionary, add it to MergedDictionaries, then set ResourceDictionary.Source): the Source is loaded into the dictionary both when it is merged into an element's Resources and when it is merged into a keyed ResourceDictionary stored as a resource value, and the containing dictionary then finds the loaded resource.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ResolveResourceUpdatesPartOfKeyedControlTemplate)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that XAML Diagnostics ResolveResource on an element created from a ControlTemplate that is a keyed resource resolves another key for the element's property and updates it, and that resolving the original key sets the original value again.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };
    }
} } } } }
