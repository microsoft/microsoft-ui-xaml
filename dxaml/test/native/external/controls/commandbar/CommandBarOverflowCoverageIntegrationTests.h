// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace CommandBar {

    // CommandBar overflow templates, focus navigation, dynamic overflow ordering and private menu contracts.
    class CommandBarOverflowCoverageIntegrationTests : public WEX::TestClass<CommandBarOverflowCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CommandBarOverflowCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRetemplatedOverflowShadowTargetsAppliedAndCleared)
            TEST_METHOD_PROPERTY(L"Description", L"A re-templated CommandBar puts the overflow shadow on SecondaryItemsControlShadowWrapper when present (removing it on close), otherwise on OverflowContentRoot unless OuterOverflowContentRoot exists, and its overflow arrow-key handling follows each new template.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWideOverflowAlignsToWindowEdge)
            TEST_METHOD_PROPERTY(L"Description", L"An overflow wider than its narrow CommandBar is aligned with the bar's left edge when that fits in the window, and with the window's left edge when it does not.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLocalTabNavigationOverflowTabsWithinAndExitsStickyBar)
            TEST_METHOD_PROPERTY(L"Description", L"With TabNavigation=Local on the overflow presenter of a sticky open CommandBar, Shift+Tab into the bar lands on the last overflow item, Tab and Shift+Tab move item by item inside the overflow, Tab from the last item leaves the bar while it stays open, and afterwards Tab from MoreButton of the reopened bar enters the overflow at its first item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyArrowKeysStopAtCommandBarFocusBoundaries)
            TEST_METHOD_PROPERTY(L"Description", L"Arrow keys do not move focus out of the CommandBar content area or past the bar ends, Alt+arrow keys are ignored, Down opens the overflow without moving focus when the overflow presenter has no named ItemsPresenter, and a bar without MoreButton ignores Down.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrivateMenuParentAndCurrentBottomCommandBarContracts)
            TEST_METHOD_PROPERTY(L"Description", L"A CommandBar is a root menu (no parent menu, setting one fails) that closes through IMenu.Close, and GetCurrentBottomCommandBar reports the page's bottom CommandBar only while it is open.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOrderedDynamicOverflowMovesSeparatorRunsAndRestores)
            TEST_METHOD_PROPERTY(L"Description", L"With DynamicOverflowOrder, commands move to the overflow in order, a moving command takes one separator of each adjacent separator pair out of the primary commands, a first command takes its trailing separator, and widening restores the original primary commands.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySecondaryPositionAndSizeOfSetSkipCollapsedCommands)
            TEST_METHOD_PROPERTY(L"Description", L"UI Automation position and size of set of overflow commands ignore collapsed secondary commands, and a collapsed command reports neither.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEscapeFromHyperlinkInOverflowMovesKeyboardFocusToMoreButton)
            TEST_METHOD_PROPERTY(L"Description", L"Escape while a Hyperlink inside the overflow of a sticky CommandBar has focus keeps the bar open and moves focus to MoreButton with the Hyperlink's focus state: Keyboard after keyboard focus, Pointer after a mouse click.")
        END_TEST_METHOD()
    };

} } } } } }