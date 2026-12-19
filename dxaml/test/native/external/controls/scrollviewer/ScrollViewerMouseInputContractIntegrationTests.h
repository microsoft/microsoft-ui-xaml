// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerMouseInputContractIntegrationTests : public WEX::TestClass<ScrollViewerMouseInputContractIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerMouseInputContractIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ValidateDeferredScrollingWhileDraggingThumbs)
            TEST_METHOD_PROPERTY(L"Description", L"With IsDeferredScrollingEnabled, dragging either ScrollBar thumb leaves the offsets unchanged until the button is released; the release applies the thumb position to that axis only.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateProgrammaticScrollDuringHorizontalThumbDrag)
            TEST_METHOD_PROPERTY(L"Description", L"A programmatic horizontal view change during a horizontal thumb drag is kept and the rest of the drag continues from the new position.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateDisabledScrollModeIgnoresScrollBarRepeatButtons)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollBar line and page buttons do not scroll an axis whose ScrollMode is Disabled; once enabled they scroll by a line and by a viewport.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidatePrivateWheelAndBringIntoViewIgnoreFlags)
            TEST_METHOD_PROPERTY(L"Description", L"IScrollViewerPrivate ArePointerWheelEventsIgnored and IsRequestBringIntoViewIgnored read back what was set and make the ScrollViewer ignore wheel input and bring-into-view requests only while set.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateWheelWithoutScrollInertiaStaysWithinContent)
            TEST_METHOD_PROPERTY(L"Description", L"With IsScrollInertiaEnabled=False, mouse-wheel notches past either end of the content never show what is behind the ScrollViewer, and a notch in the middle scrolls down within the scrollable range (GitHub #9124).")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateWheelWithScrollInertiaStaysWithinContent)
            TEST_METHOD_PROPERTY(L"Description", L"With IsScrollInertiaEnabled=True (default), mouse-wheel notches past either end of the content never show what is behind the ScrollViewer.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateWheelWithoutScrollInertiaFollowsScrollModes)
            TEST_METHOD_PROPERTY(L"Description", L"With IsScrollInertiaEnabled=False, the vertical mouse wheel scrolls horizontally when VerticalScrollMode is Disabled, and does not scroll horizontally-overflowing content when VerticalScrollMode is Enabled, as with DirectManipulation.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }
