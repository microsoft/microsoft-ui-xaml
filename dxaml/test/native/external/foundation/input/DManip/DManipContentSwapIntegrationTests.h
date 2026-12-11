// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft::UI::Xaml::Tests::Foundation::Input {

//
// A ScrollViewer's content changes while a mouse-wheel DirectManipulation animation is running: the content is
// either swapped for another one, or removed and restored before the next frame (so the DirectManipulation viewport
// is reused instead of being unregistered).
//
class DManipContentSwapIntegrationTests : public WEX::TestClass<DManipContentSwapIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(DManipContentSwapIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(SwapContentDuringMouseWheelScrollAppliesNewSnapPoints)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that when a ScrollViewer with mandatory snap points gets new content during a mouse-wheel scroll animation, the scroll ends on a snap point of the new content (70-pixel items) rather than of the old one (90-pixel items), with the new content's extent.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ContentRemovedAndRestoredDuringWheelScroll)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that removing and restoring a ScrollViewer's content during a mouse-wheel scroll animation keeps the same content and extent and cancels the in-flight scroll at the offset reached (one final ViewChanged, short of the uninterrupted notch), and that afterwards a programmatic view change and a mouse-wheel notch behave exactly as before.")
    END_TEST_METHOD()
};

}
