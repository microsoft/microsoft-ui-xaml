// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Property and event contract checks for TreeView, TreeViewItem, TreeViewItemTemplateSettings and TreeViewNode
    // that the other TreeViewTests don't make: defaults on a new instance, the static DependencyProperty identifiers,
    // round trips, property-changed callbacks, boundary values and handler removal. Each comment lists the API
    // obligations (Controls Factory ids) that the test covers. Defaults come from TreeView.idl and the generated
    // *.properties.cpp files. Every method name starts with "TreeViewApi", "TreeViewItemApi" or "TreeViewNodeApi".
    public partial class TreeViewTests
    {
        // Registers a property-changed callback, runs the change and returns the value read in each callback.
        private static List<object> RecordPropertyChanges(DependencyObject owner, DependencyProperty property, Action change)
        {
            var values = new List<object>();
            long token = owner.RegisterPropertyChangedCallback(property, (sender, dp) => values.Add(sender.GetValue(dp)));
            try
            {
                change();
            }
            finally
            {
                owner.UnregisterPropertyChangedCallback(property, token);
            }
            return values;
        }

        private static void VerifyChangedOnceTo(List<object> values, object expected, string name)
        {
            Verify.AreEqual(1, values.Count, name + " property-changed callback count");
            if (values.Count == 1)
            {
                Verify.AreEqual(expected, values[0], name + " value read in the callback");
            }
        }

        private static void VerifyChangedOnceToSame(List<object> values, object expected, string name)
        {
            Verify.AreEqual(1, values.Count, name + " property-changed callback count");
            if (values.Count == 1)
            {
                Verify.AreSame(expected, values[0], name + " value read in the callback");
            }
        }

        private static DataTemplate LoadTextDataTemplate(string text)
        {
            return (DataTemplate)XamlReader.Load(
                "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='" + text + "'/></DataTemplate>");
        }

        private static Style LoadTreeViewItemTagStyle(string tag)
        {
            return (Style)XamlReader.Load(
                "<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='TreeViewItem'><Setter Property='Tag' Value='" + tag + "'/></Style>");
        }

        // Scenario: New, untemplated TreeView; CanDragItems and CanReorderItems set from their default true to false,
        //   then set to false again.
        // Expected: Each change raises the property-changed callback once, with false; setting the same value again
        //   raises none.
        // Failure means: The CanDragItems/CanReorderItems DPs (TreeView.properties.cpp) no longer notify listeners.
        // Obligations: TreeView.API.Properties.CanDragItems.ChangeNotification,
        //   TreeView.API.Properties.CanReorderItems.ChangeNotification
        [TestMethod]
        public void TreeViewApiCanDragItemsAndCanReorderItemsRaisePropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();

                VerifyChangedOnceTo(RecordPropertyChanges(treeView, TreeView.CanDragItemsProperty, () => treeView.CanDragItems = false), false, "CanDragItems");
                VerifyChangedOnceTo(RecordPropertyChanges(treeView, TreeView.CanReorderItemsProperty, () => treeView.CanReorderItems = false), false, "CanReorderItems");

                Verify.AreEqual(0, RecordPropertyChanges(treeView, TreeView.CanDragItemsProperty, () => treeView.CanDragItems = false).Count,
                    "Setting CanDragItems to its current value raises no callback");
                Verify.AreEqual(0, RecordPropertyChanges(treeView, TreeView.CanReorderItemsProperty, () => treeView.CanReorderItems = false).Count,
                    "Setting CanReorderItems to its current value raises no callback");
            });
        }

        // Scenario: New, untemplated TreeView; ItemTemplate and ItemTemplateSelector set to new instances, then back to null.
        // Expected: Each change raises the property-changed callback once, with the instance that was set (then null).
        // Failure means: The ItemTemplate/ItemTemplateSelector DPs no longer notify listeners (bindings to them would go stale).
        // Obligations: TreeView.API.Properties.ItemTemplate.ChangeNotification,
        //   TreeView.API.Properties.ItemTemplateSelector.ChangeNotification
        [TestMethod]
        public void TreeViewApiItemTemplatePropertiesRaisePropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var template = LoadTextDataTemplate("T1");
                var selector = new TreeViewItemTemplateSelector() { Template1 = template, Template2 = template };

                VerifyChangedOnceToSame(RecordPropertyChanges(treeView, TreeView.ItemTemplateProperty, () => treeView.ItemTemplate = template), template, "ItemTemplate");
                VerifyChangedOnceToSame(RecordPropertyChanges(treeView, TreeView.ItemTemplateSelectorProperty, () => treeView.ItemTemplateSelector = selector), selector, "ItemTemplateSelector");

                VerifyChangedOnceTo(RecordPropertyChanges(treeView, TreeView.ItemTemplateProperty, () => treeView.ItemTemplate = null), null, "ItemTemplate cleared");
                VerifyChangedOnceTo(RecordPropertyChanges(treeView, TreeView.ItemTemplateSelectorProperty, () => treeView.ItemTemplateSelector = null), null, "ItemTemplateSelector cleared");
            });
        }

        // Scenario: New, untemplated TreeView; ItemContainerStyle, ItemContainerStyleSelector and ItemContainerTransitions
        //   set to new instances.
        // Expected: Each change raises the property-changed callback once, with the instance that was set.
        // Failure means: The item container DPs of TreeView no longer notify listeners.
        // Obligations: TreeView.API.Properties.ItemContainerStyle.ChangeNotification,
        //   TreeView.API.Properties.ItemContainerStyleSelector.ChangeNotification,
        //   TreeView.API.Properties.ItemContainerTransitions.ChangeNotification
        [TestMethod]
        public void TreeViewApiItemContainerPropertiesRaisePropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var style = LoadTreeViewItemTagStyle("S1");
                var styleSelector = new TreeViewItemStyleSelector() { Style1 = style, Style2 = style };
                var transitions = new TransitionCollection();
                transitions.Add(new ContentThemeTransition());

                VerifyChangedOnceToSame(RecordPropertyChanges(treeView, TreeView.ItemContainerStyleProperty, () => treeView.ItemContainerStyle = style), style, "ItemContainerStyle");
                VerifyChangedOnceToSame(RecordPropertyChanges(treeView, TreeView.ItemContainerStyleSelectorProperty, () => treeView.ItemContainerStyleSelector = styleSelector), styleSelector, "ItemContainerStyleSelector");
                VerifyChangedOnceTo(RecordPropertyChanges(treeView, TreeView.ItemContainerTransitionsProperty, () => treeView.ItemContainerTransitions = transitions), transitions, "ItemContainerTransitions");
            });
        }

        // Scenario: New, untemplated TreeView; ItemContainerTransitions set to a collection with one ContentThemeTransition.
        // Expected: TreeView.ItemContainerTransitionsProperty is not null and GetValue on it returns the getter's value.
        // Failure means: The static ItemContainerTransitionsProperty identifier no longer identifies the property behind
        //   TreeView.ItemContainerTransitions.
        // Obligations: TreeView.API.Properties.ItemContainerTransitions.Identifier
        [TestMethod]
        public void TreeViewApiItemContainerTransitionsIdentifierMatchesGetter()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var transitions = new TransitionCollection();
                transitions.Add(new ContentThemeTransition());
                treeView.ItemContainerTransitions = transitions;

                Verify.IsNotNull(TreeView.ItemContainerTransitionsProperty);
                Verify.AreEqual(transitions, treeView.ItemContainerTransitions);
                Verify.AreEqual(treeView.ItemContainerTransitions, treeView.GetValue(TreeView.ItemContainerTransitionsProperty));
            });
        }

        // Scenario: New, untemplated TreeView; read ItemsSource, then set it to a collection of 2 strings and read it back.
        // Expected: ItemsSource is null at first; afterwards the getter and GetValue(TreeView.ItemsSourceProperty) return the
        //   same collection, and RootNodes holds one node per item.
        // Failure means: The ItemsSource DP default, getter/setter or identifier (TreeView.properties.cpp) regressed.
        // Obligations: TreeView.API.Properties.ItemsSource.Default, TreeView.API.Properties.ItemsSource.Identifier,
        //   TreeView.API.Properties.ItemsSource.RoundTrip
        [TestMethod]
        public void TreeViewApiItemsSourceDefaultRoundTripAndIdentifier()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                Verify.IsNull(treeView.ItemsSource);
                Verify.IsNull(treeView.GetValue(TreeView.ItemsSourceProperty));

                var items = new ObservableCollection<string>() { "a", "b" };
                treeView.ItemsSource = items;

                Verify.IsNotNull(TreeView.ItemsSourceProperty);
                Verify.AreSame(items, treeView.ItemsSource);
                Verify.AreSame(items, treeView.GetValue(TreeView.ItemsSourceProperty));
                Verify.AreEqual(2, treeView.RootNodes.Count);
            });
        }

        // Scenario: New, untemplated TreeView; ItemsSource set to a collection, then to null.
        // Expected: Each change raises the property-changed callback once, with the collection (then null).
        // Failure means: The ItemsSource DP no longer notifies listeners when it changes.
        // Obligations: TreeView.API.Properties.ItemsSource.ChangeNotification
        [TestMethod]
        public void TreeViewApiItemsSourceRaisesPropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var items = new ObservableCollection<string>() { "a", "b" };

                VerifyChangedOnceToSame(RecordPropertyChanges(treeView, TreeView.ItemsSourceProperty, () => treeView.ItemsSource = items), items, "ItemsSource");
                VerifyChangedOnceTo(RecordPropertyChanges(treeView, TreeView.ItemsSourceProperty, () => treeView.ItemsSource = null), null, "ItemsSource cleared");
            });
        }

        // Scenario: New TreeView, read RootNodes twice before it is templated.
        // Expected: RootNodes is a non-null, empty collection, and both reads return the same collection (the children of
        //   the TreeView's root node, created in the constructor).
        // Failure means: The TreeView constructor no longer creates the root node, or RootNodes returns a new collection on
        //   each read.
        // Obligations: TreeView.API.Properties.RootNodes.Default
        [TestMethod]
        public void TreeViewApiRootNodesIsAnEmptyCollectionOnANewTreeView()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                var rootNodes = treeView.RootNodes;
                Verify.IsNotNull(rootNodes);
                Verify.AreEqual(0, rootNodes.Count);

                var node = new TreeViewNode() { Content = "A" };
                rootNodes.Add(node);
                Verify.AreEqual(1, treeView.RootNodes.Count, "A second read returns the same collection");
                Verify.AreEqual(node, treeView.RootNodes[0]);
            });
        }

        // Scenario: New, untemplated TreeView; read SelectedItem, then set it to a string and read it again.
        // Expected: SelectedItem is null at first; TreeView.SelectedItemProperty is not null and GetValue on it returns the
        //   same value as the getter before and after the set.
        // Failure means: The SelectedItem DP default (null) or its static identifier regressed.
        // Obligations: TreeView.API.Properties.SelectedItem.Default, TreeView.API.Properties.SelectedItem.Identifier
        [TestMethod]
        public void TreeViewApiSelectedItemDefaultAndIdentifier()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                Verify.IsNull(treeView.SelectedItem);
                Verify.IsNotNull(TreeView.SelectedItemProperty);
                Verify.IsNull(treeView.GetValue(TreeView.SelectedItemProperty));

                var item = "Item";
                treeView.SelectedItem = item;
                Verify.AreEqual(item, treeView.SelectedItem);
                Verify.AreEqual(treeView.SelectedItem, treeView.GetValue(TreeView.SelectedItemProperty));
            });
        }

        // Scenario: New TreeView, before and after it is templated.
        // Expected: SelectionMode is Single (MUX_DEFAULT_VALUE in TreeView.idl); TreeView.SelectionModeProperty is not null
        //   and GetValue on it returns Single as well.
        // Failure means: The SelectionMode DP default or its static identifier regressed.
        // Obligations: TreeView.API.Properties.SelectionMode.Default, TreeView.API.Properties.SelectionMode.Identifier
        [TestMethod]
        public void TreeViewApiSelectionModeDefaultAndIdentifier()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                Verify.AreEqual(TreeViewSelectionMode.Single, treeView.SelectionMode);
                Verify.IsNotNull(TreeView.SelectionModeProperty);
                Verify.AreEqual(TreeViewSelectionMode.Single, (TreeViewSelectionMode)treeView.GetValue(TreeView.SelectionModeProperty));

                Content = treeView;
                Content.UpdateLayout();
                Verify.AreEqual(TreeViewSelectionMode.Single, treeView.SelectionMode, "Templating doesn't change the default");
            });
        }

        // Scenario: Node mode A(A0,A1),B laid out; SelectionMode set to Multiple, None and Single in turn. After each set the
        //   TreeView is laid out and A is expanded and collapsed.
        // Expected: The getter and GetValue(TreeView.SelectionModeProperty) return the value that was set, and the TreeView
        //   still expands and collapses A (4 rows, then 2).
        // Failure means: The SelectionMode getter/setter no longer round-trips a declared TreeViewSelectionMode value, or a
        //   SelectionMode change (TreeView::OnPropertyChanged) leaves the TreeView unusable.
        // Obligations: TreeView.API.Properties.SelectionMode.RoundTrip, TreeView.API.Properties.SelectionMode.Boundary.Multiple,
        //   TreeView.API.Properties.SelectionMode.Boundary.None, TreeView.API.Properties.SelectionMode.Boundary.Single
        [TestMethod]
        public void TreeViewApiSelectionModeRoundTripsEveryDeclaredValue()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.IsNotNull(listControl);

                foreach (var mode in new[] { TreeViewSelectionMode.Multiple, TreeViewSelectionMode.None, TreeViewSelectionMode.Single })
                {
                    treeView.SelectionMode = mode;
                    Content.UpdateLayout();
                    Verify.AreEqual(mode, treeView.SelectionMode, "Getter after setting " + mode);
                    Verify.AreEqual(mode, (TreeViewSelectionMode)treeView.GetValue(TreeView.SelectionModeProperty), "GetValue after setting " + mode);

                    treeView.Expand(nodeA);
                    Content.UpdateLayout();
                    Verify.AreEqual(4, listControl.Items.Count, "Rows after expanding A in " + mode);
                    treeView.Collapse(nodeA);
                    Content.UpdateLayout();
                    Verify.AreEqual(2, listControl.Items.Count, "Rows after collapsing A in " + mode);
                }
            });
        }

        // Scenario: Node mode A(A0,A1),B laid out; SelectionMode set to (TreeViewSelectionMode)42, which is not a declared
        //   value; then set to Multiple.
        // Expected: The out-of-range value is either rejected with an exception or accepted and read back as 42; layout
        //   still works; afterwards Multiple is applied as usual (the inner list's SelectionMode is None, as in
        //   TreeViewSelectionModeChangeUpdatesListControlSelectionMode) and A still expands.
        // Failure means: An undeclared SelectionMode value crashes the TreeView or leaves it unable to change mode again.
        // Obligations: TreeView.API.Properties.SelectionMode.Boundary.OutOfRange
        [TestMethod]
        public void TreeViewApiSelectionModeOutOfRangeValueKeepsTheTreeViewUsable()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var listControl = VisualTreeUtils.FindVisualChildByName(treeView, "ListControl") as TreeViewList;
                Verify.IsNotNull(listControl);
                var outOfRange = (TreeViewSelectionMode)42;

                bool rejected = false;
                try
                {
                    treeView.SelectionMode = outOfRange;
                }
                catch (Exception e)
                {
                    rejected = true;
                    Log.Comment("Setting an out-of-range SelectionMode was rejected: " + e.Message);
                }

                if (!rejected)
                {
                    Verify.AreEqual(outOfRange, treeView.SelectionMode, "An accepted out-of-range value reads back");
                }
                Content.UpdateLayout();

                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();
                Verify.AreEqual(TreeViewSelectionMode.Multiple, treeView.SelectionMode);
                Verify.AreEqual(ListViewSelectionMode.None, listControl.SelectionMode);

                treeView.Expand(nodeA);
                Content.UpdateLayout();
                Verify.AreEqual(4, listControl.Items.Count, "Rows after expanding A");
            });
        }

        // Scenario: New TreeView; SelectionMode set to Multiple, then to None.
        // Expected: Each change raises the property-changed callback once, with the new value.
        // Failure means: The SelectionMode DP no longer notifies listeners.
        // Obligations: TreeView.API.Properties.SelectionMode.ChangeNotification
        [TestMethod]
        public void TreeViewApiSelectionModeRaisesPropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();

                VerifyChangedOnceTo(
                    RecordPropertyChanges(treeView, TreeView.SelectionModeProperty, () => treeView.SelectionMode = TreeViewSelectionMode.Multiple),
                    TreeViewSelectionMode.Multiple, "SelectionMode");
                VerifyChangedOnceTo(
                    RecordPropertyChanges(treeView, TreeView.SelectionModeProperty, () => treeView.SelectionMode = TreeViewSelectionMode.None),
                    TreeViewSelectionMode.None, "SelectionMode");
            });
        }

        // Scenario: Node mode A(A0,A1),B laid out, Multiple selection. Two ItemInvoked handlers; the Invoke pattern of B's
        //   item peer is used, then the first handler is removed and B is invoked again.
        // Expected: Both handlers run once for the first invoke, with sender the TreeView; after the removal only the
        //   remaining handler runs for the second invoke.
        // Failure means: The TreeView.ItemInvoked remove accessor (event token bookkeeping) no longer detaches the handler.
        // Obligations: TreeView.API.Events.ItemInvoked.Unsubscribe
        [TestMethod]
        public void TreeViewApiItemInvokedHandlerStopsFiringAfterUnsubscribe()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                treeView.SelectionMode = TreeViewSelectionMode.Multiple;
                Content.UpdateLayout();

                int removedCalls = 0, keptCalls = 0;
                object removedSender = null;
                global::Windows.Foundation.TypedEventHandler<TreeView, TreeViewItemInvokedEventArgs> removed = (s, e) => { removedCalls++; removedSender = s; };
                global::Windows.Foundation.TypedEventHandler<TreeView, TreeViewItemInvokedEventArgs> kept = (s, e) => keptCalls++;
                treeView.ItemInvoked += removed;
                treeView.ItemInvoked += kept;
                try
                {
                    var invokeProvider = GetItemPeer(treeView, nodeB).GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                    Verify.IsNotNull(invokeProvider, "B's peer has the Invoke pattern");
                    if (invokeProvider == null)
                    {
                        return;
                    }

                    invokeProvider.Invoke();
                    Verify.AreEqual(1, removedCalls, "First handler runs for the first invoke");
                    Verify.AreEqual(1, keptCalls, "Second handler runs for the first invoke");
                    Verify.AreSame(treeView, removedSender, "The sender is the TreeView");

                    treeView.ItemInvoked -= removed;
                    invokeProvider.Invoke();
                    Verify.AreEqual(1, removedCalls, "Removed ItemInvoked handler must not run");
                    Verify.AreEqual(2, keptCalls, "The remaining handler still runs");
                }
                finally
                {
                    treeView.ItemInvoked -= removed;
                    treeView.ItemInvoked -= kept;
                }
            });
        }

        // Scenario: Standalone TreeViewItem (no TreeView); CollapsedGlyph, ExpandedGlyph, GlyphBrush, GlyphSize and
        //   GlyphOpacity set to non-default values.
        // Expected: Each change raises the property-changed callback once, with the value that was set.
        // Failure means: The glyph DPs of TreeViewItem (TreeViewItem.properties.cpp) no longer notify listeners, so the
        //   template bindings to them would not update.
        // Obligations: TreeView.API.Properties.TreeViewItemCollapsedGlyph.ChangeNotification,
        //   TreeView.API.Properties.TreeViewItemExpandedGlyph.ChangeNotification,
        //   TreeView.API.Properties.TreeViewItemGlyphBrush.ChangeNotification,
        //   TreeView.API.Properties.TreeViewItemGlyphSize.ChangeNotification,
        //   TreeView.API.Properties.TreeViewItemGlyphOpacity.ChangeNotification
        [TestMethod]
        public void TreeViewItemApiGlyphPropertiesRaisePropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeViewItem();
                var brush = new SolidColorBrush(Colors.Red);

                VerifyChangedOnceTo(RecordPropertyChanges(item, TreeViewItem.CollapsedGlyphProperty, () => item.CollapsedGlyph = "+"), "+", "CollapsedGlyph");
                VerifyChangedOnceTo(RecordPropertyChanges(item, TreeViewItem.ExpandedGlyphProperty, () => item.ExpandedGlyph = "-"), "-", "ExpandedGlyph");
                VerifyChangedOnceToSame(RecordPropertyChanges(item, TreeViewItem.GlyphBrushProperty, () => item.GlyphBrush = brush), brush, "GlyphBrush");
                VerifyChangedOnceTo(RecordPropertyChanges(item, TreeViewItem.GlyphSizeProperty, () => item.GlyphSize = 14.0), 14.0, "GlyphSize");
                VerifyChangedOnceTo(RecordPropertyChanges(item, TreeViewItem.GlyphOpacityProperty, () => item.GlyphOpacity = 0.5), 0.5, "GlyphOpacity");
            });
        }

        // Scenario: Standalone TreeViewItem (no TreeView, no style applied); read GlyphOpacity, set it to 0.5, read it back.
        // Expected: 1.0 at first (MUX_DEFAULT_VALUE in TreeView.idl); TreeViewItem.GlyphOpacityProperty is not null and
        //   GetValue on it returns the getter's value before and after the set; the getter returns 0.5 after the set.
        // Failure means: The GlyphOpacity DP default, getter/setter or identifier regressed.
        // Obligations: TreeView.API.Properties.TreeViewItemGlyphOpacity.Default,
        //   TreeView.API.Properties.TreeViewItemGlyphOpacity.Identifier, TreeView.API.Properties.TreeViewItemGlyphOpacity.RoundTrip
        [TestMethod]
        public void TreeViewItemApiGlyphOpacityDefaultRoundTripAndIdentifier()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeViewItem();
                Verify.AreEqual(1.0, item.GlyphOpacity);
                Verify.IsNotNull(TreeViewItem.GlyphOpacityProperty);
                Verify.AreEqual(1.0, (double)item.GetValue(TreeViewItem.GlyphOpacityProperty));

                item.GlyphOpacity = 0.5;
                Verify.AreEqual(0.5, item.GlyphOpacity);
                Verify.AreEqual(0.5, (double)item.GetValue(TreeViewItem.GlyphOpacityProperty));
            });
        }

        // Sets a double property of a standalone TreeViewItem to each boundary value. The value must either be rejected
        // with an exception or read back exactly (NaN as NaN); afterwards the property must still take a normal value.
        private static void VerifyDoubleBoundaryValues(TreeViewItem item, string name, Func<double> get, Action<double> set, double normal)
        {
            var values = new[] { 0.0, -1.0, double.MaxValue, double.PositiveInfinity, double.NegativeInfinity, double.NaN };
            foreach (var value in values)
            {
                string label = name + " = " + value;
                bool rejected = false;
                try
                {
                    set(value);
                }
                catch (Exception e)
                {
                    rejected = true;
                    Log.Comment(label + " was rejected: " + e.Message);
                }

                if (!rejected)
                {
                    double read = get();
                    if (double.IsNaN(value))
                    {
                        Verify.IsTrue(double.IsNaN(read), label + " reads back NaN");
                    }
                    else
                    {
                        Verify.AreEqual(value, read, label + " reads back");
                    }
                }

                set(normal);
                Verify.AreEqual(normal, get(), name + " takes a normal value again after " + label);
            }
        }

        // Scenario: Standalone TreeViewItem; GlyphOpacity set to 0, -1, Double.MaxValue, +Infinity, -Infinity and NaN, each
        //   followed by 0.5.
        // Expected: Each value is either rejected with an exception or read back exactly; 0.5 is always accepted afterwards.
        //   (GlyphOpacity has no coercion or validation in TreeViewItem; how the template renders these values is not
        //   specified and is not checked here.)
        // Failure means: The GlyphOpacity DP now coerces silently or leaves the item unable to take a normal value.
        // Obligations: TreeView.API.Properties.TreeViewItemGlyphOpacity.Boundary.Zero,
        //   TreeView.API.Properties.TreeViewItemGlyphOpacity.Boundary.Negative,
        //   TreeView.API.Properties.TreeViewItemGlyphOpacity.Boundary.MaxValue,
        //   TreeView.API.Properties.TreeViewItemGlyphOpacity.Boundary.PositiveInfinity,
        //   TreeView.API.Properties.TreeViewItemGlyphOpacity.Boundary.NegativeInfinity,
        //   TreeView.API.Properties.TreeViewItemGlyphOpacity.Boundary.NaN
        [TestMethod]
        public void TreeViewItemApiGlyphOpacityAcceptsBoundaryValues()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeViewItem();
                VerifyDoubleBoundaryValues(item, "GlyphOpacity", () => item.GlyphOpacity, v => item.GlyphOpacity = v, 0.5);
            });
        }

        // Scenario: Standalone TreeViewItem; GlyphSize set to 0, -1, Double.MaxValue, +Infinity, -Infinity and NaN, each
        //   followed by 12.
        // Expected: Each value is either rejected with an exception or read back exactly; 12 is always accepted afterwards.
        //   (GlyphSize has no coercion or validation in TreeViewItem; how the template renders these values is not
        //   specified and is not checked here.)
        // Failure means: The GlyphSize DP now coerces silently or leaves the item unable to take a normal value.
        // Obligations: TreeView.API.Properties.TreeViewItemGlyphSize.Boundary.Zero,
        //   TreeView.API.Properties.TreeViewItemGlyphSize.Boundary.Negative,
        //   TreeView.API.Properties.TreeViewItemGlyphSize.Boundary.MaxValue,
        //   TreeView.API.Properties.TreeViewItemGlyphSize.Boundary.PositiveInfinity,
        //   TreeView.API.Properties.TreeViewItemGlyphSize.Boundary.NegativeInfinity,
        //   TreeView.API.Properties.TreeViewItemGlyphSize.Boundary.NaN
        [TestMethod]
        public void TreeViewItemApiGlyphSizeAcceptsBoundaryValues()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeViewItem();
                VerifyDoubleBoundaryValues(item, "GlyphSize", () => item.GlyphSize, v => item.GlyphSize = v, 12.0);
            });
        }

        // Scenario: Standalone TreeViewItem (no TreeView, so no node); read IsExpanded, then set it to true.
        // Expected: false at first; TreeViewItem.IsExpandedProperty is not null and GetValue on it returns the getter's
        //   value; the set raises the property-changed callback once, with true.
        // Failure means: The IsExpanded DP default, identifier or change notification of TreeViewItem regressed, or
        //   TreeViewItem::OnPropertyChanged fails for an item without a TreeView.
        // Obligations: TreeView.API.Properties.TreeViewItemIsExpanded.Default,
        //   TreeView.API.Properties.TreeViewItemIsExpanded.Identifier,
        //   TreeView.API.Properties.TreeViewItemIsExpanded.ChangeNotification
        [TestMethod]
        public void TreeViewItemApiIsExpandedDefaultIdentifierAndPropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeViewItem();
                Verify.IsFalse(item.IsExpanded);
                Verify.IsNotNull(TreeViewItem.IsExpandedProperty);
                Verify.IsFalse((bool)item.GetValue(TreeViewItem.IsExpandedProperty));

                VerifyChangedOnceTo(RecordPropertyChanges(item, TreeViewItem.IsExpandedProperty, () => item.IsExpanded = true), true, "IsExpanded");
                Verify.IsTrue(item.IsExpanded);
                Verify.IsTrue((bool)item.GetValue(TreeViewItem.IsExpandedProperty));
            });
        }

        // Scenario: Standalone TreeViewItem (no TreeView, so no node); read ItemsSource, set it to a collection, then to null.
        // Expected: null at first; TreeViewItem.ItemsSourceProperty is not null; after the set the getter and GetValue
        //   return the same collection; each change raises the property-changed callback once, with the new value.
        // Failure means: The ItemsSource DP of TreeViewItem (default, getter/setter, identifier or change notification)
        //   regressed, or TreeViewItem::OnPropertyChanged fails for an item without a TreeView.
        // Obligations: TreeView.API.Properties.TreeViewItemItemsSource.Default,
        //   TreeView.API.Properties.TreeViewItemItemsSource.Identifier,
        //   TreeView.API.Properties.TreeViewItemItemsSource.RoundTrip,
        //   TreeView.API.Properties.TreeViewItemItemsSource.ChangeNotification
        [TestMethod]
        public void TreeViewItemApiItemsSourceDefaultRoundTripIdentifierAndPropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeViewItem();
                Verify.IsNull(item.ItemsSource);
                Verify.IsNotNull(TreeViewItem.ItemsSourceProperty);
                Verify.IsNull(item.GetValue(TreeViewItem.ItemsSourceProperty));

                var children = new ObservableCollection<string>() { "c0", "c1" };
                VerifyChangedOnceToSame(RecordPropertyChanges(item, TreeViewItem.ItemsSourceProperty, () => item.ItemsSource = children), children, "ItemsSource");
                Verify.AreSame(children, item.ItemsSource);
                Verify.AreSame(children, item.GetValue(TreeViewItem.ItemsSourceProperty));

                VerifyChangedOnceTo(RecordPropertyChanges(item, TreeViewItem.ItemsSourceProperty, () => item.ItemsSource = null), null, "ItemsSource cleared");
                Verify.IsNull(item.ItemsSource);
            });
        }

        // Scenario: Standalone TreeViewItem (no TreeView, so no node); HasUnrealizedChildren set to true, then false.
        // Expected: Each change raises the property-changed callback once, with the new value.
        // Failure means: The HasUnrealizedChildren DP of TreeViewItem no longer notifies listeners, or
        //   TreeViewItem::OnPropertyChanged fails for an item without a TreeView.
        // Obligations: TreeView.API.Properties.TreeViewItemHasUnrealizedChildren.ChangeNotification
        [TestMethod]
        public void TreeViewItemApiHasUnrealizedChildrenRaisesPropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var item = new TreeViewItem();
                VerifyChangedOnceTo(RecordPropertyChanges(item, TreeViewItem.HasUnrealizedChildrenProperty, () => item.HasUnrealizedChildren = true), true, "HasUnrealizedChildren");
                VerifyChangedOnceTo(RecordPropertyChanges(item, TreeViewItem.HasUnrealizedChildrenProperty, () => item.HasUnrealizedChildren = false), false, "HasUnrealizedChildren cleared");
            });
        }

        // Scenario: Two new TreeViewItems; read TreeViewItemTemplateSettings through the getter and through GetValue.
        // Expected: Each item has its own non-null TreeViewItemTemplateSettings (set in the TreeViewItem constructor);
        //   TreeViewItem.TreeViewItemTemplateSettingsProperty is not null and GetValue on it returns the same instance as
        //   the getter.
        // Failure means: The TreeViewItem constructor no longer creates the template settings, two items share one, or the
        //   static identifier no longer identifies the property.
        // Obligations: TreeView.API.Properties.TreeViewItemTreeViewItemTemplateSettings.Default,
        //   TreeView.API.Properties.TreeViewItemTreeViewItemTemplateSettings.Identifier
        [TestMethod]
        public void TreeViewItemApiTemplateSettingsIsCreatedWithTheItem()
        {
            RunOnUIThread.Execute(() =>
            {
                var item1 = new TreeViewItem();
                var item2 = new TreeViewItem();
                Verify.IsNotNull(item1.TreeViewItemTemplateSettings);
                Verify.IsNotNull(item2.TreeViewItemTemplateSettings);
                Verify.AreNotSame(item1.TreeViewItemTemplateSettings, item2.TreeViewItemTemplateSettings, "Each item has its own settings");

                Verify.IsNotNull(TreeViewItem.TreeViewItemTemplateSettingsProperty);
                Verify.AreSame(item1.TreeViewItemTemplateSettings, item1.GetValue(TreeViewItem.TreeViewItemTemplateSettingsProperty));
            });
        }

        // Scenario: New TreeViewItemTemplateSettings; read CollapsedGlyphVisibility, ExpandedGlyphVisibility and Indentation
        //   through the getters and through GetValue.
        // Expected: The three static identifiers are not null and GetValue on each returns the getter's value (Collapsed,
        //   Collapsed, a zero Thickness).
        // Failure means: A TreeViewItemTemplateSettings static identifier no longer identifies the property behind its getter.
        // Obligations: TreeView.API.Properties.TreeViewItemTemplateSettingsCollapsedGlyphVisibility.Identifier,
        //   TreeView.API.Properties.TreeViewItemTemplateSettingsExpandedGlyphVisibility.Identifier,
        //   TreeView.API.Properties.TreeViewItemTemplateSettingsIndentation.Identifier
        [TestMethod]
        public void TreeViewItemApiTemplateSettingsIdentifiersMatchGetters()
        {
            RunOnUIThread.Execute(() =>
            {
                var settings = new TreeViewItemTemplateSettings();

                Verify.IsNotNull(TreeViewItemTemplateSettings.CollapsedGlyphVisibilityProperty);
                Verify.IsNotNull(TreeViewItemTemplateSettings.ExpandedGlyphVisibilityProperty);
                Verify.IsNotNull(TreeViewItemTemplateSettings.IndentationProperty);

                Verify.AreEqual(settings.CollapsedGlyphVisibility, (Visibility)settings.GetValue(TreeViewItemTemplateSettings.CollapsedGlyphVisibilityProperty));
                Verify.AreEqual(settings.ExpandedGlyphVisibility, (Visibility)settings.GetValue(TreeViewItemTemplateSettings.ExpandedGlyphVisibilityProperty));
                Verify.AreEqual(settings.Indentation, (Thickness)settings.GetValue(TreeViewItemTemplateSettings.IndentationProperty));
                Verify.AreEqual(new Thickness(0), settings.Indentation);
            });
        }

        // Scenario: Node mode A(A0,A1),B laid out; callbacks on the ExpandedGlyphVisibility and CollapsedGlyphVisibility
        //   properties of A's TreeViewItemTemplateSettings; TreeView.Expand(A), then TreeView.Collapse(A).
        // Expected: Before: Expanded Collapsed / Collapsed Visible. Expand raises each callback once (Expanded -> Visible,
        //   Collapsed -> Collapsed); Collapse raises each once again with the opposite values.
        // Failure means: TreeView::OnNodeExpanding/OnNodeCollapsed no longer update the template settings, or the template
        //   settings DPs no longer notify the template bindings.
        // Obligations: TreeView.API.Properties.TreeViewItemTemplateSettingsExpandedGlyphVisibility.ChangeNotification,
        //   TreeView.API.Properties.TreeViewItemTemplateSettingsCollapsedGlyphVisibility.ChangeNotification
        [TestMethod]
        public void TreeViewItemApiTemplateSettingsGlyphVisibilityRaisesPropertyChangedOnExpand()
        {
            RunOnUIThread.Execute(() =>
            {
                var treeView = CreateLaidOutTreeView(out var nodeA, out var nodeA0, out var nodeA1, out var nodeB);
                var containerA = treeView.ContainerFromNode(nodeA) as TreeViewItem;
                Verify.IsNotNull(containerA);
                var settings = containerA.TreeViewItemTemplateSettings;
                Verify.AreEqual(Visibility.Collapsed, settings.ExpandedGlyphVisibility);
                Verify.AreEqual(Visibility.Visible, settings.CollapsedGlyphVisibility);

                var expanded = new List<object>();
                var collapsed = new List<object>();
                long expandedToken = settings.RegisterPropertyChangedCallback(TreeViewItemTemplateSettings.ExpandedGlyphVisibilityProperty,
                    (sender, dp) => expanded.Add(sender.GetValue(dp)));
                long collapsedToken = settings.RegisterPropertyChangedCallback(TreeViewItemTemplateSettings.CollapsedGlyphVisibilityProperty,
                    (sender, dp) => collapsed.Add(sender.GetValue(dp)));
                try
                {
                    treeView.Expand(nodeA);
                    VerifyChangedOnceTo(expanded, Visibility.Visible, "ExpandedGlyphVisibility on Expand");
                    VerifyChangedOnceTo(collapsed, Visibility.Collapsed, "CollapsedGlyphVisibility on Expand");

                    expanded.Clear();
                    collapsed.Clear();
                    treeView.Collapse(nodeA);
                    VerifyChangedOnceTo(expanded, Visibility.Collapsed, "ExpandedGlyphVisibility on Collapse");
                    VerifyChangedOnceTo(collapsed, Visibility.Visible, "CollapsedGlyphVisibility on Collapse");
                }
                finally
                {
                    settings.UnregisterPropertyChangedCallback(TreeViewItemTemplateSettings.ExpandedGlyphVisibilityProperty, expandedToken);
                    settings.UnregisterPropertyChangedCallback(TreeViewItemTemplateSettings.CollapsedGlyphVisibilityProperty, collapsedToken);
                }
            });
        }

        // Scenario: New TreeViewNode, not in any tree.
        // Expected: Content and Parent are null (also through GetValue(TreeViewNode.ContentProperty)); Children is a
        //   non-null, empty collection and a second read returns the same collection.
        // Failure means: The TreeViewNode constructor or the Content DP default regressed.
        // Obligations: TreeView.API.Properties.TreeViewNodeContent.Default, TreeView.API.Properties.TreeViewNodeParent.Default,
        //   TreeView.API.Properties.TreeViewNodeChildren.Default
        [TestMethod]
        public void TreeViewNodeApiNewNodeDefaults()
        {
            RunOnUIThread.Execute(() =>
            {
                var node = new TreeViewNode();
                Verify.IsNull(node.Content);
                Verify.IsNull(node.GetValue(TreeViewNode.ContentProperty));
                Verify.IsNull(node.Parent);

                var children = node.Children;
                Verify.IsNotNull(children);
                Verify.AreEqual(0, children.Count);
                children.Add(new TreeViewNode());
                Verify.AreEqual(1, node.Children.Count, "A second read returns the same collection");
            });
        }

        // Scenario: Detached TreeViewNode with one child; Content set to "X", then IsExpanded set to true.
        // Expected: Each change raises the property-changed callback once, with the new value.
        // Failure means: The Content or IsExpanded DP of TreeViewNode no longer notifies listeners.
        // Obligations: TreeView.API.Properties.TreeViewNodeContent.ChangeNotification,
        //   TreeView.API.Properties.TreeViewNodeIsExpanded.ChangeNotification
        [TestMethod]
        public void TreeViewNodeApiContentAndIsExpandedRaisePropertyChanged()
        {
            RunOnUIThread.Execute(() =>
            {
                var node = new TreeViewNode();
                node.Children.Add(new TreeViewNode() { Content = "child" });

                VerifyChangedOnceTo(RecordPropertyChanges(node, TreeViewNode.ContentProperty, () => node.Content = "X"), "X", "Content");
                VerifyChangedOnceTo(RecordPropertyChanges(node, TreeViewNode.IsExpandedProperty, () => node.IsExpanded = true), true, "IsExpanded");
            });
        }
    }
}
