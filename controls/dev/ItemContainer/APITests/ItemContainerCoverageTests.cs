// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using System;
using System.Threading;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // API tests for ItemContainer behaviors that the original ItemContainerTests do not exercise on a templated container:
    // enabling/disabling, replacing the Child, the SelectionItem add/remove provider methods and the invoked event args.
    [TestClass]
    public class ItemContainerCoverageTests : ApiTestBase
    {
        // Scenario: a templated, unselected ItemContainer is disabled, selected while disabled, re-enabled, then disabled again.
        // Expected: the DisabledStates group follows IsEnabled (Disabled / Enabled) and while disabled the CombinedStates group
        //   shows the plain Normal state that matches IsSelected (no pointer-over or pressed state).
        // A failure means: disabling a templated container does not cancel its pointer state or does not refresh its visual states.
        [TestMethod]
        [TestProperty("Description", "Verifies IsEnabled changes on a templated ItemContainer update the DisabledStates and CombinedStates visual state groups.")]
        public void VerifyIsEnabledChangesUpdateDisabledAndCombinedStates()
        {
            ItemContainer itemContainer = null;
            using var enabledChanged = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                itemContainer = new ItemContainer()
                {
                    Width = 120,
                    Height = 60,
                    Child = new TextBlock() { Text = "ItemContainer" }
                };
                Content = itemContainer;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(itemContainer.IsEnabled, "An ItemContainer is enabled by default.");
                Verify.AreEqual("Enabled", GetCurrentStateName(itemContainer, "DisabledStates"), "Enabled container starts in the Enabled state.");
                Verify.AreEqual("Single", GetCurrentStateName(itemContainer, "MultiSelectStates"), "Default MultiSelectMode shows the Single state.");
                VerifyIsUnpressedCombinedState(itemContainer, isSelected: false);

                Log.Comment("Disabling the unselected ItemContainer.");
                // IsEnabledChanged is raised asynchronously; the container's own handler was attached first.
                itemContainer.IsEnabledChanged += (sender, args) =>
                {
                    try { enabledChanged.Set(); } catch (ObjectDisposedException) { }
                };
                itemContainer.IsEnabled = false;
            });
            Verify.IsTrue(enabledChanged.WaitOne(DefaultWaitTimeInMS), "IsEnabledChanged must be raised.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(itemContainer.IsEnabled);
                Verify.IsFalse(itemContainer.IsSelected, "Disabling must not change IsSelected.");
                Verify.AreEqual("Disabled", GetCurrentStateName(itemContainer, "DisabledStates"), "Disabled container shows the Disabled state.");
                Verify.AreEqual("UnselectedNormal", GetCurrentStateName(itemContainer, "CombinedStates"), "Disabled unselected container shows UnselectedNormal.");
                Verify.AreEqual("Single", GetCurrentStateName(itemContainer, "MultiSelectStates"), "Disabling must not change the MultiSelectStates group.");

                Log.Comment("Selecting the ItemContainer while it is disabled.");
                itemContainer.IsSelected = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Disabled", GetCurrentStateName(itemContainer, "DisabledStates"), "Selecting a disabled container keeps it Disabled.");
                Verify.AreEqual("SelectedNormal", GetCurrentStateName(itemContainer, "CombinedStates"), "Disabled selected container shows SelectedNormal.");

                Log.Comment("Re-enabling the selected ItemContainer.");
                itemContainer.IsEnabled = true;
            });
            Verify.IsTrue(enabledChanged.WaitOne(DefaultWaitTimeInMS), "IsEnabledChanged must be raised.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(itemContainer.IsEnabled);
                Verify.IsTrue(itemContainer.IsSelected, "Re-enabling must not change IsSelected.");
                Verify.AreEqual("Enabled", GetCurrentStateName(itemContainer, "DisabledStates"), "Re-enabled container returns to the Enabled state.");
                VerifyIsUnpressedCombinedState(itemContainer, isSelected: true);

                Log.Comment("Disabling the selected ItemContainer.");
                itemContainer.IsEnabled = false;
            });
            Verify.IsTrue(enabledChanged.WaitOne(DefaultWaitTimeInMS), "IsEnabledChanged must be raised.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(itemContainer.IsSelected, "Disabling must not change IsSelected.");
                Verify.AreEqual("Disabled", GetCurrentStateName(itemContainer, "DisabledStates"), "Disabled container shows the Disabled state again.");
                Verify.AreEqual("SelectedNormal", GetCurrentStateName(itemContainer, "CombinedStates"), "Disabled selected container shows SelectedNormal.");

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: the Child of an already templated ItemContainer is replaced by another element and then restored.
        // Expected: the new child becomes the first child of the PART_ContainerRoot panel, the old child is removed from the
        //   visual tree, and the other template parts stay in place (the child count does not change).
        // A failure means: a Child change after template application leaves the old child in the tree or does not show the new one.
        [TestMethod]
        [TestProperty("Description", "Verifies replacing the Child of a templated ItemContainer swaps the child inside PART_ContainerRoot.")]
        public void VerifyChildReplacementAfterTemplateSwapsChildInContainerRoot()
        {
            ItemContainer itemContainer = null;
            Border firstChild = null;
            TextBlock secondChild = null;

            RunOnUIThread.Execute(() =>
            {
                firstChild = new Border() { Width = 40, Height = 20 };
                secondChild = new TextBlock() { Text = "Second child" };
                itemContainer = new ItemContainer() { Child = firstChild };
                Content = itemContainer;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Panel containerRoot = GetContainerRoot(itemContainer);
                int templateChildCount = containerRoot.Children.Count;

                Verify.AreSame(firstChild, containerRoot.Children[0], "Child set before template application is the first child of PART_ContainerRoot.");
                Verify.AreSame(containerRoot, VisualTreeHelper.GetParent(firstChild));

                Log.Comment("Replacing the Child after the template was applied.");
                itemContainer.Child = secondChild;

                Verify.AreSame(secondChild, itemContainer.Child);
                Verify.AreSame(secondChild, containerRoot.Children[0], "The new child is inserted at index 0 of PART_ContainerRoot.");
                Verify.AreSame(containerRoot, VisualTreeHelper.GetParent(secondChild));
                Verify.IsFalse(containerRoot.Children.Contains(firstChild), "The replaced child is removed from PART_ContainerRoot.");
                Verify.IsNull(VisualTreeHelper.GetParent(firstChild), "The replaced child no longer has a visual parent.");
                Verify.AreEqual(templateChildCount, containerRoot.Children.Count, "Replacing the child keeps the other template parts.");

                Content.UpdateLayout();
                Verify.IsTrue(secondChild.ActualWidth > 0, "The new child is measured and arranged inside the container.");

                Log.Comment("Restoring the original Child.");
                itemContainer.Child = firstChild;

                Verify.AreSame(firstChild, containerRoot.Children[0], "The restored child is back at index 0.");
                Verify.AreSame(containerRoot, VisualTreeHelper.GetParent(firstChild));
                Verify.IsFalse(containerRoot.Children.Contains(secondChild), "The second child is removed again.");
                Verify.IsNull(VisualTreeHelper.GetParent(secondChild));
                Verify.AreEqual(templateChildCount, containerRoot.Children.Count);

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: the SelectionItem provider of a templated ItemContainer is used through AddToSelection/RemoveFromSelection,
        //   then with CanUserSelect=UserCannotSelect; the peer's localized control type is read.
        // Expected: AddToSelection selects and RemoveFromSelection deselects (both idempotent); with UserCannotSelect the
        //   SelectionItem pattern is not offered, AddToSelection is refused, but RemoveFromSelection still deselects; the localized
        //   control type is not the ItemContainer default name and does not depend on AutomationProperties.Name.
        // A failure means: UIA clients cannot add/remove an ItemContainer to/from the selection or see a wrong control type.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemContainerAutomationPeer AddToSelection/RemoveFromSelection, the UserCannotSelect pattern refusal and LocalizedControlType.")]
        public void VerifySelectionItemProviderAddRemoveAndControlType()
        {
            ItemContainer itemContainer = null;

            RunOnUIThread.Execute(() =>
            {
                itemContainer = new ItemContainer() { Width = 100, Height = 40 };
                Content = itemContainer;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                AutomationPeer peer = FrameworkElementAutomationPeer.CreatePeerForElement(itemContainer);
                Verify.IsNotNull(peer);
                Verify.IsTrue(peer is ItemContainerAutomationPeer, "ItemContainer creates an ItemContainerAutomationPeer.");

                ISelectionItemProvider selectionItemProvider = peer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
                Verify.IsNotNull(selectionItemProvider, "SelectionItem pattern is offered with the default CanUserSelect.");
                Verify.IsFalse(selectionItemProvider.IsSelected);

                selectionItemProvider.AddToSelection();
                Verify.IsTrue(itemContainer.IsSelected, "AddToSelection selects the container.");
                Verify.IsTrue(selectionItemProvider.IsSelected);

                selectionItemProvider.AddToSelection();
                Verify.IsTrue(itemContainer.IsSelected, "A second AddToSelection keeps the container selected.");

                selectionItemProvider.RemoveFromSelection();
                Verify.IsFalse(itemContainer.IsSelected, "RemoveFromSelection deselects the container.");
                Verify.IsFalse(selectionItemProvider.IsSelected);

                selectionItemProvider.RemoveFromSelection();
                Verify.IsFalse(itemContainer.IsSelected, "A second RemoveFromSelection keeps the container deselected.");

                string localizedControlType = peer.GetLocalizedControlType();
                Log.Comment("LocalizedControlType: " + localizedControlType);
                Verify.IsFalse(string.IsNullOrEmpty(localizedControlType), "LocalizedControlType is not empty.");
                string defaultName = peer.GetName();
                Verify.IsFalse(string.IsNullOrEmpty(defaultName), "A nameless, childless container still has a name (the localized default ItemContainer name).");
                Verify.AreNotEqual(defaultName, localizedControlType, "The default name is not used as localized control type.");
                Verify.AreEqual(AutomationControlType.ListItem, peer.GetAutomationControlType());
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.ItemContainer", peer.GetClassName(), "The class name is the full runtime class name.");

                AutomationProperties.SetName(itemContainer, "Named container");
                Verify.AreEqual("Named container", peer.GetName());
                Verify.AreEqual(localizedControlType, peer.GetLocalizedControlType(), "LocalizedControlType does not depend on the name.");
                itemContainer.ClearValue(AutomationProperties.NameProperty);

#if MUX_PRERELEASE
                Log.Comment("Setting CanUserSelect to UserCannotSelect.");
                itemContainer.CanUserSelect = ItemContainerUserSelectMode.UserCannotSelect;
                Verify.IsNull(peer.GetPattern(PatternInterface.SelectionItem), "SelectionItem pattern is not offered when the user cannot select.");

                selectionItemProvider.AddToSelection();
                Verify.IsFalse(itemContainer.IsSelected, "AddToSelection is refused when the user cannot select.");

                itemContainer.IsSelected = true;
                selectionItemProvider.RemoveFromSelection();
                Verify.IsFalse(itemContainer.IsSelected, "RemoveFromSelection still deselects when the user cannot select.");

                itemContainer.CanUserSelect = ItemContainerUserSelectMode.UserCanSelect;
                Verify.IsNotNull(peer.GetPattern(PatternInterface.SelectionItem), "SelectionItem pattern is offered again with UserCanSelect.");
                selectionItemProvider.AddToSelection();
                Verify.IsTrue(itemContainer.IsSelected, "AddToSelection selects again with UserCanSelect.");
#endif

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: a screen reader asks two ItemContainers without a name of their own for their name. One shows a text, the other
        //   a picture that the app gave a name. Then the text and the child change, and the app gives the container a label and a name.
        // Expected: the name is the current text, or the name that the app gave the child. The container's own label and name win.
        // A failure means: a screen reader calls every item of a list "ItemContainer".
        [TestMethod]
        [TestProperty("Description", "Verifies an ItemContainer without a name of its own gets its automation name from its child.")]
        public void VerifyAutomationNameComesFromChild()
        {
            RunOnUIThread.Execute(() =>
            {
                var text = new TextBlock() { Text = "Ann" };
                var textItem = new ItemContainer() { Child = text };
                var picture = new Image();
                AutomationProperties.SetName(picture, "Sunset");
                var pictureItem = new ItemContainer() { Child = picture };
                var label = new TextBlock() { Text = "Contact" };

                var panel = new StackPanel();
                panel.Children.Add(label);
                panel.Children.Add(textItem);
                panel.Children.Add(pictureItem);
                Content = panel;
                Content.UpdateLayout();

                AutomationPeer textItemPeer = FrameworkElementAutomationPeer.CreatePeerForElement(textItem);
                AutomationPeer pictureItemPeer = FrameworkElementAutomationPeer.CreatePeerForElement(pictureItem);

                Verify.AreEqual("Ann", textItemPeer.GetName(), "The name is the text of the child.");
                Verify.AreEqual("Sunset", pictureItemPeer.GetName(), "The name is the automation name of the child.");

                text.Text = "Ann Lee";
                Verify.AreEqual("Ann Lee", textItemPeer.GetName(), "The name follows the text.");

                AutomationProperties.SetName(text, "Ann Lee, online");
                Verify.AreEqual("Ann Lee, online", textItemPeer.GetName(), "The automation name of the child wins over its text.");

                textItem.Child = new TextBlock() { Text = "Ben" };
                Verify.AreEqual("Ben", textItemPeer.GetName(), "The name follows the child.");

                AutomationProperties.SetLabeledBy(textItem, label);
                Verify.AreEqual("Contact", textItemPeer.GetName(), "The label of the container wins over its child.");

                AutomationProperties.SetName(textItem, "Favorite");
                Verify.AreEqual("Favorite", textItemPeer.GetName(), "The automation name of the container wins.");

                Content = null;
            });
            IdleSynchronizer.Wait();
        }

#if MUX_PRERELEASE
        // Scenario: an ItemContainer in MultiSelectMode=Multiple (which loads the selection check box of its default template)
        //   gets a new, minimal ControlTemplate after the default one was applied; it is then selected and disabled.
        // Expected: the new template root replaces the old one, and the container drives the new template's visual state groups:
        //   Enabled and Multiple, an unselected CombinedStates state, then a selected one, then Disabled.
        // A failure means: re-templating an ItemContainer (for example through a new Style) leaves it without visual states.
        // The new template has no PART_SelectionCheckbox, so the test does not depend on how the old check box is handled
        // (reported as a product concern in the PR).
        [TestMethod]
        [TestProperty("Description", "Verifies a Multiple-mode ItemContainer that gets a new template drives the visual states of the new template.")]
        public void VerifyReTemplatedMultipleModeContainerDrivesNewTemplateStates()
        {
            const string newTemplateXaml =
                @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
                    <Grid x:Name='PART_ContainerRoot' Background='Transparent'>
                      <VisualStateManager.VisualStateGroups>
                        <VisualStateGroup x:Name='CombinedStates'>
                          <VisualState x:Name='UnselectedNormal'/>
                          <VisualState x:Name='UnselectedPointerOver'/>
                          <VisualState x:Name='UnselectedPressed'/>
                          <VisualState x:Name='SelectedNormal'/>
                          <VisualState x:Name='SelectedPointerOver'/>
                          <VisualState x:Name='SelectedPressed'/>
                        </VisualStateGroup>
                        <VisualStateGroup x:Name='MultiSelectStates'>
                          <VisualState x:Name='Single'/>
                          <VisualState x:Name='Multiple'/>
                        </VisualStateGroup>
                        <VisualStateGroup x:Name='DisabledStates'>
                          <VisualState x:Name='Enabled'/>
                          <VisualState x:Name='Disabled'/>
                        </VisualStateGroup>
                      </VisualStateManager.VisualStateGroups>
                    </Grid>
                  </ControlTemplate>";

            ItemContainer itemContainer = null;
            Panel oldContainerRoot = null;

            RunOnUIThread.Execute(() =>
            {
                itemContainer = new ItemContainer()
                {
                    Width = 120,
                    Height = 60,
                    MultiSelectMode = ItemContainerMultiSelectMode.Multiple
                };
                Content = itemContainer;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                oldContainerRoot = GetContainerRoot(itemContainer);
                Verify.AreEqual("Multiple", GetCurrentStateName(itemContainer, "MultiSelectStates"), "The default template shows the Multiple state.");
                bool hasSelectionCheckbox = false;
                foreach (UIElement child in oldContainerRoot.Children)
                {
                    hasSelectionCheckbox |= child is CheckBox && ((CheckBox)child).Name == "PART_SelectionCheckbox";
                }
                Verify.IsTrue(hasSelectionCheckbox, "Multiple mode loaded the selection check box of the default template.");

                Log.Comment("Applying a new template to the templated container.");
                itemContainer.Template = (ControlTemplate)XamlReader.Load(newTemplateXaml);
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Panel newContainerRoot = GetContainerRoot(itemContainer);
                Verify.AreNotSame(oldContainerRoot, newContainerRoot, "The new template root replaced the old one.");
                Verify.AreEqual(0, newContainerRoot.Children.Count, "The new template root has no children (no Child is set).");
                Verify.IsNull(VisualTreeHelper.GetParent(oldContainerRoot), "The old template root left the tree.");
                Verify.AreEqual("Enabled", GetCurrentStateName(itemContainer, "DisabledStates"), "The new template shows the Enabled state.");
                Verify.AreEqual("Multiple", GetCurrentStateName(itemContainer, "MultiSelectStates"), "The new template shows the Multiple state.");
                VerifyIsUnpressedCombinedState(itemContainer, isSelected: false);

                Log.Comment("Selecting the re-templated container.");
                itemContainer.IsSelected = true;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                VerifyIsUnpressedCombinedState(itemContainer, isSelected: true);

                Log.Comment("Disabling the re-templated container.");
                itemContainer.IsEnabled = false;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Disabled", GetCurrentStateName(itemContainer, "DisabledStates"), "The new template shows the Disabled state.");
                Verify.AreEqual("SelectedNormal", GetCurrentStateName(itemContainer, "CombinedStates"), "The disabled selected container shows SelectedNormal.");

                Content = null;
            });
            IdleSynchronizer.Wait();
        }
#endif

#if MUX_PRERELEASE
        // Scenario: an ItemContainer with CanUserInvoke=UserCanInvoke is invoked through its UIA Invoke provider, once with an
        //   ItemInvoked handler and once after the handler was removed.
        // Expected: the handler runs once with the container as sender, the AutomationInvoke trigger, no OriginalSource (there is
        //   no input element for an automation invoke) and Handled initially false; after removal the handler is not called
        //   again and the container stays unselected.
        // A failure means: ItemInvoked consumers get wrong event data for automation invokes or are called after unsubscribing.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemContainerInvokedEventArgs for an automation invoke and an invoke without ItemInvoked handlers.")]
        public void VerifyAutomationInvokeEventArgsAndUnsubscribedInvoke()
        {
            ItemContainer itemContainer = null;
            int invokedCount = 0;
            ItemContainer invokedSender = null;
            ItemContainerInvokedEventArgs invokedArgs = null;
            bool handledOnEntry = true;
            object originalSource = "unset";
            ItemContainerInteractionTrigger trigger = ItemContainerInteractionTrigger.PointerPressed;
            bool isHandlerAttached = false;

            global::Windows.Foundation.TypedEventHandler<ItemContainer, ItemContainerInvokedEventArgs> itemInvokedHandler = (ItemContainer sender, ItemContainerInvokedEventArgs args) =>
            {
                invokedCount++;
                invokedSender = sender;
                invokedArgs = args;
                handledOnEntry = args.Handled;
                originalSource = args.OriginalSource;
                trigger = args.InteractionTrigger;
                args.Handled = true;
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    itemContainer = new ItemContainer()
                    {
                        Width = 100,
                        Height = 40,
                        CanUserInvoke = ItemContainerUserInvokeMode.UserCanInvoke
                    };
                    itemContainer.ItemInvoked += itemInvokedHandler;
                    isHandlerAttached = true;
                    Content = itemContainer;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    AutomationPeer peer = FrameworkElementAutomationPeer.CreatePeerForElement(itemContainer);
                    IInvokeProvider invokeProvider = peer.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    Verify.IsNotNull(invokeProvider, "Invoke pattern is offered with CanUserInvoke=UserCanInvoke.");

                    invokeProvider.Invoke();

                    Verify.AreEqual(1, invokedCount, "ItemInvoked is raised once per automation invoke.");
                    Verify.AreSame(itemContainer, invokedSender);
                    Verify.AreEqual(ItemContainerInteractionTrigger.AutomationInvoke, trigger);
                    Verify.IsNull(originalSource, "An automation invoke has no OriginalSource.");
                    Verify.IsNull(invokedArgs.OriginalSource, "OriginalSource stays null after the handler returned.");
                    Verify.IsFalse(handledOnEntry, "Handled is false when the handler is called.");
                    Verify.IsTrue(invokedArgs.Handled, "Handled keeps the value set by the handler.");
                    Verify.IsFalse(itemContainer.IsSelected, "Invoking does not select a standalone ItemContainer.");

                    Log.Comment("Removing the ItemInvoked handler and invoking again.");
                    itemContainer.ItemInvoked -= itemInvokedHandler;
                    isHandlerAttached = false;
                    invokeProvider.Invoke();

                    Verify.AreEqual(1, invokedCount, "A removed ItemInvoked handler is not called.");
                    Verify.IsFalse(itemContainer.IsSelected, "Invoking without handlers does not select the container.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (isHandlerAttached && itemContainer != null)
                    {
                        itemContainer.ItemInvoked -= itemInvokedHandler;
                        isHandlerAttached = false;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }
#endif

        private static Panel GetContainerRoot(ItemContainer itemContainer)
        {
            Verify.AreEqual(1, VisualTreeHelper.GetChildrenCount(itemContainer), "A templated ItemContainer has one template root.");
            Panel containerRoot = VisualTreeHelper.GetChild(itemContainer, 0) as Panel;
            Verify.IsNotNull(containerRoot, "The template root is a Panel.");
            Verify.AreEqual("PART_ContainerRoot", containerRoot.Name);
            return containerRoot;
        }

        private static string GetCurrentStateName(ItemContainer itemContainer, string groupName)
        {
            foreach (VisualStateGroup group in VisualStateManager.GetVisualStateGroups(GetContainerRoot(itemContainer)))
            {
                if (group.Name == groupName)
                {
                    return group.CurrentState?.Name;
                }
            }

            Verify.Fail("Visual state group " + groupName + " not found.");
            return null;
        }

        // The test content may sit under the mouse cursor of the test machine, so an enabled container may legitimately be in
        // its PointerOver state. API tests do not press the mouse, so a Pressed state is never expected.
        private static void VerifyIsUnpressedCombinedState(ItemContainer itemContainer, bool isSelected)
        {
            string prefix = isSelected ? "Selected" : "Unselected";
            string stateName = GetCurrentStateName(itemContainer, "CombinedStates");
            Log.Comment("CombinedStates: " + stateName);
            Verify.IsTrue(stateName == prefix + "Normal" || stateName == prefix + "PointerOver",
                "CombinedStates is " + prefix + "Normal or " + prefix + "PointerOver, actual: " + stateName);
        }
    }
}
