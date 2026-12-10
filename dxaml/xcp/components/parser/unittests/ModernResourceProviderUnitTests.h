// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <WexTestClass.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Parser {

    class ModernResourceProviderUnitTests
    {
    public:
        BEGIN_TEST_CLASS(ModernResourceProviderUnitTests)
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_CLASS()

        BEGIN_TEST_METHOD(FrameworkPackageSubcomponentFilesResolveFromFrameworkPri)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FrameworkPackageMissFallsBackToAppPri)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NonFrameworkAndNamedMapResourcesSkipFrameworkPri)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelfContainedUsesAppPriDirectly)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GetPropertyBagRoutesFrameworkResourcesAndFallsBackToAppPri)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NamedFrameworkResourceMapResolvesFromFrameworkPriWhileIsolatingOtherMaps)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CbsFrameworkPackageResolvesNonCbsNamedResourceMapWhileIsolatingOtherMaps)
        END_TEST_METHOD()
    };

} } } } }
