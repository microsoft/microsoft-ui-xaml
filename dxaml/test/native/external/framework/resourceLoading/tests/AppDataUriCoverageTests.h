// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ResourceLoading {

    class AppDataUriCoverageTests : public WEX::TestClass<AppDataUriCoverageTests>
    {
    public:
        BEGIN_TEST_CLASS(AppDataUriCoverageTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(LoadComponentResolvesLocalRoamingAndTempAppDataUris)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies that Application.LoadComponent resolves ms-appdata:///local, roaming and temp URIs to the matching "
                L"ApplicationData folder (the same relative path holds different content in each folder), that the authority form "
                L"ms-appdata://<package name>/ is accepted with the exact and an upper-cased package name, and that a repeated "
                L"lookup still resolves.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LoadComponentRejectsForeignHostAndUnknownFolderAppDataUris)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies that Application.LoadComponent fails with the XAML parse error and leaves the component empty for "
                L"ms-appdata URIs with another package's authority, an unknown or empty top-level folder, no path below the "
                L"folder, or a missing file, and that a valid ms-appdata:///local URI still loads afterwards.")
        END_TEST_METHOD()
    };
} } } } } }
