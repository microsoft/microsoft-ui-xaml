// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <WexTestClass.h>

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Brushes {

class LinearGradientBrushMapUnitTests : public WEX::TestClass<LinearGradientBrushMapUnitTests>
{
public:
    BEGIN_TEST_CLASS(LinearGradientBrushMapUnitTests)
    END_TEST_CLASS()

    BEGIN_TEST_METHOD(ValidateBrushIsSharedBySameSize)
        TEST_METHOD_PROPERTY(L"Description", L"Elements with the same size share one WUC brush, in the same frame and in the next one; each other size gets its own.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateBrushesOfOldSizesAreReleased)
        TEST_METHOD_PROPERTY(L"Description", L"An element that gets a new size every frame doesn't keep a WUC brush alive for each size it had.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateBrushInUseIsSharedAcrossFrames)
        TEST_METHOD_PROPERTY(L"Description", L"A brush that an element still uses stays shared with new elements of its size after other sizes render, and a brush no element uses is dropped.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()
};

} } } } } }
