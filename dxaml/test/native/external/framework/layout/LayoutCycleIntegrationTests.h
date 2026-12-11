// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

    class LayoutCycleIntegrationTests : public WEX::TestClass<LayoutCycleIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(LayoutCycleIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySizeChangedLayoutCycleFailsUpdateLayout)
            TEST_METHOD_PROPERTY(L"Description", L"A SizeChanged handler that keeps resizing its element makes UIElement.UpdateLayout fail with a layout cycle error after the iteration budget; layout converges once the handler stops.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLayoutUpdatedLayoutCycleFailsUpdateLayout)
            TEST_METHOD_PROPERTY(L"Description", L"A LayoutUpdated handler that keeps invalidating layout makes UIElement.UpdateLayout fail with a layout cycle error; layout converges once the handler stops.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEffectiveViewportLayoutCycleFailsUpdateLayout)
            TEST_METHOD_PROPERTY(L"Description", L"An EffectiveViewportChanged handler that keeps moving its element makes UIElement.UpdateLayout fail with a layout cycle error; layout converges once the handler stops.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLayoutConvergingInWarningWindowSucceeds)
            TEST_METHOD_PROPERTY(L"Description", L"Layout that converges in the very last layout iterations succeeds, while one more invalidation fails with a layout cycle error.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidationInsideWarningWindowStoresContexts)
            TEST_METHOD_PROPERTY(L"Description", L"During a layout cycle, invalidating the measure or the arrange of a measured Canvas child stores more layout cycle warning contexts than the same cycle invalidating a never-measured Canvas child; every cycle makes UIElement.UpdateLayout fail with a layout cycle error and layout converges once the handler is disarmed.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Layout
