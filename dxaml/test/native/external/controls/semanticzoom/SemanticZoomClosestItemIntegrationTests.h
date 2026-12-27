// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SemanticZoom {

    class SemanticZoomClosestItemIntegrationTests : public WEX::TestClass<SemanticZoomClosestItemIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SemanticZoomClosestItemIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyCtrlWheelZoomOutPicksClosestItemOnNonLookupPanel)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+mouse-wheel zoom out of a ListView whose items panel is a Canvas reports, as the source item, the item whose arranged bounds are closest to the pointer (inside, straight-line gap and diagonal corner cases).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCtrlWheelZoomOutClosestItemDistanceCases)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+mouse-wheel zoom out on a Canvas items panel picks the closest item when the pointer is exactly on an item's left edge, half a pixel from another item, or between items of very different sizes (vertical gap, horizontal gap and corner).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
