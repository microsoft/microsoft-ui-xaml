// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseItem {

    // ListViewItemPresenter chrome: drag overlays, placeholders, selection indicator and border updates, check glyph
    // brushes, the non-rounded (old style) chrome and the rounded-chrome runtime overrides.
    class ListViewItemChromeCoverageIntegrationTests : public WEX::TestClass<ListViewItemChromeCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ListViewItemChromeCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(MultipleDragStatesShowItemCountOverlay)
            TEST_METHOD_PROPERTY(L"Description", L"In extended selection, MultipleDraggingPrimary (ListView) and MultipleReorderingPrimary (GridView) add the check box border that hosts the item-count overlay: visible, unclipped, with background and border brushes, centered with a 2px border for GridView items and not centered for ListView items; a MultipleDraggingSecondary ListView item gets no overlay.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PlaceholderDragStatesKeepOrRemoveCheckBox)
            TEST_METHOD_PROPERTY(L"Description", L"Dragged and reordered placeholders keep the check box border when multi-select is enabled and, in extended selection, remove the check box border that a multi-item drag added.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelectionIndicatorFollowsRuntimeBrushAndCornerRadiusChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Changing SelectionIndicatorBrush, SelectionIndicatorPointerOverBrush and SelectionIndicatorCornerRadius on a selected item's presenter updates the existing selection indicator.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelectionIndicatorUsesDisabledBrushWhileListDisabled)
            TEST_METHOD_PROPERTY(L"Description", L"A selected item's indicator uses SelectionIndicatorDisabledBrush while the ListView is disabled and the regular brush again once it is enabled.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SmallItemsClampSelectionIndicatorHeight)
            TEST_METHOD_PROPERTY(L"Description", L"The selection indicator is as tall as an item of 16px or less, 16px for items up to 56px and the item height minus 40px for taller items.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GridViewSelectedBorderThicknessAndCornerRadiusUpdateBorders)
            TEST_METHOD_PROPERTY(L"Description", L"For a selected GridView item, changing SelectedBorderThickness and CornerRadius on the presenter updates the outer selection border, and the inner border follows the thickness change.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GridViewSelectedBorderBrushOpacityControlsBorderNesting)
            TEST_METHOD_PROPERTY(L"Description", L"The inner selection border is hosted inside the outer border only while SelectedBorderBrush is opaque: opaque solid and opaque gradient brushes nest it, translucent solid, translucent gradient and image brushes do not.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MultiSelectGlyphFollowsCheckAndCheckDisabledBrushes)
            TEST_METHOD_PROPERTY(L"Description", L"With rounded chrome, the multi-select check glyph of a selected item follows runtime CheckBrush changes, uses CheckPressedBrush in PressedSelected and CheckDisabledBrush while disabled.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OldStyleListViewItemChromeStates)
            TEST_METHOD_PROPERTY(L"Description", L"With rounded chrome disabled through ListViewBaseItemRoundedChromeEnabled, a ListView item's check box has a 2px CheckBoxBrush border that takes SelectedForeground when selected, the selected background is drawn under the content and the disabled opacity is applied to the item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OldStyleGridViewItemOverlayCheckBox)
            TEST_METHOD_PROPERTY(L"Description", L"With rounded chrome disabled, a GridView item's overlay check box sits at the top-right with a 0,2,2,0 margin and no border, using CheckBoxBrush unselected and SelectedBackground selected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RoundedChromeRuntimeFeatureOverrides)
            TEST_METHOD_PROPERTY(L"Description", L"ForceRoundedListViewBaseItemChrome makes the chrome rounded although the theme resource disables it (an all-zero CheckBoxCornerRadius uses the default radius, a non-zero one is kept); DenyRoundedListViewBaseItemChrome wins over Force.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RoundedGridViewItemOuterBorderFollowsPointerOverAndDisabledStates)
            TEST_METHOD_PROPERTY(L"Description", L"A rounded GridView item's outer border uses the selected pointer-over brush and SelectedBorderThickness in PointerOverSelected, PointerOverBorderBrush with 1px in PointerOver, disappears while disabled, comes back when enabled under the pointer and disappears in Normal.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelectionIndicatorRuntimeFeatureOverrides)
            TEST_METHOD_PROPERTY(L"Description", L"DenySelectionIndicatorVisualEnabled hides the selection indicator although Force and SelectionIndicatorVisualEnabled are set; with rounded chrome forced over the theme resource, an all-zero SelectionIndicatorCornerRadius uses the default radius and a non-zero one is kept.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ChromeBordersSnapToWholePixelsAtFractionalScale)
            TEST_METHOD_PROPERTY(L"Description", L"At a 1.5 rasterization scale the check box border, height and margin, the selection indicator width and margin, the GridView outer and nested inner selection borders and the pointer-over border are whole physical pixels.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OldStyleListViewItemSelectedPointerOverAndPressedBackgrounds)
            TEST_METHOD_PROPERTY(L"Description", L"With rounded chrome disabled and a BackgroundTransition, a selected ListView item is drawn with SelectedBackground, SelectedPointerOverBackground in PointerOverSelected and SelectedPressedBackground in PressedSelected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OldStyleGridViewItemFrameUsesStateBrushes)
            TEST_METHOD_PROPERTY(L"Description", L"With rounded chrome disabled, a GridView item is framed in PointerOverBackground or PressedBackground (none in Normal); while it has keyboard focus the system focus visual replaces that frame, so the item draws none in PointerOver, PointerOverSelected and PressedSelected, and draws it again once focus moves to another item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DottedLineFocusVisualIsDrawnByItemChrome)
            TEST_METHOD_PROPERTY(L"Description", L"With Application.FocusVisualKind DottedLine, a keyboard-focused ListView or GridView item is framed in FocusBorderBrush and FocusSecondaryBorderBrush (neither when unfocused); a focused GridView item under the pointer keeps only FocusBorderBrush.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemBorderBrushIsDrawnWithRoundedCorners)
            TEST_METHOD_PROPERTY(L"Description", L"GitHub #6595, at 100% and at 125% right-to-left: a ListView or GridView item's BorderBrush and BorderThickness are drawn along all four edges when the item presenter's CornerRadius is 4 (the default templates' value) and when it is 0; a runtime BorderBrush change, a 1px border, BorderThickness 0, a null BorderBrush and CornerRadius 4->0 are drawn as expected; the inner corner pixels of a 1px border stay empty (continuous rounded outline tracked separately).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RoundedItemBorderMatchesSquareItemInStates)
            TEST_METHOD_PROPERTY(L"Description", L"For ListView and GridView items with a 3px BorderBrush, the item whose presenter has CornerRadius 4 shows the same edge pixels as the item whose presenter has CornerRadius 0 in Normal, PointerOver, Selected and PointerOverSelected (opaque pointer-over and selected backplates, a GridView selection frame), and shows the item border in Normal.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RoundedItemBorderMatchesSquareItemAcrossDragStates)
            TEST_METHOD_PROPERTY(L"Description", L"For ListView and GridView items with an alpha-128 red border, CornerRadius 4 edge pixels match the CornerRadius 0 oracle through Dragging, Reordering, MultipleDraggingPrimary, DraggedPlaceholder, MultipleReorderingPrimary and ReorderedPlaceholder; every return to NotDragging restores the initial square item's border pixels.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RoundedItemPresenterDrawsOnlyItemBorderOverContent)
            TEST_METHOD_PROPERTY(L"Description", L"For a ListView or GridView item whose presenter has CornerRadius 4, the item BorderBrush is drawn while dotted-line focus, the data placeholder fill and the reveal border stay undrawn as on main, and hit-testing at the item's edge and corner is the same with and without a BorderBrush.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemBorderBrushIsDrawnWithGridViewItemPresenter)
            TEST_METHOD_PROPERTY(L"Description", L"A ListView or GridView item whose template uses a GridViewItemPresenter with CornerRadius 4 draws its BorderBrush along all four edges, clipped at the rounded corners.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemBorderBrushIsDrawnAfterRetemplate)
            TEST_METHOD_PROPERTY(L"Description", L"A ListViewItem or GridViewItem outside a list, shown with a rounded ListViewItemPresenter, re-templated to a template without an item presenter and back, keeps its BorderBrush drawn along its edges, including a BorderBrush changed in between.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GradientBottomOnlyBorderMatchesSquareItemWithMixedCorners)
            TEST_METHOD_PROPERTY(L"Description", L"At 100% and 125% scale, a GridView item with a 1px bottom-only alpha-128 linear-gradient border and presenter CornerRadius 0,0,8,8 matches the CornerRadius 0 oracle at three straight bottom-edge positions, while the top, left and right edges remain transparent.")
        END_TEST_METHOD()
    };

} } } } } }
