// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Threading;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Windows.Foundation;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using InkToolbarObjectHandler = global::System.EventHandler<InkToolbar, object>;
    using InkToolbarIsStencilButtonCheckedChangedHandler = global::System.EventHandler<InkToolbar, InkToolbarIsStencilButtonCheckedChangedEventArgs>;
#else
    using InkToolbarObjectHandler = global::Windows.Foundation.TypedEventHandler<InkToolbar, object>;
    using InkToolbarIsStencilButtonCheckedChangedHandler = global::Windows.Foundation.TypedEventHandler<InkToolbar, InkToolbarIsStencilButtonCheckedChangedEventArgs>;
#endif

    // How InkToolbar manages the buttons in its Children collection: registration, display order, removal,
    // and the click/check/indeterminate routing of registered buttons.
    [TestClass]
    public class InkToolbarButtonManagerTests : InkToolbarApiTestBase
    {
        // Buttons added to Children are shown in a fixed order (system pens, app pens, eraser, app tools,
        // stencil, app toggles) regardless of the Children order. A second ballpoint pen and a non-button
        // child are ignored, and removing those ignored children does not affect the accepted buttons.
        [TestMethod]
        public void InkToolbarChildrenRegistrationOrdersButtonsAndIgnoresRejectedChildren()
        {
            InkToolbarBallpointPenButton ballpoint = null;
            InkToolbarBallpointPenButton secondBallpoint = null;
            InkToolbarCustomPenButton customPen = null;
            InkToolbarCustomToolButton customTool = null;
            InkToolbarCustomToggleButton customToggle = null;
            TextBlock nonButton = null;

            var toolbar = CreateLoadedToolbar(t =>
            {
                ballpoint = new InkToolbarBallpointPenButton();
                secondBallpoint = new InkToolbarBallpointPenButton();
                customPen = new InkToolbarCustomPenButton();
                customTool = new InkToolbarCustomToolButton();
                customToggle = new InkToolbarCustomToggleButton();
                nonButton = new TextBlock { Text = "Not a toolbar button" };

                // Deliberately different from the display order.
                t.Children.Add(customToggle);
                t.Children.Add(customTool);
                t.Children.Add(nonButton);
                t.Children.Add(ballpoint);
                t.Children.Add(customPen);
                t.Children.Add(secondBallpoint);
            });

            UIElement[] expectedOrder = null;
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(6, toolbar.Children.Count, "Children keeps every element the app added.");
                Verify.AreSame(ballpoint, toolbar.GetToolButton(InkToolbarTool.BallpointPen),
                    "The first ballpoint pen in Children is the toolbar's ballpoint pen; auto-population must not replace it.");

                var pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                var highlighter = toolbar.GetToolButton(InkToolbarTool.Highlighter);
                var eraser = toolbar.GetToolButton(InkToolbarTool.Eraser);
                var stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil);
                Verify.IsNotNull(pencil, "InitialControls=All should still add the pencil.");
                Verify.IsNotNull(highlighter, "InitialControls=All should still add the highlighter.");
                Verify.IsNotNull(eraser, "InitialControls=All should still add the eraser.");
                Verify.IsNotNull(stencil, "InitialControls=All should still add the stencil button.");

                expectedOrder = new UIElement[] { ballpoint, pencil, highlighter, customPen, eraser, customTool, stencil, customToggle };
                VerifyPanelChildren(toolbar, expectedOrder,
                    "Pens, app pens, eraser, app tools, stencil and app toggles should be shown in that order; the second ballpoint and the TextBlock are not shown");
            });

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(toolbar.Children.Remove(secondBallpoint), "The ignored ballpoint should be removable from Children.");
                Verify.IsTrue(toolbar.Children.Remove(nonButton), "The TextBlock should be removable from Children.");
                toolbar.UpdateLayout();

                Verify.AreEqual(4, toolbar.Children.Count, "Only the two removed elements should leave Children.");
                Verify.AreSame(ballpoint, toolbar.GetToolButton(InkToolbarTool.BallpointPen),
                    "Removing the ignored second ballpoint must not unregister the accepted ballpoint.");
                VerifyPanelChildren(toolbar, expectedOrder, "Removing ignored children must not change the shown buttons");
            });
        }

        // Each kind of toolbar button supplied through Children is unregistered when it leaves Children
        // through Remove, RemoveAt or replacement; the remaining buttons stay registered and shown, and a removed
        // tool's clicks no longer change the active tool.
        [TestMethod]
        public void InkToolbarChildrenRemovalUnregistersEachButtonKind()
        {
            InkToolbarBallpointPenButton ballpoint = null;
            InkToolbarPencilButton pencil = null;
            InkToolbarHighlighterButton highlighter = null;
            InkToolbarHighlighterButton replacementHighlighter = null;
            InkToolbarEraserButton eraser = null;
            InkToolbarStencilButton stencil = null;
            InkToolbarRulerButton ruler = null;

            var toolbar = CreateLoadedToolbar(t =>
            {
                t.InitialControls = InkToolbarInitialControls.None;
                ballpoint = new InkToolbarBallpointPenButton();
                pencil = new InkToolbarPencilButton();
                highlighter = new InkToolbarHighlighterButton();
                replacementHighlighter = new InkToolbarHighlighterButton();
                eraser = new InkToolbarEraserButton();
                stencil = new InkToolbarStencilButton();
                ruler = new InkToolbarRulerButton();
                t.Children.Add(ballpoint);
                t.Children.Add(pencil);
                t.Children.Add(highlighter);
                t.Children.Add(eraser);
                t.Children.Add(stencil);
                t.Children.Add(ruler);
            });

            int activeToolChangedCount = 0;
            InkToolbarObjectHandler activeToolChangedHandler = (s, e) => activeToolChangedCount++;
            ISelectionItemProvider ballpointSelection = null;
            ISelectionItemProvider pencilSelection = null;
            ISelectionItemProvider highlighterSelection = null;
            ISelectionItemProvider eraserSelection = null;
            bool ready = false;

            // Runs a step on the UI thread, then lets queued check-state work run before the next step.
            void Step(Action uiAction)
            {
                RunOnUIThread.Execute(uiAction);
                IdleSynchronizer.Wait();
            }

            // Selecting a removed (and therefore inactive) tool must leave the active tool and ActiveToolChanged alone.
            void VerifyRemovedToolIsInert(ISelectionItemProvider removedSelection, InkToolbarToolButton expectedActive, string name)
            {
                int countBefore = 0;
                Step(() =>
                {
                    Verify.AreSame(expectedActive, toolbar.ActiveTool, $"Before selecting the removed {name}, the active tool should be unchanged.");
                    countBefore = activeToolChangedCount;
                    removedSelection.Select();
                });
                Step(() =>
                {
                    Verify.AreSame(expectedActive, toolbar.ActiveTool, $"Selecting the removed {name} must not change the active tool.");
                    Verify.AreEqual(countBefore, activeToolChangedCount, $"Selecting the removed {name} must not raise ActiveToolChanged.");
                });
            }

            try
            {
                Step(() =>
                {
                    Verify.AreSame(ballpoint, toolbar.GetToolButton(InkToolbarTool.BallpointPen), "The app ballpoint should be registered.");
                    Verify.AreSame(pencil, toolbar.GetToolButton(InkToolbarTool.Pencil), "The app pencil should be registered.");
                    Verify.AreSame(highlighter, toolbar.GetToolButton(InkToolbarTool.Highlighter), "The app highlighter should be registered.");
                    Verify.AreSame(eraser, toolbar.GetToolButton(InkToolbarTool.Eraser), "The app eraser should be registered.");
                    Verify.AreSame(stencil, toolbar.GetMenuButton(InkToolbarMenuKind.Stencil), "The app stencil button should be registered.");
                    Verify.AreSame(ruler, toolbar.GetToggleButton(InkToolbarToggle.Ruler), "The app ruler button should be registered.");
                    VerifyPanelChildren(toolbar, new UIElement[] { ballpoint, pencil, highlighter, eraser, stencil },
                        "All app tool and stencil buttons should be shown", ignore: ruler);

                    ballpointSelection = FrameworkElementAutomationPeer.CreatePeerForElement(ballpoint)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    pencilSelection = FrameworkElementAutomationPeer.CreatePeerForElement(pencil)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    highlighterSelection = FrameworkElementAutomationPeer.CreatePeerForElement(highlighter)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    eraserSelection = FrameworkElementAutomationPeer.CreatePeerForElement(eraser)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    Verify.IsNotNull(ballpointSelection, "The ballpoint should expose ISelectionItemProvider.");
                    Verify.IsNotNull(pencilSelection, "The pencil should expose ISelectionItemProvider.");
                    Verify.IsNotNull(highlighterSelection, "The highlighter should expose ISelectionItemProvider.");
                    Verify.IsNotNull(eraserSelection, "The eraser should expose ISelectionItemProvider.");
                    if (ballpointSelection == null || pencilSelection == null || highlighterSelection == null || eraserSelection == null) { return; } // Verify logged the failure.
                    ready = true;

                    // Activate a tool that stays registered while the ballpoint and pencil are removed.
                    toolbar.ActiveTool = highlighter;
                    toolbar.ActiveToolChanged += activeToolChangedHandler;
                });
                if (!ready) { return; }

                // Remove by instance.
                Step(() =>
                {
                    Verify.IsTrue(toolbar.Children.Remove(ballpoint), "Remove(ballpoint) should succeed.");
                    toolbar.UpdateLayout();
                    Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.BallpointPen), "A removed ballpoint should no longer be returned.");
                    Verify.AreSame(pencil, toolbar.GetToolButton(InkToolbarTool.Pencil), "Removing the ballpoint must keep the pencil.");
                    VerifyPanelChildren(toolbar, new UIElement[] { pencil, highlighter, eraser, stencil },
                        "The removed ballpoint should leave the toolbar", ignore: ruler);
                });
                VerifyRemovedToolIsInert(ballpointSelection, highlighter, "ballpoint");

                // Remove by index.
                Step(() =>
                {
                    toolbar.Children.RemoveAt(toolbar.Children.IndexOf(pencil));
                    toolbar.UpdateLayout();
                    Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.Pencil), "A pencil removed by index should no longer be returned.");
                    Verify.AreSame(highlighter, toolbar.GetToolButton(InkToolbarTool.Highlighter), "Removing the pencil must keep the highlighter.");
                });
                VerifyRemovedToolIsInert(pencilSelection, highlighter, "pencil");

                // Replace in place: the old highlighter is unregistered and the new one takes its slot.
                Step(() =>
                {
                    toolbar.ActiveTool = eraser;
                    toolbar.Children[toolbar.Children.IndexOf(highlighter)] = replacementHighlighter;
                    toolbar.UpdateLayout();
                    Verify.AreSame(replacementHighlighter, toolbar.GetToolButton(InkToolbarTool.Highlighter),
                        "Replacing the highlighter in Children should register the replacement.");
                    VerifyPanelChildren(toolbar, new UIElement[] { replacementHighlighter, eraser, stencil },
                        "The replacement highlighter should be shown instead of the original", ignore: ruler);
                });
                VerifyRemovedToolIsInert(highlighterSelection, eraser, "original highlighter");

                Step(() =>
                {
                    toolbar.ActiveTool = replacementHighlighter;
                    Verify.IsTrue(toolbar.Children.Remove(eraser), "Remove(eraser) should succeed.");
                    Verify.IsTrue(toolbar.Children.Remove(ruler), "Remove(ruler) should succeed.");
                    toolbar.UpdateLayout();
                    Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.Eraser), "A removed eraser should no longer be returned.");
                    Verify.IsNull(toolbar.GetToggleButton(InkToolbarToggle.Ruler), "A removed ruler should no longer be returned.");
                    Verify.AreSame(stencil, toolbar.GetMenuButton(InkToolbarMenuKind.Stencil), "Removing the eraser and ruler must keep the stencil.");
                });
                VerifyRemovedToolIsInert(eraserSelection, replacementHighlighter, "eraser");

                Step(() =>
                {
                    Verify.IsTrue(toolbar.Children.Remove(stencil), "Remove(stencil) should succeed.");
                    toolbar.UpdateLayout();
                    Verify.IsNull(toolbar.GetMenuButton(InkToolbarMenuKind.Stencil), "A removed stencil button should no longer be returned.");
                    Verify.AreSame(replacementHighlighter, toolbar.GetToolButton(InkToolbarTool.Highlighter),
                        "The replacement highlighter should stay registered to the end.");
                    VerifyPanelChildren(toolbar, new UIElement[] { replacementHighlighter }, "Only the replacement highlighter should remain");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => toolbar.ActiveToolChanged -= activeToolChangedHandler);
            }
        }

        // App pens, tools and toggles are removed individually from the middle and last positions while the
        // others keep their order; Clear removes all of them, and a removed button can be added again.
        [TestMethod]
        public void InkToolbarChildrenRemovalOfAppButtonsKeepsRemainingOrder()
        {
            var pens = new InkToolbarCustomPenButton[3];
            var tools = new InkToolbarCustomToolButton[2];
            var toggles = new InkToolbarCustomToggleButton[3];

            var toolbar = CreateLoadedToolbar(t =>
            {
                t.InitialControls = InkToolbarInitialControls.None;
                for (int i = 0; i < pens.Length; i++) { pens[i] = new InkToolbarCustomPenButton(); t.Children.Add(pens[i]); }
                for (int i = 0; i < tools.Length; i++) { tools[i] = new InkToolbarCustomToolButton(); t.Children.Add(tools[i]); }
                for (int i = 0; i < toggles.Length; i++) { toggles[i] = new InkToolbarCustomToggleButton(); t.Children.Add(toggles[i]); }
            });

            RunOnUIThread.Execute(() =>
            {
                VerifyPanelChildren(toolbar, new UIElement[] { pens[0], pens[1], pens[2], tools[0], tools[1], toggles[0], toggles[1], toggles[2] },
                    "App pens, tools and toggles should be shown in Children order within their groups");

                Verify.IsTrue(toolbar.Children.Remove(pens[1]), "Removing the middle app pen should succeed.");
                Verify.IsTrue(toolbar.Children.Remove(tools[1]), "Removing the last app tool should succeed.");
                Verify.IsTrue(toolbar.Children.Remove(toggles[1]), "Removing the middle app toggle should succeed.");
                toolbar.UpdateLayout();
                VerifyPanelChildren(toolbar, new UIElement[] { pens[0], pens[2], tools[0], toggles[0], toggles[2] },
                    "Removed app buttons should leave the toolbar while the rest keep their order");

                Verify.IsTrue(toolbar.Children.Remove(toggles[2]), "Removing the last app toggle should succeed.");
                toolbar.UpdateLayout();
                VerifyPanelChildren(toolbar, new UIElement[] { pens[0], pens[2], tools[0], toggles[0] },
                    "Removing the last app toggle should keep the first one");

                toolbar.Children.Clear();
                toolbar.UpdateLayout();
                Verify.AreEqual(0, toolbar.Children.Count, "Clear should empty Children.");
                VerifyPanelChildren(toolbar, new UIElement[0], "Clear should remove every app button from the toolbar");

                toolbar.Children.Add(pens[1]);
                toolbar.UpdateLayout();
                VerifyPanelChildren(toolbar, new UIElement[] { pens[1] }, "A button removed earlier should be accepted again when re-added");
            });
        }

        // A click (raised by the selection or toggle pattern) on a registered button drives the toolbar;
        // after the button leaves Children, its clicks and check changes no longer do.
        [TestMethod]
        public void InkToolbarRemovedButtonsNoLongerDriveToolbar()
        {
            InkToolbarCustomToolButton customTool = null;
            InkToolbarRulerButton ruler = null;
            var toolbar = CreateLoadedToolbar(t =>
            {
                customTool = new InkToolbarCustomToolButton();
                ruler = new InkToolbarRulerButton();
                t.Children.Add(customTool);
                t.Children.Add(ruler);
            });

            int activeToolChangedCount = 0;
            InkToolbarObjectHandler activeToolChangedHandler = (s, e) => activeToolChangedCount++;
            ISelectionItemProvider toolSelection = null;
            IToggleProvider rulerToggle = null;
            InkToolbarToolButton pencil = null;
            bool ready = false;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    toolbar.ActiveToolChanged += activeToolChangedHandler;
                    pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                    Verify.IsNotNull(pencil, "The auto-populated pencil should exist.");
                    Verify.AreSame(ruler, toolbar.GetToggleButton(InkToolbarToggle.Ruler), "The app ruler should be registered.");

                    toolSelection = FrameworkElementAutomationPeer.CreatePeerForElement(customTool)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    rulerToggle = FrameworkElementAutomationPeer.CreatePeerForElement(ruler)?.GetPattern(PatternInterface.Toggle) as IToggleProvider;
                    Verify.IsNotNull(toolSelection, "The app tool should expose ISelectionItemProvider.");
                    Verify.IsNotNull(rulerToggle, "The ruler should expose IToggleProvider.");
                    if (toolSelection == null || rulerToggle == null) { return; } // Verify logged the failure.
                    ready = true;

                    toolSelection.Select();
                    Verify.AreSame(customTool, toolbar.ActiveTool, "Selecting a registered app tool should make it the active tool.");
                    Verify.AreEqual(1, activeToolChangedCount, "ActiveToolChanged should be raised once.");

                    rulerToggle.Toggle();
                    Verify.AreEqual(true, ruler.IsChecked, "Toggle should check the ruler.");
                    Verify.IsTrue(toolbar.IsRulerButtonChecked, "Clicking a registered ruler should set IsRulerButtonChecked.");
                    rulerToggle.Toggle();
                    Verify.AreEqual(false, ruler.IsChecked, "A second Toggle should uncheck the ruler.");
                    Verify.IsFalse(toolbar.IsRulerButtonChecked, "Clicking the registered ruler again should clear IsRulerButtonChecked.");
                });
                IdleSynchronizer.Wait();
                if (!ready) { return; }

                RunOnUIThread.Execute(() =>
                {
                    toolbar.ActiveTool = pencil;
                    Verify.AreEqual(2, activeToolChangedCount, "Activating the pencil should raise ActiveToolChanged.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(toolbar.Children.Remove(customTool), "Remove(customTool) should succeed.");
                    Verify.IsTrue(toolbar.Children.Remove(ruler), "Remove(ruler) should succeed.");
                    toolbar.UpdateLayout();
                    Verify.IsNull(toolbar.GetToggleButton(InkToolbarToggle.Ruler), "The removed ruler should no longer be returned.");
                    Verify.IsFalse(GetPanelChildren(toolbar).Contains(customTool), "The removed app tool should leave the toolbar.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    toolSelection.Select();
                    Verify.AreEqual(true, customTool.IsChecked, "The removed button still checks itself when selected.");
                    Verify.AreSame(pencil, toolbar.ActiveTool, "Selecting a removed app tool must not change the active tool.");

                    rulerToggle.Toggle();
                    Verify.AreEqual(true, ruler.IsChecked, "The removed ruler still toggles itself.");
                    Verify.IsFalse(toolbar.IsRulerButtonChecked, "Clicking a removed ruler must not change IsRulerButtonChecked.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(pencil, toolbar.ActiveTool, "Pending work must not activate the removed app tool.");
                    Verify.AreEqual(2, activeToolChangedCount, "No ActiveToolChanged should follow the removed button's clicks.");
                    Verify.IsFalse(toolbar.IsRulerButtonChecked, "IsRulerButtonChecked should stay false.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => toolbar.ActiveToolChanged -= activeToolChangedHandler);
            }
        }

        // With several app tools, removing one tool from the middle or the front of Children detaches only that
        // tool: its clicks no longer change the active tool, while the remaining tools keep activating.
        [TestMethod]
        public void InkToolbarRemovedAppToolsAmongSeveralNoLongerDriveToolbar()
        {
            var tools = new InkToolbarCustomToolButton[3];
            InkToolbarCustomPenButton pen = null;
            var toolbar = CreateLoadedToolbar(t =>
            {
                t.InitialControls = InkToolbarInitialControls.None;
                pen = new InkToolbarCustomPenButton();
                t.Children.Add(pen);
                for (int i = 0; i < tools.Length; i++)
                {
                    tools[i] = new InkToolbarCustomToolButton();
                    t.Children.Add(tools[i]);
                }
            });

            int activeToolChangedCount = 0;
            InkToolbarObjectHandler activeToolChangedHandler = (s, e) => activeToolChangedCount++;
            var selections = new ISelectionItemProvider[tools.Length];
            ISelectionItemProvider penSelection = null;
            bool ready = false;

            // Runs a step on the UI thread, then lets queued check-state work run before the next step.
            void Step(Action uiAction)
            {
                RunOnUIThread.Execute(uiAction);
                IdleSynchronizer.Wait();
            }

            try
            {
                Step(() =>
                {
                    Verify.AreSame(pen, toolbar.ActiveTool, "The app pen should be active after load.");
                    VerifyPanelChildren(toolbar, new UIElement[] { pen, tools[0], tools[1], tools[2] }, "The app pen and tools should be shown");
                    for (int i = 0; i < tools.Length; i++)
                    {
                        selections[i] = FrameworkElementAutomationPeer.CreatePeerForElement(tools[i])?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                        Verify.IsNotNull(selections[i], $"App tool {i} should expose ISelectionItemProvider.");
                    }
                    penSelection = FrameworkElementAutomationPeer.CreatePeerForElement(pen)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    Verify.IsNotNull(penSelection, "The app pen should expose ISelectionItemProvider.");
                    if (penSelection == null || selections.Any(s => s == null)) { return; } // Verify logged the failure.
                    ready = true;
                    toolbar.ActiveToolChanged += activeToolChangedHandler;
                });
                if (!ready) { return; }

                // Remove the middle tool; its clicks must no longer reach the toolbar.
                Step(() =>
                {
                    Verify.IsTrue(toolbar.Children.Remove(tools[1]), "Removing the middle app tool should succeed.");
                    toolbar.UpdateLayout();
                    VerifyPanelChildren(toolbar, new UIElement[] { pen, tools[0], tools[2] }, "The middle app tool should leave the toolbar");
                });
                Step(() => selections[1].Select());
                Step(() =>
                {
                    Verify.AreSame(pen, toolbar.ActiveTool, "Selecting the removed middle tool must not change the active tool.");
                    Verify.AreEqual(0, activeToolChangedCount, "Selecting the removed middle tool must not raise ActiveToolChanged.");
                });

                // The remaining tools keep activating.
                Step(() =>
                {
                    selections[0].Select();
                    Verify.AreSame(tools[0], toolbar.ActiveTool, "Selecting the first app tool should activate it.");
                    Verify.AreEqual(1, activeToolChangedCount, "Activating the first app tool should raise ActiveToolChanged once.");
                });
                Step(() =>
                {
                    selections[2].Select();
                    Verify.AreSame(tools[2], toolbar.ActiveTool, "Selecting the last app tool should activate it.");
                    Verify.AreEqual(2, activeToolChangedCount, "Activating the last app tool should raise ActiveToolChanged once more.");
                });

                // Remove the first tool while the last one is active.
                Step(() =>
                {
                    Verify.IsTrue(toolbar.Children.Remove(tools[0]), "Removing the first app tool should succeed.");
                    toolbar.UpdateLayout();
                    VerifyPanelChildren(toolbar, new UIElement[] { pen, tools[2] }, "The first app tool should leave the toolbar");
                });
                Step(() => selections[0].Select());
                Step(() =>
                {
                    Verify.AreSame(tools[2], toolbar.ActiveTool, "Selecting the removed first tool must not change the active tool.");
                    Verify.AreEqual(2, activeToolChangedCount, "Selecting the removed first tool must not raise ActiveToolChanged.");
                });

                // The last tool, still registered, can be activated again after another tool was active.
                Step(() =>
                {
                    penSelection.Select();
                    Verify.AreSame(pen, toolbar.ActiveTool, "Selecting the app pen should activate it.");
                    Verify.AreEqual(3, activeToolChangedCount, "Activating the app pen should raise ActiveToolChanged.");
                });
                Step(() =>
                {
                    selections[2].Select();
                    Verify.AreSame(tools[2], toolbar.ActiveTool, "The remaining last app tool should still activate.");
                    Verify.AreEqual(4, activeToolChangedCount, "Reactivating the last app tool should raise ActiveToolChanged.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => toolbar.ActiveToolChanged -= activeToolChangedHandler);
            }
        }

        // The selection pattern of a tool button raises its Click: an inactive tool becomes active without
        // opening its dropdown, and the active tool opens its dropdown. The toggle pattern of an app toggle
        // checks it without touching the ruler state.
        [TestMethod]
        public void InkToolbarButtonClickActivatesToolThenOpensItsDropDown()
        {
            InkToolbarCustomToggleButton customToggle = null;
            var toolbar = CreateLoadedToolbar(t =>
            {
                customToggle = new InkToolbarCustomToggleButton();
                t.Children.Add(customToggle);
            });

            int activeToolChangedCount = 0;
            InkToolbarObjectHandler activeToolChangedHandler = (s, e) => activeToolChangedCount++;
            InkToolbarToolButton pencil = null;
            ISelectionItemProvider pencilSelection = null;
            IExpandCollapseProvider pencilExpandCollapse = null;
            Flyout pencilFlyout = null;
            bool ready = false;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    toolbar.ActiveToolChanged += activeToolChangedHandler;
                    pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                    var ballpoint = toolbar.GetToolButton(InkToolbarTool.BallpointPen);
                    Verify.AreSame(ballpoint, toolbar.ActiveTool, "The ballpoint should be active after load.");
                    Verify.IsNotNull(pencil, "The auto-populated pencil should exist.");
                    if (pencil == null) { return; } // Verify logged the failure.

                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(pencil);
                    pencilSelection = peer?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    pencilExpandCollapse = peer?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                    pencilFlyout = FlyoutBase.GetAttachedFlyout(pencil) as Flyout;
                    Verify.IsNotNull(pencilSelection, "The pencil should expose ISelectionItemProvider.");
                    Verify.IsNotNull(pencilExpandCollapse, "The pencil should expose IExpandCollapseProvider.");
                    Verify.IsNotNull(pencilFlyout, "The pencil should have a dropdown flyout.");
                    if (pencilSelection == null || pencilExpandCollapse == null || pencilFlyout == null) { return; } // Verify logged the failure.
                    ready = true;

                    pencilSelection.Select();
                    Verify.AreSame(pencil, toolbar.ActiveTool, "Selecting an inactive tool should activate it.");
                    Verify.AreEqual(1, activeToolChangedCount, "ActiveToolChanged should be raised once.");
                    Verify.AreEqual(ExpandCollapseState.Collapsed, pencilExpandCollapse.ExpandCollapseState,
                        "Activating a tool with a normal click should not open its dropdown.");
                    Verify.IsFalse(pencilFlyout.IsOpen, "The pencil flyout should stay closed.");
                });
                IdleSynchronizer.Wait();
                if (!ready) { return; }

                RunAndWaitForFlyoutEvent(pencilFlyout, true, "The pencil dropdown", () =>
                {
                    pencilSelection.Select();
                    Verify.AreEqual(ExpandCollapseState.Expanded, pencilExpandCollapse.ExpandCollapseState,
                        "Clicking the already active tool should open its dropdown.");
                    Verify.AreSame(pencil, toolbar.ActiveTool, "The pencil should stay active.");
                    Verify.AreEqual(1, activeToolChangedCount, "Opening the dropdown should not raise ActiveToolChanged.");
                });

                RunAndWaitForFlyoutEvent(pencilFlyout, false, "The pencil dropdown", () => pencilExpandCollapse.Collapse());

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(ExpandCollapseState.Collapsed, pencilExpandCollapse.ExpandCollapseState, "The dropdown should be closed.");

                    var toggle = FrameworkElementAutomationPeer.CreatePeerForElement(customToggle)?.GetPattern(PatternInterface.Toggle) as IToggleProvider;
                    Verify.IsNotNull(toggle, "The app toggle should expose IToggleProvider.");
                    if (toggle == null) { return; } // Verify logged the failure.
                    toggle.Toggle();
                    Verify.AreEqual(true, customToggle.IsChecked, "Toggle should check the app toggle.");
                    Verify.IsFalse(toolbar.IsRulerButtonChecked, "An app toggle must not drive IsRulerButtonChecked.");
                    Verify.AreSame(pencil, toolbar.ActiveTool, "An app toggle must not change the active tool.");
                    toggle.Toggle();
                    Verify.AreEqual(false, customToggle.IsChecked, "A second Toggle should uncheck the app toggle.");
                    Verify.IsFalse(toolbar.IsRulerButtonChecked, "IsRulerButtonChecked should stay false.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    toolbar.ActiveToolChanged -= activeToolChangedHandler;
                    if (pencilFlyout != null && pencilFlyout.IsOpen) { pencilFlyout.Hide(); }
                });
                IdleSynchronizer.Wait();
            }
        }

        // The toolbar does not support an indeterminate stencil button: setting IsChecked to null is treated
        // as unchecked, so IsStencilButtonChecked turns off and the button ends up unchecked.
        [TestMethod]
        public void InkToolbarIndeterminateStencilButtonIsTreatedAsUnchecked()
        {
            var toolbar = CreateLoadedToolbar(null);
            InkToolbarStencilButton stencil = null;
            int changedCount = 0;
            InkToolbarIsStencilButtonCheckedChangedEventArgs lastArgs = null;
            bool ready = false;
            InkToolbarIsStencilButtonCheckedChangedHandler handler = (s, e) =>
            {
                changedCount++;
                lastArgs = e;
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                    Verify.IsNotNull(stencil, "The stencil button should be present after load.");
                    if (stencil == null) { return; } // Verify logged the failure.
                    ready = true;
                    toolbar.IsStencilButtonChecked = true;
                    Verify.AreEqual(true, stencil.IsChecked, "IsStencilButtonChecked=true should check the stencil button.");
                });
                IdleSynchronizer.Wait();
                if (!ready) { return; }

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "The stencil should still be checked once pending work ran.");
                    toolbar.IsStencilButtonCheckedChanged += handler;

                    stencil.IsChecked = null;

                    Verify.IsFalse(toolbar.IsStencilButtonChecked, "An indeterminate stencil button should turn IsStencilButtonChecked off.");
                    Verify.AreEqual(false, stencil.IsChecked, "The stencil button should end up unchecked, not indeterminate.");
                    Verify.AreEqual(1, changedCount, "IsStencilButtonCheckedChanged should be raised once.");
                    Verify.AreSame(stencil, lastArgs?.StencilButton, "The event should name the stencil button.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(toolbar.IsStencilButtonChecked, "IsStencilButtonChecked should stay off after pending work ran.");
                    Verify.AreEqual(false, stencil.IsChecked, "The stencil button should stay unchecked.");
                    Verify.AreEqual(1, changedCount, "No further IsStencilButtonCheckedChanged should be raised.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => toolbar.IsStencilButtonCheckedChanged -= handler);
            }
        }

        // Without system pens the first app pen becomes the active tool (app tools are never picked);
        // without any pen nothing is activated.
        [TestMethod]
        public void InkToolbarFirstAppPenBecomesActiveWithoutSystemPens()
        {
            InkToolbarCustomToolButton customTool = null;
            InkToolbarCustomPenButton firstPen = null;
            InkToolbarCustomPenButton secondPen = null;
            var toolbar = CreateLoadedToolbar(t =>
            {
                t.InitialControls = InkToolbarInitialControls.None;
                customTool = new InkToolbarCustomToolButton();
                firstPen = new InkToolbarCustomPenButton();
                secondPen = new InkToolbarCustomPenButton();
                t.Children.Add(customTool);
                t.Children.Add(firstPen);
                t.Children.Add(secondPen);
            });

            RunOnUIThread.Execute(() =>
            {
                Verify.AreSame(firstPen, toolbar.ActiveTool, "The first app pen should be active when there are no system pens.");
                Verify.AreEqual(true, firstPen.IsChecked, "The active app pen should be shown checked.");
                Verify.AreEqual(false, customTool.IsChecked, "The app tool should not be checked.");
                VerifyPanelChildren(toolbar, new UIElement[] { firstPen, secondPen, customTool }, "App pens should be shown before app tools");
            });

            InkToolbarCustomToolButton onlyTool = null;
            var toolbarWithoutPens = CreateLoadedToolbar(t =>
            {
                t.InitialControls = InkToolbarInitialControls.None;
                onlyTool = new InkToolbarCustomToolButton();
                t.Children.Add(onlyTool);
            });

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(toolbarWithoutPens.ActiveTool, "Without any pen no tool should be activated.");
                Verify.AreEqual(false, onlyTool.IsChecked, "The app tool should not be checked.");
                VerifyPanelChildren(toolbarWithoutPens, new UIElement[] { onlyTool }, "The app tool should be shown");
            });
        }

        // GetToolButton, GetToggleButton and GetMenuButton return the single built-in button of a kind. App
        // (custom) kinds can have any number of buttons, so those lookups return null even while app buttons of
        // that kind are registered, and an undefined menu kind returns null instead of failing.
        [TestMethod]
        public void InkToolbarButtonLookupsReturnNullForAppAndUndefinedKinds()
        {
            InkToolbarCustomPenButton customPen = null;
            InkToolbarCustomToolButton customTool = null;
            InkToolbarCustomToggleButton customToggle = null;
            InkToolbarRulerButton ruler = null;
            var toolbar = CreateLoadedToolbar(t =>
            {
                customPen = new InkToolbarCustomPenButton();
                customTool = new InkToolbarCustomToolButton();
                customToggle = new InkToolbarCustomToggleButton();
                ruler = new InkToolbarRulerButton();
                t.Children.Add(customPen);
                t.Children.Add(customTool);
                t.Children.Add(customToggle);
                t.Children.Add(ruler);
            });

            RunOnUIThread.Execute(() =>
            {
                var shown = GetPanelChildren(toolbar);
                Verify.IsTrue(shown.Contains(customPen), "The app pen should be registered and shown.");
                Verify.IsTrue(shown.Contains(customTool), "The app tool should be registered and shown.");
                Verify.IsTrue(shown.Contains(customToggle), "The app toggle should be registered and shown.");

                Verify.IsNotNull(toolbar.GetToolButton(InkToolbarTool.BallpointPen), "The built-in ballpoint pen should be returned.");
                Verify.AreSame(ruler, toolbar.GetToggleButton(InkToolbarToggle.Ruler), "The app-supplied ruler is the toolbar's ruler.");
                Verify.IsNotNull(toolbar.GetMenuButton(InkToolbarMenuKind.Stencil), "The built-in stencil button should be returned.");

                Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.CustomPen), "GetToolButton(CustomPen) has no single button to return.");
                Verify.IsNull(toolbar.GetToolButton(InkToolbarTool.CustomTool), "GetToolButton(CustomTool) has no single button to return.");
                Verify.IsNull(toolbar.GetToggleButton(InkToolbarToggle.Custom), "GetToggleButton(Custom) has no single button to return.");
                Verify.IsNull(toolbar.GetMenuButton((InkToolbarMenuKind)1), "GetMenuButton with an undefined menu kind should return null.");
            });
        }

        // The same app button instance can be in Children more than once; it is registered and shown only once.
        // Clearing Children unregisters it (the extra entries are ignored), so its clicks no longer drive the
        // toolbar, and adding it again afterwards registers it normally.
        [TestMethod]
        public void InkToolbarDuplicateAppButtonEntriesAreShownOnceAndClearedTogether()
        {
            InkToolbarCustomPenButton customPen = null;
            InkToolbarCustomToolButton customTool = null;
            InkToolbarCustomToggleButton customToggle = null;
            var toolbar = CreateLoadedToolbar(t =>
            {
                customPen = new InkToolbarCustomPenButton();
                customTool = new InkToolbarCustomToolButton();
                customToggle = new InkToolbarCustomToggleButton();
                t.Children.Add(customPen);
                t.Children.Add(customTool);
                t.Children.Add(customToggle);
                t.Children.Add(customToggle);
                t.Children.Add(customTool);
                t.Children.Add(customPen);
            });

            int activeToolChangedCount = 0;
            InkToolbarObjectHandler activeToolChangedHandler = (s, e) => activeToolChangedCount++;
            InkToolbarToolButton ballpoint = null;
            UIElement[] builtIns = null;
            ISelectionItemProvider penSelection = null;
            ISelectionItemProvider toolSelection = null;
            bool ready = false;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    ballpoint = toolbar.GetToolButton(InkToolbarTool.BallpointPen);
                    var pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                    var highlighter = toolbar.GetToolButton(InkToolbarTool.Highlighter);
                    var eraser = toolbar.GetToolButton(InkToolbarTool.Eraser);
                    var stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil);
                    Verify.IsNotNull(ballpoint, "InitialControls=All should add the ballpoint pen.");
                    Verify.IsNotNull(pencil, "InitialControls=All should add the pencil.");
                    Verify.IsNotNull(highlighter, "InitialControls=All should add the highlighter.");
                    Verify.IsNotNull(eraser, "InitialControls=All should add the eraser.");
                    Verify.IsNotNull(stencil, "InitialControls=All should add the stencil button.");
                    if (ballpoint == null || pencil == null || highlighter == null || eraser == null || stencil == null) { return; } // Verify logged the failure.

                    Verify.AreEqual(6, toolbar.Children.Count, "Children keeps every entry the app added, including the repeated ones.");
                    Verify.AreSame(ballpoint, toolbar.ActiveTool, "The ballpoint pen should be the initial active tool.");
                    builtIns = new UIElement[] { ballpoint, pencil, highlighter, eraser, stencil };
                    VerifyPanelChildren(toolbar, new UIElement[] { ballpoint, pencil, highlighter, customPen, eraser, customTool, stencil, customToggle },
                        "Each app button should be shown once although it is in Children twice");

                    penSelection = FrameworkElementAutomationPeer.CreatePeerForElement(customPen)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    toolSelection = FrameworkElementAutomationPeer.CreatePeerForElement(customTool)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                    Verify.IsNotNull(penSelection, "The app pen should expose ISelectionItemProvider.");
                    Verify.IsNotNull(toolSelection, "The app tool should expose ISelectionItemProvider.");
                    if (penSelection == null || toolSelection == null) { return; } // Verify logged the failure.
                    ready = true;
                    toolbar.ActiveToolChanged += activeToolChangedHandler;

                    toolbar.Children.Clear();
                    toolbar.UpdateLayout();
                    Verify.AreEqual(0, toolbar.Children.Count, "Clear should empty Children.");
                    VerifyPanelChildren(toolbar, builtIns, "Clear should remove the app buttons and keep the built-in buttons");
                });
                IdleSynchronizer.Wait();
                if (!ready) { return; }

                RunOnUIThread.Execute(() =>
                {
                    penSelection.Select();
                    toolSelection.Select();
                    Verify.AreSame(ballpoint, toolbar.ActiveTool, "Selecting app buttons that were cleared must not change the active tool.");
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreSame(ballpoint, toolbar.ActiveTool, "Pending work must not activate a cleared app button.");
                    Verify.AreEqual(0, activeToolChangedCount, "No ActiveToolChanged should follow clicks on cleared app buttons.");

                    // The cleared tool checked itself when selected; reset it so that selecting it again is a real click.
                    customTool.IsChecked = false;
                    toolbar.Children.Add(customTool);
                    toolbar.UpdateLayout();
                    VerifyPanelChildren(toolbar, new UIElement[] { builtIns[0], builtIns[1], builtIns[2], builtIns[3], customTool, builtIns[4] },
                        "The cleared app tool should be shown again once re-added");
                    toolSelection.Select();
                    Verify.AreSame(customTool, toolbar.ActiveTool, "The re-added app tool should drive the toolbar again.");
                    Verify.AreEqual(1, activeToolChangedCount, "Activating the re-added app tool should raise ActiveToolChanged once.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => toolbar.ActiveToolChanged -= activeToolChangedHandler);
            }
        }

        // An app may keep a ruler button it supplied after its InkToolbar is gone. When the toolbar is released the
        // ruler must be left as an ordinary toggle button: clicking it still checks and unchecks it and no longer
        // reaches the released toolbar. Releasing the toolbar is best effort (it depends on the garbage collector), so
        // the test only logs whether it happened; the toggle checks hold either way.
        [TestMethod]
        public void InkToolbarAppRulerButtonOutlivingItsToolbarStillToggles()
        {
            InkToolbarRulerButton ruler = null;
            WeakReference toolbarReference = CreateToolbarWithAppRuler(r => ruler = r);
            Verify.IsNotNull(ruler, "The app ruler should have been created.");
            if (ruler == null) { return; } // Verify logged the failure.

            RunOnUIThread.Execute(() => Content = null);
            IdleSynchronizer.Wait();
            for (int attempt = 0; attempt < 5 && toolbarReference.IsAlive; attempt++)
            {
                RunOnUIThread.Execute(() =>
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                });
                IdleSynchronizer.Wait();
            }
            if (toolbarReference.IsAlive)
            {
                Log.Warning("The InkToolbar was not collected, so this run clicks the ruler of a live toolbar and does not exercise the released-toolbar path.");
            }
            else
            {
                Log.Comment("The InkToolbar wrapper was collected before the ruler is clicked.");
            }

            RunOnUIThread.Execute(() =>
            {
                var rulerToggle = FrameworkElementAutomationPeer.CreatePeerForElement(ruler)?.GetPattern(PatternInterface.Toggle) as IToggleProvider;
                Verify.IsNotNull(rulerToggle, "The ruler should expose IToggleProvider.");
                if (rulerToggle == null) { return; } // Verify logged the failure.
                rulerToggle.Toggle();
                Verify.AreEqual(true, ruler.IsChecked, "Clicking the ruler after its toolbar was released should check it.");
                rulerToggle.Toggle();
                Verify.AreEqual(false, ruler.IsChecked, "Clicking the ruler again should uncheck it.");
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(false, ruler.IsChecked, "The ruler should stay unchecked once pending work ran."));
        }

        // Kept out of line so that no local of the calling test keeps the toolbar alive.
        [MethodImpl(MethodImplOptions.NoInlining)]
        private WeakReference CreateToolbarWithAppRuler(Action<InkToolbarRulerButton> receiveRuler)
        {
            InkToolbarRulerButton ruler = null;
            var toolbar = CreateLoadedToolbar(t =>
            {
                ruler = new InkToolbarRulerButton();
                t.Children.Add(ruler);
            });
            RunOnUIThread.Execute(() =>
                Verify.AreSame(ruler, toolbar.GetToggleButton(InkToolbarToggle.Ruler), "The app ruler should be registered."));
            receiveRuler(ruler);
            return new WeakReference(toolbar);
        }

        // An app may replace or remove the stencil button's dropdown (FlyoutBase.SetAttachedFlyout). Without a
        // dropdown, or with a dropdown that has no content, IsStencilButtonChecked still checks and unchecks the
        // stencil button and raises IsStencilButtonCheckedChanged; with the original dropdown restored, turning
        // the stencil on selects the matching dropdown item again.
        [TestMethod]
        public void InkToolbarStencilWithoutDropDownContentStillTogglesStencil()
        {
            var toolbar = CreateLoadedToolbar(null);
            InkToolbarStencilButton stencil = null;
            FlyoutBase originalFlyout = null;
            int changedCount = 0;
            InkToolbarIsStencilButtonCheckedChangedEventArgs lastArgs = null;
            bool ready = false;
            InkToolbarIsStencilButtonCheckedChangedHandler handler = (s, e) =>
            {
                changedCount++;
                lastArgs = e;
            };

            void TurnStencilOnAndOff(string dropDown, int expectedCountBefore)
            {
                RunOnUIThread.Execute(() =>
                {
                    toolbar.IsStencilButtonChecked = true;
                    Verify.AreEqual(true, stencil.IsChecked, $"IsStencilButtonChecked=true should check the stencil button {dropDown}.");
                    Verify.AreEqual(expectedCountBefore + 1, changedCount, $"Turning the stencil on {dropDown} should raise IsStencilButtonCheckedChanged.");
                    Verify.AreSame(stencil, lastArgs?.StencilButton, $"The event should name the stencil button {dropDown}.");
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, lastArgs?.StencilKind, $"The event should report the selected stencil {dropDown}.");
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, $"The stencil should stay on after pending work ran {dropDown}.");
                    toolbar.IsStencilButtonChecked = false;
                    Verify.AreEqual(false, stencil.IsChecked, $"IsStencilButtonChecked=false should uncheck the stencil button {dropDown}.");
                    Verify.AreEqual(expectedCountBefore + 2, changedCount, $"Turning the stencil off {dropDown} should raise IsStencilButtonCheckedChanged.");
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(toolbar.IsStencilButtonChecked, $"The stencil should stay off after pending work ran {dropDown}.");
                    Verify.AreEqual(false, stencil.IsChecked, $"The stencil button should stay unchecked {dropDown}.");
                });
            }

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                    Verify.IsNotNull(stencil, "The stencil button should be present after load.");
                    if (stencil == null) { return; } // Verify logged the failure.
                    originalFlyout = FlyoutBase.GetAttachedFlyout(stencil);
                    Verify.IsNotNull(originalFlyout, "The stencil button should have a dropdown.");
                    if (originalFlyout == null) { return; } // Verify logged the failure.
                    ready = true;

                    stencil.SelectedStencil = InkToolbarStencilKind.Protractor;
                    toolbar.IsStencilButtonCheckedChanged += handler;
                    FlyoutBase.SetAttachedFlyout(stencil, null);
                });
                IdleSynchronizer.Wait();
                if (!ready) { return; }

                TurnStencilOnAndOff("without a dropdown", 0);

                RunOnUIThread.Execute(() => FlyoutBase.SetAttachedFlyout(stencil, new Flyout()));
                TurnStencilOnAndOff("with an empty dropdown", 2);

                RunOnUIThread.Execute(() =>
                {
                    FlyoutBase.SetAttachedFlyout(stencil, originalFlyout);
                    toolbar.IsStencilButtonChecked = true;
                    Verify.AreEqual(true, stencil.IsChecked, "IsStencilButtonChecked=true should check the stencil button with its dropdown restored.");
                    var items = ((originalFlyout as Flyout)?.Content as Panel)?.Children.OfType<InkToolbarFlyoutItem>().ToList();
                    Verify.IsNotNull(items, "The restored dropdown should still hold its items.");
                    if (items == null) { return; } // Verify logged the failure.
                    var protractorItem = items.FirstOrDefault(i => i.Name == "StencilProtractor");
                    var rulerItem = items.FirstOrDefault(i => i.Name == "StencilRuler");
                    Verify.IsNotNull(protractorItem, "The restored dropdown should contain the protractor item.");
                    Verify.IsNotNull(rulerItem, "The restored dropdown should contain the ruler item.");
                    Verify.AreEqual(true, protractorItem?.IsChecked, "With its dropdown back, showing the protractor should select the protractor item.");
                    Verify.AreEqual(false, rulerItem?.IsChecked, "The ruler item should not be selected.");
                });
                IdleSynchronizer.Wait();
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    toolbar.IsStencilButtonCheckedChanged -= handler;
                    if (stencil != null && originalFlyout != null)
                    {
                        FlyoutBase.SetAttachedFlyout(stencil, originalFlyout);
                    }
                });
            }
        }
    }
}
