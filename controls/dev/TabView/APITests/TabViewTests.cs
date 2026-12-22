// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Animation;
using Common;
using Microsoft.UI.Xaml.Controls;
using System.Collections.Generic;
using System.Linq;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Provider;
using System.Collections.ObjectModel;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Controls;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class TabViewBottomBorderTests : ApiTestBase
    {
        [TestMethod]
        public void VerifyBottomBorderLineStatesFollowSelection()
        {
            VerifyBottomBorderLineStatesFollowSelection(false);
        }

        [TestMethod]
        public void VerifyBottomBorderLineStatesFollowSelection_ItemsSource()
        {
            VerifyBottomBorderLineStatesFollowSelection(true);
        }

        private void VerifyBottomBorderLineStatesFollowSelection(bool useItemsSource)
        {
            var tabView = LoadTabView(useItemsSource);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(6, tabView.TabItems.Count);
                foreach (int selectedIndex in new[] { 1, 4, 5, 0, -1, 2 })
                {
                    tabView.SelectedIndex = selectedIndex;
                    Content.UpdateLayout();
                    VerifyBottomBorderStates(tabView);
                }

                tabView.RequestedTheme = ElementTheme.Dark;
                Content.UpdateLayout();
                VerifyBottomBorderStates(tabView);

                tabView.RequestedTheme = ElementTheme.Light;
                Content.UpdateLayout();
                VerifyBottomBorderStates(tabView);

                if (useItemsSource)
                {
                    var source = (ObservableCollection<string>)tabView.TabItemsSource;
                    source.Insert(0, "Inserted");
                    source.RemoveAt(3);
                }
                else
                {
                    tabView.TabItems.Insert(0, new TabViewItem { Header = "Inserted" });
                    tabView.TabItems.RemoveAt(3);
                }
                Content.UpdateLayout();
                // The new container may not have been realized during the collection change.
                tabView.SelectedIndex = tabView.TabItems.Count - 1;
                VerifyBottomBorderStates(tabView);
            });
        }

        [TestMethod]
        public void VerifySelectionRestoresExternallyChangedBottomBorder()
        {
            var tabView = LoadTabView();
            FrameworkElement border = null;
            RunOnUIThread.Execute(() =>
            {
                tabView.SelectedIndex = 1;
                var item = GetTab(tabView, 5);
                if (item == null)
                {
                    return;
                }
                border = item.FindVisualChildByName("BottomBorderLine");
                Verify.IsTrue(VisualStateManager.GoToState(item, "NoBottomBorderLine", false));
            });
            Verify.IsTrue(border != null, "The tab must have a bottom border line.");
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(Visibility.Collapsed, border.Visibility);
                tabView.SelectedIndex = 2;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(Visibility.Visible, border.Visibility));
        }

        [TestMethod]
        public void VerifyTriggeredBottomBorderStateIsRestoredOnSelection()
        {
            var tabView = LoadTabView();
            TabViewItem item = null;
            RunOnUIThread.Execute(() =>
            {
                item = GetTab(tabView, 5);
                if (item == null)
                {
                    return;
                }
                item.Template = LoadItemTemplate(@"
                    <VisualState x:Name='NormalBottomBorderLine'/>
                    <VisualState x:Name='NoBottomBorderLine'>
                        <VisualState.StateTriggers><StateTrigger IsActive='False'/></VisualState.StateTriggers>
                    </VisualState>");
                item.ApplyTemplate();
                tabView.SelectedIndex = 1;
                var root = (FrameworkElement)VisualTreeHelper.GetChild(item, 0);
                var state = VisualStateManager.GetVisualStateGroups(root).Single().States.Single(s => s.Name == "NoBottomBorderLine");
                ((StateTrigger)state.StateTriggers.Single()).IsActive = true;
            });
            Verify.IsTrue(item != null, "The tab must be realized.");
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NoBottomBorderLine", GetBottomBorderState(item));
                tabView.SelectedIndex = 2;
                Verify.AreEqual("NormalBottomBorderLine", GetBottomBorderState(item));
            });
        }

        [TestMethod]
        public void VerifyRepeatedBottomBorderRequestCompletesStoryboard()
        {
            var tabView = LoadTabView();
            Storyboard storyboard = null;
            using (var completed = new ManualResetEvent(false))
            {
                EventHandler<object> onCompleted = (s, e) => completed.Set();
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        var item = GetTab(tabView, 5);
                        if (item == null)
                        {
                            return;
                        }
                        // Width animates on the UI thread. Completing a storyboard does not end a compositor animation
                        // such as Opacity, so its Completed event would only fire after the full hour.
                        item.Template = LoadItemTemplate(@"
                            <VisualState x:Name='NormalBottomBorderLine'>
                                <Storyboard>
                                    <DoubleAnimation Storyboard.TargetName='Marker' Storyboard.TargetProperty='Width'
                                                     From='0' To='1' Duration='1:00:00' EnableDependentAnimation='True'/>
                                </Storyboard>
                            </VisualState>");
                        item.ApplyTemplate();
                        var root = (FrameworkElement)VisualTreeHelper.GetChild(item, 0);
                        storyboard = VisualStateManager.GetVisualStateGroups(root).Single().States.Single().Storyboard;
                        storyboard.Completed += onCompleted;
                        tabView.SelectedIndex = 1;
                    });
                    Verify.IsTrue(storyboard != null, "The tab must have its storyboard.");
                    Verify.IsTrue(RunOnUIThread.WaitForTick(DefaultWaitTimeInMS), "The running storyboard must produce a frame.");
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(ClockState.Active, storyboard.GetCurrentState());
                        Verify.IsFalse(completed.WaitOne(0), "The storyboard must still be running before the repeated request.");
                        tabView.SelectedIndex = 2;
                    });
                    Verify.IsTrue(completed.WaitOne(DefaultWaitTimeInMS), "The repeated non-animated request must complete the running storyboard.");
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (storyboard != null)
                        {
                            storyboard.Completed -= onCompleted;
                            storyboard.Stop();
                        }
                    });
                }
            }
        }

        [TestMethod]
        public void VerifyRepeatedBottomBorderStateReappliesVisibility()
        {
            var tabView = LoadTabView();
            FrameworkElement border = null;
            RunOnUIThread.Execute(() =>
            {
                tabView.SelectedIndex = 1;
                var item = GetTab(tabView, 1);
                if (item == null)
                {
                    return;
                }
                border = item.FindVisualChildByName("BottomBorderLine");
                // Reproduce deselection during dragging: CommonStates clears the same
                // Visibility setter that the still-current NoBottomBorderLine state uses.
                Verify.IsTrue(VisualStateManager.GoToState(item, "Selected", false));
                Verify.IsTrue(VisualStateManager.GoToState(item, "Normal", false));
            });
            Verify.IsTrue(border != null, "The tab must have a bottom border line.");
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(Visibility.Visible, border.Visibility);
                // As during a drag, request NoBottomBorderLine again without leaving it first.
                tabView.TabItems.Add(new TabViewItem { Header = "Added" });
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(Visibility.Collapsed, border.Visibility));
        }

        [TestMethod]
        public void VerifyCustomManagerReceivesRepeatedBottomBorderRequests()
        {
            var tabView = LoadTabView();

            RunOnUIThread.Execute(() =>
            {
                tabView.SelectedIndex = 1;
                var item = GetTab(tabView, 5);
                if (item == null)
                {
                    return;
                }
                var manager = new BottomBorderVisualStateManager();
                VisualStateManager.SetCustomVisualStateManager((FrameworkElement)VisualTreeHelper.GetChild(item, 0), manager);

                tabView.SelectedIndex = 2;
                Verify.AreEqual(1, manager.BottomBorderCalls, "A custom manager must see even an unchanged normal state.");

                manager.RejectNextBorderState = true;
                tabView.SelectedIndex = 4;
                Verify.AreEqual(2, manager.BottomBorderCalls);
                Verify.AreEqual("NormalBottomBorderLine", GetBottomBorderState(item));

                tabView.TabItems.Add(new TabViewItem { Header = "Added" });
                Content.UpdateLayout();
                Verify.AreEqual(3, manager.BottomBorderCalls, "A failed transition must be retried on the next border update.");
                Verify.AreEqual("RightOfSelectedTab", GetBottomBorderState(item));

                tabView.TabItems.Add(new TabViewItem { Header = "Added again" });
                Content.UpdateLayout();
                Verify.AreEqual(4, manager.BottomBorderCalls, "A successful transition must not suppress the next callback.");
            });
        }

        [TestMethod]
        public void VerifyRetemplateDuringBottomBorderTransition()
        {
            var tabView = LoadTabView();

            RunOnUIThread.Execute(() =>
            {
                tabView.SelectedIndex = 1;
                var item = GetTab(tabView, 5);
                if (item == null)
                {
                    return;
                }
                Verify.AreEqual("NormalBottomBorderLine", GetBottomBorderState(item));

                var replacement = LoadItemTemplate(@"
                    <VisualState x:Name='NormalBottomBorderLine'/>
                    <VisualState x:Name='RightOfSelectedTab'/>");
                var manager = new BottomBorderVisualStateManager
                {
                    AfterSuccessfulBorderTransition = () =>
                    {
                        item.Template = replacement;
                        item.ApplyTemplate();
                    }
                };
                VisualStateManager.SetCustomVisualStateManager((FrameworkElement)VisualTreeHelper.GetChild(item, 0), manager);

                tabView.SelectedIndex = 4;
                Verify.AreEqual(replacement, item.Template);
                tabView.TabItems.Add(new TabViewItem { Header = "Added" });
                Content.UpdateLayout();

                Verify.AreEqual("RightOfSelectedTab", GetBottomBorderState(item),
                    "A successful request on the old root must not skip the same request on its replacement.");
            });
        }

        private TabView LoadTabView(bool useItemsSource = false)
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = new TabView { Width = 1000, TabWidthMode = TabViewWidthMode.Compact };
                var headers = Enumerable.Range(0, 6).Select(i => "Tab " + i);
                if (useItemsSource)
                {
                    tabView.TabItemsSource = new ObservableCollection<string>(headers);
                }
                else
                {
                    foreach (var header in headers)
                    {
                        tabView.TabItems.Add(new TabViewItem { Header = header });
                    }
                }
                Content = tabView;
            });
            IdleSynchronizer.Wait();
            return tabView;
        }

        // A failed Verify only logs on the UI thread, so callers must stop when this returns null.
        private static TabViewItem GetTab(TabView tabView, int index)
        {
            var item = tabView.ContainerFromIndex(index) as TabViewItem;
            Verify.IsNotNull(item, "The tab must be realized.");
            return item;
        }

        private static ControlTemplate LoadItemTemplate(string states)
        {
            return (ControlTemplate)XamlReader.Load($@"
                <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                 xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                 xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                 TargetType='controls:TabViewItem'>
                    <Grid>
                        <VisualStateManager.VisualStateGroups>
                            <VisualStateGroup>{states}</VisualStateGroup>
                        </VisualStateManager.VisualStateGroups>
                        <Border x:Name='Marker'/>
                    </Grid>
                </ControlTemplate>");
        }

        private static string GetBottomBorderState(TabViewItem item)
        {
            var root = (FrameworkElement)VisualTreeHelper.GetChild(item, 0);
            return VisualStateManager.GetVisualStateGroups(root)
                .Single(group => group.States.Any(state => state.Name == "NormalBottomBorderLine"))
                .CurrentState?.Name;
        }

        private static void VerifyBottomBorderStates(TabView tabView)
        {
            for (int i = 0; i < tabView.TabItems.Count; i++)
            {
                var item = GetTab(tabView, i);
                if (item == null)
                {
                    return;
                }
                string expected = "NormalBottomBorderLine";
                if (tabView.SelectedIndex >= 0)
                {
                    expected = i == tabView.SelectedIndex ? "NoBottomBorderLine" :
                        i == tabView.SelectedIndex - 1 ? "LeftOfSelectedTab" :
                        i == tabView.SelectedIndex + 1 ? "RightOfSelectedTab" : expected;
                }
                Verify.AreEqual(expected, GetBottomBorderState(item), $"Tab {i}, selected index {tabView.SelectedIndex}");
            }
        }

        private sealed class BottomBorderVisualStateManager : VisualStateManager
        {
            public int BottomBorderCalls { get; private set; }
            public bool RejectNextBorderState { get; set; }
            public Action AfterSuccessfulBorderTransition { get; set; }

            protected override bool GoToStateCore(Control control, FrameworkElement templateRoot, string stateName,
                VisualStateGroup group, VisualState state, bool useTransitions)
            {
                if (stateName == "NormalBottomBorderLine" || stateName == "NoBottomBorderLine" ||
                    stateName == "LeftOfSelectedTab" || stateName == "RightOfSelectedTab")
                {
                    BottomBorderCalls++;
                    if (RejectNextBorderState)
                    {
                        RejectNextBorderState = false;
                        return false;
                    }
                    var applied = base.GoToStateCore(control, templateRoot, stateName, group, state, useTransitions);
                    if (applied)
                    {
                        AfterSuccessfulBorderTransition?.Invoke();
                    }
                    return applied;
                }
                return base.GoToStateCore(control, templateRoot, stateName, group, state, useTransitions);
            }
        }
    }

    [TestClass]
    [TestProperty("Ignore", "True")] // Disabled due to #40853867
    public class TabViewTests : ApiTestBase
    {
        // Win32 API for setting thread locale (affects native C++ code)
        [DllImport("kernel32.dll")]
        private static extern uint GetThreadLocale();

        [DllImport("kernel32.dll")]
        private static extern bool SetThreadLocale(uint locale);

        [TestMethod]
        public void VerifyCompactTabWidthVisualStates_ItemsMode()
        {
            VerifyCompactTabWidthVisualStates();
        }

        [TestMethod]
        public void VerifyCompactTabWidthVisualStates_ItemsSourceMode()
        {
            VerifyCompactTabWidthVisualStates(isItemsSourceMode: true);           
        }

        private void VerifyCompactTabWidthVisualStates(bool isItemsSourceMode = false)
        {
            TabView tabView = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = new TabView();
                SetupTabViewItems();

                Log.Comment("Set TabWidthMode to compact");
                tabView.TabWidthMode = TabViewWidthMode.Compact;

                Log.Comment("Select a tab. In TabWidthMode compact, a selected tab will not be in compact state. We verify that behavior in this test");
                tabView.SelectedIndex = 0;

                Content = tabView;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Verify a selected tab exists");
                VerifySelectedItem("Tab 0");

                Log.Comment("Verify the created TabView displays every tab in compact mode");
                VerifyTabWidthVisualStates(tabView, tabView.TabItems, true);

                Log.Comment("Verify that adding a new item creates a tab in compact mode");
                AddItem("Tab 3");
                Content.UpdateLayout();

                VerifyTabWidthVisualStates(tabView, new List<object>() { tabView.TabItems[tabView.TabItems.Count - 1] }, true);

                Log.Comment("Change the TabWidthMode to non compact and verify that every tab is no longer in compact mode");
                tabView.TabWidthMode = TabViewWidthMode.Equal;
                Content.UpdateLayout();

                VerifyTabWidthVisualStates(tabView, tabView.TabItems, false);

                Log.Comment("Change the TabWidthMode to compact and verify that every tab is now in compact mode");
                tabView.TabWidthMode = TabViewWidthMode.Compact;
                Content.UpdateLayout();

                VerifyTabWidthVisualStates(tabView, tabView.TabItems, true);
            });

            void SetupTabViewItems()
            {
                if (isItemsSourceMode)
                {
                    var tabItemsSource = new ObservableCollection<string>() { "Tab 0", "Tab 1", "Tab 2" };
                    tabView.TabItemsSource = tabItemsSource;
                }
                else
                {
                    tabView.TabItems.Add(CreateTabViewItem("Tab 0", Symbol.Add));
                    tabView.TabItems.Add(CreateTabViewItem("Tab 1", Symbol.AddFriend));
                    tabView.TabItems.Add(CreateTabViewItem("Tab 2"));
                }
            }

            void VerifySelectedItem(string expectedHeader)
            {
                object selectedItemHeader = isItemsSourceMode
                    ? tabView.SelectedItem
                    : (tabView.SelectedItem as TabViewItem).Header;

                Verify.AreEqual(expectedHeader, selectedItemHeader);
            }

            void AddItem(string header)
            {
                if (isItemsSourceMode)
                {
                    ((ObservableCollection<string>)tabView.TabItemsSource).Add(header);
                }
                else
                {
                    tabView.TabItems.Add(CreateTabViewItem(header));
                }
            }
        }

        [TestMethod]
        public void VerifyTabViewUIABehavior()
        {
            RunOnUIThread.Execute(() =>
            {
                TabView tabView = new TabView();
                Content = tabView;

                tabView.TabItems.Add(CreateTabViewItem("Item 0", Symbol.Add));
                tabView.TabItems.Add(CreateTabViewItem("Item 1", Symbol.AddFriend));
                tabView.TabItems.Add(CreateTabViewItem("Item 2"));

                Content.UpdateLayout();

                var tabViewPeer = FrameworkElementAutomationPeer.CreatePeerForElement(tabView);
                Verify.IsNotNull(tabViewPeer);
                var tabViewSelectionPattern = tabViewPeer.GetPattern(PatternInterface.Selection);
                Verify.IsNotNull(tabViewSelectionPattern);
                var selectionProvider = tabViewSelectionPattern as ISelectionProvider;
                // Tab controls must require selection
                Verify.IsTrue(selectionProvider.IsSelectionRequired);
            });
        }

        [TestMethod]
        public void VerifyTabViewItemUIABehavior()
        {
            TabView tabView = null;

            TabViewItem tvi0 = null;
            TabViewItem tvi1 = null;
            TabViewItem tvi2 = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = new TabView();
                Content = tabView;

                tvi0 = CreateTabViewItem("Item 0", Symbol.Add);
                tvi1 = CreateTabViewItem("Item 1", Symbol.AddFriend);
                tvi2 = CreateTabViewItem("Item 2");

                tabView.TabItems.Add(tvi0);
                tabView.TabItems.Add(tvi1);
                tabView.TabItems.Add(tvi2);

                tabView.SelectedIndex = 0;
                tabView.SelectedItem = tvi0;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var selectionItemProvider = GetProviderFromTVI(tvi0);
                Verify.IsTrue(selectionItemProvider.IsSelected, "Item should be selected");

                selectionItemProvider = GetProviderFromTVI(tvi1);
                Verify.IsFalse(selectionItemProvider.IsSelected, "Item should not be selected");

                Log.Comment("Change selection through automationpeer");
                selectionItemProvider.Select();
                Verify.IsTrue(selectionItemProvider.IsSelected, "Item should have been selected");

                selectionItemProvider = GetProviderFromTVI(tvi0);
                Verify.IsFalse(selectionItemProvider.IsSelected, "Item should not be selected anymore");

                Verify.IsNotNull(selectionItemProvider.SelectionContainer);
            });

            static ISelectionItemProvider GetProviderFromTVI(TabViewItem item)
            {
                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item);
                var provider = peer.GetPattern(PatternInterface.SelectionItem)
                                as ISelectionItemProvider;
                Verify.IsNotNull(provider);
                return provider;
            }
        }

        [TestMethod]
        public void VerifyTabViewWithoutTabsDoesNotCrash()
        {
            RunOnUIThread.Execute(() =>
            {
                TabView tabView = new TabView();
                Content = tabView;

                // Creating a TabView without tabs should not crash the app.
                Content.UpdateLayout();

                var tabItemsSource = new ObservableCollection<string>() { "Tab 1", "Tab 2" };
                tabView.TabItemsSource = tabItemsSource;

                // Clearing the ItemsSource should not crash the app.
                Log.Comment("Clear the specified tab items source");
                tabItemsSource.Clear();
            });       
        }

        [TestMethod]
        public void VerifyTabGeometryWorksWithEuropeanLocale()
        {
            // This test verifies the fix for bug where TabViewItem geometry creation
            // would fail in European locales that use ',' as decimal separator.
            // The fix ensures locale-invariant formatting is used in the native C++ code.
            // Using SetThreadLocale (Win32 API) to set locale at OS level which affects native code.
            
            const uint LOCALE_GERMAN = 0x0407; // de-DE locale identifier
            
            RunOnUIThread.Execute(() =>
            {
                // Get and set thread locale on UI thread where geometry creation happens
                uint originalLocale = GetThreadLocale();
                
                try
                {
                    // Set thread locale to German which uses ',' as decimal separator
                    // This affects native C++ code unlike CultureInfo which only affects managed code
                    SetThreadLocale(LOCALE_GERMAN);
                    
                    Log.Comment("Creating TabView with TabViewItem in de-DE locale");
                    TabView tabView = new TabView();
                    
                    var tabViewItem = CreateTabViewItem("Test Tab", Symbol.Home);
                    tabView.TabItems.Add(tabViewItem);
                    
                    Content = tabView;
                    
                    // This should not crash even with European locale
                    // UpdateLayout triggers UpdateTabGeometry which formats float values
                    Log.Comment("Calling UpdateLayout to trigger geometry creation");
                    Content.UpdateLayout();
                    
                    Log.Comment("Verifying TabViewItem was created successfully");
                    Verify.IsNotNull(tabViewItem);
                    Verify.AreEqual(1, tabView.TabItems.Count);
                    
                    Log.Comment("Test passed - geometry creation succeeded in European locale");
                }
                finally
                {
                    // Restore original locale on UI thread
                    SetThreadLocale(originalLocale);
                }
            });
        }

        [TestMethod]
        public void TabViewItemBackgroundTest()
        {
            TabView tabView = null;
            TabViewItem tvi1 = null;
            TabViewItem tvi2 = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = new TabView();

                tvi1 = CreateTabViewItem("Tab1", Symbol.Home);
                tvi2 = CreateTabViewItem("Tab2", Symbol.Document);
                tabView.TabItems.Add(tvi1);
                tabView.TabItems.Add(tvi2);

                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var headerBackground = Application.Current.Resources["TabViewItemHeaderBackground"] as Brush;
                var tabContainer = tvi2.FindVisualChildByName("TabContainer") as Grid;

                // Verify that the TabViewItem we use for Background API testing is unselected.
                Verify.IsFalse(tvi2.IsSelected, "TabViewItem should have been unselected");

                Log.Comment("Verify that the default background brush is set by the [TabViewItemHeaderBackground] theme resource.");
                Verify.IsTrue(ReferenceEquals(tvi2.Background, headerBackground), "TabViewItem's default header background brush should have been [TabViewItemHeaderBackground]");
                Verify.IsTrue(ReferenceEquals(tabContainer.Background, headerBackground), "TabViewItem's [TabContainer] background brush should have been [TabViewItemHeaderBackground]");

                var testBrush = new SolidColorBrush(Colors.Blue);
                Verify.IsFalse(ReferenceEquals(testBrush, headerBackground), "Our test brush should have not been [TabViewItemHeaderBackground]");

                Log.Comment("Set the TabViewItem's background using the Background API.");
                tvi2.Background = testBrush;

                // Verify that the background brushes have been updated correctly.
                Verify.IsTrue(ReferenceEquals(tvi2.Background, testBrush), "TabViewItem's Background brush should have been [testBrush]");
                Verify.IsTrue(ReferenceEquals(tabContainer.Background, testBrush), "TabViewItem's [TabContainer] background brush should have been [testBrush]");
            });
        }
        
        [TestMethod]
        [TestProperty("Ignore", "True")] // Bug 39523845: [WinUI3]TabViewTests.TabViewItemHeaderTest fails in WinUI 3
        public void TabViewItemHeaderTest()
        {
            TabViewItem tvi0 = null;
            TabViewItem tvi1 = null;
            TabViewItem tvi2 = null;
            RunOnUIThread.Execute(() =>
            {
                var tabView = new TabView();

                tvi0 = CreateTabViewItem(null, "tab0Content");
                tvi1 = CreateTabViewItem("", "tab1Content");
                tvi2 = CreateTabViewItem("tab2", "tab2Content");

                tabView.TabItems.Add(tvi0);
                tabView.TabItems.Add(tvi1);
                tabView.TabItems.Add(tvi2);

                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Verify headers
                var headerContentPresenter1 = VisualTreeUtils.FindVisualChildByName(tvi0, "ContentPresenter") as ContentPresenter;
                var headerContentPresenter2 = VisualTreeUtils.FindVisualChildByName(tvi1, "ContentPresenter") as ContentPresenter;
                var headerContentPresenter3 = VisualTreeUtils.FindVisualChildByName(tvi2, "ContentPresenter") as ContentPresenter;

                Verify.AreEqual(null, headerContentPresenter1.Content, "tvi0's header should have been [null]");
                Verify.AreEqual("", headerContentPresenter2.Content, "tvi1's header should have been the empty string");
                Verify.AreEqual("tab2", headerContentPresenter3.Content, "tvi2's header should have been \"tab2\"");

                // Verify ToolTips
                var toolTip0 = ToolTipService.GetToolTip(tvi0) as ToolTip;
                var toolTip1 = ToolTipService.GetToolTip(tvi1) as ToolTip;
                var toolTip2 = ToolTipService.GetToolTip(tvi2) as ToolTip;

                bool testCondition = toolTip0.IsEnabled == false && toolTip0.Content == null;
                Verify.IsTrue(testCondition, "tvi0's ToolTip should have been disabled with [null] as content");

                testCondition = toolTip1.IsEnabled == false && toolTip1.Content == null;
                Verify.IsTrue(testCondition, "tvi1's ToolTip should have been disabled with [null] as content");

                testCondition = toolTip2.IsEnabled == true && toolTip2.Content is string s && s == "tab2";
                Verify.IsTrue(testCondition, "tvi2's ToolTip should have been enabled with \"tab2\" as content");
            });
        }
          
        [TestMethod]
        public void TabViewItemForegroundTest()
        {
            TabView tabView = null;
            TabViewItem tvi1 = null;
            TabViewItem tvi2 = null;
            RunOnUIThread.Execute(() =>
            {
                tabView = new TabView();

                tvi1 = CreateTabViewItem("Tab1", Symbol.Home);
                tvi2 = CreateTabViewItem("Tab2", Symbol.Document);

                tabView.TabItems.Add(tvi1);
                tabView.TabItems.Add(tvi2);

                Content = tabView;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var iconForeground = Application.Current.Resources["TabViewItemIconForeground"] as Brush;
                var headerForeground = Application.Current.Resources["TabViewItemHeaderForeground"] as Brush;

                var iconControl = tvi2.FindVisualChildByName("IconControl") as ContentControl;
                var headerPresenter = tvi2.FindVisualChildByName("ContentPresenter") as ContentPresenter;

                // Verify that the TabViewItem we use for Foreground API testing is unselected.
                Verify.IsFalse(tvi2.IsSelected, "TabViewItem should have been unselected");

                Log.Comment("Verify that theme resource brushes are used when no foreground was set using the Foreground API.");
                Verify.IsTrue(ReferenceEquals(iconControl.Foreground, iconForeground), "TabViewItem's icon foreground brush should have been [TabViewItemIconForeground]");
                Verify.IsTrue(ReferenceEquals(headerPresenter.Foreground, headerForeground), "TabViewItem's header foreground brush should have been [TabViewItemHeaderForeground]");

                var testBrush = new SolidColorBrush(Colors.Blue);
                Verify.IsFalse(ReferenceEquals(testBrush, iconForeground), "Our test brush should have not been [TabViewItemIconForeground]");
                Verify.IsFalse(ReferenceEquals(testBrush, headerForeground), "Our test brush should have not been [TabViewItemHeaderForeground]");

                Log.Comment("Set the TabViewItem's foreground (icon + header) using the Foreground API.");
                tvi2.Foreground = testBrush;

                Verify.IsTrue(ReferenceEquals(tvi2.Foreground, testBrush), "TabViewItem's Foreground brush should have been [testBrush]");

                // Verify that the icon and header foreground brushes have been updated correctly.
                Verify.IsTrue(ReferenceEquals(iconControl.Foreground, testBrush), "TabViewItem's icon foreground brush should have been [testBrush]");
                Verify.IsTrue(ReferenceEquals(headerPresenter.Foreground, testBrush), "TabViewItem's header foreground brush should have been [testBrush]");

                Log.Comment("Unset TabViewItem.Foreground to apply the theme resource brushes again.");
                tvi2.ClearValue(Control.ForegroundProperty);

                Verify.IsTrue(ReferenceEquals(iconControl.Foreground, iconForeground), "TabViewItem's icon foreground brush should have been [TabViewItemIconForeground]");
                Verify.IsTrue(ReferenceEquals(headerPresenter.Foreground, headerForeground), "TabViewItem's header foreground brush should have been [TabViewItemHeaderForeground]");
            });
        }

        private static void VerifyTabWidthVisualStates(TabView tabView, IList<object> items, bool isCompact)
        {
            var listView = VisualTreeUtils.FindVisualChildByName(tabView, "TabListView") as TabViewListView;

            foreach (var item in items)
            {
                var tabItem = item is TabViewItem
                    ? (TabViewItem)item
                    : listView.ContainerFromItem(item) as TabViewItem;

                var rootGrid = VisualTreeHelper.GetChild(tabItem, 0) as FrameworkElement;

                foreach (var group in VisualStateManager.GetVisualStateGroups(rootGrid))
                {
                    if (group.Name == "TabWidthModes")
                    {
                        if (tabItem.IsSelected || !isCompact)
                        {
                            Verify.AreEqual("StandardWidth", group.CurrentState.Name, "Verify that this tab item is rendering in standard width");
                        }
                        else
                        {
                            Verify.AreEqual("Compact", group.CurrentState.Name, "Verify that this tab item is rendering in compact width");
                        }
                    }
                }
            }
        }

        private static TabViewItem CreateTabViewItem(string name, Symbol icon, bool closable = true, bool enabled = true)
        {
            var tabViewItem = new TabViewItem();

            tabViewItem.Header = name;
            tabViewItem.IconSource = new Microsoft.UI.Xaml.Controls.SymbolIconSource() { Symbol = icon };
            tabViewItem.IsClosable = closable;
            tabViewItem.IsEnabled = enabled;

            return tabViewItem;
        }

        private static TabViewItem CreateTabViewItem(string name, object content, bool closable = true, bool enabled = true)
        {
            var tabViewItem = new TabViewItem();

            tabViewItem.Header = name;
            tabViewItem.Content = content;
            tabViewItem.IsClosable = closable;
            tabViewItem.IsEnabled = enabled;

            return tabViewItem;
        }

        private static TabViewItem CreateTabViewItem(string name, bool closable = true, bool enabled = true)
        {
            var tabViewItem = new TabViewItem();

            tabViewItem.Header = name;
            tabViewItem.IsClosable = closable;
            tabViewItem.IsEnabled = enabled;

            return tabViewItem;
        }
    }
}
