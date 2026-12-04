// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseItem {

    // With the rounded ListViewItem chrome turned off (theme resource ListViewBaseItemRoundedChromeEnabled = False),
    // the item chrome plays the classic pointer-down "tilt" theme animation on the item content when the item is
    // pressed, and the pointer-up animation when it returns to rest.
    class ListViewItemPressedTiltIntegrationTests : public WEX::TestClass<ListViewItemPressedTiltIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ListViewItemPressedTiltIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(PressedStateTiltsContentWithoutRoundedChrome)
            TEST_METHOD_PROPERTY(L"Description", L"Without rounded chrome, entering the Pressed state applies the pointer-down tilt (plane projection and scale transform) to the item content, and returning to Normal brings it back to rest without changing the item layout.")
        END_TEST_METHOD()
    };

} } } } } }
