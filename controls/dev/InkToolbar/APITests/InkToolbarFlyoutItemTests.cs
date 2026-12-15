// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Linq;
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
#else
    using InkToolbarObjectHandler = global::Windows.Foundation.TypedEventHandler<InkToolbar, object>;
#endif

    // The selection/invoke contract of InkToolbarFlyoutItem and its automation peer, both standalone and
    // inside the toolbar's stencil and eraser dropdowns.
    [TestClass]
    public class InkToolbarFlyoutItemTests : InkToolbarApiTestBase
    {
        // In the stencil dropdown only one stencil item can be selected: AddToSelection is rejected while the
        // other item is selected, RemoveFromSelection turns the selected stencil off (and with it the stencil
        // button once the dropdown closes), and AddToSelection selects an item when none is selected.
        [TestMethod]
        public void InkToolbarStencilFlyoutItemSelectionPattern()
        {
            var toolbar = CreateLoadedToolbar(null);
            var dropDown = GetStencilDropDown(toolbar);
            if (dropDown == null)
            {
                return; // GetStencilDropDown logged the failed Verify.
            }

            // Set to false (after a Verify logged the failure) when a provider is missing, to stop the dependent steps.
            bool ok = true;
            try
            {
                OpenDropDown(dropDown);
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(true, dropDown.Ruler.IsChecked, "The ruler item should be selected when the dropdown opens.");
                    Verify.AreEqual(false, dropDown.Protractor.IsChecked, "The protractor item should not be selected.");

                    var protractorSelection = GetSelectionItem(dropDown.Protractor);
                    if (protractorSelection == null) { ok = false; return; }
                    int hr = CaptureHResult(() => protractorSelection.AddToSelection());
                    Verify.AreEqual(UIA_E_INVALIDOPERATION, hr, "AddToSelection should be rejected while the ruler is selected.");
                    Verify.AreEqual(false, dropDown.Protractor.IsChecked, "The rejected item should stay unselected.");
                    Verify.AreEqual(true, dropDown.Ruler.IsChecked, "The selected ruler should stay selected.");
                    Verify.IsTrue(dropDown.Flyout.IsOpen, "A rejected AddToSelection should not close the dropdown.");
                });
                if (!ok) { return; }

                RunAndWaitForFlyoutEvent(dropDown.Flyout, false, "The stencil dropdown", () =>
                {
                    var rulerSelection = GetSelectionItem(dropDown.Ruler);
                    if (rulerSelection == null) { ok = false; return; }
                    // A selected stencil item can be deselected (the stencil group does not require a selection).
                    int removeHr = CaptureHResult(() => rulerSelection.RemoveFromSelection());
                    Verify.AreEqual(0, removeHr, "RemoveFromSelection on the selected ruler item should succeed.");
                    if (removeHr != 0) { ok = false; return; }
                    Verify.AreEqual(false, dropDown.Ruler.IsChecked, "RemoveFromSelection should deselect the ruler.");
                    Verify.IsFalse(rulerSelection.IsSelected, "The ruler should report unselected.");
                    Verify.AreEqual(false, dropDown.Protractor.IsChecked, "RemoveFromSelection must not select the other stencil.");
                });
                IdleSynchronizer.Wait();
                if (!ok) { return; }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(false, dropDown.Stencil.IsChecked, "With no stencil selected the stencil button should be unchecked.");
                    Verify.IsFalse(toolbar.IsStencilButtonChecked, "With no stencil selected IsStencilButtonChecked should be false.");
                });

                OpenDropDown(dropDown);
                RunAndWaitForFlyoutEvent(dropDown.Flyout, false, "The stencil dropdown", () =>
                {
                    Verify.AreEqual(true, dropDown.Ruler.IsChecked, "Reopening should select the ruler again.");
                    dropDown.Ruler.IsChecked = false;

                    var protractorSelection = GetSelectionItem(dropDown.Protractor);
                    if (protractorSelection == null) { ok = false; return; }
                    protractorSelection.AddToSelection();
                    Verify.AreEqual(true, dropDown.Protractor.IsChecked, "AddToSelection should select the protractor when nothing is selected.");
                    Verify.IsTrue(protractorSelection.IsSelected, "The protractor should report selected.");
                    Verify.AreEqual(false, dropDown.Ruler.IsChecked, "The ruler should stay unselected.");
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, dropDown.Stencil.SelectedStencil, "Selecting the protractor item should select the protractor stencil.");
                });
                IdleSynchronizer.Wait();
                if (!ok) { return; }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(true, dropDown.Stencil.IsChecked, "With a stencil selected the stencil button should stay checked.");
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "With a stencil selected IsStencilButtonChecked should stay true.");

                    var selectedProtractor = GetSelectionItem(dropDown.Protractor);
                    if (selectedProtractor == null) { return; }
                    selectedProtractor.AddToSelection();
                    Verify.AreEqual(true, dropDown.Protractor.IsChecked, "AddToSelection on a selected item should keep it selected.");
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, dropDown.Stencil.SelectedStencil, "The selected stencil should not change.");
                    Verify.IsFalse(dropDown.Flyout.IsOpen, "AddToSelection on a selected item should not reopen the dropdown.");
                });
            }
            finally
            {
                CloseIfOpen(dropDown.Flyout);
            }
        }

        // Invoking a stencil item selects that stencil, deselects the other item and closes the dropdown;
        // invoking the other item afterwards switches back.
        [TestMethod]
        public void InkToolbarStencilFlyoutItemInvokeSelectsStencil()
        {
            var toolbar = CreateLoadedToolbar(null);
            var dropDown = GetStencilDropDown(toolbar);
            if (dropDown == null)
            {
                return; // GetStencilDropDown logged the failed Verify.
            }

            // Set to false (after a Verify logged the failure) when a provider is missing, to stop the dependent steps.
            bool ok = true;
            try
            {
                OpenDropDown(dropDown);
                RunAndWaitForFlyoutEvent(dropDown.Flyout, false, "The stencil dropdown", () =>
                {
                    Verify.AreEqual(true, dropDown.Ruler.IsChecked, "The ruler item should be selected when the dropdown opens.");
                    var protractorInvoke = GetInvoke(dropDown.Protractor);
                    if (protractorInvoke == null) { ok = false; return; }
                    protractorInvoke.Invoke();
                    Verify.AreEqual(true, dropDown.Protractor.IsChecked, "Invoke should select the protractor item.");
                    Verify.AreEqual(false, dropDown.Ruler.IsChecked, "Invoke should deselect the ruler item.");
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, dropDown.Stencil.SelectedStencil, "The protractor stencil should be selected.");
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "A stencil should be shown.");
                });
                if (!ok) { return; }

                RunOnUIThread.Execute(() =>
                {
                    var rulerInvoke = GetInvoke(dropDown.Ruler);
                    if (rulerInvoke == null) { return; }
                    rulerInvoke.Invoke();
                    Verify.AreEqual(true, dropDown.Ruler.IsChecked, "Invoke should select the ruler item.");
                    Verify.AreEqual(false, dropDown.Protractor.IsChecked, "Invoke should deselect the protractor item.");
                    Verify.AreEqual(InkToolbarStencilKind.Ruler, dropDown.Stencil.SelectedStencil, "The ruler stencil should be selected again.");
                    Verify.IsFalse(dropDown.Flyout.IsOpen, "Invoking an item while the dropdown is closed should not open it.");
                });
            }
            finally
            {
                CloseIfOpen(dropDown.Flyout);
            }
        }

        // Kind is public, so an app can turn the stencil items into plain Radio items. Invoking a Radio item selects
        // it and deselects the other item of its group; unlike a RadioCheck item, invoking the selected Radio item
        // again keeps it selected, so the stencil stays shown.
        [TestMethod]
        public void InkToolbarStencilRadioKindItemInvokeKeepsItSelected()
        {
            var toolbar = CreateLoadedToolbar(null);
            var dropDown = GetStencilDropDown(toolbar);
            if (dropDown == null)
            {
                return; // GetStencilDropDown logged the failed Verify.
            }

            // Set to false (after a Verify logged the failure) when a provider is missing, to stop the dependent steps.
            bool ok = true;
            try
            {
                OpenDropDown(dropDown);
                RunAndWaitForFlyoutEvent(dropDown.Flyout, false, "The stencil dropdown", () =>
                {
                    dropDown.Ruler.Kind = InkToolbarFlyoutItemKind.Radio;
                    dropDown.Protractor.Kind = InkToolbarFlyoutItemKind.Radio;
                    Verify.AreEqual(true, dropDown.Ruler.IsChecked, "The ruler item should be selected when the dropdown opens.");
                    Verify.AreEqual(false, dropDown.Protractor.IsChecked, "The protractor item should not be selected when the dropdown opens.");
                    var protractorInvoke = GetInvoke(dropDown.Protractor);
                    if (protractorInvoke == null) { ok = false; return; }
                    protractorInvoke.Invoke();
                    Verify.AreEqual(true, dropDown.Protractor.IsChecked, "Invoke should select the Radio protractor item.");
                    Verify.AreEqual(false, dropDown.Ruler.IsChecked, "Invoke should deselect the other Radio item of the group.");
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, dropDown.Stencil.SelectedStencil, "The protractor stencil should be selected.");
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "A stencil should be shown.");
                });
                if (!ok) { return; }

                RunOnUIThread.Execute(() =>
                {
                    var protractorInvoke = GetInvoke(dropDown.Protractor);
                    if (protractorInvoke == null) { ok = false; return; }
                    protractorInvoke.Invoke();
                    Verify.AreEqual(true, dropDown.Protractor.IsChecked, "Invoking the selected Radio item should keep it selected.");
                    Verify.AreEqual(false, dropDown.Ruler.IsChecked, "The ruler item should stay deselected.");
                    Verify.AreEqual(InkToolbarStencilKind.Protractor, dropDown.Stencil.SelectedStencil, "The protractor stencil should stay selected.");
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "The stencil should stay shown.");
                });
                if (!ok) { return; }
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(toolbar.IsStencilButtonChecked, "The stencil should stay shown once pending work ran.");
                    Verify.AreEqual(true, dropDown.Protractor.IsChecked, "The protractor item should stay selected once pending work ran.");
                });
            }
            finally
            {
                CloseIfOpen(dropDown.Flyout);
            }
        }

        // Invoking "Clear all" in the eraser dropdown raises EraseAllClicked once and returns to the last
        // tool that was not the eraser; the item itself is an action and does not stay selected.
        [TestMethod]
        public void InkToolbarEraserClearAllItemInvokeRestoresPreviousTool()
        {
            var toolbar = CreateLoadedToolbar(null);
            InkToolbarToolButton pencil = null;
            InkToolbarToolButton eraser = null;
            IExpandCollapseProvider expandCollapse = null;
            Flyout flyout = null;
            int eraseAllCount = 0;
            object eraseAllSender = null;
            InkToolbarObjectHandler eraseAllHandler = (s, e) =>
            {
                eraseAllCount++;
                eraseAllSender = s;
            };
            // Set (or cleared) after a Verify logged a missing button/provider/flyout, to stop the dependent steps.
            bool ready = false;
            bool ok = true;

            RunOnUIThread.Execute(() =>
            {
                pencil = toolbar.GetToolButton(InkToolbarTool.Pencil);
                eraser = toolbar.GetToolButton(InkToolbarTool.Eraser);
                Verify.IsNotNull(eraser, "The eraser should be present after load.");
                if (eraser == null) { return; }
                toolbar.ActiveTool = pencil;
                toolbar.ActiveTool = eraser;
                toolbar.UpdateLayout();
                expandCollapse = FrameworkElementAutomationPeer.CreatePeerForElement(eraser)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                flyout = FlyoutBase.GetAttachedFlyout(eraser) as Flyout;
                Verify.IsNotNull(expandCollapse, "The eraser should expose IExpandCollapseProvider.");
                Verify.IsNotNull(flyout, "The eraser should have a dropdown flyout.");
                if (expandCollapse == null || flyout == null) { return; }
                ready = true;
                toolbar.EraseAllClicked += eraseAllHandler;
            });
            IdleSynchronizer.Wait();
            if (!ready) { return; }

            try
            {
                RunAndWaitForFlyoutEvent(flyout, true, "The eraser dropdown", () => expandCollapse.Expand());

                RunAndWaitForFlyoutEvent(flyout, false, "The eraser dropdown", () =>
                {
                    var clearAll = (flyout.Content as Panel)?.Children.OfType<InkToolbarFlyoutItem>().FirstOrDefault(i => i.Name == "ClearAll");
                    Verify.IsNotNull(clearAll, "The eraser dropdown should contain Clear all.");
                    if (clearAll == null) { ok = false; return; }
                    Verify.AreEqual(0, eraseAllCount, "EraseAllClicked should not be raised before Clear all is invoked.");
                    var clearAllInvoke = GetInvoke(clearAll);
                    if (clearAllInvoke == null) { ok = false; return; }
                    clearAllInvoke.Invoke();
                    Verify.AreEqual(1, eraseAllCount, "Invoking Clear all should raise EraseAllClicked once.");
                    Verify.AreSame(toolbar, eraseAllSender, "EraseAllClicked should be raised by the toolbar.");
                    Verify.AreSame(pencil, toolbar.ActiveTool, "Clear all should return to the last tool that was not the eraser.");
                    Verify.IsFalse(clearAll.IsChecked, "Clear all is an action and should not stay selected.");
                });
                if (!ok) { return; }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, eraseAllCount, "EraseAllClicked should be raised only once.");
                    Verify.AreSame(pencil, toolbar.ActiveTool, "The pencil should stay active.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => toolbar.EraseAllClicked -= eraseAllHandler);
                CloseIfOpen(flyout);
            }
        }

        // Selection rules of a flyout item outside a toolbar group: Radio items cannot be deselected through
        // UIA, RadioCheck items can; AddToSelection/RemoveFromSelection are no-ops when the state already
        // matches; non-selection kinds and disabled items reject the selection calls without changing state.
        [TestMethod]
        public void InkToolbarFlyoutItemSelectionPatternRulesOutsideToolbar()
        {
            RunOnUIThread.Execute(() =>
            {
                var radio = new InkToolbarFlyoutItem { Kind = InkToolbarFlyoutItemKind.Radio, Content = "Radio" };
                var radioCheck = new InkToolbarFlyoutItem { Kind = InkToolbarFlyoutItemKind.RadioCheck, Content = "RadioCheck" };
                var changingKind = new InkToolbarFlyoutItem { Kind = InkToolbarFlyoutItemKind.Radio, Content = "ChangingKind" };
                var disabled = new InkToolbarFlyoutItem { Kind = InkToolbarFlyoutItemKind.Radio, Content = "Disabled" };
                var host = new StackPanel();
                host.Children.Add(radio);
                host.Children.Add(radioCheck);
                host.Children.Add(changingKind);
                host.Children.Add(disabled);
                Content = host;
                Content.UpdateLayout();

                // Radio: selectable, but UIA cannot deselect it.
                var radioSelection = GetSelectionItem(radio);
                if (radioSelection == null) { return; } // GetSelectionItem logged the failed Verify.
                Verify.IsNull(radioSelection.SelectionContainer, "A flyout item does not report a selection container.");
                radioSelection.AddToSelection();
                Verify.IsTrue(radio.IsChecked, "AddToSelection should select an unselected Radio item.");
                Verify.IsTrue(radioSelection.IsSelected, "The Radio item should report selected.");
                Verify.AreEqual(UIA_E_INVALIDOPERATION, CaptureHResult(() => radioSelection.RemoveFromSelection()),
                    "A selected Radio item cannot be deselected through UIA.");
                Verify.IsTrue(radio.IsChecked, "The Radio item should stay selected.");

                // RadioCheck: can be deselected through UIA.
                var radioCheckSelection = GetSelectionItem(radioCheck);
                if (radioCheckSelection == null) { return; } // GetSelectionItem logged the failed Verify.
                radioCheckSelection.RemoveFromSelection();
                Verify.IsFalse(radioCheck.IsChecked, "RemoveFromSelection on an unselected item should leave it unselected.");
                radioCheckSelection.AddToSelection();
                Verify.IsTrue(radioCheck.IsChecked, "AddToSelection should select the RadioCheck item.");
                radioCheckSelection.AddToSelection();
                Verify.IsTrue(radioCheck.IsChecked, "AddToSelection on a selected item should keep it selected.");
                radioCheckSelection.RemoveFromSelection();
                Verify.IsFalse(radioCheck.IsChecked, "RemoveFromSelection should deselect the RadioCheck item.");
                Verify.IsFalse(radioCheckSelection.IsSelected, "The RadioCheck item should report unselected.");
                radioCheckSelection.Select();
                Verify.IsTrue(radioCheck.IsChecked, "Select should select an unselected RadioCheck item.");
                Verify.IsTrue(radioCheckSelection.IsSelected, "The RadioCheck item should report selected after Select.");
                radioCheckSelection.Select();
                Verify.IsTrue(radioCheck.IsChecked, "Select on a selected RadioCheck item should keep it selected (Select never deselects).");

                // A provider obtained while the item was a Radio item rejects calls after it becomes a Check item.
                var cachedSelection = GetSelectionItem(changingKind);
                if (cachedSelection == null) { return; } // GetSelectionItem logged the failed Verify.
                changingKind.IsChecked = true;
                changingKind.Kind = InkToolbarFlyoutItemKind.Check;
                var changingKindPeer = FrameworkElementAutomationPeer.CreatePeerForElement(changingKind);
                Verify.IsNotNull(changingKindPeer, "The Check item should create an automation peer.");
                if (changingKindPeer == null) { return; }
                Verify.IsNull(changingKindPeer.GetPattern(PatternInterface.SelectionItem), "A Check item should not expose the selection pattern.");
                Verify.IsFalse(cachedSelection.IsSelected, "A Check item is not a selection item, so it reports unselected.");
                Verify.AreEqual(UIA_E_INVALIDOPERATION, CaptureHResult(() => cachedSelection.Select()), "Select on a Check item should be rejected.");
                Verify.AreEqual(UIA_E_INVALIDOPERATION, CaptureHResult(() => cachedSelection.AddToSelection()), "AddToSelection on a Check item should be rejected.");
                Verify.AreEqual(UIA_E_INVALIDOPERATION, CaptureHResult(() => cachedSelection.RemoveFromSelection()), "RemoveFromSelection on a Check item should be rejected.");
                Verify.IsTrue(changingKind.IsChecked, "Rejected calls must not change the Check item.");

                // Disabled items reject every selection change.
                var disabledSelection = GetSelectionItem(disabled);
                if (disabledSelection == null) { return; } // GetSelectionItem logged the failed Verify.
                disabled.IsEnabled = false;
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, CaptureHResult(() => disabledSelection.Select()), "Select on a disabled item should be rejected.");
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, CaptureHResult(() => disabledSelection.AddToSelection()), "AddToSelection on a disabled item should be rejected.");
                Verify.IsFalse(disabled.IsChecked, "A disabled item should stay unselected.");
                disabled.IsChecked = true;
                Verify.AreEqual(UIA_E_ELEMENTNOTENABLED, CaptureHResult(() => disabledSelection.RemoveFromSelection()), "RemoveFromSelection on a disabled item should be rejected.");
                Verify.IsTrue(disabled.IsChecked, "A disabled item should stay selected.");
            });
        }

        // The automation peer names an item after its text: string content, or the second child of composite
        // panel content when that child is a TextBlock; otherwise the name is empty. The class name is fixed.
        [TestMethod]
        public void InkToolbarFlyoutItemAutomationNameAndClassName()
        {
            RunOnUIThread.Execute(() =>
            {
                var composite = new StackPanel();
                composite.Children.Add(new TextBlock { Text = "\uE70F" });
                composite.Children.Add(new TextBlock { Text = "Composite label" });

                var singleChild = new StackPanel();
                singleChild.Children.Add(new TextBlock { Text = "Only child" });

                var noTextChild = new StackPanel();
                noTextChild.Children.Add(new TextBlock { Text = "Icon" });
                noTextChild.Children.Add(new Border());

                var cases = new (InkToolbarFlyoutItem item, string expectedName, string description)[]
                {
                    (new InkToolbarFlyoutItem { Content = "Plain text" }, "Plain text", "string content"),
                    (new InkToolbarFlyoutItem { Content = composite }, "Composite label", "panel whose second child is a TextBlock"),
                    (new InkToolbarFlyoutItem(), string.Empty, "no content"),
                    (new InkToolbarFlyoutItem { Content = singleChild }, string.Empty, "panel with a single child"),
                    (new InkToolbarFlyoutItem { Content = noTextChild }, string.Empty, "panel whose second child is not a TextBlock"),
                    (new InkToolbarFlyoutItem { Content = new TextBlock { Text = "Direct" } }, string.Empty, "a TextBlock (not a string or a panel)"),
                    (new InkToolbarFlyoutItem { Content = 42 }, string.Empty, "a boxed number (not a string)"),
                };

                var host = new StackPanel();
                foreach (var testCase in cases)
                {
                    host.Children.Add(testCase.item);
                }
                Content = host;
                Content.UpdateLayout();

                foreach (var testCase in cases)
                {
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(testCase.item);
                    Verify.IsNotNull(peer, $"An item with {testCase.description} should create an automation peer.");
                    if (peer == null) { continue; } // Verify logged the failure.
                    Verify.AreEqual(testCase.expectedName, peer.GetName(), $"Name of an item with {testCase.description}.");
                    Verify.AreEqual("InkToolbarFlyoutItem", peer.GetClassName(), $"Class name of an item with {testCase.description}.");
                }
            });
        }

        // An item whose Kind is not one of the defined values rejects Invoke with an argument error and keeps
        // its state; it does not expose the selection pattern.
        [TestMethod]
        public void InkToolbarFlyoutItemInvokeWithUndefinedKindIsRejected()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new InkToolbarFlyoutItem { Kind = (InkToolbarFlyoutItemKind)42, Content = "Undefined kind" };
                Content = item;
                Content.UpdateLayout();

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item);
                Verify.IsNotNull(peer, "The item should create an automation peer.");
                if (peer == null) { return; }
                Verify.IsNull(peer.GetPattern(PatternInterface.SelectionItem), "An undefined kind is not a selection item.");
                var invoke = peer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                Verify.IsNotNull(invoke, "Every flyout item exposes IInvokeProvider.");
                if (invoke == null) { return; }

                Verify.AreEqual(E_INVALIDARG, CaptureHResult(() => invoke.Invoke()), "Invoke should reject an undefined kind.");
                Verify.IsFalse(item.IsChecked, "A rejected Invoke must not check the item.");
            });
        }
    }
}
