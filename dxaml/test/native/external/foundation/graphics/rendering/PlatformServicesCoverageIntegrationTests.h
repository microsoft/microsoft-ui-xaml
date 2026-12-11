// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class PlatformServicesCoverageIntegrationTests : public WEX::TestClass<PlatformServicesCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(PlatformServicesCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(ClearingAllFeatureOverridesRestoresEveryDefault)
        TEST_METHOD_PROPERTY(L"Description", L"Overrides of runtime features take effect until all feature overrides are cleared; after that every feature, including the last one defined, reports its default again, whether it is enabled or disabled by default.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ClearingFeatureOverridesRestoresTheDefaultPerfOptInBehavior)
        TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{IconNoGridOptimization:false}")
        TEST_METHOD_PROPERTY(L"Description", L"A FontIcon is built with or without its wrapper Grid depending on the perf opt-in feature: the way its default state builds it, the other way while an override sets the opposite state, and the default way again after all overrides are cleared, even if the feature value was read in between.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(DecodedImageKeepsItsPixelsAcrossSuspendAndResume)
        TEST_METHOD_PROPERTY(L"Description", L"A BitmapImage that was decoded from a stream and is not in the tree keeps its pixels when the app is suspended with resource offering and resumed, and renders them afterwards.")
    END_TEST_METHOD()
};

} } } } } }
