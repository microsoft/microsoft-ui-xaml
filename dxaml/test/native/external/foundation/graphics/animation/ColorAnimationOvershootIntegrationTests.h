// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    class ColorAnimationOvershootIntegrationTests : public WEX::TestClass<ColorAnimationOvershootIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ColorAnimationOvershootIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ColorAnimationOvershootSaturatesChannels)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when a BackEase makes a ColorAnimation overshoot before its start (EaseIn) or past its end (EaseOut), each channel is extrapolated beyond its From/To value and saturates at 0 or 255, and that the animation ends exactly at its To color.")
        END_TEST_METHOD()
    };

} } } } } }
