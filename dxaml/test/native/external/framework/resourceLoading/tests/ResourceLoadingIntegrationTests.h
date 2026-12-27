// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

#include <XamlMetadataProviderOverrider.h>
#include <memory>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ResourceLoading {

    class ResourceLoadingIntegrationTests
    {
    public:
        ResourceLoadingIntegrationTests() {}

        BEGIN_TEST_CLASS(ResourceLoadingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")

            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"f62323d4-fd46-4c98-aa85-334db95ba8f6;0a9cdf5f-1e1b-4b1d-9659-b354bf5f4ca6")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)

        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(CanLoadComponentOutsideVisualTree)
            TEST_METHOD_PROPERTY(L"Description",
                L"Use LoadComponent to load a file before adding it to the visual tree")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanLoadComponentInsideVisualTree)
            TEST_METHOD_PROPERTY(L"Description",
                L"Use LoadComponent to load a file after adding it to the visual tree")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PackagedResourceDictionarySourcePreservesValuesForUnresolvedRelativeUid)
            TEST_METHOD_PROPERTY(L"Description",
                L"An ms-appx ResourceDictionary.Source resolves its packaged file; relative x:Uids without packaged resources keep the authored values, also after idle and for repeated x:Uids.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ResourceDictionarySourceRejectsUnresolvableUris)
            TEST_METHOD_PROPERTY(L"Description",
                L"A package-root-relative ResourceDictionary.Source loads its file, while ms-resource, package-root, unknown-map and http Sources that resolve to no packaged file fail the load with a parse error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LoadComponentDictionarySourceKeepsValuesForUnresolvedRelativeUid)
            TEST_METHOD_PROPERTY(L"Description",
                L"A component file with a relative x:Uid loads through Application::LoadComponent with both Nested and Application resource locations and keeps its authored values when the package has no matching resources, while a Nested URI with an empty first path segment fails with a parse error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ResourceDictionarySourceLoadsAtLowDisplayScale)
            TEST_METHOD_PROPERTY(L"Description",
                L"With a 25% rasterization scale (below the smallest resource scale qualifier), a packaged ResourceDictionary.Source still resolves.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ResourceDictionarySourceLoadsForRightToLeftAndVerticalAppLanguages)
            TEST_METHOD_PROPERTY(L"Description",
                L"A packaged ResourceDictionary.Source still resolves after the XAML core starts with a right-to-left (ar-SA) or vertical (mn-Mong-CN) primary app language.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanLoadCustomResourcesFromXaml)
            TEST_METHOD_PROPERTY(L"Description",
                L"Load a Xaml snippet containing custom resources, and verify the values are hooked up correctly")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanLoadCustomResourcesFromComponent)
            TEST_METHOD_PROPERTY(L"Description",
                L"Load a component containing custom resources, and verify the values are hooked up correctly")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanLoadCustomResourceOnRootElement)
            TEST_METHOD_PROPERTY(L"Description",
                L"Regression test for bug 50695292: a markup extension on a property of the root element "
                L"must provide and assign its value instead of failing with E_XAMLPARSEFAILED")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanLoadCustomResourceOnCompiledRootElement)
            TEST_METHOD_PROPERTY(L"Description",
                L"Faithful repro for bug 50695292: a markup-compiled x:Class ContentDialog whose root "
                L"sets PrimaryButtonText via {CustomResource} must resolve instead of E_XAMLPARSEFAILED")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPreResolveOfResourcesInTemplate)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies that resources in a template are pre-resolved so that changes to the public dictionary"
                L"don't cause later expansions of the template to change.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCanReplaceGenericXaml)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies that resources are loaded from replacement generic.xaml")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Ignore", L"TRUE")    // DCPP: Test ResourceLoadingIntegrationTests hitting targettype assert
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMissingGenericXamlReplacement)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies that resources are loaded from default generic.xaml when replacement is missing")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIncompleteGenericXamlReplacement)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies that resources are missing when replacement is incomplete")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Ignore", L"TRUE")    // DCPP: Test ResourceLoadingIntegrationTests hitting targettype assert
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EmbeddedDataUsesReadOnlyPriMapping)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that MRT memory buffers expose embedded bytes directly from a read-only PRI mapping")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomResourceTypedValuesRoundTripThroughObjectProperty)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies that Int64, UInt64, Matrix and Matrix3D values provided by a CustomXamlResourceLoader are converted by XAML and read back from an Object-typed property")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomResourceUInt8BoundariesRoundTripThroughObjectProperty)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies zero, an interior value, and the maximum UInt8 provided by a CustomXamlResourceLoader retain their numeric values in an Object-typed property")
        END_TEST_METHOD()
    private:
    };
} } } } } }
