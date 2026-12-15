// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarView {

    class CalendarViewChromeCoverageIntegrationTests : public WEX::TestClass<CalendarViewChromeCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CalendarViewChromeCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"3b8f6d21-7c4e-4a95-9e0d-61f2a7c3b548")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRoundedChromeHoverBrushesFollowItemState)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that hovering normal, selected, blackout, out-of-scope and today day items with the mouse applies the CalendarView hover brushes of that state to the item chrome, and that moving the mouse away restores the non-hover brushes; without a CalendarItemBorderBrush the item border appears only while hovered.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRoundedChromePressedBrushesForTodayAndOutOfScopeItems)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that holding the mouse button down on the today item and on an out-of-scope item applies the pressed background and foreground brushes, that releasing it selects the item and removes the pressed brushes, and that pressing the selected item applies the selected pressed foreground and border brushes over the pressed background.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRoundedChromeTodayItemDecorations)
            TEST_METHOD_PROPERTY(L"Description", L"Verify the rounded today item decorations: the inner border created when today is selected (brush, margin and corner radius reduced by the item border thickness, clamped to 0 on the side whose border is thicker than the radius), its removal on deselection, the today blackout foreground and the blackout strikethrough brushes, and the disabled brushes: today foreground and selected disabled border of a disabled today, disabled item background of other days, and selected disabled foreground and border of a disabled selected day, which become the disabled foreground and item border when the day is made blackout (its selection is removed).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGroupLabelFollowsFirstOfMonthLabelProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that changing FirstOfMonthLabelFontSize, HorizontalFirstOfMonthLabelAlignment and FirstOfMonthLabelMargin after load updates the first-of-month label text and leaves the day number text unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyChromeLayoutRoundingAtFractionalScale)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that at a 1.5 rasterization scale the day item text margin, the item border thickness and the today+selected inner border margin are rounded to whole physical pixels.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySquareChromeTextForegroundAndOpacityByState)
            TEST_METHOD_PROPERTY(L"Description", L"Verify the day number foreground brush priority (disabled, today, blackout, selected, pressed, out-of-scope, normal) and the dimmed today+blackout text of the square (non-rounded) item chrome, that a selected item that becomes blackout loses its selection and uses the blackout foreground and a blackout date cannot be selected (so blackout and selected never apply together), and that a brush the app cleared stays cleared.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySquareChromeRendersBackgroundsAndBorders)
            TEST_METHOD_PROPERTY(L"Description", L"Verify the rendered backgrounds and borders of the square (non-rounded) item chrome: state backgrounds, the item's own Background, the item border, the selected border, the position and width of the today+selected inner border on every side, the day numbers drawn over the backgrounds, and a missing item background.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySquareChromeTodayPointerBorders)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that the square (non-rounded) today item renders no border at rest and the today hover and today pressed border brushes while the mouse hovers and presses it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyChromeFocusVisualsHonorFocusVisualKind)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that with FocusVisualKind DottedLine a keyboard-focused square day item renders the dotted focus border instead of its item border and gives it back when focus moves (on today, CalendarItemBackground dashes), and that with HighVisibility the system focus rectangle surrounds the focused item and its secondary ring takes the selected border brush of a selected item.")
        END_TEST_METHOD()

    private:
    };

} } } } } }
