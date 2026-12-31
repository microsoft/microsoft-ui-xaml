// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.Mocks;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Threading;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    [TestClass]
    public partial class LayoutTests : ApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "UniformGridLayout must not recycle the made bring-into-view anchor when measuring item zero for sizing.")]
        public void UniformGridLayoutPreservesFirstItemAnchorDuringSizing()
        {
            ItemsRepeater repeater = null;
            ScrollViewer scrollViewer = null;
            using (var viewChanged = new AutoResetEvent(false))
            {
                RunOnUIThread.Execute(() =>
                {
                    repeater = new ItemsRepeater()
                    {
                        ItemsSource = Enumerable.Range(0, 500).ToList(),
                        Layout = new UniformGridLayout() { MinItemWidth = 180, MinItemHeight = 84 },
                        ItemTemplate = GetDataTemplate("<Border Width='170' Height='68'/>")
                    };
                    scrollViewer = new ScrollViewer()
                    {
                        Width = 620,
                        Height = 450,
                        HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled,
                        Content = repeater
                    };
                    scrollViewer.ViewChanged += (sender, args) =>
                    {
                        if (!args.IsIntermediate)
                        {
                            viewChanged.Set();
                        }
                    };
                    Content = scrollViewer;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    viewChanged.Reset();
                    Verify.IsTrue(scrollViewer.ChangeView(null, 10000.0, null, disableAnimation: true));
                });

                Verify.IsTrue(viewChanged.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for the viewport to move away from item zero.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(repeater.TryGetElement(0), "Item zero must start outside the realized range.");
                    var anchor = repeater.GetOrCreateElement(0);
                    int anchorClearingCount = 0;
                    repeater.ElementClearing += (sender, args) =>
                    {
                        if (args.Element == anchor)
                        {
                            anchorClearingCount++;
                        }
                    };

                    // ForceCreate can return this made anchor to the sizing pass before the flow algorithm owns it.
                    Content.UpdateLayout();

                    Verify.AreEqual(0, anchorClearingCount, "Sizing must not recycle the made anchor.");
                    Verify.AreEqual(0, repeater.GetElementIndex(anchor));
                    Verify.AreSame(anchor, repeater.TryGetElement(0));
                    var bounds = LayoutInformation.GetLayoutSlot((FrameworkElement)anchor);
                    Verify.IsGreaterThan(bounds.Width, 0.0);
                    Verify.IsGreaterThan(bounds.Height, 0.0);
                    Verify.IsLessThan(Math.Abs(bounds.Y), 1.0, "The anchor must be arranged at the first row, not parked offscreen.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "UniformGridLayout must reuse a focused scroller-selected anchor when switching layouts without a made anchor.")]
        public void UniformGridLayoutReusesFocusedAnchorDuringLayoutSwitch()
        {
            ItemsRepeater repeater = null;
            ScrollView scrollView = null;
            Button anchor = null;
            int anchorRequestedCount = 0;
            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater()
                {
                    ItemsSource = Enumerable.Range(0, 100).ToList(),
                    Layout = new StackLayout(),
                    ItemTemplate = GetDataTemplate("<Button Width='170' Height='68' Content='{Binding}'/>")
                };
                scrollView = new ScrollView()
                {
                    Width = 620,
                    Height = 450,
                    VerticalAnchorRatio = 0.5,
                    Content = repeater
                };
                Content = scrollView;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                anchor = (Button)repeater.TryGetElement(0);
                Verify.IsNotNull(anchor);
                Verify.IsTrue(anchor.Focus(FocusState.Programmatic));
                scrollView.AnchorRequested += (sender, args) =>
                {
                    args.AnchorElement = anchor;
                    anchorRequestedCount++;
                };
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                anchorRequestedCount = 0;
                // Do not call GetOrCreateElement: the anchor must come only from the scroller.
                repeater.Layout = new UniformGridLayout() { MinItemWidth = 180, MinItemHeight = 84 };

                for (int pass = 0; pass < 2; pass++)
                {
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();

                    Verify.IsGreaterThan(anchorRequestedCount, 0, "The scroller must have supplied the recommended anchor.");
                    Verify.AreSame(anchor, FocusManager.GetFocusedElement(repeater.XamlRoot));
                    Verify.AreSame(anchor, repeater.TryGetElement(0));
                    int containersForFirstItem = 0;
                    for (int childIndex = 0; childIndex < VisualTreeHelper.GetChildrenCount(repeater); childIndex++)
                    {
                        var child = (UIElement)VisualTreeHelper.GetChild(repeater, childIndex);
                        if (repeater.GetElementIndex(child) == 0)
                        {
                            containersForFirstItem++;
                        }
                    }
                    Verify.AreEqual(1, containersForFirstItem, "Only one container may represent item zero.");
                    var bounds = LayoutInformation.GetLayoutSlot(anchor);
                    Verify.IsGreaterThan(bounds.Width, 0.0);
                    Verify.IsGreaterThan(bounds.Height, 0.0);
                    Verify.IsLessThan(Math.Abs(bounds.Y), 1.0, "The focused anchor must be arranged in the first row.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "UniformGridLayout must preserve a focused scroller-selected anchor when switching layouts before async GotFocus arrives, without leaking a focus pin.")]
        public void UniformGridLayoutReusesFocusedAnchorWhenLayoutSwitchesBeforeGotFocus()
        {
            ItemsRepeater repeater = null;
            ScrollView scrollView = null;
            Button outsideButton = null;
            Button anchor = null;
            int anchorRequestedCount = 0;

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater()
                {
                    ItemsSource = Enumerable.Range(0, 100).ToList(),
                    Layout = new StackLayout(),
                    ItemTemplate = GetDataTemplate("<Button Width='170' Height='68' Content='{Binding}'/>")
                };
                scrollView = new ScrollView()
                {
                    Width = 620,
                    Height = 450,
                    VerticalAnchorRatio = 0.5,
                    Content = repeater
                };
                outsideButton = new Button() { Content = "Outside" };
                var root = new StackPanel();
                root.Children.Add(outsideButton);
                root.Children.Add(scrollView);
                Content = root;
            });

            IdleSynchronizer.Wait();

            using (var anchorGotFocus = new AutoResetEvent(false))
            using (var outsideGotFocus = new AutoResetEvent(false))
            using (var scrollCompleted = new AutoResetEvent(false))
            {
                int scrollId = -1;
                RoutedEventHandler anchorGotFocusHandler = (sender, args) => anchorGotFocus.Set();
                RoutedEventHandler outsideGotFocusHandler = (sender, args) => outsideGotFocus.Set();
                TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) =>
                {
                    if (args.CorrelationId == scrollId)
                    {
                        scrollCompleted.Set();
                    }
                };

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        anchor = (Button)repeater.TryGetElement(0);
                        Verify.IsNotNull(anchor);
                        Verify.AreNotSame(anchor, FocusManager.GetFocusedElement(repeater.XamlRoot));
                        anchor.GotFocus += anchorGotFocusHandler;
                        Verify.IsTrue(anchor.Focus(FocusState.Programmatic));

                        TypedEventHandler<ScrollView, ScrollingAnchorRequestedEventArgs> anchorRequestedHandler = (sender, args) =>
                        {
                            args.AnchorElement = anchor;
                            anchorRequestedCount++;
                        };
                        scrollView.AnchorRequested += anchorRequestedHandler;

                        // Switch layout synchronously on the same UI tick before queued GotFocus is dispatched.
                        try
                        {
                            repeater.Layout = new UniformGridLayout() { MinItemWidth = 180, MinItemHeight = 84 };

                            repeater.InvalidateMeasure();
                            Content.UpdateLayout();
                        }
                        finally
                        {
                            scrollView.AnchorRequested -= anchorRequestedHandler;
                        }

                        Verify.IsGreaterThan(anchorRequestedCount, 0, "The scroller must have supplied the recommended anchor.");
                        Verify.AreSame(anchor, FocusManager.GetFocusedElement(repeater.XamlRoot));
                        Verify.AreSame(anchor, repeater.TryGetElement(0));
                        Verify.AreEqual(0, repeater.GetElementIndex(anchor));
                        int containersForFirstItem = 0;
                        for (int childIndex = 0; childIndex < VisualTreeHelper.GetChildrenCount(repeater); childIndex++)
                        {
                            var child = (UIElement)VisualTreeHelper.GetChild(repeater, childIndex);
                            if (repeater.GetElementIndex(child) == 0)
                            {
                                containersForFirstItem++;
                            }
                        }
                        Verify.AreEqual(1, containersForFirstItem, "Only one container may represent item zero.");
                        var bounds = LayoutInformation.GetLayoutSlot(anchor);
                        Verify.IsGreaterThan(bounds.Width, 0.0);
                        Verify.IsGreaterThan(bounds.Height, 0.0);
                        Verify.IsLessThan(Math.Abs(bounds.Y), 1.0, "The focused anchor must be arranged in the first row.");
                    });

                    // Wait explicitly for the queued async GotFocus on anchor before moving focus away,
                    // so a double-pin bug would keep item zero pinned when scrolling away below.
                    Verify.IsTrue(anchorGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for queued anchor GotFocus to flush.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        outsideButton.GotFocus += outsideGotFocusHandler;
                        Verify.IsTrue(outsideButton.Focus(FocusState.Programmatic));
                    });

                    Verify.IsTrue(outsideGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for focus to leave the repeater.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        scrollView.ScrollCompleted += scrollCompletedHandler;
                        scrollId = scrollView.ScrollTo(0, 2000, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled));
                    });

                    Verify.IsTrue(scrollCompleted.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for scroll away from item zero.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsNull(repeater.TryGetElement(0), "Unfocused item zero must be recycled after scrolling away (no leaked pin).");
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (anchor != null)
                        {
                            anchor.GotFocus -= anchorGotFocusHandler;
                        }
                        outsideButton.GotFocus -= outsideGotFocusHandler;
                        scrollView.ScrollCompleted -= scrollCompletedHandler;
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Switching Layout twice before measure on a keyed source must not drop focus tracking and leak the focused item's pin.")]
        public void KeyedLayoutSwitchTwiceBeforeMeasureDoesNotLeakFocusedPin()
        {
            ItemsRepeater repeater = null;
            ScrollView scrollView = null;
            Button outsideButton = null;
            Button anchor = null;

            RunOnUIThread.Execute(() =>
            {
                var data = new WinRTCollection(Enumerable.Range(0, 100).Select(i => $"Item {i}"));
                repeater = new ItemsRepeater()
                {
                    ItemsSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: true),
                    Layout = new StackLayout(),
                    ItemTemplate = GetDataTemplate("<Button Width='170' Height='68' Content='{Binding}'/>")
                };
                Verify.IsTrue(repeater.ItemsSourceView.HasKeyIndexMapping, "Test requires a keyed ItemsSourceView.");
                scrollView = new ScrollView()
                {
                    Width = 620,
                    Height = 450,
                    Content = repeater
                };
                outsideButton = new Button() { Content = "Outside" };
                var root = new StackPanel();
                root.Children.Add(outsideButton);
                root.Children.Add(scrollView);
                Content = root;
            });

            IdleSynchronizer.Wait();

            using (var anchorGotFocus = new AutoResetEvent(false))
            using (var outsideGotFocus = new AutoResetEvent(false))
            using (var scrollCompleted = new AutoResetEvent(false))
            {
                int scrollId = -1;
                RoutedEventHandler anchorGotFocusHandler = (sender, args) => anchorGotFocus.Set();
                RoutedEventHandler outsideGotFocusHandler = (sender, args) => outsideGotFocus.Set();
                TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) =>
                {
                    if (args.CorrelationId == scrollId)
                    {
                        scrollCompleted.Set();
                    }
                };

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        anchor = (Button)repeater.TryGetElement(0);
                        Verify.IsNotNull(anchor);
                        anchor.GotFocus += anchorGotFocusHandler;
                        Verify.IsTrue(anchor.Focus(FocusState.Programmatic));
                    });

                    Verify.IsTrue(anchorGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for initial anchor GotFocus.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        // Switch Layout twice before measure so item zero is already in UniqueIdResetPool
                        // when the second OnLayoutChanging runs.
                        repeater.Layout = new UniformGridLayout() { MinItemWidth = 180, MinItemHeight = 84 };
                        repeater.Layout = new StackLayout();
                        Content.UpdateLayout();

                        Verify.AreSame(anchor, repeater.TryGetElement(0), "Keyed item zero must be reused after double layout switch.");
                        Verify.AreSame(anchor, FocusManager.GetFocusedElement(repeater.XamlRoot));
                    });

                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        outsideButton.GotFocus += outsideGotFocusHandler;
                        Verify.IsTrue(outsideButton.Focus(FocusState.Programmatic));
                    });

                    Verify.IsTrue(outsideGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for focus to leave the repeater.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        scrollView.ScrollCompleted += scrollCompletedHandler;
                        scrollId = scrollView.ScrollTo(0, 2000, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled));
                    });

                    Verify.IsTrue(scrollCompleted.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for scroll away from item zero.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsNull(repeater.TryGetElement(0), "Unfocused keyed item zero must be recycled after scrolling away (no leaked pin).");
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (anchor != null)
                        {
                            anchor.GotFocus -= anchorGotFocusHandler;
                        }
                        outsideButton.GotFocus -= outsideGotFocusHandler;
                        scrollView.ScrollCompleted -= scrollCompletedHandler;
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Focusing an inner repeater item from its group header and switching the outer Layout in the same tick must keep the group pinned until inner GotFocus and balance pins when focus leaves.")]
        public void OuterLayoutSwitchBeforeInnerRepeaterGotFocusPreservesGroupAndBalancesPins()
        {
            ItemsRepeater outerRepeater = null;
            ScrollView scrollView = null;
            Button outsideButton = null;
            StackPanel group0 = null;
            Button headerButton = null;
            Button innerItem0 = null;

            RunOnUIThread.Execute(() =>
            {
                var groups = Enumerable.Range(0, 50)
                    .Select(g => Enumerable.Range(0, 2).Select(i => $"G{g}-I{i}").ToList())
                    .ToList();

                outerRepeater = new ItemsRepeater()
                {
                    ItemsSource = groups,
                    Layout = new StackLayout(),
                    ItemTemplate = GetDataTemplate(
                        "<StackPanel Height='120'>" +
                            "<Button Height='36' Content='Header'/>" +
                            "<ItemsRepeater ItemsSource='{Binding}'>" +
                                "<ItemsRepeater.ItemTemplate>" +
                                    "<DataTemplate>" +
                                        "<Button Height='36' Content='{Binding}'/>" +
                                    "</DataTemplate>" +
                                "</ItemsRepeater.ItemTemplate>" +
                            "</ItemsRepeater>" +
                        "</StackPanel>")
                };
                scrollView = new ScrollView()
                {
                    Width = 620,
                    Height = 450,
                    Content = outerRepeater
                };
                outsideButton = new Button() { Content = "Outside" };
                var root = new StackPanel();
                root.Children.Add(outsideButton);
                root.Children.Add(scrollView);
                Content = root;
            });

            IdleSynchronizer.Wait();

            using (var headerGotFocus = new AutoResetEvent(false))
            using (var innerGotFocus = new AutoResetEvent(false))
            using (var outsideGotFocus = new AutoResetEvent(false))
            using (var scrollCompleted = new AutoResetEvent(false))
            {
                int scrollId = -1;
                RoutedEventHandler headerGotFocusHandler = (sender, args) => headerGotFocus.Set();
                RoutedEventHandler innerGotFocusHandler = (sender, args) => innerGotFocus.Set();
                RoutedEventHandler outsideGotFocusHandler = (sender, args) => outsideGotFocus.Set();
                TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) =>
                {
                    if (args.CorrelationId == scrollId)
                    {
                        scrollCompleted.Set();
                    }
                };

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        group0 = (StackPanel)outerRepeater.TryGetElement(0);
                        Verify.IsNotNull(group0);
                        headerButton = (Button)group0.Children[0];
                        var innerRepeater = (ItemsRepeater)group0.Children[1];
                        innerItem0 = (Button)innerRepeater.TryGetElement(0);
                        Verify.IsNotNull(headerButton);
                        Verify.IsNotNull(innerItem0);

                        headerButton.GotFocus += headerGotFocusHandler;
                        Verify.IsTrue(headerButton.Focus(FocusState.Programmatic));
                    });

                    Verify.IsTrue(headerGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for group header GotFocus.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        bool group0Cleared = false;
                        TypedEventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs> clearingHandler = (sender, args) =>
                        {
                            if (object.ReferenceEquals(args.Element, group0))
                            {
                                group0Cleared = true;
                            }
                        };
                        outerRepeater.ElementClearing += clearingHandler;

                        try
                        {
                            innerItem0.GotFocus += innerGotFocusHandler;
                            Verify.IsTrue(innerItem0.Focus(FocusState.Programmatic));

                            // Switch the outer layout on the same tick before queued LostFocus/inner GotFocus runs.
                            outerRepeater.Layout = new UniformGridLayout() { MinItemWidth = 300, MinItemHeight = 120 };
                            outerRepeater.InvalidateMeasure();
                            Content.UpdateLayout();
                        }
                        finally
                        {
                            outerRepeater.ElementClearing -= clearingHandler;
                        }

                        Verify.IsFalse(group0Cleared, "Outer group container must not be cleared/recycled before inner GotFocus.");
                        Verify.AreSame(group0, outerRepeater.TryGetElement(0), "Outer group container must stay pinned and not be recycled before inner GotFocus.");
                        Verify.AreSame(innerItem0, FocusManager.GetFocusedElement(outerRepeater.XamlRoot));
                    });

                    Verify.IsTrue(innerGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for inner item GotFocus.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreSame(group0, outerRepeater.TryGetElement(0));
                        outsideButton.GotFocus += outsideGotFocusHandler;
                        Verify.IsTrue(outsideButton.Focus(FocusState.Programmatic));
                    });

                    Verify.IsTrue(outsideGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for focus to leave the outer repeater.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        scrollView.ScrollCompleted += scrollCompletedHandler;
                        scrollId = scrollView.ScrollTo(0, 2500, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled));
                    });

                    Verify.IsTrue(scrollCompleted.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for scroll away from group zero.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsNull(outerRepeater.TryGetElement(0), "Unfocused group zero must be recycled after scrolling away (no leaked pin).");
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (headerButton != null)
                        {
                            headerButton.GotFocus -= headerGotFocusHandler;
                        }
                        if (innerItem0 != null)
                        {
                            innerItem0.GotFocus -= innerGotFocusHandler;
                        }
                        outsideButton.GotFocus -= outsideGotFocusHandler;
                        scrollView.ScrollCompleted -= scrollCompletedHandler;
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Switching Layout on the same tick focus moves between items must retain the old item's pin until LostFocus commits a two-way TextBox binding while preserving the newly focused item and balancing all pins.")]
        public void LayoutSwitchBeforeLostFocusCommitsTextBoxTwoWayBindingAndPreservesNewAnchor()
        {
            ItemsRepeater repeater = null;
            ScrollView scrollView = null;
            Button outsideButton = null;
            TextBox textBox0 = null;
            TextBox textBox1 = null;
            List<RepeaterEditableTextItem> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = Enumerable.Range(0, 100)
                    .Select(i => new RepeaterEditableTextItem { Text = $"Item {i}" })
                    .ToList();

                repeater = new ItemsRepeater()
                {
                    ItemsSource = items,
                    Layout = new StackLayout(),
                    ItemTemplate = GetDataTemplate("<TextBox Width='170' Height='68' Text='{Binding Text, Mode=TwoWay}'/>")
                };
                scrollView = new ScrollView()
                {
                    Width = 620,
                    Height = 450,
                    Content = repeater
                };
                outsideButton = new Button() { Content = "Outside" };
                var root = new StackPanel();
                root.Children.Add(outsideButton);
                root.Children.Add(scrollView);
                Content = root;
            });

            IdleSynchronizer.Wait();

            using (var item0GotFocus = new AutoResetEvent(false))
            using (var item1GotFocus = new AutoResetEvent(false))
            using (var outsideGotFocus = new AutoResetEvent(false))
            using (var scrollCompleted = new AutoResetEvent(false))
            {
                int scrollId = -1;
                RoutedEventHandler item0GotFocusHandler = (sender, args) => item0GotFocus.Set();
                RoutedEventHandler item1GotFocusHandler = (sender, args) => item1GotFocus.Set();
                RoutedEventHandler outsideGotFocusHandler = (sender, args) => outsideGotFocus.Set();
                TypedEventHandler<ScrollView, ScrollingScrollCompletedEventArgs> scrollCompletedHandler = (sender, args) =>
                {
                    if (args.CorrelationId == scrollId)
                    {
                        scrollCompleted.Set();
                    }
                };

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        textBox0 = (TextBox)repeater.TryGetElement(0);
                        textBox1 = (TextBox)repeater.TryGetElement(1);
                        Verify.IsNotNull(textBox0);
                        Verify.IsNotNull(textBox1);

                        textBox0.GotFocus += item0GotFocusHandler;
                        Verify.IsTrue(textBox0.Focus(FocusState.Programmatic));
                    });

                    Verify.IsTrue(item0GotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for item zero TextBox GotFocus.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        textBox0.Text = "EditedValue";
                        Verify.AreEqual("Item 0", items[0].Text, "Two-way TextBox.Text binding should not commit before LostFocus.");

                        bool item0Cleared = false;
                        bool item1Cleared = false;
                        TypedEventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs> clearingHandler = (sender, args) =>
                        {
                            if (object.ReferenceEquals(args.Element, textBox0))
                            {
                                item0Cleared = true;
                            }
                            else if (object.ReferenceEquals(args.Element, textBox1))
                            {
                                item1Cleared = true;
                            }
                        };
                        repeater.ElementClearing += clearingHandler;

                        try
                        {
                            textBox1.GotFocus += item1GotFocusHandler;
                            Verify.IsTrue(textBox1.Focus(FocusState.Programmatic));

                            // Switch Layout on the same tick before queued LostFocus(item 0) and GotFocus(item 1) run.
                            // OnLayoutChanged clears all realized elements before measuring the new layout, so item 0
                            // would be recycled (clearing its DataContext) if its pin were dropped before LostFocus.
                            repeater.Layout = new UniformGridLayout() { MinItemWidth = 180, MinItemHeight = 84 };
                            repeater.InvalidateMeasure();
                            Content.UpdateLayout();
                        }
                        finally
                        {
                            repeater.ElementClearing -= clearingHandler;
                        }

                        Verify.IsFalse(item0Cleared, "Previous focused item zero must stay pinned through layout switch until LostFocus runs.");
                        Verify.IsFalse(item1Cleared, "Newly focused item one must stay pinned through layout switch.");
                        Verify.AreSame(textBox1, repeater.TryGetElement(1), "Newly focused item one must stay pinned as the anchor.");
                        Verify.AreSame(textBox1, FocusManager.GetFocusedElement(repeater.XamlRoot));
                    });

                    Verify.IsTrue(item1GotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for item one TextBox GotFocus.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual("EditedValue", items[0].Text, "Item zero's DataContext must remain intact until LostFocus commits the two-way binding.");

                        outsideButton.GotFocus += outsideGotFocusHandler;
                        Verify.IsTrue(outsideButton.Focus(FocusState.Programmatic));
                    });

                    Verify.IsTrue(outsideGotFocus.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for focus to leave the repeater.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        scrollView.ScrollCompleted += scrollCompletedHandler;
                        scrollId = scrollView.ScrollTo(0, 2000, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled));
                    });

                    Verify.IsTrue(scrollCompleted.WaitOne(TimeSpan.FromSeconds(5)), "Waiting for scroll away from items zero and one.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsNull(repeater.TryGetElement(0), "Unfocused item zero must be recycled after scrolling away (no leaked pin).");
                        Verify.IsNull(repeater.TryGetElement(1), "Unfocused item one must be recycled after scrolling away (no leaked pin).");
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (textBox0 != null)
                        {
                            textBox0.GotFocus -= item0GotFocusHandler;
                        }
                        if (textBox1 != null)
                        {
                            textBox1.GotFocus -= item1GotFocusHandler;
                        }
                        outsideButton.GotFocus -= outsideGotFocusHandler;
                        scrollView.ScrollCompleted -= scrollCompletedHandler;
                    });
                }
            }
        }

        [TestMethod]
        public void ValidateMappingAndAutoRecycling()
        {
            ItemsRepeater repeater = null;
            ScrollViewer scrollViewer = null;
            RunOnUIThread.Execute(() =>
            {
                var layout = new MockVirtualizingLayout()
                {
                    MeasureLayoutFunc = (availableSize, context) =>
                    {
                        var element0 = context.GetOrCreateElementAt(index: 0);
                        // lookup - repeater will give back the same element and note that this element will not
                        // be pinned - i.e it will be auto recycled after a measure pass where GetElementAt(0) is not called.
                        var element0lookup = context.GetOrCreateElementAt(index: 0, options: ElementRealizationOptions.None);

                        var element1 = context.GetOrCreateElementAt(index: 1, options: ElementRealizationOptions.ForceCreate | ElementRealizationOptions.SuppressAutoRecycle);
                        // forcing a new element for index 1 that will be pinned (not auto recycled). This will be 
                        // a completely new element. Repeater does not do the mapping/lookup when forceCreate is true.
                        var element1Clone = context.GetOrCreateElementAt(index: 1, options: ElementRealizationOptions.ForceCreate | ElementRealizationOptions.SuppressAutoRecycle);

                        Verify.AreSame(element0, element0lookup);
                        Verify.AreNotSame(element1, element1Clone);

                        element0.Measure(availableSize);
                        element1.Measure(availableSize);
                        element1Clone.Measure(availableSize);
                        return new Size(100, 100);
                    },
                };

                Content = CreateAndInitializeRepeater(
                    itemsSource: Enumerable.Range(0, 5),
                    layout: layout,
                    elementFactory: GetDataTemplate("<Button>Hello</Button>"),
                    repeater: ref repeater,
                    scrollViewer: ref scrollViewer);

                Content.UpdateLayout();

                Verify.IsNotNull(repeater.TryGetElement(0));
                Verify.IsNotNull(repeater.TryGetElement(1));

                layout.MeasureLayoutFunc = null;

                repeater.InvalidateMeasure();
                Content.UpdateLayout();

                Verify.IsNull(repeater.TryGetElement(0)); // not pinned, should be auto recycled.
                Verify.IsNotNull(repeater.TryGetElement(1)); // pinned, should stay alive
            });
        }

        [TestMethod]
        public void ValidateNonVirtualLayoutWithItemsRepeater()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater();
                repeater.Layout = new NonVirtualStackLayout();
                repeater.ItemsSource = Enumerable.Range(0, 10);
                repeater.ItemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                         <Button Content='{Binding}' Height='100' />
                    </DataTemplate>");

                Content = repeater;
                Content.UpdateLayout();

                double expectedYOffset = 0;
                for (int i = 0; i < repeater.ItemsSourceView.Count; i++)
                {
                    var child = repeater.TryGetElement(i) as Button;
                    Verify.IsNotNull(child);
                    var layoutBounds = LayoutInformation.GetLayoutSlot(child);
                    Verify.AreEqual(expectedYOffset, layoutBounds.Y);
                    Verify.AreEqual(i, child.Content);
                    expectedYOffset += 100;
                }
            });
        }

        [TestMethod]
        public void ValidateNonVirtualLayoutReplacesItems()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (bool useUIElements in new[] { false, true })
                {
                    foreach (int count in new[] { 1, 10 })
                    {
                        var items = new ObservableCollection<object>();
                        for (int i = 0; i < count; i++)
                        {
                            items.Add(useUIElements ? (object)new TextBlock { Text = i.ToString() } : i);
                        }

                        var repeater = new ItemsRepeater
                        {
                            Layout = new NonVirtualStackLayout(),
                            ItemsSource = items
                        };
                        Content = repeater;
                        Content.UpdateLayout();

                        foreach (int index in new[] { 0, count / 2, count - 1 }.Distinct())
                        {
                            var previousElements = Enumerable.Range(0, count).Select(repeater.TryGetElement).ToList();
                            int clearedCount = 0;
                            int preparedCount = 0;
                            TypedEventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs> clearing =
                                (sender, args) => clearedCount++;
                            TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> prepared =
                                (sender, args) => preparedCount++;
                            repeater.ElementClearing += clearing;
                            repeater.ElementPrepared += prepared;

                            items[index] = useUIElements
                                ? (object)new TextBlock { Text = "1000" }
                                : 1000;
                            Content.UpdateLayout();

                            Verify.AreEqual(1, clearedCount);
                            Verify.AreEqual(1, preparedCount);
                            for (int i = 0; i < count; i++)
                            {
                                var child = repeater.TryGetElement(i) as TextBlock;
                                Verify.IsNotNull(child);
                                Verify.AreEqual(i, repeater.GetElementIndex(child));
                                if (i == index)
                                {
                                    Verify.AreEqual("1000", child.Text);
                                    if (useUIElements)
                                    {
                                        Verify.AreSame(items[i], child);
                                        Verify.AreEqual(-1, repeater.GetElementIndex(previousElements[i]));
                                    }
                                }
                                else
                                {
                                    Verify.AreSame(previousElements[i], child);
                                }
                            }

                            repeater.ElementClearing -= clearing;
                            repeater.ElementPrepared -= prepared;
                        }

                        Content = null;
                    }
                }
            });
        }

        [TestMethod]
        public void ValidateNonVirtualLayoutReplacesItemRanges()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (int index in new[] { 0, 4, 9 })
                {
                    var items = new CustomItemsSource(Enumerable.Range(0, 10).ToList());
                    var repeater = new ItemsRepeater
                    {
                        Layout = new NonVirtualStackLayout(),
                        ItemsSource = items,
                        ItemTemplate = (DataTemplate)XamlReader.Load(
                            @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                                <TextBlock Text='{Binding}' Height='20'/>
                            </DataTemplate>")
                    };
                    Content = repeater;
                    Content.UpdateLayout();

                    foreach (int newCount in new[] { 3, 1 })
                    {
                        int oldCount = newCount == 3 ? 1 : 3;
                        var followingElement = index + oldCount < items.Inner.Count
                            ? repeater.TryGetElement(index + oldCount)
                            : null;
                        items.Replace(index, oldCount, newCount, reset: false);
                        Content.UpdateLayout();

                        Verify.AreEqual(newCount == 3 ? 12 : 10, items.Inner.Count);
                        for (int i = 0; i < items.Inner.Count; i++)
                        {
                            var child = repeater.TryGetElement(i) as TextBlock;
                            Verify.IsNotNull(child);
                            Verify.AreEqual(items.Inner[i].ToString(), child.Text);
                            Verify.AreEqual(i, repeater.GetElementIndex(child));
                        }
                        if (followingElement != null)
                        {
                            Verify.AreSame(followingElement, repeater.TryGetElement(index + newCount));
                        }
                    }

                    Content = null;
                }
            });
        }

        // Scenario: a non-virtualizing layout with an ItemTemplate over 10 strings; replace item 0, 5 and 9, each twice.
        // Expected: each Replace raises one ElementClearing for the old element and one ElementPrepared for the new
        //     item's index; the replaced index shows the new item and every other index keeps its element.
        // A failure means: the non-virtualizing layout kept showing the old element for a replaced item.
        [TestMethod]
        [TestProperty("Description", "Verifies that replacing templated items under a non-virtualizing layout recycles the old element and prepares a new one.")]
        public void ValidateNonVirtualLayoutReplacesTemplatedItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<string>(Enumerable.Range(0, 10).Select(i => "Item #" + i));
                var repeater = new ItemsRepeater
                {
                    Layout = new NonVirtualStackLayout(),
                    ItemsSource = items,
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Height='20'/>
                        </DataTemplate>")
                };
                Content = repeater;
                Content.UpdateLayout();

                foreach (int index in new[] { 0, 5, 9 })
                {
                    for (int round = 0; round < 2; round++)
                    {
                        var previousElements = Enumerable.Range(0, items.Count).Select(repeater.TryGetElement).ToList();
                        var cleared = new List<UIElement>();
                        var preparedIndices = new List<int>();
                        TypedEventHandler<ItemsRepeater, ItemsRepeaterElementClearingEventArgs> clearing =
                            (sender, args) => cleared.Add(args.Element);
                        TypedEventHandler<ItemsRepeater, ItemsRepeaterElementPreparedEventArgs> prepared =
                            (sender, args) => preparedIndices.Add(args.Index);
                        repeater.ElementClearing += clearing;
                        repeater.ElementPrepared += prepared;

                        items[index] = $"Replaced {index} round {round}";
                        Content.UpdateLayout();

                        string context = $"index {index}, round {round}";
                        Verify.AreEqual(1, cleared.Count, context + ": ElementClearing count");
                        Verify.AreSame(previousElements[index], cleared[0], context + ": the old element is cleared");
                        Verify.AreEqual(1, preparedIndices.Count, context + ": ElementPrepared count");
                        Verify.AreEqual(index, preparedIndices[0], context + ": prepared index");
                        for (int i = 0; i < items.Count; i++)
                        {
                            var child = repeater.TryGetElement(i) as TextBlock;
                            Verify.IsNotNull(child, $"{context}: element {i}");
                            Verify.AreEqual(items[i], child.Text, $"{context}: text of element {i}");
                            Verify.AreEqual(i, repeater.GetElementIndex(child), $"{context}: index of element {i}");
                            if (i != index)
                            {
                                Verify.AreSame(previousElements[i], child, $"{context}: element {i} is kept");
                            }
                        }

                        repeater.ElementClearing -= clearing;
                        repeater.ElementPrepared -= prepared;
                    }
                }

                Content = null;
            });
        }

        // Scenario: a UIElement items source without an ItemTemplate under a non-virtualizing layout; items 2..4 are
        //     replaced by three new elements in one notification, then items 1..3 by one new element. The notifications
        //     carry placeholder items only, like IObservableVector sources.
        // Expected: every replaced element is removed from the repeater (none is skipped), the new elements are its
        //     children at the right indices, and the following elements keep their elements.
        // A failure means: a replaced UIElement stayed in the repeater, or removing one replaced element made the
        //     repeater skip the next one.
        [TestMethod]
        [TestProperty("Description", "Verifies that range replaces of UIElement items without a template under a non-virtualizing layout remove every replaced element.")]
        public void ValidateNonVirtualLayoutReplacesUIElementRanges()
        {
            RunOnUIThread.Execute(() =>
            {
                var source = new UIElementRangeSource(Enumerable.Range(0, 6).Select(i => (UIElement)new TextBlock { Text = "e" + i, Height = 20 }));
                var repeater = new ItemsRepeater
                {
                    Layout = new NonVirtualStackLayout(),
                    ItemsSource = source
                };
                Content = repeater;
                Content.UpdateLayout();

                foreach (var (index, oldCount, newCount) in new[] { (2, 3, 3), (1, 3, 1) })
                {
                    string context = $"Replace({index}, {oldCount}, {newCount})";
                    var oldElements = source.Inner.Skip(index).Take(oldCount).ToList();
                    var newElements = Enumerable.Range(0, newCount).Select(i => (UIElement)new TextBlock { Text = $"n{index}.{i}", Height = 20 }).ToList();
                    source.Replace(index, oldCount, newElements);
                    Content.UpdateLayout();

                    foreach (var oldElement in oldElements)
                    {
                        Verify.IsNull(VisualTreeHelper.GetParent(oldElement), $"{context}: {((TextBlock)oldElement).Text} is removed from the repeater.");
                    }
                    Verify.AreEqual(source.Inner.Count, VisualTreeHelper.GetChildrenCount(repeater), $"{context}: child count");
                    for (int i = 0; i < source.Inner.Count; i++)
                    {
                        Verify.AreSame(source.Inner[i], repeater.TryGetElement(i), $"{context}: element {i}");
                        Verify.AreEqual(i, repeater.GetElementIndex(source.Inner[i]), $"{context}: index of element {i}");
                    }
                }

                Content = null;
            });
        }

        // Scenario: a non-virtualizing layout; before layout runs, replace item 0 and then insert an item at 0; after
        //     layout, replace item 3 and then remove item 3 before layout runs.
        // Expected: after each layout every index shows its item with one element per index, and the element of the
        //     replaced-then-removed item is cleared exactly once.
        // A failure means: a Replace followed by another change before layout left a stale element or cleared an
        //     element twice.
        [TestMethod]
        [TestProperty("Description", "Verifies Replace followed by Insert or Remove before layout under a non-virtualizing layout.")]
        public void ValidateNonVirtualLayoutReplaceFollowedByChangeBeforeLayout()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<string>(Enumerable.Range(0, 10).Select(i => "Item #" + i));
                var repeater = new ItemsRepeater
                {
                    Layout = new NonVirtualStackLayout(),
                    ItemsSource = items,
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Width='60' Height='10'/>
                        </DataTemplate>")
                };
                Content = repeater;
                Content.UpdateLayout();

                items[0] = "Replaced 0";
                items.Insert(0, "Inserted");
                Content.UpdateLayout();
                ViewManagerTests.VerifyElementMapping(repeater, items, "after Replace(0) + Insert(0)");

                var element3 = repeater.TryGetElement(3);
                int element3Clearings = 0;
                repeater.ElementClearing += (sender, args) =>
                {
                    if (args.Element == element3)
                    {
                        element3Clearings++;
                    }
                };
                items[3] = "Replaced 3";
                items.RemoveAt(3);
                Content.UpdateLayout();
                ViewManagerTests.VerifyElementMapping(repeater, items, "after Replace(3) + RemoveAt(3)");
                Verify.AreEqual(1, element3Clearings, "The element of item 3 is cleared once.");

                Content = null;
            });
        }

        // Scenario: a non-virtualizing layout over 5 items; an item is added and GetOrCreateElement realizes it as an
        //     anchor before layout; the item is then replaced before layout.
        // Expected: after layout the element at index 5 shows the new item.
        // A failure means: the anchor element realized for the old item was used for the new item.
        [TestMethod]
        [TestProperty("Description", "Verifies that replacing an item whose element was realized by GetOrCreateElement shows the new item under a non-virtualizing layout.")]
        public void ValidateNonVirtualLayoutReplaceOfAnchorElement()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<string>(Enumerable.Range(0, 5).Select(i => "Item #" + i));
                var repeater = new ItemsRepeater
                {
                    Layout = new NonVirtualStackLayout(),
                    ItemsSource = items,
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Width='60' Height='10'/>
                        </DataTemplate>")
                };
                Content = repeater;
                Content.UpdateLayout();

                items.Add("Item #5");
                var anchor = (TextBlock)repeater.GetOrCreateElement(5);
                Verify.AreEqual("Item #5", anchor.Text);

                items[5] = "Replaced 5";
                Content.UpdateLayout();
                ViewManagerTests.VerifyElementMapping(repeater, items, "after replacing the anchor's item");

                Content = null;
            });
        }

        // A UIElement items source that raises Replace notifications with placeholder (null) items for a range.
        private class UIElementRangeSource : CustomItemsSourceView
        {
            public UIElementRangeSource(IEnumerable<UIElement> items)
            {
                Inner = items.ToList();
            }

            public List<UIElement> Inner { get; }

            public void Replace(int index, int oldCount, IList<UIElement> newItems)
            {
                Inner.RemoveRange(index, oldCount);
                Inner.InsertRange(index, newItems);
                OnItemsSourceChanged(CollectionChangeEventArgsConverters.CreateNotifyArgs(
                    global::System.Collections.Specialized.NotifyCollectionChangedAction.Replace,
                    oldStartingIndex: index,
                    oldItemsCount: oldCount,
                    newStartingIndex: index,
                    newItemsCount: newItems.Count));
            }

            protected override int GetSizeCore()
            {
                return Inner.Count;
            }

            protected override object GetAtCore(int index)
            {
                return Inner[index];
            }
        }

        [TestMethod]
        public void VerifyItemsRepeaterNullLayoutIsTreatedAsStackLayout()
        {
            // ItemsRepeater.Layout defaults to 'null'.
            // The null Layout is internally treated as a StackLayout.
            // Verify that it behaves correctly and that if we switch Layout away from null and back again it 
            // continues to work correctly.
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater();
                repeater.ItemsSource = Enumerable.Range(0, 10);
                repeater.ItemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                         <Button Content='{Binding}' Height='10' Width='100' />
                    </DataTemplate>");

                Action validateStackLayout = () =>
                {
                    double expectedYOffset = 0;
                    for (int i = 0; i < repeater.ItemsSourceView.Count; i++)
                    {
                        var child = repeater.TryGetElement(i) as Button;
                        Verify.IsNotNull(child);
                        var layoutBounds = LayoutInformation.GetLayoutSlot(child);
                        Verify.AreEqual(expectedYOffset, layoutBounds.Y);
                        Verify.AreEqual(i, child.Content);
                        expectedYOffset += 10;
                    }
                };

                Action validateGridLayout = () =>
                {
                    int totalColumns = 5;
                    int currentCol = 0;
                    int currentRow = 0;
                    for (int i = 0; i < repeater.ItemsSourceView.Count; i++)
                    {
                        double expectedYOffset = currentRow * 10;
                        double expectedXOffset = currentCol * 100;
                        var child = repeater.TryGetElement(i) as Button;
                        Verify.IsNotNull(child);
                        var layoutBounds = LayoutInformation.GetLayoutSlot(child);
                        Verify.AreEqual(expectedYOffset, layoutBounds.Y);
                        Verify.AreEqual(expectedXOffset, layoutBounds.X);
                        Verify.AreEqual(i, child.Content);
                        currentCol++;
                        if(currentCol == totalColumns)
                        {
                            currentCol = 0;
                            currentRow++;
                        }
                    }
                };

                Grid grid = new Grid 
                {
                    Width = 500,
                    Height = 500,
                };
                grid.Children.Add(repeater);
                Content = grid;

                Log.Comment("Validate repeater with default 'null' Layout");
                Verify.IsNull(repeater.Layout);
                Content.UpdateLayout();
                validateStackLayout();

                Log.Comment("Switch Layout to UniformGridLayout ");
                var uniformGridLayout = new UniformGridLayout 
                {
                    MaximumRowsOrColumns = 5,
                    MinItemHeight = 10,
                    MinItemWidth = 100,
                };
                repeater.Layout = uniformGridLayout;
                Content.UpdateLayout();
                validateGridLayout();

                Log.Comment("Switch Layout back to 'null' Layout");
                repeater.Layout = null;
                Content.UpdateLayout();
                validateStackLayout();
            });
        }

        [TestMethod]
        public void ValidateNonVirtualLayoutDoesNotGetMeasuredForViewportChanges()
        {
            RunOnUIThread.Execute(() =>
            {
                int measureCount = 0;
                int arrangeCount = 0;
                var repeater = new ItemsRepeater();

                // with a non virtualizing layout, repeater will just
                // run layout once. 
                repeater.Layout = new MockNonVirtualizingLayout() 
                {
                    MeasureLayoutFunc = (size, context) =>
                    {
                        measureCount++;
                        return new Size(100, 800);
                    },
                    ArrangeLayoutFunc = (size, context) =>
                    {
                        arrangeCount++;
                        return new Size(100, 800);
                    }
                };

                repeater.ItemsSource = Enumerable.Range(0, 10);
                repeater.ItemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                         <Button Content='{Binding}' Height='100' />
                    </DataTemplate>");

                Content = new ScrollViewer() 
                {
                    Content = repeater
                };
                Content.UpdateLayout();

                Verify.AreEqual(1, measureCount);
                Verify.AreEqual(1, arrangeCount);

                measureCount = 0;
                arrangeCount = 0;

                // Once we switch to a virtualizing layout we should 
                // get at least two passes to update the viewport.
                repeater.Layout = new MockVirtualizingLayout() {
                    MeasureLayoutFunc = (size, context) =>
                    {
                        measureCount++;
                        return new Size(100, 800);
                    },
                    ArrangeLayoutFunc = (size, context) =>
                    {
                        arrangeCount++;
                        return new Size(100, 800);
                    }
                };

                Content.UpdateLayout();

                Verify.IsGreaterThan(measureCount, 1);
                Verify.IsGreaterThan(arrangeCount, 1);
            });
        }

        [TestMethod]
        public void ValidateStackLayoutDisabledVirtualizationWithItemsRepeater()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater();
                var stackLayout = new StackLayout();
                stackLayout.IsVirtualizationEnabled = false;
                repeater.Layout = stackLayout;
                repeater.ItemsSource = Enumerable.Range(0, 10);
                repeater.ItemTemplate = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate  xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                         <Button Content='{Binding}' Height='100' />
                    </DataTemplate>");

                var scrollViewer = new ScrollViewer() {
                    Content = repeater
                };
                scrollViewer.Height = 100;
                Content = scrollViewer;
                Content.UpdateLayout();

                for (int i = 0; i < repeater.ItemsSourceView.Count; i++)
                {
                    var child = repeater.TryGetElement(i) as Button;
                    Verify.IsNotNull(child);
                }
            });
        }

        // Scenario: use a StackLayout whose items keep changing size so layout does not settle for many passes.
        // Expected: the repeater stops re-measuring after its fixed iteration limit and keeps the last extent (within
        //           1px).
        // A failure means: an unsettled StackLayout could hit a layout cycle and crash the app.
        [TestMethod]
        [TestProperty("Description", "Verifies that ItemsRepeater short-circuits an unsettled StackLayout measure loop after 60 consecutive measures, returning the last layout extent instead of re-measuring the layout.")]
        public void VerifyStackLayoutCycleShortcut()
        {
            // Must match ItemsRepeater::s_maxStackLayoutIterations.
            const int maxStackLayoutIterations = 60;
            const int arrangeInvalidationLimit = maxStackLayoutIterations + 10;

            RunOnUIThread.Execute(() =>
            {
                int measureCount = 0;
                int arrangeCount = 0;
                var repeater = new ItemsRepeater();
                var mockStackLayout = new MockStackLayout();

                mockStackLayout.MeasureLayoutFunc = (size, context) =>
                {
                    // Simulating variable sized children that cause
                    // the ItemsRepeater's layout to not settle.
                    // This would normally cause a layout cycle but the use
                    // of ItemsRepeater::m_stackLayoutMeasureCounter avoids it.
                    mockStackLayout.InvalidateMeasure();
                    measureCount++;
                    return new Size(100, 200 + measureCount);
                };
                mockStackLayout.ArrangeLayoutFunc = (size, context) =>
                {
                    arrangeCount++;
                    // Keep the layout unsettled for a bounded number of passes so that the
                    // ItemsRepeater shortcut engages without hitting the framework's layout cycle limit.
                    if (arrangeCount < arrangeInvalidationLimit)
                    {
                        mockStackLayout.InvalidateMeasure();
                    }
                    return new Size(100, 200 + arrangeCount);
                };
                
                repeater.Layout = mockStackLayout;
                repeater.ItemsSource = Enumerable.Range(0, 10);
                repeater.ItemTemplate = GetDataTemplate("<Button Content='{Binding}' Height='200'/>");
                repeater.VerticalAlignment = VerticalAlignment.Top;
                repeater.HorizontalAlignment = HorizontalAlignment.Left;

                Content = repeater;
                Content.UpdateLayout();

                Log.Comment($"measureCount={measureCount}, arrangeCount={arrangeCount}, DesiredSize={repeater.DesiredSize}");
                Verify.IsGreaterThanOrEqual(arrangeCount, arrangeInvalidationLimit, "The layout was kept unsettled for the expected number of passes.");
                Verify.AreEqual(maxStackLayoutIterations - 1, measureCount, "Layout measures stop once the shortcut engages.");
                // Layout rounding at the display scale (e.g. 150%) can snap the desired size to the nearest physical pixel.
                Verify.IsLessThan(Math.Abs(repeater.DesiredSize.Width - 100.0), 1.0);
                Verify.IsLessThan(Math.Abs(repeater.DesiredSize.Height - (200.0 + maxStackLayoutIterations - 1)), 1.0, "The shortcut returns the last measured extent.");
            });
        }

        // Scenario: call InvalidateArrange on a custom layout used by a repeater.
        // Expected: ArrangeInvalidated is raised and the repeater re-arranges the layout without re-measuring it.
        // A failure means: custom layouts could not request a cheap re-arrange, or would trigger unnecessary measures.
        [TestMethod]
        [TestProperty("Description", "Verifies Layout.InvalidateArrange raises ArrangeInvalidated and makes the ItemsRepeater re-arrange its layout without re-measuring it.")]
        public void VerifyLayoutInvalidateArrangeRearrangesRepeater()
        {
            RunOnUIThread.Execute(() =>
            {
                var layout = new CountingStackingLayout();
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 3).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = GetDataTemplate("<TextBlock Text='{Binding}' Height='20'/>"),
                    Layout = layout,
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                int measureCount = layout.MeasureCount;
                int arrangeCount = layout.ArrangeCount;
                Verify.IsGreaterThan(arrangeCount, 0);

                int arrangeInvalidatedCount = 0;
                int measureInvalidatedCount = 0;
                layout.ArrangeInvalidated += (sender, args) => { Verify.AreSame(layout, sender); arrangeInvalidatedCount++; };
                layout.MeasureInvalidated += (sender, args) => measureInvalidatedCount++;

                layout.CallInvalidateArrange();
                Verify.AreEqual(1, arrangeInvalidatedCount);
                Verify.AreEqual(0, measureInvalidatedCount);

                Content.UpdateLayout();
                Verify.AreEqual(arrangeCount + 1, layout.ArrangeCount, "The repeater re-arranged its layout.");
                Verify.AreEqual(measureCount, layout.MeasureCount, "InvalidateArrange does not trigger a measure pass.");
            });
        }

        // Scenario: add and remove items in the source of a repeater that uses a non-virtualizing layout.
        // Expected: the repeater re-measures and the realized elements match the updated items.
        // A failure means: non-virtualizing layouts would show stale items after the data changes.
        [TestMethod]
        [TestProperty("Description", "Verifies a NonVirtualizingLayout ItemsRepeater re-measures and realizes elements when items are added to or removed from its source.")]
        public void VerifyNonVirtualLayoutRemeasuresOnCollectionChange()
        {
            RunOnUIThread.Execute(() =>
            {
                var data = new ObservableCollection<string>(Enumerable.Range(0, 3).Select(i => "Item #" + i));
                var repeater = new ItemsRepeater() {
                    ItemsSource = data,
                    ItemTemplate = GetDataTemplate("<TextBlock Text='{Binding}' Height='20'/>"),
                    Layout = new NonVirtualStackLayout(),
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();
                Verify.AreEqual(60.0, repeater.ActualHeight);

                data.Add("Item #3");
                Content.UpdateLayout();
                Verify.AreEqual(80.0, repeater.ActualHeight);
                var added = repeater.TryGetElement(3) as TextBlock;
                Verify.IsNotNull(added);
                Verify.AreEqual("Item #3", added.Text);

                data.RemoveAt(0);
                Content.UpdateLayout();
                Verify.AreEqual(60.0, repeater.ActualHeight);
                for (int i = 0; i < 3; i++)
                {
                    Verify.AreEqual("Item #" + (i + 1), ((TextBlock)repeater.TryGetElement(i)).Text);
                }
            });
        }

        // Scenario: run a virtualizing layout through the context of a non-virtualizing layout.
        // Expected: the items are the children, the realization window is infinite, there is no anchor, recycling does
        //           nothing and the layout origin must stay at (0,0).
        // A failure means: layouts that wrap other layouts would get a wrong view of the items and break.
        [TestMethod]
        [TestProperty("Description", "Verifies the context a VirtualizingLayout receives when hosted by a NonVirtualizingLayout: items are the children, the realization window is infinite, there is no anchor, recycling is a no-op and LayoutOrigin must stay at (0,0).")]
        public void VerifyVirtualizingLayoutHostedByNonVirtualizingLayoutContext()
        {
            RunOnUIThread.Execute(() =>
            {
                var probe = new ProbeVirtualizingLayout();
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 4).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = GetDataTemplate("<TextBlock Text='{Binding}' Height='20'/>"),
                    Layout = new WrappingNonVirtualizingLayout(probe),
                    VerticalAlignment = VerticalAlignment.Top
                };

                bool probed = false;
                probe.MeasureProbe = (context) =>
                {
                    if (probed)
                    {
                        return;
                    }
                    probed = true;

                    Verify.AreEqual(4, context.ItemCount);
                    var infinite = new Rect(0, 0, double.PositiveInfinity, double.PositiveInfinity);
                    Verify.AreEqual(infinite, context.RealizationRect);
                    Verify.AreEqual(infinite, context.VisibleRect);
                    Verify.AreEqual(-1, context.RecommendedAnchorIndex);
                    Verify.AreEqual(new Point(0, 0), context.LayoutOrigin);

                    for (int i = 0; i < 4; i++)
                    {
                        var element = context.GetOrCreateElementAt(i);
                        Verify.IsNotNull(element);
                        Verify.AreSame(element, context.GetItemAt(i), "Items of a non-virtualizing context are its child elements.");
                        Verify.AreSame(element, context.GetOrCreateElementAt(i, ElementRealizationOptions.None));
                        Verify.AreEqual("Item #" + i, ((TextBlock)element).Text);
                    }

                    var first = context.GetOrCreateElementAt(0);
                    context.RecycleElement(first);
                    Verify.AreSame(first, context.GetOrCreateElementAt(0), "RecycleElement is a no-op for non-virtualizing contexts.");

                    context.LayoutOrigin = new Point(0, 0);
                    probe.LayoutOriginHResult = CaptureHResult(() => context.LayoutOrigin = new Point(5, 0));
                    Verify.AreEqual(new Point(0, 0), context.LayoutOrigin);
                };

                Content = repeater;
                Content.UpdateLayout();

                Verify.IsTrue(probed, "The hosted VirtualizingLayout was measured.");
                Verify.AreEqual(E_INVALIDARG, probe.LayoutOriginHResult, "A non-zero LayoutOrigin is rejected.");
                Verify.AreEqual(80.0, repeater.ActualHeight, "The hosted layout stacked the four 20px children.");
            });
        }

        // Scenario: store an object in the context's LayoutState during initialization of a non-virtualizing layout.
        // Expected: the same object is read back in later measure/arrange passes and when the layout is uninitialized.
        // A failure means: custom layouts would lose their per-repeater state between layout passes.
        [TestMethod]
        [TestProperty("Description", "Verifies a NonVirtualizingLayout hosted by ItemsRepeater can store state in its context's LayoutState and read it back in later passes and on uninitialization.")]
        public void VerifyNonVirtualizingLayoutStateRoundTrip()
        {
            RunOnUIThread.Execute(() =>
            {
                var layout = new StatefulNonVirtualizingLayout();
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 2).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = GetDataTemplate("<TextBlock Text='{Binding}' Height='20'/>"),
                    Layout = layout
                };

                Verify.IsNotNull(layout.InitialState, "InitializeForContextCore ran.");
                Content = repeater;
                Content.UpdateLayout();
                repeater.InvalidateMeasure();
                Content.UpdateLayout();

                Verify.IsGreaterThanOrEqual(layout.MeasuredStates.Count, 2);
                foreach (var state in layout.MeasuredStates)
                {
                    Verify.AreSame(layout.InitialState, state, "LayoutState persists across measure passes.");
                }

                repeater.Layout = new StackLayout();
                Verify.AreSame(layout.InitialState, layout.UninitializedState, "LayoutState is still available on uninitialization.");
            });
        }

        // Scenario: call the default implementations of the overridable layout, context, element factory and transition
        //           members.
        // Expected: they fail with E_NOTIMPL, except the virtualizing layout's default arrange, which returns the final
        //           size (within layout rounding).
        // A failure means: derived classes that skip an override would behave differently than documented.
        [TestMethod]
        [TestProperty("Description", "Verifies the default implementations of the overridable layout, context, element factory and transition provider members: E_NOTIMPL except VirtualizingLayout.ArrangeOverride which returns the final size.")]
        public void VerifyDefaultOverridableImplementations()
        {
            RunOnUIThread.Execute(() =>
            {
                Log.Comment("VirtualizingLayoutContext default Core members.");
                var context = new EmptyVirtualizingLayoutContext();
                VerifyNotImplemented(() => { var x = context.ItemCount; }, "ItemCount");
                VerifyNotImplemented(() => context.GetItemAt(0), "GetItemAt");
                VerifyNotImplemented(() => context.GetOrCreateElementAt(0), "GetOrCreateElementAt");
                VerifyNotImplemented(() => context.GetOrCreateElementAt(0, ElementRealizationOptions.ForceCreate), "GetOrCreateElementAt(options)");
                VerifyNotImplemented(() => context.RecycleElement(new Border()), "RecycleElement");
                VerifyNotImplemented(() => { var x = context.RealizationRect; }, "RealizationRect");
                VerifyNotImplemented(() => { var x = context.VisibleRect; }, "VisibleRect");
                VerifyNotImplemented(() => { var x = context.RecommendedAnchorIndex; }, "RecommendedAnchorIndex");
                VerifyNotImplemented(() => { var x = context.LayoutOrigin; }, "LayoutOrigin get");
                VerifyNotImplemented(() => context.LayoutOrigin = new Point(1, 1), "LayoutOrigin set");
                VerifyNotImplemented(() => { var x = context.LayoutState; }, "LayoutState get");
                VerifyNotImplemented(() => context.LayoutState = new object(), "LayoutState set");

                Log.Comment("NonVirtualizingLayoutContext default ChildrenCore.");
                var nonVirtualizingContext = new EmptyNonVirtualizingLayoutContext();
                VerifyNotImplemented(() => { var x = nonVirtualizingContext.Children; }, "Children");

                Log.Comment("ElementFactory default Core members.");
                var factory = new EmptyElementFactory();
                VerifyNotImplemented(() => factory.GetElement(new ElementFactoryGetArgs() { Data = 1 }), "GetElement");
                VerifyNotImplemented(() => factory.RecycleElement(new ElementFactoryRecycleArgs() { Element = new Border() }), "RecycleElement");

                Log.Comment("ItemCollectionTransitionProvider default Core members.");
                var transitionProvider = new EmptyItemCollectionTransitionProvider();
                VerifyNotImplemented(() => transitionProvider.ShouldAnimate(null), "ShouldAnimate");
                VerifyNotImplemented(() => transitionProvider.CallBaseStartTransitions(), "StartTransitions");

                Log.Comment("NonVirtualizingLayout default overrides.");
                var nonVirtualizingLayout = new BaseCallingNonVirtualizingLayout();
                var nonVirtualizingRepeater = new ItemsRepeater() { ItemsSource = Enumerable.Range(0, 2).ToList(), Layout = nonVirtualizingLayout };
                Content = nonVirtualizingRepeater;
                Content.UpdateLayout();
                Verify.AreEqual(E_NOTIMPL, nonVirtualizingLayout.BaseMeasureHResult, "NonVirtualizingLayout.MeasureOverride");
                Verify.AreEqual(E_NOTIMPL, nonVirtualizingLayout.BaseArrangeHResult, "NonVirtualizingLayout.ArrangeOverride");

                Log.Comment("VirtualizingLayout default overrides.");
                var virtualizingLayout = new BaseCallingVirtualizingLayout();
                var virtualizingRepeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 2).ToList(),
                    Layout = virtualizingLayout,
                    Width = 120,
                    Height = 48
                };
                Content = virtualizingRepeater;
                Content.UpdateLayout();
                Verify.AreEqual(E_NOTIMPL, virtualizingLayout.BaseMeasureHResult, "VirtualizingLayout.MeasureOverride");
                Log.Comment($"ArrangeOverride finalSize={virtualizingLayout.ArrangeFinalSize}, base result={virtualizingLayout.BaseArrangeResult}");
                // The final size can be snapped to physical pixels at non-100% display scales.
                Verify.IsLessThan(Math.Abs(virtualizingLayout.ArrangeFinalSize.Width - 120), 1.0);
                Verify.IsLessThan(Math.Abs(virtualizingLayout.ArrangeFinalSize.Height - 48), 1.0);
                Verify.AreEqual(virtualizingLayout.ArrangeFinalSize, virtualizingLayout.BaseArrangeResult, "VirtualizingLayout.ArrangeOverride returns the final size.");
            });
        }

        // Scenario: wrap StackLayout, UniformGridLayout and FlowLayout in a layout that stores a layout state in the context
        //           before initializing the built-in layout: first a state of the matching type, then an unrelated object.
        // Expected: a matching state object is adopted as is and the items are laid out; an unrelated object is rejected
        //           (E_NOINTERFACE); switching the repeater to another layout uninitializes the wrapped layout cleanly.
        // A failure means: layouts composed of built-in layouts could lose their state or corrupt another layout's state.
        [TestMethod]
        [TestProperty("Description", "Verifies built-in layouts adopt an existing LayoutState of their own type and reject a foreign LayoutState.")]
        public void VerifyBuiltInLayoutsAdoptOrRejectExistingLayoutState()
        {
            var cases = new List<Tuple<string, Func<VirtualizingLayout>, Func<object>, Point[]>>()
            {
                Tuple.Create<string, Func<VirtualizingLayout>, Func<object>, Point[]>("StackLayout",
                    () => new StackLayout(), () => new StackLayoutState(),
                    // StackLayout gives each item the full 200px width; the 50px Border is centered in it.
                    new Point[] { new Point(75, 0), new Point(75, 20), new Point(75, 40) }),
                Tuple.Create<string, Func<VirtualizingLayout>, Func<object>, Point[]>("UniformGridLayout",
                    () => new UniformGridLayout() { MinItemWidth = 50, MinItemHeight = 20 }, () => new UniformGridLayoutState(),
                    new Point[] { new Point(0, 0), new Point(50, 0), new Point(100, 0) }),
                Tuple.Create<string, Func<VirtualizingLayout>, Func<object>, Point[]>("FlowLayout",
                    () => new FlowLayout(), () => new FlowLayoutState(),
                    new Point[] { new Point(0, 0), new Point(50, 0), new Point(100, 0) }),
            };

            foreach (var testCase in cases)
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment(testCase.Item1 + " with a matching state.");
                    var matching = new StateSeedingLayout(testCase.Item2(), testCase.Item3);
                    var repeater = CreateFixedItemsRepeater(matching);
                    Content = repeater;
                    Content.UpdateLayout();
                    Verify.AreEqual(0, matching.InitializeHResult, "A state of the layout's own type is accepted.");
                    Verify.AreSame(matching.SeededState, matching.StateAfterInitialize, "The existing state object is adopted.");
                    for (int i = 0; i < 3; i++)
                    {
                        var offset = repeater.TryGetElement(i).TransformToVisual(repeater).TransformPoint(new Point());
                        Log.Comment($"Item {i}: {offset}");
                        Verify.IsLessThan(Math.Abs(offset.X - testCase.Item4[i].X), 1.0, $"Item {i} X");
                        Verify.IsLessThan(Math.Abs(offset.Y - testCase.Item4[i].Y), 1.0, $"Item {i} Y");
                    }

                    // Switching away uninitializes the wrapped layout through the wrapper.
                    repeater.Layout = new StackLayout();
                    Content.UpdateLayout();
                    Verify.AreEqual(1, matching.UninitializeCount);
                    Verify.IsNotNull(repeater.TryGetElement(2), "The new layout lays the items out.");

                    Log.Comment(testCase.Item1 + " with a foreign state.");
                    var foreign = new StateSeedingLayout(testCase.Item2(), () => new object());
                    repeater.Layout = foreign;
                    Content.UpdateLayout();
                    // The layouts cast the state with as<>(), so the cast fails with E_NOINTERFACE before their own
                    // "LayoutState must derive from ..." E_FAIL check can run.
                    Verify.AreEqual(E_NOINTERFACE, foreign.InitializeHResult, "A foreign state object is rejected.");
                    Verify.IsNotNull(repeater.TryGetElement(2), "After resetting the state, the layout works.");
                    Content = null;
                });
            }
        }

        // Scenario: lay out three 100px items on a 500px wide FlowLayout line for every FlowLayoutLineAlignment value.
        // Expected: the 200px of free space is distributed as each alignment defines (start, end, center, around, between,
        //           evenly), within 1px.
        // A failure means: FlowLayout lines would be aligned differently than the LineAlignment the app selected.
        [TestMethod]
        [TestProperty("Description", "Verifies item positions on a partially filled FlowLayout line for every FlowLayoutLineAlignment value.")]
        public void VerifyFlowLayoutLineAlignmentPositions()
        {
            var expectations = new Dictionary<FlowLayoutLineAlignment, double[]>()
            {
                { FlowLayoutLineAlignment.Start, new double[] { 0, 100, 200 } },
                { FlowLayoutLineAlignment.End, new double[] { 200, 300, 400 } },
                { FlowLayoutLineAlignment.Center, new double[] { 100, 200, 300 } },
                { FlowLayoutLineAlignment.SpaceAround, new double[] { 200.0 / 6.0, 200, 400 - 200.0 / 6.0 } },
                { FlowLayoutLineAlignment.SpaceBetween, new double[] { 0, 200, 400 } },
                { FlowLayoutLineAlignment.SpaceEvenly, new double[] { 50, 200, 350 } },
            };

            foreach (var expectation in expectations)
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("LineAlignment=" + expectation.Key);
                    var repeater = new ItemsRepeater() {
                        ItemsSource = Enumerable.Range(0, 3).ToList(),
                        ItemTemplate = GetDataTemplate("<Border Width='100' Height='20'/>"),
                        Layout = new FlowLayout() { LineAlignment = expectation.Key },
                        Width = 500,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top
                    };
                    Content = repeater;
                    Content.UpdateLayout();
                    for (int i = 0; i < 3; i++)
                    {
                        var offset = repeater.TryGetElement(i).TransformToVisual(repeater).TransformPoint(new Point());
                        Log.Comment($"Item {i}: X={offset.X}, Y={offset.Y}");
                        Verify.IsLessThan(Math.Abs(offset.X - expectation.Value[i]), 1.0, $"Item {i} X");
                        Verify.IsLessThan(Math.Abs(offset.Y), 1.0, $"Item {i} Y");
                    }
                    Content = null;
                });
            }
        }

        // Scenario: implement the overridable methods of VirtualizingLayoutContext in an app-defined context and call the
        //           public context members, then lay out a custom VirtualizingLayout directly with that context.
        // Expected: every public member backed by an overridable method returns what the override returns (ItemCount,
        //           GetItemAt, both GetOrCreateElementAt overloads, RecycleElement, RealizationRect, VisibleRect), and the
        //           layout measures the context's elements.
        // A failure means: app-provided layout contexts (for example to host a layout elsewhere) would be ignored.
        [TestMethod]
        [TestProperty("Description", "Verifies an app-defined VirtualizingLayoutContext's overrides back every public context member and drive a layout.")]
        public void VerifyCustomVirtualizingLayoutContextOverridesAreUsed()
        {
            RunOnUIThread.Execute(() =>
            {
                var context = new CustomVirtualizingLayoutContext(3);
                Verify.AreEqual(3, context.ItemCount);
                Verify.AreEqual("Data 1", context.GetItemAt(1));
                Verify.AreSame(context.Elements[2], context.GetOrCreateElementAt(2));
                Verify.AreEqual(ElementRealizationOptions.None, context.LastOptions);
                Verify.AreSame(context.Elements[0], context.GetOrCreateElementAt(0, ElementRealizationOptions.ForceCreate | ElementRealizationOptions.SuppressAutoRecycle));
                Verify.AreEqual(ElementRealizationOptions.ForceCreate | ElementRealizationOptions.SuppressAutoRecycle, context.LastOptions);
                context.RecycleElement(context.Elements[1]);
                Verify.AreSame(context.Elements[1], context.LastRecycled);
                Verify.AreEqual(new Rect(0, 10, 300, 400), context.RealizationRect);
                Verify.AreEqual(new Rect(0, 20, 300, 200), context.VisibleRect);

                var layout = new ProbeVirtualizingLayout();
                var desired = layout.Measure(context, new Size(300, double.PositiveInfinity));
                Verify.AreEqual(new Size(100, 30), desired, "The layout measured the three 10px elements supplied by the context.");
                Verify.AreEqual(new Size(300, 30), layout.Arrange(context, new Size(300, 30)));
            });
        }

        // Scenario: implement the property-style overridables RecommendedAnchorIndexCore and LayoutOriginCore in an
        //           app-defined VirtualizingLayoutContext and read/write the public properties.
        // Expected: RecommendedAnchorIndex returns 2 and LayoutOrigin reads back what was written, through the overrides.
        // Ignored: reproduces app overrides of property-style context members not being used (PC-CONTEXT-PROPERTY-OVERRIDES);
        //          currently reading RecommendedAnchorIndex terminates the process (0xC000027B).
        [TestMethod]
        [TestProperty("Ignore", "True")] // Product concern PC-CONTEXT-PROPERTY-OVERRIDES: expected RecommendedAnchorIndex/LayoutOrigin to come from the C# overrides; actual: reading RecommendedAnchorIndex crashes the test host (stowed exception 0xC000027B).
        [TestProperty("Description", "Verifies RecommendedAnchorIndex and LayoutOrigin of an app-defined VirtualizingLayoutContext are backed by its property overrides.")]
        public void VerifyCustomVirtualizingLayoutContextPropertyOverridesAreUsed()
        {
            RunOnUIThread.Execute(() =>
            {
                var context = new CustomVirtualizingLayoutContext(1);
                Verify.AreEqual(2, context.RecommendedAnchorIndex);
                Verify.AreEqual(new Point(0, 0), context.LayoutOrigin);
                context.LayoutOrigin = new Point(4, 6);
                Verify.AreEqual(new Point(4, 6), context.LayoutOrigin);
            });
        }

        // Scenario: implement NonVirtualizingLayoutContext.ChildrenCore in an app-defined context and lay out a custom
        //           non-virtualizing layout with it.
        // Expected: Children returns the override's elements and the layout measures exactly those elements.
        // Ignored: reproduces app overrides of property-style context members not being used (PC-CONTEXT-PROPERTY-OVERRIDES);
        //          currently reading Children terminates the process (0xC000027B).
        [TestMethod]
        [TestProperty("Ignore", "True")] // Product concern PC-CONTEXT-PROPERTY-OVERRIDES: expected Children to come from the C# ChildrenCore override; actual: reading Children crashes the test host (stowed exception 0xC000027B).
        [TestProperty("Description", "Verifies an app-defined NonVirtualizingLayoutContext's ChildrenCore backs Children and drives a layout.")]
        public void VerifyCustomNonVirtualizingLayoutContextChildrenAreUsed()
        {
            RunOnUIThread.Execute(() =>
            {
                var children = Enumerable.Range(0, 4).Select(i => (UIElement)new Border() { Width = 25, Height = 10 }).ToList();
                var context = new CustomNonVirtualizingLayoutContext(children);
                Verify.AreEqual(4, context.Children.Count);
                Verify.AreSame(children[3], context.Children[3]);

                var layout = new WrappingNonVirtualizingLayout(new ProbeVirtualizingLayout());
                var desired = layout.Measure(context, new Size(200, double.PositiveInfinity));
                Verify.AreEqual(new Size(100, 40), desired, "The layout measured the four 10px children from ChildrenCore.");
            });
        }

        // Scenario: implement LayoutContext.LayoutStateCore (get and set) in an app-defined VirtualizingLayoutContext and use
        //           the public LayoutState property.
        // Expected: reading and writing LayoutState go through the override.
        // Ignored: reproduces app overrides of property-style context members not being used (PC-CONTEXT-PROPERTY-OVERRIDES);
        //          currently setting LayoutState fails with E_NOTIMPL from the base class and the override is never called.
        [TestMethod]
        [TestProperty("Ignore", "True")] // Product concern PC-CONTEXT-PROPERTY-OVERRIDES: expected LayoutState to use the C# LayoutStateCore override; actual: E_NOTIMPL from LayoutContext::LayoutStateCore, override never called.
        [TestProperty("Description", "Verifies LayoutContext.LayoutState is backed by an app-defined LayoutStateCore override.")]
        public void VerifyLayoutStateCoreOverrideIsUsed()
        {
            RunOnUIThread.Execute(() =>
            {
                var context = new CustomVirtualizingLayoutContext(1);
                var state = new object();
                int setHResult = CaptureHResult(() => context.LayoutState = state);
                Log.Comment($"LayoutState set: 0x{setHResult:X8}, override set calls={context.LayoutStateSetCount}");
                Verify.AreEqual(0, setHResult, "Setting LayoutState uses the override.");
                Verify.AreEqual(1, context.LayoutStateSetCount);
                Verify.AreSame(state, context.LayoutState);
            });
        }

        // Scenario: use a custom layout that declares its item order with the protected SetIndexBasedLayoutOrientation and
        //           overrides CreateDefaultItemTransitionProvider, then assign it to an ItemsRepeater.
        // Expected: IndexBasedLayoutOrientation reports the declared value (default None), and the repeater asks the layout
        //           for its default transition provider when the layout is assigned.
        // A failure means: accessibility and keyboard navigation would not know a custom layout's item order, or custom
        //                  layouts could not supply default item transitions.
        [TestMethod]
        [TestProperty("Description", "Verifies Layout.SetIndexBasedLayoutOrientation/IndexBasedLayoutOrientation and that ItemsRepeater calls CreateDefaultItemTransitionProvider.")]
        public void VerifyCustomLayoutOrientationAndDefaultTransitionProvider()
        {
            RunOnUIThread.Execute(() =>
            {
                var layout = new OrientedProbeLayout();
                Verify.AreEqual(IndexBasedLayoutOrientation.None, layout.IndexBasedLayoutOrientation);
                layout.DeclareOrientation(IndexBasedLayoutOrientation.LeftToRight);
                Verify.AreEqual(IndexBasedLayoutOrientation.LeftToRight, layout.IndexBasedLayoutOrientation);
                layout.DeclareOrientation(IndexBasedLayoutOrientation.TopToBottom);
                Verify.AreEqual(IndexBasedLayoutOrientation.TopToBottom, layout.IndexBasedLayoutOrientation);

                var repeater = new ItemsRepeater() { ItemsSource = Enumerable.Range(0, 2).ToList(), Layout = layout };
                Content = repeater;
                Content.UpdateLayout();
                Verify.AreEqual(1, layout.CreateDefaultItemTransitionProviderCount, "The repeater asks the new layout for its default provider.");
                Verify.IsNotNull(repeater.TryGetElement(1));
                Content = null;
            });
        }

        private partial class CustomVirtualizingLayoutContext : VirtualizingLayoutContext
        {
            private Point _origin;
            private object _state;

            public CustomVirtualizingLayoutContext(int count)
            {
                Elements = Enumerable.Range(0, count).Select(i => (UIElement)new Border() { Width = 100, Height = 10 }).ToList();
            }

            public List<UIElement> Elements { get; }
            public ElementRealizationOptions LastOptions { get; private set; } = (ElementRealizationOptions)0xFF;
            public UIElement LastRecycled { get; private set; }
            public int LayoutStateSetCount { get; private set; }

            protected override int ItemCountCore() { return Elements.Count; }
            protected override object GetItemAtCore(int index) { return "Data " + index; }
            protected override UIElement GetOrCreateElementAtCore(int index, ElementRealizationOptions options)
            {
                LastOptions = options;
                return Elements[index];
            }
            protected override void RecycleElementCore(UIElement element) { LastRecycled = element; }
            protected override Rect RealizationRectCore() { return new Rect(0, 10, 300, 400); }
            protected override Rect VisibleRectCore() { return new Rect(0, 20, 300, 200); }
            protected override int RecommendedAnchorIndexCore { get { return 2; } }
            protected override Point LayoutOriginCore { get { return _origin; } set { _origin = value; } }
            protected override object LayoutStateCore
            {
                get { return _state; }
                set { LayoutStateSetCount++; _state = value; }
            }
        }

        private partial class CustomNonVirtualizingLayoutContext : NonVirtualizingLayoutContext
        {
            private readonly IReadOnlyList<UIElement> _children;

            public CustomNonVirtualizingLayoutContext(IReadOnlyList<UIElement> children)
            {
                _children = children;
            }

            protected override IReadOnlyList<UIElement> ChildrenCore { get { return _children; } }
        }

        private partial class OrientedProbeLayout : ProbeVirtualizingLayout
        {
            public int CreateDefaultItemTransitionProviderCount { get; private set; }

            public void DeclareOrientation(IndexBasedLayoutOrientation orientation)
            {
                SetIndexBasedLayoutOrientation(orientation);
            }

            protected override ItemCollectionTransitionProvider CreateDefaultItemTransitionProvider()
            {
                CreateDefaultItemTransitionProviderCount++;
                return null;
            }
        }

        private ItemsRepeater CreateFixedItemsRepeater(VirtualizingLayout layout)
        {
            return new ItemsRepeater() {
                ItemsSource = Enumerable.Range(0, 3).ToList(),
                ItemTemplate = GetDataTemplate("<Border Width='50' Height='20'/>"),
                Layout = layout,
                Width = 200,
                HorizontalAlignment = HorizontalAlignment.Left,
                VerticalAlignment = VerticalAlignment.Top
            };
        }

        private partial class StateSeedingLayout : VirtualizingLayout
        {
            private readonly VirtualizingLayout _inner;
            private readonly Func<object> _seed;

            public StateSeedingLayout(VirtualizingLayout inner, Func<object> seed)
            {
                _inner = inner;
                _seed = seed;
            }

            public int InitializeHResult { get; private set; } = -1;
            public object SeededState { get; private set; }
            public object StateAfterInitialize { get; private set; }
            public int UninitializeCount { get; private set; }

            protected override void InitializeForContextCore(VirtualizingLayoutContext context)
            {
                SeededState = _seed();
                context.LayoutState = SeededState;
                InitializeHResult = CaptureHResult(() => _inner.InitializeForContext(context));
                if (InitializeHResult != 0)
                {
                    context.LayoutState = null;
                    _inner.InitializeForContext(context);
                }
                StateAfterInitialize = context.LayoutState;
            }

            protected override void UninitializeForContextCore(VirtualizingLayoutContext context)
            {
                UninitializeCount++;
                _inner.UninitializeForContext(context);
            }

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                return _inner.Measure(context, availableSize);
            }

            protected override Size ArrangeOverride(VirtualizingLayoutContext context, Size finalSize)
            {
                return _inner.Arrange(context, finalSize);
            }
        }

        private static int CaptureHResult(Action action)
        {
            try
            {
                action();
            }
            catch (Exception e)
            {
                Log.Comment($"Caught {e.GetType().Name}: HResult=0x{e.HResult:X8} '{e.Message}'");
                return e.HResult;
            }
            return 0;
        }

        private static void VerifyNotImplemented(Action action, string context)
        {
            Verify.AreEqual(E_NOTIMPL, CaptureHResult(action), context);
        }

        private partial class CountingStackingLayout : VirtualizingLayout
        {
            public int MeasureCount { get; private set; }
            public int ArrangeCount { get; private set; }

            public void CallInvalidateArrange()
            {
                InvalidateArrange();
            }

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                MeasureCount++;
                double height = 0;
                for (int i = 0; i < context.ItemCount; i++)
                {
                    var element = context.GetOrCreateElementAt(i);
                    element.Measure(availableSize);
                    height += element.DesiredSize.Height;
                }
                return new Size(100, height);
            }

            protected override Size ArrangeOverride(VirtualizingLayoutContext context, Size finalSize)
            {
                ArrangeCount++;
                double offset = 0;
                for (int i = 0; i < context.ItemCount; i++)
                {
                    var element = context.GetOrCreateElementAt(i);
                    element.Arrange(new Rect(0, offset, finalSize.Width, element.DesiredSize.Height));
                    offset += element.DesiredSize.Height;
                }
                return finalSize;
            }
        }

        private partial class ProbeVirtualizingLayout : VirtualizingLayout
        {
            public Action<VirtualizingLayoutContext> MeasureProbe { get; set; }
            public int LayoutOriginHResult { get; set; }

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                MeasureProbe?.Invoke(context);
                double height = 0;
                for (int i = 0; i < context.ItemCount; i++)
                {
                    var element = context.GetOrCreateElementAt(i);
                    element.Measure(availableSize);
                    height += element.DesiredSize.Height;
                }
                return new Size(100, height);
            }

            protected override Size ArrangeOverride(VirtualizingLayoutContext context, Size finalSize)
            {
                double offset = 0;
                for (int i = 0; i < context.ItemCount; i++)
                {
                    var element = context.GetOrCreateElementAt(i);
                    element.Arrange(new Rect(0, offset, finalSize.Width, element.DesiredSize.Height));
                    offset += element.DesiredSize.Height;
                }
                return finalSize;
            }
        }

        private partial class WrappingNonVirtualizingLayout : NonVirtualizingLayout
        {
            private readonly Layout _inner;

            public WrappingNonVirtualizingLayout(Layout inner)
            {
                _inner = inner;
            }

            protected override void InitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                _inner.InitializeForContext(context);
            }

            protected override void UninitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                _inner.UninitializeForContext(context);
            }

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                return _inner.Measure(context, availableSize);
            }

            protected override Size ArrangeOverride(NonVirtualizingLayoutContext context, Size finalSize)
            {
                return _inner.Arrange(context, finalSize);
            }
        }

        private partial class StatefulNonVirtualizingLayout : NonVirtualizingLayout
        {
            public object InitialState { get; private set; }
            public object UninitializedState { get; private set; }
            public List<object> MeasuredStates { get; } = new List<object>();

            protected override void InitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                InitialState = new object();
                context.LayoutState = InitialState;
            }

            protected override void UninitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                UninitializedState = context.LayoutState;
                context.LayoutState = null;
            }

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                MeasuredStates.Add(context.LayoutState);
                foreach (var child in context.Children)
                {
                    child.Measure(availableSize);
                }
                return new Size(100, 20 * context.Children.Count);
            }

            protected override Size ArrangeOverride(NonVirtualizingLayoutContext context, Size finalSize)
            {
                double offset = 0;
                foreach (var child in context.Children)
                {
                    child.Arrange(new Rect(0, offset, finalSize.Width, 20));
                    offset += 20;
                }
                return finalSize;
            }
        }

        private partial class EmptyVirtualizingLayoutContext : VirtualizingLayoutContext
        {
        }

        private partial class EmptyNonVirtualizingLayoutContext : NonVirtualizingLayoutContext
        {
        }

        private partial class EmptyElementFactory : ElementFactory
        {
        }

        private partial class EmptyItemCollectionTransitionProvider : ItemCollectionTransitionProvider
        {
            public void CallBaseStartTransitions()
            {
                base.StartTransitions(new List<ItemCollectionTransition>());
            }
        }

        private partial class BaseCallingNonVirtualizingLayout : NonVirtualizingLayout
        {
            public int BaseMeasureHResult { get; private set; } = -1;
            public int BaseArrangeHResult { get; private set; } = -1;

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                BaseMeasureHResult = CaptureHResult(() => base.MeasureOverride(context, availableSize));
                return new Size(10, 10);
            }

            protected override Size ArrangeOverride(NonVirtualizingLayoutContext context, Size finalSize)
            {
                BaseArrangeHResult = CaptureHResult(() => base.ArrangeOverride(context, finalSize));
                return finalSize;
            }
        }

        private partial class BaseCallingVirtualizingLayout : VirtualizingLayout
        {
            public int BaseMeasureHResult { get; private set; } = -1;
            public Size ArrangeFinalSize { get; private set; }
            public Size BaseArrangeResult { get; private set; }

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                BaseMeasureHResult = CaptureHResult(() => base.MeasureOverride(context, availableSize));
                return new Size(10, 10);
            }

            protected override Size ArrangeOverride(VirtualizingLayoutContext context, Size finalSize)
            {
                ArrangeFinalSize = finalSize;
                BaseArrangeResult = base.ArrangeOverride(context, finalSize);
                return BaseArrangeResult;
            }
        }

        [TestMethod]
        public void VerifyStackLayoutAlignment()
        {
            for (int horizontalAlignment = 0; horizontalAlignment <= 3; horizontalAlignment++)
            {
                Border border = null;
                ItemsRepeater itemsRepeater = null;

                RunOnUIThread.Execute(() =>
                {
                    itemsRepeater = new ItemsRepeater()
                    {
                        HorizontalAlignment = (HorizontalAlignment)horizontalAlignment,
                        ItemsSource = Enumerable.Range(0, 2)
                    };

                    border = new Border()
                    {
                        Background = new SolidColorBrush(Colors.Azure),
                        Width = 400,
                        Height = 400,
                        Child = itemsRepeater
                    };

                    Content = border;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"ItemsRepeater.HorizontalAlignment set to {itemsRepeater.HorizontalAlignment}");
                    Log.Comment($"ItemsRepeater actual size: {itemsRepeater.ActualWidth}, {itemsRepeater.ActualHeight}");

                    Verify.AreEqual((HorizontalAlignment)horizontalAlignment, itemsRepeater.HorizontalAlignment);

                    GeneralTransform gt = itemsRepeater.TransformToVisual(border);
                    Point itemsRepeaterOriginPoint = new Point();
                    itemsRepeaterOriginPoint = gt.TransformPoint(itemsRepeaterOriginPoint);
                    Log.Comment($"ItemsRepeater position: {itemsRepeaterOriginPoint}");

                    for (int itemIndex = 0; itemIndex <= 1; itemIndex++)
                    {
                        FrameworkElement itemElement = itemsRepeater.TryGetElement(itemIndex) as FrameworkElement;
                        Verify.IsNotNull(itemElement);
                        var layoutBounds = LayoutInformation.GetLayoutSlot(itemElement);
                        Log.Comment($"ItemsRepeater child #{itemIndex} layout bounds: {layoutBounds}");
                    }

                    switch (itemsRepeater.HorizontalAlignment)
                    {
                        case HorizontalAlignment.Left:
                        case HorizontalAlignment.Stretch:
                            Verify.AreEqual(0, itemsRepeaterOriginPoint.X);
                            break;
                        case HorizontalAlignment.Center:
                            Verify.IsTrue(itemsRepeaterOriginPoint.X > 0);
                            Verify.AreEqual((border.ActualWidth - itemsRepeater.ActualWidth) / 2, itemsRepeaterOriginPoint.X);
                            break;
                        case HorizontalAlignment.Right:
                            Verify.IsTrue(itemsRepeaterOriginPoint.X > 0);
                            Verify.AreEqual(border.ActualWidth - itemsRepeater.ActualWidth, itemsRepeaterOriginPoint.X);
                            break;
                    }
                });
            }
        }

        [TestMethod]
        public void VerifyUniformGridLayoutDoesntCrashWhenTryingToScrollToEnd()
        {
            ItemsRepeater repeater = null;
            ScrollViewer scrollViewer = null;
            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater {
                    ItemsSource = Enumerable.Range(0, 1000).Select(i => new Border {
                        Background = new SolidColorBrush(Colors.Blue),
                        Child = new TextBlock { Text = "#" + i }
                    }).ToArray(),
                    Layout = new UniformGridLayout {
                        MinItemWidth = 100,
                        MinItemHeight = 40,
                        MinRowSpacing = 10,
                        MinColumnSpacing = 10
                    }
                };
                scrollViewer = new ScrollViewer { Content = repeater };
                Content = scrollViewer;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                scrollViewer.ChangeView(0, repeater.ActualHeight, null);
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                scrollViewer.ChangeView(0, 0, null);
            });

            IdleSynchronizer.Wait();

            // The test guards against an app crash, so this is enough to verify
            Verify.IsTrue(true);
        }

        [TestMethod]
        public void VerifyUniformGridLayoutDoesntHangWhenTryingToScrollToStart()
        {
            ItemsRepeater itemsRepeater = null;
            ScrollViewer scrollViewer = null;
            ManualResetEvent viewChanged = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Setting up UI.");

                itemsRepeater = new ItemsRepeater {
                    ItemsSource = Enumerable.Range(0, 10).Select(_ => Enumerable.Range(1, 6).ToList()).ToList()
                };
                itemsRepeater.ItemTemplate = XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                          <ItemsRepeater ItemsSource='{Binding}'>
                              <ItemsRepeater.Layout>
                                  <UniformGridLayout
                                      Orientation='Horizontal'
                                      MinItemWidth='150.0'
                                      MaximumRowsOrColumns='3'
                                      MinRowSpacing='4'
                                      MinColumnSpacing='4'
                                      MinItemHeight='150.0'
                                      ItemsStretch='Fill'/>
                              </ItemsRepeater.Layout>
                              <ItemsRepeater.ItemTemplate>
                                  <DataTemplate>
                                      <TextBlock Text='{Binding}'/>
                                  </DataTemplate>
                              </ItemsRepeater.ItemTemplate>
                           </ItemsRepeater>
                      </DataTemplate>") as DataTemplate;

                scrollViewer = new ScrollViewer {
                    Width = 500.0, 
                    Height = 400.0,
                    Content = itemsRepeater
                };
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    Log.Comment($"ScrollViewer.ViewChanged raised for VerticalOffset '{scrollViewer.VerticalOffset}'.");

                    if (!args.IsIntermediate)
                    {
                        Log.Comment("ScrollViewer.ChangeView completed.");

                        viewChanged.Set();
                    }
                };

                Content = scrollViewer;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            Log.Comment("Scrolling to the bottom in 16 jumps...");

            for (int i = 1; i <= 16; i++)
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"Jumping to VerticalOffset '{scrollViewer.ScrollableHeight * i / 16}'.");

                    scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight * i / 16, null, true);
                });

                Verify.IsTrue(viewChanged.WaitOne());
                viewChanged.Reset();
                IdleSynchronizer.Wait();
            }

            Log.Comment("Scrolling to the top in 16 jumps...");

            for (int i = 15; i >= 0; i--)
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"Jumping to VerticalOffset '{scrollViewer.ScrollableHeight * i / 16}'.");

                    scrollViewer.ChangeView(null, scrollViewer.ScrollableHeight * i / 16, null, true);
                });

                Verify.IsTrue(viewChanged.WaitOne());
                viewChanged.Reset();
                IdleSynchronizer.Wait();
            }
        }

        private ItemsRepeaterScrollHost CreateAndInitializeRepeater(
           object itemsSource,
           VirtualizingLayout layout,
           object elementFactory,
           ref ItemsRepeater repeater,
           ref ScrollViewer scrollViewer)
        {
            repeater = new ItemsRepeater()
            {
                ItemsSource = itemsSource,
                Layout = layout,
                ItemTemplate = elementFactory,
                HorizontalCacheLength = 0,
                VerticalCacheLength = 0,
            };

            scrollViewer = new ScrollViewer() 
            {
                Content = repeater
            };

            return new ItemsRepeaterScrollHost()
            {
                Width = 400,
                Height = 400,
                ScrollViewer = scrollViewer
            };
        }

        private DataTemplate GetDataTemplate(string content)
        {
            return (DataTemplate)XamlReader.Load(
                       string.Format(@"<DataTemplate  
                            xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                           {0}
                        </DataTemplate>", content));
        }

        // Scenario: force each IndexBasedLayoutOrientation value on built-in and custom layouts through the
        //           LayoutsTestHooks, then reset the forced value.
        // Expected: nothing is forced by default; a forced value (None included) is what Get returns and what the public
        //           IndexBasedLayoutOrientation reports; Reset restores the layout's own orientation; forcing one layout
        //           does not affect another.
        // A failure means: tests and tools that force an item orientation (for example for keyboard navigation) would
        //                  see the layout's own value or a value left over from another layout.
        [TestMethod]
        [TestProperty("Description", "Verifies LayoutsTestHooks Get/Set/ResetLayoutForcedIndexBasedLayoutOrientation and their effect on Layout.IndexBasedLayoutOrientation.")]
        public void VerifyForcedIndexBasedLayoutOrientationTestHook()
        {
            RunOnUIThread.Execute(() =>
            {
                var verticalStack = new StackLayout();
                var horizontalStack = new StackLayout() { Orientation = Orientation.Horizontal };
                var layouts = new List<Tuple<string, Layout>>()
                {
                    Tuple.Create("Vertical StackLayout", (Layout)verticalStack),
                    Tuple.Create("Horizontal StackLayout", (Layout)horizontalStack),
                    Tuple.Create("UniformGridLayout", (Layout)new UniformGridLayout()),
                    Tuple.Create("FlowLayout", (Layout)new FlowLayout()),
                    Tuple.Create("Custom VirtualizingLayout", (Layout)new ProbeVirtualizingLayout()),
                };
                var natural = layouts.ToDictionary(l => l.Item2, l => l.Item2.IndexBasedLayoutOrientation);
                Verify.AreEqual(IndexBasedLayoutOrientation.TopToBottom, natural[verticalStack]);
                Verify.AreEqual(IndexBasedLayoutOrientation.LeftToRight, natural[horizontalStack]);

                try
                {
                    foreach (var entry in layouts)
                    {
                        var layout = entry.Item2;
                        Log.Comment($"{entry.Item1}: natural orientation {natural[layout]}");
                        Verify.AreEqual(IndexBasedLayoutOrientation.None, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutForcedIndexBasedLayoutOrientation(layout), "Nothing is forced by default.");

                        foreach (IndexBasedLayoutOrientation forced in Enum.GetValues(typeof(IndexBasedLayoutOrientation)))
                        {
                            global::Microsoft.UI.Private.Controls.LayoutsTestHooks.SetLayoutForcedIndexBasedLayoutOrientation(layout, forced);
                            Verify.AreEqual(forced, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutForcedIndexBasedLayoutOrientation(layout), $"{entry.Item1}: forced {forced} is read back.");
                            Verify.AreEqual(forced, layout.IndexBasedLayoutOrientation, $"{entry.Item1}: IndexBasedLayoutOrientation reports the forced {forced}.");
                            foreach (var other in layouts.Where(l => l.Item2 != layout))
                            {
                                Verify.AreEqual(natural[other.Item2], other.Item2.IndexBasedLayoutOrientation, $"{other.Item1} is not affected.");
                            }
                        }

                        global::Microsoft.UI.Private.Controls.LayoutsTestHooks.ResetLayoutForcedIndexBasedLayoutOrientation(layout);
                        Verify.AreEqual(IndexBasedLayoutOrientation.None, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutForcedIndexBasedLayoutOrientation(layout), $"{entry.Item1}: reset clears the forced value.");
                        Verify.AreEqual(natural[layout], layout.IndexBasedLayoutOrientation, $"{entry.Item1}: reset restores the natural orientation.");
                    }

                    // Forcing None hides the layout's own orientation until reset, even when the orientation changes.
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.SetLayoutForcedIndexBasedLayoutOrientation(verticalStack, IndexBasedLayoutOrientation.None);
                    verticalStack.Orientation = Orientation.Horizontal;
                    Verify.AreEqual(IndexBasedLayoutOrientation.None, verticalStack.IndexBasedLayoutOrientation);
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.ResetLayoutForcedIndexBasedLayoutOrientation(verticalStack);
                    Verify.AreEqual(IndexBasedLayoutOrientation.LeftToRight, verticalStack.IndexBasedLayoutOrientation, "After the reset the current orientation is reported.");
                }
                finally
                {
                    foreach (var entry in layouts)
                    {
                        global::Microsoft.UI.Private.Controls.LayoutsTestHooks.ResetLayoutForcedIndexBasedLayoutOrientation(entry.Item2);
                    }
                }
            });
        }

        // Scenario: set and read the per-layout item log index through LayoutsTestHooks, then read the layout anchor
        //           index/offset hooks and their change events while a StackLayout repeater scrolls.
        // Expected: the log index defaults to -1 and is stored per layout instance; the anchor is -1/-1.0 before the first
        //           measure; in DBG builds the anchor is item 0 at offset 0 after the first layout and, after scrolling,
        //           LayoutAnchorIndexChanged/LayoutAnchorOffsetChanged report a realized anchor item whose offset is its
        //           position; removed handlers are not called again.
        // A failure means: the layout debugging hooks used by test pages and tools would report wrong anchors.
        [TestMethod]
        [TestProperty("Description", "Verifies LayoutsTestHooks Set/GetLayoutLogItemIndex, GetLayoutAnchorIndex/Offset and the LayoutAnchorIndexChanged/LayoutAnchorOffsetChanged events for a scrolling StackLayout.")]
        public void VerifyLayoutLogItemIndexAndAnchorInfoTestHooks()
        {
            StackLayout layout = null;
            ItemsRepeater repeater = null;
            ScrollViewer scrollViewer = null;
            bool isDebugBuild = false;
            var anchorIndexChanges = new List<int>();
            var anchorOffsetChanges = new List<double>();
            var viewChanged = new AutoResetEvent(false);
            TypedEventHandler<object, object> onAnchorIndexChanged = (sender, args) =>
            {
                if (sender == layout)
                {
                    anchorIndexChanges.Add(global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorIndex(sender));
                }
            };
            TypedEventHandler<object, object> onAnchorOffsetChanged = (sender, args) =>
            {
                if (sender == layout)
                {
                    anchorOffsetChanges.Add(global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorOffset(sender));
                }
            };
            EventHandler<ScrollViewerViewChangedEventArgs> onViewChanged = (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChanged.Set();
                }
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    isDebugBuild = IsRepeaterDebugBuild();
                    Log.Comment("DBG build: " + isDebugBuild);

                    layout = new StackLayout();
                    var otherLayout = new StackLayout();
                    Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(layout), "The log index defaults to -1.");
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.SetLayoutLogItemIndex(layout, 7);
                    Verify.AreEqual(7, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(layout));
                    Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(otherLayout), "The log index is per layout.");
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.SetLayoutLogItemIndex(otherLayout, 3);
                    Verify.AreEqual(7, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(layout));
                    Verify.AreEqual(3, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(otherLayout));
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.SetLayoutLogItemIndex(layout, -1);
                    Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(layout));
                    Verify.AreEqual(3, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(otherLayout));

                    Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorIndex(layout), "No anchor before the first measure.");
                    Verify.AreEqual(-1.0, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorOffset(layout), "No anchor offset before the first measure.");

                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.LayoutAnchorIndexChanged += onAnchorIndexChanged;
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.LayoutAnchorOffsetChanged += onAnchorOffsetChanged;

                    repeater = new ItemsRepeater() {
                        ItemsSource = Enumerable.Range(0, 200).ToList(),
                        ItemTemplate = GetDataTemplate("<Border Height='50' Width='100'/>"),
                        Layout = layout,
                        HorizontalCacheLength = 0,
                        VerticalCacheLength = 0
                    };
                    scrollViewer = new ScrollViewer() { Content = repeater, Width = 200, Height = 200 };
                    scrollViewer.ViewChanged += onViewChanged;
                    Content = scrollViewer;
                    Content.UpdateLayout();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    int anchorIndex = global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorIndex(layout);
                    double anchorOffset = global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorOffset(layout);
                    Log.Comment($"Initial anchor: index {anchorIndex}, offset {anchorOffset}; index events {anchorIndexChanges.Count}, offset events {anchorOffsetChanges.Count}");
                    if (isDebugBuild)
                    {
                        Verify.AreEqual(0, anchorIndex, "The first layout anchors at item 0.");
                        Verify.AreEqual(0.0, anchorOffset);
                        Verify.IsGreaterThan(anchorIndexChanges.Count, 0, "LayoutAnchorIndexChanged was raised for the first anchor.");
                        Verify.AreEqual(0, anchorIndexChanges.Last());
                    }
                    else
                    {
                        Verify.AreEqual(-1, anchorIndex);
                        Verify.AreEqual(0, anchorIndexChanges.Count);
                    }

                    anchorIndexChanges.Clear();
                    anchorOffsetChanges.Clear();
                    scrollViewer.ChangeView(null, 2000, null, disableAnimation: true);
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    int anchorIndex = global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorIndex(layout);
                    double anchorOffset = global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorOffset(layout);
                    Log.Comment($"Anchor after scrolling: index {anchorIndex}, offset {anchorOffset}; index events [{string.Join(",", anchorIndexChanges)}], offset events [{string.Join(",", anchorOffsetChanges)}]");
                    Verify.IsNull(repeater.TryGetElement(0), "Item 0 was recycled.");
                    if (isDebugBuild)
                    {
                        Verify.IsGreaterThan(anchorIndexChanges.Count, 0, "LayoutAnchorIndexChanged was raised.");
                        Verify.IsGreaterThan(anchorOffsetChanges.Count, 0, "LayoutAnchorOffsetChanged was raised.");
                        Verify.AreEqual(anchorIndex, anchorIndexChanges.Last(), "The last event reports the current anchor index.");
                        Verify.AreEqual(anchorOffset, anchorOffsetChanges.Last(), "The last event reports the current anchor offset.");
                        Verify.IsGreaterThan(anchorIndex, 0);
                        var anchorElement = repeater.TryGetElement(anchorIndex);
                        Verify.IsNotNull(anchorElement, "The anchor is a realized item.");
                        // Layout rounding at non-100% display scales changes the measured 50px item height, so the anchor
                        // is compared with the anchor element's arranged position and measured height.
                        double anchorElementTop = anchorElement.TransformToVisual(repeater).TransformPoint(new Point(0, 0)).Y;
                        double positionTolerance = 0.5 / repeater.XamlRoot.RasterizationScale + 0.001;
                        Log.Comment($"Anchor element top {anchorElementTop}, measured height {anchorElement.DesiredSize.Height}");
                        Verify.IsLessThan(Math.Abs(anchorOffset - anchorElementTop), positionTolerance, "The anchor offset is the anchor item's position.");
                        Verify.IsLessThan(Math.Abs(anchorIndex * anchorElement.DesiredSize.Height - anchorElementTop), positionTolerance, "The anchor item is placed after the items before it.");
                    }
                    else
                    {
                        Verify.AreEqual(-1, anchorIndex);
                        Verify.AreEqual(-1.0, anchorOffset);
                    }

                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.LayoutAnchorIndexChanged -= onAnchorIndexChanged;
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.LayoutAnchorOffsetChanged -= onAnchorOffsetChanged;
                    anchorIndexChanges.Clear();
                    anchorOffsetChanges.Clear();
                    scrollViewer.ChangeView(null, 0, null, disableAnimation: true);
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(repeater.TryGetElement(0), "Item 0 is realized again.");
                    if (isDebugBuild)
                    {
                        int anchorIndex = global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorIndex(layout);
                        Log.Comment("Anchor after scrolling back: " + anchorIndex);
                        var anchorElement = repeater.TryGetElement(anchorIndex);
                        Verify.IsNotNull(anchorElement, "The anchor is a realized item.");
                        double anchorElementTop = anchorElement.TransformToVisual(repeater).TransformPoint(new Point(0, 0)).Y;
                        double positionTolerance = 0.5 / repeater.XamlRoot.RasterizationScale + 0.001;
                        Verify.IsLessThan(Math.Abs(global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutAnchorOffset(layout) - anchorElementTop), positionTolerance,
                            "The anchor offset is the anchor item's position.");
                    }
                    Verify.AreEqual(0, anchorIndexChanges.Count, "Removed LayoutAnchorIndexChanged handlers are not called.");
                    Verify.AreEqual(0, anchorOffsetChanges.Count, "Removed LayoutAnchorOffsetChanged handlers are not called.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.LayoutAnchorIndexChanged -= onAnchorIndexChanged;
                    global::Microsoft.UI.Private.Controls.LayoutsTestHooks.LayoutAnchorOffsetChanged -= onAnchorOffsetChanged;
                    if (scrollViewer != null)
                    {
                        scrollViewer.ViewChanged -= onViewChanged;
                    }
                    Content = null;
                });
            }
        }

        // Scenario: set a StackLayout's log item index (LayoutsTestHooks) to 2, then to 4, then back to -1, for a repeater
        //           placed with margin and padding in a Border, and re-run layout each time.
        // Expected: the hook round-trips each value; enabling the DBG-only per-item arrange diagnostics (which look up the
        //           repeater's parent and transform the element to it) does not change any item position within the
        //           repeater or within the repeater's parent. The diagnostic text is not part of the contract.
        // A failure means: enabling per-item layout diagnostics would move items or fail during arrange.
        [TestMethod]
        [TestProperty("Description", "Verifies the layout log item index test hook round-trips and that the per-item arrange diagnostics it enables do not change the layout.")]
        public void VerifyArrangePositionsUnchangedWithLayoutLogItemIndexSet()
        {
            StackLayout layout = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    layout = new StackLayout();
                    Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(layout), "The layout log item index is off by default.");
                    var repeater = new ItemsRepeater() {
                        ItemsSource = Enumerable.Range(0, 5).ToList(),
                        ItemTemplate = GetDataTemplate("<Border Height='20' Width='50'/>"),
                        Layout = layout,
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top,
                        Margin = new Thickness(7, 11, 0, 0)
                    };
                    var parent = new Border() { Padding = new Thickness(3, 5, 0, 0), Child = repeater };
                    Content = parent;

                    // The first pass, with the log item index off, is the baseline. Layout rounding at non-100% display
                    // scales changes the item size, margin and padding, so the baseline is checked against the measured
                    // item sizes within a rounding tolerance, and the passes with the log item index set must reproduce
                    // it exactly.
                    Point[] baselineOffsets = null;
                    Point[] baselineParentOffsets = null;
                    Size baselineSize = Size.Empty;
                    foreach (int loggedIndex in new int[] { -1, 2, 4, -1 })
                    {
                        Log.Comment("Layout log item index: " + loggedIndex);
                        global::Microsoft.UI.Private.Controls.LayoutsTestHooks.SetLayoutLogItemIndex(layout, loggedIndex);
                        Verify.AreEqual(loggedIndex, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(layout));
                        repeater.InvalidateMeasure();
                        Content.UpdateLayout();

                        var offsets = new Point[5];
                        var parentOffsets = new Point[5];
                        double expectedTop = 0;
                        double scale = repeater.XamlRoot.RasterizationScale;
                        double positionTolerance = 0.5 / scale + 0.001;
                        for (int i = 0; i < 5; i++)
                        {
                            var element = repeater.TryGetElement(i);
                            Verify.IsNotNull(element, $"Item {i} is realized.");
                            Verify.AreEqual(i, repeater.GetElementIndex(element));
                            offsets[i] = element.TransformToVisual(repeater).TransformPoint(new Point(0, 0));
                            parentOffsets[i] = element.TransformToVisual(parent).TransformPoint(new Point(0, 0));
                            if (baselineOffsets == null)
                            {
                                Verify.IsLessThan(Math.Abs(offsets[i].X), positionTolerance, $"Item {i} is placed at the repeater's left edge.");
                                Verify.IsLessThan(Math.Abs(offsets[i].Y - expectedTop), positionTolerance, $"Item {i} is placed after the measured items before it.");
                                // The 3,5 padding and the 7,11 margin are each rounded, so allow one physical pixel.
                                Verify.IsLessThan(Math.Abs(parentOffsets[i].X - offsets[i].X - 10), 1.0 / scale + 0.001, $"Item {i} offset within the repeater's parent includes the padding and margin (X).");
                                Verify.IsLessThan(Math.Abs(parentOffsets[i].Y - offsets[i].Y - 16), 1.0 / scale + 0.001, $"Item {i} offset within the repeater's parent includes the padding and margin (Y).");
                                expectedTop += element.DesiredSize.Height;
                            }
                            else
                            {
                                Verify.AreEqual(baselineOffsets[i], offsets[i], $"Item {i} position is not affected by the log index.");
                                Verify.AreEqual(baselineParentOffsets[i], parentOffsets[i], $"Item {i} offset within the repeater's parent is not affected by the log index.");
                            }
                        }

                        var size = new Size(repeater.ActualWidth, repeater.ActualHeight);
                        if (baselineOffsets == null)
                        {
                            Log.Comment($"Baseline: RasterizationScale {scale}, repeater size {size.Width} x {size.Height}");
                            Verify.IsLessThan(Math.Abs(size.Width - 50.0), 1.0 / scale + 0.001, "The repeater is as wide as the items.");
                            Verify.IsLessThan(Math.Abs(size.Height - expectedTop), 1.0 / scale + 0.001, "The repeater is as tall as the measured items.");
                            baselineOffsets = offsets;
                            baselineParentOffsets = parentOffsets;
                            baselineSize = size;
                        }
                        else
                        {
                            Verify.AreEqual(baselineSize, size, "The repeater keeps its size.");
                        }
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (layout != null)
                    {
                        global::Microsoft.UI.Private.Controls.LayoutsTestHooks.SetLayoutLogItemIndex(layout, -1);
                        Verify.AreEqual(-1, global::Microsoft.UI.Private.Controls.LayoutsTestHooks.GetLayoutLogItemIndex(layout), "The layout log item index is restored.");
                    }
                    Content = null;
                });
            }
        }

        // Scenario: in a layout wrapping StackLayout, UniformGridLayout and FlowLayout, uninitialize the built-in layout
        //           with a freshly created state of its own type before it was ever initialized, then initialize it.
        // Expected: the uninitialization does not fail and clears the context's LayoutState; the following initialization
        //           creates a new state and the items are laid out normally; switching away later uninitializes cleanly.
        // A failure means: composed layouts that tear down a built-in layout's state out of order could crash.
        [TestMethod]
        [TestProperty("Description", "Verifies built-in layouts can be uninitialized with a never-initialized state of their own type and then initialized and used normally.")]
        public void VerifyUninitializingNeverInitializedLayoutStateClearsContextState()
        {
            var cases = new List<Tuple<string, Func<VirtualizingLayout>, Func<object>, Type, Point[]>>()
            {
                Tuple.Create<string, Func<VirtualizingLayout>, Func<object>, Type, Point[]>("StackLayout",
                    () => new StackLayout(), () => new StackLayoutState(), typeof(StackLayoutState),
                    new Point[] { new Point(75, 0), new Point(75, 20), new Point(75, 40) }),
                Tuple.Create<string, Func<VirtualizingLayout>, Func<object>, Type, Point[]>("UniformGridLayout",
                    () => new UniformGridLayout() { MinItemWidth = 50, MinItemHeight = 20 }, () => new UniformGridLayoutState(), typeof(UniformGridLayoutState),
                    new Point[] { new Point(0, 0), new Point(50, 0), new Point(100, 0) }),
                Tuple.Create<string, Func<VirtualizingLayout>, Func<object>, Type, Point[]>("FlowLayout",
                    () => new FlowLayout(), () => new FlowLayoutState(), typeof(FlowLayoutState),
                    new Point[] { new Point(0, 0), new Point(50, 0), new Point(100, 0) }),
            };

            foreach (var testCase in cases)
            {
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment(testCase.Item1);
                    var layout = new UninitializeBeforeInitializeLayout(testCase.Item2(), testCase.Item3);
                    var repeater = CreateFixedItemsRepeater(layout);
                    Content = repeater;
                    Content.UpdateLayout();

                    Verify.IsNotNull(layout.SeededState);
                    Verify.AreEqual(0, layout.UninitializeHResult, "Uninitializing a never-initialized state does not fail.");
                    Verify.IsNull(layout.StateAfterUninitialize, "Uninitializing clears the context's LayoutState.");
                    Verify.IsNotNull(layout.StateAfterInitialize, "Initializing creates a state.");
                    Verify.AreNotSame(layout.SeededState, layout.StateAfterInitialize, "The cleared seed is not reused.");
                    Verify.IsTrue(testCase.Item4.IsInstanceOfType(layout.StateAfterInitialize), "The new state has the layout's state type.");

                    for (int i = 0; i < 3; i++)
                    {
                        var offset = repeater.TryGetElement(i).TransformToVisual(repeater).TransformPoint(new Point());
                        Log.Comment($"Item {i}: {offset}");
                        Verify.IsLessThan(Math.Abs(offset.X - testCase.Item5[i].X), 1.0, $"Item {i} X");
                        Verify.IsLessThan(Math.Abs(offset.Y - testCase.Item5[i].Y), 1.0, $"Item {i} Y");
                    }

                    repeater.Layout = new StackLayout();
                    Content.UpdateLayout();
                    Verify.AreEqual(1, layout.UninitializeCount);
                    Verify.IsNotNull(repeater.TryGetElement(2), "The next layout lays the items out.");
                    Content = null;
                });
            }
        }

        // Scenario: measure an ItemsRepeater that is not in the live tree, with a StackLayout behind a non-virtualizing
        //           wrapper (so every item is realized and measured), then add it to the tree.
        // Expected: off the tree every item is realized and measured although the items have no XamlRoot, and the desired
        //           height is the sum of the item heights; in the tree the items are placed one below the other.
        // A failure means: measuring a repeater before it is shown (for example to size a popup) would fail or report a
        //                  wrong size.
        [TestMethod]
        [TestProperty("Description", "Verifies a built-in layout measures the items of an ItemsRepeater that is not in the live tree (no XamlRoot) and lays them out once the repeater is shown.")]
        public void VerifyBuiltInLayoutMeasuresRepeaterOutsideLiveTree()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 3).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = GetDataTemplate("<TextBlock Text='{Binding}' Width='60' Height='20'/>"),
                    Layout = new WrappingNonVirtualizingLayout(new StackLayout()),
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top
                };
                Verify.IsNull(repeater.XamlRoot, "The repeater is not in the live tree.");

                repeater.Measure(new Size(200, double.PositiveInfinity));

                double sumOfHeights = 0;
                for (int i = 0; i < 3; i++)
                {
                    var element = repeater.TryGetElement(i) as TextBlock;
                    Verify.IsNotNull(element, $"Item {i} is realized off the tree.");
                    Verify.IsNull(element.XamlRoot, $"Item {i} has no XamlRoot.");
                    Verify.IsTrue(element.UseLayoutRounding);
                    Verify.AreEqual("Item #" + i, element.Text);
                    Verify.AreEqual(20.0, element.DesiredSize.Height, $"Item {i} was measured.");
                    sumOfHeights += element.DesiredSize.Height;
                }
                Log.Comment($"Off-tree DesiredSize: {repeater.DesiredSize}");
                Verify.AreEqual(sumOfHeights, repeater.DesiredSize.Height, "The desired height is the sum of the item heights.");
                Verify.IsGreaterThanOrEqual(repeater.DesiredSize.Width, 60.0);

                Content = repeater;
                Content.UpdateLayout();
                Verify.IsNotNull(repeater.XamlRoot);
                Verify.AreEqual(60.0, repeater.ActualHeight);
                for (int i = 0; i < 3; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.IsNotNull(element.XamlRoot);
                    Verify.AreEqual("Item #" + i, element.Text);
                    var offset = element.TransformToVisual(repeater).TransformPoint(new Point(0, 0));
                    Verify.AreEqual(20.0 * i, offset.Y, $"Item {i} Y");
                }
                Content = null;
            });
        }

        // Scenario: measure an ItemsRepeater that is not in the live tree with a StackLayout whose Spacing is fractional
        //           (three 20px items, Spacing 0.375, so the exact extent is 60.75px), behind a non-virtualizing wrapper
        //           that records the size the StackLayout returns; then add the repeater to the tree.
        // Expected: off the tree the items have no XamlRoot, so there is no rasterization scale to round to and the
        //           StackLayout returns the exact extent (60.75 x 60). In the tree the extent is rounded to the XamlRoot's
        //           RasterizationScale (round(60.75 * scale) / scale), the repeater gets that height and the items are
        //           placed 20.375px apart (within layout rounding).
        // A failure means: measuring a repeater before it is shown would report a size rounded to an arbitrary scale
        //                  instead of the size of its content.
        [TestMethod]
        [TestProperty("Description", "Verifies a built-in layout returns its exact (unrounded) extent when the ItemsRepeater is measured outside the live tree, and rounds it to the RasterizationScale once in the tree.")]
        public void VerifyBuiltInLayoutKeepsFractionalExtentOutsideLiveTree()
        {
            RunOnUIThread.Execute(() =>
            {
                const int itemCount = 3;
                const double itemHeight = 20.0;
                const double spacing = 0.375;
                // 60.75 and 20.375 are exactly representable as float, so the comparisons below are exact.
                const double exactExtent = itemCount * itemHeight + (itemCount - 1) * spacing;
                var invariant = global::System.Globalization.CultureInfo.InvariantCulture;

                var recorder = new MeasureRecordingNonVirtualizingLayout(new StackLayout() { Spacing = spacing });
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, itemCount).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = GetDataTemplate("<TextBlock Text='{Binding}' Width='60' Height='20'/>"),
                    Layout = recorder,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    VerticalAlignment = VerticalAlignment.Top
                };
                Verify.IsNull(repeater.XamlRoot, "The repeater is not in the live tree.");

                repeater.Measure(new Size(200, double.PositiveInfinity));

                for (int i = 0; i < itemCount; i++)
                {
                    var element = repeater.TryGetElement(i) as TextBlock;
                    Verify.IsNotNull(element, $"Item {i} is realized off the tree.");
                    Verify.IsNull(element.XamlRoot, $"Item {i} has no XamlRoot.");
                    Verify.IsTrue(element.UseLayoutRounding, $"Item {i} uses layout rounding.");
                    Verify.AreEqual("Item #" + i, element.Text);
                    Verify.AreEqual(itemHeight, element.DesiredSize.Height, $"Item {i} was measured.");
                }
                Verify.IsGreaterThan(recorder.MeasuredSizes.Count, 0, "The StackLayout was measured off the tree.");
                var offTree = recorder.MeasuredSizes[recorder.MeasuredSizes.Count - 1];
                Log.Comment(string.Format(invariant, "Off-tree StackLayout size: {0} x {1}; repeater DesiredSize: {2} x {3}",
                    offTree.Width, offTree.Height, repeater.DesiredSize.Width, repeater.DesiredSize.Height));
                Verify.AreEqual(exactExtent, offTree.Height, "Off the tree the StackLayout returns the exact, unrounded extent.");
                Verify.AreEqual(60.0, offTree.Width, "The extent is as wide as the widest item.");

                int measuresBeforeTree = recorder.MeasuredSizes.Count;
                Content = repeater;
                Content.UpdateLayout();
                Verify.IsNotNull(repeater.XamlRoot);
                Verify.IsGreaterThan(recorder.MeasuredSizes.Count, measuresBeforeTree, "The StackLayout was measured in the tree.");

                double scale = repeater.XamlRoot.RasterizationScale;
                double roundedExtent = Math.Round(exactExtent * scale, MidpointRounding.AwayFromZero) / scale;
                var inTree = recorder.MeasuredSizes[recorder.MeasuredSizes.Count - 1];
                Log.Comment(string.Format(invariant, "RasterizationScale {0}; in-tree StackLayout size: {1} x {2}; expected height {3}; ActualHeight {4}",
                    scale, inTree.Width, inTree.Height, roundedExtent, repeater.ActualHeight));
                Verify.IsLessThan(Math.Abs(inTree.Height - roundedExtent), 0.001, "In the tree the extent is rounded to the RasterizationScale.");
                Verify.AreEqual(60.0, inTree.Width);
                Verify.IsLessThan(Math.Abs(repeater.ActualHeight - roundedExtent), 0.001, "The repeater gets the rounded extent.");

                double placementTolerance = 0.5 / scale + 0.001;
                for (int i = 0; i < itemCount; i++)
                {
                    var element = (TextBlock)repeater.TryGetElement(i);
                    Verify.IsNotNull(element.XamlRoot);
                    Verify.AreEqual("Item #" + i, element.Text);
                    var offset = element.TransformToVisual(repeater).TransformPoint(new Point(0, 0));
                    Log.Comment(string.Format(invariant, "Item {0} Y: {1}", i, offset.Y));
                    Verify.IsLessThan(Math.Abs(offset.Y - i * (itemHeight + spacing)), placementTolerance, $"Item {i} is placed after the previous item and the spacing.");
                }
                Content = null;
            });
        }

        // Scenario: read the items of an ItemsRepeater's ObservableCollection through VirtualizingLayoutContext.GetItemAt in
        //           a custom layout, before and after an insert, and read one index past the end.
        // Expected: GetItemAt(i) returns the source's item i (the same object ItemsSourceView.GetAt returns) for every
        //           index and reflects the insert at the next measure; an index past the end fails without breaking the
        //           layout.
        // A failure means: custom layouts that size items from their data would read the wrong items.
        [TestMethod]
        [TestProperty("Description", "Verifies VirtualizingLayoutContext.GetItemAt in an ItemsRepeater returns the items source's items, follows inserts and rejects an index past the end.")]
        public void VerifyRepeaterLayoutContextGetItemAtReturnsSourceItems()
        {
            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<LayoutContextItem>(Enumerable.Range(0, 4).Select(i => new LayoutContextItem(i)));
                var probe = new ProbeVirtualizingLayout();
                List<object> snapshot = null;
                int itemCount = -1;
                int pastEndHResult = 0;
                probe.MeasureProbe = (context) =>
                {
                    itemCount = context.ItemCount;
                    snapshot = Enumerable.Range(0, context.ItemCount).Select(i => context.GetItemAt(i)).ToList();
                    pastEndHResult = CaptureHResult(() => context.GetItemAt(context.ItemCount));
                };
                var repeater = new ItemsRepeater() {
                    ItemsSource = items,
                    ItemTemplate = GetDataTemplate("<Border Height='10'/>"),
                    Layout = probe,
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                Verify.AreEqual(4, itemCount);
                Verify.AreEqual(4, snapshot.Count);
                for (int i = 0; i < 4; i++)
                {
                    Verify.AreSame(items[i], snapshot[i], $"GetItemAt({i}) is the source's item.");
                    Verify.AreSame(repeater.ItemsSourceView.GetAt(i), snapshot[i]);
                }
                Log.Comment($"GetItemAt(ItemCount): HResult=0x{pastEndHResult:X8}");
                Verify.AreNotEqual(0, pastEndHResult, "GetItemAt past the end fails.");
                // The items' measured heights are used because layout rounding at non-100% display scales changes the 10px height.
                double measuredHeight = 0;
                for (int i = 0; i < 4; i++)
                {
                    var element = repeater.TryGetElement(i);
                    Verify.IsNotNull(element, $"Item {i} is realized.");
                    Verify.IsGreaterThan(element.DesiredSize.Height, 0.0, $"Item {i} was measured.");
                    measuredHeight += element.DesiredSize.Height;
                }
                Verify.IsLessThan(Math.Abs(measuredHeight - repeater.ActualHeight), 1.0 / repeater.XamlRoot.RasterizationScale + 0.001, "The layout still measured every item.");

                var inserted = new LayoutContextItem(100);
                items.Insert(1, inserted);
                Content.UpdateLayout();

                Verify.AreEqual(5, itemCount);
                Verify.AreSame(items[0], snapshot[0]);
                Verify.AreSame(inserted, snapshot[1], "The inserted item is read at its index.");
                for (int i = 2; i < 5; i++)
                {
                    Verify.AreSame(items[i], snapshot[i], $"Item {i} moved down.");
                    Verify.AreEqual(i - 1, ((LayoutContextItem)snapshot[i]).Value);
                }
                Content = null;
            });
        }

        // Scenario: in a custom NonVirtualizingLayout hosted by an ItemsRepeater, walk NonVirtualizingLayoutContext.Children
        //           through its native IIterator: GetMany with 0, 2 and more than the remaining items, then past the end.
        // Expected: GetMany(0) returns nothing and does not advance; the batches return the children in order (the same
        //           elements as Children[i]); at the end GetMany returns 0, HasCurrent is false and MoveNext/Current fail
        //           with E_BOUNDS. The layout still lays out all children.
        // A failure means: native consumers enumerating a layout's children in batches would get missing, repeated or
        //                  out-of-range elements.
        [TestMethod]
        [TestProperty("Description", "Verifies the IIterator of NonVirtualizingLayoutContext.Children in an ItemsRepeater: GetMany batching and E_BOUNDS past the end.")]
        public void VerifyNonVirtualizingLayoutChildrenIteratorBatchesAndBounds()
        {
            RunOnUIThread.Execute(() =>
            {
                var layout = new ChildrenProbeNonVirtualizingLayout();
                bool probed = false;
                layout.Probe = (children) =>
                {
                    if (probed)
                    {
                        return;
                    }
                    probed = true;

                    Verify.AreEqual(5, children.Count);
                    var expected = Enumerable.Range(0, 5).Select(i => children[i]).ToList();
                    IntPtr iterator = NativeIterator.First(children);
                    try
                    {
                        var batch = new List<UIElement>();
                        Verify.AreEqual(0, NativeIterator.GetMany(iterator, 0, batch, out int hr), "GetMany(0)");
                        Verify.AreEqual(0, hr);
                        Verify.AreSame(expected[0], NativeIterator.Current<UIElement>(iterator, out hr), "GetMany(0) does not advance.");
                        Verify.AreEqual(0, hr);

                        Verify.AreEqual(2, NativeIterator.GetMany(iterator, 2, batch, out hr), "GetMany(2)");
                        Verify.AreEqual(0, hr);
                        Verify.AreSame(expected[0], batch[0]);
                        Verify.AreSame(expected[1], batch[1]);

                        batch.Clear();
                        Verify.AreEqual(3, NativeIterator.GetMany(iterator, 10, batch, out hr), "GetMany(10) returns the remaining children.");
                        Verify.AreEqual(0, hr);
                        for (int i = 0; i < 3; i++)
                        {
                            Verify.AreSame(expected[i + 2], batch[i]);
                        }

                        batch.Clear();
                        Verify.AreEqual(0, NativeIterator.GetMany(iterator, 1, batch, out hr), "GetMany at the end.");
                        Verify.AreEqual(0, hr);
                        Verify.IsFalse(NativeIterator.HasCurrent(iterator), "HasCurrent at the end.");
                        Verify.AreEqual(E_BOUNDS, NativeIterator.MoveNext(iterator, out _), "MoveNext at the end.");
                        Verify.IsNull(NativeIterator.Current<UIElement>(iterator, out hr), "Current at the end.");
                        Verify.AreEqual(E_BOUNDS, hr);
                    }
                    finally
                    {
                        global::System.Runtime.InteropServices.Marshal.Release(iterator);
                    }
                };

                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 5).ToList(),
                    ItemTemplate = GetDataTemplate("<Border Height='20' Width='40'/>"),
                    Layout = layout,
                    VerticalAlignment = VerticalAlignment.Top
                };
                Content = repeater;
                Content.UpdateLayout();

                Verify.IsTrue(probed, "The layout was measured.");
                Verify.AreEqual(100.0, repeater.ActualHeight, "The layout measured all five children.");
                for (int i = 0; i < 5; i++)
                {
                    var offset = repeater.TryGetElement(i).TransformToVisual(repeater).TransformPoint(new Point(0, 0));
                    Verify.AreEqual(20.0 * i, offset.Y);
                }
                Content = null;
            });
        }

        // Scenario: keep the VirtualizingLayoutContext of a custom virtualizing layout and the NonVirtualizingLayoutContext
        //           of a custom non-virtualizing layout, then remove both ItemsRepeaters and let them be collected.
        // Expected: while the repeaters live, the contexts return the state the layouts stored; after the repeaters are
        //           collected, reading LayoutState from the kept contexts returns null instead of failing.
        // A failure means: a layout that outlives its ItemsRepeater (for example shared or cached by the app) could crash
        //                  or see another repeater's state.
        [TestMethod]
        [TestProperty("Description", "Verifies layout contexts kept by layouts return a null LayoutState once their ItemsRepeater has been collected.")]
        public void VerifyLayoutContextsReportNoStateAfterRepeaterIsCollected()
        {
            ContextCapturingVirtualizingLayout virtualizingLayout = null;
            ContextCapturingNonVirtualizingLayout nonVirtualizingLayout = null;
            WeakReference virtualizingRepeaterRef = null;
            WeakReference nonVirtualizingRepeaterRef = null;
            var nativeRepeaterRefs = new List<NativeWeakReference>();

            RunOnUIThread.Execute(() =>
            {
                virtualizingLayout = new ContextCapturingVirtualizingLayout();
                nonVirtualizingLayout = new ContextCapturingNonVirtualizingLayout();
                var panel = new StackPanel();
                foreach (Layout layout in new Layout[] { virtualizingLayout, nonVirtualizingLayout })
                {
                    var repeater = new ItemsRepeater() {
                        ItemsSource = Enumerable.Range(0, 3).ToList(),
                        ItemTemplate = GetDataTemplate("<Border Height='10' Width='10'/>"),
                        Layout = layout
                    };
                    panel.Children.Add(repeater);
                    nativeRepeaterRefs.Add(new NativeWeakReference(repeater));
                    if (layout == virtualizingLayout)
                    {
                        virtualizingRepeaterRef = new WeakReference(repeater);
                    }
                    else
                    {
                        nonVirtualizingRepeaterRef = new WeakReference(repeater);
                    }
                }
                Content = panel;
                Content.UpdateLayout();

                Verify.IsNotNull(virtualizingLayout.Context);
                Verify.IsNotNull(nonVirtualizingLayout.Context);
                Verify.AreSame(virtualizingLayout.State, virtualizingLayout.Context.LayoutState, "The virtualizing context returns the stored state.");
                Verify.AreSame(nonVirtualizingLayout.State, nonVirtualizingLayout.Context.LayoutState, "The non-virtualizing context returns the stored state.");
            });

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Content = null);
            IdleSynchronizer.Wait();

            // The contexts look at the native repeaters, so wait until those are gone and not only their C# wrappers. A GC while
            // the repeaters are still in the tree collects the wrappers early, and then nothing has released the native tree yet.
            bool AreNativeRepeatersAlive()
            {
                bool alive = false;
                RunOnUIThread.Execute(() => alive = nativeRepeaterRefs.Any(repeaterRef => repeaterRef.IsAlive));
                return alive;
            }

            for (int i = 0; i < 10 && (virtualizingRepeaterRef.IsAlive || nonVirtualizingRepeaterRef.IsAlive || AreNativeRepeatersAlive()); i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }

            Verify.IsFalse(virtualizingRepeaterRef.IsAlive, "The ItemsRepeater with the virtualizing layout was collected.");
            Verify.IsFalse(nonVirtualizingRepeaterRef.IsAlive, "The ItemsRepeater with the non-virtualizing layout was collected.");
            Verify.IsFalse(AreNativeRepeatersAlive(), "The native ItemsRepeaters were destroyed.");
            RunOnUIThread.Execute(() => nativeRepeaterRefs.ForEach(repeaterRef => repeaterRef.Dispose()));

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(virtualizingLayout.Context.LayoutState, "The virtualizing context has no state without its ItemsRepeater.");
                Verify.IsNull(nonVirtualizingLayout.Context.LayoutState, "The non-virtualizing context has no state without its ItemsRepeater.");
            });
        }

        // Scenario: initialize a custom non-virtualizing layout with an app-defined VirtualizingLayoutContext (the layout
        //           receives the context's non-virtualizing adapter), then drop the app context and let it be collected.
        // Expected: two layouts initialized with the same app context get the same NonVirtualizingLayoutContext adapter;
        //           after the app context is collected, reading LayoutState from the adapter kept by the layout returns
        //           null instead of failing.
        //           LayoutState is not read or written while the app context lives: the adapter forwards to the context,
        //           which ignores the app's LayoutStateCore override (product concern PC-CONTEXT-PROPERTY-OVERRIDES).
        // A failure means: a non-virtualizing layout that outlives the virtualizing context it was initialized with could
        //                  crash or read stale state.
        [TestMethod]
        [TestProperty("Description", "Verifies the non-virtualizing adapter of an app-defined VirtualizingLayoutContext returns a null LayoutState once that context has been collected.")]
        public void VerifyNonVirtualizingAdapterReportsNoStateAfterAppContextIsCollected()
        {
            AdapterCapturingNonVirtualizingLayout layout = null;
            AdapterCapturingNonVirtualizingLayout secondLayout = null;
            WeakReference appContextRef = null;
            Exception initializeException = null;

            RunOnUIThread.Execute(() =>
            {
                layout = new AdapterCapturingNonVirtualizingLayout();
                secondLayout = new AdapterCapturingNonVirtualizingLayout();
                try
                {
                    appContextRef = InitializeWithAppVirtualizingContext(layout, secondLayout);
                }
                catch (Exception e)
                {
                    initializeException = e;
                }
            });

            Verify.IsNull(initializeException, "InitializeForContext with an app-defined VirtualizingLayoutContext succeeds: " + initializeException?.Message);
            Verify.IsNotNull(layout.Context, "The layout received a non-virtualizing context.");
            Verify.AreSame(layout.Context, secondLayout.Context, "Both layouts received the context's one non-virtualizing adapter.");

            IdleSynchronizer.Wait();
            for (int i = 0; i < 10 && appContextRef.IsAlive; i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }

            Verify.IsFalse(appContextRef.IsAlive, "The app-defined VirtualizingLayoutContext was collected.");

            object stateAfterCollection = null;
            Exception readException = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    stateAfterCollection = layout.Context.LayoutState;
                }
                catch (Exception e)
                {
                    readException = e;
                }
            });

            Verify.IsNull(readException, "Reading LayoutState from the adapter does not fail: " + readException?.Message);
            Verify.IsNull(stateAfterCollection, "The adapter has no state without its virtualizing context.");
        }

        // Kept out of the caller so that no local keeps the app context alive.
        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private static WeakReference InitializeWithAppVirtualizingContext(AdapterCapturingNonVirtualizingLayout layout, AdapterCapturingNonVirtualizingLayout secondLayout)
        {
            var appContext = new CustomVirtualizingLayoutContext(0);
            layout.InitializeForContext(appContext);
            secondLayout.InitializeForContext(appContext);
            return new WeakReference(appContext);
        }

        private partial class AdapterCapturingNonVirtualizingLayout : NonVirtualizingLayout
        {
            public NonVirtualizingLayoutContext Context { get; private set; }

            protected override void InitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                Context = context;
            }

            protected override void UninitializeForContextCore(NonVirtualizingLayoutContext context)
            {
            }
        }

        // The item log index and layout anchor info hooks are only implemented in DBG builds.
        private static bool IsRepeaterDebugBuild()
        {
            global::Microsoft.UI.Private.Controls.RepeaterTestHooks.SetLogItemIndex(int.MaxValue);
            bool isDebugBuild = global::Microsoft.UI.Private.Controls.RepeaterTestHooks.GetLogItemIndex() == int.MaxValue;
            global::Microsoft.UI.Private.Controls.RepeaterTestHooks.SetLogItemIndex(-1);
            return isDebugBuild;
        }

        private sealed partial class LayoutContextItem
        {
            public LayoutContextItem(int value)
            {
                Value = value;
            }

            public int Value { get; }

            public override string ToString()
            {
                return "Item " + Value;
            }
        }

        private partial class UninitializeBeforeInitializeLayout : VirtualizingLayout
        {
            private readonly VirtualizingLayout _inner;
            private readonly Func<object> _seed;

            public UninitializeBeforeInitializeLayout(VirtualizingLayout inner, Func<object> seed)
            {
                _inner = inner;
                _seed = seed;
            }

            public object SeededState { get; private set; }
            public int UninitializeHResult { get; private set; } = -1;
            public object StateAfterUninitialize { get; private set; }
            public object StateAfterInitialize { get; private set; }
            public int UninitializeCount { get; private set; }

            protected override void InitializeForContextCore(VirtualizingLayoutContext context)
            {
                SeededState = _seed();
                context.LayoutState = SeededState;
                UninitializeHResult = CaptureHResult(() => _inner.UninitializeForContext(context));
                StateAfterUninitialize = context.LayoutState;
                _inner.InitializeForContext(context);
                StateAfterInitialize = context.LayoutState;
            }

            protected override void UninitializeForContextCore(VirtualizingLayoutContext context)
            {
                UninitializeCount++;
                _inner.UninitializeForContext(context);
            }

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                return _inner.Measure(context, availableSize);
            }

            protected override Size ArrangeOverride(VirtualizingLayoutContext context, Size finalSize)
            {
                return _inner.Arrange(context, finalSize);
            }
        }

        private partial class ChildrenProbeNonVirtualizingLayout : NonVirtualizingLayout
        {
            public Action<IReadOnlyList<UIElement>> Probe { get; set; }

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                var children = context.Children;
                Probe?.Invoke(children);
                double height = 0;
                foreach (var child in children)
                {
                    child.Measure(availableSize);
                    height += child.DesiredSize.Height;
                }
                return new Size(40, height);
            }

            protected override Size ArrangeOverride(NonVirtualizingLayoutContext context, Size finalSize)
            {
                double offset = 0;
                foreach (var child in context.Children)
                {
                    child.Arrange(new Rect(0, offset, finalSize.Width, child.DesiredSize.Height));
                    offset += child.DesiredSize.Height;
                }
                return finalSize;
            }
        }

        private partial class ContextCapturingVirtualizingLayout : ProbeVirtualizingLayout
        {
            public VirtualizingLayoutContext Context { get; private set; }
            public object State { get; } = new object();

            protected override void InitializeForContextCore(VirtualizingLayoutContext context)
            {
                Context = context;
                context.LayoutState = State;
            }

            protected override void UninitializeForContextCore(VirtualizingLayoutContext context)
            {
            }
        }

        private partial class ContextCapturingNonVirtualizingLayout : NonVirtualizingLayout
        {
            public NonVirtualizingLayoutContext Context { get; private set; }
            public object State { get; } = new object();

            protected override void InitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                Context = context;
                context.LayoutState = State;
            }

            protected override void UninitializeForContextCore(NonVirtualizingLayoutContext context)
            {
            }

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                foreach (var child in context.Children)
                {
                    child.Measure(availableSize);
                }
                return new Size(10, 10 * context.Children.Count);
            }

            protected override Size ArrangeOverride(NonVirtualizingLayoutContext context, Size finalSize)
            {
                double offset = 0;
                foreach (var child in context.Children)
                {
                    child.Arrange(new Rect(0, offset, 10, 10));
                    offset += 10;
                }
                return finalSize;
            }
        }

        // Forwards to another layout (through WrappingNonVirtualizingLayout) and records the size that layout returns from
        // each Measure.
        private partial class MeasureRecordingNonVirtualizingLayout : WrappingNonVirtualizingLayout
        {
            public MeasureRecordingNonVirtualizingLayout(Layout inner) : base(inner)
            {
            }

            public List<Size> MeasuredSizes { get; } = new List<Size>();

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                var size = base.MeasureOverride(context, availableSize);
                MeasuredSizes.Add(size);
                return size;
            }
        }
    }

    [Microsoft.UI.Xaml.Data.Bindable]
    public sealed partial class RepeaterEditableTextItem
    {
        public string Text { get; set; }
    }
}
