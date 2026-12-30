// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.UI;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Windows.Foundation;

using AccessibilitySettings = global::Windows.UI.ViewManagement.AccessibilitySettings;
using UISettings = global::Windows.UI.ViewManagement.UISettings;
using UIElementType = global::Windows.UI.ViewManagement.UIElementType;
using WinColor = global::Windows.UI.Color;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Behavior of the InkToolbar itself: its Children collection, tool/menu/toggle activation through the button
    // automation peers, the tool, eraser and stencil dropdowns, the target InkCanvas/InkPresenter and the visual
    // states of InkToolbar toggle buttons.
    //
    // Verify does not throw in MUXControlsTestApp, so every lookup that later code dereferences is followed by a
    // null check that stops the step.
    [TestClass]
    public class InkToolbarCoreBehaviorTests : ApiTestBase
    {
        private const int E_INVALIDARG = unchecked((int)0x80070057);

        // Children: inserts, removals, replacements and Clear register and unregister exactly the affected buttons,
        // keep entries that are not buttons out of the toolbar, and keep each later index pointing at the right entry.
        [TestMethod]
        public void InkToolbarChildrenChangesRegisterAndUnregisterButtons()
        {
            InkToolbarBallpointPenButton ballpoint = null;
            InkToolbarBallpointPenButton secondBallpoint = null;
            InkToolbarPencilButton pencil = null;
            InkToolbarHighlighterButton highlighter = null;
            InkToolbarCustomToolButton customTool = null;
            SolidColorBrush brush = null;

            var toolbar = LoadToolbar(t =>
            {
                ballpoint = new InkToolbarBallpointPenButton();
                secondBallpoint = new InkToolbarBallpointPenButton();
                pencil = new InkToolbarPencilButton();
                highlighter = new InkToolbarHighlighterButton();
                customTool = new InkToolbarCustomToolButton();
                brush = new SolidColorBrush(Colors.Red);

                t.InitialControls = InkToolbarInitialControls.None;
                t.Children.Add(pencil);
                t.Children.Insert(0, ballpoint);
                t.Children.Add(brush);
                t.Children.Add(secondBallpoint);
                t.Children.Add(customTool);
            });
            if (toolbar == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(5, toolbar.Children.Count, "Children should keep every added entry.");
                Verify.AreSame(ballpoint, toolbar.GetToolButton(InkToolbarTool.BallpointPen),
                    "The first ballpoint pen should be registered; the second one is a duplicate.");
                Verify.AreSame(pencil, toolbar.GetToolButton(InkToolbarTool.Pencil), "The pencil should be registered.");
                Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.Highlighter), "No highlighter was added.");
                Verify.AreSame(ballpoint, toolbar.ActiveTool, "The first pen should become the active tool.");
                VerifyPanel(toolbar, new UIElement[] { ballpoint, pencil, customTool }, "After the first layout");
                Verify.IsNull(VisualTreeHelper.GetParent(secondBallpoint), "The duplicate ballpoint pen should not be shown.");

                // Removing the brush (not a button) changes no registration.
                toolbar.Children.RemoveAt(2);
                toolbar.UpdateLayout();
                Verify.AreSame(pencil, toolbar.GetToolButton(InkToolbarTool.Pencil), "Removing a non-button entry should keep the pencil.");
                VerifyPanel(toolbar, new UIElement[] { ballpoint, pencil, customTool }, "After removing the brush");

                // Replacing the pencil (index 1) with a highlighter unregisters the pencil and registers the highlighter.
                toolbar.Children[1] = highlighter;
                toolbar.UpdateLayout();
                Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.Pencil), "The replaced pencil should be unregistered.");
                Verify.AreSame(highlighter, toolbar.GetToolButton(InkToolbarTool.Highlighter), "The replacement highlighter should be registered.");
                VerifyPanel(toolbar, new UIElement[] { ballpoint, highlighter, customTool }, "After replacing the pencil");
                Verify.IsNull(VisualTreeHelper.GetParent(pencil), "The replaced pencil should no longer be shown.");

                // Removing the duplicate (index 2) must not unregister the original ballpoint pen.
                Verify.AreSame(secondBallpoint, toolbar.Children[2], "Children[2] should be the duplicate ballpoint pen.");
                toolbar.Children.RemoveAt(2);
                toolbar.UpdateLayout();
                Verify.AreSame(ballpoint, toolbar.GetToolButton(InkToolbarTool.BallpointPen), "Removing the duplicate should keep the original ballpoint pen.");

                // Replacing the highlighter with something that is not a button only unregisters the highlighter.
                toolbar.Children[1] = new SolidColorBrush(Colors.Blue);
                toolbar.UpdateLayout();
                Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.Highlighter), "The highlighter replaced by a brush should be unregistered.");
                VerifyPanel(toolbar, new UIElement[] { ballpoint, customTool }, "After replacing the highlighter with a brush");

                // Children is now [ballpoint, brush, customTool]. Inserting in the middle and then removing the entry after
                // it must remove that entry (the brush), not the inserted pencil.
                toolbar.Children.Insert(1, pencil);
                toolbar.Children.RemoveAt(2);
                toolbar.UpdateLayout();
                Verify.AreEqual(3, toolbar.Children.Count, "Children should be [ballpoint, pencil, customTool].");
                Verify.AreSame(pencil, toolbar.GetToolButton(InkToolbarTool.Pencil), "The re-inserted pencil should stay registered.");
                VerifyPanel(toolbar, new UIElement[] { ballpoint, pencil, customTool }, "After re-inserting the pencil");

                Verify.IsTrue(toolbar.Children.Remove(customTool), "Remove(customTool) should succeed.");
                toolbar.UpdateLayout();
                VerifyPanel(toolbar, new UIElement[] { ballpoint, pencil }, "After removing the app tool");

                toolbar.Children.Clear();
                toolbar.UpdateLayout();
                Verify.AreEqual(0, toolbar.Children.Count, "Clear should empty Children.");
                Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.BallpointPen), "Clear should unregister the ballpoint pen.");
                Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.Pencil), "Clear should unregister the pencil.");
                VerifyPanel(toolbar, new UIElement[0], "After Clear");
            });
        }

        // ExpandCollapse.Expand on an inactive tool makes it the active tool and opens its dropdown in one step; a
        // second open reuses the pen settings control created for the first one. Select on an inactive tool (a click)
        // only activates it.
        [TestMethod]
        public void InkToolbarAutomationOpensInactiveToolDropDownAndReusesPenSettings()
        {
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(null, c => canvas = c);
            if (toolbar == null) { return; }

            InkToolbarToolButton ballpoint = null;
            InkToolbarToolButton pencil = null;
            InkToolbarToolButton highlighter = null;
            IExpandCollapseProvider pencilDropDown = null;
            IExpandCollapseProvider highlighterDropDown = null;
            ISelectionItemProvider highlighterSelection = null;
            Flyout pencilFlyout = null;
            Flyout highlighterFlyout = null;
            InkToolbarPenConfigurationControl firstSettings = null;
            int activeToolChanges = 0;
            TypedEventHandler<InkToolbar, object> onActiveToolChanged = (s, e) => activeToolChanges++;
            bool ready = false;

            RunOnUIThread.Execute(() =>
            {
                ballpoint = toolbar.GetToolButton(InkToolbarTool.BallpointPen);
                pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                highlighter = toolbar.GetToolButton(InkToolbarTool.Highlighter);
                Verify.IsNotNull(pencil, "The pencil should be present.");
                Verify.IsNotNull(highlighter, "The highlighter should be present.");
                if (pencil == null || highlighter == null) { return; }
                Verify.AreSame(ballpoint, toolbar.ActiveTool, "The ballpoint pen should be active after load.");

                pencilDropDown = GetExpandCollapse(pencil);
                highlighterDropDown = GetExpandCollapse(highlighter);
                highlighterSelection = GetSelectionItem(highlighter);
                pencilFlyout = FlyoutBase.GetAttachedFlyout(pencil) as Flyout;
                highlighterFlyout = FlyoutBase.GetAttachedFlyout(highlighter) as Flyout;
                Verify.IsNotNull(pencilFlyout, "The pencil should have a dropdown flyout.");
                Verify.IsNotNull(highlighterFlyout, "The highlighter should have a dropdown flyout.");
                ready = pencilDropDown != null && highlighterDropDown != null && highlighterSelection != null &&
                    pencilFlyout != null && highlighterFlyout != null;
                toolbar.ActiveToolChanged += onActiveToolChanged;
            });
            if (!ready) { return; }

            try
            {
                RunAndWaitForFlyout(pencilFlyout, true, "The pencil dropdown", () => pencilDropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(pencil, toolbar.ActiveTool, "Expand on an inactive tool should make it the active tool.");
                    Verify.AreEqual(1, activeToolChanges, "ActiveToolChanged should be raised once.");
                    Verify.AreEqual(ExpandCollapseState.Expanded, pencilDropDown.ExpandCollapseState, "The pencil dropdown should be open.");
                    Verify.IsFalse(pencil.IsExtensionGlyphShown, "The extension glyph should be hidden while the dropdown is open.");
                    Verify.AreEqual(InkInputProcessingMode.Inking, canvas.InkPresenter.InputProcessingConfiguration.Mode,
                        "The pencil should put the target canvas into Inking mode.");
                    firstSettings = pencilFlyout.Content as InkToolbarPenConfigurationControl;
                    Verify.IsNotNull(firstSettings, "The pencil dropdown should show pen settings.");
                    if (firstSettings != null)
                    {
                        Verify.AreSame(pencil, firstSettings.PenButton, "The pen settings should be bound to the pencil.");
                    }
                });

                RunAndWaitForFlyout(pencilFlyout, false, "The pencil dropdown", () => pencilDropDown.Collapse());
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(pencil.IsExtensionGlyphShown, "Closing the dropdown of the active pen should show its extension glyph again.");
                });

                RunAndWaitForFlyout(pencilFlyout, true, "The pencil dropdown", () => pencilDropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(firstSettings, pencilFlyout.Content, "Reopening should reuse the same pen settings control.");
                    if (firstSettings != null)
                    {
                        Verify.AreSame(pencil, firstSettings.PenButton, "The reused pen settings should still be bound to the pencil.");
                    }
                    Verify.AreEqual(1, activeToolChanges, "Reopening the active tool's dropdown should not raise ActiveToolChanged.");
                });
                RunAndWaitForFlyout(pencilFlyout, false, "The pencil dropdown", () => pencilDropDown.Collapse());

                RunOnUIThread.Execute(() =>
                {
                    highlighterSelection.Select();
                    Verify.AreSame(highlighter, toolbar.ActiveTool, "Selecting an inactive tool should make it the active tool.");
                    Verify.AreEqual(2, activeToolChanges, "Selecting the highlighter should raise ActiveToolChanged once.");
                    Verify.IsFalse(highlighterFlyout.IsOpen, "Activating a tool with a click should not open its dropdown.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, highlighterDropDown.ExpandCollapseState, "The highlighter dropdown should stay closed.");
                    Verify.AreEqual(false, pencil.IsChecked, "The previously active pencil should be unchecked.");
                });
            }
            finally
            {
                CloseIfOpen(pencilFlyout);
                CloseIfOpen(highlighterFlyout);
                RunOnUIThread.Execute(() => toolbar.ActiveToolChanged -= onActiveToolChanged);
            }
        }

        // ButtonFlyoutPlacement decides where a tool dropdown opens; an undefined placement value is rejected when the
        // dropdown opens.
        [TestMethod]
        public void InkToolbarButtonFlyoutPlacementSetsDropDownPlacement()
        {
            var toolbar = LoadToolbar(null);
            if (toolbar == null) { return; }

            IExpandCollapseProvider dropDown = null;
            Flyout flyout = null;
            RunOnUIThread.Execute(() =>
            {
                var ballpoint = toolbar.GetToolButton(InkToolbarTool.BallpointPen);
                Verify.AreSame(ballpoint, toolbar.ActiveTool, "The ballpoint pen should be active after load.");
                if (ballpoint == null) { return; }
                dropDown = GetExpandCollapse(ballpoint);
                flyout = FlyoutBase.GetAttachedFlyout(ballpoint) as Flyout;
                Verify.IsNotNull(flyout, "The ballpoint pen should have a dropdown flyout.");
            });
            if (dropDown == null || flyout == null) { return; }

            var cases = new[]
            {
                (InkToolbarButtonFlyoutPlacement.Top, FlyoutPlacementMode.TopEdgeAlignedLeft),
                (InkToolbarButtonFlyoutPlacement.Left, FlyoutPlacementMode.Left),
                (InkToolbarButtonFlyoutPlacement.Right, FlyoutPlacementMode.Right),
                (InkToolbarButtonFlyoutPlacement.Bottom, FlyoutPlacementMode.BottomEdgeAlignedLeft),
                (InkToolbarButtonFlyoutPlacement.Auto, FlyoutPlacementMode.BottomEdgeAlignedLeft),
            };

            try
            {
                foreach (var (placement, expected) in cases)
                {
                    RunOnUIThread.Execute(() => toolbar.ButtonFlyoutPlacement = placement);
                    RunAndWaitForFlyout(flyout, true, $"The dropdown with placement {placement}", () => dropDown.Expand());
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(expected, flyout.Placement, $"ButtonFlyoutPlacement {placement} should open the dropdown at {expected}.");
                    });
                    RunAndWaitForFlyout(flyout, false, $"The dropdown with placement {placement}", () => dropDown.Collapse());
                }

                RunOnUIThread.Execute(() =>
                {
                    toolbar.ButtonFlyoutPlacement = (InkToolbarButtonFlyoutPlacement)42;
                    int hresult = CaptureHResult(() => dropDown.Expand());
                    Verify.AreEqual(E_INVALIDARG, hresult, "Opening a dropdown with an undefined placement should fail with E_INVALIDARG.");
                    Verify.IsFalse(flyout.IsOpen, "A dropdown with an undefined placement should not open.");
                });
            }
            finally
            {
                CloseIfOpen(flyout);
            }
        }

        // App pens and tools show their ConfigurationContent as dropdown. Pen settings in that content (directly or
        // nested) are bound to the app pen; content without pen settings is shown unchanged; a pen or tool without
        // content (or without a flyout) never opens a dropdown.
        [TestMethod]
        public void InkToolbarAppPenAndToolDropDownsShowConfigurationContent()
        {
            InkCanvas canvas = null;
            InkToolbarCustomPenButton directPen = null, nestedPen = null, plainPen = null, emptyPen = null;
            InkToolbarCustomToolButton contentTool = null, emptyTool = null;
            InkToolbarPenConfigurationControl directSettings = null, nestedSettings = null;
            StackPanel nestedContent = null, plainContent = null;
            TextBlock toolContent = null;

            var toolbar = LoadToolbar(t =>
            {
                directSettings = new InkToolbarPenConfigurationControl();
                directPen = new InkToolbarCustomPenButton { ConfigurationContent = directSettings };

                nestedSettings = new InkToolbarPenConfigurationControl();
                nestedContent = new StackPanel();
                nestedContent.Children.Add(new TextBlock { Text = "Nested settings" });
                nestedContent.Children.Add(new Border { Child = nestedSettings });
                nestedPen = new InkToolbarCustomPenButton { ConfigurationContent = nestedContent };

                plainContent = new StackPanel();
                plainContent.Children.Add(new TextBlock { Text = "No pen settings" });
                plainPen = new InkToolbarCustomPenButton { ConfigurationContent = plainContent };

                emptyPen = new InkToolbarCustomPenButton();
                toolContent = new TextBlock { Text = "Tool options" };
                contentTool = new InkToolbarCustomToolButton { ConfigurationContent = toolContent };
                emptyTool = new InkToolbarCustomToolButton();

                foreach (var button in new UIElement[] { directPen, nestedPen, plainPen, emptyPen, contentTool, emptyTool })
                {
                    t.Children.Add(button);
                }
            }, c => canvas = c);
            if (toolbar == null) { return; }

            var openable = new (InkToolbarToolButton Button, UIElement Content, InkToolbarPenConfigurationControl Settings, string Name)[]
            {
                (directPen, directSettings, directSettings, "app pen with pen settings"),
                (nestedPen, nestedContent, nestedSettings, "app pen with nested pen settings"),
                (plainPen, plainContent, null, "app pen without pen settings"),
                (contentTool, toolContent, null, "app tool with content"),
            };

            foreach (var entry in openable)
            {
                IExpandCollapseProvider dropDown = null;
                Flyout flyout = null;
                RunOnUIThread.Execute(() =>
                {
                    dropDown = GetExpandCollapse(entry.Button);
                    flyout = FlyoutBase.GetAttachedFlyout(entry.Button) as Flyout;
                    Verify.IsNotNull(flyout, $"The {entry.Name} should have a dropdown flyout.");
                });
                if (dropDown == null || flyout == null) { return; }

                try
                {
                    RunAndWaitForFlyout(flyout, true, $"The {entry.Name} dropdown", () => dropDown.Expand());
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreSame(entry.Button, toolbar.ActiveTool, $"Expand should make the {entry.Name} the active tool.");
                        Verify.AreSame(entry.Content, flyout.Content, $"The {entry.Name} dropdown should show its ConfigurationContent.");
                        Verify.AreEqual(ExpandCollapseState.Expanded, dropDown.ExpandCollapseState, $"The {entry.Name} dropdown should be open.");
                        Verify.IsFalse(entry.Button.IsExtensionGlyphShown, $"The {entry.Name} should hide its extension glyph while open.");
                        if (entry.Settings != null)
                        {
                            Verify.AreSame(entry.Button, entry.Settings.PenButton, $"The pen settings of the {entry.Name} should be bound to it.");
                        }
                        if (entry.Button == plainPen)
                        {
                            Verify.IsNull(FindDescendant<InkToolbarPenConfigurationControl>(plainContent),
                                "No pen settings should be added to app content that has none.");
                        }
                        if (entry.Button == contentTool)
                        {
                            Verify.AreEqual(InkInputProcessingMode.None, canvas.InkPresenter.InputProcessingConfiguration.Mode,
                                "An app tool should turn off inking on the target canvas.");
                        }
                    });
                    RunAndWaitForFlyout(flyout, false, $"The {entry.Name} dropdown", () => dropDown.Collapse());
                }
                finally
                {
                    CloseIfOpen(flyout);
                }
            }

            // Without content there is no dropdown: the first click activates, the second click opens nothing.
            foreach (var (button, name) in new (InkToolbarToolButton, string)[] { (emptyPen, "app pen without content"), (emptyTool, "app tool without content") })
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(FrameworkElementAutomationPeer.CreatePeerForElement(button).GetPattern(PatternInterface.ExpandCollapse),
                        $"The {name} should not offer a dropdown.");
                    var selection = GetSelectionItem(button);
                    if (selection == null) { return; }
                    selection.Select();
                    Verify.AreSame(button, toolbar.ActiveTool, $"Selecting the {name} should make it the active tool.");
                    selection.Select();
                    Verify.AreSame(button, toolbar.ActiveTool, $"The {name} should stay active.");
                    Verify.IsFalse((FlyoutBase.GetAttachedFlyout(button) as Flyout)?.IsOpen ?? false, $"The {name} should not open its flyout.");
                    Verify.AreEqual(0, VisualTreeHelper.GetOpenPopupsForXamlRoot(toolbar.XamlRoot).Count, $"Clicking the active {name} should open no popup.");
                });
                IdleSynchronizer.Wait();
            }

            // A tool whose flyout the app removed: clicking it while active opens nothing.
            RunOnUIThread.Execute(() =>
            {
                FlyoutBase.SetAttachedFlyout(emptyTool, null);
                var selection = GetSelectionItem(emptyTool);
                if (selection == null) { return; }
                selection.Select();
                Verify.AreSame(emptyTool, toolbar.ActiveTool, "The app tool should stay active.");
                Verify.AreEqual(0, VisualTreeHelper.GetOpenPopupsForXamlRoot(toolbar.XamlRoot).Count, "A tool without a flyout should open no popup.");
            });
        }

        // An eraser with nothing to show in its dropdown (Clear all hidden) is activated by a click and never opens a
        // dropdown, not even when the active eraser is clicked again.
        [TestMethod]
        public void InkToolbarEraserWithoutOptionsNeverOpensDropDown()
        {
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(null, c => canvas = c);
            if (toolbar == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                var eraser = toolbar.GetToolButton(InkToolbarTool.Eraser) as InkToolbarEraserButton;
                Verify.IsNotNull(eraser, "The eraser should be present.");
                if (eraser == null) { return; }
                eraser.IsClearAllVisible = false;
                var flyout = FlyoutBase.GetAttachedFlyout(eraser) as Flyout;
                var selection = GetSelectionItem(eraser);
                if (selection == null) { return; }

                selection.Select();
                Verify.AreSame(eraser, toolbar.ActiveTool, "Selecting the eraser should make it the active tool.");
                Verify.AreEqual(true, eraser.IsChecked, "The active eraser should be checked.");
                Verify.AreEqual(InkInputProcessingMode.Erasing, canvas.InkPresenter.InputProcessingConfiguration.Mode, "The eraser should put the canvas into Erasing mode.");
                Verify.IsFalse(eraser.IsExtensionGlyphShown, "An eraser without options should not show an extension glyph.");
                Verify.AreEqual(0, VisualTreeHelper.GetOpenPopupsForXamlRoot(toolbar.XamlRoot).Count, "Activating the eraser should open no popup.");

                selection.Select();
                Verify.AreSame(eraser, toolbar.ActiveTool, "The eraser should stay active.");
                Verify.IsFalse(flyout?.IsOpen ?? false, "Clicking the active eraser without options should not open its flyout.");
                Verify.AreEqual(0, VisualTreeHelper.GetOpenPopupsForXamlRoot(toolbar.XamlRoot).Count, "Clicking the active eraser without options should open no popup.");
                Verify.IsFalse(eraser.IsExtensionGlyphShown, "The extension glyph should stay hidden.");
                Verify.IsNull(FrameworkElementAutomationPeer.CreatePeerForElement(eraser).GetPattern(PatternInterface.ExpandCollapse),
                    "An eraser without options should not offer a dropdown.");
            });
        }

        // Clear all restores the last pen, raises EraseAllClicked while the strokes still exist (so the app can capture
        // them for undo) and then clears the target canvas.
        [TestMethod]
        public void InkToolbarClearAllRaisesEventBeforeClearingStrokesAndRestoresTool()
        {
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(null, c => canvas = c);
            if (toolbar == null) { return; }

            InkToolbarToolButton pencil = null;
            InkToolbarEraserButton eraser = null;
            int raised = 0;
            object raisedSender = null;
            int strokesWhenRaised = -1;
            InkToolbarToolButton activeWhenRaised = null;
            TypedEventHandler<InkToolbar, object> onEraseAll = (s, e) =>
            {
                raised++;
                raisedSender = s;
                strokesWhenRaised = canvas.InkPresenter.StrokeContainer.GetStrokes().Count;
                activeWhenRaised = s.ActiveTool;
            };

            Flyout flyout = null;
            IExpandCollapseProvider dropDown = null;
            RunOnUIThread.Execute(() =>
            {
                pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                eraser = toolbar.GetToolButton(InkToolbarTool.Eraser) as InkToolbarEraserButton;
                Verify.IsNotNull(pencil, "The pencil should be present.");
                Verify.IsNotNull(eraser, "The eraser should be present.");
                if (pencil == null || eraser == null) { return; }

                AddStrokes(canvas, 2);
                Verify.AreEqual(2, canvas.InkPresenter.StrokeContainer.GetStrokes().Count, "The canvas should hold the two test strokes.");
                toolbar.ActiveTool = pencil;
                toolbar.ActiveTool = eraser;
                flyout = FlyoutBase.GetAttachedFlyout(eraser) as Flyout;
                dropDown = GetExpandCollapse(eraser);
                toolbar.EraseAllClicked += onEraseAll;
            });
            if (flyout == null || dropDown == null) { return; }

            try
            {
                RunAndWaitForFlyout(flyout, true, "The eraser dropdown", () => dropDown.Expand());
                IInvokeProvider clearAll = null;
                InkToolbarFlyoutItem clearAllItem = null;
                RunOnUIThread.Execute(() =>
                {
                    clearAllItem = FindNamed(flyout.Content, "ClearAll") as InkToolbarFlyoutItem;
                    Verify.IsNotNull(clearAllItem, "The eraser dropdown should contain Clear all.");
                    clearAll = clearAllItem == null ? null : GetInvoke(clearAllItem);
                });
                if (clearAll == null) { return; }

                // Restoring the pen changes the active tool, which closes the eraser dropdown.
                RunAndWaitForFlyout(flyout, false, "The eraser dropdown", () => clearAll.Invoke());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, raised, "Clear all should raise EraseAllClicked once.");
                    Verify.AreSame(toolbar, raisedSender, "EraseAllClicked should be raised by the toolbar.");
                    Verify.AreEqual(2, strokesWhenRaised, "EraseAllClicked should be raised before the strokes are cleared.");
                    Verify.AreSame(pencil, activeWhenRaised, "The last pen should be active again when EraseAllClicked is raised.");
                    Verify.AreEqual(0, canvas.InkPresenter.StrokeContainer.GetStrokes().Count, "Clear all should clear the target canvas.");
                    Verify.AreSame(pencil, toolbar.ActiveTool, "Clear all should restore the last non-eraser tool.");
                    Verify.AreEqual(InkInputProcessingMode.Inking, canvas.InkPresenter.InputProcessingConfiguration.Mode, "The restored pen should ink again.");
                    Verify.IsFalse(clearAllItem.IsChecked, "Clear all is an action and should not stay checked.");
                });
            }
            finally
            {
                CloseIfOpen(flyout);
                RunOnUIThread.Execute(() => toolbar.EraseAllClicked -= onEraseAll);
            }
        }

        // Clear all without a target canvas still raises EraseAllClicked; without a previous pen it activates the
        // first pen; and once the eraser has been removed from Children its Clear all item no longer acts.
        [TestMethod]
        public void InkToolbarClearAllFallbacksWithoutRecentToolTargetOrEraser()
        {
            // No target: the event is still raised and the last pen restored.
            var toolbar = LoadToolbar(null, null, withCanvas: false);
            if (toolbar == null) { return; }
            InkToolbarToolButton pencil = null;
            InkToolbarEraserButton eraser = null;
            RunOnUIThread.Execute(() =>
            {
                pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                eraser = toolbar.GetToolButton(InkToolbarTool.Eraser) as InkToolbarEraserButton;
                Verify.IsNotNull(pencil, "The pencil should be present.");
                Verify.IsNotNull(eraser, "The eraser should be present.");
                if (pencil == null || eraser == null) { return; }
                toolbar.ActiveTool = pencil;
                toolbar.ActiveTool = eraser;
            });
            if (pencil == null || eraser == null) { return; }
            int raised = InvokeClearAll(toolbar, eraser);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, raised, "Clear all without a target should still raise EraseAllClicked once.");
                Verify.AreSame(pencil, toolbar.ActiveTool, "Clear all without a target should restore the last pen.");
            });

            // The eraser was active from the start: there is no previous pen, so the first pen becomes active.
            InkToolbarEraserButton firstEraser = null;
            InkToolbarCustomPenButton appPen = null;
            toolbar = LoadToolbar(t =>
            {
                firstEraser = new InkToolbarEraserButton();
                appPen = new InkToolbarCustomPenButton();
                t.InitialControls = InkToolbarInitialControls.None;
                t.Children.Add(firstEraser);
                t.Children.Add(appPen);
                t.ActiveTool = firstEraser;
            }, null, withCanvas: false);
            if (toolbar == null) { return; }
            RunOnUIThread.Execute(() => Verify.AreSame(firstEraser, toolbar.ActiveTool, "The eraser chosen before load should stay active."));
            raised = InvokeClearAll(toolbar, firstEraser);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, raised, "Clear all should raise EraseAllClicked once.");
                Verify.AreSame(appPen, toolbar.ActiveTool, "Without a previous pen, Clear all should activate the first pen.");
            });

            // The eraser is removed from Children after its dropdown was set up: its Clear all item does nothing.
            InkCanvas canvas = null;
            InkToolbarPencilButton appPencil = null;
            InkToolbarEraserButton removedEraser = null;
            toolbar = LoadToolbar(t =>
            {
                appPencil = new InkToolbarPencilButton();
                removedEraser = new InkToolbarEraserButton();
                t.InitialControls = InkToolbarInitialControls.None;
                t.Children.Add(appPencil);
                t.Children.Add(removedEraser);
            }, c => canvas = c);
            if (toolbar == null) { return; }
            RunOnUIThread.Execute(() =>
            {
                AddStrokes(canvas, 1);
                toolbar.ActiveTool = removedEraser;
            });
            OpenAndCloseDropDown(removedEraser, "The eraser dropdown");

            int raisedAfterRemoval = 0;
            TypedEventHandler<InkToolbar, object> onEraseAll = (s, e) => raisedAfterRemoval++;
            RunOnUIThread.Execute(() =>
            {
                toolbar.ActiveTool = appPencil;
                Verify.IsTrue(toolbar.Children.Remove(removedEraser), "Remove(eraser) should succeed.");
                toolbar.UpdateLayout();
                Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.Eraser), "The removed eraser should be unregistered.");
                toolbar.EraseAllClicked += onEraseAll;
                try
                {
                    var clearAllItem = FindNamed((FlyoutBase.GetAttachedFlyout(removedEraser) as Flyout)?.Content, "ClearAll") as InkToolbarFlyoutItem;
                    Verify.IsNotNull(clearAllItem, "The removed eraser should still own its Clear all item.");
                    var invoke = clearAllItem == null ? null : GetInvoke(clearAllItem);
                    if (invoke == null) { return; }
                    invoke.Invoke();
                    Verify.AreEqual(0, raisedAfterRemoval, "Clear all of a removed eraser should not raise EraseAllClicked.");
                    Verify.AreEqual(1, canvas.InkPresenter.StrokeContainer.GetStrokes().Count, "Clear all of a removed eraser should keep the strokes.");
                    Verify.AreSame(appPencil, toolbar.ActiveTool, "Clear all of a removed eraser should not change the active tool.");
                }
                finally
                {
                    toolbar.EraseAllClicked -= onEraseAll;
                }
            });
        }

        // The eraser modes in the eraser dropdown form one selection: invoking a mode selects it and deselects the
        // others. The eraser starts with only Clear all shown, and no public API shows the eraser modes. The test reaches the
        // hidden mode items in the dropdown content the way an app could (FlyoutBase.GetAttachedFlyout(eraser).Content) and
        // checks the small and stroke modes; that selects those eraser kinds, so all modes are shown on the next open.
        [TestMethod]
        public void InkToolbarEraserModeItemsSelectOneEraserAtATime()
        {
            var toolbar = LoadToolbar(null);
            if (toolbar == null) { return; }

            InkToolbarEraserButton eraser = null;
            InkToolbarFlyoutItem stroke = null, small = null, large = null;
            RunOnUIThread.Execute(() =>
            {
                eraser = toolbar.GetToolButton(InkToolbarTool.Eraser) as InkToolbarEraserButton;
                Verify.IsNotNull(eraser, "The eraser should be present.");
                if (eraser == null) { return; }
                toolbar.ActiveTool = eraser;
            });
            if (eraser == null) { return; }

            var flyout = OpenAndCloseDropDown(eraser, "The eraser dropdown");
            if (flyout == null) { return; }
            RunOnUIThread.Execute(() =>
            {
                stroke = FindNamed(flyout.Content, "StrokeEraser") as InkToolbarFlyoutItem;
                small = FindNamed(flyout.Content, "SmallEraser") as InkToolbarFlyoutItem;
                large = FindNamed(flyout.Content, "LargeEraser") as InkToolbarFlyoutItem;
                Verify.IsTrue(stroke != null && small != null && large != null, "The eraser dropdown should contain every eraser mode.");
                if (stroke == null || small == null || large == null) { return; }
                small.IsChecked = true;
                stroke.IsChecked = true;
            });
            if (stroke == null || small == null || large == null) { return; }

            var dropDown = GetExpandCollapseOnUIThread(eraser);
            if (dropDown == null) { return; }
            try
            {
                RunAndWaitForFlyout(flyout, true, "The eraser dropdown", () => dropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, stroke.Visibility, "Precondition: the stroke eraser should be shown.");
                    Verify.AreEqual(Visibility.Visible, small.Visibility, "Precondition: the small eraser should be shown.");
                    Verify.AreEqual(Visibility.Visible, large.Visibility, "Precondition: the large eraser should be shown.");
                    Verify.IsTrue(stroke.IsChecked, "The stroke eraser selected last should be checked.");

                    foreach (var (item, others) in new[]
                    {
                        (large, new[] { stroke, small }),
                        (small, new[] { stroke, large }),
                        (stroke, new[] { small, large }),
                    })
                    {
                        var invoke = GetInvoke(item);
                        if (invoke == null) { return; }
                        invoke.Invoke();
                        Verify.IsTrue(item.IsChecked, $"Invoking {item.Name} should select it.");
                        foreach (var other in others)
                        {
                            Verify.IsFalse(other.IsChecked, $"Invoking {item.Name} should deselect {other.Name}.");
                        }
                        Verify.AreSame(eraser, toolbar.ActiveTool, $"Choosing {item.Name} should keep the eraser active.");
                    }
                });
            }
            finally
            {
                CloseIfOpen(flyout);
            }
        }

        // The stencil dropdown items show and hide the ruler and protractor, update the selected stencil and close the
        // dropdown; closing it with no stencil selected turns the stencil button off. Opening the dropdown marks the shown
        // stencil, and the ruler item also acts when it is invoked while the dropdown is closed.
        [TestMethod]
        public void InkToolbarStencilDropDownItemsShowHideAndCloseStencils()
        {
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(null, c => canvas = c);
            if (toolbar == null) { return; }

            var dropDown = GetStencilDropDown(toolbar);
            if (dropDown == null) { return; }
            var stencil = dropDown.Stencil;
            InkPresenter presenter = null;
            RunOnUIThread.Execute(() => presenter = canvas.InkPresenter);
            // The dropdown items show the same ruler and protractor glyphs that the stencil button uses as its icon.
            string rulerIcon = null, rulerGlyph = null, protractorGlyph = null;
            RunOnUIThread.Execute(() =>
            {
                rulerIcon = (FindNamed(stencil, "Content") as TextBlock)?.Text;
                rulerGlyph = GetItemGlyph(dropDown.Ruler);
                protractorGlyph = GetItemGlyph(dropDown.Protractor);
                Verify.IsFalse(string.IsNullOrEmpty(rulerGlyph), "The ruler item should show a glyph.");
                Verify.IsFalse(string.IsNullOrEmpty(protractorGlyph), "The protractor item should show a glyph.");
                Verify.AreNotEqual(rulerGlyph, protractorGlyph, "The ruler and protractor glyphs should differ.");
                Verify.AreEqual(rulerGlyph, rulerIcon, "The stencil button should start with the ruler icon.");
            });

            try
            {
                // Show the protractor.
                OpenStencilDropDown(dropDown);
                RunAndWaitForFlyout(dropDown.Flyout, false, "The stencil dropdown", () => GetInvoke(dropDown.Protractor)?.Invoke());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, stencil.SelectedStencil, "Invoking the protractor item should select the protractor.");
                    Verify.IsNotNull(stencil.Protractor, "The protractor should be created.");
                    Verify.IsTrue(dropDown.Protractor.IsChecked, "The protractor item should be checked.");
                    Verify.IsFalse(dropDown.Ruler.IsChecked, "The ruler item should be unchecked.");
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "A shown stencil keeps the stencil button on.");
                    Verify.IsTrue(stencil.IsExtensionGlyphShown, "A checked stencil button with two stencils should show its extension glyph.");
                    Verify.AreEqual(protractorGlyph, (FindNamed(stencil, "Content") as TextBlock)?.Text, "The stencil button should show the protractor icon.");
                });
                WaitForStencilVisibility(presenter, () => stencil.Protractor?.IsVisible, true, "The protractor should be shown.");
                WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, false, "Showing the protractor should hide the ruler.");

                // Opening again marks the shown protractor, even after the app cleared the mark while the dropdown was
                // closed, and hides the extension glyph while open; invoking it hides it and turns the stencil button off.
                RunOnUIThread.Execute(() =>
                {
                    dropDown.Protractor.IsChecked = false;
                    Verify.AreEqual(true, stencil.IsChecked, "Clearing the item mark should leave the stencil button checked.");
                });
                OpenStencilDropDown(dropDown);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(dropDown.Protractor.IsChecked, "The dropdown should mark the shown protractor.");
                    Verify.IsFalse(dropDown.Ruler.IsChecked, "The dropdown should not mark the hidden ruler.");
                    Verify.AreEqual(true, stencil.IsChecked, "Opening the dropdown of a checked stencil button should keep it checked.");
                    Verify.IsFalse(stencil.IsExtensionGlyphShown, "The extension glyph should be hidden while the stencil dropdown is open.");
                });
                RunAndWaitForFlyout(dropDown.Flyout, false, "The stencil dropdown", () => GetInvoke(dropDown.Protractor)?.Invoke());
                WaitForStencilVisibility(presenter, () => stencil.Protractor?.IsVisible, false, "Invoking the checked protractor item should hide the protractor.");
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(dropDown.Protractor.IsChecked, "The protractor item should be unchecked.");
                    Verify.AreEqual(false, stencil.IsChecked, "Closing the dropdown with no stencil selected should uncheck the stencil button.");
                    Verify.IsFalse(stencil.IsExtensionGlyphShown, "An unchecked stencil button should hide its extension glyph.");
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Verify.IsFalse(toolbar.IsStencilButtonChecked, "IsStencilButtonChecked should follow the unchecked button."));

                // The ruler item: show the ruler, then hide it again.
                OpenStencilDropDown(dropDown);
                RunAndWaitForFlyout(dropDown.Flyout, false, "The stencil dropdown", () => GetInvoke(dropDown.Ruler)?.Invoke());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(InkToolbarStencilKind.Ruler, stencil.SelectedStencil, "Invoking the ruler item should select the ruler.");
                    Verify.AreEqual(rulerGlyph, (FindNamed(stencil, "Content") as TextBlock)?.Text, "The stencil button should show the ruler icon again.");
                });
                WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, true, "The ruler should be shown.");
                WaitForStencilVisibility(presenter, () => stencil.Protractor?.IsVisible, false, "Showing the ruler should hide the protractor.");
                OpenStencilDropDown(dropDown);
                RunAndWaitForFlyout(dropDown.Flyout, false, "The stencil dropdown", () => GetInvoke(dropDown.Ruler)?.Invoke());
                RunOnUIThread.Execute(() => Verify.AreEqual(false, stencil.IsChecked, "With nothing selected the stencil button should be unchecked."));
                WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, false, "Invoking the checked ruler item should hide the ruler.");
                IdleSynchronizer.Wait();

                // The ruler item also hides the ruler when it is invoked while the dropdown is closed (so no closing
                // dropdown turns the stencil button off).
                RunOnUIThread.Execute(() => toolbar.IsStencilButtonChecked = true);
                WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, true, "Turning the stencil on should show the selected ruler again.");
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(dropDown.Ruler.IsChecked, "The shown ruler's item should be checked.");
                    Verify.IsFalse(dropDown.Flyout.IsOpen, "Precondition: the stencil dropdown should be closed.");
                    GetInvoke(dropDown.Ruler)?.Invoke();
                    Verify.IsFalse(dropDown.Ruler.IsChecked, "Invoking the checked ruler item should uncheck it.");
                    Verify.IsFalse(dropDown.Protractor.IsChecked, "Invoking the ruler item should leave the protractor item unchecked.");
                });
                WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, false, "Invoking the checked ruler item while the dropdown is closed should hide the ruler.");
                WaitForStencilVisibility(presenter, () => stencil.Protractor?.IsVisible, false, "Invoking the ruler item should not show the protractor.");
                RunOnUIThread.Execute(() => toolbar.IsStencilButtonChecked = false);
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Verify.AreEqual(false, stencil.IsChecked, "Turning the stencil off should uncheck the stencil button."));

                // A stencil button in no state (IsChecked == null) is not a checked one: the glyph stays hidden when the
                // number of stencils changes.
                RunOnUIThread.Execute(() =>
                {
                    stencil.IsChecked = null;
                    stencil.IsProtractorItemVisible = false;
                    stencil.IsProtractorItemVisible = true;
                    Verify.IsNull(stencil.IsChecked, "The stencil button should keep its indeterminate state.");
                    Verify.IsFalse(stencil.IsExtensionGlyphShown, "An indeterminate stencil button should not show its extension glyph.");
                });
            }
            finally
            {
                CloseIfOpen(dropDown.Flyout);
            }
        }

        // An app stencil button removed from Children after its dropdown was set up no longer drives the stencils.
        [TestMethod]
        public void InkToolbarRemovedStencilButtonItemsNoLongerShowStencils()
        {
            InkToolbarStencilButton appStencil = null;
            var toolbar = LoadToolbar(t =>
            {
                appStencil = new InkToolbarStencilButton();
                t.InitialControls = InkToolbarInitialControls.None;
                t.Children.Add(appStencil);
            });
            if (toolbar == null) { return; }

            var dropDown = GetStencilDropDown(toolbar);
            if (dropDown == null) { return; }
            Verify.AreSame(appStencil, dropDown.Stencil, "The app stencil button should be the toolbar's stencil button.");
            OpenStencilDropDown(dropDown);
            RunAndWaitForFlyout(dropDown.Flyout, false, "The stencil dropdown", () => dropDown.ExpandCollapse.Collapse());

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(toolbar.Children.Remove(appStencil), "Remove(stencil) should succeed.");
                toolbar.UpdateLayout();
                Verify.IsNull(toolbar.GetMenuButton(InkToolbarMenuKind.Stencil), "The removed stencil button should be unregistered.");
                var invoke = GetInvoke(dropDown.Protractor);
                if (invoke == null) { return; }
                invoke.Invoke();
                Verify.AreEqual(InkToolbarStencilKind.Ruler, appStencil.SelectedStencil, "A removed stencil button's item should not select the protractor.");
                Verify.IsNull(appStencil.Protractor, "A removed stencil button's item should not show the protractor.");
            });
        }

        // The stencil state follows the protractor through TargetInkPresenter: showing it there, opening the dropdown
        // while it shows, and retargeting while it shows keep the protractor selected and the stencil button on.
        [TestMethod]
        public void InkToolbarStencilStateFollowsProtractorAndTargetInkPresenter()
        {
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(null, c => canvas = c, withCanvas: true, targetCanvas: false);
            if (toolbar == null) { return; }

            var dropDown = GetStencilDropDown(toolbar);
            if (dropDown == null) { return; }
            var stencil = dropDown.Stencil;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    toolbar.TargetInkPresenter = canvas.InkPresenter;
                    stencil.SelectedStencil = InkToolbarStencilKind.Protractor;
                    toolbar.IsStencilButtonChecked = true;
                    Verify.IsNotNull(stencil.Protractor, "Showing the protractor through TargetInkPresenter should create it.");
                });
                InkPresenter presenter = null;
                RunOnUIThread.Execute(() => presenter = canvas.InkPresenter);
                WaitForStencilVisibility(presenter, () => stencil.Protractor?.IsVisible, true, "The protractor should be shown on the target presenter.");

                OpenStencilDropDown(dropDown);
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(dropDown.Protractor.IsChecked, "The dropdown should mark the shown protractor.");
                    Verify.IsFalse(dropDown.Ruler.IsChecked, "The dropdown should not mark the ruler.");
                });
                RunAndWaitForFlyout(dropDown.Flyout, false, "The stencil dropdown", () => dropDown.ExpandCollapse.Collapse());

                // The protractor is shown (checked above, after the ink thread applied it). The next two steps must not
                // change it; WaitForStencilVisibility first lets the ink thread run anything they queued, then checks.
                object protractor = null;
                RunOnUIThread.Execute(() =>
                {
                    protractor = stencil.Protractor;

                    // TargetInkPresenter wins over TargetInkCanvas: setting the canvas changes nothing.
                    toolbar.TargetInkCanvas = canvas;
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "Setting TargetInkCanvas while TargetInkPresenter is set should keep the stencil on.");
                });
                WaitForStencilVisibility(presenter, () => stencil.Protractor?.IsVisible, true,
                    "Setting TargetInkCanvas while TargetInkPresenter is set should keep the protractor shown.");

                RunOnUIThread.Execute(() =>
                {
                    // Clearing TargetInkPresenter falls back to the same canvas presenter, where the protractor still shows.
                    toolbar.TargetInkPresenter = null;
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, stencil.SelectedStencil, "The protractor should stay the selected stencil.");
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "The stencil button should stay on.");
                    Verify.AreEqual(true, stencil.IsChecked, "The stencil button should stay checked.");
                    Verify.AreSame(protractor, stencil.Protractor, "The same protractor should stay exposed.");
                });
                WaitForStencilVisibility(presenter, () => stencil.Protractor?.IsVisible, true, "The protractor should stay shown.");

                RunOnUIThread.Execute(() => toolbar.IsStencilButtonChecked = false);
                WaitForStencilVisibility(presenter, () => stencil.Protractor?.IsVisible, false, "Turning the stencil off should hide the protractor.");
            }
            finally
            {
                CloseIfOpen(dropDown.Flyout);
            }
        }

        // A ruler button in Children drives IsRulerButtonChecked and the ruler stencil when it is clicked; an app toggle
        // does not; without a stencil button the ruler state still round-trips.
        [TestMethod]
        public void InkToolbarRulerAndCustomToggleButtonsDriveRulerState()
        {
            InkToolbarRulerButton ruler = null;
            InkToolbarCustomToggleButton appToggle = null;
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(t =>
            {
                ruler = new InkToolbarRulerButton();
                appToggle = new InkToolbarCustomToggleButton();
                t.Children.Add(ruler);
                t.Children.Add(appToggle);
            }, c => canvas = c);
            if (toolbar == null) { return; }

            InkToolbarStencilButton stencil = null;
            InkPresenter presenter = null;
            IToggleProvider rulerToggle = null;
            IToggleProvider appToggleProvider = null;
            RunOnUIThread.Execute(() =>
            {
                presenter = canvas.InkPresenter;
                stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(stencil, "The default stencil button should be present.");
                Verify.AreSame(ruler, toolbar.GetToggleButton(InkToolbarToggle.Ruler), "The ruler button should be registered.");
                rulerToggle = GetToggle(ruler);
                appToggleProvider = GetToggle(appToggle);
            });
            if (stencil == null || rulerToggle == null || appToggleProvider == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                rulerToggle.Toggle();
                Verify.AreEqual(true, ruler.IsChecked, "Toggle should check the ruler button.");
                Verify.IsTrue(toolbar.IsRulerButtonChecked, "Clicking the ruler button should set IsRulerButtonChecked.");
            });
            WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, true, "Turning the ruler on should show the ruler stencil.");

            RunOnUIThread.Execute(() =>
            {
                rulerToggle.Toggle();
                Verify.IsFalse(toolbar.IsRulerButtonChecked, "Clicking the ruler button again should clear IsRulerButtonChecked.");
            });
            WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, false, "Turning the ruler off should hide the ruler stencil.");

            // The ruler is hidden (checked above, after the ink thread applied it); the app toggle must not show it.
            RunOnUIThread.Execute(() =>
            {
                appToggleProvider.Toggle();
                Verify.AreEqual(true, appToggle.IsChecked, "Toggle should check the app toggle.");
                Verify.IsFalse(toolbar.IsRulerButtonChecked, "An app toggle should not set IsRulerButtonChecked.");
            });
            WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, false, "An app toggle should not show the ruler.");

            InkToolbarRulerButton onlyRuler = null;
            toolbar = LoadToolbar(t =>
            {
                onlyRuler = new InkToolbarRulerButton();
                t.InitialControls = InkToolbarInitialControls.None;
                t.Children.Add(onlyRuler);
            });
            if (toolbar == null) { return; }
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(toolbar.GetMenuButton(InkToolbarMenuKind.Stencil), "This toolbar has no stencil button.");
                Verify.AreSame(onlyRuler, toolbar.GetToggleButton(InkToolbarToggle.Ruler), "The ruler button should be registered.");
                toolbar.IsRulerButtonChecked = true;
                Verify.IsTrue(toolbar.IsRulerButtonChecked, "IsRulerButtonChecked should be settable without a stencil button.");
                toolbar.IsRulerButtonChecked = false;
                Verify.IsFalse(toolbar.IsRulerButtonChecked, "IsRulerButtonChecked should clear without a stencil button.");
            });
        }

        // The ruler button exposes the presenter's ruler and raises IsRulerButtonCheckedChanged; the toolbar hands out one
        // ruler object per presenter, so it is the same object each time the ruler is shown. Setting IsRulerButtonChecked
        // from code keeps the ruler button's IsChecked in sync.
        [TestMethod]
        public void InkToolbarRulerButtonExposesStableRulerAndRaisesCheckedChanged()
        {
            InkToolbarRulerButton rulerButton = null;
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(t =>
            {
                rulerButton = new InkToolbarRulerButton();
                t.Children.Add(rulerButton);
            }, c => canvas = c);
            if (toolbar == null) { return; }

            InkToolbarStencilButton stencil = null;
            InkPresenter presenter = null;
            IToggleProvider rulerToggle = null;
            int checkedChanges = 0;
            TypedEventHandler<InkToolbar, object> onCheckedChanged = (s, e) =>
            {
                checkedChanges++;
                Verify.IsNull(e, "IsRulerButtonCheckedChanged is raised with null args (UWP parity).");
            };
            RunOnUIThread.Execute(() =>
            {
                presenter = canvas.InkPresenter;
                stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                rulerToggle = GetToggle(rulerButton);
                Verify.IsNull(rulerButton.Ruler, "No ruler is exposed before the ruler is shown.");
                toolbar.IsRulerButtonCheckedChanged += onCheckedChanged;
            });
            if (stencil == null || rulerToggle == null) { return; }

            try
            {
                InkPresenterRuler firstRuler = null;
                RunOnUIThread.Execute(() =>
                {
                    rulerToggle.Toggle();
                    Verify.AreEqual(1, checkedChanges, "Checking the ruler button should raise IsRulerButtonCheckedChanged.");
                    firstRuler = rulerButton.Ruler;
                    Verify.IsNotNull(firstRuler, "Showing the ruler should expose it on the ruler button.");
                    Verify.AreSame(firstRuler, stencil.Ruler, "The ruler and stencil buttons should expose the same ruler.");
                    Verify.AreEqual(global::Windows.UI.Input.Inking.InkPresenterStencilKind.Ruler, firstRuler.Kind, "The ruler should report its kind.");
                });
                WaitForStencilVisibility(presenter, () => rulerButton.Ruler?.IsVisible, true, "Checking the ruler button should show the ruler.");

                RunOnUIThread.Execute(() =>
                {
                    rulerToggle.Toggle();
                    Verify.AreEqual(2, checkedChanges, "Unchecking the ruler button should raise IsRulerButtonCheckedChanged.");
                });
                WaitForStencilVisibility(presenter, () => firstRuler.IsVisible, false, "Unchecking the ruler button should hide the ruler.");

                RunOnUIThread.Execute(() =>
                {
                    toolbar.IsRulerButtonChecked = true;
                    Verify.AreEqual(true, rulerButton.IsChecked, "Setting IsRulerButtonChecked should check the ruler button.");
                    Verify.AreEqual(3, checkedChanges, "Setting IsRulerButtonChecked should raise IsRulerButtonCheckedChanged.");
                    Verify.AreSame(firstRuler, rulerButton.Ruler, "Showing the ruler again should expose the same ruler object.");
                    Verify.AreSame(firstRuler, stencil.Ruler, "The stencil button should expose the same ruler object again.");
                });
                WaitForStencilVisibility(presenter, () => firstRuler.IsVisible, true, "Setting IsRulerButtonChecked should show the ruler.");

                RunOnUIThread.Execute(() =>
                {
                    toolbar.IsRulerButtonChecked = false;
                    Verify.AreEqual(false, rulerButton.IsChecked, "Clearing IsRulerButtonChecked should uncheck the ruler button.");
                    Verify.AreEqual(4, checkedChanges, "Clearing IsRulerButtonChecked should raise IsRulerButtonCheckedChanged.");
                });
                WaitForStencilVisibility(presenter, () => firstRuler.IsVisible, false, "Clearing IsRulerButtonChecked should hide the ruler.");
            }
            finally
            {
                RunOnUIThread.Execute(() => toolbar.IsRulerButtonCheckedChanged -= onCheckedChanged);
            }
        }

        // A ruler shown by the app (an InkPresenterRuler it constructs) is the presenter's one ruler: the toolbar's ruler
        // fronts the same stencil, and the ruler button reflects it when the toolbar is retargeted to that presenter. A
        // ruler toggle that is checked shows the ruler on the new target rather than staying checked with no ruler.
        [TestMethod]
        public void InkToolbarRulerButtonFollowsAppRulerAcrossRetarget()
        {
            InkToolbarRulerButton rulerButton = null;
            InkCanvas canvasA = null;
            var toolbar = LoadToolbar(t =>
            {
                rulerButton = new InkToolbarRulerButton();
                t.Children.Add(rulerButton);
            }, c => canvasA = c);
            if (toolbar == null) { return; }

            InkCanvas canvasB = null;
            InkPresenter presenterA = null, presenterB = null;
            InkPresenterRuler appRuler = null;
            RunOnUIThread.Execute(() =>
            {
                canvasB = new InkCanvas { Width = 400, Height = 200 };
                (canvasA.Parent as Panel)?.Children.Add(canvasB);
                Content.UpdateLayout();
                presenterA = canvasA.InkPresenter;
                presenterB = canvasB.InkPresenter;
            });
            IdleSynchronizer.Wait();
            if (presenterA == null || presenterB == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                // The app shows a ruler on canvas B itself.
                appRuler = new InkPresenterRuler(presenterB);
                appRuler.Length = 321;
                appRuler.IsVisible = true;

                toolbar.TargetInkCanvas = canvasB;
                Verify.IsTrue(toolbar.IsRulerButtonChecked, "Retargeting to a presenter showing a ruler should check the ruler button.");
                Verify.AreEqual(true, rulerButton.IsChecked, "The ruler button should be checked.");
                Verify.IsNotNull(rulerButton.Ruler, "The ruler button should expose the presenter's ruler.");
                Verify.AreEqual(321.0, rulerButton.Ruler.Length, "The toolbar's ruler and the app's ruler should front the same stencil.");
            });

            RunOnUIThread.Execute(() =>
            {
                // Back to canvas A, which has no ruler: the checked ruler button shows one there.
                toolbar.TargetInkCanvas = canvasA;
                Verify.IsTrue(toolbar.IsRulerButtonChecked, "The ruler button should stay checked after retargeting.");
                Verify.IsNotNull(rulerButton.Ruler, "A checked ruler button should expose the ruler on the new target.");
            });
            WaitForStencilVisibility(presenterA, () => rulerButton.Ruler?.IsVisible, true, "A checked ruler button should show the ruler on the new target.");

            RunOnUIThread.Execute(() => toolbar.IsRulerButtonChecked = false);
            WaitForStencilVisibility(presenterA, () => rulerButton.Ruler?.IsVisible, false, "Unchecking the ruler button should hide the ruler.");
        }

        // Retargeting from a canvas showing a stencil to another canvas showing one: the stencil button is already checked,
        // so the toolbar has to show the new presenter's stencil itself and expose it rather than leave Ruler / Protractor
        // null.
        [TestMethod]
        public void InkToolbarStencilButtonExposesStencilWhenRetargetingBetweenShownStencils()
        {
            InkCanvas canvasA = null;
            var toolbar = LoadToolbar(null, c => canvasA = c);
            if (toolbar == null) { return; }

            var dropDown = GetStencilDropDown(toolbar);
            if (dropDown == null) { return; }
            var stencil = dropDown.Stencil;

            InkCanvas canvasB = null;
            InkPresenter presenterA = null, presenterB = null;
            RunOnUIThread.Execute(() =>
            {
                canvasB = new InkCanvas { Width = 400, Height = 200 };
                (canvasA.Parent as Panel)?.Children.Add(canvasB);
                Content.UpdateLayout();
                presenterA = canvasA.InkPresenter;
                presenterB = canvasB.InkPresenter;
            });
            IdleSynchronizer.Wait();
            if (presenterA == null || presenterB == null) { return; }

            RunOnUIThread.Execute(() => toolbar.IsStencilButtonChecked = true);
            WaitForStencilVisibility(presenterA, () => stencil.Ruler?.IsVisible, true, "The ruler should be shown on canvas A.");

            RunOnUIThread.Execute(() =>
            {
                // The app shows a protractor on canvas B itself.
                var appProtractor = new InkPresenterProtractor(presenterB);
                appProtractor.Radius = 123;
                appProtractor.IsVisible = true;

                toolbar.TargetInkCanvas = canvasB;
                Verify.IsTrue(toolbar.IsStencilButtonChecked, "The stencil button should stay on for the protractor on canvas B.");
                Verify.AreEqual(true, stencil.IsChecked, "The stencil button should stay checked.");
                Verify.AreEqual(InkToolbarStencilKind.Protractor, stencil.SelectedStencil, "The shown protractor should be the selected stencil.");
                Verify.IsNotNull(stencil.Protractor, "The stencil button should expose canvas B's protractor.");
                Verify.AreEqual(123.0, stencil.Protractor.Radius, "The exposed protractor should front canvas B's protractor.");
                Verify.IsNull(stencil.Ruler, "Canvas A's ruler should no longer be exposed.");
            });
            WaitForStencilVisibility(presenterB, () => stencil.Protractor?.IsVisible, true, "Canvas B's protractor should stay shown.");
        }

        // App-constructed stencil mirrors (UWP: new InkPresenterRuler(inkCanvas.InkPresenter)) round-trip their properties,
        // and every instance for a presenter fronts that presenter's one OS stencil.
        [TestMethod]
        public void AppConstructedStencilMirrorsShareThePresentersStencil()
        {
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(null, c => canvas = c);
            if (toolbar == null) { return; }

            InkPresenter presenter = null;
            InkPresenterRuler rulerA = null;
            InkPresenterProtractor protractorA = null;
            RunOnUIThread.Execute(() =>
            {
                presenter = canvas.InkPresenter;
                rulerA = new InkPresenterRuler(presenter);
                var rulerB = new InkPresenterRuler(presenter);
                Verify.AreEqual(global::Windows.UI.Input.Inking.InkPresenterStencilKind.Ruler, rulerA.Kind, "The ruler should report its kind.");
                rulerA.Length = 500;
                rulerA.Width = 120;
                rulerA.AreTickMarksVisible = false;
                Verify.AreEqual(500.0, rulerA.Length, "Length should round-trip.");
                Verify.AreEqual(120.0, rulerA.Width, "Width should round-trip.");
                Verify.AreEqual(500.0, rulerB.Length, "A second ruler for the presenter should see the same Length.");
                Verify.AreEqual(120.0, rulerB.Width, "A second ruler for the presenter should see the same Width.");
                Verify.IsFalse(rulerB.AreTickMarksVisible, "A second ruler for the presenter should see the same tick marks setting.");
                rulerA.AreTickMarksVisible = true;
                rulerB.IsVisible = true;

                protractorA = new InkPresenterProtractor(presenter);
                var protractorB = new InkPresenterProtractor(presenter);
                Verify.AreEqual(global::Windows.UI.Input.Inking.InkPresenterStencilKind.Protractor, protractorA.Kind, "The protractor should report its kind.");
                var accent = global::Windows.UI.Color.FromArgb(0xFF, 0x20, 0x60, 0xA0);
                protractorA.Radius = 200;
                protractorA.AreRaysVisible = !protractorA.AreRaysVisible;
                protractorA.AccentColor = accent;
                Verify.AreEqual(200.0, protractorA.Radius, "Radius should round-trip.");
                Verify.AreEqual(200.0, protractorB.Radius, "A second protractor for the presenter should see the same Radius.");
                Verify.AreEqual(protractorA.AreRaysVisible, protractorB.AreRaysVisible, "A second protractor for the presenter should see the same rays setting.");
                Verify.AreEqual(accent, protractorB.AccentColor, "A second protractor for the presenter should see the same AccentColor.");
            });
            WaitForStencilVisibility(presenter, () => rulerA.IsVisible, true, "Showing the ruler through one instance should show it through every instance.");

            RunOnUIThread.Execute(() => rulerA.IsVisible = false);
            WaitForStencilVisibility(presenter, () => rulerA.IsVisible, false, "Hiding the ruler should hide it.");
        }

        // An InkToolbarCustomPenButton's drawing attributes come from its InkToolbarCustomPen's CreateInkDrawingAttributesCore
        // override. If the override switches the active tool, the attributes of the new tool win.
        [TestMethod]
        public void InkToolbarCustomPenOverrideSuppliesDrawingAttributes()
        {
            InkToolbarCustomPenButton customButton = null;
            OverridingCustomPen customPen = null;
            var toolbar = LoadToolbar(t =>
            {
                customPen = new OverridingCustomPen();
                customButton = new InkToolbarCustomPenButton { CustomPen = customPen };
                t.Children.Add(customButton);
            });
            if (toolbar == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                toolbar.ActiveTool = customButton;
                Verify.IsTrue(customPen.CallCount > 0, "Activating the custom pen should call CreateInkDrawingAttributesCore.");
                Verify.AreEqual(OverridingCustomPen.InkColor, toolbar.InkDrawingAttributes.Color, "The override's color should be used.");
                Verify.AreEqual(OverridingCustomPen.InkSize, toolbar.InkDrawingAttributes.Size.Width, "The override's size should be used.");

                // The override switches to the ballpoint pen: the ballpoint pen's attributes must not be overwritten.
                var ballpoint = toolbar.GetToolButton(InkToolbarTool.BallpointPen);
                toolbar.ActiveTool = ballpoint;
                customPen.SwitchTo = () => toolbar.ActiveTool = ballpoint;
                toolbar.ActiveTool = customButton;
                Verify.AreSame(ballpoint, toolbar.ActiveTool, "The override should have switched to the ballpoint pen.");
                Verify.AreNotEqual(OverridingCustomPen.InkColor, toolbar.InkDrawingAttributes.Color,
                    "Attributes built for a tool that is no longer active should be discarded.");
            });
        }

        private sealed class OverridingCustomPen : InkToolbarCustomPen
        {
            public static readonly global::Windows.UI.Color InkColor = global::Windows.UI.Color.FromArgb(0xFF, 0x12, 0x34, 0x56);
            public const double InkSize = 17;
            public int CallCount;
            public Action SwitchTo;

            protected override global::Windows.UI.Input.Inking.InkDrawingAttributes CreateInkDrawingAttributesCore(Brush brush, double strokeWidth)
            {
                CallCount++;
                var switchTo = SwitchTo;
                SwitchTo = null;
                switchTo?.Invoke();
                var attributes = new global::Windows.UI.Input.Inking.InkDrawingAttributes { Color = InkColor };
                attributes.Size = new Size(InkSize, InkSize);
                return attributes;
            }
        }

        // Changing the active tool closes open dropdowns; checking an inactive tool button activates it; an app tool turns
        // inking off on the target canvas and a pen turns it on again.
        [TestMethod]
        public void InkToolbarActiveToolChangesCloseDropDownsAndUpdateInkPresenter()
        {
            InkCanvas canvas = null;
            InkToolbarCustomToolButton appTool = null;
            var toolbar = LoadToolbar(t =>
            {
                appTool = new InkToolbarCustomToolButton();
                t.Children.Add(appTool);
            }, c => canvas = c);
            if (toolbar == null) { return; }

            InkToolbarToolButton ballpoint = null, pencil = null, highlighter = null;
            IExpandCollapseProvider pencilDropDown = null;
            Flyout pencilFlyout = null;
            RunOnUIThread.Execute(() =>
            {
                ballpoint = toolbar.GetToolButton(InkToolbarTool.BallpointPen);
                pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                highlighter = toolbar.GetToolButton(InkToolbarTool.Highlighter);
                Verify.IsTrue(ballpoint != null && pencil != null && highlighter != null, "The built-in pens should be present.");
                if (pencil == null) { return; }
                pencilDropDown = GetExpandCollapse(pencil);
                pencilFlyout = FlyoutBase.GetAttachedFlyout(pencil) as Flyout;
            });
            if (ballpoint == null || highlighter == null || pencilDropDown == null || pencilFlyout == null) { return; }

            var stencilDropDown = GetStencilDropDown(toolbar);
            if (stencilDropDown == null) { return; }

            int activeToolChanges = 0;
            TypedEventHandler<InkToolbar, object> onActiveToolChanged = (s, e) => activeToolChanges++;
            try
            {
                RunAndWaitForFlyout(pencilFlyout, true, "The pencil dropdown", () => pencilDropDown.Expand());
                RunAndWaitForFlyout(pencilFlyout, false, "The pencil dropdown", () => toolbar.ActiveTool = ballpoint);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(ballpoint, toolbar.ActiveTool, "The ballpoint pen should be active.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, pencilDropDown.ExpandCollapseState, "Changing the active tool should close the pencil dropdown.");
                });

                OpenStencilDropDown(stencilDropDown);
                RunAndWaitForFlyout(stencilDropDown.Flyout, false, "The stencil dropdown", () => toolbar.ActiveTool = highlighter);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(ExpandCollapseState.Collapsed, stencilDropDown.ExpandCollapse.ExpandCollapseState, "Changing the active tool should close the stencil dropdown.");
                    toolbar.ActiveToolChanged += onActiveToolChanged;
                    pencil.IsChecked = true;
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(pencil, toolbar.ActiveTool, "Checking an inactive tool button should make it the active tool.");
                    Verify.AreEqual(1, activeToolChanges, "Checking the pencil should raise ActiveToolChanged once.");
                    Verify.AreEqual(false, highlighter.IsChecked, "The previous tool should be unchecked.");

                    toolbar.ActiveTool = appTool;
                    Verify.AreEqual(InkInputProcessingMode.None, canvas.InkPresenter.InputProcessingConfiguration.Mode, "An app tool should turn inking off.");
                    toolbar.ActiveTool = ballpoint;
                    Verify.AreEqual(InkInputProcessingMode.Inking, canvas.InkPresenter.InputProcessingConfiguration.Mode, "A pen should turn inking on again.");
                });
            }
            finally
            {
                CloseIfOpen(pencilFlyout);
                CloseIfOpen(stencilDropDown.Flyout);
                RunOnUIThread.Execute(() => toolbar.ActiveToolChanged -= onActiveToolChanged);
            }
        }

        // An app template without a part named "Panel", or without any content, does not stop the toolbar from creating
        // and activating its tools; the tools are just not shown.
        [TestMethod]
        public void InkToolbarCustomTemplateWithoutPanelStillPopulatesTools()
        {
            const string xmlns = "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' xmlns:controls='using:Microsoft.UI.Xaml.Controls'";
            ControlTemplate noPanel = null;
            var toolbar = LoadToolbar(t =>
            {
                noPanel = (ControlTemplate)XamlReader.Load(
                    $"<ControlTemplate {xmlns} TargetType='controls:InkToolbar'><Grid x:Name='AppRoot' Width='120' Height='30' /></ControlTemplate>");
                t.Template = noPanel;
            }, null, withCanvas: false);
            if (toolbar == null) { return; }
            RunOnUIThread.Execute(() =>
            {
                var ballpoint = toolbar.GetToolButton(InkToolbarTool.BallpointPen);
                Verify.IsNotNull(ballpoint, "The tools should be created without a Panel part.");
                if (ballpoint == null) { return; }
                Verify.AreSame(ballpoint, toolbar.ActiveTool, "The first pen should be activated without a Panel part.");
                Verify.IsNull(VisualTreeHelper.GetParent(ballpoint), "Without a Panel part the tools are not shown.");
                Verify.AreEqual(120.0, toolbar.DesiredSize.Width, "The toolbar should measure as its template root.");
            });

            toolbar = LoadToolbar(t =>
            {
                t.Template = (ControlTemplate)XamlReader.Load($"<ControlTemplate {xmlns} TargetType='controls:InkToolbar' />");
            }, null, withCanvas: false);
            if (toolbar == null) { return; }
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, VisualTreeHelper.GetChildrenCount(toolbar), "An empty template creates no visual children.");
                Verify.AreEqual(0.0, toolbar.DesiredSize.Width, "Without template content the toolbar should measure as zero width.");
                Verify.AreEqual(0.0, toolbar.DesiredSize.Height, "Without template content the toolbar should measure as zero height.");
                Verify.IsNotNull(toolbar.GetToolButton(InkToolbarTool.Pencil), "The tools should be created without template content.");
                Verify.IsNotNull(toolbar.ActiveTool, "A pen should be activated without template content.");
            });
        }

        // InkToolbar toggle buttons follow the flow direction when their template is applied and whenever the toolbar
        // pushes a new flyout placement to them.
        [TestMethod]
        public void InkToolbarToggleButtonVisualStatesFollowFlowDirectionAndPlacement()
        {
            InkToolbarCustomToggleButton appToggle = null;
            InkToolbarRulerButton ruler = null;
            var toolbar = LoadToolbar(t =>
            {
                appToggle = new InkToolbarCustomToggleButton();
                // A registered ruler button is a toolbar toggle as well, so placement changes reach it too.
                ruler = new InkToolbarRulerButton();
                t.Children.Add(appToggle);
                t.Children.Add(ruler);
            });
            if (toolbar == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                var shown = GetPanelChildren(toolbar);
                Verify.AreSame(appToggle, shown.LastOrDefault(), "The app toggle should be the last button of the toolbar.");
                Verify.AreEqual("LeftToRight", GetCurrentState(appToggle, "FlowDirectionStates"), "A toggle in a left-to-right toolbar should be in LeftToRight.");

                var ballpoint = toolbar.GetToolButton(InkToolbarTool.BallpointPen);
                toolbar.FlowDirection = FlowDirection.RightToLeft;
                toolbar.UpdateLayout();
                foreach (var (placement, toolDirection) in new[]
                {
                    (InkToolbarButtonFlyoutPlacement.Top, "TopDirection"),
                    (InkToolbarButtonFlyoutPlacement.Left, "RightDirection"),
                    (InkToolbarButtonFlyoutPlacement.Right, "LeftDirection"),
                    (InkToolbarButtonFlyoutPlacement.Bottom, "BottomDirection"),
                    (InkToolbarButtonFlyoutPlacement.Auto, "BottomDirection"),
                })
                {
                    toolbar.ButtonFlyoutPlacement = placement;
                    Verify.AreEqual("RightToLeft", GetCurrentState(appToggle, "FlowDirectionStates"),
                        $"Placement {placement} in a right-to-left toolbar should put the toggle into RightToLeft.");
                    Verify.AreEqual(toolDirection, GetCurrentState(ballpoint, "ButtonFlyoutDirectionStates"),
                        $"Placement {placement} in a right-to-left toolbar should give the tools {toolDirection}.");
                }

                toolbar.FlowDirection = FlowDirection.LeftToRight;
                toolbar.UpdateLayout();
                toolbar.ButtonFlyoutPlacement = InkToolbarButtonFlyoutPlacement.Left;
                Verify.AreEqual("LeftToRight", GetCurrentState(appToggle, "FlowDirectionStates"), "Back in left-to-right the toggle should be in LeftToRight.");
                Verify.AreEqual("LeftDirection", GetCurrentState(ballpoint, "ButtonFlyoutDirectionStates"), "Left in a left-to-right toolbar should give the tools LeftDirection.");

                // An undefined placement is not an error for the buttons.
                toolbar.ButtonFlyoutPlacement = (InkToolbarButtonFlyoutPlacement)42;
                Verify.AreEqual("LeftToRight", GetCurrentState(appToggle, "FlowDirectionStates"), "An undefined placement should keep the toggle's flow direction state.");
                Verify.AreEqual("BottomDirection", GetCurrentState(ballpoint, "ButtonFlyoutDirectionStates"), "An undefined placement should fall back to BottomDirection.");
            });

            InkToolbarCustomToggleButton rtlToggle = null;
            toolbar = LoadToolbar(t =>
            {
                rtlToggle = new InkToolbarCustomToggleButton();
                t.FlowDirection = FlowDirection.RightToLeft;
                t.Children.Add(rtlToggle);
            });
            if (toolbar == null) { return; }
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("RightToLeft", GetCurrentState(rtlToggle, "FlowDirectionStates"), "A toggle templated in a right-to-left toolbar should be in RightToLeft.");
            });
        }

        // Activating an eraser that has options shows its extension glyph; the glyph is hidden while the eraser dropdown is
        // open and shown again when it closes. Each time the dropdown opens it marks the selected eraser mode (the default
        // stroke eraser and the small eraser), also after that mode's item was invoked off (eraser modes are RadioCheck
        // items) while the eraser mode stayed selected.
        [TestMethod]
        public void InkToolbarEraserDropDownMarksSelectedModeAndHidesGlyphWhileOpen()
        {
            var toolbar = LoadToolbar(null);
            if (toolbar == null) { return; }

            InkToolbarEraserButton eraser = null;
            ISelectionItemProvider selection = null;
            IExpandCollapseProvider dropDown = null;
            Flyout flyout = null;
            RunOnUIThread.Execute(() =>
            {
                eraser = toolbar.GetToolButton(InkToolbarTool.Eraser) as InkToolbarEraserButton;
                Verify.IsNotNull(eraser, "The eraser should be present.");
                if (eraser == null) { return; }
                Verify.IsTrue(eraser.IsClearAllVisible, "Precondition: the default eraser shows Clear all, so it has options.");
                Verify.IsFalse(eraser.IsExtensionGlyphShown, "An inactive eraser should not show its extension glyph.");
                selection = GetSelectionItem(eraser);
                dropDown = GetExpandCollapse(eraser);
                flyout = FlyoutBase.GetAttachedFlyout(eraser) as Flyout;
                Verify.IsNotNull(flyout, "The eraser should have a dropdown flyout.");
            });
            if (selection == null || dropDown == null || flyout == null) { return; }

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    selection.Select();
                    Verify.AreSame(eraser, toolbar.ActiveTool, "Selecting the eraser should make it the active tool.");
                    Verify.AreEqual(true, eraser.IsChecked, "The active eraser should be checked.");
                    Verify.IsTrue(eraser.IsExtensionGlyphShown, "An active eraser with options should show its extension glyph.");
                    Verify.IsFalse(flyout.IsOpen, "Activating the eraser with a click should not open its dropdown.");
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Verify.IsTrue(eraser.IsExtensionGlyphShown, "The active eraser should keep showing its extension glyph."));

                RunAndWaitForFlyout(flyout, true, "The eraser dropdown", () => dropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(ExpandCollapseState.Expanded, dropDown.ExpandCollapseState, "The eraser dropdown should be open.");
                    Verify.IsFalse(eraser.IsExtensionGlyphShown, "The extension glyph should be hidden while the eraser dropdown is open.");
                    Verify.AreSame(eraser, toolbar.ActiveTool, "Opening the dropdown should keep the eraser active.");
                });
                RunAndWaitForFlyout(flyout, false, "The eraser dropdown", () => dropDown.Collapse());
                RunOnUIThread.Execute(() => Verify.IsTrue(eraser.IsExtensionGlyphShown, "Closing the dropdown should show the extension glyph again."));

                // Choose the stroke eraser through the (hidden) mode items, as in InkToolbarEraserModeItemsSelectOneEraserAtATime.
                InkToolbarFlyoutItem stroke = null, small = null, large = null;
                RunOnUIThread.Execute(() =>
                {
                    stroke = FindNamed(flyout.Content, "StrokeEraser") as InkToolbarFlyoutItem;
                    small = FindNamed(flyout.Content, "SmallEraser") as InkToolbarFlyoutItem;
                    large = FindNamed(flyout.Content, "LargeEraser") as InkToolbarFlyoutItem;
                    Verify.IsTrue(stroke != null && small != null && large != null, "The eraser dropdown should contain every eraser mode.");
                    if (stroke == null || small == null || large == null) { return; }
                    small.IsChecked = true;
                    stroke.IsChecked = true;
                });
                if (stroke == null || small == null || large == null) { return; }

                RunAndWaitForFlyout(flyout, true, "The eraser dropdown", () => dropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, stroke.Visibility, "Precondition: the stroke eraser should be shown.");
                    Verify.IsTrue(stroke.IsChecked, "The dropdown should mark the selected stroke eraser.");
                    Verify.IsFalse(small.IsChecked, "The small eraser should not be marked.");
                    Verify.IsFalse(large.IsChecked, "The large eraser should not be marked.");
                    Verify.IsFalse(eraser.IsExtensionGlyphShown, "The extension glyph should be hidden while the eraser dropdown is open.");

                    var invoke = GetInvoke(stroke);
                    if (invoke == null) { return; }
                    invoke.Invoke();
                    Verify.IsFalse(stroke.IsChecked, "Invoking the checked stroke eraser item should uncheck it.");
                    Verify.IsFalse(small.IsChecked, "Unchecking the stroke eraser should not mark the small eraser.");
                    Verify.IsFalse(large.IsChecked, "Unchecking the stroke eraser should not mark the large eraser.");
                    Verify.AreSame(eraser, toolbar.ActiveTool, "Invoking an eraser mode should keep the eraser active.");
                });
                RunAndWaitForFlyout(flyout, false, "The eraser dropdown", () => dropDown.Collapse());

                RunAndWaitForFlyout(flyout, true, "The eraser dropdown", () => dropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(stroke.IsChecked, "Opening the dropdown should mark the selected stroke eraser again.");
                    Verify.IsFalse(small.IsChecked, "Reopening should not mark the small eraser.");
                    Verify.IsFalse(large.IsChecked, "Reopening should not mark the large eraser.");
                    Verify.IsFalse(eraser.IsExtensionGlyphShown, "The extension glyph should be hidden while the reopened dropdown is open.");
                });
                RunAndWaitForFlyout(flyout, false, "The eraser dropdown", () => dropDown.Collapse());
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(stroke.IsChecked, "Closing the dropdown should keep the stroke eraser marked.");
                    Verify.IsTrue(eraser.IsExtensionGlyphShown, "Closing the dropdown should show the extension glyph again.");
                    Verify.AreSame(eraser, toolbar.ActiveTool, "The eraser should stay active.");
                });

                // The same for a mode other than the eraser's default (stroke): select the small eraser in the open
                // dropdown, invoke it off again, and reopen.
                RunAndWaitForFlyout(flyout, true, "The eraser dropdown", () => dropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, small.Visibility, "Precondition: the small eraser should be shown.");
                    var invoke = GetInvoke(small);
                    if (invoke == null) { return; }
                    invoke.Invoke();
                    Verify.IsTrue(small.IsChecked, "Invoking the small eraser item should select it.");
                    Verify.IsFalse(stroke.IsChecked, "Selecting the small eraser should deselect the stroke eraser.");
                    Verify.IsFalse(large.IsChecked, "Selecting the small eraser should not mark the large eraser.");

                    invoke.Invoke();
                    Verify.IsFalse(small.IsChecked, "Invoking the checked small eraser item should uncheck it.");
                    Verify.IsFalse(stroke.IsChecked, "Unchecking the small eraser should not mark the stroke eraser.");
                    Verify.IsFalse(large.IsChecked, "Unchecking the small eraser should not mark the large eraser.");
                    Verify.AreSame(eraser, toolbar.ActiveTool, "Invoking an eraser mode should keep the eraser active.");
                });
                RunAndWaitForFlyout(flyout, false, "The eraser dropdown", () => dropDown.Collapse());

                RunAndWaitForFlyout(flyout, true, "The eraser dropdown", () => dropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(small.IsChecked, "Opening the dropdown should mark the selected small eraser again, not the default stroke eraser.");
                    Verify.IsFalse(stroke.IsChecked, "Reopening should not mark the stroke eraser.");
                    Verify.IsFalse(large.IsChecked, "Reopening should not mark the large eraser.");
                    Verify.IsFalse(eraser.IsExtensionGlyphShown, "The extension glyph should be hidden while the reopened dropdown is open.");
                });
                RunAndWaitForFlyout(flyout, false, "The eraser dropdown", () => dropDown.Collapse());
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(small.IsChecked, "Closing the dropdown should keep the small eraser marked.");
                    Verify.IsTrue(eraser.IsExtensionGlyphShown, "Closing the dropdown should show the extension glyph again.");
                    Verify.AreSame(eraser, toolbar.ActiveTool, "The eraser should stay active.");
                });
            }
            finally
            {
                CloseIfOpen(flyout);
            }
        }

        // The toolbar does not give its toggle buttons a name or tooltip of its own: an app toggle keeps the name and tooltip
        // the app set, and an app toggle without them gets none. Each toggle reports its kind.
        [TestMethod]
        public void InkToolbarToggleButtonsKeepAppNameAndToolTip()
        {
            InkToolbarCustomToggleButton namedToggle = null;
            InkToolbarCustomToggleButton plainToggle = null;
            InkToolbarRulerButton ruler = null;
            var toolbar = LoadToolbar(t =>
            {
                namedToggle = new InkToolbarCustomToggleButton { Content = "N" };
                AutomationProperties.SetName(namedToggle, "App toggle");
                ToolTipService.SetToolTip(namedToggle, "App tip");
                plainToggle = new InkToolbarCustomToggleButton { Content = "P" };
                ruler = new InkToolbarRulerButton();
                t.Children.Add(namedToggle);
                t.Children.Add(plainToggle);
                t.Children.Add(ruler);
            });
            if (toolbar == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                // The toggle templates are applied (the flow direction state is set in OnApplyTemplate).
                Verify.AreEqual("LeftToRight", GetCurrentState(namedToggle, "FlowDirectionStates"), "Precondition: the named toggle's template should be applied.");
                Verify.AreEqual("LeftToRight", GetCurrentState(plainToggle, "FlowDirectionStates"), "Precondition: the plain toggle's template should be applied.");

                Verify.AreEqual(InkToolbarToggle.Custom, namedToggle.ToggleKind, "An app toggle should report the Custom kind.");
                Verify.AreEqual(InkToolbarToggle.Custom, plainToggle.ToggleKind, "An app toggle should report the Custom kind.");
                Verify.AreEqual(InkToolbarToggle.Ruler, ruler.ToggleKind, "A ruler button should report the Ruler kind.");
                Verify.AreSame(ruler, toolbar.GetToggleButton(InkToolbarToggle.Ruler), "The ruler button should be registered as the ruler toggle.");

                Verify.AreEqual("App toggle", AutomationProperties.GetName(namedToggle), "The toolbar should keep the app toggle's AutomationProperties.Name.");
                Verify.AreEqual("App toggle", FrameworkElementAutomationPeer.CreatePeerForElement(namedToggle)?.GetName(), "UI Automation should report the app's name.");
                Verify.AreEqual("App tip", ToolTipService.GetToolTip(namedToggle) as string, "The toolbar should keep the app toggle's tooltip.");

                Verify.AreEqual(string.Empty, AutomationProperties.GetName(plainToggle), "The toolbar should not name an app toggle the app left unnamed.");
                Verify.IsNull(ToolTipService.GetToolTip(plainToggle), "The toolbar should not give an app toggle without a tooltip an (empty) tooltip.");
            });
        }

        // A screen reader gets the name that the app gives a button of any kind, however and whenever the app gives it, and also
        // when it is the same word as the built-in name. While the app gives none, the button has its built-in name.
        [TestMethod]
        public void InkToolbarButtonsKeepNameFromApp()
        {
            const string xmlns = "xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' xmlns:controls='using:Microsoft.UI.Xaml.Controls'";

            foreach (var (type, builtInWord, builtInName) in new[]
            {
                ("InkToolbarBallpointPenButton", "Ballpoint pen", "Ballpoint pen"),
                ("InkToolbarEraserButton", "Eraser", "Eraser"),
                ("InkToolbarStencilButton", "Ruler", "Measuring tools, Ruler"),
                ("InkToolbarRulerButton", "Ruler", "Ruler"),
            })
            {
                StackPanel root = null;

                // Each way to give a name: in markup and the name that the button has with it, then in code, and how to take it back.
                var ways = new (string Description, string Markup, string NameAtFirst, Action<FrameworkElement, string> Give, Action<FrameworkElement> TakeBack)[]
                {
                    ("a name", "AutomationProperties.Name='From markup'", "From markup",
                        (button, name) => AutomationProperties.SetName(button, name),
                        button => button.ClearValue(AutomationProperties.NameProperty)),
                    ("a name next to a label", "AutomationProperties.Name='From markup' AutomationProperties.LabeledBy='{Binding ElementName=caption}'", "From markup",
                        (button, name) =>
                        {
                            AutomationProperties.SetName(button, name);
                            AutomationProperties.SetLabeledBy(button, root.Children[0]);
                        },
                        button =>
                        {
                            button.ClearValue(AutomationProperties.NameProperty);
                            button.ClearValue(AutomationProperties.LabeledByProperty);
                        }),
                    ("a label", "AutomationProperties.LabeledBy='{Binding ElementName=caption}'", "From a caption",
                        (button, name) =>
                        {
                            ((TextBlock)root.Children[1]).Text = name;
                            AutomationProperties.SetLabeledBy(button, root.Children[1]);
                        },
                        button => button.ClearValue(AutomationProperties.LabeledByProperty)),
                    ("a style", "Style='{StaticResource Named}'", "From a style",
                        (button, name) =>
                        {
                            var style = new Style(button.GetType());
                            style.Setters.Add(new Setter(AutomationProperties.NameProperty, name));
                            button.Style = style;
                        },
                        button => button.ClearValue(FrameworkElement.StyleProperty)),
                    // The binding has no value at first, and loses it again at the end.
                    ("a binding", "AutomationProperties.Name='{Binding}'", builtInName,
                        (button, name) => button.DataContext = name,
                        button => button.DataContext = null),
                };

                RunOnUIThread.Execute(() =>
                {
                    // Two captions, then two buttons for each way: one that has the name from markup, and one that gets it after loading.
                    root = (StackPanel)XamlReader.Load(
                        $"<StackPanel {xmlns}>" +
                        "<StackPanel.Resources>" +
                        $"<Style x:Key='Named' TargetType='controls:{type}'><Setter Property='AutomationProperties.Name' Value='From a style' /></Style>" +
                        "</StackPanel.Resources>" +
                        "<TextBlock x:Name='caption' Text='From a caption' /><TextBlock />" +
                        string.Concat(ways.Select(way => $"<controls:{type} {way.Markup} /><controls:{type} />")) +
                        "</StackPanel>");
                    Content = root;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    // Only the last button gets its binding here. The one before it has to keep the binding from markup.
                    ((FrameworkElement)root.Children.Last()).SetBinding(AutomationProperties.NameProperty, new global::Microsoft.UI.Xaml.Data.Binding());

                    for (int i = 0; i < ways.Length; i++)
                    {
                        foreach (var (child, nameAtFirst, moment) in new[]
                        {
                            (2 * i + 2, ways[i].NameAtFirst, "from markup"),
                            (2 * i + 3, builtInName, "after loading"),
                        })
                        {
                            var button = (FrameworkElement)root.Children[child];
                            var description = $"{type}, {ways[i].Description} {moment}";
                            VerifyAccessibleName(nameAtFirst, button, $"{description}, at first");
                            ways[i].Give(button, builtInWord);
                            VerifyAccessibleName(builtInWord, button, $"{description}, changed to the built-in word");
                            ways[i].Give(button, "From code");
                            VerifyAccessibleName("From code", button, $"{description}, changed");
                            ways[i].TakeBack(button);
                            VerifyAccessibleName(builtInName, button, $"{description}, taken back");
                        }
                    }
                });
            }
        }

        // Selecting another tool or another stencil keeps the name from the app, also one from a binding. The built-in name of
        // the stencil button follows the selected stencil.
        [TestMethod]
        public void InkToolbarButtonsKeepNameFromAppWhenSelectionChanges()
        {
            InkToolbarBallpointPenButton pen = null;
            var toolbar = LoadToolbar(t =>
            {
                pen = new InkToolbarBallpointPenButton();
                AutomationProperties.SetName(pen, "Signature pen");
                t.Children.Add(pen);
            }, withCanvas: false);
            if (toolbar == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(pen, toolbar.ActiveTool, "Precondition: the first pen should be the active tool.");
                VerifyAccessibleName("Signature pen, selected", pen, "The active pen named by the app");
                toolbar.ActiveTool = toolbar.GetToolButton(InkToolbarTool.Pencil);
                Verify.AreEqual(InkToolbarTool.Pencil, toolbar.ActiveTool?.ToolKind, "Precondition: the pencil should be the active tool now.");
                VerifyAccessibleName("Signature pen", pen, "The pen named by the app, after another tool was selected");

                var stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                if (stencil == null) { return; }
                VerifyAccessibleName("Measuring tools, Ruler", stencil, "The stencil button without a name from the app");
                stencil.SelectedStencil = InkToolbarStencilKind.Protractor;
                VerifyAccessibleName("Measuring tools, Protractor", stencil, "The stencil button without a name from the app, after the protractor was selected");

                // The binding gives the word of the selected stencil. It is the app's all the same.
                stencil.SetBinding(AutomationProperties.NameProperty, new global::Microsoft.UI.Xaml.Data.Binding());
                stencil.DataContext = "Protractor";
                stencil.SelectedStencil = InkToolbarStencilKind.Ruler;
                VerifyAccessibleName("Protractor", stencil, "The stencil button with a bound name, after the ruler was selected");
                stencil.DataContext = "Geometry tools";
                VerifyAccessibleName("Geometry tools", stencil, "The stencil button after its bound name has changed");
            });
        }

        // The built-in toggle templates have no flyout direction states, but an app template can add the
        // ButtonFlyoutDirectionStates group the tool buttons use. A toggle with such a template starts in BottomDirection
        // when no toolbar has given it a placement yet, and inside a toolbar it follows ButtonFlyoutPlacement like the tool
        // buttons: Top/Bottom/Auto map directly, and Left/Right are swapped in a right-to-left toolbar.
        [TestMethod]
        public void InkToolbarRetemplatedToggleButtonFollowsFlyoutDirection()
        {
            const string template =
                "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' " +
                "xmlns:controls='using:Microsoft.UI.Xaml.Controls' TargetType='controls:InkToolbarCustomToggleButton'>" +
                "<Grid Width='40' Height='40'>" +
                "<VisualStateManager.VisualStateGroups>" +
                "<VisualStateGroup x:Name='FlowDirectionStates'><VisualState x:Name='LeftToRight' /><VisualState x:Name='RightToLeft' /></VisualStateGroup>" +
                "<VisualStateGroup x:Name='ButtonFlyoutDirectionStates'>" +
                "<VisualState x:Name='BottomDirection' /><VisualState x:Name='TopDirection' /><VisualState x:Name='LeftDirection' /><VisualState x:Name='RightDirection' />" +
                "</VisualStateGroup>" +
                "</VisualStateManager.VisualStateGroups>" +
                "</Grid>" +
                "</ControlTemplate>";

            InkToolbarCustomToggleButton appToggle = null;
            var toolbar = LoadToolbar(t =>
            {
                appToggle = new InkToolbarCustomToggleButton { Template = (ControlTemplate)XamlReader.Load(template) };
                t.Children.Add(appToggle);
            });
            if (toolbar == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                // A toggle outside any toolbar has only its default placement.
                var standalone = new InkToolbarCustomToggleButton { Template = (ControlTemplate)XamlReader.Load(template) };
                var root = toolbar.Parent as Panel;
                Verify.IsNotNull(root, "The toolbar should be hosted in a panel.");
                if (root == null) { return; }
                root.Children.Add(standalone);
                root.UpdateLayout();
                Verify.AreEqual("LeftToRight", GetCurrentState(standalone, "FlowDirectionStates"), "A standalone toggle should be in LeftToRight.");
                Verify.AreEqual("BottomDirection", GetCurrentState(standalone, "ButtonFlyoutDirectionStates"),
                    "A toggle that no toolbar has given a placement should be in BottomDirection.");
                root.Children.Remove(standalone);

                var shown = GetPanelChildren(toolbar);
                Verify.IsTrue(shown.Contains(appToggle), "The retemplated toggle should be shown in the toolbar.");
                Verify.AreEqual("BottomDirection", GetCurrentState(appToggle, "ButtonFlyoutDirectionStates"),
                    "With the default Auto placement the toolbar toggle should be in BottomDirection.");

                foreach (var (flowDirection, placement, expected) in new[]
                {
                    (FlowDirection.LeftToRight, InkToolbarButtonFlyoutPlacement.Top, "TopDirection"),
                    (FlowDirection.LeftToRight, InkToolbarButtonFlyoutPlacement.Left, "LeftDirection"),
                    (FlowDirection.LeftToRight, InkToolbarButtonFlyoutPlacement.Right, "RightDirection"),
                    (FlowDirection.LeftToRight, InkToolbarButtonFlyoutPlacement.Bottom, "BottomDirection"),
                    (FlowDirection.RightToLeft, InkToolbarButtonFlyoutPlacement.Left, "RightDirection"),
                    (FlowDirection.RightToLeft, InkToolbarButtonFlyoutPlacement.Right, "LeftDirection"),
                    (FlowDirection.RightToLeft, InkToolbarButtonFlyoutPlacement.Top, "TopDirection"),
                    (FlowDirection.RightToLeft, InkToolbarButtonFlyoutPlacement.Auto, "BottomDirection"),
                })
                {
                    if (toolbar.FlowDirection != flowDirection)
                    {
                        toolbar.FlowDirection = flowDirection;
                        toolbar.UpdateLayout();
                    }
                    toolbar.ButtonFlyoutPlacement = placement;
                    Verify.AreEqual(expected, GetCurrentState(appToggle, "ButtonFlyoutDirectionStates"),
                        $"Placement {placement} in a {flowDirection} toolbar should put the toggle into {expected}.");
                    Verify.AreEqual(flowDirection == FlowDirection.RightToLeft ? "RightToLeft" : "LeftToRight", GetCurrentState(appToggle, "FlowDirectionStates"),
                        $"Placement {placement} in a {flowDirection} toolbar should keep the toggle's flow direction state.");
                }
            });
        }

        // A stencil button whose SelectedStencil is not a defined stencil kind cannot be turned on: turning the stencil on
        // through the toolbar fails with E_INVALIDARG and shows no stencil. With a defined kind it works again.
        [TestMethod]
        public void InkToolbarStencilWithUndefinedSelectedStencilCannotBeTurnedOn()
        {
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(null, c => canvas = c);
            if (toolbar == null) { return; }

            InkToolbarStencilButton stencil = null;
            InkPresenter presenter = null;
            RunOnUIThread.Execute(() =>
            {
                stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                presenter = canvas?.InkPresenter;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                Verify.IsNotNull(presenter, "The target canvas should have an InkPresenter.");
            });
            if (stencil == null || presenter == null) { return; }

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(toolbar.IsStencilButtonChecked, "Precondition: the stencil should be off.");
                    stencil.SelectedStencil = (InkToolbarStencilKind)42;
                    int hr = CaptureHResult(() => toolbar.IsStencilButtonChecked = true);
                    Log.Comment($"IsStencilButtonChecked = true with SelectedStencil 42: HRESULT 0x{hr:X8}, IsStencilButtonChecked={toolbar.IsStencilButtonChecked}, IsChecked={stencil.IsChecked}");
                    Verify.AreEqual(E_INVALIDARG, hr, "Turning on a stencil whose SelectedStencil is undefined should fail with E_INVALIDARG.");
                    Verify.IsNull(stencil.Ruler, "No ruler should be created for an undefined stencil kind.");
                    Verify.IsNull(stencil.Protractor, "No protractor should be created for an undefined stencil kind.");
                });
                WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, false, "No ruler should be shown for an undefined stencil kind.");

                RunOnUIThread.Execute(() =>
                {
                    stencil.SelectedStencil = InkToolbarStencilKind.Ruler;
                    toolbar.IsStencilButtonChecked = false;
                    toolbar.IsStencilButtonChecked = true;
                    Verify.IsNotNull(stencil.Ruler, "With a defined stencil kind, turning the stencil on should create the ruler.");
                });
                WaitForStencilVisibility(presenter, () => stencil.Ruler?.IsVisible, true, "With a defined stencil kind the ruler should be shown.");
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    stencil.SelectedStencil = InkToolbarStencilKind.Ruler;
                    toolbar.IsStencilButtonChecked = false;
                });
                IdleSynchronizer.Wait();
            }
        }

        // With Windows high contrast on, a pen dropdown filters the pen palette by the HighContrastAdjustment of the
        // InkPresenter the toolbar targets: TargetInkPresenter wins over TargetInkCanvas, and a toolbar without any target
        // uses UseSystemColorsWhenNecessary (keep colors with at least 7:1 contrast against the system background). The
        // system text color is always offered. The OS setting is restored afterwards.
        [TestMethod]
        public void InkToolbarPenDropDownInHighContrastUsesTargetPresenterAdjustment()
        {
            bool initialHighContrast = new AccessibilitySettings().HighContrast;
            Log.Comment($"OS high contrast before the test: {initialHighContrast}");
            bool turnedOn = false;
            try
            {
                if (!initialHighContrast)
                {
                    bool set = SystemHighContrast.TrySet(true, out int error);
                    Verify.IsTrue(set, $"SystemParametersInfo(SPI_SETHIGHCONTRAST, on) should succeed (error {error}).");
                    if (!set) { return; }
                    turnedOn = true;
                    bool on = SystemHighContrast.WaitForState(true, TimeSpan.FromSeconds(60));
                    Verify.IsTrue(on, "AccessibilitySettings.HighContrast should report high contrast within 60 seconds.");
                    if (!on) { return; }
                }
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => MUXControlsTestApp.App.CurrentWindow.Activate());
                IdleSynchronizer.Wait();

                RunHighContrastPenDropDownChecks();
            }
            finally
            {
                if (turnedOn)
                {
                    bool reset = SystemHighContrast.TrySet(false, out int error);
                    bool off = SystemHighContrast.WaitForState(false, TimeSpan.FromSeconds(60));
                    Verify.IsTrue(reset && off, $"The OS high contrast setting should be restored to off (set={reset}, error {error}, off={off}).");
                    IdleSynchronizer.Wait();
                }
                Log.Comment($"OS high contrast after the test: {new AccessibilitySettings().HighContrast} (initially {initialHighContrast}).");
            }
        }

        private void RunHighContrastPenDropDownChecks()
        {
            // White and black can never both reach 7:1 against the same background, and neither can yellow and navy. Against
            // the near-black or near-white background of a high-contrast theme, UseSystemColorsWhenNecessary therefore keeps
            // two of them: a different set than UseOriginalColors (all four) or UseSystemColors (only the system text color).
            // Colors are kept as ARGB values.
            var originals = new uint[] { 0xFFFFFFFF, 0xFF000000, 0xFFFFFF00, 0xFF000080 };
            InkCanvas canvas = null;
            var toolbar = LoadToolbar(null, c => canvas = c);
            if (toolbar == null) { return; }

            InkPresenter otherPresenter = null;
            InkToolbarPenButton pen = null;
            Flyout flyout = null;
            IExpandCollapseProvider dropDown = null;
            RunOnUIThread.Execute(() =>
            {
                pen = toolbar.GetToolButton(InkToolbarTool.BallpointPen) as InkToolbarPenButton;
                Verify.IsNotNull(pen, "The default toolbar should have a ballpoint pen.");
                var root = canvas?.Parent as Panel;
                Verify.IsNotNull(root, "The canvas should be hosted in a panel.");
                if (pen == null || root == null) { return; }

                var brushes = new List<Brush>();
                foreach (var argb in originals)
                {
                    brushes.Add(new SolidColorBrush(FromArgb(argb)));
                }
                pen.Palette = brushes;
                toolbar.ActiveTool = pen;
                var otherCanvas = new InkCanvas { Width = 100, Height = 100 };
                root.Children.Add(otherCanvas);
                Content.UpdateLayout();
                otherPresenter = otherCanvas.InkPresenter;
                Verify.IsNotNull(otherPresenter, "The second canvas should have an InkPresenter.");
                if (otherPresenter == null) { return; }
                canvas.InkPresenter.HighContrastAdjustment = InkHighContrastAdjustment.UseOriginalColors;
                otherPresenter.HighContrastAdjustment = InkHighContrastAdjustment.UseSystemColors;

                flyout = FlyoutBase.GetAttachedFlyout(pen) as Flyout;
                Verify.IsNotNull(flyout, "The ballpoint pen should have a dropdown flyout.");
                dropDown = GetExpandCollapse(pen);
            });
            if (pen == null || otherPresenter == null || flyout == null || dropDown == null) { return; }

            try
            {
                VerifyHighContrastPenPalette(flyout, dropDown, originals, InkHighContrastAdjustment.UseOriginalColors,
                    "TargetInkCanvas with UseOriginalColors");

                RunOnUIThread.Execute(() => toolbar.TargetInkPresenter = otherPresenter);
                IdleSynchronizer.Wait();
                VerifyHighContrastPenPalette(flyout, dropDown, originals, InkHighContrastAdjustment.UseSystemColors,
                    "TargetInkPresenter with UseSystemColors over a TargetInkCanvas with UseOriginalColors");

                RunOnUIThread.Execute(() =>
                {
                    toolbar.TargetInkPresenter = null;
                    toolbar.TargetInkCanvas = null;
                });
                IdleSynchronizer.Wait();
                VerifyHighContrastPenPalette(flyout, dropDown, originals, InkHighContrastAdjustment.UseSystemColorsWhenNecessary,
                    "No target");
            }
            finally
            {
                CloseIfOpen(flyout);
                RunOnUIThread.Execute(() => Content = null);
                IdleSynchronizer.Wait();
            }
        }

        // Opens the pen dropdown, checks its colors against the high-contrast palette expected for the adjustment, and
        // closes it again.
        private static void VerifyHighContrastPenPalette(Flyout flyout, IExpandCollapseProvider dropDown, uint[] originals,
            InkHighContrastAdjustment adjustment, string step)
        {
            // Toggling Windows high contrast can briefly deactivate the test window, causing a newly opened flyout to
            // light-dismiss immediately. Re-activate and retry opening before inspecting the palette.
            bool opened = false;
            for (int attempt = 0; attempt < 3 && !opened; attempt++)
            {
                RunOnUIThread.Execute(() => MUXControlsTestApp.App.CurrentWindow.Activate());
                IdleSynchronizer.Wait();
                opened = TryOpenFlyout(flyout, () => dropDown.Expand());
            }
            Verify.IsTrue(opened, $"{step}: the pen dropdown should open.");
            if (!opened) { return; }

            RunOnUIThread.Execute(() =>
            {
                var palette = FindNamed(flyout.Content, "PenColorPalette") as ItemsControl;
                Verify.IsNotNull(palette, $"{step}: the pen dropdown should contain the color palette.");
                if (palette == null) { return; }

                var settings = new UISettings();
                uint systemText = ToArgb(settings.UIElementColor(UIElementType.WindowText));
                uint background = ToArgb(settings.UIElementColor(UIElementType.Background));
                var expected = new List<uint>();
                foreach (var argb in originals)
                {
                    if (adjustment == InkHighContrastAdjustment.UseOriginalColors ||
                        (adjustment == InkHighContrastAdjustment.UseSystemColorsWhenNecessary && WcagContrastRatio(argb, background) >= 7.0))
                    {
                        expected.Add(argb);
                    }
                }
                if (!expected.Contains(systemText))
                {
                    expected.Add(systemText);
                }
                var actual = new List<uint?>();
                foreach (var item in palette.Items)
                {
                    actual.Add(item is SolidColorBrush brush ? ToArgb(brush.Color) : (uint?)null);
                }
                Log.Comment($"{step}: WindowText={systemText:X8}, Background={background:X8}, " +
                    $"expected=[{string.Join(", ", expected.Select(v => v.ToString("X8")))}], " +
                    $"actual=[{string.Join(", ", actual.Select(v => v.HasValue ? v.Value.ToString("X8") : "non-solid"))}]");

                Verify.AreEqual(expected.Count, actual.Count, $"{step}: number of colors in the high-contrast palette.");
                for (int i = 0; i < Math.Min(expected.Count, actual.Count); i++)
                {
                    Verify.AreEqual(expected[i], actual[i] ?? 0u, $"{step}: high-contrast palette color {i} (ARGB).");
                }
            });
            CloseFlyoutIfOpen(flyout, $"{step}: the pen dropdown", () => dropDown.Collapse());
        }

        private static uint ToArgb(WinColor c)
        {
            return ((uint)c.A << 24) | ((uint)c.R << 16) | ((uint)c.G << 8) | c.B;
        }

        private static WinColor FromArgb(uint argb)
        {
            return ColorHelper.FromArgb((byte)(argb >> 24), (byte)(argb >> 16), (byte)(argb >> 8), (byte)argb);
        }

        // WCAG 2.x contrast ratio of two ARGB colors.
        private static double WcagContrastRatio(uint a, uint b)
        {
            double la = WcagLuminance(a);
            double lb = WcagLuminance(b);
            return (Math.Max(la, lb) + 0.05) / (Math.Min(la, lb) + 0.05);
        }

        private static double WcagLuminance(uint argb)
        {
            Func<uint, double> channel = v =>
            {
                double s = (v & 0xFF) / 255.0;
                return s <= 0.03928 ? s / 12.92 : Math.Pow((s + 0.055) / 1.055, 2.4);
            };
            return 0.2126 * channel(argb >> 16) + 0.7152 * channel(argb >> 8) + 0.0722 * channel(argb);
        }

        // Turns Windows high contrast on or off for the interactive session. Call from the test thread.
        private static class SystemHighContrast
        {
            private const uint SPI_GETHIGHCONTRAST = 0x0042;
            private const uint SPI_SETHIGHCONTRAST = 0x0043;
            private const uint SPIF_SENDCHANGE = 0x0002;
            private const uint HCF_HIGHCONTRASTON = 0x0001;

            [StructLayout(LayoutKind.Sequential)]
            private sealed class HighContrastInfo
            {
                public uint Size;
                public uint Flags;
                public IntPtr DefaultScheme;
            }

            [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
            [return: MarshalAs(UnmanagedType.Bool)]
            private static extern bool SystemParametersInfo(uint action, uint param, [In, Out] HighContrastInfo info, uint winIni);

            public static bool TrySet(bool on, out int error)
            {
                var info = new HighContrastInfo { Size = (uint)Marshal.SizeOf<HighContrastInfo>() };
                if (!SystemParametersInfo(SPI_GETHIGHCONTRAST, info.Size, info, 0))
                {
                    error = Marshal.GetLastWin32Error();
                    return false;
                }
                var update = new HighContrastInfo
                {
                    Size = info.Size,
                    Flags = on ? (info.Flags | HCF_HIGHCONTRASTON) : (info.Flags & ~HCF_HIGHCONTRASTON),
                    DefaultScheme = IntPtr.Zero,
                };
                bool ok = SystemParametersInfo(SPI_SETHIGHCONTRAST, update.Size, update, SPIF_SENDCHANGE);
                error = ok ? 0 : Marshal.GetLastWin32Error();
                Log.Comment($"SPI_SETHIGHCONTRAST {(on ? "on" : "off")}: flags 0x{info.Flags:X} -> 0x{update.Flags:X}, result={ok}, error={error}");
                return ok;
            }

            // Bounded wait for AccessibilitySettings.HighContrast to reach the expected state.
            public static bool WaitForState(bool expected, TimeSpan timeout)
            {
                var settings = new AccessibilitySettings();
                var stopwatch = Stopwatch.StartNew();
                while (settings.HighContrast != expected)
                {
                    if (stopwatch.Elapsed >= timeout)
                    {
                        return false;
                    }
                    global::System.Threading.Tasks.Task.Delay(100).Wait();
                }
                Log.Comment($"High contrast reached {expected} after {stopwatch.ElapsedMilliseconds} ms.");
                return true;
            }
        }

        // A second stencil button in Children is a duplicate: it is not registered or shown, and toggling it does not turn
        // the toolbar's stencils on.
        [TestMethod]
        public void InkToolbarDuplicateStencilButtonDoesNotDriveStencils()
        {
            InkToolbarStencilButton stencil = null;
            InkToolbarStencilButton duplicate = null;
            var toolbar = LoadToolbar(t =>
            {
                stencil = new InkToolbarStencilButton();
                duplicate = new InkToolbarStencilButton();
                t.InitialControls = InkToolbarInitialControls.None;
                t.Children.Add(stencil);
                t.Children.Add(duplicate);
            });
            if (toolbar == null) { return; }

            IToggleProvider duplicateToggle = null;
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, toolbar.Children.Count, "Children should keep both stencil buttons.");
                Verify.AreSame(stencil, toolbar.GetMenuButton(InkToolbarMenuKind.Stencil), "The first stencil button should be registered.");
                Verify.IsNull(VisualTreeHelper.GetParent(duplicate), "The duplicate stencil button should not be shown.");
                Verify.IsNotNull(VisualTreeHelper.GetParent(stencil), "The registered stencil button should be shown.");
                Verify.IsFalse(toolbar.IsStencilButtonChecked, "Precondition: the stencil should be off.");
                duplicateToggle = GetToggle(duplicate);
            });
            if (duplicateToggle == null) { return; }

            RunOnUIThread.Execute(() =>
            {
                duplicateToggle.Toggle();
                Verify.IsFalse(toolbar.IsStencilButtonChecked, "Toggling a duplicate stencil button should not turn the stencil on.");
                Verify.AreEqual(false, stencil.IsChecked, "Toggling a duplicate stencil button should not check the registered one.");
                Verify.IsNull(stencil.Ruler, "Toggling a duplicate stencil button should not show the ruler.");
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(toolbar.IsStencilButtonChecked, "The stencil should stay off.");
                Verify.AreEqual(false, stencil.IsChecked, "The registered stencil button should stay unchecked.");
                Verify.AreSame(stencil, toolbar.GetMenuButton(InkToolbarMenuKind.Stencil), "The first stencil button should stay registered.");
            });
        }

        // Retargeting: setting TargetInkPresenter to the presenter already in use keeps the stencil that is shown (also after
        // switching from the ruler to the protractor), and moving to another canvas hides the shown stencil on the previous
        // canvas and turns the stencil button off.
        [TestMethod]
        public void InkToolbarRetargetingHidesStencilOnPreviousCanvas()
        {
            InkCanvas canvasA = null;
            var toolbar = LoadToolbar(null, c => canvasA = c);
            if (toolbar == null) { return; }

            var dropDown = GetStencilDropDown(toolbar);
            if (dropDown == null) { return; }
            var stencil = dropDown.Stencil;

            InkCanvas canvasB = null;
            InkPresenter presenterA = null, presenterB = null;
            RunOnUIThread.Execute(() =>
            {
                canvasB = new InkCanvas { Width = 400, Height = 200 };
                (canvasA.Parent as Panel)?.Children.Add(canvasB);
                Content.UpdateLayout();
                presenterA = canvasA.InkPresenter;
                presenterB = canvasB.InkPresenter;
                Verify.IsNotNull(presenterB, "The second canvas should have an InkPresenter.");
            });
            IdleSynchronizer.Wait();
            if (presenterA == null || presenterB == null) { return; }

            try
            {
                // Ruler first (turning the stencil on shows the selected ruler), then the protractor from the dropdown.
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(InkToolbarStencilKind.Ruler, stencil.SelectedStencil, "Precondition: the ruler should be the selected stencil.");
                    toolbar.IsStencilButtonChecked = true;
                });
                WaitForStencilVisibility(presenterA, () => stencil.Ruler?.IsVisible, true, "The ruler should be shown.");
                OpenStencilDropDown(dropDown);
                RunOnUIThread.Execute(() => Verify.IsTrue(dropDown.Ruler.IsChecked, "The dropdown should mark the shown ruler."));
                RunAndWaitForFlyout(dropDown.Flyout, false, "The stencil dropdown", () => GetInvoke(dropDown.Protractor)?.Invoke());
                WaitForStencilVisibility(presenterA, () => stencil.Protractor?.IsVisible, true, "The protractor should be shown.");
                WaitForStencilVisibility(presenterA, () => stencil.Ruler?.IsVisible, false, "Switching to the protractor should hide the ruler.");

                // TargetInkPresenter set to the presenter in use: the toolbar re-reads the shown stencil, which is the protractor.
                RunOnUIThread.Execute(() =>
                {
                    toolbar.TargetInkPresenter = presenterA;
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, stencil.SelectedStencil, "The shown protractor should stay the selected stencil.");
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "The stencil button should stay on.");
                    Verify.AreEqual(true, stencil.IsChecked, "The stencil button should stay checked.");
                    Verify.IsTrue(dropDown.Protractor.IsChecked, "The protractor item should stay checked.");
                    Verify.IsFalse(dropDown.Ruler.IsChecked, "The ruler item should stay unchecked.");
                });
                WaitForStencilVisibility(presenterA, () => stencil.Protractor?.IsVisible, true, "The protractor should stay shown.");
                WaitForStencilVisibility(presenterA, () => stencil.Ruler?.IsVisible, false, "The ruler should stay hidden.");
                RunOnUIThread.Execute(() => toolbar.TargetInkPresenter = null);
                IdleSynchronizer.Wait();

                // Move to canvas B while only the protractor shows.
                InkPresenterProtractor protractorA = null;
                RunOnUIThread.Execute(() =>
                {
                    protractorA = stencil.Protractor;
                    Verify.IsNotNull(protractorA, "The protractor on canvas A should be exposed.");
                    toolbar.TargetInkCanvas = canvasB;
                    Verify.IsFalse(toolbar.IsStencilButtonChecked, "No stencil shows on the new canvas, so the stencil button should be off.");
                    Verify.AreEqual(false, stencil.IsChecked, "The stencil button should be unchecked after retargeting.");
                    Verify.IsFalse(stencil.IsExtensionGlyphShown, "An unchecked stencil button should hide its extension glyph.");
                    Verify.IsNull(stencil.Protractor, "The protractor of the previous canvas should no longer be exposed.");
                });
                WaitForStencilVisibility(presenterA, () => protractorA?.IsVisible, false,
                    "Retargeting should hide the protractor on the previous canvas.");

                // Ruler on canvas B, then back to canvas A while only the ruler shows.
                RunOnUIThread.Execute(() =>
                {
                    stencil.SelectedStencil = InkToolbarStencilKind.Ruler;
                    toolbar.IsStencilButtonChecked = true;
                    Verify.IsNotNull(stencil.Ruler, "Turning the stencil on should create the ruler on canvas B.");
                });
                WaitForStencilVisibility(presenterB, () => stencil.Ruler?.IsVisible, true, "The ruler should be shown on canvas B.");
                InkPresenterRuler rulerB = null;
                RunOnUIThread.Execute(() =>
                {
                    rulerB = stencil.Ruler;
                    toolbar.TargetInkCanvas = canvasA;
                    Verify.IsFalse(toolbar.IsStencilButtonChecked, "No stencil shows on canvas A, so the stencil button should be off.");
                    Verify.AreEqual(false, stencil.IsChecked, "The stencil button should be unchecked after retargeting.");
                    Verify.IsNull(stencil.Ruler, "The ruler of the previous canvas should no longer be exposed.");
                });
                WaitForStencilVisibility(presenterB, () => rulerB?.IsVisible, false,
                    "Retargeting should hide the ruler on the previous canvas.");
            }
            finally
            {
                CloseIfOpen(dropDown.Flyout);
            }
        }

        // ---- Helpers --------------------------------------------------------------------------------------------

        // Checks the name that a screen reader gets.
        private static void VerifyAccessibleName(string expected, UIElement element, string description)
        {
            var peer = element == null ? null : FrameworkElementAutomationPeer.CreatePeerForElement(element);
            Verify.IsNotNull(peer, $"{description}: should have an automation peer.");
            Verify.AreEqual(expected, peer?.GetName(), $"{description}: name for screen readers.");
        }

        private sealed class StencilParts
        {
            public InkToolbarStencilButton Stencil;
            public IExpandCollapseProvider ExpandCollapse;
            public Flyout Flyout;
            public InkToolbarFlyoutItem Ruler;
            public InkToolbarFlyoutItem Protractor;
        }

        // Loads an InkToolbar (and, by default, an InkCanvas it targets) and waits for Loaded. Returns null after a
        // failed Verify when the toolbar does not load.
        private InkToolbar LoadToolbar(Action<InkToolbar> configure, Action<InkCanvas> canvasCreated = null, bool withCanvas = true, bool targetCanvas = true)
        {
            InkToolbar toolbar = null;
            bool loaded;
            using (var loadedEvent = new ManualResetEvent(false))
            {
                RoutedEventHandler onLoaded = (s, e) => loadedEvent.Set();
                RunOnUIThread.Execute(() =>
                {
                    toolbar = new InkToolbar();
                    configure?.Invoke(toolbar);
                    toolbar.Loaded += onLoaded;
                    var root = new StackPanel();
                    root.Children.Add(toolbar);
                    if (withCanvas)
                    {
                        var canvas = new InkCanvas { Width = 400, Height = 200 };
                        if (targetCanvas)
                        {
                            toolbar.TargetInkCanvas = canvas;
                        }
                        root.Children.Add(canvas);
                        canvasCreated?.Invoke(canvas);
                    }
                    Content = root;
                    Content.UpdateLayout();
                });
                loaded = loadedEvent.WaitOne(DefaultWaitTimeInMS);
                RunOnUIThread.Execute(() => toolbar.Loaded -= onLoaded);
            }
            Verify.IsTrue(loaded, "The InkToolbar should raise Loaded.");
            IdleSynchronizer.Wait();
            return loaded ? toolbar : null;
        }

        // Runs uiAction on the UI thread and returns whether the flyout raised Opened and remained open.
        private static bool TryOpenFlyout(FlyoutBase flyout, Action uiAction)
        {
            bool opened = false;
            using (var raised = new ManualResetEvent(false))
            {
                EventHandler<object> handler = (s, e) => raised.Set();
                RunOnUIThread.Execute(() => flyout.Opened += handler);
                try
                {
                    RunOnUIThread.Execute(uiAction);
                    opened = raised.WaitOne(DefaultWaitTimeInMS);
                }
                finally
                {
                    RunOnUIThread.Execute(() => flyout.Opened -= handler);
                }
            }
            IdleSynchronizer.Wait();
            if (opened)
            {
                RunOnUIThread.Execute(() => opened = flyout.IsOpen);
            }
            return opened;
        }

        // Closes flyout on the UI thread when still open and waits for Closed, eliminating the TOCTOU window between
        // checking IsOpen and subscribing to Closed while still waiting for Flyout.Closed when the flyout was open.
        private static void CloseFlyoutIfOpen(FlyoutBase flyout, string description, Action uiAction)
        {
            bool subscribed = false;
            bool wasOpen = false;
            using (var closed = new ManualResetEvent(false))
            {
                EventHandler<object> handler = (s, e) => closed.Set();
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (!flyout.IsOpen)
                        {
                            return;
                        }
                        wasOpen = true;
                        flyout.Closed += handler;
                        subscribed = true;
                        uiAction();
                    });
                    if (wasOpen && !closed.WaitOne(DefaultWaitTimeInMS))
                    {
                        bool stillOpen = true;
                        RunOnUIThread.Execute(() => stillOpen = flyout.IsOpen);
                        Verify.IsFalse(stillOpen, $"{description} should close.");
                    }
                }
                finally
                {
                    if (subscribed)
                    {
                        RunOnUIThread.Execute(() => flyout.Closed -= handler);
                    }
                }
            }
            IdleSynchronizer.Wait();
        }

        // Runs uiAction on the UI thread and waits (bounded) for the flyout to raise Opened or Closed.
        private static void RunAndWaitForFlyout(FlyoutBase flyout, bool opened, string description, Action uiAction)
        {
            using (var raised = new ManualResetEvent(false))
            {
                EventHandler<object> handler = (s, e) => raised.Set();
                RunOnUIThread.Execute(() =>
                {
                    if (opened) { flyout.Opened += handler; } else { flyout.Closed += handler; }
                });
                try
                {
                    RunOnUIThread.Execute(uiAction);
                    Verify.IsTrue(raised.WaitOne(DefaultWaitTimeInMS), $"{description} should {(opened ? "open" : "close")}.");
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (opened) { flyout.Opened -= handler; } else { flyout.Closed -= handler; }
                    });
                }
            }
            IdleSynchronizer.Wait();
        }

        private static void CloseIfOpen(FlyoutBase flyout)
        {
            if (flyout == null)
            {
                return;
            }
            RunOnUIThread.Execute(() =>
            {
                if (flyout.IsOpen)
                {
                    flyout.Hide();
                }
            });
            IdleSynchronizer.Wait();
        }

        // Opens and closes the tool's dropdown once, so the toolbar has set up its items. Returns the flyout, or null
        // after a failed Verify.
        private static Flyout OpenAndCloseDropDown(InkToolbarToolButton button, string description)
        {
            Flyout flyout = null;
            IExpandCollapseProvider dropDown = null;
            RunOnUIThread.Execute(() =>
            {
                flyout = FlyoutBase.GetAttachedFlyout(button) as Flyout;
                Verify.IsNotNull(flyout, $"{description} should exist.");
                dropDown = GetExpandCollapse(button);
            });
            if (flyout == null || dropDown == null) { return null; }
            try
            {
                RunAndWaitForFlyout(flyout, true, description, () => dropDown.Expand());
                RunAndWaitForFlyout(flyout, false, description, () => dropDown.Collapse());
            }
            finally
            {
                CloseIfOpen(flyout);
            }
            return flyout;
        }

        // Opens the eraser dropdown, invokes Clear all and returns how often EraseAllClicked was raised.
        private static int InvokeClearAll(InkToolbar toolbar, InkToolbarEraserButton eraser)
        {
            int raised = 0;
            TypedEventHandler<InkToolbar, object> onEraseAll = (s, e) => raised++;
            Flyout flyout = null;
            IExpandCollapseProvider dropDown = null;
            RunOnUIThread.Execute(() =>
            {
                flyout = FlyoutBase.GetAttachedFlyout(eraser) as Flyout;
                dropDown = GetExpandCollapse(eraser);
                toolbar.EraseAllClicked += onEraseAll;
            });
            try
            {
                if (flyout == null || dropDown == null) { return raised; }
                RunAndWaitForFlyout(flyout, true, "The eraser dropdown", () => dropDown.Expand());
                RunOnUIThread.Execute(() =>
                {
                    var item = FindNamed(flyout.Content, "ClearAll") as InkToolbarFlyoutItem;
                    Verify.IsNotNull(item, "The eraser dropdown should contain Clear all.");
                    var invoke = item == null ? null : GetInvoke(item);
                    invoke?.Invoke();
                });
                IdleSynchronizer.Wait();
            }
            finally
            {
                CloseIfOpen(flyout);
                RunOnUIThread.Execute(() => toolbar.EraseAllClicked -= onEraseAll);
            }
            return raised;
        }

        // Returns the stencil button with its dropdown parts, or null after a failed Verify.
        private static StencilParts GetStencilDropDown(InkToolbar toolbar)
        {
            var parts = new StencilParts();
            bool complete = false;
            RunOnUIThread.Execute(() =>
            {
                parts.Stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(parts.Stencil, "The stencil button should be present.");
                if (parts.Stencil == null) { return; }
                parts.ExpandCollapse = GetExpandCollapse(parts.Stencil);
                parts.Flyout = FlyoutBase.GetAttachedFlyout(parts.Stencil) as Flyout;
                Verify.IsNotNull(parts.Flyout, "The stencil button should have a dropdown flyout.");
                if (parts.Flyout == null) { return; }
                parts.Ruler = FindNamed(parts.Flyout.Content, "StencilRuler") as InkToolbarFlyoutItem;
                parts.Protractor = FindNamed(parts.Flyout.Content, "StencilProtractor") as InkToolbarFlyoutItem;
                Verify.IsNotNull(parts.Ruler, "The stencil dropdown should contain the ruler item.");
                Verify.IsNotNull(parts.Protractor, "The stencil dropdown should contain the protractor item.");
                complete = parts.ExpandCollapse != null && parts.Ruler != null && parts.Protractor != null;
            });
            return complete ? parts : null;
        }

        private static void OpenStencilDropDown(StencilParts parts)
        {
            RunAndWaitForFlyout(parts.Flyout, true, "The stencil dropdown", () => parts.ExpandCollapse.Expand());
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(ExpandCollapseState.Expanded, parts.ExpandCollapse.ExpandCollapseState, "The stencil dropdown should report Expanded.");
            });
        }

        private static IExpandCollapseProvider GetExpandCollapse(UIElement element)
        {
            var provider = FrameworkElementAutomationPeer.CreatePeerForElement(element)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
            Verify.IsNotNull(provider, $"{element.GetType().Name} should expose IExpandCollapseProvider.");
            return provider;
        }

        private static IExpandCollapseProvider GetExpandCollapseOnUIThread(UIElement element)
        {
            IExpandCollapseProvider provider = null;
            RunOnUIThread.Execute(() => provider = GetExpandCollapse(element));
            return provider;
        }

        private static ISelectionItemProvider GetSelectionItem(UIElement element)
        {
            var provider = FrameworkElementAutomationPeer.CreatePeerForElement(element)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
            Verify.IsNotNull(provider, $"{element.GetType().Name} should expose ISelectionItemProvider.");
            return provider;
        }

        private static IToggleProvider GetToggle(UIElement element)
        {
            var provider = FrameworkElementAutomationPeer.CreatePeerForElement(element)?.GetPattern(PatternInterface.Toggle) as IToggleProvider;
            Verify.IsNotNull(provider, $"{element.GetType().Name} should expose IToggleProvider.");
            return provider;
        }

        private static IInvokeProvider GetInvoke(InkToolbarFlyoutItem item)
        {
            var provider = FrameworkElementAutomationPeer.CreatePeerForElement(item)?.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
            Verify.IsNotNull(provider, $"'{item.Name}' should expose IInvokeProvider.");
            return provider;
        }

        private static int CaptureHResult(Action action)
        {
            try
            {
                action();
            }
            catch (Exception e)
            {
                return e.HResult;
            }
            return 0;
        }

        // Showing or hiding a stencil is queued to the ink thread (InkPresenter::SetRulerEnabled/SetProtractorEnabled), so
        // the stencil's IsVisible changes after the toolbar call returns. Each read first runs a synchronous presenter call
        // (GetStrokes), which the ink thread runs after the work queued before it, then reads IsVisible on the UI thread;
        // reads repeat until the expected value is seen or DefaultWaitTimeInMS has passed. A missing stencil counts as
        // hidden. Call from the test thread.
        private static void WaitForStencilVisibility(InkPresenter presenter, Func<bool?> readIsVisible, bool expectedVisible, string message)
        {
            var deadline = DateTime.UtcNow.AddMilliseconds(DefaultWaitTimeInMS);
            bool? observed = null;
            while (true)
            {
                RunOnUIThread.Execute(() =>
                {
                    presenter?.StrokeContainer.GetStrokes();
                    observed = readIsVisible();
                });
                if ((observed ?? false) == expectedVisible || DateTime.UtcNow >= deadline)
                {
                    break;
                }
                IdleSynchronizer.Wait();
                global::System.Threading.Tasks.Task.Delay(10).Wait();
            }
            Verify.AreEqual(expectedVisible, observed ?? false,
                $"{message} Last observed IsVisible: {(observed.HasValue ? observed.Value.ToString() : "no stencil")}.");
        }

        // Adds strokes to the canvas through its stroke container.
        private static void AddStrokes(InkCanvas canvas, int count)
        {
            var builder = new global::Windows.UI.Input.Inking.InkStrokeBuilder();
            for (int i = 0; i < count; i++)
            {
                var points = new List<global::Windows.Foundation.Point>
                {
                    new global::Windows.Foundation.Point(10 + 40 * i, 10),
                    new global::Windows.Foundation.Point(30 + 40 * i, 60),
                    new global::Windows.Foundation.Point(50 + 40 * i, 20),
                };
                canvas.InkPresenter.StrokeContainer.AddStroke(builder.CreateStroke(points));
            }
        }

        // Glyph of a stencil dropdown item: the first TextBlock of its content grid.
        private static string GetItemGlyph(InkToolbarFlyoutItem item)
        {
            return ((item?.Content as Panel)?.Children.FirstOrDefault() as TextBlock)?.Text;
        }

        // The toolbar shows its buttons in the template part named "Panel".
        private static List<UIElement> GetPanelChildren(InkToolbar toolbar)
        {
            var panel = FindNamed(toolbar, "Panel") as Panel;
            Verify.IsNotNull(panel, "The InkToolbar template should contain its button panel.");
            return panel?.Children.ToList() ?? new List<UIElement>();
        }

        private static void VerifyPanel(InkToolbar toolbar, UIElement[] expected, string step)
        {
            var actual = GetPanelChildren(toolbar);
            Verify.AreEqual(expected.Length, actual.Count, $"{step}: number of shown buttons.");
            for (int i = 0; i < Math.Min(expected.Length, actual.Count); i++)
            {
                Verify.AreSame(expected[i], actual[i], $"{step}: button at position {i}.");
            }
        }

        // Name of the current state of a visual state group of the control's template root, or null.
        private static string GetCurrentState(Control control, string groupName)
        {
            if (control == null || VisualTreeHelper.GetChildrenCount(control) == 0)
            {
                Verify.Fail($"{control?.GetType().Name ?? "The control"} should have an applied template.");
                return null;
            }
            var root = VisualTreeHelper.GetChild(control, 0) as FrameworkElement;
            var group = root == null ? null : VisualStateManager.GetVisualStateGroups(root).FirstOrDefault(g => g.Name == groupName);
            Verify.IsNotNull(group, $"{control.GetType().Name} should have the {groupName} visual state group.");
            return group?.CurrentState?.Name;
        }

        // Finds a named element at or below root, through the visual tree and, for content that is not shown yet,
        // through panel children and border content.
        private static FrameworkElement FindNamed(DependencyObject root, string name)
        {
            if (root == null)
            {
                return null;
            }
            if (root is FrameworkElement element && element.Name == name)
            {
                return element;
            }
            var children = new List<DependencyObject>();
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                children.Add(VisualTreeHelper.GetChild(root, i));
            }
            if (count == 0)
            {
                if (root is Panel panel) { children.AddRange(panel.Children); }
                else if (root is Border border && border.Child != null) { children.Add(border.Child); }
            }
            foreach (var child in children)
            {
                var found = FindNamed(child, name);
                if (found != null)
                {
                    return found;
                }
            }
            return null;
        }

        private static T FindDescendant<T>(DependencyObject root) where T : class
        {
            if (root == null)
            {
                return null;
            }
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is T match)
                {
                    return match;
                }
                var found = FindDescendant<T>(child);
                if (found != null)
                {
                    return found;
                }
            }
            if (count == 0 && root is Panel panel)
            {
                foreach (var child in panel.Children)
                {
                    if (child is T match) { return match; }
                    var found = FindDescendant<T>(child);
                    if (found != null) { return found; }
                }
            }
            return null;
        }
    }
}
