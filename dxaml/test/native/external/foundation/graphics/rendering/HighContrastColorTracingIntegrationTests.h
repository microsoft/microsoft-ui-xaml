// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class HighContrastColorTracingIntegrationTests : public WEX::TestClass<HighContrastColorTracingIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(HighContrastColorTracingIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        // The tracing session and the high contrast theme are process-wide.
        TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(HighContrastBlackTracesMarkupColorsThatAreNotSystemColors)
        TEST_METHOD_PROPERTY(L"Description", L"With the High Contrast Black theme, markup that gives a control or panel a visible background or foreground color that the theme does not use is reported in a trace event that carries the color.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(HighContrastWhiteTracesMarkupColorsThatAreNotSystemColors)
        TEST_METHOD_PROPERTY(L"Description", L"With the High Contrast White theme, markup that gives a control or panel a visible background or foreground color that the theme does not use is reported in a trace event that carries the color.")
    END_TEST_METHOD()
};

} } } } } }
