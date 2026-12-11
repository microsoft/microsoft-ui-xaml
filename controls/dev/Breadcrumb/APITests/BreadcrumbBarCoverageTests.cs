// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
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
                    // result is checked in a later step after the UI thread is idle.
                    target.IsEnabled = false;
                });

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
