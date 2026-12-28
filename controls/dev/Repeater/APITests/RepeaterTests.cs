// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Linq;
using Windows.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Common;
using Microsoft.UI.Xaml.Media;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using System.Collections.ObjectModel;
using System.Threading;
using System.Collections.Generic;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.Mocks;
using System.Diagnostics;
using System.Runtime.InteropServices;
using Windows.Foundation;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    [TestClass]
    public partial class RepeaterTests : ApiTestBase
    {
        [TestMethod]
        public void ValidateElementToIndexMapping()
        {
            ItemsRepeater repeater = null;
            RunOnUIThread.Execute(() =>
            {
                var elementFactory = new RecyclingElementFactory();
                elementFactory.RecyclePool = new RecyclePool();
                elementFactory.Templates["Item"] = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                          <TextBlock Text='{Binding}' Height='50' />
                      </DataTemplate>");

                repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 10).Select(i => string.Format("Item #{0}", i)),
                    ItemTemplate = elementFactory,
                    // Default is StackLayout, so do not have to explicitly set.
                    // Layout = new StackLayout(),
                };

                Content = new ItemsRepeaterScrollHost() {
                    Width = 400,
                    Height = 800,
                    ScrollViewer = new ScrollViewer {
                        Content = repeater
                    }
                };

                Content.UpdateLayout();

                for (int i = 0; i < 10; i++)
                {
                    var element = repeater.TryGetElement(i);
                    Verify.IsNotNull(element);
                    Verify.AreEqual(string.Format("Item #{0}", i), ((TextBlock)element).Text);
                    Verify.AreEqual(i, repeater.GetElementIndex(element));
                }

                Verify.IsNull(repeater.TryGetElement(20));
            });
        }

        [TestMethod]
        public void ValidateRepeaterDefaults()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 10).Select(i => string.Format("Item #{0}", i)),
                };

                Content = new ItemsRepeaterScrollHost() {
                    Width = 400,
                    Height = 800,
                    ScrollViewer = new ScrollViewer {
                        Content = repeater
                    }
                };

                Content.UpdateLayout();

                for (int i = 0; i < 10; i++)
                {
                    var element = repeater.TryGetElement(i);
                    Verify.IsNotNull(element);
                    Verify.AreEqual(string.Format("Item #{0}", i), ((TextBlock)element).Text);
                    Verify.AreEqual(i, repeater.GetElementIndex(element));
                }

                Verify.IsNull(repeater.TryGetElement(20));
            });
        }

        // Scenario: set ItemsSource to null, a list, another list, back to null and to a new list.
        // Expected: ItemsSourceView is null when there is no source and otherwise exposes the current items in order.
        // A failure means: switching or clearing the items source could crash or leave the repeater showing stale data.
        [TestMethod]
        public void CanSetItemsSource()
        {
            // In bug 12042052, we crash when we set ItemsSource to null because we try to subscribe to
            // the DataSourceChanged event on a null instance.
            RunOnUIThread.Execute(() =>
            {
                {
                    var repeater = new ItemsRepeater();
                    repeater.ItemsSource = null;
                    Verify.IsNull(repeater.ItemsSourceView);
                    repeater.ItemsSource = Enumerable.Range(0, 5).Select(i => string.Format("Item #{0}", i));
                    Verify.IsNotNull(repeater.ItemsSourceView);
                    Verify.AreEqual(5, repeater.ItemsSourceView.Count);
                    Verify.AreEqual("Item #0", repeater.ItemsSourceView.GetAt(0));
                }

                {
                    var repeater = new ItemsRepeater();
                    repeater.ItemsSource = Enumerable.Range(0, 5).Select(i => string.Format("Item #{0}", i));
                    Verify.AreEqual("Item #4", repeater.ItemsSourceView.GetAt(4));
                    repeater.ItemsSource = Enumerable.Range(5, 5).Select(i => string.Format("Item #{0}", i));
                    Verify.AreEqual(5, repeater.ItemsSourceView.Count);
                    Verify.AreEqual("Item #5", repeater.ItemsSourceView.GetAt(0));
                    repeater.ItemsSource = null;
                    Verify.IsNull(repeater.ItemsSourceView);
                    repeater.ItemsSource = Enumerable.Range(10, 5).Select(i => string.Format("Item #{0}", i));
                    Verify.AreEqual("Item #10", repeater.ItemsSourceView.GetAt(0));
                    repeater.ItemsSource = null;
                    Verify.IsNull(repeater.ItemsSourceView);
                }
            });
        }

        [TestMethod]
        public void ValidateGetSetItemsSource()
        {
            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater repeater = new ItemsRepeater();
                var dataSource = new ItemsSourceView(Enumerable.Range(0, 10).Select(i => string.Format("Item #{0}", i)));
                repeater.SetValue(ItemsRepeater.ItemsSourceProperty, dataSource);
                Verify.AreSame(dataSource, repeater.GetValue(ItemsRepeater.ItemsSourceProperty) as ItemsSourceView);
                Verify.AreSame(dataSource, repeater.ItemsSourceView);
            });
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // Disabled until we have a fix for https://github.com/microsoft/CsWinRT/issues/430
        public void ValidateNullItemsSource()
        {
            RunOnUIThread.Execute(() =>
            {
                string errorMessage = string.Empty;
                ItemsRepeater repeater = new ItemsRepeater();
                try
                {
                    repeater.GetOrCreateElement(0);
                }
                catch (COMException e)
                {
                    errorMessage = e.Message;
                }
                //Make sure that we threw E_FAIL
                string expectedErrorMessage = "ItemSource doesn't have a value";
                Log.Comment($"Expected error message: '{expectedErrorMessage}'");
                Log.Comment($"Actual error message: '{errorMessage}'");
                Verify.IsTrue(errorMessage.Contains(expectedErrorMessage));
            });
        }


        [TestMethod]
        public void VerifyClearingItemsSourceClearsElements()
        {
            var data = new ObservableCollection<string>(Enumerable.Range(0, 4).Select(i => "Item #" + i));
            var mapping = (List<ContentControl>)null;

            RunOnUIThread.Execute(() =>
            {
                mapping = Enumerable.Range(0, data.Count).Select(i => new ContentControl { Width = 40, Height = 40 }).ToList();

                var dataSource = MockItemsSource.CreateDataSource(data, supportsUniqueIds: false);
                var elementFactory = MockElementFactory.CreateElementFactory(mapping);
                ItemsRepeater repeater = new ItemsRepeater();
                repeater.ItemsSource = dataSource;
                repeater.ItemTemplate = elementFactory;
                // This was an issue only for NonVirtualizing layouts
                repeater.Layout = new MyCustomNonVirtualizingStackLayout();
                Content = repeater;
                Content.UpdateLayout();

                repeater.ItemsSource = null;
            });

            foreach (var item in mapping)
            {
                Verify.IsNull(item.Parent);
            }
        }

        [TestMethod]
        public void ValidateGetSetBackground()
        {
            RunOnUIThread.Execute(() =>
            {
                ItemsRepeater repeater = new ItemsRepeater();
                var redBrush = new SolidColorBrush(Microsoft.UI.Colors.Red);
                repeater.SetValue(ItemsRepeater.BackgroundProperty, redBrush);
                Verify.AreSame(redBrush, repeater.GetValue(ItemsRepeater.BackgroundProperty) as Brush);
                Verify.AreSame(redBrush, repeater.Background);

                var blueBrush = new SolidColorBrush(Microsoft.UI.Colors.Blue);
                repeater.Background = blueBrush;
                Verify.AreSame(blueBrush, repeater.Background);
            });
        }

        //[TestMethod] 24022837
        public void VerifyCurrentAnchor()
        {
            if (PlatformConfiguration.IsDebugBuildConfiguration())
            {
                // Test is failing in chk configuration due to:
                // Bug #1726 Test Failure: RepeaterTests.VerifyCurrentAnchor
                Log.Warning("Skipping test for Debug builds.");
                return;
            }

            ItemsRepeater rootRepeater = null;
            ScrollViewer scrollViewer = null;
            ItemsRepeaterScrollHost scrollhost = null;
            ManualResetEvent viewChanged = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                scrollhost = (ItemsRepeaterScrollHost)XamlReader.Load(
                  @"<controls:ItemsRepeaterScrollHost Width='400' Height='600'
                     xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                     xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                     xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                    <controls:ItemsRepeaterScrollHost.Resources>
                        <DataTemplate x:Key='ItemTemplate' >
                            <TextBlock Text='{Binding}' Height='50'/>
                        </DataTemplate>
                    </controls:ItemsRepeaterScrollHost.Resources>
                    <ScrollViewer x:Name='scrollviewer'>
                        <controls:ItemsRepeater x:Name='rootRepeater' ItemTemplate='{StaticResource ItemTemplate}' VerticalCacheLength='0' />
                    </ScrollViewer>
                </controls:ItemsRepeaterScrollHost>");

                rootRepeater = (ItemsRepeater)scrollhost.FindName("rootRepeater");
                scrollViewer = (ScrollViewer)scrollhost.FindName("scrollviewer");
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    if (!args.IsIntermediate)
                    {
                        viewChanged.Set();
                    }
                };

                rootRepeater.ItemsSource = Enumerable.Range(0, 500);
                Content = scrollhost;
            });

            // scroll down several times and validate current anchor
            for (int i = 1; i < 10; i++)
            {
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer.ChangeView(null, i * 200, null);
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS));
                viewChanged.Reset();
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(i * 200, scrollViewer.VerticalOffset);
                    var anchor = scrollViewer.CurrentAnchor;
                    var anchorIndex = rootRepeater.GetElementIndex(anchor);
                    Log.Comment("CurrentAnchor: " + anchorIndex);
                    Verify.AreEqual(i * 4, anchorIndex);
                });
            }
        }

        // Ensure that scrolling a nested repeater works when the
        // Itemtemplates are data templates.
        [TestMethod]
        public void NestedRepeaterWithDataTemplateScenario()
        {
            NestedRepeaterWithDataTemplateScenario(disableAnimation: true);
            NestedRepeaterWithDataTemplateScenario(disableAnimation: false);
        }

        [TestMethod]
        public void VerifyFocusedItemIsRecycledOnCollectionReset()
        {
            List<Layout> layouts = new List<Layout>();
            RunOnUIThread.Execute(() =>
            {
                layouts.Add(new MyCustomNonVirtualizingStackLayout());
                layouts.Add(new StackLayout());
            });

            foreach (var layout in layouts)
            {
                List<string> items = new List<string> { "item0", "item1", "item2", "item3", "item4", "item5", "item6", "item7", "item8", "item9" };
                const int targetIndex = 4;
                string targetItem = items[targetIndex];
                ItemsRepeater repeater = null;

                RunOnUIThread.Execute(() =>
                {
                    repeater = new ItemsRepeater() {
                        ItemsSource = items,
                        ItemTemplate = CreateDataTemplateWithContent(@"<Button Content='{Binding}'/>"),
                        Layout = layout
                    };
                    Content = repeater;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Setting Focus on item " + targetIndex);
                    Button toFocus = (Button)repeater.TryGetElement(targetIndex);
                    Verify.AreEqual(targetItem, toFocus.Content as string);
                    toFocus.Focus(FocusState.Keyboard);
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Removing focused element from collection");
                    items.Remove(targetItem);

                    Log.Comment("Reset the collection with an empty list");
                    repeater.ItemsSource = new List<string>();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Verify new elements");
                    for (int i = 0; i < items.Count; i++)
                    {
                        Button currentButton = (Button)repeater.TryGetElement(i);
                        Verify.IsNull(currentButton);
                    }
                });
            }
        }

        private DataTemplate CreateDataTemplateWithContent(string content)
        {
            return (DataTemplate)XamlReader.Load(@"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" + content + @"</DataTemplate>");
        }

        private void NestedRepeaterWithDataTemplateScenario(bool disableAnimation)
        {
            if (!disableAnimation)
            {
                Log.Warning("This test is showing consistent issues with not scrolling enough, tracked by microsoft-ui-xaml#779");
                return;
            }

            // Example of how to include debug tracing in an ApiTests.ItemsRepeater test's output.
            // using (PrivateLoggingHelper privateLoggingHelper = new PrivateLoggingHelper("ItemsRepeater"))
            // {
            ItemsRepeater rootRepeater = null;
            ScrollViewer scrollViewer = null;
            ManualResetEvent viewChanged = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                var anchorProvider = (ItemsRepeaterScrollHost)XamlReader.Load(
                    @"<controls:ItemsRepeaterScrollHost Width='400' Height='600'
                        xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                    <controls:ItemsRepeaterScrollHost.Resources>
                        <DataTemplate x:Key='ItemTemplate' >
                            <TextBlock Text='{Binding}' />
                        </DataTemplate>
                        <DataTemplate x:Key='GroupTemplate'>
                            <StackPanel>
                                <TextBlock Text='{Binding}' />
                                <controls:ItemsRepeater ItemTemplate='{StaticResource ItemTemplate}' ItemsSource='{Binding}' VerticalCacheLength='0'/>
                            </StackPanel>
                        </DataTemplate>
                    </controls:ItemsRepeaterScrollHost.Resources>
                    <ScrollViewer x:Name='scrollviewer'>
                        <controls:ItemsRepeater x:Name='rootRepeater' ItemTemplate='{StaticResource GroupTemplate}' VerticalCacheLength='0' />
                    </ScrollViewer>
                </controls:ItemsRepeaterScrollHost>");

                rootRepeater = (ItemsRepeater)anchorProvider.FindName("rootRepeater");
                rootRepeater.SizeChanged += (sender, args) =>
                {
                    Log.Comment($"SizeChanged: Size=({rootRepeater.ActualWidth} x {rootRepeater.ActualHeight})");
                };

                scrollViewer = (ScrollViewer)anchorProvider.FindName("scrollviewer");
                scrollViewer.ViewChanging += (sender, args) =>
                {
                    Log.Comment($"ViewChanging: Next VerticalOffset={args.NextView.VerticalOffset}, Final VerticalOffset={args.FinalView.VerticalOffset}");
                };
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    Log.Comment($"ViewChanged: VerticalOffset={scrollViewer.VerticalOffset}, IsIntermediate={args.IsIntermediate}");

                    if (!args.IsIntermediate)
                    {
                        viewChanged.Set();
                    }
                };

                var itemsSource = new ObservableCollection<ObservableCollection<int>>();
                for (int i = 0; i < 100; i++)
                {
                    itemsSource.Add(new ObservableCollection<int>(Enumerable.Range(0, 5)));
                };

                rootRepeater.ItemsSource = itemsSource;
                Content = anchorProvider;
            });

            // scroll down several times to cause recycling of elements
            for (int i = 1; i < 10; i++)
            {
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"Size=({rootRepeater.ActualWidth} x {rootRepeater.ActualHeight})");
                    Log.Comment($"ChangeView(VerticalOffset={i * 200})");
                    scrollViewer.ChangeView(null, i * 200, null, disableAnimation);
                });

                Log.Comment("Waiting for view change completion...");
                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS));
                viewChanged.Reset();
                Log.Comment("View change completed");

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(i * 200, scrollViewer.VerticalOffset);
                });
            }
            // }
        }

        // ScrollViewer scrolls vertically, but there is an inner
        // repeater which flows horizontally which needs corrections to be handled.
        //[TestMethod] 24022837
        public void VerifyCorrectionsInNonScrollableDirection()
        {
            ItemsRepeater rootRepeater = null;
            ScrollViewer scrollViewer = null;
            ItemsRepeaterScrollHost scrollhost = null;
            ManualResetEvent viewChanged = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                scrollhost = (ItemsRepeaterScrollHost)XamlReader.Load(
                  @"<controls:ItemsRepeaterScrollHost Width='400' Height='600'
                     xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                     xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                     xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                    <ScrollViewer Width='400' Height='400' x:Name='scrollviewer'>
                        <controls:ItemsRepeater x:Name='repeater'>
                            <DataTemplate>
                                <StackPanel>
                                    <controls:ItemsRepeater ItemsSource='{Binding}'>
                                        <controls:ItemsRepeater.Layout>
                                            <controls:StackLayout Orientation='Horizontal' />
                                        </controls:ItemsRepeater.Layout>
                                    </controls:ItemsRepeater>
                                </StackPanel>
                            </DataTemplate>
                        </controls:ItemsRepeater>
                    </ScrollViewer>
                </controls:ItemsRepeaterScrollHost>");

                rootRepeater = (ItemsRepeater)scrollhost.FindName("repeater");
                scrollViewer = (ScrollViewer)scrollhost.FindName("scrollviewer");
                scrollViewer.ViewChanged += (sender, args) =>
                {
                    if (!args.IsIntermediate)
                    {
                        viewChanged.Set();
                    }
                };

                List<List<int>> items = new List<List<int>>();
                for (int i = 0; i < 100; i++)
                {
                    items.Add(Enumerable.Range(0, 4).ToList());
                }
                rootRepeater.ItemsSource = items;
                Content = scrollhost;
            });

            // scroll down several times and validate no crash
            for (int i = 1; i < 5; i++)
            {
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    scrollViewer.ChangeView(null, i * 200, null);
                });

                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS));
                viewChanged.Reset();
            }
        }


        [TestMethod]
        public void VerifyStoreScenarioCache()
        {
            ItemsRepeater rootRepeater = null;
            RunOnUIThread.Execute(() =>
            {
                var scrollhost = (ItemsRepeaterScrollHost)XamlReader.Load(
                  @" <controls:ItemsRepeaterScrollHost Width='400' Height='200'
                        xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                        <controls:ItemsRepeaterScrollHost.Resources>
                            <DataTemplate x:Key='ItemTemplate' >
                                <TextBlock Text='{Binding}' Height='100' Width='100'/>
                            </DataTemplate>
                            <DataTemplate x:Key='GroupTemplate'>
                                <StackPanel>
                                    <TextBlock Text='{Binding}' />
                                    <controls:ItemsRepeaterScrollHost>
                                        <ScrollViewer HorizontalScrollMode='Enabled' VerticalScrollMode='Disabled' HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Hidden'>
                                            <controls:ItemsRepeater ItemTemplate='{StaticResource ItemTemplate}' ItemsSource='{Binding}'>
                                                <controls:ItemsRepeater.Layout>
                                                    <controls:StackLayout Orientation='Horizontal' />
                                                </controls:ItemsRepeater.Layout>
                                            </controls:ItemsRepeater>
                                        </ScrollViewer>
                                    </controls:ItemsRepeaterScrollHost>
                                </StackPanel>
                            </DataTemplate>
                        </controls:ItemsRepeaterScrollHost.Resources>
                        <ScrollViewer x:Name='scrollviewer'>
                            <controls:ItemsRepeater x:Name='rootRepeater' ItemTemplate='{StaticResource GroupTemplate}'/>
                        </ScrollViewer>
                    </controls:ItemsRepeaterScrollHost>");

                rootRepeater = (ItemsRepeater)scrollhost.FindName("rootRepeater");

                List<List<int>> items = new List<List<int>>();
                for (int i = 0; i < 100; i++)
                {
                    items.Add(Enumerable.Range(0, 4).ToList());
                }
                rootRepeater.ItemsSource = items;
                Content = scrollhost;
            });

            IdleSynchronizer.Wait();

            // Verify that first items outside the visible range but in the realized range
            // for the inner of the nested repeaters are realized.
            RunOnUIThread.Execute(() =>
            {
                // Group2 will be outside the visible range but within the realized range.
                var group2 = rootRepeater.TryGetElement(2) as StackPanel;
                Verify.IsNotNull(group2);

                var group2Repeater = ((ItemsRepeaterScrollHost)group2.Children[1]).ScrollViewer.Content as ItemsRepeater;
                Verify.IsNotNull(group2Repeater);

                Verify.IsNotNull(group2Repeater.TryGetElement(0));
            });
        }


        [TestMethod]
        public void VerifyUIElementsInItemsSource()
        {
            ItemsRepeater repeater = null;
            RunOnUIThread.Execute(() =>
            {
                var scrollhost = (ItemsRepeaterScrollHost)XamlReader.Load(
                  @"<controls:ItemsRepeaterScrollHost
                     xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                     xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                     xmlns:local='using:MUXControlsTestApp.Samples'
                     xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                        <ScrollViewer>
                            <controls:ItemsRepeater x:Name='repeater'>
                                <controls:ItemsRepeater.ItemsSource>
                                    <local:UICollection>
                                        <Button>0</Button>
                                        <Button>1</Button>
                                        <Button>2</Button>
                                        <Button>3</Button>
                                        <Button>4</Button>
                                        <Button>5</Button>
                                        <Button>6</Button>
                                        <Button>7</Button>
                                        <Button>8</Button>
                                        <Button>9</Button>
                                    </local:UICollection>
                                </controls:ItemsRepeater.ItemsSource>
                            </controls:ItemsRepeater>
                        </ScrollViewer>
                    </controls:ItemsRepeaterScrollHost>");

                repeater = (ItemsRepeater)scrollhost.FindName("repeater");
                Content = scrollhost;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                for (int i = 0; i < 10; i++)
                {
                    var element = repeater.TryGetElement(i) as Button;
                    Verify.AreEqual(i.ToString(), element.Content);
                }
            });
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // Task 32541584: Failing test: RepeaterTests.VerifyRepeaterDoesNotLeakItemContainers
        public void VerifyRepeaterDoesNotLeakItemContainers()
        {
            ObservableCollection<int> items = new ObservableCollection<int>();
            for (int i = 0; i < 10; i++)
            {
                items.Add(i);
            }

            ItemsRepeater repeater = null;

            RunOnUIThread.Execute(() =>
            {
                var template = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                    + "xmlns:local='using:MUXControlsTestApp.Samples'>"
                    + "<local:DisposableUserControl Number='{Binding}'/>"
                    + "</DataTemplate>");
                Verify.IsNotNull(template);
                Verify.AreEqual(0, MUXControlsTestApp.Samples.DisposableUserControl.OpenItems, "Verify we start with 0 DisposableUserControl");

                repeater = new ItemsRepeater() {
                    ItemsSource = items,
                    ItemTemplate = template,
                    VerticalAlignment = VerticalAlignment.Top,
                    HorizontalAlignment = HorizontalAlignment.Left
                };

                Content = repeater;

            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {

                Verify.IsGreaterThanOrEqual(MUXControlsTestApp.Samples.DisposableUserControl.OpenItems, 10, "Verify we created at least 10 DisposableUserControl");

                // Clear out the repeater and make sure everything gets cleaned up.
                Content = null;
                repeater = null;
            });

            IdleSynchronizer.Wait();

            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();

            Verify.AreEqual(0, MUXControlsTestApp.Samples.DisposableUserControl.OpenItems, "Verify we cleaned up all the DisposableUserControl that were created");
        }

        [TestMethod]
        public void BringIntoViewOfExistingItemsDoesNotChangeScrollOffset()
        {
            ScrollViewer scrollViewer = null;
            ItemsRepeater repeater = null;
            AutoResetEvent scrollViewerScrolledEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater();
                repeater.ItemsSource = Enumerable.Range(0, 100).Select(x => x.ToString()).ToList();

                scrollViewer = new ScrollViewer() {
                    Content = repeater,
                    MaxHeight = 400,
                    MaxWidth = 200
                };


                Content = scrollViewer;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Scroll to end");
                scrollViewer.ViewChanged += (object sender, ScrollViewerViewChangedEventArgs e) =>
                {
                    if (!e.IsIntermediate)
                    {
                        Log.Comment("ScrollViewer scrolling finished");
                        scrollViewerScrolledEvent.Set();
                    }
                };
                scrollViewer.ChangeView(null, repeater.ActualHeight, null);
                scrollViewer.UpdateLayout();
            });

            Log.Comment("Wait for scrolling");
            if (Debugger.IsAttached)
            {
                scrollViewerScrolledEvent.WaitOne();
            }
            else
            {
                if (!scrollViewerScrolledEvent.WaitOne(TimeSpan.FromMilliseconds(5000)))
                {
                    throw new Exception("Timeout expiration in WaitForEvent.");
                }
            }

            IdleSynchronizer.Wait();

            double endOfScrollOffset = 0;
            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Determine scrolled offset");
                endOfScrollOffset = scrollViewer.VerticalOffset;
                // Idea: we might not have scrolled to the end, however we should at least have moved so much that the end is not too far away
                Verify.IsTrue(Math.Abs(endOfScrollOffset - repeater.ActualHeight) < 500, $"We should at least have scrolled some amount. " +
                    $"ScrollOffset:{endOfScrollOffset} Repeater height: {repeater.ActualHeight}");

                var lastItem = repeater.GetOrCreateElement(99);
                lastItem.UpdateLayout();
                Log.Comment("Bring last element into view");
                lastItem.StartBringIntoView();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Verify position did not change");
                Verify.IsTrue(Math.Abs(endOfScrollOffset - scrollViewer.VerticalOffset) < 1);
            });
        }

        // Verifies that an ItemsRepeater using a DataTemplate can be garbage
        // collected after elements are recycled to the RecyclePool and the
        // repeater is removed from the tree. The recycling step is critical —
        // it creates the RecyclePool on the DataTemplate and populates it,
        // which forms the reference cycle that must be breakable by the tracker.
        [TestMethod]
        public void VerifyRepeaterWithRecycledElementsDoesNotLeak()
        {
            WeakReference repeaterWeakRef = null;
            var data = new ObservableCollection<string>(
                Enumerable.Range(0, 5).Select(i => string.Format("Item #{0}", i)));

            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater()
                {
                    ItemsSource = data,
                    ItemTemplate = CreateDataTemplateWithContent(@"<TextBlock Text='{Binding}' Height='50' />"),
                };
                repeaterWeakRef = new WeakReference(repeater);
                Content = repeater;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Verify elements are realized, then clear the data source to
                // force all elements into the RecyclePool on the DataTemplate.
                Verify.IsNotNull(repeaterWeakRef.Target);
                var repeater = (ItemsRepeater)repeaterWeakRef.Target;
                Verify.IsNotNull(repeater.TryGetElement(0), "Element 0 should be realized.");
                data.Clear();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Remove from tree. The RecyclePool now holds recycled elements
                // that reference the DataTemplate and the repeater (as owner).
                Content = null;
            });

            IdleSynchronizer.Wait();

            // Force GC — the tracker_ref on ItemTemplateWrapper's DataTemplate
            // makes the reference visible to the XAML reference tracker, which
            // detects the RecyclePool cycle and breaks it during collection.
            for (int i = 0; i < 5 && repeaterWeakRef.IsAlive; i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }

            Verify.IsFalse(repeaterWeakRef.IsAlive,
                "ItemsRepeater should be collected after recycling elements and removal.");
        }

        // Verifies that an ItemsRepeater using a RecyclingElementFactory (the
        // DataTemplateSelector equivalent) can be garbage collected after
        // elements are recycled and the repeater is removed from the tree.
        [TestMethod]
        public void VerifyRepeaterWithRecyclingElementFactoryDoesNotLeak()
        {
            WeakReference repeaterWeakRef = null;
            var data = new ObservableCollection<int>(Enumerable.Range(0, 6));

            RunOnUIThread.Execute(() =>
            {
                var elementFactory = new RecyclingElementFactory()
                {
                    RecyclePool = new RecyclePool(),
                };
                elementFactory.Templates["even"] = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='even' Height='50' />
                    </DataTemplate>");
                elementFactory.Templates["odd"] = (DataTemplate)XamlReader.Load(
                    @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                        <TextBlock Text='odd' Height='50' />
                    </DataTemplate>");

                elementFactory.SelectTemplateKey +=
                    delegate (RecyclingElementFactory sender, SelectTemplateEventArgs args)
                    {
                        args.TemplateKey = ((int)args.DataContext % 2 == 0) ? "even" : "odd";
                    };

                var repeater = new ItemsRepeater()
                {
                    ItemsSource = data,
                    ItemTemplate = elementFactory,
                };
                repeaterWeakRef = new WeakReference(repeater);
                Content = repeater;
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                // Clear items to force elements into the RecyclePool, then remove.
                data.Clear();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });

            IdleSynchronizer.Wait();

            for (int i = 0; i < 5 && repeaterWeakRef.IsAlive; i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }

            Verify.IsFalse(repeaterWeakRef.IsAlive,
                "ItemsRepeater with RecyclingElementFactory should be collected after recycling and removal.");
        }

        // Scenario: create an ItemsRepeater, or a class derived from it, never add it to the tree, then drop it.
        // Expected: the native repeater is destroyed, not only its managed wrapper.
        // A failure for the derived class only means: the ItemsRepeater constructor takes a reference to the repeater
        //         that outlives the constructor. The outer object isn't set yet at that point, so the reference is added
        //         to the inner object, but later released on the outer one.
        [TestMethod]
        [TestProperty("Description", "Verifies that dropping an ItemsRepeater that was never shown destroys the native object, also for a derived class.")]
        public void VerifyNativeRepeaterIsDestroyedWhenNeverShown()
        {
            VerifyNativeRepeaterIsDestroyed(useDerivedRepeater: false, show: false);
            VerifyNativeRepeaterIsDestroyed(useDerivedRepeater: true, show: false);
        }

        // Scenario: show an ItemsRepeater, or a class derived from it, with items, let it build its cache, then remove
        //           it from the tree and drop it.
        // Expected: the native repeater is destroyed, not only its managed wrapper.
        [TestMethod]
        [TestProperty("Description", "Verifies that removing and dropping an ItemsRepeater with items destroys the native object, also for a derived class.")]
        public void VerifyNativeRepeaterIsDestroyedAfterShowingItems()
        {
            VerifyNativeRepeaterIsDestroyed(useDerivedRepeater: false, show: true);
            VerifyNativeRepeaterIsDestroyed(useDerivedRepeater: true, show: true);
        }

        private void VerifyNativeRepeaterIsDestroyed(bool useDerivedRepeater, bool show)
        {
            string description = $"{(useDerivedRepeater ? nameof(DerivedItemsRepeater) : nameof(ItemsRepeater))}, {(show ? "shown with items" : "never shown")}";
            Log.Comment(description);

            // A weak reference to the repeater isn't enough: the managed object is collected even when the native one
            // leaks. The same goes for anything the native repeater holds through the reference tracker. But it holds
            // its element factory with a plain COM reference until it is destroyed (m_itemTemplateWrapper), and that
            // roots a managed factory. So the factory can only be collected once the native repeater is gone.
            ItemsRepeater repeater = null;
            WeakReference repeaterReference = null;
            WeakReference factoryReference = null;

            void CollectGarbage()
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();
                IdleSynchronizer.Wait();
            }

            RunOnUIThread.Execute(() =>
            {
                var factory = new ButtonElementFactory();
                repeater = useDerivedRepeater ? new DerivedItemsRepeater() : new ItemsRepeater();
                repeater.ItemTemplate = factory;
                repeaterReference = new WeakReference(repeater);
                factoryReference = new WeakReference(factory);

                if (show)
                {
                    repeater.ItemsSource = Enumerable.Range(0, 100).ToList();
                    Content = new ScrollViewer() { Height = 200, Content = repeater };
                }
            });
            IdleSynchronizer.Wait();

            CollectGarbage();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(factoryReference.IsAlive, $"{description}: the element factory must live as long as the repeater.");
                if (show)
                {
                    Verify.IsNotNull(repeater.TryGetElement(0), $"{description}: element 0 should be realized.");
                }

                repeater = null;
                Content = null;
            });
            IdleSynchronizer.Wait();

            for (int i = 0; i < 10 && (repeaterReference.IsAlive || factoryReference.IsAlive); i++)
            {
                CollectGarbage();
            }

            Verify.IsFalse(repeaterReference.IsAlive, $"{description}: the managed repeater should be collected.");
            Verify.IsFalse(factoryReference.IsAlive, $"{description}: the native repeater should be destroyed and release its element factory.");
        }

        // Implements IElementFactory directly and doesn't pool elements, so nothing but the repeater keeps it alive.
        private sealed partial class ButtonElementFactory : IElementFactory
        {
            public UIElement GetElement(ElementFactoryGetArgs args) => new Button() { Content = args.Data };

            public void RecycleElement(ElementFactoryRecycleArgs args)
            {
            }
        }

        // Verifies a code-authored DataTemplate (constructed with an element-factory callback, not markup)
        // realized by ItemsRepeater, including recycling: the callback produces a distinct element per item,
        // ItemsRepeater sets DataContext on each (raising DataContextChanged) so a classic {Binding} resolves,
        // and after clearing and re-populating the source the pooled elements are reused (callback not called
        // again) yet still receive the new item as DataContext, re-raise DataContextChanged, and update their
        // binding.
        [TestMethod]
        public void ValidateCodeAuthoredDataTemplateReceivesDataContext()
        {
            var items = new ObservableCollection<string>(new[] { "red", "green", "blue" });
            ItemsRepeater repeater = null;
            int callbackCount = 0;
            var created = new List<UIElement>();
            var changedContexts = new Dictionary<TextBlock, object>();

            RunOnUIThread.Execute(() =>
            {
                var template = new DataTemplate(() =>
                {
                    callbackCount++;
                    var tb = new TextBlock();
                    created.Add(tb);
                    tb.DataContextChanged += (sender, args) =>
                    {
                        changedContexts[(TextBlock)sender] = args.NewValue;
                    };
                    tb.SetBinding(TextBlock.TextProperty, new Microsoft.UI.Xaml.Data.Binding());
                    return tb;
                });

                repeater = new ItemsRepeater()
                {
                    ItemsSource = items,
                    ItemTemplate = template,
                };

                Content = new ItemsRepeaterScrollHost()
                {
                    Width = 400,
                    Height = 800,
                    ScrollViewer = new ScrollViewer { Content = repeater }
                };

                Content.UpdateLayout();

                // The default StackLayout creates one extra "prototype" element at index 0 via
                // GetOrCreateElementAt(ForceCreate) to estimate the average item size
                // (StackLayout::GetAverageElementSize), so callbackCount can exceed items.Count.
                // Assert the intent (at least one element per item) rather than an exact count.
                Verify.IsTrue(callbackCount >= items.Count,
                    string.Format("Callback should be invoked at least once per item (was {0} for {1} items).", callbackCount, items.Count));

                VerifyRealizedElements(repeater, items, created, changedContexts);

                // The callback returns a fresh instance every time it is invoked (never the same element twice).
                Verify.AreEqual(created.Count, created.Distinct().Count());

                int countAfterFirstRealization = callbackCount;

                // Recycle: clearing the source pushes realized elements into the pool; re-populating with the
                // same count should reuse them rather than invoke the callback again. Reset the recorded
                // contexts first so the checks below prove the event fired again on the reused elements.
                changedContexts.Clear();
                items.Clear();
                Content.UpdateLayout();

                items.Add("cyan");
                items.Add("magenta");
                items.Add("yellow");
                Content.UpdateLayout();

                Verify.AreEqual(countAfterFirstRealization, callbackCount,
                    "Recycled elements should be reused from the pool, so the callback is not invoked again.");

                // Reused elements still receive the new item as DataContext, re-raising DataContextChanged, so
                // their {Binding} updates to the new value.
                VerifyRealizedElements(repeater, items, created, changedContexts);
            });
        }

        [TestMethod]
        public void ValidateCodeAuthoredDataTemplateSupportsCompiledBinding()
        {
            var items = new[]
            {
                new DisplayNameViewModel("Item 1"),
                new DisplayNameViewModel("Item 2"),
                new DisplayNameViewModel("Item 3"),
            };
            var twoWayItems = new[]
            {
                new DisplayNameViewModel("TwoWay Item 1"),
                new DisplayNameViewModel("TwoWay Item 2"),
                new DisplayNameViewModel("TwoWay Item 3"),
            };

            RunOnUIThread.Execute(() =>
            {
                var oneWayTemplate = new DataTemplate(() =>
                {
                    var textBlock = new TextBlock();
                    textBlock.SetCompiledBinding(
                        TextBlock.TextProperty,
                        source => ((DisplayNameViewModel)source).DisplayName);
                    return textBlock;
                });

                var repeater = new ItemsRepeater()
                {
                    ItemsSource = items,
                    ItemTemplate = oneWayTemplate,
                };

                var twoWayTemplate = new DataTemplate(() =>
                {
                    var textBlock = new TextBlock();
                    textBlock.SetCompiledBinding(
                        TextBlock.TextProperty,
                        source => ((DisplayNameViewModel)source).DisplayName,
                        (source, value) => ((DisplayNameViewModel)source).DisplayName = (string)value);
                    return textBlock;
                });

                var twoWayRepeater = new ItemsRepeater()
                {
                    ItemsSource = twoWayItems,
                    ItemTemplate = twoWayTemplate,
                };

                var root = new StackPanel();
                root.Children.Add(repeater);
                root.Children.Add(twoWayRepeater);
                Content = root;

                Content.UpdateLayout();

                for (int i = 0; i < items.Length; i++)
                {
                    var element = repeater.TryGetElement(i) as TextBlock;
                    Verify.IsNotNull(element, $"Element {i} should be realized from the code-authored template.");
                    Verify.AreSame(items[i], element.DataContext);
                    Verify.AreEqual(items[i].DisplayName, element.Text);
                }

                for (int i = 0; i < twoWayItems.Length; i++)
                {
                    var element = twoWayRepeater.TryGetElement(i) as TextBlock;
                    Verify.IsNotNull(element, $"TwoWay element {i} should be realized from the code-authored template.");
                    Verify.AreSame(twoWayItems[i], element.DataContext);
                    Verify.AreEqual(twoWayItems[i].DisplayName, element.Text);

                    var updatedDisplayName = $"Updated item {i + 1}";
                    element.Text = updatedDisplayName;
                    Verify.AreEqual(
                        updatedDisplayName,
                        twoWayItems[i].DisplayName,
                        $"Changing TwoWay element {i} should write back to its data source.");
                }
            });
        }

        // Asserts each realized ItemsRepeater element reflects its item via DataContext, a {Binding} on Text,
        // and DataContextChanged, and that every element is a distinct instance the callback produced.
        private static void VerifyRealizedElements(ItemsRepeater repeater, IList<string> items, List<UIElement> created, Dictionary<TextBlock, object> changedContexts)
        {
            var realized = new List<UIElement>();
            for (int i = 0; i < items.Count; i++)
            {
                var element = repeater.TryGetElement(i) as TextBlock;
                Verify.IsNotNull(element, $"Element {i} should be realized from the code-authored template.");
                Verify.IsTrue(created.Contains(element), "Realized element should be one produced by the callback.");
                Verify.IsTrue(changedContexts.ContainsKey(element), $"DataContextChanged should have fired for element {i}.");
                Verify.AreEqual(items[i], changedContexts[element] as string);
                Verify.AreEqual(items[i], element.DataContext as string);
                // {Binding} inside the code-built subtree resolved against that DataContext.
                Verify.AreEqual(items[i], element.Text);
                realized.Add(element);
            }

            // Each item maps to a distinct element instance.
            Verify.AreEqual(items.Count, realized.Distinct().Count());
        }

        // Scenario: call GetOrCreateElement without an ItemsSource and with indexes outside the items range.
        // Expected: without a source the call fails with E_FAIL; out-of-range indexes fail with E_INVALIDARG.
        // A failure means: invalid element requests could crash or return elements for items that do not exist.
        [TestMethod]
        [TestProperty("Description", "Verifies GetOrCreateElement fails with E_FAIL without an ItemsSource and with E_INVALIDARG for out-of-range indexes.")]
        public void VerifyGetOrCreateElementRejectsInvalidRequests()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater();
                Verify.IsNull(repeater.ItemsSourceView);
                VerifyThrowsWithHResult(E_FAIL, () => repeater.GetOrCreateElement(0), "GetOrCreateElement without ItemsSource");

                repeater.ItemsSource = Enumerable.Range(0, 3).Select(i => "Item #" + i).ToList();
                Content = repeater;
                Content.UpdateLayout();

                VerifyThrowsWithHResult(E_INVALIDARG, () => repeater.GetOrCreateElement(-1), "GetOrCreateElement(-1)");
                VerifyThrowsWithHResult(E_INVALIDARG, () => repeater.GetOrCreateElement(3), "GetOrCreateElement(Count)");

                var element = repeater.GetOrCreateElement(2);
                Verify.IsNotNull(element, "GetOrCreateElement(Count - 1) is valid.");
                Verify.AreEqual(2, repeater.GetElementIndex(element));
            });
        }

        // Scenario: from inside a custom layout's measure and arrange passes, call GetOrCreateElement and change
        //           ItemsSource, ItemTemplate and Layout.
        // Expected: all four calls fail with E_FAIL, the original items and template stay realized, and the original
        //           layout is still in use and was never uninitialized.
        // A failure means: changing the repeater in the middle of layout could corrupt its elements or crash the app.
        [TestMethod]
        [TestProperty("Description", "Verifies that GetOrCreateElement and changes to ItemsSource, ItemTemplate and Layout are rejected with E_FAIL while the ItemsRepeater runs layout, leaving the processed repeater state unchanged.")]
        public void VerifyRepeaterApisThrowWhenCalledDuringLayout()
        {
            RunOnUIThread.Execute(() =>
            {
                var originalSource = Enumerable.Range(0, 5).Select(i => "Item #" + i).ToList();
                var originalTemplate = CreateDataTemplate("<TextBlock Text='{Binding}' Height='20'/>");
                var layout = new UninitializeCountingLayout();
                var repeater = new ItemsRepeater() {
                    ItemsSource = originalSource,
                    ItemTemplate = originalTemplate,
                    Layout = layout
                };

                var failures = new Dictionary<string, int>();
                bool attempted = false;
                bool layoutChangeAttempted = false;
                int layoutRestoreHResult = 0;
                layout.MeasureLayoutFunc = (availableSize, context) =>
                {
                    if (!attempted)
                    {
                        attempted = true;
                        failures["GetOrCreateElement"] = CaptureHResult(() => repeater.GetOrCreateElement(0));
                        failures["ItemsSource"] = CaptureHResult(() => repeater.ItemsSource = new List<string>() { "Other" });
                        failures["ItemTemplate"] = CaptureHResult(() => repeater.ItemTemplate = CreateDataTemplate("<Button Content='{Binding}'/>"));
                        // A Layout change is attempted from the arrange pass below instead: attempted here, the arrange
                        // that follows in the same pass would run the rejected, never-initialized layout instance.
                    }

                    for (int i = 0; i < context.ItemCount; i++)
                    {
                        var element = context.GetOrCreateElementAt(i);
                        element.Measure(availableSize);
                    }

                    return new Size(100, 20 * context.ItemCount);
                };
                layout.ArrangeLayoutFunc = (finalSize, context) =>
                {
                    for (int i = 0; i < context.ItemCount; i++)
                    {
                        context.GetOrCreateElementAt(i).Arrange(new Rect(0, 20 * i, 100, 20));
                    }

                    if (!layoutChangeAttempted)
                    {
                        // Attempted after this pass arranged its elements, so nothing else in the pass uses the new value.
                        layoutChangeAttempted = true;
                        failures["Layout"] = CaptureHResult(() => repeater.Layout = new StackLayout());

                        // The rejected value is still stored in the Layout property, and a later layout pass would run
                        // that never-initialized layout. Put the original layout back (also rejected during layout, but it
                        // restores the property value) so the repeater stays consistent for the checks below.
                        layoutRestoreHResult = CaptureHResult(() => repeater.Layout = layout);
                    }
                    return finalSize;
                };

                Content = repeater;
                Content.UpdateLayout();

                Verify.IsTrue(attempted);
                Verify.IsTrue(layoutChangeAttempted);
                Verify.AreEqual(4, failures.Count);
                foreach (var failure in failures)
                {
                    Log.Comment($"{failure.Key} during layout: HResult=0x{failure.Value:X8}");
                    Verify.AreEqual(E_FAIL, failure.Value, failure.Key + " change during layout must fail with E_FAIL.");
                }

                // The rejected changes were not applied to the processed repeater state.
                Verify.AreEqual(5, repeater.ItemsSourceView.Count);
                Verify.AreEqual("Item #0", repeater.ItemsSourceView.GetAt(0));
                for (int i = 0; i < 5; i++)
                {
                    var element = repeater.TryGetElement(i) as TextBlock;
                    Verify.IsNotNull(element, $"Element {i} is still produced by the original template.");
                    Verify.AreEqual("Item #" + i, element.Text);
                }

                // The rejected Layout change never reached the layout: the original layout was not uninitialized
                // (its realized elements, verified above, were not cleared).
                Verify.AreEqual(E_FAIL, layoutRestoreHResult, "Restoring Layout during layout is rejected as well.");
                Verify.AreSame(layout, repeater.Layout);
                Verify.AreEqual(0, layout.UninitializeForContextCallCount, "The original layout must not be uninitialized by a rejected Layout change.");

                Content = null;
            });
        }

        // Scenario: raise a collection change notification from the data source while the repeater runs layout.
        // Expected: the change is rejected with E_FAIL.
        // A failure means: data changes during layout could leave realized elements out of sync with the data.
        [TestMethod]
        [TestProperty("Description", "Verifies that a data source change raised while the ItemsRepeater runs layout is rejected with E_FAIL.")]
        public void VerifyCollectionChangeDuringLayoutThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new Common.CustomItemsSource(Enumerable.Range(0, 5).ToList());
                var layout = new MockVirtualizingLayout();
                var repeater = new ItemsRepeater() { ItemsSource = dataSource, Layout = layout };
                int hresult = 0;
                int measureCount = 0;

                layout.MeasureLayoutFunc = (availableSize, context) =>
                {
                    if (measureCount++ == 0)
                    {
                        Verify.AreEqual(5, context.ItemCount);
                        hresult = CaptureHResult(() => dataSource.Insert(index: 0, count: 1, reset: false));
                    }
                    return new Size(100, 100);
                };
                layout.ArrangeLayoutFunc = (finalSize, context) => finalSize;

                Content = repeater;
                Content.UpdateLayout();

                Log.Comment($"Collection change during layout: HResult=0x{hresult:X8}");
                Verify.AreEqual(E_FAIL, hresult);
                Content = null;
            });
        }

        // Scenario: from inside a custom layout's measure and arrange passes, invalidate the repeater and call its Measure or
        //           Arrange again.
        // Expected: the nested measure and the nested arrange are rejected with E_FAIL, and the outer layout pass completes
        //           with every item realized.
        // A failure means: re-entrant layout could corrupt the repeater's realized elements or loop endlessly.
        [TestMethod]
        [TestProperty("Description", "Verifies a nested ItemsRepeater measure or arrange started from within its own layout pass is rejected with E_FAIL.")]
        public void VerifyReentrantMeasureAndArrangeAreRejected()
        {
            RunOnUIThread.Execute(() =>
            {
                var layout = new MockVirtualizingLayout();
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 3).ToList(),
                    ItemTemplate = CreateDataTemplate("<TextBlock Text='{Binding}' Height='20'/>"),
                    Layout = layout
                };
                int measureHResult = 0, arrangeHResult = 0;
                bool measureAttempted = false, arrangeAttempted = false;
                layout.MeasureLayoutFunc = (availableSize, context) =>
                {
                    if (!measureAttempted)
                    {
                        measureAttempted = true;
                        repeater.InvalidateMeasure();
                        measureHResult = CaptureHResult(() => repeater.Measure(availableSize));
                    }
                    for (int i = 0; i < context.ItemCount; i++)
                    {
                        context.GetOrCreateElementAt(i).Measure(availableSize);
                    }
                    return new Size(100, 20 * context.ItemCount);
                };
                layout.ArrangeLayoutFunc = (finalSize, context) =>
                {
                    if (!arrangeAttempted)
                    {
                        arrangeAttempted = true;
                        repeater.InvalidateArrange();
                        arrangeHResult = CaptureHResult(() => repeater.Arrange(new Rect(0, 0, finalSize.Width, finalSize.Height)));
                    }
                    for (int i = 0; i < context.ItemCount; i++)
                    {
                        context.GetOrCreateElementAt(i).Arrange(new Rect(0, 20 * i, 100, 20));
                    }
                    return finalSize;
                };

                Content = repeater;
                Content.UpdateLayout();

                Verify.IsTrue(measureAttempted && arrangeAttempted);
                Verify.AreEqual(E_FAIL, measureHResult, "Nested measure");
                Verify.AreEqual(E_FAIL, arrangeHResult, "Nested arrange");
                for (int i = 0; i < 3; i++)
                {
                    Verify.IsNotNull(repeater.TryGetElement(i), $"Item {i} is realized by the outer pass.");
                }
                Content = null;
            });
        }

        // Scenario: while the repeater's layout is notified of a data source change, first arrange the repeater again (its
        //           measure is still valid, so only ArrangeOverride runs), then invalidate it and force a layout pass.
        // Expected: both the arrange and the forced layout are rejected with E_FAIL; after the change completes, layout
        //           shows the updated items.
        // A failure means: layout could run against half-updated data and show wrong or duplicated items.
        [TestMethod]
        [TestProperty("Description", "Verifies that running ItemsRepeater arrange or layout while it processes a data source change is rejected with E_FAIL.")]
        public void VerifyLayoutDuringCollectionChangeIsRejected()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new Common.CustomItemsSource(Enumerable.Range(0, 5).ToList());
                var layout = new ItemsChangedCallbackStackLayout();
                var repeater = new ItemsRepeater() {
                    ItemsSource = dataSource,
                    Layout = layout,
                    ItemTemplate = CreateDataTemplate("<TextBlock Text='{Binding}' Height='20'/>")
                };
                Content = repeater;
                Content.UpdateLayout();

                int measureProbeHResult = -1, measureHResult = 0, arrangeHResult = 0, callCount = 0;
                layout.ItemsChangedFunc = (args) =>
                {
                    if (callCount++ == 0)
                    {
                        // Arrange first, while the repeater's measure is still valid. Measuring again with the previous
                        // constraint is then a no-op (it succeeds), which proves that the following Arrange call reaches
                        // ItemsRepeater's ArrangeOverride rather than re-running MeasureOverride.
                        var availableSize = Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetAvailableSize(repeater);
                        measureProbeHResult = CaptureHResult(() => repeater.Measure(availableSize));
                        repeater.InvalidateArrange();
                        arrangeHResult = CaptureHResult(() => repeater.Arrange(Microsoft.UI.Xaml.Controls.Primitives.LayoutInformation.GetLayoutSlot(repeater)));

                        repeater.InvalidateMeasure();
                        measureHResult = CaptureHResult(() => repeater.UpdateLayout());
                    }
                };

                dataSource.Insert(index: 0, count: 1, reset: false);
                Content.UpdateLayout();

                Log.Comment($"Measure probe: 0x{measureProbeHResult:X8}, arrange during change: 0x{arrangeHResult:X8}, measure during change: 0x{measureHResult:X8}");
                Verify.AreEqual(0, measureProbeHResult, "The repeater's measure was still valid when the arrange check ran.");
                Verify.AreEqual(E_FAIL, arrangeHResult, "Arrange during the collection change");
                Verify.AreEqual(E_FAIL, measureHResult, "Layout (measure) during the collection change");
                Verify.AreEqual(6, repeater.ItemsSourceView.Count);
                Verify.IsNotNull(repeater.TryGetElement(5), "After the change, the new item count is laid out.");
                Content = null;
            });
        }

        // Scenario: raise a second collection change from inside the handling of a first one.
        // Expected: the nested change is rejected with E_FAIL.
        // A failure means: nested data changes could leave the repeater's element indexes inconsistent.
        [TestMethod]
        [TestProperty("Description", "Verifies that a data source change raised while the ItemsRepeater processes another data source change is rejected with E_FAIL.")]
        public void VerifyCollectionChangeDuringCollectionChangeThrows()
        {
            RunOnUIThread.Execute(() =>
            {
                var dataSource = new Common.CustomItemsSource(Enumerable.Range(0, 5).ToList());
                var layout = new ItemsChangedCallbackStackLayout();
                var repeater = new ItemsRepeater() {
                    ItemsSource = dataSource,
                    Layout = layout,
                    ItemTemplate = CreateDataTemplate("<TextBlock Text='{Binding}' Height='20'/>")
                };
                Content = repeater;
                Content.UpdateLayout();

                int nestedHResult = 0;
                int itemsChangedCount = 0;
                layout.ItemsChangedFunc = (args) =>
                {
                    if (itemsChangedCount++ == 0)
                    {
                        Verify.AreEqual(global::System.Collections.Specialized.NotifyCollectionChangedAction.Remove, args.Action);
                        nestedHResult = CaptureHResult(() => dataSource.Insert(index: 0, count: 1, reset: false));
                    }
                };

                dataSource.Remove(index: 4, count: 1, reset: false);

                Log.Comment($"Nested collection change: HResult=0x{nestedHResult:X8}");
                Verify.AreEqual(1, itemsChangedCount, "Only the outer change reaches the layout.");
                Verify.AreEqual(E_FAIL, nestedHResult);
                Content = null;
            });
        }

        // Scenario: set ItemTemplate to an object that is neither a template, a template selector nor an element
        //           factory.
        // Expected: the assignment fails with E_INVALIDARG and the previous template keeps producing the elements.
        // A failure means: an invalid template could be accepted silently and items would disappear or fail later.
        [TestMethod]
        [TestProperty("Description", "Verifies that setting ItemTemplate to an object that is not an element factory is rejected and the previous template keeps producing elements.")]
        public void VerifyInvalidItemTemplateTypeIsRejected()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 3).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = CreateDataTemplate("<TextBlock Text='{Binding}' Height='20'/>")
                };
                Content = repeater;
                Content.UpdateLayout();

                int hresult = CaptureHResult(() => repeater.ItemTemplate = "not an element factory");
                Log.Comment($"ItemTemplate=string: HResult=0x{hresult:X8}");
                Verify.AreNotEqual(0, hresult, "A non-IElementFactory ItemTemplate must be rejected.");

                Content.UpdateLayout();
                for (int i = 0; i < 3; i++)
                {
                    var element = repeater.TryGetElement(i) as TextBlock;
                    Verify.IsNotNull(element, $"Element {i} is still produced by the original template.");
                    Verify.AreEqual("Item #" + i, element.Text);
                }
            });
        }

        // Scenario: show items with a custom DataTemplate, then set ItemTemplate back to null.
        // Expected: the change is accepted and items are shown with the default TextBlock template.
        // Ignored: reproduces clearing ItemTemplate being rejected (PC-ITEMTEMPLATE-NULL); currently fails because the
        //          assignment throws E_INVALIDARG and the old template keeps being used.
        [TestMethod]

        [TestProperty("Ignore", "True")] // Product concern PC-ITEMTEMPLATE-NULL (bug pending): setting ItemTemplate to null throws E_INVALIDARG (ItemsRepeater.cpp OnItemTemplateChanged) and leaves the old template active.
        [TestProperty("Description", "Verifies that clearing ItemTemplate back to null is accepted and items fall back to the default TextBlock template.")]
        public void VerifyClearingItemTemplateFallsBackToDefaultTemplate()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 3).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = CreateDataTemplate("<Button Content='{Binding}' Height='20'/>")
                };
                Content = repeater;
                Content.UpdateLayout();
                Verify.IsTrue(repeater.TryGetElement(0) is Button);

                int hresult = CaptureHResult(() => repeater.ItemTemplate = null);
                Log.Comment($"ItemTemplate=null: HResult=0x{hresult:X8}");
                Verify.AreEqual(0, hresult, "Clearing ItemTemplate is expected to be accepted.");

                Content.UpdateLayout();
                for (int i = 0; i < 3; i++)
                {
                    var element = repeater.TryGetElement(i) as TextBlock;
                    Verify.IsNotNull(element, $"Element {i} uses the default TextBlock template.");
                    Verify.AreEqual("Item #" + i, element.Text);
                }
            });
        }

        // Scenario: replace the repeater's Layout while items are realized, then lay out again.
        // Expected: every realized element is cleared synchronously and the new layout realizes the items again.
        // A failure means: elements from the old layout could leak or be shown at stale positions after a layout
        //                  change.
        [TestMethod]
        [TestProperty("Description", "Verifies that replacing the Layout synchronously clears every realized element and that the new layout realizes them again.")]
        public void VerifyChangingLayoutClearsRealizedElements()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater() {
                    ItemsSource = Enumerable.Range(0, 5).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = CreateDataTemplate("<TextBlock Text='{Binding}' Height='20' Width='50'/>"),
                    Layout = new StackLayout()
                };
                Content = repeater;
                Content.UpdateLayout();

                var realized = Enumerable.Range(0, 5).Select(i => repeater.TryGetElement(i)).ToList();
                Verify.IsTrue(realized.All(e => e != null));

                var cleared = new List<UIElement>();
                var prepared = new List<int>();
                repeater.ElementClearing += (sender, args) => cleared.Add(args.Element);
                repeater.ElementPrepared += (sender, args) => prepared.Add(args.Index);

                var newLayout = new UniformGridLayout() { MinItemWidth = 50, MinItemHeight = 20 };
                repeater.Layout = newLayout;

                Verify.AreEqual(5, cleared.Count, "All realized elements are cleared synchronously when the Layout changes.");
                Verify.IsTrue(realized.All(e => cleared.Contains(e)));
                Verify.AreEqual(0, prepared.Count);
                for (int i = 0; i < 5; i++)
                {
                    Verify.IsNull(repeater.TryGetElement(i), $"Element {i} is no longer realized.");
                }

                Content.UpdateLayout();
                Verify.AreEqual(5, prepared.Distinct().Count(), "The new layout realizes every item.");
                for (int i = 0; i < 5; i++)
                {
                    var element = repeater.TryGetElement(i) as TextBlock;
                    Verify.IsNotNull(element);
                    Verify.AreEqual("Item #" + i, element.Text);
                }
            });
        }

        // Scenario: set HorizontalCacheLength and VerticalCacheLength to negative, infinite, NaN and zero values.
        // Expected: invalid values fail with E_INVALIDARG and zero is accepted.
        // A failure means: invalid cache lengths could be accepted and make the repeater realize no or unlimited items.
        [TestMethod]
        [TestProperty("Description", "Verifies HorizontalCacheLength and VerticalCacheLength reject negative, infinite and NaN values with E_INVALIDARG and accept zero.")]
        public void VerifyInvalidCacheLengthsAreRejected()
        {
            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater();
                foreach (var invalid in new double[] { -1.0, double.PositiveInfinity, double.NaN })
                {
                    Verify.AreEqual(E_INVALIDARG, CaptureHResult(() => repeater.HorizontalCacheLength = invalid), $"HorizontalCacheLength={invalid}");
                    Verify.AreEqual(E_INVALIDARG, CaptureHResult(() => repeater.VerticalCacheLength = invalid), $"VerticalCacheLength={invalid}");
                }

                Verify.AreEqual(0, CaptureHResult(() => repeater.HorizontalCacheLength = 0.0));
                Verify.AreEqual(0, CaptureHResult(() => repeater.VerticalCacheLength = 0.0));
                Verify.AreEqual(0.0, repeater.HorizontalCacheLength);
                Verify.AreEqual(0.0, repeater.VerticalCacheLength);
            });
        }

        private static DataTemplate CreateDataTemplate(string content)
        {
            return (DataTemplate)XamlReader.Load(
                @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" + content + "</DataTemplate>");
        }

        // Scenario: remove an ItemsRepeater from the visual tree and run GC before mutating its ItemsSource across
        //           Clear (Reset), RemoveAt (Remove), Insert (Add), count-changing Replace, WinRT IObservableVector
        //           (VectorChanged), a rooted shared ItemsSourceView, a C# ItemsRepeater subclass (live mutation plus
        //           detached GC against a rooted ItemsSourceView), and an unrooted SelectionModel sharing a rooted
        //           ItemsSourceView; also verify a strongly referenced detached repeater stays synchronized on re-attach.
        // Expected: none of the collection mutations throw E_FAIL (0x80004005), live C# subclass mutations update
        //           elements, rooted shared ItemsSourceViews still track collection updates, and a strongly referenced
        //           detached repeater reflects mutations cleanly once re-attached.
        // A failure means: InspectingDataSource, ItemsRepeater, or SelectionNode delivered collection changes through a
        //                  raw-this delegate to a GC-unreachable peer whose realized children fail GetPeerPrivate with E_FAIL.
        [TestMethod]
        [TestProperty("Description", "Verifies that mutating an ItemsSource after detaching an ItemsRepeater and running GC does not throw E_FAIL.")]
        public void VerifyDetachedRepeaterItemsSourceChangesAfterGCDoNotThrow()
        {
            Border host = null;
            DataTemplate template = null;

            RunOnUIThread.Execute(() =>
            {
                host = new Border();
                template = CreateDataTemplate("<TextBlock Text='{Binding}' Height='20'/>");
                Content = host;
            });
            IdleSynchronizer.Wait();

            static void CollectUntilCollected(params WeakReference[] targets)
            {
                const int maxAttempts = 5;
                for (int attempt = 0; attempt < maxAttempts; ++attempt)
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();

                    bool anyAlive = false;
                    foreach (var target in targets)
                    {
                        if (target.IsAlive)
                        {
                            anyAlive = true;
                            break;
                        }
                    }

                    if (!anyAlive)
                    {
                        return;
                    }
                }
            }

            void AttachDetachGCAndMutate(object source, Action mutateAfterGC, bool useDerivedRepeater = false, Action<ItemsRepeater> verifyWhileLive = null)
            {
                WeakReference weakRepeater = null;
                RunOnUIThread.Execute(() =>
                {
                    ItemsRepeater repeater = useDerivedRepeater ? new DerivedItemsRepeater() : new ItemsRepeater();
                    repeater.ItemsSource = source;
                    repeater.ItemTemplate = template;
                    weakRepeater = new WeakReference(repeater);
                    host.Child = repeater;
                    Content.UpdateLayout();
                    Verify.IsNotNull(repeater.TryGetElement(0), "Initial items should be realized before detach.");
                    verifyWhileLive?.Invoke(repeater);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    host.Child = null;
                });
                IdleSynchronizer.Wait();

                // Force GC and immediately mutate on the same UI-thread tick while ReferenceTrackerManager
                // has marked the detached peers unreachable and DeleteInstanceOnUIThread has not yet drained.
                RunOnUIThread.Execute(() =>
                {
                    CollectUntilCollected(weakRepeater);
                    Verify.IsFalse(weakRepeater.IsAlive,
                        "Detached ItemsRepeater must not be kept alive by collection-change subscriptions.");
                    mutateAfterGC();
                });
                IdleSynchronizer.Wait();
            }

            // Case 1: ObservableCollection Clear() (Reset) after detach + GC.
            var itemsClear = new ObservableCollection<string> { "Item 1", "Item 2", "Item 3" };
            AttachDetachGCAndMutate(itemsClear, () =>
            {
                Verify.AreEqual(0, CaptureHResult(() => itemsClear.Clear()),
                    "Clear() after detaching ItemsRepeater and running GC must not throw E_FAIL.");
            });

            // Case 2: ObservableCollection RemoveAt and Insert, plus count-changing Replace (ViewManager Replace children loop).
            var itemsMutate = new ObservableCollection<string> { "Item 1", "Item 2", "Item 3" };
            AttachDetachGCAndMutate(itemsMutate, () =>
            {
                Verify.AreEqual(0, CaptureHResult(() => itemsMutate.RemoveAt(0)),
                    "RemoveAt(0) after detach + GC must not throw E_FAIL.");
                Verify.AreEqual(0, CaptureHResult(() => itemsMutate.Insert(0, "Inserted")),
                    "Insert(0) after detach + GC must not throw E_FAIL.");
            });

            var customReplaceSource = new Common.CustomItemsSource(new List<int> { 0, 1, 2, 3 });
            AttachDetachGCAndMutate(customReplaceSource, () =>
            {
                Verify.AreEqual(0, CaptureHResult(() => customReplaceSource.Replace(index: 0, oldCount: 2, newCount: 1, reset: false)),
                    "Count-changing Replace after detach + GC must not throw E_FAIL.");
            });

            // Case 3: Rooted shared ItemsSourceView while detached ItemsRepeater becomes GC-unreachable.
            var itemsSharedView = new ObservableCollection<string> { "Item 1", "Item 2", "Item 3" };
            ItemsSourceView sharedView = null;
            RunOnUIThread.Execute(() =>
            {
                sharedView = new ItemsSourceView(itemsSharedView);
            });
            AttachDetachGCAndMutate(sharedView, () =>
            {
                Verify.AreEqual(0, CaptureHResult(() => itemsSharedView.Clear()),
                    "Clear() with rooted ItemsSourceView and GC-unreachable ItemsRepeater must not throw E_FAIL.");
                Verify.AreEqual(0, sharedView.Count, "Rooted ItemsSourceView must still observe collection updates.");
            });
            GC.KeepAlive(sharedView);

            // Case 4: WinRT IObservableVector<object> (InspectingDataSource::OnVectorChanged) after detach + GC.
            var observableVector = new Common.WinRTCollection(new object[] { "Vec 1", "Vec 2", "Vec 3" });
            AttachDetachGCAndMutate(observableVector, () =>
            {
                Verify.AreEqual(0, CaptureHResult(() => observableVector.RemoveAt(0)),
                    "IObservableVector.RemoveAt(0) after detach + GC must not throw E_FAIL.");
                Verify.AreEqual(0, CaptureHResult(() => observableVector.Clear()),
                    "IObservableVector.Clear() after detach + GC must not throw E_FAIL.");
            });

            // Case 5: C# subclass (DerivedItemsRepeater) with a rooted ItemsSourceView exercises both live
            //         make_weak + get_self delivery and weak-expired skipping on a composed managed subclass.
            var itemsDerived = new ObservableCollection<string> { "Sub 1", "Sub 2", "Sub 3" };
            ItemsSourceView derivedView = null;
            RunOnUIThread.Execute(() =>
            {
                derivedView = new ItemsSourceView(itemsDerived);
            });
            AttachDetachGCAndMutate(
                derivedView,
                () =>
                {
                    Verify.AreEqual(0, CaptureHResult(() => itemsDerived.Clear()),
                        "Clear() after detaching a C# ItemsRepeater subclass with a rooted ItemsSourceView must not throw E_FAIL.");
                    Verify.AreEqual(0, derivedView.Count, "Rooted ItemsSourceView for C# subclass must still observe Clear().");
                },
                useDerivedRepeater: true,
                verifyWhileLive: (repeater) =>
                {
                    itemsDerived.Insert(0, "LiveInsert");
                    Content.UpdateLayout();
                    var first = repeater.TryGetElement(0) as TextBlock;
                    Verify.IsNotNull(first, "Live C# subclass should realize newly inserted item.");
                    Verify.AreEqual("LiveInsert", first.Text, "Live C# subclass should deliver CollectionChanged via weak handler.");
                });
            GC.KeepAlive(derivedView);

            // Case 6: Unrooted SelectionModel sharing a rooted ItemsSourceView must not touch dead tracker refs
            //         or raise SelectionChanged after GC marks it unreachable.
            var itemsSelection = new ObservableCollection<string> { "Sel 1", "Sel 2", "Sel 3" };
            ItemsSourceView selectionView = null;
            WeakReference weakSelectionModel = null;
            bool expectNoSelectionCallback = false;
            bool selectionChangedAfterGC = false;
            RunOnUIThread.Execute(() =>
            {
                selectionView = new ItemsSourceView(itemsSelection);
                var selectionModel = new SelectionModel { Source = selectionView };
                selectionModel.SelectionChanged += (_, _) =>
                {
                    if (expectNoSelectionCallback)
                    {
                        selectionChangedAfterGC = true;
                    }
                };
                selectionModel.Select(0);
                weakSelectionModel = new WeakReference(selectionModel);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CollectUntilCollected(weakSelectionModel);
                Verify.IsFalse(weakSelectionModel.IsAlive,
                    "Unrooted SelectionModel should be collected before mutating the shared ItemsSourceView.");
                expectNoSelectionCallback = true;

                Verify.AreEqual(0, CaptureHResult(() => itemsSelection.Clear()),
                    "Clear() with rooted ItemsSourceView and GC-unreachable SelectionModel must not throw.");
                Verify.IsFalse(selectionChangedAfterGC,
                    "GC-unreachable SelectionModel must not raise SelectionChanged from a rooted ItemsSourceView.");
                Verify.AreEqual(0, selectionView.Count, "Rooted ItemsSourceView must still observe Clear() after SelectionModel GC.");
            });
            IdleSynchronizer.Wait();
            GC.KeepAlive(selectionView);

            // Case 7: Standalone unrooted ItemsSourceView (INotifyCollectionChanged and IObservableVector) must not
            //         raise CollectionChanged into managed handlers after GC marks the view unreachable.
            var standaloneIncc = new ObservableCollection<string> { "A", "B" };
            var standaloneVector = new Common.WinRTCollection(new object[] { "X", "Y" });
            WeakReference weakInccView = null;
            WeakReference weakVectorView = null;
            bool expectNoViewCallback = false;
            bool viewCallbackAfterGC = false;
            RunOnUIThread.Execute(() =>
            {
                var inccView = new ItemsSourceView(standaloneIncc);
                inccView.CollectionChanged += (_, _) =>
                {
                    if (expectNoViewCallback)
                    {
                        viewCallbackAfterGC = true;
                    }
                };
                weakInccView = new WeakReference(inccView);

                var vectorView = new ItemsSourceView(standaloneVector);
                vectorView.CollectionChanged += (_, _) =>
                {
                    if (expectNoViewCallback)
                    {
                        viewCallbackAfterGC = true;
                    }
                };
                weakVectorView = new WeakReference(vectorView);
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CollectUntilCollected(weakInccView, weakVectorView);
                Verify.IsFalse(weakInccView.IsAlive, "Unrooted INotifyCollectionChanged ItemsSourceView should be collected.");
                Verify.IsFalse(weakVectorView.IsAlive, "Unrooted IObservableVector ItemsSourceView should be collected.");
                expectNoViewCallback = true;

                Verify.AreEqual(0, CaptureHResult(() => standaloneIncc.Clear()),
                    "Clear() after unrooted ItemsSourceView GC must not throw.");
                Verify.AreEqual(0, CaptureHResult(() => standaloneVector.Clear()),
                    "IObservableVector.Clear() after unrooted ItemsSourceView GC must not throw.");
                Verify.IsFalse(viewCallbackAfterGC,
                    "GC-unreachable ItemsSourceView must not raise CollectionChanged after GC.");
            });
            IdleSynchronizer.Wait();

            // Case 8: Strongly referenced detached ItemsRepeater stays synchronized across GC and re-attach.
            var itemsKept = new ObservableCollection<string> { "Item 1", "Item 2", "Item 3" };
            ItemsRepeater keptRepeater = null;
            RunOnUIThread.Execute(() =>
            {
                keptRepeater = new ItemsRepeater
                {
                    ItemsSource = itemsKept,
                    ItemTemplate = template,
                };
                host.Child = keptRepeater;
                Content.UpdateLayout();
                Verify.IsNotNull(keptRepeater.TryGetElement(0));
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                host.Child = null;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();

                Verify.AreEqual(0, CaptureHResult(() => itemsKept.Clear()),
                    "Clear() while detached repeater is strongly referenced must not throw.");
                itemsKept.Add("Updated");

                host.Child = keptRepeater;
                Content.UpdateLayout();

                Verify.AreEqual(1, keptRepeater.ItemsSourceView.Count);
                var elem = keptRepeater.TryGetElement(0) as TextBlock;
                Verify.IsNotNull(elem, "Re-attached repeater should realize the updated item.");
                Verify.AreEqual("Updated", elem.Text);
                Verify.IsNull(keptRepeater.TryGetElement(1), "Cleared stale elements must not remain realized after re-attach.");

                Content = null;
            });
            IdleSynchronizer.Wait();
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

        // Scenario: scroll a repeater and then shrink its viewport so that its children include recycled containers and
        //           realized containers whose child order differs from their item order; get the children in tab focus
        //           order (the list the framework walks for Tab navigation) and walk it with C# and with the native
        //           IIterator (GetMany batches, then past the end).
        // Expected: the sequence is exactly the realized containers sorted by item index, without the recycled ones;
        //           GetMany(0) does not advance, batches return the next elements, and at the end GetMany returns 0,
        //           HasCurrent is false and MoveNext/Current fail with E_BOUNDS.
        // A failure means: Tab navigation could visit recycled containers or items out of order.
        [TestMethod]
        [TestProperty("Description", "Verifies ItemsRepeater's children in tab focus order are its realized children sorted by index, and the native iterator's GetMany batching and E_BOUNDS past the end.")]
        public void VerifyChildrenInTabFocusOrderIteratorReturnsRealizedChildrenInIndexOrder()
        {
            TabOrderProbeRepeater repeater = null;
            ScrollViewer scrollViewer = null;
            var viewChanged = new ManualResetEvent(false);
            EventHandler<ScrollViewerViewChangedEventArgs> onViewChanged = (sender, args) =>
            {
                if (!args.IsIntermediate)
                {
                    viewChanged.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                repeater = new TabOrderProbeRepeater() {
                    ItemsSource = Enumerable.Range(0, 50).Select(i => "Item #" + i).ToList(),
                    ItemTemplate = CreateDataTemplateWithContent(@"<Button Height='50' Content='{Binding}'/>"),
                    Layout = new StackLayout(),
                    HorizontalCacheLength = 0,
                    VerticalCacheLength = 0
                };
                scrollViewer = new ScrollViewer() { Content = repeater, Width = 200, Height = 400 };
                scrollViewer.ViewChanged += onViewChanged;
                Content = scrollViewer;
                Content.UpdateLayout();
                scrollViewer.ChangeView(null, 300, null, disableAnimation: true);
            });

            Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for ViewChanged.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                scrollViewer.Height = 150;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var children = Enumerable.Range(0, VisualTreeHelper.GetChildrenCount(repeater)).Select(i => (UIElement)VisualTreeHelper.GetChild(repeater, i)).ToList();
                var expected = children.Where(c => repeater.GetElementIndex(c) >= 0).OrderBy(c => repeater.GetElementIndex(c)).ToList();
                var expectedIndexes = expected.Select(c => repeater.GetElementIndex(c)).ToList();
                var childOrderIndexes = children.Select(c => repeater.GetElementIndex(c)).Where(index => index >= 0).ToList();
                Log.Comment($"Children: {children.Count}, realized: {expected.Count} [{string.Join(",", expectedIndexes)}], realized child order [{string.Join(",", childOrderIndexes)}]");
                Verify.IsGreaterThan(children.Count, expected.Count, "Some children are recycled containers.");
                Verify.IsGreaterThanOrEqual(expected.Count, 3, "Several containers are realized.");
                // Precondition: the containers created first (for items 0..7) were recycled by the scroll and reused for
                // higher items, so the realized children are NOT in index order. Without this, a tab order that just
                // returned the children in child order would pass too.
                Verify.IsFalse(childOrderIndexes.SequenceEqual(expectedIndexes), "The realized children are not already in index order.");
                for (int i = 0; i < expected.Count; i++)
                {
                    Verify.AreEqual(expectedIndexes[0] + i, expectedIndexes[i], "The realized range is contiguous.");
                    Verify.AreSame(expected[i], repeater.TryGetElement(expectedIndexes[i]));
                }

                var tabOrder = repeater.CallGetChildrenInTabFocusOrder();
                Verify.IsNotNull(tabOrder);

                var managed = tabOrder.ToList();
                Verify.AreEqual(expected.Count, managed.Count, "C# enumeration returns only the realized children.");
                for (int i = 0; i < expected.Count; i++)
                {
                    Verify.AreSame(expected[i], managed[i], $"Position {i} holds item {expectedIndexes[i]}.");
                }

                IntPtr iterator = Common.NativeIterator.First(tabOrder);
                try
                {
                    var batch = new List<DependencyObject>();
                    Verify.AreEqual(0, Common.NativeIterator.GetMany(iterator, 0, batch, out int hr), "GetMany(0)");
                    Verify.AreEqual(0, hr);
                    Verify.AreSame(expected[0], Common.NativeIterator.Current<DependencyObject>(iterator, out hr), "GetMany(0) does not advance.");
                    Verify.AreEqual(0, hr);

                    Verify.AreEqual(2, Common.NativeIterator.GetMany(iterator, 2, batch, out hr), "GetMany(2)");
                    Verify.AreEqual(0, hr);
                    Verify.AreSame(expected[0], batch[0]);
                    Verify.AreSame(expected[1], batch[1]);

                    batch.Clear();
                    Verify.AreEqual(expected.Count - 2, Common.NativeIterator.GetMany(iterator, 100, batch, out hr), "GetMany returns the remaining children.");
                    Verify.AreEqual(0, hr);
                    for (int i = 2; i < expected.Count; i++)
                    {
                        Verify.AreSame(expected[i], batch[i - 2]);
                    }

                    batch.Clear();
                    Verify.AreEqual(0, Common.NativeIterator.GetMany(iterator, 1, batch, out hr), "GetMany at the end.");
                    Verify.AreEqual(0, hr);
                    Verify.IsFalse(Common.NativeIterator.HasCurrent(iterator), "HasCurrent at the end.");
                    Verify.AreEqual(E_BOUNDS, Common.NativeIterator.MoveNext(iterator, out _), "MoveNext at the end.");
                    Verify.IsNull(Common.NativeIterator.Current<DependencyObject>(iterator, out hr), "Current at the end.");
                    Verify.AreEqual(E_BOUNDS, hr);
                }
                finally
                {
                    if (iterator != IntPtr.Zero)
                    {
                        Marshal.Release(iterator);
                    }
                }

                scrollViewer.ViewChanged -= onViewChanged;
                Content = null;
            });
        }

        private partial class TabOrderProbeRepeater : ItemsRepeater
        {
            public IEnumerable<DependencyObject> CallGetChildrenInTabFocusOrder()
            {
                return GetChildrenInTabFocusOrder();
            }
        }

        private static void VerifyThrowsWithHResult(int expectedHResult, Action action, string context)
        {
            int hresult = CaptureHResult(action);
            Verify.AreEqual(expectedHResult, hresult, context);
        }

        private partial class ItemsChangedCallbackStackLayout : StackLayout
        {
            public Action<global::System.Collections.Specialized.NotifyCollectionChangedEventArgs> ItemsChangedFunc { get; set; }

            protected override void OnItemsChangedCore(VirtualizingLayoutContext context, object source, global::System.Collections.Specialized.NotifyCollectionChangedEventArgs args)
            {
                ItemsChangedFunc?.Invoke(args);
                base.OnItemsChangedCore(context, source, args);
            }
        }

        private partial class UninitializeCountingLayout : MockVirtualizingLayout
        {
            public int UninitializeForContextCallCount { get; private set; }

            protected override void UninitializeForContextCore(VirtualizingLayoutContext context)
            {
                UninitializeForContextCallCount++;
                base.UninitializeForContextCore(context);
            }
        }
        private class DisplayNameViewModel
        {
            public DisplayNameViewModel(string displayName)
            {
                DisplayName = displayName;
            }

            public string DisplayName { get; set; }
        }
    }
}
