// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Threading;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // BreadcrumbBar behaviors that need no real input: DataTemplateSelector and IElementFactory item templates,
    // the ellipsis flyout contents, disabled visual states, automation Invoke on items and the layout of the
    // current item next to a constrained ancestor.
    [TestClass]
    public partial class BreadcrumbBarCoverageTests : ApiTestBase
    {
        private const string ItemTemplateTag = "SelectorItemTemplate";
        private const string EllipsisTemplateTag = "SelectorEllipsisTemplate";
        private const string FactoryTag = "FactoryItem";

        // Runs a step on the UI thread. An exception thrown by the step (for example after a failed null check)
        // is reported as a test failure on the test thread instead of escaping on the UI thread and taking down
        // the test host.
        private static void RunOnUI(Action action)
        {
            Exception error = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    error = e;
                }
            });
            if (error != null)
            {
                Verify.Fail("Unexpected exception on the UI thread: " + error);
            }
        }

        [TestMethod]
        [TestProperty("Description", "A DataTemplateSelector ItemTemplate is asked for every item and for the ellipsis (null data); the BreadcrumbBarItem roots it returns become the containers with the data item as content.")]
        public void VerifyItemTemplateSelectorProvidesContainers()
        {
            var items = new List<string> { "Root", "Folder", "Current" };
            BreadcrumbBar breadcrumb = null;
            RecordingTemplateSelector selector = null;

            RunOnUI(() =>
            {
                selector = new RecordingTemplateSelector
                {
                    ItemTemplate = CreateBreadcrumbBarItemTemplate(ItemTemplateTag),
                    EllipsisTemplate = CreateBreadcrumbBarItemTemplate(EllipsisTemplateTag),
                };
                breadcrumb = new BreadcrumbBar
                {
                    Width = 600,
                    ItemsSource = items,
                    ItemTemplate = selector,
                };
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var repeater = GetRepeater(breadcrumb);
                if (repeater == null)
                {
                    Verify.Fail("PART_ItemsRepeater was not found.");
                    return;
                }

                var ellipsis = repeater.TryGetElement(0) as BreadcrumbBarItem;
                if (ellipsis == null)
                {
                    Verify.Fail("The ellipsis container should be a BreadcrumbBarItem.");
                    return;
                }
                Verify.AreEqual(EllipsisTemplateTag, ellipsis.Tag as string, "The selector's template for null data should produce the ellipsis container.");
                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width, "Nothing overflows, so the ellipsis should not be arranged.");

                for (int i = 1; i <= items.Count; ++i)
                {
                    var item = repeater.TryGetElement(i) as BreadcrumbBarItem;
                    if (item == null)
                    {
                        Verify.Fail(string.Format(CultureInfo.InvariantCulture, "Container {0} should be a BreadcrumbBarItem.", i));
                        return;
                    }
                    Verify.AreEqual(ItemTemplateTag, item.Tag as string, string.Format(CultureInfo.InvariantCulture, "Container {0} should come from the selector's item template.", i));
                    Verify.AreEqual(items[i - 1], item.Content as string, string.Format(CultureInfo.InvariantCulture, "Container {0} should show its data item.", i));
                    Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(item).Width, 0.0, string.Format(CultureInfo.InvariantCulture, "Container {0} should be arranged.", i));
                }

                Verify.IsNull(repeater.TryGetElement(items.Count + 1), "There should be no container after the last item.");
                Verify.IsTrue(selector.RequestedItems.Contains(null), "The selector should be asked for the ellipsis (null data).");
                foreach (var item in items)
                {
                    Verify.IsTrue(selector.RequestedItems.Contains(item), "The selector should be asked for item '" + item + "'.");
                }
                Verify.IsFalse(selector.RequestedItems.Any(requested => requested != null && !items.Contains(requested as string)),
                    "The selector should only be asked for the data items and the ellipsis.");

                var lastItem = (BreadcrumbBarItem)repeater.TryGetElement(items.Count);
                var firstItem = (BreadcrumbBarItem)repeater.TryGetElement(1);
                Verify.AreEqual("LastItem", GetCurrentState(lastItem, "InlineItemTypeStates"), "The last container should still be shown as the current item.");
                Verify.AreEqual("Default", GetCurrentState(firstItem, "InlineItemTypeStates"), "Other containers should use the default inline state.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "An IElementFactory ItemTemplate creates every container (including the ellipsis) for the original and for a replaced ItemsSource, and its containers raise ItemClicked through automation Invoke.")]
        public void VerifyCustomElementFactoryProvidesContainers()
        {
            var firstItems = new List<string> { "Root", "Folder" };
            var secondItems = new List<string> { "Home", "Pictures", "Vacation" };
            BreadcrumbBar breadcrumb = null;
            RecordingElementFactory factory = null;
            var clicks = new List<Tuple<int, object>>();
            TypedEventHandler<BreadcrumbBar, BreadcrumbBarItemClickedEventArgs> clickHandler = (sender, args) => clicks.Add(Tuple.Create(args.Index, args.Item));

            RunOnUI(() =>
            {
                factory = new RecordingElementFactory();
                breadcrumb = new BreadcrumbBar
                {
                    Width = 600,
                    ItemsSource = firstItems,
                    ItemTemplate = factory,
                };
                breadcrumb.ItemClicked += clickHandler;
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    var repeater = GetRepeater(breadcrumb);
                    if (repeater == null)
                    {
                        Verify.Fail("PART_ItemsRepeater was not found.");
                        return;
                    }

                    VerifyFactoryContainers(repeater, firstItems);
                    Verify.IsTrue(factory.RequestedData.Contains(null), "The factory should be asked for the ellipsis (null data).");
                    foreach (var item in firstItems)
                    {
                        Verify.IsTrue(factory.RequestedData.Contains(item), "The factory should be asked for item '" + item + "'.");
                    }

                    factory.RequestedData.Clear();
                    breadcrumb.ItemsSource = secondItems;
                    Content.UpdateLayout();
                });

                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    var repeater = GetRepeater(breadcrumb);
                    VerifyFactoryContainers(repeater, secondItems);
                    foreach (var item in secondItems)
                    {
                        Verify.IsTrue(factory.RequestedData.Contains(item), "After the ItemsSource change the factory should be asked for '" + item + "'.");
                    }

                    var secondContainer = repeater.TryGetElement(2) as BreadcrumbBarItem;
                    if (secondContainer == null)
                    {
                        Verify.Fail("Container 2 was not realized.");
                        return;
                    }
                    var invokeProvider = FrameworkElementAutomationPeer.CreatePeerForElement(secondContainer) as IInvokeProvider;
                    if (invokeProvider == null)
                    {
                        Verify.Fail("A factory-created BreadcrumbBarItem should still expose the Invoke pattern.");
                        return;
                    }
                    invokeProvider.Invoke();
                });

                IdleSynchronizer.Wait();

                Verify.AreEqual(1, clicks.Count, "Invoking a factory-created container should raise ItemClicked once.");
                if (clicks.Count == 1)
                {
                    Verify.AreEqual(1, clicks[0].Item1, "ItemClicked.Index of the second item");
                    Verify.AreEqual("Pictures", clicks[0].Item2 as string, "ItemClicked.Item of the second item");
                }
            }
            finally
            {
                RunOnUI(() => breadcrumb.ItemClicked -= clickHandler);
            }
        }

        [TestMethod]
        [TestProperty("Description", "The ellipsis flyout has the localized name of the ellipsis button instead of a technical name, keeps its PART_EllipsisFlyout AutomationId, and preserves a custom template name.")]
        public void VerifyEllipsisFlyoutHasLocalizedName()
        {
            var items = new List<string>
            {
                "Root folder with a long name",
                "Second level with a long name",
                "Current",
            };
            BreadcrumbBar breadcrumb = null;

            RunOnUI(() =>
            {
                breadcrumb = new BreadcrumbBar { Width = 220, ItemsSource = items };
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    var ellipsis = GetRepeater(breadcrumb)?.TryGetElement(0) as BreadcrumbBarItem;
                    if (ellipsis == null)
                    {
                        Verify.Fail("The ellipsis container was not found.");
                        return;
                    }
                    Verify.AreEqual("More", FrameworkElementAutomationPeer.CreatePeerForElement(ellipsis).GetName(), "Precondition: the ellipsis button uses the localized 'More' resource.");
                    InvokeItem(ellipsis);
                });

                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    var repeater = FindOpenDropDownRepeater();
                    Verify.IsNotNull(repeater, "The drop-down ItemsRepeater was not found.");
                    var repeaterPeer = FrameworkElementAutomationPeer.CreatePeerForElement(repeater);
                    Verify.IsNotNull(repeaterPeer, "The drop-down ItemsRepeater should have an AutomationPeer.");
                    Verify.AreEqual("More", repeaterPeer.GetName(), "The drop-down ItemsRepeater AutomationPeer should report the localized 'More' name instead of EllipsisItemsRepeater.");

                    DependencyObject element = repeater;
                    while (element != null && !(element is FlyoutPresenter))
                    {
                        element = VisualTreeHelper.GetParent(element);
                    }
                    var presenter = element as FlyoutPresenter;
                    if (presenter == null)
                    {
                        Verify.Fail("The presenter of the open ellipsis flyout was not found.");
                        return;
                    }
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(presenter);
                    Verify.AreEqual("More", peer.GetName(), "A screen reader should hear the localized name of the ellipsis button for its flyout.");
                    Verify.AreEqual("PART_EllipsisFlyout", peer.GetAutomationId(), "The flyout should keep its existing PART_EllipsisFlyout AutomationId.");
                });

                RunOnUI(() => CloseOpenPopups());
                IdleSynchronizer.Wait();

                // A custom template that sets AutomationProperties.Name on PART_EllipsisFlyout must keep its own name.
                RunOnUI(() =>
                {
                    var ellipsis = GetRepeater(breadcrumb)?.TryGetElement(0) as BreadcrumbBarItem;
                    Verify.IsNotNull(ellipsis, "The ellipsis container was not found for custom template test.");
                    ellipsis.Template = (ControlTemplate)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                        "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                        "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' " +
                        "xmlns:controls='using:Microsoft.UI.Xaml.Controls' " +
                        "TargetType='controls:BreadcrumbBarItem'>" +
                        "<Grid x:Name='PART_LayoutRoot'>" +
                        "<Grid.Resources>" +
                        "<Flyout x:Name='PART_EllipsisFlyout' AutomationProperties.Name='Custom Overflow'/>" +
                        "</Grid.Resources>" +
                        "<Button x:Name='PART_ItemButton' Content='...'/>" +
                        "</Grid></ControlTemplate>");
                    ellipsis.ApplyTemplate();
                    Content.UpdateLayout();
                });

                // Wait for the new template button's Loaded event to run InstantiateFlyout before opening the flyout.
                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    var ellipsis = GetRepeater(breadcrumb)?.TryGetElement(0) as BreadcrumbBarItem;
                    Verify.IsNotNull(ellipsis, "The ellipsis container was not found after waiting for Loaded.");
                    InvokeItem(ellipsis);
                });

                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    DependencyObject element = FindOpenDropDownRepeater();
                    while (element != null && !(element is FlyoutPresenter))
                    {
                        element = VisualTreeHelper.GetParent(element);
                    }
                    var presenter = element as FlyoutPresenter;
                    Verify.IsNotNull(presenter, "The presenter of the custom-templated ellipsis flyout was not found.");
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(presenter);
                    Verify.AreEqual("Custom Overflow", peer.GetName(), "A custom template's AutomationProperties.Name on PART_EllipsisFlyout must be preserved.");
                });
            }
            finally
            {
                RunOnUI(() => CloseOpenPopups());
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Invoking the ellipsis lists the hidden items nearest-first in its flyout, and opens an empty flyout without raising ItemClicked when nothing is hidden.")]
        public void VerifyEllipsisFlyoutListsHiddenItemsNearestFirst()
        {
            var wideItems = new List<string> { "Root", "Folder", "Current" };
            var narrowItems = new List<string>
            {
                "Root folder with a long name",
                "Second level with a long name",
                "Third level with a long name",
                "Current",
            };
            BreadcrumbBar wideBreadcrumb = null;
            BreadcrumbBar narrowBreadcrumb = null;
            var clicks = new List<int>();
            TypedEventHandler<BreadcrumbBar, BreadcrumbBarItemClickedEventArgs> clickHandler = (sender, args) => clicks.Add(args.Index);
            var expectedHidden = new List<string>();

            RunOnUI(() =>
            {
                wideBreadcrumb = new BreadcrumbBar { Width = 800, ItemsSource = wideItems };
                narrowBreadcrumb = new BreadcrumbBar { Width = 220, ItemsSource = narrowItems };
                wideBreadcrumb.ItemClicked += clickHandler;
                narrowBreadcrumb.ItemClicked += clickHandler;
                var panel = new StackPanel();
                panel.Children.Add(wideBreadcrumb);
                panel.Children.Add(narrowBreadcrumb);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                Log.Comment("Nothing overflows: the ellipsis opens an empty flyout.");
                RunOnUI(() =>
                {
                    var repeater = GetRepeater(wideBreadcrumb);
                    var ellipsis = repeater?.TryGetElement(0) as BreadcrumbBarItem;
                    if (ellipsis == null)
                    {
                        Verify.Fail("The ellipsis container was not found.");
                        return;
                    }
                    Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width, "Precondition: the ellipsis is not rendered.");
                    InvokeItem(ellipsis);
                });

                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    var dropDownRepeater = FindOpenDropDownRepeater();
                    if (dropDownRepeater == null)
                    {
                        Verify.Fail("Invoking the ellipsis should open its flyout.");
                        return;
                    }
                    Verify.IsNotNull(dropDownRepeater.ItemsSourceView, "The flyout list should have an items source.");
                    Verify.AreEqual(0, dropDownRepeater.ItemsSourceView.Count, "Nothing is hidden, so the flyout list should be empty.");
                    Verify.IsNull(dropDownRepeater.TryGetElement(0), "No drop-down item should be realized.");
                    CloseOpenPopups();
                });

                IdleSynchronizer.Wait();
                Verify.AreEqual(0, clicks.Count, "Opening the ellipsis flyout should not raise ItemClicked.");

                Log.Comment("The narrow bar hides its ancestors: the flyout lists them nearest-first.");
                RunOnUI(() =>
                {
                    var repeater = GetRepeater(narrowBreadcrumb);
                    var ellipsis = repeater?.TryGetElement(0) as BreadcrumbBarItem;
                    if (ellipsis == null)
                    {
                        Verify.Fail("The ellipsis container of the narrow bar was not found.");
                        return;
                    }
                    Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(ellipsis).Width, 0.0, "Precondition: the narrow bar renders the ellipsis.");

                    for (int i = 1; i < narrowItems.Count; ++i)
                    {
                        var item = (FrameworkElement)repeater.TryGetElement(i);
                        if (LayoutInformation.GetLayoutSlot(item).Width == 0.0)
                        {
                            expectedHidden.Insert(0, narrowItems[i - 1]);
                        }
                    }
                    Verify.IsGreaterThanOrEqual(expectedHidden.Count, 2, "Precondition: at least two ancestors are hidden so the order is meaningful.");
                    Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot((FrameworkElement)repeater.TryGetElement(narrowItems.Count)).Width, 0.0,
                        "Precondition: the current item stays visible.");
                    InvokeItem(ellipsis);
                });

                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    var dropDownRepeater = FindOpenDropDownRepeater();
                    if (dropDownRepeater == null)
                    {
                        Verify.Fail("Invoking the ellipsis of the narrow bar should open its flyout.");
                        return;
                    }
                    Verify.AreEqual(expectedHidden.Count, dropDownRepeater.ItemsSourceView.Count, "The flyout should list exactly the hidden items.");
                    for (int i = 0; i < expectedHidden.Count; ++i)
                    {
                        Verify.AreEqual(expectedHidden[i], dropDownRepeater.ItemsSourceView.GetAt(i) as string,
                            string.Format(CultureInfo.InvariantCulture, "Flyout entry {0} should be the {0}-th nearest hidden ancestor.", i));
                        var dropDownItem = dropDownRepeater.TryGetElement(i) as BreadcrumbBarItem;
                        Verify.IsNotNull(dropDownItem, string.Format(CultureInfo.InvariantCulture, "Drop-down item {0} should be realized.", i));
                        if (dropDownItem != null)
                        {
                            Verify.AreEqual(expectedHidden[i], dropDownItem.Content as string, string.Format(CultureInfo.InvariantCulture, "Drop-down item {0} content", i));
                        }
                    }
                    CloseOpenPopups();
                });

                IdleSynchronizer.Wait();
                Verify.AreEqual(0, clicks.Count, "Opening the ellipsis flyouts should not raise ItemClicked.");
            }
            finally
            {
                RunOnUI(() =>
                {
                    CloseOpenPopups();
                    wideBreadcrumb.ItemClicked -= clickHandler;
                    narrowBreadcrumb.ItemClicked -= clickHandler;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "A drop-down item of the ellipsis flyout goes to the Disabled state when it is disabled and back to Normal when it is enabled again; the other drop-down items are not affected.")]
        public void VerifyDropDownItemDisabledVisualState()
        {
            BreadcrumbBar breadcrumb = null;
            using var enabledChanged = new AutoResetEvent(false);

            RunOnUI(() =>
            {
                breadcrumb = new BreadcrumbBar
                {
                    Width = 220,
                    ItemsSource = new List<string>
                    {
                        "Root folder with a long name",
                        "Second level with a long name",
                        "Third level with a long name",
                        "Current",
                    },
                };
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    var ellipsis = GetRepeater(breadcrumb)?.TryGetElement(0) as BreadcrumbBarItem;
                    if (ellipsis == null)
                    {
                        Verify.Fail("The ellipsis container was not found.");
                        return;
                    }
                    Verify.IsGreaterThan(LayoutInformation.GetLayoutSlot(ellipsis).Width, 0.0, "Precondition: the ellipsis is rendered.");
                    InvokeItem(ellipsis);
                });

                IdleSynchronizer.Wait();

                BreadcrumbBarItem target = null;
                BreadcrumbBarItem other = null;
                RunOnUI(() =>
                {
                    var dropDownRepeater = FindOpenDropDownRepeater();
                    target = dropDownRepeater?.TryGetElement(0) as BreadcrumbBarItem;
                    other = dropDownRepeater?.TryGetElement(1) as BreadcrumbBarItem;
                    if (target == null || other == null)
                    {
                        Verify.Fail("The flyout should contain at least two drop-down items.");
                        return;
                    }
                    Verify.AreEqual("EllipsisDropDown", GetCurrentState(target, "ItemTypeStates"), "Precondition: the item is shown as a drop-down item.");
                    VerifyEnabledDropDownState(target, "An enabled drop-down item");
                    VerifyEnabledDropDownState(other, "Another enabled drop-down item");

                    // Drop-down items update their state from IsEnabledChanged, which XAML raises asynchronously, so the
                    // result is checked in a later step after that event. The item's own handler was attached first.
                    target.IsEnabledChanged += (sender, args) =>
                    {
                        try { enabledChanged.Set(); } catch (ObjectDisposedException) { }
                    };
                    target.IsEnabled = false;
                });

                Verify.IsTrue(enabledChanged.WaitOne(DefaultWaitTimeInMS), "IsEnabledChanged must be raised.");
                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    if (target == null || other == null)
                    {
                        return;
                    }
                    Verify.IsFalse(target.IsEnabled, "Precondition: the drop-down item is disabled.");
                    Verify.AreEqual("Disabled", GetCurrentState(target, "EllipsisDropDownItemCommonStates"), "Disabling a drop-down item should show the Disabled state.");
                    Verify.AreEqual("EllipsisDropDown", GetCurrentState(target, "ItemTypeStates"), "The disabled item should still be a drop-down item.");
                    VerifyEnabledDropDownState(other, "Another drop-down item while the first one is disabled");

                    target.IsEnabled = true;
                });

                Verify.IsTrue(enabledChanged.WaitOne(DefaultWaitTimeInMS), "IsEnabledChanged must be raised.");
                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    if (target == null || other == null)
                    {
                        return;
                    }
                    Verify.IsTrue(target.IsEnabled, "Precondition: the drop-down item is enabled again.");
                    VerifyEnabledDropDownState(target, "The re-enabled drop-down item");
                    Verify.AreEqual("EllipsisDropDown", GetCurrentState(target, "ItemTypeStates"), "The item should still be a drop-down item.");
                    VerifyEnabledDropDownState(other, "Another drop-down item after re-enabling the first one");
                });
            }
            finally
            {
                RunOnUI(() => CloseOpenPopups());
            }
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("Description", "Disabling an ancestor shows the Disabled state on its button and enabling it again restores an enabled state; disabling the current item disables its (collapsed) button while it stays shown as the last item and leaves the ancestors' states unchanged.")]
        public void VerifyDisabledItemButtonVisualStates()
        {
            BreadcrumbBar breadcrumb = null;

            RunOnUI(() =>
            {
                breadcrumb = new BreadcrumbBar
                {
                    Width = 600,
                    ItemsSource = new List<string> { "Root", "Folder", "Current" },
                };
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            BreadcrumbBarItem ancestor = null;
            BreadcrumbBarItem current = null;
            Button ancestorButton = null;
            Button rootButton = null;
            Button currentButton = null;

            RunOnUI(() =>
            {
                var repeater = GetRepeater(breadcrumb);
                ancestor = repeater?.TryGetElement(2) as BreadcrumbBarItem;
                var root = repeater?.TryGetElement(1) as BreadcrumbBarItem;
                current = repeater?.TryGetElement(3) as BreadcrumbBarItem;
                if (ancestor == null || root == null || current == null)
                {
                    Verify.Fail("The item containers were not realized.");
                    return;
                }
                ancestorButton = ancestor.FindVisualChildByName("PART_ItemButton") as Button;
                rootButton = root.FindVisualChildByName("PART_ItemButton") as Button;
                currentButton = current.FindVisualChildByName("PART_ItemButton") as Button;
                if (ancestorButton == null || rootButton == null || currentButton == null)
                {
                    Verify.Fail("PART_ItemButton was not found in every item.");
                    return;
                }

                // Enabled buttons are Normal, or PointerOver/Pressed variants if the mouse happens to rest on them; the
                // checks below only rely on the enabled/disabled distinction. The current item is rendered by its
                // last-item presenter: the LastItem state collapses its PART_ItemButton, so that button is never
                // templated and has no observable CommonStates.
                VerifyEnabledButtonState(ancestorButton, "An enabled ancestor");
                VerifyEnabledButtonState(rootButton, "Another enabled ancestor");
                VerifyCurrentItemPresentation(current, currentButton, "The enabled current item");
                Verify.IsTrue(currentButton.IsEnabled, "The enabled current item's button is enabled.");

                // IsEnabled reaches the inner button through inheritance; each change is checked in a later step after
                // the UI thread is idle so the oracle does not depend on same-dispatch notification.
                ancestor.IsEnabled = false;

                // Except here: the inherited IsEnabled change of PART_ItemButton is a synchronous property change that the
                // item listens to, so the item has already moved its button to Disabled when the setter returns. Button's
                // own state update comes later from the deferred IsEnabledChanged event, so this read observes the item's
                // update alone.
                Verify.IsFalse(ancestorButton.IsEnabled, "Disabling the item disables its button at once (inherited IsEnabled).");
                Verify.AreEqual("Disabled", GetCurrentState(ancestorButton, "CommonStates"),
                    "The item should put its disabled button into the Disabled state as soon as IsEnabled changes.");
                VerifyEnabledButtonState(rootButton, "Another ancestor right after disabling");
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                if (ancestorButton == null)
                {
                    return;
                }
                Verify.IsFalse(ancestorButton.IsEnabled, "The button of a disabled item should be disabled.");
                Verify.AreEqual("Disabled", GetCurrentState(ancestorButton, "CommonStates"), "A disabled ancestor's button should show Disabled.");
                VerifyEnabledButtonState(rootButton, "Another ancestor");
                Verify.IsTrue(currentButton.IsEnabled, "Disabling an ancestor does not disable the current item's button.");
                VerifyCurrentItemPresentation(current, currentButton, "The current item while an ancestor is disabled");

                current.IsEnabled = false;
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                if (currentButton == null)
                {
                    return;
                }
                Verify.IsFalse(currentButton.IsEnabled, "The button of the disabled current item should be disabled.");
                VerifyCurrentItemPresentation(current, currentButton, "The disabled current item");
                Verify.AreEqual("Disabled", GetCurrentState(ancestorButton, "CommonStates"), "The ancestor should stay Disabled.");
                VerifyEnabledButtonState(rootButton, "Another ancestor while both are disabled");

                ancestor.IsEnabled = true;
                current.IsEnabled = true;
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                if (ancestorButton == null)
                {
                    return;
                }
                Verify.IsTrue(ancestorButton.IsEnabled, "The ancestor's button should be enabled again.");
                Verify.IsTrue(currentButton.IsEnabled, "The current item's button should be enabled again.");
                VerifyEnabledButtonState(ancestorButton, "The re-enabled ancestor");
                VerifyCurrentItemPresentation(current, currentButton, "The re-enabled current item");
                VerifyEnabledButtonState(rootButton, "The untouched ancestor");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Automation Invoke on ancestor items raises ItemClicked once with the zero-based index and the data item.")]
        public void VerifyItemAutomationInvokeRaisesItemClicked()
        {
            var items = new List<string> { "Root", "Folder", "Subfolder", "Current" };
            BreadcrumbBar breadcrumb = null;
            var clicks = new List<Tuple<int, object>>();
            TypedEventHandler<BreadcrumbBar, BreadcrumbBarItemClickedEventArgs> clickHandler = (sender, args) =>
            {
                Verify.AreEqual(breadcrumb, sender, "ItemClicked sender should be the BreadcrumbBar.");
                clicks.Add(Tuple.Create(args.Index, args.Item));
            };

            RunOnUI(() =>
            {
                breadcrumb = new BreadcrumbBar { Width = 800, ItemsSource = items };
                breadcrumb.ItemClicked += clickHandler;
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    var repeater = GetRepeater(breadcrumb);
                    var first = repeater?.TryGetElement(1) as BreadcrumbBarItem;
                    if (first == null)
                    {
                        Verify.Fail("The first item was not realized.");
                        return;
                    }
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(first);
                    Verify.IsTrue(peer is BreadcrumbBarItemAutomationPeer, "A BreadcrumbBarItem should create a BreadcrumbBarItemAutomationPeer.");
                    Verify.AreEqual(AutomationControlType.Button, peer.GetAutomationControlType(), "BreadcrumbBarItem peers are buttons.");
                    InvokeItem(first);
                    Verify.AreEqual(1, clicks.Count, "Invoking the first item should raise ItemClicked once, synchronously.");
                    if (clicks.Count == 1)
                    {
                        Verify.AreEqual(0, clicks[0].Item1, "The first item has index 0.");
                        Verify.AreEqual("Root", clicks[0].Item2 as string, "ItemClicked.Item of the first item");
                    }

                    var third = repeater.TryGetElement(3) as BreadcrumbBarItem;
                    if (third == null)
                    {
                        Verify.Fail("The third item was not realized.");
                        return;
                    }
                    InvokeItem(third);
                    Verify.AreEqual(2, clicks.Count, "Invoking the third item should raise one more ItemClicked.");
                    if (clicks.Count == 2)
                    {
                        Verify.AreEqual(2, clicks[1].Item1, "The third item has index 2.");
                        Verify.AreEqual("Subfolder", clicks[1].Item2 as string, "ItemClicked.Item of the third item");
                    }
                });

                IdleSynchronizer.Wait();
                Verify.AreEqual(2, clicks.Count, "No further ItemClicked should be raised asynchronously.");
            }
            finally
            {
                RunOnUI(() => breadcrumb.ItemClicked -= clickHandler);
            }
        }

        [TestMethod]
        [TestProperty("Data:XamlOptionalChanges", "{DefaultStyleOptimizations:false,DefaultStyleOptimizations:true}")]
        [TestProperty("Description", "When the ellipsis costs the whole width and an oversized ancestor shrinks below it, the current item is measured again with the freed space and stays visible after the ancestor.")]
        public void VerifyLastItemRemeasuredAfterConstrainedAncestor()
        {
            BreadcrumbBar breadcrumb = null;
            double naturalLastWidth = 0;

            RunOnUI(() =>
            {
                breadcrumb = new BreadcrumbBar
                {
                    Width = 200,
                    ItemsSource = new List<string> { "Ancestor", "Current" },
                };
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var repeater = GetRepeater(breadcrumb);
                var ellipsis = repeater?.TryGetElement(0) as BreadcrumbBarItem;
                var ancestor = repeater?.TryGetElement(1) as BreadcrumbBarItem;
                var lastItem = repeater?.TryGetElement(2) as BreadcrumbBarItem;
                if (ellipsis == null || ancestor == null || lastItem == null)
                {
                    Verify.Fail("The containers were not realized.");
                    return;
                }
                naturalLastWidth = lastItem.DesiredSize.Width;
                Verify.IsGreaterThan(naturalLastWidth, 0.0, "Precondition: the current item has a natural width.");
                Verify.IsTrue(naturalLastWidth < 100, "Precondition: the current item is narrow.");

                // The ellipsis is clamped to the whole available width, so 'ancestors wider than the ellipsis' is false
                // and the ellipsis is not shown. The ancestor reports 500 when unconstrained (it is oversized) but only
                // 10 when it gets a finite width, which frees almost all of the bar for the current item.
                ellipsis.Width = 10000;
                ancestor.ContentTemplate = null;
                ancestor.Content = new ElasticElement(500, 10);
                Content.UpdateLayout();

                double available = repeater.ActualWidth;
                Verify.AreEqual(200.0, available, "Precondition: the repeater gets the bar width.");
                Verify.AreEqual(0.0, LayoutInformation.GetLayoutSlot(ellipsis).Width, "The ellipsis should not be rendered.");

                double ancestorWidth = ancestor.DesiredSize.Width;
                Verify.IsTrue(ancestorWidth > 0 && ancestorWidth < 100, "The ancestor should have been measured again with a finite width (desired " + ancestorWidth.ToString(CultureInfo.InvariantCulture) + ").");
                var ancestorSlot = LayoutInformation.GetLayoutSlot(ancestor);
                Verify.AreEqual(0.0, ancestorSlot.X, "The ancestor is the first arranged item.");
                VerifyAreClose(ancestorWidth, ancestorSlot.Width, "The ancestor is arranged at its desired width.");

                Verify.IsGreaterThan(lastItem.DesiredSize.Width, 0.0, "The current item must get the space the ancestor freed.");
                VerifyAreClose(naturalLastWidth, lastItem.DesiredSize.Width, "The freed space fits the whole current item.");
                var lastSlot = LayoutInformation.GetLayoutSlot(lastItem);
                VerifyAreClose(ancestorWidth, lastSlot.X, "The current item is arranged right after the ancestor.");
                VerifyAreClose(lastItem.DesiredSize.Width, lastSlot.Width, "The current item is arranged at its desired width.");
                Verify.IsTrue(lastSlot.X + lastSlot.Width <= available + 0.5, "The current item fits inside the bar.");
                VerifyAreClose(ancestorWidth + lastItem.DesiredSize.Width, repeater.DesiredSize.Width, "The layout's desired width is the sum of the visible items.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "The items source that BreadcrumbBar gives its ItemsRepeater follows the WinRT IIterator contract: the ellipsis slot (null) and then the items, GetMany fills at most the buffer and advances, and reading Current past the end fails with E_BOUNDS, and MoveNext past the end does not report a current element.")]
        public void VerifyRepeaterItemsSourceIteratorContract()
        {
            var items = new List<string> { "Root", "Folder", "Current" };
            BreadcrumbBar breadcrumb = null;

            RunOnUI(() =>
            {
                breadcrumb = new BreadcrumbBar
                {
                    Width = 600,
                    ItemsSource = items,
                };
                Content = breadcrumb;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var repeater = GetRepeater(breadcrumb);
                if (repeater == null)
                {
                    Verify.Fail("PART_ItemsRepeater was not found.");
                    return;
                }
                var source = repeater.ItemsSource as WinRT.IWinRTObject;
                if (source == null)
                {
                    Verify.Fail("The repeater's ItemsSource should be a native WinRT object.");
                    return;
                }

                // The sequence the repeater sees: the ellipsis slot (null), then every data item.
                var expected = new List<object> { null };
                expected.AddRange(items);

                // A zero-sized buffer copies nothing and does not advance.
                using (var iterator = NativeIterator.First(source))
                {
                    Verify.AreEqual(0u, iterator.GetMany(0, out _), "GetMany with an empty buffer should return 0 items.");
                    Verify.IsTrue(iterator.HasCurrent, "The iterator should still be on the first element.");
                    Verify.IsNull(iterator.Current, "The first element is the ellipsis slot (null).");
                }

                // GetMany fills at most the buffer and continues where the previous call stopped.
                using (var iterator = NativeIterator.First(source))
                {
                    uint count = iterator.GetMany(2, out var firstBatch);
                    Verify.AreEqual(2u, count, "GetMany should fill the whole 2-element buffer.");
                    VerifySequence(expected.Take(2).ToList(), firstBatch, "first batch");
                    Verify.IsTrue(iterator.HasCurrent, "After the first batch the iterator should be on the third element.");
                    Verify.AreEqual(expected[2], iterator.Current, "After the first batch Current should be the third element.");

                    count = iterator.GetMany(10, out var secondBatch);
                    Verify.AreEqual((uint)(expected.Count - 2), count, "GetMany with a larger buffer should return only the remaining elements.");
                    VerifySequence(expected.Skip(2).ToList(), secondBatch, "second batch");
                    Verify.IsFalse(iterator.HasCurrent, "The iterator should be past the end after copying every element.");

                    Verify.AreEqual(0u, iterator.GetMany(10, out _), "GetMany past the end should return 0 items.");
                    Verify.AreEqual(NativeIterator.E_BOUNDS, iterator.TryGetCurrent(out _), "Current past the end should fail with E_BOUNDS.");
                    // Implementations either fail with E_BOUNDS (this one) or succeed and report false (C++/WinRT's own
                    // collections); both tell the caller that there is no current element.
                    int moveNextPastEnd = iterator.TryMoveNext(out bool hasCurrentPastEnd);
                    Verify.IsTrue(moveNextPastEnd == NativeIterator.E_BOUNDS || (moveNextPastEnd == 0 && !hasCurrentPastEnd),
                        "MoveNext past the end should fail with E_BOUNDS or report no current element (hr 0x" + moveNextPastEnd.ToString("X8", CultureInfo.InvariantCulture) + ").");
                }

                // MoveNext walks the same sequence one element at a time and reports the end.
                using (var iterator = NativeIterator.First(source))
                {
                    var walked = new List<object>();
                    bool hasCurrent = iterator.HasCurrent;
                    while (hasCurrent && walked.Count <= expected.Count)
                    {
                        walked.Add(iterator.Current);
                        Verify.AreEqual(0, iterator.TryMoveNext(out hasCurrent), "MoveNext before the end should succeed.");
                    }
                    VerifySequence(expected, walked, "MoveNext walk");
                }
            });
        }

        private static void VerifySequence(IList<object> expected, IList<object> actual, string description)
        {
            Verify.AreEqual(expected.Count, actual.Count, description + ": element count");
            for (int i = 0; i < Math.Min(expected.Count, actual.Count); ++i)
            {
                Verify.AreEqual(expected[i], actual[i], string.Format(CultureInfo.InvariantCulture, "{0}: element {1}", description, i));
            }
        }

        // Calls Windows.Foundation.Collections.IIterator<IInspectable> through its vtable. C#'s IEnumerator projection
        // never calls GetMany and never reads past the end, so those parts of the contract need the native calls.
        private sealed class NativeIterator : IDisposable
        {
            public const int E_BOUNDS = unchecked((int)0x8000000B);

            // IIterable<T> after IInspectable's 6 slots: First 6.
            // IIterator<T> after IInspectable's 6 slots: Current 6, HasCurrent 7, MoveNext 8, GetMany 9.
            private const int FirstSlot = 6;
            private const int CurrentSlot = 6;
            private const int HasCurrentSlot = 7;
            private const int MoveNextSlot = 8;
            private const int GetManySlot = 9;

            private IntPtr _iterator;

            private NativeIterator(IntPtr iterator)
            {
                _iterator = iterator;
            }

            public static unsafe NativeIterator First(WinRT.IWinRTObject source)
            {
                var iid = WinRT.GuidGenerator.CreateIID(typeof(IEnumerable<object>));
                int hr = source.NativeObject.TryAs(iid, out IntPtr iterable);
                if (hr < 0 || iterable == IntPtr.Zero)
                {
                    throw new InvalidOperationException("The items source is not an IIterable<IInspectable> (hr 0x" + hr.ToString("X8", CultureInfo.InvariantCulture) + ").");
                }
                try
                {
                    IntPtr iterator = IntPtr.Zero;
                    hr = ((delegate* unmanaged<IntPtr, IntPtr*, int>)(*(IntPtr**)iterable)[FirstSlot])(iterable, &iterator);
                    if (hr < 0 || iterator == IntPtr.Zero)
                    {
                        throw new InvalidOperationException("IIterable.First failed (hr 0x" + hr.ToString("X8", CultureInfo.InvariantCulture) + ").");
                    }
                    return new NativeIterator(iterator);
                }
                finally
                {
                    global::System.Runtime.InteropServices.Marshal.Release(iterable);
                }
            }

            public object Current
            {
                get
                {
                    int hr = TryGetCurrent(out object value);
                    Verify.AreEqual(0, hr, "IIterator.Current HRESULT");
                    return value;
                }
            }

            public unsafe bool HasCurrent
            {
                get
                {
                    byte value = 0;
                    int hr = ((delegate* unmanaged<IntPtr, byte*, int>)(*(IntPtr**)_iterator)[HasCurrentSlot])(_iterator, &value);
                    Verify.AreEqual(0, hr, "IIterator.HasCurrent HRESULT");
                    return value != 0;
                }
            }

            public unsafe int TryGetCurrent(out object value)
            {
                IntPtr item = IntPtr.Zero;
                int hr = ((delegate* unmanaged<IntPtr, IntPtr*, int>)(*(IntPtr**)_iterator)[CurrentSlot])(_iterator, &item);
                value = TakeItem(item);
                return hr;
            }

            public unsafe int TryMoveNext(out bool hasCurrent)
            {
                byte value = 0;
                int hr = ((delegate* unmanaged<IntPtr, byte*, int>)(*(IntPtr**)_iterator)[MoveNextSlot])(_iterator, &value);
                hasCurrent = value != 0;
                return hr;
            }

            public unsafe uint GetMany(uint capacity, out List<object> values)
            {
                // One spare slot that GetMany must never write to.
                var items = new IntPtr[capacity + 1];
                uint actual = 0;
                int hr;
                fixed (IntPtr* itemsPointer = items)
                {
                    hr = ((delegate* unmanaged<IntPtr, uint, IntPtr*, uint*, int>)(*(IntPtr**)_iterator)[GetManySlot])(_iterator, capacity, itemsPointer, &actual);
                }
                // Release the returned references before verifying, so a failed check does not leak them.
                bool wroteSpareSlot = items[capacity] != IntPtr.Zero;
                values = new List<object>();
                for (int i = 0; i < items.Length; ++i)
                {
                    object value = TakeItem(items[i]);
                    if (i < actual)
                    {
                        values.Add(value);
                    }
                }
                Verify.AreEqual(0, hr, "IIterator.GetMany HRESULT");
                Verify.IsTrue(actual <= capacity, "GetMany must not report more items than the buffer holds.");
                Verify.IsFalse(wroteSpareSlot, "GetMany must not write past the buffer.");
                return actual;
            }

            public void Dispose()
            {
                if (_iterator != IntPtr.Zero)
                {
                    global::System.Runtime.InteropServices.Marshal.Release(_iterator);
                    _iterator = IntPtr.Zero;
                }
            }

            // Converts an owned IInspectable pointer to a managed object and releases the pointer.
            private static object TakeItem(IntPtr item)
            {
                if (item == IntPtr.Zero)
                {
                    return null;
                }
                try
                {
                    return WinRT.MarshalInspectable<object>.FromAbi(item);
                }
                finally
                {
                    global::System.Runtime.InteropServices.Marshal.Release(item);
                }
            }
        }

        private static void VerifyFactoryContainers(ItemsRepeater repeater, IList<string> items)
        {
            var ellipsis = repeater.TryGetElement(0) as BreadcrumbBarItem;
            Verify.IsNotNull(ellipsis, "The ellipsis container should be a BreadcrumbBarItem.");
            if (ellipsis != null)
            {
                Verify.AreEqual(FactoryTag, ellipsis.Tag as string, "The ellipsis container should come from the factory.");
            }
            for (int i = 1; i <= items.Count; ++i)
            {
                var item = repeater.TryGetElement(i) as BreadcrumbBarItem;
                Verify.IsNotNull(item, string.Format(CultureInfo.InvariantCulture, "Container {0} should be a BreadcrumbBarItem.", i));
                if (item == null)
                {
                    continue;
                }
                Verify.AreEqual(FactoryTag, item.Tag as string, string.Format(CultureInfo.InvariantCulture, "Container {0} should come from the factory.", i));
                Verify.AreEqual(items[i - 1], item.Content as string, string.Format(CultureInfo.InvariantCulture, "Container {0} should show its data item.", i));
            }
            Verify.IsNull(repeater.TryGetElement(items.Count + 1), "There should be no container after the last item.");
        }

        private static ItemsRepeater GetRepeater(BreadcrumbBar breadcrumb)
        {
            return breadcrumb.FindVisualChildByName("PART_ItemsRepeater") as ItemsRepeater;
        }

        private static void InvokeItem(BreadcrumbBarItem item)
        {
            var invokeProvider = FrameworkElementAutomationPeer.CreatePeerForElement(item) as IInvokeProvider;
            if (invokeProvider == null)
            {
                Verify.Fail("The BreadcrumbBarItem peer should support Invoke.");
                return;
            }
            invokeProvider.Invoke();
        }

        private ItemsRepeater FindOpenDropDownRepeater()
        {
            foreach (var popup in VisualTreeHelper.GetOpenPopupsForXamlRoot(Content.XamlRoot))
            {
                if (popup.Child == null)
                {
                    continue;
                }
                var candidates = new List<ItemsRepeater>();
                if (popup.Child is ItemsRepeater childRepeater)
                {
                    candidates.Add(childRepeater);
                }
                candidates.AddRange(TestUtilities.FindDescendents<ItemsRepeater>(popup.Child));
                var match = candidates.FirstOrDefault(r => r.Name == "PART_EllipsisItemsRepeater");
                if (match != null)
                {
                    return match;
                }
            }
            return null;
        }

        private void CloseOpenPopups()
        {
            if (Content == null || Content.XamlRoot == null)
            {
                return;
            }
            foreach (var popup in VisualTreeHelper.GetOpenPopupsForXamlRoot(Content.XamlRoot))
            {
                popup.IsOpen = false;
            }
        }

        // Returns the current state of a visual state group defined on the template root of a control.
        private static string GetCurrentState(Control control, string groupName)
        {
            if (VisualTreeHelper.GetChildrenCount(control) == 0)
            {
                return null;
            }
            var templateRoot = VisualTreeHelper.GetChild(control, 0) as FrameworkElement;
            if (templateRoot == null)
            {
                return null;
            }
            var group = VisualStateManager.GetVisualStateGroups(templateRoot).FirstOrDefault(g => g.Name == groupName);
            return group?.CurrentState?.Name;
        }

        // Enabled drop-down items are Normal, or PointerOver if the mouse happens to rest on the flyout.
        private static void VerifyEnabledDropDownState(BreadcrumbBarItem item, string description)
        {
            string state = GetCurrentState(item, "EllipsisDropDownItemCommonStates");
            Verify.IsTrue(state == "Normal" || state == "PointerOver",
                string.Format(CultureInfo.InvariantCulture, "{0} should be in an enabled state (Normal/PointerOver), actual '{1}'.", description, state ?? "<null>"));
        }

        private static void VerifyEnabledButtonState(Button button, string description)
        {
            string state = GetCurrentState(button, "CommonStates");
            string[] allowed = new[] { "Normal", "PointerOver", "Pressed" };
            Verify.IsTrue(allowed.Contains(state),
                string.Format(CultureInfo.InvariantCulture, "{0}'s button should be in an enabled state, actual '{1}'.",
                    description, state ?? "<null>"));
        }

        // The current (last) item is shown through PART_LastItemContentPresenter; its item button stays collapsed.
        private static void VerifyCurrentItemPresentation(BreadcrumbBarItem current, Button currentButton, string description)
        {
            Verify.AreEqual("LastItem", GetCurrentState(current, "InlineItemTypeStates"), description + " should be shown as the last item.");
            Verify.AreEqual(Visibility.Collapsed, currentButton.Visibility, description + "'s item button should stay collapsed.");
            var lastItemPresenter = current.FindVisualChildByName("PART_LastItemContentPresenter") as ContentPresenter;
            Verify.IsNotNull(lastItemPresenter, description + ": PART_LastItemContentPresenter should exist.");
            if (lastItemPresenter != null)
            {
                Verify.AreEqual(Visibility.Visible, lastItemPresenter.Visibility, description + "'s last-item presenter should be visible.");
            }
        }

        private static void VerifyAreClose(double expected, double actual, string message)
        {
            Verify.IsTrue(Math.Abs(expected - actual) <= 0.5,
                string.Format(CultureInfo.InvariantCulture, "{0} Expected {1}, actual {2}.", message, expected, actual));
        }

        private static DataTemplate CreateBreadcrumbBarItemTemplate(string tag)
        {
            return (DataTemplate)XamlReader.Load(
                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                    <controls:BreadcrumbBarItem Tag='" + tag + @"'/>
                  </DataTemplate>");
        }

        private partial class RecordingTemplateSelector : DataTemplateSelector
        {
            public DataTemplate ItemTemplate { get; set; }
            public DataTemplate EllipsisTemplate { get; set; }
            public List<object> RequestedItems { get; } = new List<object>();

            protected override DataTemplate SelectTemplateCore(object item)
            {
                RequestedItems.Add(item);
                return item == null ? EllipsisTemplate : ItemTemplate;
            }

            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container)
            {
                return SelectTemplateCore(item);
            }
        }

        private partial class RecordingElementFactory : ElementFactory
        {
            public List<object> RequestedData { get; } = new List<object>();

            protected override UIElement GetElementCore(ElementFactoryGetArgs args)
            {
                RequestedData.Add(args.Data);
                return new BreadcrumbBarItem { Tag = FactoryTag };
            }

            protected override void RecycleElementCore(ElementFactoryRecycleArgs args)
            {
            }
        }

        // Reports a large width when measured without a width limit and a small width otherwise.
        private partial class ElasticElement : FrameworkElement
        {
            private readonly double _unconstrainedWidth;
            private readonly double _constrainedWidth;

            public ElasticElement(double unconstrainedWidth, double constrainedWidth)
            {
                _unconstrainedWidth = unconstrainedWidth;
                _constrainedWidth = constrainedWidth;
            }

            protected override Size MeasureOverride(Size availableSize)
            {
                double width = double.IsInfinity(availableSize.Width) ? _unconstrainedWidth : Math.Min(_constrainedWidth, availableSize.Width);
                return new Size(width, 20);
            }
        }
    }
}
