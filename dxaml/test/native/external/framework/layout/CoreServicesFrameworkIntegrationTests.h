// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

    class CoreServicesFrameworkIntegrationTests : public WEX::TestClass<CoreServicesFrameworkIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CoreServicesFrameworkIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(MeasureAndArrangeResetSeededLayoutExceptionElement)
            TEST_METHOD_PROPERTY(L"Description", L"A stale layout exception element is cleared by the next real measure, by the next real arrange and by a full layout pass, each of which runs with the requested constraint or slot.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InheritedTextDecorationsAndRunFlowDirectionMetadataDefaults)
            TEST_METHOD_PROPERTY(L"Description", L"The metadata default of the inherited TextDecorations (TextBlock, RichTextBlock, TextElement) and Run.FlowDirection properties is the documented default and matches what a fresh element reports.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MutableSetterChangeAfterStyledElementsDestroyed)
            TEST_METHOD_PROPERTY(L"Description", L"A named Setter keeps updating its live styled element after most of the styled elements are destroyed, and updates an element styled after every earlier styled element is gone.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RejectsNonPackageAndRootOnlyComponentUris)
            TEST_METHOD_PROPERTY(L"Description", L"Application.LoadComponent rejects http and file URIs with XamlParseFailed and leaves the component empty, while a package URI loads; a ResourceDictionary Source of '/' or a missing root-relative file fails to load, and an existing root-relative file resolves from the package root, with its elements reporting a BaseUri that names that file, as with an absolute package-URI Source.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InvalidatePeerRecalculatesPeerPropertiesOnTheUIThread)
            TEST_METHOD_PROPERTY(L"Description", L"AutomationPeer.InvalidatePeer makes XAML query the peer's Name, ItemStatus and IsEnabled again once the UI thread processes the request, for every call, while an idle UI thread does not query the peer.")
        END_TEST_METHOD()
    };

} } } } } }
