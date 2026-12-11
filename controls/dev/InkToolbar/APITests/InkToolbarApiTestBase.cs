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

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Shared helpers for the InkToolbar API test classes InkToolbarButtonManagerTests and InkToolbarFlyoutItemTests.
    // Not a test class itself.
    public abstract class InkToolbarApiTestBase : ApiTestBase
    {
        protected const int UIA_E_INVALIDOPERATION = unchecked((int)0x80131509);
        protected const int UIA_E_ELEMENTNOTENABLED = unchecked((int)0x80040200);
        protected const int E_INVALIDARG = unchecked((int)0x80070057);

        protected sealed class StencilDropDown
        {
            public InkToolbarStencilButton Stencil;
            public IExpandCollapseProvider ExpandCollapse;
            public Flyout Flyout;
            public InkToolbarFlyoutItem Ruler;
            public InkToolbarFlyoutItem Protractor;
        }

        protected InkToolbar CreateLoadedToolbar(Action<InkToolbar> configure)
        {
            InkToolbar toolbar = null;
            using (var loaded = new ManualResetEvent(false))
            {
                RoutedEventHandler loadedHandler = (s, e) => loaded.Set();
                RunOnUIThread.Execute(() =>
                {
                    toolbar = new InkToolbar();
                    configure?.Invoke(toolbar);
                    toolbar.Loaded += loadedHandler;
                    Content = toolbar;
                    Content.UpdateLayout();
                });
                bool wasLoaded = loaded.WaitOne(DefaultWaitTimeInMS);
                RunOnUIThread.Execute(() => toolbar.Loaded -= loadedHandler);
                Verify.IsTrue(wasLoaded, "InkToolbar should raise Loaded.");
            }
            IdleSynchronizer.Wait();
            return toolbar;
        }

        // Returns null (after logging the failed Verify) when the stencil button, its dropdown provider, its flyout or a
        // stencil item is missing, so callers can stop instead of dereferencing null on the UI thread (Verify failures
        // do not throw in MUXControlsTestApp).
        protected static StencilDropDown GetStencilDropDown(InkToolbar toolbar)
        {
            var dropDown = new StencilDropDown();
            bool complete = false;
            RunOnUIThread.Execute(() =>
            {
                dropDown.Stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(dropDown.Stencil, "The stencil button should be present after load.");
                if (dropDown.Stencil == null) { return; }
                dropDown.ExpandCollapse = FrameworkElementAutomationPeer.CreatePeerForElement(dropDown.Stencil)
                    ?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                dropDown.Flyout = FlyoutBase.GetAttachedFlyout(dropDown.Stencil) as Flyout;
                Verify.IsNotNull(dropDown.ExpandCollapse, "With both stencils the stencil button should expose IExpandCollapseProvider.");
                Verify.IsNotNull(dropDown.Flyout, "The stencil button should have a dropdown flyout.");
                var panel = dropDown.Flyout?.Content as Panel;
                Verify.IsNotNull(panel, "The stencil dropdown content should be a panel of items.");
                if (dropDown.ExpandCollapse == null || panel == null) { return; }
                var items = panel.Children.OfType<InkToolbarFlyoutItem>().ToList();
                dropDown.Ruler = items.FirstOrDefault(i => i.Name == "StencilRuler");
                dropDown.Protractor = items.FirstOrDefault(i => i.Name == "StencilProtractor");
                Verify.IsNotNull(dropDown.Ruler, "The stencil dropdown should contain the ruler item.");
                Verify.IsNotNull(dropDown.Protractor, "The stencil dropdown should contain the protractor item.");
                complete = dropDown.Ruler != null && dropDown.Protractor != null;
            });
            return complete ? dropDown : null;
        }

        protected static void OpenDropDown(StencilDropDown dropDown)
        {
            RunAndWaitForFlyoutEvent(dropDown.Flyout, true, "The stencil dropdown", () =>
            {
                dropDown.ExpandCollapse.Expand();
                Verify.AreEqual(ExpandCollapseState.Expanded, dropDown.ExpandCollapse.ExpandCollapseState, "Expand should open the stencil dropdown.");
            });
            IdleSynchronizer.Wait();
        }

        // Runs uiAction on the UI thread and waits (bounded) for the flyout to raise Opened or Closed.
        protected static void RunAndWaitForFlyoutEvent(Flyout flyout, bool opened, string description, Action uiAction)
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

        protected static void CloseIfOpen(FlyoutBase flyout)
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

        // GetSelectionItem/GetInvoke return null after logging a failed Verify when the provider is missing;
        // callers must stop their dependent steps in that case (Verify failures do not throw in MUXControlsTestApp).
        protected static ISelectionItemProvider GetSelectionItem(InkToolbarFlyoutItem item)
        {
            var selection = FrameworkElementAutomationPeer.CreatePeerForElement(item)?.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
            Verify.IsNotNull(selection, $"'{item.Name}' should expose ISelectionItemProvider.");
            return selection;
        }

        protected static IInvokeProvider GetInvoke(InkToolbarFlyoutItem item)
        {
            var invoke = FrameworkElementAutomationPeer.CreatePeerForElement(item)?.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
            Verify.IsNotNull(invoke, $"'{item.Name}' should expose IInvokeProvider.");
            return invoke;
        }

        protected static int CaptureHResult(Action action)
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

        // The toolbar shows its buttons in the template part named "Panel". Returns an empty list (after logging the
        // failed Verify) when the panel is missing, so callers fail on their expectations instead of a null dereference.
        protected static List<UIElement> GetPanelChildren(InkToolbar toolbar)
        {
            var panel = FindDescendantByName(toolbar, "Panel") as Panel;
            Verify.IsNotNull(panel, "The InkToolbar template should contain its button panel.");
            return panel?.Children.ToList() ?? new List<UIElement>();
        }

        protected static void VerifyPanelChildren(InkToolbar toolbar, UIElement[] expected, string message, UIElement ignore = null)
        {
            var actual = GetPanelChildren(toolbar).Where(c => ignore == null || c != ignore).ToList();
            Verify.AreEqual(expected.Length, actual.Count, $"{message}: number of shown buttons.");
            for (int i = 0; i < Math.Min(expected.Length, actual.Count); i++)
            {
                Verify.AreSame(expected[i], actual[i], $"{message}: button at position {i}.");
            }
        }

        protected static FrameworkElement FindDescendantByName(DependencyObject root, string name)
        {
            int count = VisualTreeHelper.GetChildrenCount(root);
            for (int i = 0; i < count; i++)
            {
                var child = VisualTreeHelper.GetChild(root, i);
                if (child is FrameworkElement element && element.Name == name)
                {
                    return element;
                }
                var found = FindDescendantByName(child, name);
                if (found != null)
                {
                    return found;
                }
            }
            return null;
        }
    }
}
