// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ItemsPresenterLogicalScrollPaddingIntegrationTests : public WEX::TestClass<ItemsPresenterLogicalScrollPaddingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsPresenterLogicalScrollPaddingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerticalLineScrollOverHorizontalVirtualizingStackPanelUsesPixelDelta)
            TEST_METHOD_PROPERTY(L"Description", L"Over a horizontal (logically scrolled) VirtualizingStackPanel, vertical line scrolls move by a constant small pixel step (not by items), are clamped at both ends of the pixel range and leave the horizontal offset unchanged.")
        END_TEST_METHOD()
    };

} } } } } }
