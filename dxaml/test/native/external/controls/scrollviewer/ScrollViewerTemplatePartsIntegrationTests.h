// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerTemplatePartsIntegrationTests : public WEX::TestClass<ScrollViewerTemplatePartsIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerTemplatePartsIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ValidateCanContentRenderOutsideBoundsAppliedAtTemplateTime)
            TEST_METHOD_PROPERTY(L"Description", L"CanContentRenderOutsideBounds set before the template is applied is copied to the template's ScrollContentPresenter; the default value stays false.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateIndicatorStateStoryboardsInCustomTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"A custom template with storyboards on all scrolling indicator states cycles NoIndicator -> MouseIndicator -> NoIndicator on mouse moves, and a later keyboard scroll shows TouchIndicator; with animations disabled, hovering a scroll bar shows the separator without animation and a disabled ScrollViewer collapses it. Skipped when Windows 'Always show scrollbars' is on (UISettings.AutoHideScrollBars false).")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateAutoScrollBarsInNonOverlayTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"With Auto scroll bars in a template where the bars take layout space, a bar that shrinks the viewport below the content makes the other bar visible too (pixel scroll info, and vertical and horizontal logical scroll info); content that still fits keeps the other bar collapsed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateIndicatorsHideAfterRetemplating)
            TEST_METHOD_PROPERTY(L"Description", L"Scrolling programmatically shows the scrolling indicator of the default template, which hides again; after switching its template, while it is out of the tree, to a custom template with indicator states and back to the default template, scrolling still shows an indicator that hides again; with animations disabled, a newly applied default template keeps the indicator for its 0.5 s hide delay. Skipped when Windows 'Always show scrollbars' is on (UISettings.AutoHideScrollBars false).")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }
