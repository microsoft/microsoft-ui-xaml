// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    class CoreServicesRenderingIntegrationTests : public WEX::TestClass<CoreServicesRenderingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CoreServicesRenderingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            // High contrast, device loss and the process-wide VSIS tile cache are global state.
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(OffscreenTilesAboveCacheBudgetAreDiscardedAndRequestedAgain)
            TEST_METHOD_PROPERTY(L"Description", L"A VirtualSurfaceImageSource whose drawn off-screen content is small keeps it when scrolled into view, while a much larger one has discarded part of it and asks the app to redraw it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OldestOffscreenTilesAreDiscardedFirstOverCacheBudget)
            TEST_METHOD_PROPERTY(L"Description", L"When drawing 2 new off-screen VirtualSurfaceImageSource tiles takes the off-screen tile cache 2 tiles over its 16 MiB budget, the 2 oldest off-screen tiles are discarded and requested again when scrolled into view, while the 2 newest are kept and not requested.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RevealingUndrawnAreaRequestsHighPriorityUpdates)
            TEST_METHOD_PROPERTY(L"Description", L"After a scroll, a VirtualSurfaceImageSource with outstanding undrawn area first requests only the area at and ahead of the new view and requests the prefetch area behind the motion in a later callback; without outstanding area the first request already contains it. After a RenderTransform move the later request also arrives without any harness-driven frame while the app draws only the visible part.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HyperlinkButtonTextUsesHotlightColorOnHighContrastBackplate)
            TEST_METHOD_PROPERTY(L"Description", L"In high contrast with HighContrastAdjustment=Auto, HyperlinkButton text is drawn in the system Hotlight color and plain text in WindowText on the backplate, ignoring the app foreground; with HighContrastAdjustment=None the app foreground stays.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HighContrastSystemBrushesRecoverAfterDeviceLost)
            TEST_METHOD_PROPERTY(L"Description", L"High contrast backplate text (plain text on the Window color, selected text on Highlight, text of a disabled control in GrayText, HyperlinkButton text in Hotlight) renders with exactly the same system-color pixels before and after a simulated device loss.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SharedBitmapImageDecodesAtLargestRenderSize)
            TEST_METHOD_PROPERTY(L"Description", L"A BitmapImage shown by a small and a large Image in the same frame is decoded for the larger render size, whichever Image comes first in the tree, also when both are rendered in every capture.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PerXamlRootBrushReplacesSingletonCompositionBrush)
            TEST_METHOD_PROPERTY(L"Description", L"Test hooks Set/GetBrushForXamlRoot: a XamlCompositionBrushBase renders the composition brush registered for the element's XamlRoot instead of its own, and only that brush instance is affected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ApplyElevationSetsTieredDepthAndThemeShadow)
            TEST_METHOD_PROPERTY(L"Description", L"Test hook ApplyElevationEffect raises an element in Z (a deeper level strictly higher, the same level the same Z whatever the previous Z), keeps its X/Y translation and attaches a ThemeShadow; level 0 equals the elevation the product gives an open Flyout's presenter root.")
        END_TEST_METHOD()

                    BEGIN_TEST_METHOD(DottedLineHyperlinkFocusRectIsRenderedWithItsTextBlock)
                        TEST_METHOD_PROPERTY(L"Description", L"With Application.FocusVisualKind DottedLine, a keyboard-focused Hyperlink's focus rectangle is rendered as extra visuals of its TextBlock, which go away when focus moves to a pointer-focused Button.")
                    END_TEST_METHOD()
    };

} } } } } }