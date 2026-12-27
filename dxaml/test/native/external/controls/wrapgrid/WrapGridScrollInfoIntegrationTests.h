// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace WrapGrid {

    class WrapGridScrollInfoIntegrationTests : public WEX::TestClass<WrapGridScrollInfoIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(WrapGridScrollInfoIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyFractionalOffsetsWithinALine)
            TEST_METHOD_PROPERTY(L"Description", L"WrapGrid.SetVerticalOffset/SetHorizontalOffset keep fractional offsets within a line and clamp offsets past the end of the extent in both orientations, are ignored while the WrapGrid measures, and items wider than the viewport get an unbounded slot when horizontal scrolling is enabled.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyScrollIntoViewOnHorizontallyScrollingWrapGrid)
            TEST_METHOD_PROPERTY(L"Description", L"GridView.ScrollIntoView on a horizontally scrolling WrapGrid brings the item's column to the leading edge (Leading), to the nearest edge when outside the viewport (Default), and does not scroll for a visible item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLoadMoreItemsUsesWrapGridPageSize)
            TEST_METHOD_PROPERTY(L"Description", L"GridView.LoadMoreItemsAsync over an empty WrapGrid requests DataFetchSize pages of rows x columns of ItemWidth x ItemHeight cells, or one item when no item size is known, and the first loaded item is realized at the origin.")
        END_TEST_METHOD()
    };

} } } } } }