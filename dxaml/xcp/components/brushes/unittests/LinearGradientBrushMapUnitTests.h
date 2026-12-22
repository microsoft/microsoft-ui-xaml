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
        TEST_METHOD_PROPERTY(L"Description", L"Elements with the same size share one WUC brush and each other size gets its own; ReleaseDCompResources frees the brushes no element holds.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateBrushesOfOldSizesAreReleased)
        TEST_METHOD_PROPERTY(L"Description", L"An element that gets a new size every frame doesn't keep a WUC brush alive for each size it had.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateFewSizesAreKeptAcrossFrames)
        TEST_METHOD_PROPERTY(L"Description", L"A brush used at only a few sizes keeps all of them, so elements rendered much later still share the brush of their size.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateDroppedBrushStaysAliveOnItsVisual)
        TEST_METHOD_PROPERTY(L"Description", L"When the map drops sizes, brushes still held by visuals stay alive and unchanged; they're freed once their elements go away.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()
};

} } } } } }
