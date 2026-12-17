// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerManipulationStateIntegrationTests : public WEX::TestClass<ScrollViewerManipulationStateIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerManipulationStateIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ScrollAndZoomModeChangesDuringAnimatedChangeViewApplyAfterCompletion)
            TEST_METHOD_PROPERTY(L"Description", L"A ZoomToFactor call during an animated ChangeView wins; disabling the scroll and zoom modes during one lets it complete, after which keyboard, wheel and vertical Thumb drags no longer scroll while programmatic view changes still apply.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CtrlWheelZoomWithDisabledVerticalScrollBarRestoresVerticalOffset)
            TEST_METHOD_PROPERTY(L"Description", L"A Ctrl+wheel zoom about an off-center point in a ScrollViewer whose vertical ScrollBar is Disabled zooms in and scrolls horizontally but leaves the vertical offset at 0.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CtrlWheelZoomOnHorizontalVirtualizedListKeepsValidOffset)
            TEST_METHOD_PROPERTY(L"Description", L"A Ctrl+wheel zoom-in on a horizontally virtualized ListBox keeps the horizontal offset within the scrollable range and keeps the item under the pointer under it, scaled by the zoom factor.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ViewportWidenedDuringAnimatedChangeViewKeepsAnimationTarget)
            TEST_METHOD_PROPERTY(L"Description", L"Widening a ScrollViewer while an animated vertical ChangeView runs lets the animation land on its target, keeps the horizontal offset at 0 and reports the new viewport and scrollable widths.")
        END_TEST_METHOD()
    };

} } } } } }
