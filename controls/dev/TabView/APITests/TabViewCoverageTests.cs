// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading;
using Windows.Foundation;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Path = Microsoft.UI.Xaml.Shapes.Path;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // TabView behaviors that need no real input: automation peers, containers for data items, visual states,
    // selection bookkeeping, focus hand-off, scrolling and item container transitions.
    // Not in TabViewTests, which is disabled (#40853867).
    [TestClass]
    public partial class TabViewCoverageTests : ApiTestBase
    {
        private static readonly TimeSpan EventTimeout = TimeSpan.FromSeconds(5);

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
        [TestProperty("Description", "TabViewItemAutomationPeer reports the TabViewItem class name, the TabItem control type, and falls back to the header text for its name.")]
        public void VerifyTabViewItemAutomationPeerNameAndClassName()
        {
            TabViewItem documentsTab = null;
            TabViewItem namedTab = null;
            TabViewItem headerlessTab = null;

            RunOnUI(() =>
            {
                // Not in the tree and without a template, so the base peer has no name of its own and the
                // TabViewItem peer has to fall back to the header.
                documentsTab = new TabViewItem { Header = "Documents" };

                var tabView = new TabView();
                namedTab = new TabViewItem { Header = "Header text" };
                AutomationProperties.SetName(namedTab, "Explicit name");
                headerlessTab = new TabViewItem();
                tabView.TabItems.Add(namedTab);
                tabView.TabItems.Add(headerlessTab);
                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var documentsPeer = FrameworkElementAutomationPeer.CreatePeerForElement(documentsTab);
                Verify.IsTrue(documentsPeer is TabViewItemAutomationPeer, "A TabViewItem should create a TabViewItemAutomationPeer.");
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.TabViewItem", documentsPeer.GetClassName(), "Peer class name");
                Verify.AreEqual(AutomationControlType.TabItem, documentsPeer.GetAutomationControlType(), "Peer control type");
                Verify.AreEqual("Documents", documentsPeer.GetName(), "Without AutomationProperties.Name the peer name should be the header text.");

                documentsTab.Header = "Renamed";
                Verify.AreEqual("Renamed", documentsPeer.GetName(), "The peer name should follow header changes.");

                documentsTab.Header = null;
                Verify.AreEqual(string.Empty, documentsPeer.GetName(), "Without a header the peer name is empty.");

                var namedPeer = FrameworkElementAutomationPeer.CreatePeerForElement(namedTab);
                Verify.AreEqual("Explicit name", namedPeer.GetName(), "AutomationProperties.Name should win over the header.");
                Verify.AreEqual("Microsoft.UI.Xaml.Controls.TabViewItem", namedPeer.GetClassName(), "Peer class name of the named tab");

                var headerlessPeer = FrameworkElementAutomationPeer.CreatePeerForElement(headerlessTab);
                Verify.AreEqual(string.Empty, headerlessPeer.GetName(), "A tab without a name, header or content should have an empty peer name.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A tab whose header is a string, a TextBlock or an element with a name is named after it and not after the text of its content. A name or a label from the app goes first. The string representation of any other header is only used if the content has no text.")]
        public void VerifyTabIsNamedAfterHeaderAndNotContent()
        {
            TabView tabView = null;
            TabViewItem stringTab = null;
            TabViewItem scrollingTab = null;
            TabViewItem textBlockTab = null;
            TabViewItem namedTab = null;
            TabViewItem labeledTab = null;
            TabViewItem headerlessTab = null;
            TextBlock label = null;

            RunOnUI(() =>
            {
                stringTab = new TabViewItem { Header = "Document 1", Content = new TextBlock { Text = "First text" } };
                scrollingTab = new TabViewItem { Header = "Document 2", Content = new ScrollViewer { Content = new TextBlock { Text = "Second text" } } };
                textBlockTab = new TabViewItem { Header = new TextBlock { Text = "Document 3" }, Content = new TextBlock { Text = "Third text" } };
                namedTab = new TabViewItem { Header = "Document 4", Content = new TextBlock { Text = "Fourth text" } };
                AutomationProperties.SetName(namedTab, "Name from the app");
                labeledTab = new TabViewItem { Header = "Document 5", Content = new TextBlock { Text = "Fifth text" } };
                label = new TextBlock { Text = "Label from the app" };
                AutomationProperties.SetLabeledBy(labeledTab, label);
                headerlessTab = new TabViewItem { Content = new TextBlock { Text = "Sixth text" } };

                // Wide enough for all tabs, so that each of them has an item in the automation tree.
                tabView = new TabView { Width = 800, HorizontalAlignment = HorizontalAlignment.Left };
                foreach (var tab in new[] { stringTab, scrollingTab, textBlockTab, namedTab, labeledTab, headerlessTab })
                {
                    tabView.TabItems.Add(tab);
                }

                var panel = WrapInPanel(label);
                panel.Children.Add(tabView);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                VerifyTabName(tabView, stringTab, "Document 1", "string header, TextBlock as content");
                VerifyTabName(tabView, scrollingTab, "Document 2", "string header, ScrollViewer with a TextBlock as content");
                VerifyTabName(tabView, textBlockTab, "Document 3", "TextBlock header");
                VerifyTabName(tabView, namedTab, "Name from the app", "AutomationProperties.Name on the tab");
                VerifyTabName(tabView, labeledTab, "Label from the app", "AutomationProperties.LabeledBy on the tab");
                VerifyTabName(tabView, headerlessTab, "Sixth text", "no header");

                label.Text = string.Empty;
                VerifyTabName(tabView, labeledTab, "Document 5", "label without a text");

                stringTab.Header = "Renamed";
                VerifyTabName(tabView, stringTab, "Renamed", "changed header");

                textBlockTab.Content = new Grid();
                VerifyTabName(tabView, textBlockTab, "Document 3", "TextBlock header, content without a text");

                AutomationProperties.SetName((TextBlock)textBlockTab.Header, "Third document");
                VerifyTabName(tabView, textBlockTab, "Third document", "TextBlock header with AutomationProperties.Name");

                stringTab.Header = new StackPanel();
                VerifyTabName(tabView, stringTab, "First text", "panel without a name as header");

                stringTab.Header = new Version(1, 2);
                VerifyTabName(tabView, stringTab, "First text", "object as header");
                textBlockTab.Header = new Version(1, 2);
                VerifyTabName(tabView, textBlockTab, "1.2", "object as header, content without a text");

                stringTab.HeaderTemplate = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Template' /></DataTemplate>");
                stringTab.Header = "Document 1";
                VerifyTabName(tabView, stringTab, "Document 1", "string header, shown by a HeaderTemplate");
            });
        }

        [TestMethod]
        [TestProperty("Description", "The Selection pattern of TabView and the SelectionItem pattern of TabViewItem: empty selection, Select, AddToSelection, RemoveFromSelection and SelectionContainer.")]
        public void VerifySelectionPatternsOfTabViewAndTabViewItemPeers()
        {
            TabView emptyTabView = null;
            TabView tabView = null;
            TabViewItem tab0 = null;
            TabViewItem tab1 = null;
            TabViewItem tab2 = null;
            TabViewItem standaloneTab = null;

            RunOnUI(() =>
            {
                emptyTabView = new TabView();
                tabView = new TabView();
                tab0 = new TabViewItem { Header = "Tab 0" };
                tab1 = new TabViewItem { Header = "Tab 1" };
                tab2 = new TabViewItem { Header = "Tab 2" };
                tabView.TabItems.Add(tab0);
                tabView.TabItems.Add(tab1);
                tabView.TabItems.Add(tab2);
                standaloneTab = new TabViewItem { Header = "Standalone" };

                var panel = new StackPanel();
                panel.Children.Add(emptyTabView);
                panel.Children.Add(tabView);
                panel.Children.Add(standaloneTab);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var emptySelection = GetPattern<ISelectionProvider>(emptyTabView, PatternInterface.Selection);
                if (emptySelection == null)
                {
                    return;
                }
                IRawElementProviderSimple[] emptySelectionProviders = null;
                Exception getSelectionError = null;
                try
                {
                    emptySelectionProviders = emptySelection.GetSelection();
                }
                catch (Exception e)
                {
                    getSelectionError = e;
                }
                Verify.IsNull(getSelectionError, "GetSelection on a TabView without tabs should not throw: " + getSelectionError);
                // An empty WinRT array can reach C# as null; both mean that no tab is selected.
                Verify.IsTrue(emptySelectionProviders == null || emptySelectionProviders.Length == 0,
                    "A TabView without tabs has no selected tab provider.");
                Verify.IsFalse(emptySelection.CanSelectMultiple, "TabView supports a single selection.");
                Verify.IsTrue(emptySelection.IsSelectionRequired, "TabView requires a selection.");

                var selection = GetPattern<ISelectionProvider>(tabView, PatternInterface.Selection);
                if (selection == null)
                {
                    return;
                }
                var initialSelection = selection.GetSelection();
                Verify.AreEqual(1, initialSelection?.Length ?? 0, "One tab is selected.");
                Verify.AreEqual(0, tabView.SelectedIndex, "The first tab is selected by default.");

                var tab1Item = GetPattern<ISelectionItemProvider>(tab1, PatternInterface.SelectionItem);
                if (tab1Item == null)
                {
                    return;
                }
                Verify.IsFalse(tab1Item.IsSelected, "Tab 1 starts unselected.");
                Verify.IsNotNull(tab1Item.SelectionContainer, "A tab in a TabView has a selection container.");

                tab1Item.Select();
                Verify.IsTrue(tab1Item.IsSelected, "Select() selects Tab 1.");
                Verify.IsTrue(tab1.IsSelected, "Tab 1 IsSelected after Select().");
                Verify.IsFalse(tab0.IsSelected, "Selecting Tab 1 deselects Tab 0.");

                tab1Item.Select();
                Verify.IsTrue(tab1.IsSelected, "Select() on the selected tab keeps it selected.");
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreEqual(1, tabView.SelectedIndex, "TabView.SelectedIndex follows the peer selection.");
                Verify.AreSame(tab1, tabView.SelectedItem, "TabView.SelectedItem follows the peer selection.");

                var tab2Item = GetPattern<ISelectionItemProvider>(tab2, PatternInterface.SelectionItem);
                if (tab2Item == null)
                {
                    return;
                }
                tab2Item.AddToSelection();
                Verify.IsTrue(tab2.IsSelected, "AddToSelection() selects Tab 2.");
                Verify.IsFalse(tab1.IsSelected, "AddToSelection() replaces the single selection.");

                tab2Item.RemoveFromSelection();
                Verify.IsTrue(tab2.IsSelected, "RemoveFromSelection() cannot leave a TabView without a selection, so Tab 2 stays selected.");
                Verify.IsTrue(tab2Item.IsSelected, "The provider still reports Tab 2 as selected.");

                var standaloneItem = GetPattern<ISelectionItemProvider>(standaloneTab, PatternInterface.SelectionItem);
                if (standaloneItem == null)
                {
                    return;
                }
                Verify.IsNull(standaloneItem.SelectionContainer, "A TabViewItem outside a TabView has no selection container.");
                Verify.IsFalse(standaloneItem.IsSelected, "The standalone tab starts unselected.");
                standaloneItem.Select();
                Verify.IsTrue(standaloneTab.IsSelected, "Select() works on a TabViewItem outside a TabView.");
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreEqual(2, tabView.SelectedIndex, "SelectedIndex after AddToSelection/RemoveFromSelection");
                var finalSelection = GetPattern<ISelectionProvider>(tabView, PatternInterface.Selection)?.GetSelection();
                Verify.IsNotNull(finalSelection, "GetSelection returns the selected tab provider.");
                Verify.AreEqual(1, finalSelection?.Length ?? 0, "Still exactly one selected tab provider.");
                if (finalSelection == null || finalSelection.Length != 1)
                {
                    return;
                }
                var selectedPeer = new ProviderPeerProbe().ToPeer(finalSelection[0]);
                Verify.AreSame(FrameworkElementAutomationPeer.CreatePeerForElement(tab2), selectedPeer, "The selected tab provider belongs to Tab 2.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Data items get TabViewItem containers; TabWidthMode and CloseButtonOverlayMode changes reach those containers.")]
        public void VerifyDataItemTabsUseTabViewItemContainers()
        {
            TabView tabView = null;
            TabViewListView listView = null;
            DataTemplate itemTemplate = null;
            var items = new ObservableCollection<object> { "Alpha", "Beta", "Gamma" };
            bool realized = false;

            RunOnUI(() =>
            {
                itemTemplate = (DataTemplate)XamlReader.Load(
                    "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='{Binding}' /></DataTemplate>");
                tabView = new TabView { TabItemsSource = items, TabItemTemplate = itemTemplate, Width = 600, HorizontalAlignment = HorizontalAlignment.Left };

                // Realize the tabs in this same UI callback so that a failure while creating or preparing the
                // containers is reported here as an assertion instead of escaping from a later layout pass.
                var realizationError = RealizeSynchronously(tabView);
                listView = tabView.FindVisualChildByName("TabListView") as TabViewListView;
                var containerTypes = DescribeContainers(listView, items.Count);
                bool allTabViewItems = listView != null && Enumerable.Range(0, items.Count).All(i => listView.ContainerFromIndex(i) is TabViewItem);
                realized = realizationError == null && allTabViewItems;
                if (!realized)
                {
                    // Take the broken tree out before failing so no later layout pass or cleanup runs into it.
                    var teardownError = RemoveContentSynchronously();
                    Verify.IsNull(teardownError, "Removing the data-item tabs after the failure: " + teardownError);
                }

                Verify.IsNull(realizationError, "Realizing data-item tabs must not throw; containers must be TabViewItem. Error: " + realizationError);
                Verify.IsNotNull(listView, "TabListView template part");
                Verify.IsTrue(allTabViewItems, "Every data item container should be a TabViewItem. Containers: " + containerTypes);
            });

            if (!realized)
            {
                return;
            }

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                for (int i = 0; i < items.Count; i++)
                {
                    var container = listView.ContainerFromIndex(i) as TabViewItem;
                    Verify.IsNotNull(container, $"The container for data item {i} should be a TabViewItem.");
                    if (container == null)
                    {
                        return;
                    }
                    Verify.AreEqual(items[i], container.Content, $"Container {i} content");
                    Verify.AreSame(itemTemplate, container.ContentTemplate, $"Container {i} uses TabItemTemplate");
                    Verify.AreEqual(items[i], listView.ItemFromContainer(container), $"ItemFromContainer {i}");
                    Verify.AreEqual(i, listView.IndexFromContainer(container), $"IndexFromContainer {i}");
                }

                Verify.AreEqual(0, tabView.SelectedIndex, "The first data item is selected by default.");
                Verify.AreEqual("Alpha", tabView.SelectedItem, "SelectedItem is the first data item.");
                var tabContentPresenter = tabView.FindVisualChildByName("TabContentPresenter") as ContentPresenter;
                Verify.IsNotNull(tabContentPresenter, "TabContentPresenter template part");
                if (tabContentPresenter == null)
                {
                    return;
                }
                Verify.AreEqual("Alpha", tabContentPresenter.Content, "The selected data item is shown as tab content.");
                Verify.AreSame(itemTemplate, tabContentPresenter.ContentTemplate, "The tab content uses TabItemTemplate.");

                tabView.TabWidthMode = TabViewWidthMode.Compact;
                VerifyStates(listView, "TabWidthModes", "StandardWidth", "Compact", "Compact");

                var gammaContainer = listView.ContainerFromIndex(2) as TabViewItem;
                Verify.IsNotNull(gammaContainer, "Container of the third data item");
                if (gammaContainer == null)
                {
                    return;
                }
                gammaContainer.IsClosable = false;

                tabView.CloseButtonOverlayMode = TabViewCloseButtonOverlayMode.OnPointerOver;
                VerifyStates(listView, "CloseIconStates", "CloseButtonVisible", "CloseButtonCollapsed", "CloseButtonCollapsed");

                tabView.CloseButtonOverlayMode = TabViewCloseButtonOverlayMode.Always;
                VerifyStates(listView, "CloseIconStates", "CloseButtonVisible", "CloseButtonVisible", "CloseButtonCollapsed");

                tabView.TabWidthMode = TabViewWidthMode.Equal;
                VerifyStates(listView, "TabWidthModes", "StandardWidth", "StandardWidth", "StandardWidth");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A standalone TabViewListView creates TabViewItem containers for data items and uses TabViewItem items as their own containers.")]
        public void VerifyTabViewListViewCreatesTabViewItemContainers()
        {
            TabViewListView listView = null;
            TabViewItem ownContainer = null;
            bool realized = false;

            RunOnUI(() =>
            {
                ownContainer = new TabViewItem { Header = "Own container" };
                listView = new TabViewListView { ItemsSource = new List<object> { "One", ownContainer, "Three" } };

                // Realize the items in this same UI callback; see VerifyDataItemTabsUseTabViewItemContainers.
                var realizationError = RealizeSynchronously(listView);
                var containerTypes = DescribeContainers(listView, 3);
                bool allTabViewItems = Enumerable.Range(0, 3).All(i => listView.ContainerFromIndex(i) is TabViewItem);
                realized = realizationError == null && allTabViewItems;
                if (!realized)
                {
                    var teardownError = RemoveContentSynchronously();
                    Verify.IsNull(teardownError, "Removing the list view after the failure: " + teardownError);
                }

                Verify.IsNull(realizationError, "Realizing TabViewListView items must not throw; containers must be TabViewItem. Error: " + realizationError);
                Verify.IsTrue(allTabViewItems, "Every container should be a TabViewItem. Containers: " + containerTypes);
            });

            if (!realized)
            {
                return;
            }

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var first = listView.ContainerFromIndex(0) as TabViewItem;
                Verify.IsNotNull(first, "The container for a string item should be a TabViewItem.");
                if (first == null)
                {
                    return;
                }
                Verify.AreEqual("One", first.Content, "Container 0 content");

                Verify.AreSame(ownContainer, listView.ContainerFromIndex(1), "A TabViewItem item is its own container.");

                var third = listView.ContainerFromIndex(2) as TabViewItem;
                Verify.IsNotNull(third, "The container for the third item should be a TabViewItem.");
                if (third == null)
                {
                    return;
                }
                Verify.AreNotSame(first, third, "Each data item gets its own container.");
                Verify.AreEqual("Three", third.Content, "Container 2 content");
                Verify.AreEqual(2, listView.IndexFromContainer(third), "IndexFromContainer of the third container");
            });
        }

        [TestMethod]
        [TestProperty("Description", "When a TabView that is shown gets other templates, each of them shows the same tabs and the content of the selected one. The selected tab stays selected, and SelectionChanged is not raised.")]
        public void VerifyNewTemplatesShowSameTabs()
        {
            VerifyTabsWithNewTemplates(CreateTabs, (tabView, tabs) =>
            {
                foreach (var tab in tabs)
                {
                    tabView.TabItems.Add(tab);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "New templates show the same tabs also with a TabItemsSource, once of strings and once of TabViewItems.")]
        public void VerifyNewTemplatesShowSameTabsFromTabItemsSource()
        {
            VerifyTabsWithNewTemplates(() => new object[] { "A", "B", "C" }, (tabView, items) => tabView.TabItemsSource = new ObservableCollection<object>(items));
            VerifyTabsWithNewTemplates(CreateTabs, (tabView, tabs) => tabView.TabItemsSource = new ObservableCollection<object>(tabs));
        }

        [TestMethod]
        [TestProperty("Description", "New templates show the same content also when TabItemTemplate makes the tabs from data of the app, and that data holds the elements to show.")]
        public void VerifyNewTemplatesShowSameElementsFromData()
        {
            VerifyTabsWithNewTemplates(
                () => Enumerable.Range(0, 3).Select(i => new TabData { Name = "Tab " + i, Content = new Button { Content = "Content " + i } }).ToArray(),
                (tabView, items) =>
                {
                    tabView.TabItemTemplate = (DataTemplate)XamlReader.Load(
                        "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                        "<TabViewItem Header='{Binding Name}' Content='{Binding Content}' /></DataTemplate>");
                    tabView.TabItemsSource = new ObservableCollection<object>(items);
                });
        }

        [TestMethod]
        [TestProperty("Description", "SelectionChanged is raised for each selection that the list of a new template takes before it has loaded, also for the one the TabView had before. Another new template after that raises nothing.")]
        public void VerifySelectionChangesBeforeNewListHasLoaded()
        {
            TabView tabView = null;
            var selectedIndices = new List<int>();

            RunOnUI(() =>
            {
                tabView = new TabView { TabItemsSource = new ObservableCollection<object> { "A", "B", "C" } };
                tabView.SelectedIndex = 1;
                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                tabView.SelectionChanged += (sender, args) => selectedIndices.Add(tabView.SelectedIndex);

                // All in one tick, so that no new list loads in between.
                tabView.Template = LoadTabViewTemplate();
                tabView.ApplyTemplate();
                tabView.SelectedIndex = 2;
                tabView.SelectedIndex = 1;

                tabView.Template = LoadTabViewTemplate();
                tabView.ApplyTemplate();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() => Verify.AreEqual("2, 1", string.Join(", ", selectedIndices), "SelectedIndex at each SelectionChanged event"));
        }

        private void VerifyTabsWithNewTemplates(Func<object[]> createItems, Action<TabView, object[]> addItems)
        {
            TabView tabView = null;
            TextBlock header = null;
            object[] items = null;
            object[] contents = null;
            object[] tabsWithoutList = null;
            int selectionChangedCount = 0;
            int lowestTabCount = int.MaxValue;

            RunOnUI(() =>
            {
                header = new TextBlock { Text = "Header" };
                tabView = new TabView { TabStripHeader = header };
                items = createItems();
                // Taken before any change, so that a tab which loses its content is noticed.
                contents = items.Select(item => item switch
                {
                    TabViewItem tab => tab.Content,
                    TabData data => data.Content,
                    var text => text,
                }).ToArray();
                addItems(tabView, items);
                tabView.SelectedIndex = 1;
                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                // As after a click on the tab.
                (items[1] as TabViewItem)?.Focus(FocusState.Pointer);

                tabView.SelectionChanged += (sender, args) => selectionChangedCount++;
                tabView.TabItemsChanged += (sender, args) => lowestTabCount = Math.Min(lowestTabCount, sender.TabItems.Count);
            });

            var changes = new (string Name, Action Change)[]
            {
                ("another template", () => tabView.Template = LoadTabViewTemplate()),
                ("the default template again", () => tabView.ClearValue(Control.TemplateProperty)),
                ("a style with another template", () =>
                {
                    var style = new Style(typeof(TabView));
                    style.Setters.Add(new Setter(Control.TemplateProperty, LoadTabViewTemplate()));
                    tabView.Style = style;
                }),
                ("two templates, one right after the other", () =>
                {
                    tabView.Template = LoadTabViewTemplate();
                    tabView.UpdateLayout();
                    tabView.Template = LoadTabViewTemplate();
                }),
                ("a template without a list and then one with a list", () =>
                {
                    tabView.Template = LoadTabViewTemplate(hasList: false);
                    tabView.UpdateLayout();
                    tabsWithoutList = tabView.TabItems.ToArray();
                    tabView.Template = LoadTabViewTemplate();
                }),
            };

            foreach (var (name, change) in changes)
            {
                var error = ChangeAndUpdateLayout(tabView, change);
                Verify.IsNull(error, $"No error when the TabView gets {name}. Error: {error}");
                if (error != null)
                {
                    return;
                }

                RunOnUI(() =>
                {
                    Verify.IsTrue(items.SequenceEqual(tabView.TabItems), $"TabItems has the same tabs after {name}.");
                    Verify.AreEqual(1, tabView.SelectedIndex, $"SelectedIndex after {name}");
                    Verify.AreEqual(items[1], tabView.SelectedItem, $"SelectedItem after {name}");
                    Verify.AreEqual(0, selectionChangedCount, $"Number of SelectionChanged events after {name}");

                    var listView = tabView.FindVisualChildByName("TabListView") as TabViewListView;
                    for (int i = 0; i < items.Length; i++)
                    {
                        var tab = listView?.ContainerFromIndex(i) as TabViewItem;
                        Verify.IsNotNull(tab, $"Tab {i} is shown after {name}.");
                        if (items[i] is TabViewItem)
                        {
                            Verify.AreSame(items[i], tab, $"Tab {i} is still the same one after {name}.");
                        }
                        Verify.AreEqual(contents[i], tab?.Content, $"Tab {i} has its content after {name}.");
                    }

                    var contentPresenter = tabView.FindVisualChildByName("TabContentPresenter") as ContentPresenter;
                    Verify.AreEqual(contents[1], contentPresenter?.Content, $"The content of the selected tab is shown after {name}.");
                    Verify.AreSame(tabView, header.FindVisualParentByType<TabView>(), $"The header is shown after {name}.");
                });
            }

            RunOnUI(() =>
            {
                Verify.IsTrue(items.SequenceEqual(tabsWithoutList), "TabItems keeps the tabs while a template has no list.");
                tabView.SelectedIndex = 2;
            });
            IdleSynchronizer.Wait();

            Verify.AreEqual(1, selectionChangedCount, "Selecting another tab raises SelectionChanged.");
            Verify.IsGreaterThanOrEqual(lowestTabCount, items.Length, "TabItems has all the tabs whenever TabItemsChanged is raised.");
        }

        [TestMethod]
        [TestProperty("Description", "In Compact width mode unselected tabs use the Compact state and hide their header; the selected tab keeps the standard width. Also set before the template is applied.")]
        public void VerifyCompactWidthModeVisualStates()
        {
            TabView tabView = null;
            TabViewListView listView = null;
            TabViewItem tab0 = null;
            TabViewItem tab1 = null;

            RunOnUI(() =>
            {
                tabView = new TabView { Width = 600, HorizontalAlignment = HorizontalAlignment.Left };
                tab0 = new TabViewItem { Header = "Tab 0", IconSource = new SymbolIconSource { Symbol = Symbol.Home } };
                tab1 = new TabViewItem { Header = "Tab 1", IconSource = new SymbolIconSource { Symbol = Symbol.Mail } };
                tabView.TabItems.Add(tab0);
                tabView.TabItems.Add(tab1);
                tabView.TabItems.Add("Plain item");
                tabView.SelectedIndex = 0;

                Log.Comment("Set Compact before the TabView has a template; the plain item has no container yet.");
                tabView.TabWidthMode = TabViewWidthMode.Compact;

                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                listView = tabView.FindVisualChildByName("TabListView") as TabViewListView;
                VerifyStates(listView, "TabWidthModes", "StandardWidth", "Compact", "Compact");
                Verify.AreEqual(Visibility.Visible, GetHeaderPresenter(tab0).Visibility, "The selected tab shows its header.");
                Verify.AreEqual(Visibility.Collapsed, GetHeaderPresenter(tab1).Visibility, "A compact tab hides its header.");

                tabView.SelectedIndex = 1;
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                VerifyStates(listView, "TabWidthModes", "Compact", "StandardWidth", "Compact");
                Verify.AreEqual(Visibility.Collapsed, GetHeaderPresenter(tab0).Visibility, "Tab 0 is compact after losing the selection.");
                Verify.AreEqual(Visibility.Visible, GetHeaderPresenter(tab1).Visibility, "Tab 1 shows its header once selected.");

                var tab3 = new TabViewItem { Header = "Tab 3" };
                tabView.TabItems.Add(tab3);
                Content.UpdateLayout();
                Verify.AreEqual("Compact", GetCurrentStateName(tab3, "TabWidthModes"), "A tab added in Compact mode is compact.");

                tabView.TabWidthMode = TabViewWidthMode.Equal;
                VerifyStates(listView, "TabWidthModes", "StandardWidth", "StandardWidth", "StandardWidth", "StandardWidth");

                tabView.TabWidthMode = TabViewWidthMode.Compact;
                VerifyStates(listView, "TabWidthModes", "Compact", "StandardWidth", "Compact", "Compact");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Setting and clearing Foreground on an unselected tab switches the foreground visual state; a selected tab updates it when it is deselected.")]
        public void VerifyForegroundVisualStates()
        {
            TabView tabView = null;
            TabViewItem tab0 = null;
            TabViewItem tab1 = null;
            SolidColorBrush tab0Brush = null;
            SolidColorBrush tab1Brush = null;
            string tab0StateBefore = null;

            RunOnUI(() =>
            {
                tabView = new TabView();
                tab0 = new TabViewItem { Header = "Tab 0", IconSource = new SymbolIconSource { Symbol = Symbol.Home } };
                tab1 = new TabViewItem { Header = "Tab 1", IconSource = new SymbolIconSource { Symbol = Symbol.Mail } };
                tabView.TabItems.Add(tab0);
                tabView.TabItems.Add(tab1);
                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.IsTrue(tab0.IsSelected, "Tab 0 is selected.");
                Verify.AreEqual("ForegroundNotSet", GetCurrentStateName(tab1, "ForegroundSet"), "Unselected tab without Foreground");

                tab1Brush = new SolidColorBrush(Colors.Blue);
                tab1.Foreground = tab1Brush;
                Verify.AreEqual("ForegroundSet", GetCurrentStateName(tab1, "ForegroundSet"), "Setting Foreground on an unselected tab");

                tab0StateBefore = GetCurrentStateName(tab0, "ForegroundSet");
                tab0Brush = new SolidColorBrush(Colors.Green);
                tab0.Foreground = tab0Brush;
                Verify.AreEqual(tab0StateBefore, GetCurrentStateName(tab0, "ForegroundSet"), "The selected tab does not change its foreground state.");
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreSame(tab1Brush, GetIconControl(tab1).Foreground, "The icon uses the tab Foreground.");
                Verify.AreSame(tab1Brush, GetHeaderPresenter(tab1).Foreground, "The header uses the tab Foreground.");

                tab1.ClearValue(Control.ForegroundProperty);
                Verify.AreEqual("ForegroundNotSet", GetCurrentStateName(tab1, "ForegroundSet"), "Clearing Foreground");
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreSame(Application.Current.Resources["TabViewItemIconForeground"], GetIconControl(tab1).Foreground,
                    "After clearing Foreground the icon uses the theme brush again.");
                Verify.AreSame(Application.Current.Resources["TabViewItemHeaderForeground"], GetHeaderPresenter(tab1).Foreground,
                    "After clearing Foreground the header uses the theme brush again.");

                tabView.SelectedIndex = 1;
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.IsFalse(tab0.IsSelected, "Tab 0 is no longer selected.");
                Verify.AreEqual("ForegroundSet", GetCurrentStateName(tab0, "ForegroundSet"), "Deselected tab with a local Foreground");
                Verify.AreSame(tab0Brush, GetHeaderPresenter(tab0).Foreground, "The deselected tab header uses its Foreground.");
                Verify.AreSame(tab0Brush, GetIconControl(tab0).Foreground, "The deselected tab icon uses its Foreground.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "The automatic tab ToolTip shows a non-empty string header and is disabled for empty, null and non-string headers; an app ToolTip is kept.")]
        public void VerifyAutomaticToolTipFollowsHeader()
        {
            TabViewItem textTab = null;
            TabViewItem emptyTab = null;
            TabViewItem numberTab = null;
            TabViewItem appToolTipTab = null;

            RunOnUI(() =>
            {
                var tabView = new TabView();
                textTab = new TabViewItem { Header = "Docs" };
                emptyTab = new TabViewItem { Header = string.Empty };
                numberTab = new TabViewItem { Header = 42 };
                appToolTipTab = new TabViewItem();
                ToolTipService.SetToolTip(appToolTipTab, "App tooltip");
                appToolTipTab.Header = "Mine";
                tabView.TabItems.Add(textTab);
                tabView.TabItems.Add(emptyTab);
                tabView.TabItems.Add(numberTab);
                tabView.TabItems.Add(appToolTipTab);
                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                VerifyToolTip(textTab, true, "Docs", "string header");
                VerifyToolTip(emptyTab, false, null, "empty string header");
                VerifyToolTip(numberTab, false, null, "non-string header");
                Verify.AreEqual("App tooltip", ToolTipService.GetToolTip(appToolTipTab), "An app-provided ToolTip is not replaced.");

                textTab.Header = 7;
                VerifyToolTip(textTab, false, null, "header changed to a number");

                textTab.Header = null;
                VerifyToolTip(textTab, false, null, "header changed to null");

                textTab.Header = "Again";
                VerifyToolTip(textTab, true, "Again", "header changed back to a string");

                appToolTipTab.Header = "Changed";
                Verify.AreEqual("App tooltip", ToolTipService.GetToolTip(appToolTipTab), "Header changes keep the app-provided ToolTip.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A SelectedItem set before the TabView is loaded is selected once the TabView loads, for TabViewItems and for data items.")]
        public void VerifySelectedItemSetBeforeLoadIsSelected()
        {
            TabView itemsTabView = null;
            TabView dataTabView = null;
            TabViewItem tab0 = null;
            TabViewItem tab2 = null;
            TextBlock tab2Content = null;

            RunOnUI(() =>
            {
                itemsTabView = new TabView();
                tab0 = new TabViewItem { Header = "Tab 0", Content = new TextBlock { Text = "First content" } };
                tab2Content = new TextBlock { Text = "Third content" };
                tab2 = new TabViewItem { Header = "Tab 2", Content = tab2Content };
                itemsTabView.TabItems.Add(tab0);
                itemsTabView.TabItems.Add(new TabViewItem { Header = "Tab 1" });
                itemsTabView.TabItems.Add(tab2);
                itemsTabView.SelectedItem = tab2;

                dataTabView = new TabView { TabItemsSource = new ObservableCollection<object> { "A", "B", "C" } };
                dataTabView.SelectedItem = "B";

                var panel = new StackPanel();
                panel.Children.Add(itemsTabView);
                panel.Children.Add(dataTabView);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreEqual(2, itemsTabView.SelectedIndex, "SelectedIndex matches the SelectedItem set before load.");
                Verify.AreSame(tab2, itemsTabView.SelectedItem, "SelectedItem is kept.");
                Verify.IsTrue(tab2.IsSelected, "Tab 2 is selected.");
                Verify.IsFalse(tab0.IsSelected, "Tab 0 is not selected.");
                var itemsPresenter = itemsTabView.FindVisualChildByName("TabContentPresenter") as ContentPresenter;
                Verify.AreSame(tab2Content, itemsPresenter.Content, "The content of Tab 2 is shown.");

                Verify.AreEqual(1, dataTabView.SelectedIndex, "SelectedIndex matches the data item set before load.");
                Verify.AreEqual("B", dataTabView.SelectedItem, "The data item SelectedItem is kept.");
                var dataPresenter = dataTabView.FindVisualChildByName("TabContentPresenter") as ContentPresenter;
                Verify.AreEqual("B", dataPresenter.Content, "The selected data item is shown as content.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Removing the selected tab selects the next enabled tab at its position, skipping disabled tabs and wrapping to the start; removing the selected last tab selects the new last tab.")]
        public void VerifyRemovingSelectedTabSelectsNextSelectableTab()
        {
            TabView tabView = null;
            TabViewItem tab0 = null;
            TabViewItem tab1 = null;
            TabViewItem tab2 = null;
            TabViewItem tab3 = null;
            TabView lastTabView = null;
            TabViewItem last0 = null;
            TabViewItem last1 = null;
            TabViewItem last2 = null;

            RunOnUI(() =>
            {
                tabView = new TabView();
                tab0 = new TabViewItem { Header = "Tab 0" };
                tab1 = new TabViewItem { Header = "Tab 1" };
                tab2 = new TabViewItem { Header = "Tab 2" };
                tab3 = new TabViewItem { Header = "Tab 3", IsEnabled = false };
                tabView.TabItems.Add(tab0);
                tabView.TabItems.Add(tab1);
                tabView.TabItems.Add(tab2);
                tabView.TabItems.Add(tab3);
                tabView.SelectedIndex = 1;

                lastTabView = new TabView();
                last0 = new TabViewItem { Header = "Last 0" };
                last1 = new TabViewItem { Header = "Last 1" };
                last2 = new TabViewItem { Header = "Last 2" };
                lastTabView.TabItems.Add(last0);
                lastTabView.TabItems.Add(last1);
                lastTabView.TabItems.Add(last2);
                lastTabView.SelectedIndex = 2;

                var panel = new StackPanel();
                panel.Children.Add(tabView);
                panel.Children.Add(lastTabView);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreSame(tab1, tabView.SelectedItem, "Tab 1 is selected before removal.");
                tabView.TabItems.Remove(tab1);

                Verify.AreSame(last2, lastTabView.SelectedItem, "The last tab is selected before removal.");
                lastTabView.TabItems.Remove(last2);
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreEqual(2, lastTabView.TabItems.Count, "Two tabs are left after removing the last tab.");
                Verify.AreSame(last1, lastTabView.SelectedItem, "Removing the selected last tab selects the tab before it, the new last tab.");
                Verify.AreEqual(1, lastTabView.SelectedIndex, "SelectedIndex after removing the last tab");
                Verify.IsTrue(last1.IsSelected, "Last 1 is selected.");
                Verify.IsFalse(last0.IsSelected, "Last 0 is not selected.");
                Verify.AreSame(tab2, tabView.SelectedItem, "Removing selected Tab 1 selects Tab 2, which moved into its position.");
                Verify.AreEqual(1, tabView.SelectedIndex, "SelectedIndex after the first removal");
                Verify.IsTrue(tab2.IsSelected, "Tab 2 is selected.");

                tabView.TabItems.Remove(tab2);
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreEqual(2, tabView.TabItems.Count, "Two tabs are left.");
                Verify.AreSame(tab0, tabView.SelectedItem, "Disabled Tab 3 is now at the removed position, so selection wraps to Tab 0.");
                Verify.AreEqual(0, tabView.SelectedIndex, "SelectedIndex after the second removal");
                Verify.IsTrue(tab0.IsSelected, "Tab 0 is selected.");
                Verify.IsFalse(tab3.IsSelected, "The disabled tab is never selected.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "When focus is in the old tab content and the new tab has nothing focusable, a selection change moves focus to the new tab; focus outside the TabView is left alone.")]
        public void VerifySelectionChangeMovesFocusFromOldTabContent()
        {
            TabView tabView = null;
            Button outsideButton = null;
            Button content0Button = null;
            Button content1Button = null;
            TabViewItem tab2 = null;

            RunOnUI(() =>
            {
                tabView = new TabView { IsAddTabButtonVisible = false };
                content0Button = new Button { Content = "Content 0" };
                content1Button = new Button { Content = "Content 1" };
                tabView.TabItems.Add(new TabViewItem { Header = "Tab 0", Content = WrapInPanel(content0Button) });
                tabView.TabItems.Add(new TabViewItem { Header = "Tab 1", Content = WrapInPanel(content1Button) });
                tab2 = new TabViewItem { Header = "Tab 2", Content = new TextBlock { Text = "Nothing focusable" } };
                tabView.TabItems.Add(tab2);
                outsideButton = new Button { Content = "Outside" };

                var panel = new StackPanel();
                panel.Children.Add(outsideButton);
                panel.Children.Add(tabView);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.IsTrue(content0Button.Focus(FocusState.Keyboard), "The button in Tab 0's content takes focus.");
                tabView.SelectedIndex = 2;
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreSame(tab2, GetFocusedElement(), "Focus was in Tab 0's content and Tab 2's content has nothing focusable, so focus moves to Tab 2.");
                Verify.IsTrue(outsideButton.Focus(FocusState.Keyboard), "The outside button takes focus.");
                tabView.SelectedIndex = 1;
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreSame(outsideButton, GetFocusedElement(), "Focus outside the TabView is not moved by a selection change.");
                Verify.AreEqual(1, tabView.SelectedIndex, "Tab 1 is selected.");
                Verify.AreSame(content1Button, ((tabView.FindVisualChildByName("TabContentPresenter") as ContentPresenter).Content as StackPanel).Children[0],
                    "Tab 1's content is shown.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "When a focused tab loses focus during its close request, focus is redirected to the next focusable tab, else the previous one, else the add-tab button; the close request carries the item and the tab.")]
        public void VerifyFocusedTabLosingFocusDuringCloseRequestMovesToAdjacentTab()
        {
            TabView tabView = null;
            TabView lastTabView = null;
            TabView pairTabView = null;
            TabView dataTabView = null;
            Button outsideButton = null;
            TabViewItem tab0 = null;
            TabViewItem tab1 = null;
            TabViewItem tab3 = null;
            TabViewItem onlyTab = null;
            TabViewItem pairTabA = null;
            TabViewItem pairTabB = null;
            TabViewTabCloseRequestedEventArgs tabViewArgs = null;
            TabViewTabCloseRequestedEventArgs tabArgs = null;
            TabViewTabCloseRequestedEventArgs dataArgs = null;
            int closeRequestCount = 0;

            TypedEventHandler<TabView, TabViewTabCloseRequestedEventArgs> moveFocusOutside = (sender, args) =>
            {
                closeRequestCount++;
                tabViewArgs = args;
                // The app moves focus away from the tab; TabView should redirect it to an adjacent tab.
                outsideButton.Focus(FocusState.Programmatic);
            };
            TypedEventHandler<TabViewItem, TabViewTabCloseRequestedEventArgs> recordTabArgs = (sender, args) => tabArgs = args;
            TypedEventHandler<TabView, TabViewTabCloseRequestedEventArgs> recordDataArgs = (sender, args) => dataArgs = args;

            RunOnUI(() =>
            {
                outsideButton = new Button { Content = "Outside" };

                tabView = new TabView { IsAddTabButtonVisible = false };
                tab0 = new TabViewItem { Header = "Tab 0" };
                tab1 = new TabViewItem { Header = "Tab 1" };
                tab3 = new TabViewItem { Header = "Tab 3" };
                tabView.TabItems.Add(tab0);
                tabView.TabItems.Add(tab1);
                tabView.TabItems.Add(new TabViewItem { Header = "Tab 2", IsEnabled = false });
                tabView.TabItems.Add(tab3);
                tabView.TabCloseRequested += moveFocusOutside;
                tab1.CloseRequested += recordTabArgs;

                lastTabView = new TabView { IsAddTabButtonVisible = true };
                onlyTab = new TabViewItem { Header = "Only tab" };
                lastTabView.TabItems.Add(onlyTab);
                lastTabView.TabItems.Add(new TabViewItem { Header = "Disabled tab", IsEnabled = false });
                lastTabView.TabCloseRequested += moveFocusOutside;

                // Two tabs and an add-tab button: closing the second tab must move focus back to the first tab (index 0).
                pairTabView = new TabView { IsAddTabButtonVisible = true };
                pairTabA = new TabViewItem { Header = "Tab A" };
                pairTabB = new TabViewItem { Header = "Tab B" };
                pairTabView.TabItems.Add(pairTabA);
                pairTabView.TabItems.Add(pairTabB);
                pairTabView.TabCloseRequested += moveFocusOutside;

                dataTabView = new TabView { TabItemsSource = new ObservableCollection<object> { "X", "Y" } };
                dataTabView.TabCloseRequested += recordDataArgs;

                var panel = new StackPanel();
                panel.Children.Add(outsideButton);
                panel.Children.Add(tabView);
                panel.Children.Add(lastTabView);
                panel.Children.Add(pairTabView);
                panel.Children.Add(dataTabView);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    Verify.IsTrue(tab1.Focus(FocusState.Keyboard), "Tab 1 takes focus.");
                    InvokeCloseButton(tab1);
                    Verify.AreEqual(1, closeRequestCount, "One TabCloseRequested for Tab 1.");
                    Verify.AreSame(tab1, tabViewArgs?.Tab, "TabCloseRequested.Tab is the closed tab.");
                    Verify.AreSame(tab1, tabViewArgs?.Item, "For TabItems the closed item is the TabViewItem itself.");
                    Verify.IsNotNull(tabArgs, "TabViewItem.CloseRequested is raised for Tab 1.");
                    if (tabArgs != null)
                    {
                        Verify.AreSame(tab1, tabArgs.Tab, "TabViewItem.CloseRequested.Tab is Tab 1.");
                        Verify.AreSame(tab1, tabArgs.Item, "TabViewItem.CloseRequested.Item is Tab 1.");
                    }
                    Verify.AreSame(tab3, GetFocusedElement(), "Focus skips disabled Tab 2 and moves to Tab 3.");
                    Verify.AreEqual(4, tabView.TabItems.Count, "The handler did not remove the tab.");

                    Verify.IsTrue(tab3.Focus(FocusState.Keyboard), "Tab 3 takes focus.");
                    InvokeCloseButton(tab3);
                    Verify.AreSame(tab3, tabViewArgs?.Tab, "TabCloseRequested.Tab is Tab 3.");
                    Verify.AreSame(tab1, GetFocusedElement(), "Tab 3 is last and Tab 2 is disabled, so focus moves back to Tab 1.");

                    Verify.IsTrue(onlyTab.Focus(FocusState.Keyboard), "The only enabled tab takes focus.");
                    InvokeCloseButton(onlyTab);
                    Verify.AreSame(onlyTab, tabViewArgs?.Tab, "TabCloseRequested.Tab is the only enabled tab.");
                    var addButton = lastTabView.FindVisualChildByName("AddButton");
                    Verify.IsNotNull(addButton, "AddButton template part");
                    Verify.AreSame(addButton, GetFocusedElement(), "Without another focusable tab, focus moves to the add-tab button.");
                    Verify.AreEqual(3, closeRequestCount, "Three close requests were raised.");

                    Verify.IsTrue(pairTabB.Focus(FocusState.Keyboard), "Tab B takes focus.");
                    InvokeCloseButton(pairTabB);
                    Verify.AreSame(pairTabB, tabViewArgs?.Tab, "TabCloseRequested.Tab is Tab B.");
                    Verify.AreSame(pairTabA, GetFocusedElement(), "Tab B is last, so focus moves back to Tab A at index 0, not to the add-tab button.");
                    Verify.AreEqual(4, closeRequestCount, "Four close requests were raised.");
                    Verify.AreEqual(2, pairTabView.TabItems.Count, "The handler did not remove Tab B.");
                });

                IdleSynchronizer.Wait();

                RunOnUI(() =>
                {
                    var dataListView = dataTabView.FindVisualChildByName("TabListView") as TabViewListView;
                    Verify.IsNotNull(dataListView, "TabListView template part of the data TabView");
                    var yContainer = dataListView?.ContainerFromIndex(1) as TabViewItem;
                    Verify.IsNotNull(yContainer, "Container of data item Y");
                    if (yContainer == null)
                    {
                        return;
                    }
                    InvokeCloseButton(yContainer);
                    Verify.IsNotNull(dataArgs, "TabCloseRequested for the data item tab");
                    if (dataArgs == null)
                    {
                        return;
                    }
                    Verify.AreEqual("Y", dataArgs.Item, "For TabItemsSource the closed item is the data item.");
                    Verify.AreSame(yContainer, dataArgs.Tab, "TabCloseRequested.Tab is the container of the data item.");
                });
            }
            finally
            {
                RunOnUI(() =>
                {
                    if (tabView != null) { tabView.TabCloseRequested -= moveFocusOutside; }
                    if (tab1 != null) { tab1.CloseRequested -= recordTabArgs; }
                    if (lastTabView != null) { lastTabView.TabCloseRequested -= moveFocusOutside; }
                    if (pairTabView != null) { pairTabView.TabCloseRequested -= moveFocusOutside; }
                    if (dataTabView != null) { dataTabView.TabCloseRequested -= recordDataArgs; }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "The scroll-decrease button scrolls the tab strip back by 50 pixels and stops at the start.")]
        public void VerifyScrollDecreaseButtonScrollsBackAndClampsAtStart()
        {
            TabView tabView = null;
            ScrollViewer scrollViewer = null;
            RepeatButton decreaseButton = null;
            RepeatButton increaseButton = null;
            var viewChanged = new AutoResetEvent(false);
            EventHandler<ScrollViewerViewChangedEventArgs> viewChangedHandler = (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChanged.Set();
                }
            };

            RunOnUI(() =>
            {
                tabView = new TabView { Width = 400, HorizontalAlignment = HorizontalAlignment.Left };
                for (int i = 0; i < 20; i++)
                {
                    tabView.TabItems.Add(new TabViewItem { Header = "Tab " + i });
                }
                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    scrollViewer = tabView.FindVisualChildByName("ScrollViewer") as ScrollViewer;
                    decreaseButton = tabView.FindVisualChildByName("ScrollDecreaseButton") as RepeatButton;
                    increaseButton = tabView.FindVisualChildByName("ScrollIncreaseButton") as RepeatButton;
                    Verify.IsNotNull(scrollViewer, "ScrollViewer of the tab strip");
                    Verify.IsNotNull(decreaseButton, "ScrollDecreaseButton");
                    Verify.IsNotNull(increaseButton, "ScrollIncreaseButton");
                    if (scrollViewer == null)
                    {
                        return;
                    }
                    Verify.IsGreaterThan(scrollViewer.ScrollableWidth, 200.0, "20 tabs in 400 pixels need horizontal scrolling.");
                    scrollViewer.ViewChanged += viewChangedHandler;
                });

                if (scrollViewer == null || decreaseButton == null || increaseButton == null)
                {
                    return;
                }

                ScrollTo(scrollViewer, 120, viewChanged);
                InvokeAndWaitForView(decreaseButton, viewChanged, "decrease from 120");
                RunOnUI(() => VerifyAreClose(70.0, scrollViewer.HorizontalOffset, 0.5, "Decrease scrolls back by 50 pixels."));

                ScrollTo(scrollViewer, 30, viewChanged);
                InvokeAndWaitForView(decreaseButton, viewChanged, "decrease from 30");
                RunOnUI(() => VerifyAreClose(0.0, scrollViewer.HorizontalOffset, 0.5, "Decrease stops at the start of the tab strip."));

                double scrollableWidth = 0;
                RunOnUI(() => scrollableWidth = scrollViewer.ScrollableWidth);
                ScrollTo(scrollViewer, scrollableWidth - 10, viewChanged);
                InvokeAndWaitForView(increaseButton, viewChanged, "increase near the end");
                RunOnUI(() => VerifyAreClose(scrollableWidth, scrollViewer.HorizontalOffset, 0.5, "Increase stops at the end of the tab strip."));
            }
            finally
            {
                RunOnUI(() =>
                {
                    if (scrollViewer != null)
                    {
                        scrollViewer.ViewChanged -= viewChangedHandler;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
                viewChanged.Dispose();
            }
        }

        [TestMethod]
        [TestProperty("Description", "When reordering and dropping are both enabled for TabItemsSource tabs, the TabView gives its list its own item container transitions without AddDelete/Content transitions, once; other TabViews keep the shared default.")]
        public void VerifyReorderAndDropSettingsRemoveAddDeleteAndContentTransitions()
        {
            TabView sourceTabView = null;
            TabView otherSourceTabView = null;
            TabView itemsTabView = null;
            TabViewListView sourceList = null;
            TabViewListView otherSourceList = null;
            TabViewListView itemsList = null;
            TransitionCollection original = null;

            RunOnUI(() =>
            {
                sourceTabView = new TabView { TabItemsSource = new ObservableCollection<object> { "A", "B" }, CanReorderTabs = false };
                otherSourceTabView = new TabView { TabItemsSource = new ObservableCollection<object> { "C", "D" }, CanReorderTabs = false };
                itemsTabView = new TabView { CanReorderTabs = false };
                itemsTabView.TabItems.Add(new TabViewItem { Header = "E" });

                var panel = new StackPanel();
                panel.Children.Add(sourceTabView);
                panel.Children.Add(otherSourceTabView);
                panel.Children.Add(itemsTabView);
                Content = panel;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                sourceList = sourceTabView.FindVisualChildByName("TabListView") as TabViewListView;
                otherSourceList = otherSourceTabView.FindVisualChildByName("TabListView") as TabViewListView;
                itemsList = itemsTabView.FindVisualChildByName("TabListView") as TabViewListView;

                Verify.IsNotNull(sourceList, "TabListView of the first TabView");
                Verify.IsNotNull(otherSourceList, "TabListView of the second TabView");
                Verify.IsNotNull(itemsList, "TabListView of the third TabView");
                if (sourceList == null || otherSourceList == null || itemsList == null)
                {
                    return;
                }

                original = sourceList.ItemContainerTransitions;
                Verify.IsNotNull(original, "Default ItemContainerTransitions");
                if (original == null)
                {
                    return;
                }
                Verify.IsTrue(original.Any(t => t is AddDeleteThemeTransition), "The default transitions contain AddDeleteThemeTransition.");
                Verify.IsTrue(original.Any(t => t is ContentThemeTransition), "The default transitions contain ContentThemeTransition.");
                Verify.AreSame(original, otherSourceList.ItemContainerTransitions, "TabViews share the default transitions from the style.");
                var originalCount = original.Count;
                var expectedRemaining = original.Where(t => !(t is AddDeleteThemeTransition) && !(t is ContentThemeTransition)).ToList();

                Log.Comment("Only CanReorderTabs is true (AllowDropTabs is false): the transitions are left alone.");
                otherSourceTabView.AllowDropTabs = false;
                otherSourceTabView.CanReorderTabs = true;
                Verify.AreSame(original, otherSourceList.ItemContainerTransitions, "Reorder without drop keeps the shared transitions.");

                Log.Comment("Reorder and drop enabled for a TabItemsSource TabView.");
                sourceTabView.CanReorderTabs = true;
                var filtered = sourceList.ItemContainerTransitions;
                Verify.AreNotSame(original, filtered, "The TabView uses its own transition collection.");
                Verify.AreEqual(expectedRemaining.Count, filtered.Count, "Only AddDelete/Content transitions are removed.");
                for (int i = 0; i < expectedRemaining.Count; i++)
                {
                    Verify.AreSame(expectedRemaining[i], filtered[i], $"Remaining transition {i} keeps its order.");
                }
                Verify.AreEqual(originalCount, original.Count, "The shared default collection is not modified.");
                Verify.AreSame(original, otherSourceList.ItemContainerTransitions, "Other TabViews keep the shared transitions.");

                Log.Comment("Toggle drop off and on again: the already filtered collection is kept.");
                sourceTabView.AllowDropTabs = false;
                Verify.AreSame(filtered, sourceList.ItemContainerTransitions, "Turning drop off keeps the filtered collection.");
                sourceTabView.AllowDropTabs = true;
                Verify.AreSame(filtered, sourceList.ItemContainerTransitions, "No new collection when nothing needs to be removed.");

                Log.Comment("TabItems (no TabItemsSource): the transitions are left alone.");
                itemsTabView.CanReorderTabs = true;
                Verify.AreSame(original, itemsList.ItemContainerTransitions, "TabItems mode keeps the shared transitions.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Up/Down focus navigation between the tabs of one TabView is canceled, while moving to tabs of another TabView is allowed.")]
        public void VerifyVerticalFocusNavigationBetweenTabs()
        {
            StackPanel root = null;
            TabView topTabView = null;
            TabView bottomTabView = null;
            TabViewItem topTab1 = null;
            TabViewItem bottomTab0 = null;
            bool moved = true;

            RunOnUI(() =>
            {
                topTabView = new TabView { IsAddTabButtonVisible = false, Width = 500, HorizontalAlignment = HorizontalAlignment.Left };
                topTab1 = new TabViewItem { Header = "Top 1", IsClosable = false, Content = new TextBlock { Text = "No focusable content" } };
                topTabView.TabItems.Add(new TabViewItem { Header = "Top 0", IsClosable = false, Content = new TextBlock { Text = "No focusable content" } });
                topTabView.TabItems.Add(topTab1);
                topTabView.TabItems.Add(new TabViewItem { Header = "Top 2", IsClosable = false, Content = new TextBlock { Text = "No focusable content" } });
                topTabView.SelectedIndex = 1;

                bottomTabView = new TabView { IsAddTabButtonVisible = false, Width = 500, HorizontalAlignment = HorizontalAlignment.Left };
                bottomTab0 = new TabViewItem { Header = "Bottom 0", IsClosable = false, Content = new TextBlock { Text = "No focusable content" } };
                bottomTabView.TabItems.Add(bottomTab0);
                bottomTabView.TabItems.Add(new TabViewItem { Header = "Bottom 1", IsClosable = false, Content = new TextBlock { Text = "No focusable content" } });

                root = new StackPanel();
                root.Children.Add(topTabView);
                root.Children.Add(bottomTabView);
                Content = root;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                var options = new FindNextElementOptions { SearchRoot = root };

                Verify.IsTrue(topTab1.Focus(FocusState.Keyboard), "Top 1 takes focus.");
                // TryMoveFocus may report success when the TabView cancels the move, so the oracle is where focus is.
                FocusManager.TryMoveFocus(FocusNavigationDirection.Up, options);
                Verify.AreSame(topTab1, GetFocusedElement(), "Focus stays on Top 1 after Up.");
                Verify.AreEqual(1, topTabView.SelectedIndex, "Up does not change the selection.");

                moved = FocusManager.TryMoveFocus(FocusNavigationDirection.Down, options);
                Verify.IsTrue(moved, "Down from the top TabView moves focus to the TabView below.");
                var focused = GetFocusedElement() as TabViewItem;
                Verify.IsNotNull(focused, "Focus is on a TabViewItem.");
                Verify.AreSame(bottomTabView, focused?.FindVisualParentByType<TabView>(), "The focused tab belongs to the bottom TabView.");

                Verify.IsTrue(bottomTab0.Focus(FocusState.Keyboard), "Bottom 0 takes focus.");
                FocusManager.TryMoveFocus(FocusNavigationDirection.Down, options);
                Verify.AreSame(bottomTab0, GetFocusedElement(), "Focus stays on Bottom 0 after Down.");
                Verify.AreEqual(0, bottomTabView.SelectedIndex, "Down does not change the selection.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A SelectedBackgroundPath template part at a fractional vertical offset that rounds up is moved down to the next whole pixel; otherwise it has no render transform.")]
        public void VerifySelectedBackgroundPathSnapsToWholePixels()
        {
            TabViewItem tab = null;
            Path path = null;

            RunOnUI(() =>
            {
                // A template whose SelectedBackgroundPath is not deferred and not layout-rounded, so its offset can be fractional.
                var template = (ControlTemplate)XamlReader.Load(
                    "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                    "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='TabViewItem'>" +
                    "<Grid x:Name='LayoutRoot' UseLayoutRounding='False' Width='100' Height='60'>" +
                    "<Path x:Name='SelectedBackgroundPath' UseLayoutRounding='False' HorizontalAlignment='Left' VerticalAlignment='Top' " +
                    "Width='20' Height='10' Margin='0,5.6,0,0' Fill='Red' Data='M0,0 L20,0 L20,10 Z' />" +
                    "</Grid></ControlTemplate>");
                tab = new TabViewItem { Header = "Tab", Template = template, UseLayoutRounding = false };
                Content = tab;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                path = tab.FindVisualChildByName("SelectedBackgroundPath") as Path;
                Verify.IsNotNull(path, "SelectedBackgroundPath template part");
                if (path == null)
                {
                    return;
                }
                VerifyPathTranslation(path, 5.6, 0.4, "offset 5.6 rounds up");

                SetPathOffset(path, 5.4, 12);
            });

            if (path == null)
            {
                return;
            }

            IdleSynchronizer.Wait();
            RunOnUI(() => VerifyPathTranslation(path, 5.4, null, "offset 5.4 rounds down: the transform is removed"));

            RunOnUI(() => SetPathOffset(path, 7.5, 14));
            IdleSynchronizer.Wait();
            RunOnUI(() => VerifyPathTranslation(path, 7.5, 0.5, "offset 7.5 rounds up"));

            RunOnUI(() => SetPathOffset(path, 7, 16));
            IdleSynchronizer.Wait();
            RunOnUI(() => VerifyPathTranslation(path, 7, null, "whole offset 7: the transform is removed"));

            RunOnUI(() => SetPathOffset(path, 3, 18));
            IdleSynchronizer.Wait();
            RunOnUI(() => VerifyPathTranslation(path, 3, null, "whole offset 3 without a previous transform"));
        }

        [TestMethod]
        [TestProperty("Description", "With CanTearOutTabs a TabView registers its tab strip as a caption region of its app window, but not while the strip starts left of the window; turning CanTearOutTabs off removes the region again.")]
        public void VerifyTearOutCaptionRegionNeedsTabStripInsideWindow()
        {
            TabView tabView = null;
            Microsoft.UI.Input.InputNonClientPointerSource nonClientSource = null;
            string[] regionsBefore = null;

            RunOnUI(() =>
            {
                tabView = new TabView { Width = 400 };
                tabView.TabItems.Add(new TabViewItem { Header = "Tab 0" });
                tabView.TabItems.Add(new TabViewItem { Header = "Tab 1" });

                // The tab strip starts far left of the window.
                Canvas.SetLeft(tabView, -1000);
                var canvas = new Canvas { Width = 600, Height = 300 };
                canvas.Children.Add(tabView);
                Content = canvas;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            try
            {
                RunOnUI(() =>
                {
                    var windowId = tabView.XamlRoot.ContentIslandEnvironment.AppWindowId;
                    Verify.AreNotEqual(0UL, windowId.Value, "The test content is hosted in an app window.");
                    nonClientSource = Microsoft.UI.Input.InputNonClientPointerSource.GetForWindowId(windowId);
                    regionsBefore = GetCaptionRegions(nonClientSource);
                    Log.Comment("Caption regions before: [" + string.Join(" ", regionsBefore) + "]");

                    var listView = tabView.FindVisualChildByName("TabListView") as FrameworkElement;
                    Verify.IsNotNull(listView, "TabListView template part");
                    var stripX = listView.TransformToVisual(null).TransformPoint(new Point(0, 0)).X;
                    Verify.IsLessThan(stripX, 0.0, "Precondition: the tab strip starts left of the window.");

                    tabView.CanTearOutTabs = true;
                    var regionsOutside = GetCaptionRegions(nonClientSource);
                    Log.Comment("Caption regions with the strip outside the window: [" + string.Join(" ", regionsOutside) + "]");
                    Verify.AreEqual(string.Join(" ", regionsBefore), string.Join(" ", regionsOutside),
                        "A tab strip that starts left of the window is not registered as a caption region.");

                    tabView.CanTearOutTabs = false;
                    Canvas.SetLeft(tabView, 20);
                    tabView.UpdateLayout();
                    Verify.IsGreaterThanOrEqual(listView.TransformToVisual(null).TransformPoint(new Point(0, 0)).X, 0.0,
                        "Precondition: the tab strip is now inside the window.");

                    tabView.CanTearOutTabs = true;
                    var regionsInside = GetCaptionRegions(nonClientSource);
                    Log.Comment("Caption regions with the strip inside the window: [" + string.Join(" ", regionsInside) + "]");
                    var added = regionsInside.Except(regionsBefore).ToArray();
                    Verify.AreEqual(1, added.Length, "Turning CanTearOutTabs on with the strip inside the window adds one caption region.");
                    Verify.AreEqual(regionsBefore.Length + 1, regionsInside.Length, "The other caption regions of the window are kept.");

                    tabView.CanTearOutTabs = false;
                    Verify.AreEqual(string.Join(" ", regionsBefore), string.Join(" ", GetCaptionRegions(nonClientSource)),
                        "Turning CanTearOutTabs off removes the TabView's caption region again.");
                });
            }
            finally
            {
                RunOnUI(() =>
                {
                    // Turn CanTearOutTabs off while the TabView is still loaded. Unloading it does not remove its caption
                    // region (TabView::OnUnloaded does not update the region; product concern PC-4 in the PR description),
                    // and a stale caption region would break later tests in the same window.
                    if (tabView != null)
                    {
                        tabView.CanTearOutTabs = false;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        private static string[] GetCaptionRegions(Microsoft.UI.Input.InputNonClientPointerSource source)
        {
            // InputNonClientPointerSource can report "no regions" as a null array.
            return (source.GetRegionRects(Microsoft.UI.Input.NonClientRegionKind.Caption) ?? Array.Empty<global::Windows.Graphics.RectInt32>())
                .Select(r => string.Format(global::System.Globalization.CultureInfo.InvariantCulture, "({0},{1},{2},{3})", r.X, r.Y, r.Width, r.Height))
                .ToArray();
        }

        private static void VerifyAreClose(double expected, double actual, double tolerance, string message)
        {
            Verify.IsLessThanOrEqual(Math.Abs(expected - actual), tolerance, $"{message}: expected {expected}, actual {actual}");
        }

        private static void SetPathOffset(Path path, double top, double height)
        {
            // The handler runs on SizeChanged, so change the height together with the offset.
            path.Margin = new Thickness(0, top, 0, 0);
            path.Height = height;
            path.UpdateLayout();
        }

        private static void VerifyPathTranslation(Path path, double expectedOffset, double? expectedTranslation, string scenario)
        {
            VerifyAreClose(expectedOffset, path.ActualOffset.Y, 0.001, $"Path offset ({scenario})");
            if (expectedTranslation.HasValue)
            {
                var translate = path.RenderTransform as TranslateTransform;
                Verify.IsNotNull(translate, $"The path has a TranslateTransform ({scenario}).");
                if (translate == null)
                {
                    return;
                }
                VerifyAreClose(expectedTranslation.Value, translate.Y, 0.001, $"TranslateTransform.Y ({scenario})");
                Verify.AreEqual(0.0, translate.X, $"TranslateTransform.X ({scenario})");
                VerifyAreClose(Math.Round(expectedOffset, MidpointRounding.AwayFromZero), path.ActualOffset.Y + translate.Y, 0.001,
                    $"The path is drawn at a whole pixel ({scenario}).");
            }
            else
            {
                // Clearing RenderTransform can read back as a default identity transform, so check the effect:
                // no TranslateTransform and no displacement of the path.
                var transform = path.RenderTransform;
                Verify.IsFalse(transform is TranslateTransform, $"The path has no TranslateTransform ({scenario}).");
                if (transform != null)
                {
                    var bounds = transform.TransformBounds(new Rect(0, 0, 10, 10));
                    Verify.AreEqual(new Rect(0, 0, 10, 10), bounds, $"The path render transform does not move it ({scenario}).");
                }
            }
        }

        private static void ScrollTo(ScrollViewer scrollViewer, double offset, AutoResetEvent viewChanged)
        {
            viewChanged.Reset();
            bool changing = false;
            RunOnUI(() =>
            {
                changing = Math.Abs(scrollViewer.HorizontalOffset - offset) > 0.5;
                scrollViewer.ChangeView(offset, null, null, true);
            });
            if (changing)
            {
                Verify.IsTrue(viewChanged.WaitOne(EventTimeout), $"ScrollViewer should reach offset {offset}.");
            }
            IdleSynchronizer.Wait();
            RunOnUI(() => VerifyAreClose(offset, scrollViewer.HorizontalOffset, 0.5, "Starting offset"));
        }

        private static void InvokeAndWaitForView(RepeatButton button, AutoResetEvent viewChanged, string scenario)
        {
            viewChanged.Reset();
            RunOnUI(() =>
            {
                Verify.IsTrue(button.IsEnabled, $"The scroll button is enabled ({scenario}).");
                var invoker = FrameworkElementAutomationPeer.CreatePeerForElement(button)?.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
                Verify.IsNotNull(invoker, "Scroll button invoke pattern");
                invoker?.Invoke();
            });
            Verify.IsTrue(viewChanged.WaitOne(EventTimeout), $"The tab strip should scroll ({scenario}).");
            IdleSynchronizer.Wait();
        }

        private static void InvokeCloseButton(TabViewItem tab)
        {
            var closeButton = tab?.FindVisualChildByName("CloseButton") as Button;
            Verify.IsNotNull(closeButton, "CloseButton template part");
            if (closeButton == null)
            {
                return;
            }
            var invoker = FrameworkElementAutomationPeer.CreatePeerForElement(closeButton)?.GetPattern(PatternInterface.Invoke) as IInvokeProvider;
            Verify.IsNotNull(invoker, "Close button invoke pattern");
            invoker?.Invoke();
        }

        private static void VerifyToolTip(TabViewItem tab, bool expectedEnabled, object expectedContent, string scenario)
        {
            var toolTip = ToolTipService.GetToolTip(tab) as ToolTip;
            Verify.IsNotNull(toolTip, $"The tab has an automatic ToolTip ({scenario}).");
            if (toolTip == null)
            {
                return;
            }
            Verify.AreEqual(expectedEnabled, toolTip.IsEnabled, $"ToolTip.IsEnabled ({scenario})");
            Verify.AreEqual(expectedContent, toolTip.Content, $"ToolTip.Content ({scenario})");
        }

        private static T GetPattern<T>(UIElement element, PatternInterface pattern) where T : class
        {
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(element);
            Verify.IsNotNull(peer, "Automation peer");
            var provider = peer?.GetPattern(pattern) as T;
            Verify.IsNotNull(provider, $"{pattern} pattern provider");
            return provider;
        }

        // Checks both the peer of the TabViewItem and the item for this tab in the automation tree.
        private static void VerifyTabName(TabView tabView, TabViewItem tab, string expectedName, string scenario)
        {
            Verify.AreEqual(expectedName, FrameworkElementAutomationPeer.CreatePeerForElement(tab)?.GetName(), $"Name of the TabViewItem peer ({scenario})");

            var tabStrip = tabView.FindVisualChildByName("TabListView");
            Verify.IsNotNull(tabStrip, $"TabListView template part ({scenario})");
            if (tabStrip == null)
            {
                return;
            }
            var itemPeer = FrameworkElementAutomationPeer.CreatePeerForElement(tabStrip)?.GetChildren()?.OfType<ItemAutomationPeer>()
                .FirstOrDefault(peer => ReferenceEquals(peer.Item, tab));
            Verify.IsNotNull(itemPeer, $"The automation tree has an item for the tab ({scenario}).");
            Verify.AreEqual(expectedName, itemPeer?.GetName(), $"Name of the item in the automation tree ({scenario})");
        }

        private DependencyObject GetFocusedElement()
        {
            return FocusManager.GetFocusedElement(Content.XamlRoot) as DependencyObject;
        }

        private static StackPanel WrapInPanel(UIElement element)
        {
            var panel = new StackPanel();
            panel.Children.Add(element);
            return panel;
        }

        private static ContentPresenter GetHeaderPresenter(TabViewItem tab)
        {
            var presenter = tab.FindVisualChildByName("ContentPresenter") as ContentPresenter;
            Verify.IsNotNull(presenter, "Header ContentPresenter template part");
            return presenter;
        }

        private static ContentControl GetIconControl(TabViewItem tab)
        {
            var icon = tab.FindVisualChildByName("IconControl") as ContentControl;
            Verify.IsNotNull(icon, "IconControl template part");
            return icon;
        }

        // Returns the current state of the visual state group that contains a state named stateNameInGroup.
        private static string GetCurrentStateName(Control control, string stateNameInGroup)
        {
            var root = (control != null && VisualTreeHelper.GetChildrenCount(control) > 0) ? VisualTreeHelper.GetChild(control, 0) as FrameworkElement : null;
            Verify.IsNotNull(root, "Template root");
            if (root == null)
            {
                return null;
            }
            var group = VisualStateManager.GetVisualStateGroups(root).FirstOrDefault(
                g => g.Name == stateNameInGroup || g.States.Any(s => s.Name == stateNameInGroup));
            Verify.IsNotNull(group, $"Visual state group containing '{stateNameInGroup}'");
            return group?.CurrentState?.Name;
        }

        private class TabData
        {
            public string Name { get; set; }
            public UIElement Content { get; set; }
        }

        private static object[] CreateTabs()
        {
            return Enumerable.Range(0, 3)
                .Select(i => new TabViewItem { Header = "Tab " + i, Content = new Button { Content = "Content " + i } })
                .ToArray();
        }

        private static ControlTemplate LoadTabViewTemplate(bool hasList = true)
        {
            return (ControlTemplate)XamlReader.Load(
                "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' " +
                "xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives' TargetType='TabView'><StackPanel>" +
                "<ContentPresenter Content='{TemplateBinding TabStripHeader}' />" +
                (hasList ? "<primitives:TabViewListView x:Name='TabListView' ItemsSource='{TemplateBinding TabItemsSource}' ItemTemplate='{TemplateBinding TabItemTemplate}' />" : "") +
                "<ContentPresenter x:Name='TabContentPresenter' />" +
                "</StackPanel></ControlTemplate>");
        }

        // Runs the change and lays out. Returns the message of the error that this causes, if any. An error in a Loaded handler
        // of the product only shows up in Application.UnhandledException.
        private string ChangeAndUpdateLayout(FrameworkElement element, Action change)
        {
            string error = null;
            Microsoft.UI.Xaml.UnhandledExceptionEventHandler onUnhandledException = (sender, args) =>
            {
                error = error ?? args.Message;
                args.Handled = true;
            };

            RunOnUI(() =>
            {
                Application.Current.UnhandledException += onUnhandledException;
                try
                {
                    change();
                    element.UpdateLayout();
                }
                catch (Exception e)
                {
                    // The next layout pass would fail too, and take down the test app.
                    error = e.Message;
                    Content = null;
                }
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Application.Current.UnhandledException -= onUnhandledException;
                if (error != null)
                {
                    Content = null;
                }
            });

            return error;
        }

        // Sets Content and runs layout synchronously; returns the exception thrown while realizing items, if any.
        private Exception RealizeSynchronously(FrameworkElement element)
        {
            try
            {
                Content = element;
                element.UpdateLayout();
                return null;
            }
            catch (Exception e)
            {
                return e;
            }
        }

        // Removes Content and runs layout synchronously; returns the exception thrown while tearing down, if any.
        private Exception RemoveContentSynchronously()
        {
            try
            {
                Content = null;
                MUXControlsTestApp.App.TestContentRoot?.UpdateLayout();
                return null;
            }
            catch (Exception e)
            {
                return e;
            }
        }

        private static string DescribeContainers(ListViewBase listView, int count)
        {
            if (listView == null)
            {
                return "<no list view>";
            }
            return string.Join(", ", Enumerable.Range(0, count).Select(i => listView.ContainerFromIndex(i)?.GetType().Name ?? "<null>"));
        }

        private static void VerifyStates(TabViewListView listView, string groupName, params string[] expectedStates)
        {
            for (int i = 0; i < expectedStates.Length; i++)
            {
                var container = listView?.ContainerFromIndex(i) as TabViewItem;
                Verify.IsNotNull(container, $"Container {i}");
                if (container == null)
                {
                    continue;
                }
                Verify.AreEqual(expectedStates[i], GetCurrentStateName(container, groupName), $"{groupName} state of tab {i}");
            }
        }

        // AutomationPeer.PeerFromProvider is protected; a peer subclass maps a provider back to its peer.
        private sealed partial class ProviderPeerProbe : FrameworkElementAutomationPeer
        {
            public ProviderPeerProbe() : base(new Border()) { }

            public AutomationPeer ToPeer(IRawElementProviderSimple provider) => PeerFromProvider(provider);
        }
    }
}
