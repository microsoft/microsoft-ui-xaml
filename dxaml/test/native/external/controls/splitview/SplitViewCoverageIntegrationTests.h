// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SplitView {

    class SplitViewCoverageIntegrationTests : public WEX::TestClass<SplitViewCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SplitViewCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(BackButtonPressClosesOnlyLightDismissPane)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a back-button press closes an open Overlay/CompactOverlay pane, is handled and raises PaneClosing/PaneClosed once, while for an open Inline/CompactInline pane or a closed pane it is not handled and changes nothing.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PaneBackgroundAndDependencyPropertyIdentifiers)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the SplitView dependency property identifiers, that PaneBackground round-trips with GetValue/SetValue/ClearValue and reaches the pane, and that typed Content, Pane, OpenPaneLength, PanePlacement, LightDismissOverlayMode and TemplateSettings match GetValue.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RetemplatingAfterPaneOpenKeepsPaneEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that after the pane was opened once, re-templating (with and without a DisplayModeStates group) still raises PaneOpened and PaneClosed once per open/close.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NewTemplateShowsPaneAndContent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a SplitView shows its Pane and Content after it got another Template, its default template back and a Style with another Template.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NewTemplateOutsideOfTreeShowsPaneAndContent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a SplitView that got another Template while it was not in the tree shows its Pane and Content when it's back.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OldTemplateThatStaysAliveGivesPaneBack)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the Borders of a replaced template give the Pane and the Content back and don't take the next Pane, although the app still holds them.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PaneSetRightAfterNewTemplateIsShown)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Pane and a Content that are set after another Template, but before the next layout pass, are shown by the new template.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NewTemplateGetsPaneBackFromSplitViewInOldTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a SplitView shows its Pane and Content after another Template when the old template handed them on to a SplitView inside of it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OuterDismissLayerTracksSplitViewEdges)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that after an Overlay SplitView is moved to touch some window edges, a click on a pane button where the old outside area was reaches the button and keeps the pane open, while a click in the remaining outside area light-dismisses the pane.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }