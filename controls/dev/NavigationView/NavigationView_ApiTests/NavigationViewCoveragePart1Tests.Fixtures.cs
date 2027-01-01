// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading.Tasks;
using Common;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    public partial class NavigationViewCoveragePart1Tests
    {
        private const string XamlNamespace = "http://schemas.microsoft.com/winfx/2006/xaml/presentation";

        private static NavigationView CreateNavigationView(NavigationViewPaneDisplayMode mode = NavigationViewPaneDisplayMode.Left)
        {
            return new NavigationView
            {
                PaneDisplayMode = mode,
                IsPaneOpen = true,
                IsSettingsVisible = false,
                IsBackButtonVisible = NavigationViewBackButtonVisible.Collapsed,
                Width = 850,
                Height = 450
            };
        }

        private void Show(NavigationView nav)
        {
            Content = nav;
            nav.UpdateLayout();
        }

        private static void RunFixtureAction(Action action)
        {
            Exception failure = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception exception)
                {
                    failure = exception;
                }
            });
            Verify.IsNull(failure, "NavigationView fixture action failed on the UI thread: " + failure);
        }

        private static bool WaitForChildSelectionScan()
        {
            var drained = new TaskCompletionSource<bool>();
            var dispatcher = IdleSynchronizer.DispatcherQueue;
            bool queued = dispatcher != null && dispatcher.TryEnqueue(
                global::Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () => drained.TrySetResult(true));
            Verify.IsTrue(queued, "Queue the check after the preselection scan.");
            if (!queued)
            {
                return false;
            }
            bool completed = drained.Task.Wait(TimeSpan.FromSeconds(5));
            Verify.IsTrue(completed, "The low-priority dispatcher work must finish.");
            if (completed)
            {
                IdleSynchronizer.Wait();
            }
            return completed;
        }

        private static NavigationViewItem Item(string title) => new NavigationViewItem { Content = title };

        private static AutomationPeer Peer(NavigationViewItem item)
        {
            var peer = FrameworkElementAutomationPeer.CreatePeerForElement(item);
            Verify.IsNotNull(peer, "NavigationViewItem must create an automation peer.");
            return peer;
        }

        private static ISelectionItemProvider SelectionProvider(AutomationPeer peer)
        {
            if (peer == null)
            {
                return null; // Peer() already reported the missing peer.
            }
            var provider = peer.GetPattern(PatternInterface.SelectionItem) as ISelectionItemProvider;
            Verify.IsNotNull(provider, "NavigationViewItem must provide the SelectionItem pattern.");
            return provider;
        }

        private sealed partial class SelectionContainerPeerProbe : FrameworkElementAutomationPeer
        {
            public SelectionContainerPeerProbe() : base(new Border()) { }

            public AutomationPeer Resolve(IRawElementProviderSimple provider) => PeerFromProvider(provider);
        }

        private static bool HasOpenPopupFor(FrameworkElement child, NavigationView nav)
        {
            var xamlRoot = nav.XamlRoot;
            Verify.IsNotNull(xamlRoot, "Popup checks require the navigation view to remain hosted.");
            if (xamlRoot == null)
            {
                return false;
            }
            return VisualTreeHelper.GetOpenPopupsForXamlRoot(xamlRoot)
                .Any(popup => popup.IsOpen && popup.Child is FrameworkElement root &&
                    (ReferenceEquals(root, child) || ReferenceEquals(root.FindVisualChildByName(child.Name), child)));
        }

        private static NavigationViewItem TopItem(string title) => new NavigationViewItem { Content = title, Width = 110 };

        private static ObservableCollection<NavigationViewItem> CreateTopItems()
        {
            return new ObservableCollection<NavigationViewItem>
            {
                TopItem("First"), TopItem("Second"), TopItem("Third"), TopItem("Fourth"), TopItem("Fifth"), TopItem("Last")
            };
        }

        private NavigationView CreateTopFixture(ObservableCollection<NavigationViewItem> source)
        {
            var nav = CreateNavigationView(NavigationViewPaneDisplayMode.Top);
            nav.Width = 1000;
            nav.MenuItemsSource = source;
            Show(nav);
            return nav;
        }

        private static bool TryGetTopPartition(NavigationView nav, out ItemsRepeater primary, out ItemsRepeater overflow,
            out Button button, out Flyout flyout)
        {
            primary = nav.FindVisualChildByName("TopNavMenuItemsHost") as ItemsRepeater;
            button = nav.FindVisualChildByName("TopNavOverflowButton") as Button;
            flyout = null;
            overflow = null;
            Verify.IsNotNull(primary, "The Top NavigationView template must expose its primary repeater.");
            Verify.IsNotNull(button, "The Top NavigationView template must expose its overflow button.");
            if (primary == null || button == null)
            {
                return false;
            }
            flyout = button.Flyout as Flyout;
            Verify.IsNotNull(flyout, "The overflow button must have an attached Flyout.");
            if (flyout == null)
            {
                return false;
            }
            var scrollHost = flyout.Content as ItemsRepeaterScrollHost;
            Verify.IsNotNull(scrollHost, "The overflow flyout must contain its repeater scroll host.");
            if (scrollHost == null)
            {
                return false;
            }
            var scrollViewer = scrollHost.ScrollViewer;
            Verify.IsNotNull(scrollViewer, "The overflow scroll host must contain a ScrollViewer.");
            if (scrollViewer == null)
            {
                return false;
            }
            overflow = scrollViewer.Content as ItemsRepeater;
            Verify.IsNotNull(overflow, "The flyout's menu repeater is part of the test fixture.");
            return overflow != null;
        }

        private static bool TryGetPartitionViews(ItemsRepeater primary, ItemsRepeater overflow,
            out ItemsSourceView primaryView, out ItemsSourceView overflowView)
        {
            primaryView = primary.ItemsSourceView;
            overflowView = overflow.ItemsSourceView;
            Verify.IsNotNull(primaryView, "The primary repeater must have its live source view.");
            Verify.IsNotNull(overflowView, "The overflow repeater must have its live source view.");
            return primaryView != null && overflowView != null;
        }

        private static IEnumerable<object> PartitionItems(ItemsSourceView view)
        {
            for (int i = 0; i < view.Count; i++)
            {
                yield return view.GetAt(i);
            }
        }

        private static void VerifyPartition(IList<NavigationViewItem> expected, ItemsSourceView primary, ItemsSourceView overflow)
        {
            var actual = PartitionItems(primary).Concat(PartitionItems(overflow)).ToArray();
            Verify.AreEqual(expected.Count, actual.Length, "The primary and overflow lists must partition the source.");
            for (int i = 0; i < Math.Min(expected.Count, actual.Length); i++)
            {
                Verify.AreSame(expected[i], actual[i], "A stable, unpromoted partition preserves source order at index " + i + ".");
            }
        }

        private static DataTemplate Template(string markup)
        {
            return (DataTemplate)XamlReader.Load("<DataTemplate xmlns='" + XamlNamespace +
                "' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>" + markup + "</DataTemplate>");
        }

        private sealed partial class MenuSelector : DataTemplateSelector
        {
            public DataTemplate ItemRoot { get; set; }
            public DataTemplate TextRoot { get; set; }
            public List<object> Requested { get; } = new List<object>();

            protected override DataTemplate SelectTemplateCore(object item)
            {
                Requested.Add(item);
                return item is int ? ItemRoot : TextRoot;
            }

            protected override DataTemplate SelectTemplateCore(object item, DependencyObject container) => SelectTemplateCore(item);
        }
    }
}
