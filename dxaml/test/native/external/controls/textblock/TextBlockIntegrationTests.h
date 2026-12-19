// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once
#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBlock {

    class TextBlockIntegrationTests : public WEX::TestClass<TextBlockIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBlockIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a62e3c8d-69d4-44de-95b5-a62be5062286;57e0de30-efb3-4001-9ccc-b38032fd1974;cbb6c59f-3ce2-4ed3-8eaa-f598566c2755")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySelectingTextWithTouchShowsSelectionFlyout)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that selecting text with touch shows the selection flyout.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMetricsAreStableWhenTextLayoutIsReleased)
            TEST_METHOD_PROPERTY(L"Description", L"With TextBlockReleaseTextLayout, the layout is released once idle and ActualWidth/Height, BaselineOffset and DesiredSize match the retained layout across re-arranges and width changes.")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{TextBlockReleaseTextLayout:true}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIsTextTrimmedWhenTextLayoutIsReleased)
            TEST_METHOD_PROPERTY(L"Description", L"With TextBlockReleaseTextLayout, IsTextTrimmed follows width changes after the layout was released.")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{TextBlockReleaseTextLayout:true}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRightToLeftCharacterRectWhenTextLayoutIsReleased)
            TEST_METHOD_PROPERTY(L"Description", L"With TextBlockReleaseTextLayout, metrics and character rects of a released RTL TextBlock match an identical TextBlock that kept its layout.")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{TextBlockReleaseTextLayout:true}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectionWhenTextLayoutIsReleased)
            TEST_METHOD_PROPERTY(L"Description", L"With TextBlockReleaseTextLayout, enabling selection after the layout was released rebuilds it and selects the full text.")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{TextBlockReleaseTextLayout:true}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHighlighterWhenTextLayoutIsReleased)
            TEST_METHOD_PROPERTY(L"Description", L"With TextBlockReleaseTextLayout, adding and removing a TextHighlighter after the layout was released keeps metrics unchanged.")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{TextBlockReleaseTextLayout:true}")
        END_TEST_METHOD()
    };

} } } } } }
