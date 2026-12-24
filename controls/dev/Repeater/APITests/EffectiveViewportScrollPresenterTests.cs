// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Linq;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using System.Threading;
using System.Collections.Generic;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.Mocks;
using System.Numerics;
using Common;
using System.Collections.ObjectModel;
using Microsoft.UI.Xaml.Media;
using Windows.UI;
using System.Runtime.InteropServices.WindowsRuntime;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    [TestClass]
    public class EffectiveViewportScrollPresenterTests : ApiTestBase
    {
        [TestMethod]
        public void ValidateOneScrollPresenterScenario()
        {
            var realizationRects = new List<Rect>();
            ScrollPresenter scrollPresenter = null;
            var scrollCompletedEvent = new AutoResetEvent(false);
            var zoomCompletedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater()
                {
                    Layout = GetMonitoringLayout(new Size(500, 600), realizationRects),
                    HorizontalCacheLength = 0.0,
                    VerticalCacheLength = 0.0
                };

                scrollPresenter = new ScrollPresenter
                {
                    Content = repeater,
                    Width = 200,
                    Height = 300
                };

                Content = scrollPresenter;
                Content.UpdateLayout();

                Verify.AreEqual(2, realizationRects.Count);
                Verify.AreEqual(new Rect(0, 0, 0, 0), realizationRects[0]);
                Verify.AreEqual(new Rect(0, 0, 200, 300), realizationRects[1]);
                realizationRects.Clear();

                scrollPresenter.ScrollCompleted += (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) =>
                {
                    scrollCompletedEvent.Set();
                };

                scrollPresenter.ZoomCompleted += (ScrollPresenter sender, ScrollingZoomCompletedEventArgs args) =>
                {
                    zoomCompletedEvent.Set();
                };
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter.ScrollTo(0.0, 100.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });
            Verify.IsTrue(scrollCompletedEvent.WaitOne(DefaultWaitTimeInMS));
            CompositionPropertySpy.SynchronouslyTickUIThread(1);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(new Rect(0, 100, 200, 300), realizationRects.Last());
                realizationRects.Clear();

                scrollPresenter.ZoomTo(2.0f, Vector2.Zero, new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });
            Verify.IsTrue(zoomCompletedEvent.WaitOne(DefaultWaitTimeInMS));
            CompositionPropertySpy.SynchronouslyTickUIThread(1);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(
                    new Rect(0, 100, 100, 150),
                    realizationRects.Last());
                realizationRects.Clear();
            });
        }

        [TestMethod]
        public void ValidateTwoScrollPresentersScenario()
        {
            var realizationRects = new List<Rect>();
            ScrollPresenter horizontalScrollPresenter = null;
            ScrollPresenter verticalScrollPresenter = null;
            var horizontalScrollCompletedEvent = new AutoResetEvent(false);
            var verticalScrollCompletedEvent = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater()
                {
                    Layout = GetMonitoringLayout(new Size(500, 500), realizationRects),
                    HorizontalCacheLength = 0.0,
                    VerticalCacheLength = 0.0
                };

                horizontalScrollPresenter = new ScrollPresenter
                {
                    Content = repeater,
                    ContentOrientation = ScrollingContentOrientation.Horizontal
                };

                // Placing a Grid in between two ScrollPresenter controls to avoid
                // unsupported combined use of facades and ElementCompositionPreview.
                var grid = new Grid();
                grid.Children.Add(horizontalScrollPresenter);

                verticalScrollPresenter = new ScrollPresenter
                {
                    Content = grid,
                    Width = 200,
                    Height = 200,
                    ContentOrientation = ScrollingContentOrientation.Vertical
                };

                Content = verticalScrollPresenter;
                Content.UpdateLayout();

                Verify.AreEqual(2, realizationRects.Count);
                Verify.AreEqual(new Rect(0, 0, 0, 0), realizationRects[0]);
                Verify.AreEqual(new Rect(0, 0, 200, 200), realizationRects[1]);
                realizationRects.Clear();

                horizontalScrollPresenter.ScrollCompleted += (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) =>
                {
                    horizontalScrollCompletedEvent.Set();
                };

                verticalScrollPresenter.ScrollCompleted += (ScrollPresenter sender, ScrollingScrollCompletedEventArgs args) =>
                {
                    verticalScrollCompletedEvent.Set();
                };
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                verticalScrollPresenter.ScrollTo(0.0, 100.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });
            Verify.IsTrue(verticalScrollCompletedEvent.WaitOne(DefaultWaitTimeInMS));
            CompositionPropertySpy.SynchronouslyTickUIThread(1);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(new Rect(0, 100, 200, 200), realizationRects.Last());
                realizationRects.Clear();

                // Max viewport offset is (300, 300). Horizontal viewport offset
                // is expected to get coerced from 400 to 300.
                horizontalScrollPresenter.ScrollTo(400.0, 100.0, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });
            Verify.IsTrue(horizontalScrollCompletedEvent.WaitOne(DefaultWaitTimeInMS));
            CompositionPropertySpy.SynchronouslyTickUIThread(1);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(new Rect(300, 100, 200, 200), realizationRects.Last());
                realizationRects.Clear();
            });
        }

        [TestMethod]
        public void CanGrowCacheBuffer()
        {
            ScrollPresenter scrollPresenter = null;
            ItemsRepeater repeater = null;
            var measureRealizationRects = new List<Rect>();
            var arrangeRealizationRects = new List<Rect>();
            var fullCacheEvent = new ManualResetEvent(initialState: false);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Preparing the visual tree...");

                scrollPresenter = new ScrollPresenter
                {
                    Width = 400,
                    Height = 400
                };

                var layout = new MockVirtualizingLayout
                {
                    MeasureLayoutFunc = (availableSize, context) =>
                    {
                        var ctx = (VirtualizingLayoutContext)context;
                        measureRealizationRects.Add(ctx.RealizationRect);
                        return new Size(1000, 2000);
                    },

                    ArrangeLayoutFunc = (finalSize, context) =>
                    {
                        var ctx = (VirtualizingLayoutContext)context;
                        arrangeRealizationRects.Add(ctx.RealizationRect);

                        if (ctx.RealizationRect.Height == scrollPresenter.Height * (repeater.VerticalCacheLength + 1))
                        {
                            fullCacheEvent.Set();
                        }

                        return finalSize;
                    }
                };

                repeater = new ItemsRepeater()
                {
                    Layout = layout
                };

                scrollPresenter.Content = repeater;
                Content = scrollPresenter;
            });

            if (!fullCacheEvent.WaitOne(500000)) Verify.Fail("Cache full size never reached.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var cacheLength = repeater.VerticalCacheLength;
                var expectedRealizationWindow = new Rect(
                    -cacheLength / 2 * scrollPresenter.Width,
                    -cacheLength / 2 * scrollPresenter.Height,
                    (1 + cacheLength) * scrollPresenter.Width,
                    (1 + cacheLength) * scrollPresenter.Height);

                Log.Comment("Validate that the realization window reached full size.");
                Verify.AreEqual(expectedRealizationWindow, measureRealizationRects.Last());

                Log.Comment("Validate that the realization window grew by 40 pixels each time during the process.");
                for (int i = 2; i < measureRealizationRects.Count; ++i)
                {
                    Verify.AreEqual(-40, measureRealizationRects[i].X - measureRealizationRects[i - 1].X);
                    Verify.AreEqual(-40, measureRealizationRects[i].Y - measureRealizationRects[i - 1].Y);
                    Verify.AreEqual(80, measureRealizationRects[i].Width - measureRealizationRects[i - 1].Width);
                    Verify.AreEqual(80, measureRealizationRects[i].Height - measureRealizationRects[i - 1].Height);

                    Verify.AreEqual(-40, arrangeRealizationRects[i].X - arrangeRealizationRects[i - 1].X);
                    Verify.AreEqual(-40, arrangeRealizationRects[i].Y - arrangeRealizationRects[i - 1].Y);
                    Verify.AreEqual(80, arrangeRealizationRects[i].Width - arrangeRealizationRects[i - 1].Width);
                    Verify.AreEqual(80, arrangeRealizationRects[i].Height - arrangeRealizationRects[i - 1].Height);
                }
            });
        }

        // Scenario: a virtualizing layout whose extent is as wide as the viewport, then one that fits in the viewport and
        //           later grows past it, as when items are appended.
        // Expected: the cache buffer grows only where the extent goes on: vertically to its full size and not sideways
        //           in the first case, not at all in the second until the extent grows, then vertically to full size.
        // A failure means: ItemsRepeater runs layout passes, one per frame, that realize nothing, or never caches items
        //           appended to a list that used to fit.
        [TestMethod]
        [TestProperty("Description", "Verifies the cache buffer does not grow past the layout extent, and grows again when the extent does.")]
        public void CacheBufferDoesNotGrowPastLayoutExtent()
        {
            foreach (var extent in new[] { new Size(400, 2000), new Size(300, 300) })
            {
                ScrollPresenter scrollPresenter = null;
                ItemsRepeater repeater = null;
                var currentExtent = extent;
                var measureRealizationRects = new List<Rect>();
                var fullHeightEvent = new ManualResetEvent(initialState: false);
                var framesEvent = new ManualResetEvent(initialState: false);
                int frames = 0;

                // The buffer grows by one step per frame. 60 frames leave time for the 10 steps to a full buffer, so an
                // extent that fits in the viewport would show growth if there were any.
                EventHandler<object> onRendering = (sender, args) =>
                {
                    if (++frames == 60)
                    {
                        framesEvent.Set();
                    }
                };

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment($"Layout extent {extent}, viewport 400 x 400.");
                    scrollPresenter = new ScrollPresenter { Width = 400, Height = 400 };
                    repeater = new ItemsRepeater()
                    {
                        Layout = new MockVirtualizingLayout
                        {
                            MeasureLayoutFunc = (availableSize, context) =>
                            {
                                measureRealizationRects.Add(((VirtualizingLayoutContext)context).RealizationRect);
                                return currentExtent;
                            },
                            ArrangeLayoutFunc = (finalSize, context) =>
                            {
                                if (((VirtualizingLayoutContext)context).RealizationRect.Height == scrollPresenter.Height * (repeater.VerticalCacheLength + 1))
                                {
                                    fullHeightEvent.Set();
                                }

                                return finalSize;
                            }
                        }
                    };

                    scrollPresenter.Content = repeater;
                    Content = scrollPresenter;
                    CompositionTarget.Rendering += onRendering;
                });

                if (extent.Height > 400 && !fullHeightEvent.WaitOne(500000)) Verify.Fail("Cache full height never reached.");
                if (!framesEvent.WaitOne(500000)) Verify.Fail("Frames never rendered.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    CompositionTarget.Rendering -= onRendering;
                    Log.Comment($"Measure passes: {measureRealizationRects.Count}, last realization window: {measureRealizationRects.Last()}");
                    if (extent.Height > scrollPresenter.Height)
                    {
                        var cacheLength = repeater.VerticalCacheLength;
                        Verify.AreEqual(
                            new Rect(0, -cacheLength / 2 * scrollPresenter.Height, scrollPresenter.Width, (1 + cacheLength) * scrollPresenter.Height),
                            measureRealizationRects.Last(),
                            "The window grows to its full height and not sideways.");
                        Verify.IsTrue(measureRealizationRects.All(rect => rect.X >= 0 && rect.Width <= scrollPresenter.Width), "Never wider than the viewport.");
                    }
                    else
                    {
                        Verify.AreEqual(new Rect(0, 0, scrollPresenter.Width, scrollPresenter.Height), measureRealizationRects.Last(),
                            "The window stays the viewport: the extent fits in it.");
                        Verify.IsLessThanOrEqual(measureRealizationRects.Count, 3, "No growth passes.");

                        Log.Comment("Grow the extent past the viewport, as when items are appended.");
                        currentExtent = new Size(extent.Width, 2000);
                        repeater.InvalidateMeasure();
                    }
                });

                if (extent.Height <= 400)
                {
                    if (!fullHeightEvent.WaitOne(500000)) Verify.Fail("Cache full height never reached after the extent grew.");
                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        Log.Comment($"Measure passes: {measureRealizationRects.Count}, last realization window: {measureRealizationRects.Last()}");
                        var cacheLength = repeater.VerticalCacheLength;
                        Verify.AreEqual(
                            new Rect(0, -cacheLength / 2 * scrollPresenter.Height, scrollPresenter.Width, (1 + cacheLength) * scrollPresenter.Height),
                            measureRealizationRects.Last(),
                            "The window grows again to its full height and not sideways.");
                        Verify.IsTrue(measureRealizationRects.All(rect => rect.X >= 0 && rect.Width <= scrollPresenter.Width), "Never wider than the viewport.");
                    });
                }

                RunOnUIThread.Execute(() =>
                {
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }

        // Scenario: an ItemsRepeater whose items fit in its ScrollPresenter, loaded and then given a new ItemsSource of the
        //           same size, so its cache buffer never grows.
        // Expected: every realized item becomes a scroll anchor candidate after each step.
        // A failure means: a list that fits in its viewport has no scroll anchor candidates until unrelated layout work.
        [TestMethod]
        [TestProperty("Description", "Verifies arranged items become scroll anchor candidates when the cache buffer does not grow.")]
        public void ArrangedItemsBecomeScrollAnchorCandidatesWithoutCacheGrowth()
        {
            const int itemCount = 5;
            ItemsRepeater repeater = null;
            var framesEvent = new ManualResetEvent(initialState: false);
            int frames = 0;

            // Waits enough frames for any layout pass the repeater schedules after a change.
            EventHandler<object> onRendering = (sender, args) =>
            {
                if (++frames == 60)
                {
                    framesEvent.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater()
                {
                    ItemsSource = Enumerable.Range(0, itemCount).Select(i => $"Item {i}").ToList(),
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Height='40'/>
                          </DataTemplate>")
                };

                Content = new ScrollPresenter { Width = 400, Height = 400, Content = repeater };
                CompositionTarget.Rendering += onRendering;
            });

            foreach (var step in new[] { "After loading", "After a same-sized ItemsSource replacement" })
            {
                if (!framesEvent.WaitOne(DefaultWaitTimeInMS)) Verify.Fail("Frames never rendered.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var elements = Enumerable.Range(0, itemCount).Select(i => repeater.TryGetElement(i)).ToList();
                    Log.Comment($"{step}: {elements.Count(e => e != null)} realized, {elements.Count(e => e != null && e.CanBeScrollAnchor)} anchor candidates.");
                    Verify.IsTrue(elements.All(e => e != null && e.CanBeScrollAnchor), $"{step}, every item is a scroll anchor candidate.");

                    if (step == "After loading")
                    {
                        frames = 0;
                        framesEvent.Reset();
                        repeater.ItemsSource = Enumerable.Range(0, itemCount).Select(i => $"New item {i}").ToList();
                    }
                });
            }

            RunOnUIThread.Execute(() =>
            {
                CompositionTarget.Rendering -= onRendering;
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        // Scenario: a 30-item ItemsRepeater in a ScrollPresenter whose cache buffer has stopped growing at the layout
        //           extent, zoomed out to 0.5 without animation.
        // Expected: every realized item is a scroll anchor candidate after the zoom, including items realized for it.
        // A failure means: after a zoom, scroll anchoring ignores the repeater's items until unrelated layout work.
        [TestMethod]
        [TestProperty("Description", "Verifies realized items are scroll anchor candidates after a non-animated zoom-out.")]
        public void RealizedItemsAreScrollAnchorCandidatesAfterZoomOut()
        {
            const int itemCount = 30;
            ScrollPresenter scrollPresenter = null;
            ItemsRepeater repeater = null;
            var zoomCompletedEvent = new AutoResetEvent(initialState: false);
            var framesEvent = new ManualResetEvent(initialState: false);
            int frames = 0;

            // Waits enough frames for the cache buffer growth and any layout pass the repeater schedules after a change.
            EventHandler<object> onRendering = (sender, args) =>
            {
                if (++frames == 60)
                {
                    framesEvent.Set();
                }
            };

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater()
                {
                    ItemsSource = Enumerable.Range(0, itemCount).Select(i => $"Item {i}").ToList(),
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <TextBlock Text='{Binding}' Height='40'/>
                          </DataTemplate>")
                };

                scrollPresenter = new ScrollPresenter { Width = 400, Height = 400, Content = repeater };
                scrollPresenter.ZoomCompleted += (sender, args) => zoomCompletedEvent.Set();
                Content = scrollPresenter;
                CompositionTarget.Rendering += onRendering;
            });

            if (!framesEvent.WaitOne(DefaultWaitTimeInMS)) Verify.Fail("Frames never rendered.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                frames = 0;
                framesEvent.Reset();
                scrollPresenter.ZoomTo(0.5f, Vector2.Zero, new ScrollingZoomOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });

            Verify.IsTrue(zoomCompletedEvent.WaitOne(DefaultWaitTimeInMS), "Zoom completed.");
            if (!framesEvent.WaitOne(DefaultWaitTimeInMS)) Verify.Fail("Frames never rendered.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                CompositionTarget.Rendering -= onRendering;
                var realized = Enumerable.Range(0, itemCount).Select(i => repeater.TryGetElement(i)).Where(e => e != null).ToList();
                Log.Comment($"Zoom factor {scrollPresenter.ZoomFactor}: {realized.Count} realized, {realized.Count(e => e.CanBeScrollAnchor)} anchor candidates.");
                Verify.AreEqual(0.5f, scrollPresenter.ZoomFactor);
                Verify.IsGreaterThan(realized.Count, 0);
                Verify.IsTrue(realized.All(e => e.CanBeScrollAnchor), "Every realized item is a scroll anchor candidate.");
                Content = null;
            });
            IdleSynchronizer.Wait();
        }

        [TestMethod]
        public void CanBringIntoViewElements()
        {
            ScrollPresenter scrollPresenter = null;
            ItemsRepeater itemsRepeater = null;
            var rootLoadedEvent = new AutoResetEvent(initialState: false);
            var viewChangedEvent = new AutoResetEvent(initialState: false);
            var waitingForIndex = -1;
            var indexRealized = new AutoResetEvent(initialState: false);
            var viewChangedOffsets = new List<double>();

            RunOnUIThread.Execute(() =>
            {
                var lorem = "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Etiam laoreet erat vel massa rutrum, eget mollis massa vulputate. Vivamus semper augue leo, eget faucibus nulla mattis nec. Donec scelerisque lacus at dui ultricies, eget auctor ipsum placerat. Integer aliquet libero sed nisi eleifend, nec rutrum arcu lacinia. Sed a sem et ante gravida congue sit amet ut augue. Donec quis pellentesque urna, non finibus metus. Proin sed ornare tellus. Lorem ipsum dolor sit amet, consectetur adipiscing elit. Etiam laoreet erat vel massa rutrum, eget mollis massa vulputate. Vivamus semper augue leo, eget faucibus nulla mattis nec. Donec scelerisque lacus at dui ultricies, eget auctor ipsum placerat. Integer aliquet libero sed nisi eleifend, nec rutrum arcu lacinia. Sed a sem et ante gravida congue sit amet ut augue. Donec quis pellentesque urna, non finibus metus. Proin sed ornare tellus.";
                var root = (Grid)XamlReader.Load(TestUtilities.ProcessTestXamlForRepo(
                     @"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' 
                             xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                             xmlns:controls='using:Microsoft.UI.Xaml.Controls' 
                             xmlns:primitives='using:Microsoft.UI.Xaml.Controls.Primitives'> 
                         <Grid.Resources>
                           <controls:StackLayout x:Name='VerticalStackLayout'/>
                           <controls:RecyclingElementFactory x:Key='ElementFactory'>
                             <controls:RecyclingElementFactory.RecyclePool>
                               <controls:RecyclePool/>
                             </controls:RecyclingElementFactory.RecyclePool>
                             <DataTemplate x:Key='ItemTemplate'>
                               <Border Background='LightGray' Margin='5' Height='94'>
                                 <TextBlock Text='{Binding}' TextWrapping='WrapWholeWords'/>
                               </Border>
                             </DataTemplate>
                           </controls:RecyclingElementFactory>
                         </Grid.Resources>
                         <primitives:ScrollPresenter x:Name='ScrollPresenter' Width='400' Height='600' ContentOrientation='Vertical' Background='Gray'>
                           <controls:ItemsRepeater
                             x:Name='ItemsRepeater'
                             ItemTemplate='{StaticResource ElementFactory}'
                             Layout='{StaticResource VerticalStackLayout}'
                             HorizontalCacheLength='0'
                             VerticalCacheLength='0'/>
                         </primitives:ScrollPresenter>
                       </Grid>"));

                var elementFactory = (RecyclingElementFactory)root.Resources["ElementFactory"];
                scrollPresenter = (ScrollPresenter)root.FindName("ScrollPresenter");
                itemsRepeater = (ItemsRepeater)root.FindName("ItemsRepeater");

                itemsRepeater.ElementPrepared += (sender, args) =>
                {
                    Log.Comment($"ItemsRepeater.ElementPrepared - Realized index: {args.Index}. Waiting for index: {waitingForIndex}");
                    if (args.Index == waitingForIndex)
                    {
                        indexRealized.Set();
                    }
                };

                var items = Enumerable.Range(0, 400).Select(i => string.Format("{0}: {1}", i, lorem.Substring(0, 250)));

                itemsRepeater.ItemsSource = items;

                scrollPresenter.ViewChanged += (o, e) =>
                {
                    Log.Comment($"ScrollPresenter.ViewChanged - VerticalOffset: {scrollPresenter.VerticalOffset}");
                    viewChangedOffsets.Add(scrollPresenter.VerticalOffset);
                    viewChangedEvent.Set();
                };

                scrollPresenter.BringingIntoView += (o, e) =>
                {
                    Log.Comment("ScrollPresenter.BringingIntoView - ");
                    Log.Comment($"    TargetVerticalOffset: {e.TargetVerticalOffset}");
                    Log.Comment($"    RequestEventArgs.AnimationDesired: {e.RequestEventArgs.AnimationDesired}");
                    Log.Comment($"    RequestEventArgs.Handled: {e.RequestEventArgs.Handled}");
                    Log.Comment($"    RequestEventArgs.VerticalAlignmentRatio: {e.RequestEventArgs.VerticalAlignmentRatio}");
                    Log.Comment($"    RequestEventArgs.VerticalOffset: {e.RequestEventArgs.VerticalOffset}");
                    Log.Comment($"    RequestEventArgs.TargetRect: {e.RequestEventArgs.TargetRect}");
                };

                root.Loaded += delegate {
                    rootLoadedEvent.Set();
                };

                Content = root;
            });
            Verify.IsTrue(rootLoadedEvent.WaitOne(DefaultWaitTimeInMS));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("\r\nStartBringIntoView for item index 100, w/ 0.5 vertical alignment.");
                waitingForIndex = 96;
                viewChangedEvent.Reset();
                indexRealized.Reset();
                itemsRepeater.GetOrCreateElement(100).StartBringIntoView(new BringIntoViewOptions {
                    VerticalAlignmentRatio = 0.5
                });
                itemsRepeater.UpdateLayout();
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTimeInMS));
            Verify.IsTrue(indexRealized.WaitOne(DefaultWaitTimeInMS));
            IdleSynchronizer.Wait();

            Log.Comment($"ScrollPresenter.ViewChanged - Count: {viewChangedOffsets.Count}");
            Verify.AreEqual(1, viewChangedOffsets.Count);
            viewChangedOffsets.Clear();

            ValidateRealizedRange(itemsRepeater, 96, 103);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("\r\nStartBringIntoView for item index 103 (already realized) w/ animation.");
                waitingForIndex = 107;
                viewChangedEvent.Reset();
                indexRealized.Reset();
                itemsRepeater.TryGetElement(103).StartBringIntoView(new BringIntoViewOptions
                {
                    VerticalAlignmentRatio = 0.5,
                    AnimationDesired = true
                });
                itemsRepeater.UpdateLayout();
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTimeInMS));
            Verify.IsTrue(indexRealized.WaitOne(DefaultWaitTimeInMS));
            IdleSynchronizer.Wait();

            Log.Comment("Waiting for animation to settle at final vertical offset.");
            CompositionPropertySpy.SynchronouslyTickUIThread(32);

            Log.Comment($"ScrollPresenter.ViewChanged - Count: {viewChangedOffsets.Count}");
            Verify.IsLessThanOrEqual(1, viewChangedOffsets.Count);
            viewChangedOffsets.Clear();

            ValidateRealizedRange(itemsRepeater, 99, 107);

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("\r\nStartBringIntoView for disconnected item index 0, to the top w/ unfulfilled animation and 0.5 vertical alignment.");
                waitingForIndex = 6;
                viewChangedEvent.Reset();
                indexRealized.Reset();
                itemsRepeater.GetOrCreateElement(0).StartBringIntoView(new BringIntoViewOptions
                {
                    VerticalAlignmentRatio = 0.5,
                    AnimationDesired = true
                });
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTimeInMS));
            Verify.IsTrue(indexRealized.WaitOne(DefaultWaitTimeInMS));
            IdleSynchronizer.Wait();

            Log.Comment($"ScrollPresenter.ViewChanged - Count: {viewChangedOffsets.Count}");
            Verify.AreEqual(1, viewChangedOffsets.Count);
            viewChangedOffsets.Clear();

            ValidateRealizedRange(itemsRepeater, 0, 6);

            RunOnUIThread.Execute(() =>
            {
                // You can't align the first item in the middle obviously.
                Verify.AreEqual(0.0, scrollPresenter.VerticalOffset);

                Log.Comment("\r\nStartBringIntoView for item index 20.");
                waitingForIndex = 26;
                viewChangedEvent.Reset();
                indexRealized.Reset();
                itemsRepeater.GetOrCreateElement(20).StartBringIntoView(new BringIntoViewOptions
                {
                    VerticalAlignmentRatio = 0.0
                });
                itemsRepeater.UpdateLayout();
            });

            Verify.IsTrue(viewChangedEvent.WaitOne(DefaultWaitTimeInMS));
            Verify.IsTrue(indexRealized.WaitOne(DefaultWaitTimeInMS));
            IdleSynchronizer.Wait();

            Log.Comment($"ScrollPresenter.ViewChanged - Count: {viewChangedOffsets.Count}");
            Verify.AreEqual(1, viewChangedOffsets.Count);

            ValidateRealizedRange(itemsRepeater, 19, 26);
        }

        private void ValidateRealizedRange(
            ItemsRepeater itemsRepeater,
            int expectedFirstItemIndex,
            int expectedLastItemIndex)
        {
            Log.Comment("Validating Realized Range...");
            int actualFirstItemIndex = -1;
            int actualLastItemIndex = -1;
            int itemIndex = 0;

            RunOnUIThread.Execute(() =>
            {
                var items = itemsRepeater.ItemsSource as IEnumerable<string>;

                foreach (var item in items)
                {
                    var itemElement = itemsRepeater.TryGetElement(itemIndex);

                    if (itemElement != null)
                    {
                        actualFirstItemIndex =
                            actualFirstItemIndex == -1 ?
                            itemIndex :
                            actualFirstItemIndex;
                        actualLastItemIndex = itemIndex;

                        Log.Comment($"Realized Index - {itemIndex}");
                    }

                    ++itemIndex;
                }
            });

            Log.Comment($"FirstItemIndex - {expectedFirstItemIndex}  {actualFirstItemIndex}");
            Log.Comment($"LastItemIndex  - {expectedLastItemIndex}  {actualLastItemIndex}");
            Verify.AreEqual(expectedFirstItemIndex, actualFirstItemIndex);
            Verify.AreEqual(expectedLastItemIndex, actualLastItemIndex);
        }

        public sealed class VariableHeightStackItem
        {
            public double Height { get; set; }
            public double DesiredWidth { get; set; }
            public string Label { get; set; }
            public List<string> Details => new List<string> { Label };
        }

        private static List<VariableHeightStackItem> CreateVariableHeightStackItems()
        {
            return new List<VariableHeightStackItem>
            {
                new VariableHeightStackItem { Height = 74, DesiredWidth = 740, Label = "Item01" },
                new VariableHeightStackItem { Height = 74, DesiredWidth = 791, Label = "Item02" },
                new VariableHeightStackItem { Height = 74, DesiredWidth = 740, Label = "Item03" },
                new VariableHeightStackItem { Height = 74, DesiredWidth = 1097, Label = "Item04" },
                new VariableHeightStackItem { Height = 74, DesiredWidth = 683, Label = "Item05" },
                new VariableHeightStackItem { Height = 74, DesiredWidth = 709, Label = "Item06" },
                new VariableHeightStackItem { Height = 74, DesiredWidth = 704, Label = "Item07" },
                new VariableHeightStackItem { Height = 122, DesiredWidth = 737, Label = "Item08" },
                new VariableHeightStackItem { Height = 122, DesiredWidth = 737, Label = "Item09" },
                new VariableHeightStackItem { Height = 122, DesiredWidth = 1018, Label = "Item10" },
                new VariableHeightStackItem { Height = 137, DesiredWidth = 1006, Label = "Item11" },
                new VariableHeightStackItem { Height = 137, DesiredWidth = 1012, Label = "Item12" },
                new VariableHeightStackItem { Height = 153, DesiredWidth = 1111, Label = "Item13" },
            };
        }

        [TestMethod]
        [TestProperty("Description", "Verifies animated ScrollTo(0, 0) on a ScrollView containing a variable-height StackLayout ItemsRepeater does not enter a layout cycle or corrupt extent.")]
        public void AnimatedScrollToTopWithVariableHeightStackLayoutDoesNotCycle()
        {
            ScrollView scrollView = null;
            ItemsRepeater repeater = null;
            var scrollCompleted = new AutoResetEvent(false);
            int expectedCorrelationId = -1;
            int preparedCountDuringTopScroll = 0;
            int clearingCountDuringTopScroll = 0;
            int maxSameItemClearsInLayoutPass = 0;
            var clearsInLayoutPass = new Dictionary<int, int>();
            double preScrollExtent = 0.0;
            double maxExtentDuringTopScroll = 0.0;
            bool trackingTopScroll = false;
            bool sawKeyFrameAnimation = false;

            var items = CreateVariableHeightStackItems();

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater
                {
                    HorizontalCacheLength = 2,
                    VerticalCacheLength = 2,
                    Layout = new StackLayout { Orientation = Orientation.Vertical, Spacing = 4 },
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Border Height='{Binding Height}' MinWidth='{Binding DesiredWidth}' Padding='12' HorizontalAlignment='Stretch'>
                                <TextBlock Text='{Binding Label}' VerticalAlignment='Center' />
                            </Border>
                        </DataTemplate>"),
                    ItemsSource = items,
                };
                Grid.SetRow(repeater, 2);

                repeater.ElementPrepared += (_, _) =>
                {
                    if (trackingTopScroll)
                    {
                        preparedCountDuringTopScroll++;
                    }
                };
                repeater.ElementClearing += (_, args) =>
                {
                    if (trackingTopScroll)
                    {
                        clearingCountDuringTopScroll++;
                        int index = repeater.GetElementIndex(args.Element);
                        int count = clearsInLayoutPass.TryGetValue(index, out int existing) ? existing + 1 : 1;
                        clearsInLayoutPass[index] = count;
                        maxSameItemClearsInLayoutPass = Math.Max(maxSameItemClearsInLayoutPass, count);
                    }
                };
                repeater.LayoutUpdated += (_, _) => clearsInLayoutPass.Clear();

                var pageContent = new Grid { RowSpacing = 12 };
                pageContent.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
                pageContent.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
                pageContent.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
                pageContent.Children.Add(new Border { Height = 32 });
                var collapsedRow = new Border { Visibility = Visibility.Collapsed };
                Grid.SetRow(collapsedRow, 1);
                pageContent.Children.Add(collapsedRow);
                pageContent.Children.Add(repeater);

                var pagePadding = new Grid { Padding = new Thickness(0, 8, 0, 48) };
                pagePadding.Children.Add(new ContentPresenter { Content = pageContent });

                scrollView = new ScrollView
                {
                    Width = 1183,
                    Height = 566,
                    HorizontalScrollBarVisibility = ScrollingScrollBarVisibility.Hidden,
                    HorizontalScrollMode = ScrollingScrollMode.Disabled,
                    VerticalScrollBarVisibility = ScrollingScrollBarVisibility.Auto,
                    VerticalScrollMode = ScrollingScrollMode.Auto,
                    IsTabStop = true,
                    Content = new Border { Padding = new Thickness(24, 0, 24, 0), Child = pagePadding },
                };

                scrollView.ExtentChanged += (_, _) =>
                {
                    if (trackingTopScroll)
                    {
                        maxExtentDuringTopScroll = Math.Max(maxExtentDuringTopScroll, scrollView.ExtentHeight);
                    }
                };
                scrollView.ScrollAnimationStarting += (_, args) =>
                {
                    if (trackingTopScroll && args.Animation is Microsoft.UI.Composition.Vector3KeyFrameAnimation kf)
                    {
                        sawKeyFrameAnimation = true;
                        kf.Duration = TimeSpan.FromSeconds(4.0);
                    }
                };
                scrollView.ScrollCompleted += (_, args) =>
                {
                    if (args.CorrelationId == expectedCorrelationId)
                    {
                        scrollCompleted.Set();
                    }
                };

                Content = scrollView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            // Reach the bottom with upper items recycled so animated scroll-to-top crosses the extent-estimation boundary.
            RunOnUIThread.Execute(() =>
            {
                scrollCompleted.Reset();
                expectedCorrelationId = scrollView.ScrollTo(0, 959, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });
            Verify.IsTrue(scrollCompleted.WaitOne(DefaultWaitTimeInMS), "Initial jump to bottom must complete.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                scrollCompleted.Reset();
                expectedCorrelationId = scrollView.AddScrollVelocity(new Vector2(0, 2500f), new Vector2(0, 0.999f));
            });
            Verify.IsTrue(scrollCompleted.WaitOne(DefaultWaitTimeInMS), "Downward inertia scroll must settle.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(repeater.TryGetElement(0), "Precondition: item 0 must be recycled before animated scroll-to-top.");
                Verify.IsNull(repeater.TryGetElement(1), "Precondition: item 1 must be recycled before animated scroll-to-top.");
                preScrollExtent = scrollView.ExtentHeight;
                maxExtentDuringTopScroll = preScrollExtent;
                trackingTopScroll = true;
                scrollCompleted.Reset();
                expectedCorrelationId = scrollView.ScrollTo(0, 0, new ScrollingScrollOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore));
            });
            Verify.IsTrue(scrollCompleted.WaitOne(TimeSpan.FromSeconds(10)), "Animated ScrollTo(0, 0) must complete without a layout cycle.");
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(sawKeyFrameAnimation, "ScrollAnimationStarting must have provided a Vector3KeyFrameAnimation.");
                Verify.AreEqual(0.0, scrollView.VerticalOffset, "Animated ScrollTo(0, 0) must reach offset 0.");
                Verify.AreEqual(ScrollingInteractionState.Idle, scrollView.State);
                // Header + spacing + padding = 52 DIP, leaving 514 DIP for items; items 0..6 start at 0..468 DIP.
                for (int i = 0; i <= 6; i++)
                {
                    Verify.IsNotNull(repeater.TryGetElement(i), $"Visible item {i} must be realized at offset 0.");
                }
                // Extent must stay bounded by the pre-scroll height rather than spiking via the 60-measure shortcut.
                Verify.IsLessThanOrEqual(maxExtentDuringTopScroll, preScrollExtent + 0.5, $"Extent must not spike above pre-scroll height {preScrollExtent} (observed {maxExtentDuringTopScroll}).");
                // LayoutUpdated ends each layout pass. One pass uses at most three realization windows: one for the previous offset, if a
                // measure was queued before the scroller moved, and two for the current offset, after which the reversal is suppressed. An
                // item is prepared again between two clears, so it is cleared at most twice. Without the fix it is cleared about 20 times.
                Verify.IsLessThanOrEqual(maxSameItemClearsInLayoutPass, 2, $"Same item must not oscillate prepare/clear in one layout pass (observed {maxSameItemClearsInLayoutPass} clears).");
                // The totals depend on how many frames and queued passes hit the offsets where an item flips, so they are only logged.
                Log.Comment($"Prepared {preparedCountDuringTopScroll} and cleared {clearingCountDuringTopScroll} items during scroll-to-top.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies animated ScrollTo(0, 0) with zero cache length and variable-height StackLayout settles without cycling and keeps every visible item realized.")]
        public void AnimatedScrollToTopWithZeroCacheVariableHeightStackLayoutCoversViewport()
        {
            ScrollView scrollView = null;
            ItemsRepeater repeater = null;
            var scrollCompleted = new AutoResetEvent(false);
            int expectedCorrelationId = -1;
            int preparedCountDuringTopScroll = 0;
            int clearingCountDuringTopScroll = 0;
            bool trackingTopScroll = false;

            var items = CreateVariableHeightStackItems();

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater
                {
                    HorizontalCacheLength = 0,
                    VerticalCacheLength = 0,
                    Layout = new StackLayout { Orientation = Orientation.Vertical, Spacing = 4 },
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Border Height='{Binding Height}' MinWidth='{Binding DesiredWidth}' />
                        </DataTemplate>"),
                    ItemsSource = items,
                };
                repeater.ElementPrepared += (_, _) =>
                {
                    if (trackingTopScroll)
                    {
                        preparedCountDuringTopScroll++;
                    }
                };
                repeater.ElementClearing += (_, _) =>
                {
                    if (trackingTopScroll)
                    {
                        clearingCountDuringTopScroll++;
                    }
                };

                scrollView = new ScrollView
                {
                    Width = 1183,
                    Height = 566,
                    Content = repeater,
                };
                scrollView.ScrollAnimationStarting += (_, args) =>
                {
                    if (trackingTopScroll && args.Animation is Microsoft.UI.Composition.Vector3KeyFrameAnimation kf)
                    {
                        kf.Duration = TimeSpan.FromSeconds(1.5);
                    }
                };
                scrollView.ScrollCompleted += (_, args) =>
                {
                    if (args.CorrelationId == expectedCorrelationId)
                    {
                        scrollCompleted.Set();
                    }
                };

                Content = scrollView;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                scrollCompleted.Reset();
                expectedCorrelationId = scrollView.ScrollTo(0, 900, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
            });
            Verify.IsTrue(scrollCompleted.WaitOne(DefaultWaitTimeInMS));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(repeater.TryGetElement(0), "Precondition: item 0 is recycled at the bottom with zero cache.");
                trackingTopScroll = true;
                scrollCompleted.Reset();
                expectedCorrelationId = scrollView.ScrollTo(0, 0, new ScrollingScrollOptions(ScrollingAnimationMode.Enabled, ScrollingSnapPointsMode.Ignore));
            });
            Verify.IsTrue(scrollCompleted.WaitOne(TimeSpan.FromSeconds(10)));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, scrollView.VerticalOffset);
                Verify.AreEqual(ScrollingInteractionState.Idle, scrollView.State);
                // Items 0..6 are 74 DIP each + 4 DIP spacing and item 7 is 122 DIP (starts at 7*78 = 546 DIP < 566 DIP viewport): all 8 must be realized.
                for (int i = 0; i <= 7; i++)
                {
                    Verify.IsNotNull(repeater.TryGetElement(i), $"Visible item {i} must be realized at offset 0.");
                }
                // A cycle ends this test with a layout cycle error. The totals grow with the frame rate, so they are only logged.
                Log.Comment($"Prepared {preparedCountDuringTopScroll} and cleared {clearingCountDuringTopScroll} items during scroll-to-top.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an equal-and-opposite LayoutOrigin oscillation at a stationary ScrollPresenter viewport breaks on the LayoutUpdated path without a layout cycle.")]
        public void OscillatingLayoutOriginAtStationaryViewportBreaksCycle()
        {
            int measureCount = 0;

            RunOnUIThread.Execute(() =>
            {
                var layout = new MockVirtualizingLayout
                {
                    MeasureLayoutFunc = (availableSize, context) =>
                    {
                        measureCount++;
                        if (context.RealizationRect.Height > 0)
                        {
                            // Alternate LayoutOrigin between -27 and 0 across the threshold while keeping
                            // DesiredSize constant so the unfulfilled shift loops via LayoutUpdated.
                            context.LayoutOrigin = context.RealizationRect.Y >= -10.0
                                ? new Point(0, -27)
                                : new Point(0, 0);
                        }
                        return new Size(200, 600);
                    },
                    ArrangeLayoutFunc = (finalSize, context) => finalSize,
                };

                var repeater = new ItemsRepeater
                {
                    HorizontalCacheLength = 0,
                    VerticalCacheLength = 0,
                    Layout = layout,
                };

                var scrollPresenter = new ScrollPresenter
                {
                    Width = 200,
                    Height = 300,
                    Content = repeater,
                };

                Content = scrollPresenter;
                Content.UpdateLayout();

                Verify.IsGreaterThanOrEqual(measureCount, 4, $"Oscillation must exercise the LayoutUpdated reversal path (observed {measureCount} measures).");
                Verify.IsLessThanOrEqual(measureCount, 6, $"Equal-and-opposite LayoutOrigin oscillation must break cleanly (observed {measureCount} measures).");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies opposite unfulfilled shifts in separate settled layouts at the same scroll offset each still receive their normal follow-up measure pass.")]
        public void SeparateOppositeLayoutShiftsAfterSettlingBothReceiveFollowUpMeasure()
        {
            double targetOriginY = 0;
            int measureCount = 0;
            ItemsRepeater repeater = null;

            RunOnUIThread.Execute(() =>
            {
                var layout = new MockVirtualizingLayout
                {
                    MeasureLayoutFunc = (availableSize, context) =>
                    {
                        measureCount++;
                        context.LayoutOrigin = new Point(0, targetOriginY);
                        return new Size(200, 600);
                    },
                    ArrangeLayoutFunc = (finalSize, context) => finalSize,
                };

                repeater = new ItemsRepeater
                {
                    HorizontalCacheLength = 0,
                    VerticalCacheLength = 0,
                    Layout = layout,
                };

                var scrollPresenter = new ScrollPresenter
                {
                    Width = 200,
                    Height = 300,
                    Content = repeater,
                };

                Content = scrollPresenter;
                Content.UpdateLayout();

                // First layout sequence: unfulfilled shift (+40) at stationary offset 0, then settle.
                measureCount = 0;
                targetOriginY = -40;
                repeater.InvalidateMeasure();
                Content.UpdateLayout();
                int expandMeasures = measureCount;
                Verify.IsGreaterThanOrEqual(expandMeasures, 2,
                    $"First layout shift must trigger its normal follow-up measure pass (observed {expandMeasures}).");

                // Separate second layout sequence at the same offset 0 with equal-and-opposite shift (-40):
                // history must have cleared once the first layout settled, so this shift also gets its follow-up measure.
                measureCount = 0;
                targetOriginY = 0;
                repeater.InvalidateMeasure();
                Content.UpdateLayout();
                int collapseMeasures = measureCount;
                Verify.IsGreaterThanOrEqual(collapseMeasures, 2,
                    $"Opposite shift in a separate settled layout must still receive its follow-up measure pass (observed {collapseMeasures}).");

                // Also verify a repeater placed below a header (nonzero visible-window origin) clears history on settle.
                targetOriginY = 0;
                var nestedRepeater = new ItemsRepeater
                {
                    HorizontalCacheLength = 0,
                    VerticalCacheLength = 0,
                    Layout = layout,
                };
                var container = new StackPanel();
                container.Children.Add(new Border { Height = 52 });
                container.Children.Add(nestedRepeater);
                Content = new ScrollPresenter
                {
                    Width = 200,
                    Height = 300,
                    Content = container,
                };
                Content.UpdateLayout();

                measureCount = 0;
                targetOriginY = -40;
                nestedRepeater.InvalidateMeasure();
                Content.UpdateLayout();
                int nestedExpandMeasures = measureCount;
                Verify.IsGreaterThanOrEqual(nestedExpandMeasures, 2,
                    $"Header-offset repeater expand must trigger its follow-up measure pass (observed {nestedExpandMeasures}).");

                measureCount = 0;
                targetOriginY = 0;
                nestedRepeater.InvalidateMeasure();
                Content.UpdateLayout();
                int nestedCollapseMeasures = measureCount;
                Verify.IsGreaterThanOrEqual(nestedCollapseMeasures, 2,
                    $"Header-offset repeater opposite collapse after settling must still receive its follow-up measure pass (observed {nestedCollapseMeasures}).");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies fractional (0.5/1.0 DIP) oscillations via EffectiveViewportChanged, header-offset reversal reconciliation (including +80/-40/+40 with existing compensation), asymmetric shifts (+40/-20) under a header, and horizontal X-axis oscillation/settle.")]
        public void ViewportShiftEdgeCasesBreakCyclesAndPreserveRealizationWindows()
        {
            RunOnUIThread.Execute(() =>
            {
                // 1. Fractional (0.5 DIP) and exact 1.0 DIP oscillations on a stationary Y axis driven through
                //    EffectiveViewportChanged must exercise both directions (+delta and -delta) and suppress the reversal.
                foreach (double delta in new[] { 0.5, 1.0 })
                {
                    int nonEmptyMeasures = 0;
                    bool sawNegativeOrigin = false;
                    bool sawZeroAfterNegative = false;
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Height > 0)
                            {
                                nonEmptyMeasures++;
                                if (nonEmptyMeasures == 1)
                                {
                                    sawNegativeOrigin = true;
                                    context.LayoutOrigin = new Point(0, -delta);
                                }
                                else if (nonEmptyMeasures == 2)
                                {
                                    sawZeroAfterNegative = true;
                                    context.LayoutOrigin = new Point(0, 0);
                                }
                                else
                                {
                                    context.LayoutOrigin = (nonEmptyMeasures % 2 == 1) ? new Point(0, -delta) : new Point(0, 0);
                                }
                            }
                            return new Size(200, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var header = new Border { Height = 0, UseLayoutRounding = false };
                    var repeater = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = layout, UseLayoutRounding = false };
                    var panel = new StackPanel { UseLayoutRounding = false };
                    panel.Children.Add(header);
                    panel.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel, UseLayoutRounding = false };
                    Content.UpdateLayout();

                    // Nudge header by 0.005 DIP (< ViewportRoundingTolerance = 0.01) so EffectiveViewportChanged
                    // fires with yShifted == false and UpdateViewport returning false; only ConsumeAxisPendingShift
                    // can request a follow-up measure.
                    header.Height = 0.005;
                    Content.UpdateLayout();
                    Verify.IsTrue(sawNegativeOrigin && sawZeroAfterNegative,
                        $"Both +/-{delta} DIP shift directions must be exercised (measures={nonEmptyMeasures}).");

                    int measuresBeforeReversalViewport = nonEmptyMeasures;
                    header.Height = 0.0;
                    Content.UpdateLayout();
                    Verify.AreEqual(measuresBeforeReversalViewport, nonEmptyMeasures,
                        $"Reversing -{delta} DIP shift must be suppressed without triggering another measure (before={measuresBeforeReversalViewport}, after={nonEmptyMeasures}).");
                }

                // 2a. Repeater below a 20-DIP header oscillating 0 -> -40 -> 0 in one layout sequence must reconcile
                //     retained m_unshiftableShift so a subsequent measure sees realization Y == -20 (not +20).
                {
                    int step = 0;
                    double lastRealizationY = double.NaN;
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            lastRealizationY = context.RealizationRect.Y;
                            if (context.RealizationRect.Height > 0)
                            {
                                step++;
                                context.LayoutOrigin = (step == 1) ? new Point(0, -40) : new Point(0, 0);
                            }
                            return new Size(200, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var nested = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = layout };
                    var panel = new StackPanel();
                    panel.Children.Add(new Border { Height = 20 });
                    panel.Children.Add(nested);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel };
                    Content.UpdateLayout();
                    Verify.AreEqual(2, step, $"0 -> -40 -> 0 oscillation should settle after 2 non-empty measures (observed {step}).");

                    // Trigger one fresh measure after the suppressed reversal reconciled m_unshiftableShift.
                    nested.InvalidateMeasure();
                    Content.UpdateLayout();
                    Verify.AreEqual(3, step);
                    Verify.IsLessThan(Math.Abs(lastRealizationY - (-20.0)), 1.5,
                        $"Header-offset repeater must reconcile suppressed unshiftable shift back to Y=-20 (observed {lastRealizationY}).");
                }

                // 2b. Header-offset repeater with existing compensation (+80, -40, +40 -> origins 0 -> -80 -> -40 -> -80):
                //     the suppressed +40 reversal of -40 shares the sign of current=+40 and must restore compensation
                //     to +80 so realization Y returns to -20 (-20 + -80 + 80), not -60 (-20 + -80 + 40).
                {
                    int step = 0;
                    double lastRealizationY = double.NaN;
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            lastRealizationY = context.RealizationRect.Y;
                            if (context.RealizationRect.Height > 0)
                            {
                                step++;
                                double originY = (step == 2) ? -40.0 : -80.0;
                                context.LayoutOrigin = new Point(0, originY);
                            }
                            return new Size(200, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var nested = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = layout };
                    var panel = new StackPanel();
                    panel.Children.Add(new Border { Height = 20 });
                    panel.Children.Add(nested);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel };
                    Content.UpdateLayout();
                    Verify.AreEqual(3, step, $"+80, -40, +40 sequence should settle after 3 non-empty measures (observed {step}).");

                    nested.InvalidateMeasure();
                    Content.UpdateLayout();
                    Verify.AreEqual(4, step);
                    Verify.IsLessThan(Math.Abs(lastRealizationY - (-20.0)), 1.5,
                        $"Reversal with existing compensation (+80, -40, +40) must restore realization Y=-20 rather than drifting to -60 (observed {lastRealizationY}).");
                }

                // 3. Asymmetric reversal (+40 followed by -20) below a header (so OnOwnerArranged retains
                //    m_unshiftableShift and -20 reaches ConsumeAxisPendingShift) must NOT be suppressed.
                {
                    int nonEmptyMeasures = 0;
                    var origins = new[] { -40.0, -20.0, -20.0 };
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Height > 0)
                            {
                                double y = origins[Math.Min(nonEmptyMeasures, origins.Length - 1)];
                                nonEmptyMeasures++;
                                context.LayoutOrigin = new Point(0, y);
                            }
                            return new Size(200, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var repeater = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = layout };
                    var panel = new StackPanel();
                    panel.Children.Add(new Border { Height = 20 });
                    panel.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel };
                    Content.UpdateLayout();
                    Verify.IsGreaterThanOrEqual(nonEmptyMeasures, 3,
                        $"Asymmetric reversal (+40 then -20) under a header must run its follow-up non-empty measure pass (observed {nonEmptyMeasures}).");
                }

                // 4. Horizontal (X-axis) oscillation breaks cleanly and separate settled X shifts both get follow-up measures.
                {
                    int oscMeasures = 0;
                    var oscLayout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            oscMeasures++;
                            if (context.RealizationRect.Width > 0)
                            {
                                context.LayoutOrigin = context.RealizationRect.X >= -10.0
                                    ? new Point(-27, 0)
                                    : new Point(0, 0);
                            }
                            return new Size(600, 200);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var oscRepeater = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = oscLayout };
                    Content = new ScrollPresenter { Width = 300, Height = 200, Content = oscRepeater };
                    Content.UpdateLayout();
                    Verify.IsLessThanOrEqual(oscMeasures, 6, $"Horizontal X-axis oscillation must break cleanly (observed {oscMeasures}).");

                    double targetX = 0;
                    int xMeasures = 0;
                    var xLayout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            xMeasures++;
                            context.LayoutOrigin = new Point(targetX, 0);
                            return new Size(600, 200);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var xRepeater = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = xLayout };
                    Content = new ScrollPresenter { Width = 300, Height = 200, Content = xRepeater };
                    Content.UpdateLayout();

                    xMeasures = 0;
                    targetX = -40;
                    xRepeater.InvalidateMeasure();
                    Content.UpdateLayout();
                    Verify.IsGreaterThanOrEqual(xMeasures, 2, $"Horizontal expand must run follow-up measure (observed {xMeasures}).");

                    xMeasures = 0;
                    targetX = 0;
                    xRepeater.InvalidateMeasure();
                    Content.UpdateLayout();
                    Verify.IsGreaterThanOrEqual(xMeasures, 2, $"Horizontal collapse after settling must run follow-up measure (observed {xMeasures}).");
                }

                // 5. Two-axis alternating oscillation on a repeater inset 20 DIPs on both axes:
                //    (0,0) -> (-40,-80) -> (0,-40) -> (-40,-80)... must break cleanly rather than alternating
                //    (false,true)/(true,false) forever across passes driven by the other axis.
                {
                    int step = 0;
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Height > 0 && context.RealizationRect.Width > 0)
                            {
                                step++;
                                context.LayoutOrigin = (step % 2 == 1) ? new Point(-40, -80) : new Point(0, -40);
                            }
                            return new Size(600, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var repeater = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = layout };
                    var grid = new Grid { Margin = new Thickness(20, 20, 0, 0) };
                    grid.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 300, Height = 300, ContentOrientation = ScrollingContentOrientation.Both, Content = grid };
                    Content.UpdateLayout();
                    Verify.IsLessThanOrEqual(step, 4, $"Two-axis alternating oscillation must break cleanly (observed {step}).");
                }

                // 6. Mixed LayoutUpdated (+40 under a header) followed by a stationary EffectiveViewportChanged (-40)
                //    must reconcile retained m_unshiftableShift without triggering another measure pass.
                {
                    int step = 0;
                    double lastRealizationY = double.NaN;
                    var header = new Border { Height = 20, UseLayoutRounding = false };
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            lastRealizationY = context.RealizationRect.Y;
                            if (context.RealizationRect.Height > 0)
                            {
                                step++;
                                if (step == 1)
                                {
                                    context.LayoutOrigin = new Point(0, -40);
                                }
                                else if (step == 2)
                                {
                                    context.LayoutOrigin = new Point(0, 0);
                                    // Trigger a sub-tolerance (< 0.01 DIP) stationary EffectiveViewportChanged
                                    // while -40 is pending so OnEffectiveViewportChanged consumes the reversal.
                                    header.Height = 20.005;
                                }
                                else
                                {
                                    context.LayoutOrigin = new Point(0, 0);
                                }
                            }
                            return new Size(200, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var repeater = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = layout, UseLayoutRounding = false };
                    var panel = new StackPanel { UseLayoutRounding = false };
                    panel.Children.Add(header);
                    panel.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel, UseLayoutRounding = false };
                    Content.UpdateLayout();
                    Verify.AreEqual(2, step, $"Mixed LayoutUpdated/EffectiveViewportChanged reversal must settle without a 3rd measure (observed {step}).");

                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();
                    Verify.IsLessThan(Math.Abs(lastRealizationY - (-20.0)), 1.5,
                        $"Mixed-callback reversal must reconcile retained compensation back to Y=-20 (observed {lastRealizationY}).");
                }

                // 7. After a direct-child 0 -> +27 -> 0 cycle is suppressed and settles with zero cache,
                //    an immediate fresh 0 -> +27 origin change (no intervening zero-shift pass) must NOT
                //    be suppressed by leftover reversal history.
                {
                    int phase = 0; // 0 = idle/prime, 1 = 0 -> +27 -> 0 cycle, 2 = fresh 0 -> +27
                    int cycleLayoutPasses = 0;
                    int cycleMeasures = 0;
                    int freshMeasures = 0;
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Height > 0)
                            {
                                if (phase == 0)
                                {
                                    context.LayoutOrigin = new Point(0, 0);
                                }
                                else if (phase == 1)
                                {
                                    cycleMeasures++;
                                    context.LayoutOrigin = (cycleMeasures == 1) ? new Point(0, 27) : new Point(0, 0);
                                }
                                else if (phase == 2)
                                {
                                    freshMeasures++;
                                    context.LayoutOrigin = new Point(0, 27);
                                }
                            }
                            return new Size(200, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var repeater = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = layout };
                    repeater.LayoutUpdated += (_, _) =>
                    {
                        if (phase == 1)
                        {
                            cycleLayoutPasses++;
                        }
                    };
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = repeater };
                    Content.UpdateLayout();

                    phase = 1;
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();
                    phase = 0;
                    Verify.AreEqual(2, cycleLayoutPasses,
                        $"Direct-child 0 -> +27 -> 0 cycle should settle in 2 layout passes (observed {cycleLayoutPasses}).");

                    phase = 2;
                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();
                    phase = 0;
                    Verify.IsGreaterThanOrEqual(freshMeasures, 2,
                        $"Fresh 0 -> +27 origin change immediately after suppression must receive its corrective measure pass (observed {freshMeasures}).");
                }

                // 8. Mixed-axis compensation (40, 80) + reversal (-40, 0) with stationary X and moving Y (and its transpose):
                //    the suppressed axis reconciles its own compensation while the other axis resets its stale -80 compensation,
                //    so RealizationRect on the moving axis becomes visibleWindow(-50) + layoutExtent(+80) + unshiftable(0) = +30
                //    (stale -80 compensation would leave it displaced at -50).
                foreach (bool transpose in new[] { false, true })
                {
                    int step = 0;
                    double lastRealizationX = double.NaN;
                    double lastRealizationY = double.NaN;
                    ItemsRepeater repeater = null;
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Width > 0 && context.RealizationRect.Height > 0)
                            {
                                step++;
                                lastRealizationX = context.RealizationRect.X;
                                lastRealizationY = context.RealizationRect.Y;
                                if (step == 1)
                                {
                                    context.LayoutOrigin = transpose ? new Point(80, 40) : new Point(40, 80);
                                }
                                else if (step == 2)
                                {
                                    context.LayoutOrigin = transpose ? new Point(80, 0) : new Point(0, 80);
                                    repeater.Margin = transpose ? new Thickness(50, 20, 0, 0) : new Thickness(20, 50, 0, 0);
                                }
                            }
                            return new Size(600, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    repeater = new ItemsRepeater
                    {
                        HorizontalCacheLength = 0,
                        VerticalCacheLength = 0,
                        Layout = layout,
                        Margin = new Thickness(20, 20, 0, 0),
                    };
                    var panel = new Grid { Width = 700, Height = 700 };
                    panel.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel, UseLayoutRounding = false };
                    Content.UpdateLayout();

                    repeater.InvalidateMeasure();
                    Content.UpdateLayout();
                    double expectedX = transpose ? 30.0 : -20.0;
                    double expectedY = transpose ? -20.0 : 30.0;
                    Verify.IsLessThan(Math.Abs(lastRealizationX - expectedX), 1.5,
                        $"Mixed-axis (transpose={transpose}) must reset/reconcile X compensation to {expectedX} (observed {lastRealizationX}).");
                    Verify.IsLessThan(Math.Abs(lastRealizationY - expectedY), 1.5,
                        $"Mixed-axis (transpose={transpose}) must reset/reconcile Y compensation to {expectedY} (observed {lastRealizationY}).");
                }

                // 9. Staggered alternating two-axis oscillation on an inset repeater:
                //    (40,0) -> (0,40) -> (-40,0) -> (0,-40) (LayoutOrigin: (40,0) -> (40,40) -> (0,40) -> (0,0) -> ...)
                //    must settle without hitting a layout cycle because OnOwnerArranged keeps history until both axes settle.
                {
                    int step = 0;
                    var origins = new[] { new Point(40, 0), new Point(40, 40), new Point(0, 40), new Point(0, 0) };
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Width > 0 && context.RealizationRect.Height > 0)
                            {
                                context.LayoutOrigin = origins[step % origins.Length];
                                step++;
                            }
                            return new Size(600, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var repeater = new ItemsRepeater
                    {
                        HorizontalCacheLength = 0,
                        VerticalCacheLength = 0,
                        Layout = layout,
                        Margin = new Thickness(20, 20, 0, 0),
                    };
                    var panel = new Grid { Width = 700, Height = 700 };
                    panel.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel, UseLayoutRounding = false };
                    Content.UpdateLayout();
                    Verify.IsLessThanOrEqual(step, 4,
                        $"Staggered two-axis cycle (40,0) -> (0,40) -> (-40,0) -> (0,-40) must settle cleanly (observed {step} measures).");
                }

                // 10. Viewport flush on X (0) and inset on Y (-20): shifts (-40,-80) (origin 40,80),
                //     zero-shift pass (where X aligns with offset=0), then Y reversal back to origin (40,0)
                //     must NOT suppress Y without reconciliation; final RealizationRect.Y must settle at -20.
                {
                    int step = 0;
                    double lastRealizationY = double.NaN;
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Width > 0 && context.RealizationRect.Height > 0)
                            {
                                step++;
                                lastRealizationY = context.RealizationRect.Y;
                                if (step == 1)
                                {
                                    context.LayoutOrigin = new Point(40, 80);
                                }
                                else if (step == 2)
                                {
                                    // Zero-shift pass while X aligns with scroll offset 0.
                                    context.LayoutOrigin = new Point(40, 80);
                                }
                                else
                                {
                                    // Reversal of Y back to 0 must still receive its corrective measure pass.
                                    context.LayoutOrigin = new Point(40, 0);
                                }
                            }
                            return new Size(600, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var repeater = new ItemsRepeater
                    {
                        HorizontalCacheLength = 0,
                        VerticalCacheLength = 0,
                        Layout = layout,
                        Margin = new Thickness(0, 20, 0, 0),
                    };
                    var panel = new Grid { Width = 700, Height = 700 };
                    panel.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel, UseLayoutRounding = false };
                    Content.UpdateLayout();

                    Verify.IsLessThan(Math.Abs(lastRealizationY - (-20.0)), 1.5,
                        $"Mixed-axis X-aligned reset followed by Y reversal must re-measure to RealizationRect.Y=-20 (observed {lastRealizationY}, step={step}).");
                }

                // 11. Inset origins (40,80) -> (40,120) + Y viewport change -> (0,120) (and transpose):
                //     when EffectiveViewportChanged discards the idle axis's compensation, it also clears
                //     that axis's reversal history so the final reversal back to 0 still re-measures cleanly.
                foreach (bool transpose in new[] { false, true })
                {
                    int step = 0;
                    double lastX = double.NaN;
                    double lastY = double.NaN;
                    ItemsRepeater repeater = null;
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Width > 0 && context.RealizationRect.Height > 0)
                            {
                                step++;
                                lastX = context.RealizationRect.X;
                                lastY = context.RealizationRect.Y;
                                if (step == 1)
                                {
                                    context.LayoutOrigin = transpose ? new Point(80, 40) : new Point(40, 80);
                                }
                                else if (step == 2)
                                {
                                    context.LayoutOrigin = transpose ? new Point(120, 40) : new Point(40, 120);
                                    repeater.Margin = transpose ? new Thickness(50, 20, 0, 0) : new Thickness(20, 50, 0, 0);
                                }
                                else
                                {
                                    context.LayoutOrigin = transpose ? new Point(120, 0) : new Point(0, 120);
                                }
                            }
                            return new Size(600, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    repeater = new ItemsRepeater
                    {
                        HorizontalCacheLength = 0,
                        VerticalCacheLength = 0,
                        Layout = layout,
                        Margin = new Thickness(20, 20, 0, 0),
                    };
                    var panel = new Grid { Width = 700, Height = 700 };
                    panel.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel, UseLayoutRounding = false };
                    Content.UpdateLayout();

                    Verify.IsGreaterThanOrEqual(step, 4,
                        $"Mixed-callback idle-axis discard (transpose={transpose}) must not suppress the final reversal (expected step >= 4, observed {step}).");
                }
            });
        }

        // Scenario: a repeater that is the direct child of a ScrollPresenter, with a layout whose origin alternates between
        //           -27 and 0 from one measure to the next, first vertically, then horizontally.
        // Expected: the second shift undoes the first one, so the layout settles after a few measures, the last one with the
        //           visible window.
        // A failure means: every measure asks for another one, and the app ends with a layout cycle error.
        [TestMethod]
        [TestProperty("Description", "Verifies a direct-child repeater settles when its layout origin alternates by measure count.")]
        public void AlternatingLayoutOriginOfDirectChildSettles()
        {
            foreach (bool horizontal in new[] { false, true })
            {
                int measures = 0;
                double origin = 0.0;
                double lastWindowStart = 0.0;

                RunOnUIThread.Execute(() =>
                {
                    var layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            if (context.RealizationRect.Width > 0 && context.RealizationRect.Height > 0)
                            {
                                measures++;
                                lastWindowStart = horizontal ? context.RealizationRect.X : context.RealizationRect.Y;
                                // Stop alternating after 20 measures, so that a cycle fails this test instead of ending the test process.
                                origin = measures % 2 == 1 && measures < 20 ? -27.0 : 0.0;
                                context.LayoutOrigin = horizontal ? new Point(origin, 0) : new Point(0, origin);
                            }
                            return new Size(600, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var repeater = new ItemsRepeater { HorizontalCacheLength = 0, VerticalCacheLength = 0, Layout = layout };
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = repeater };
                    Content.UpdateLayout();

                    Verify.IsGreaterThanOrEqual(measures, 2,
                        $"The first shift (horizontal={horizontal}) must get its follow-up measure (observed {measures} measures).");
                    Verify.IsLessThanOrEqual(measures, 4,
                        $"An alternating origin (horizontal={horizontal}) must settle (observed {measures} measures).");
                    Verify.IsLessThan(Math.Abs(lastWindowStart - origin), 1.5,
                        $"The last measure (horizontal={horizontal}) must use the visible window at {origin} (observed {lastWindowStart}).");
                });
            }
        }

        // Scenario: a repeater flush with its ScrollPresenter on one axis and inset by 20 DIPs on the other. Its layout origin
        //           shifts on the flush axis, then on the inset axis, then back on the flush axis. Both axes take both roles,
        //           and the shifts are handled once in LayoutUpdated and once in EffectiveViewportChanged.
        // Expected: the last realization rectangle covers the visible window on both axes.
        // A failure means: the shift back is ignored as part of a cycle, although the last measure used another window, and
        //           visible items are missing.
        [TestMethod]
        [TestProperty("Description", "Verifies the final realization rectangle on both axes when a shift is undone after the other axis has shifted.")]
        public void ReversalAfterShiftOnOtherAxisMeasuresVisibleWindow()
        {
            foreach (bool transpose in new[] { false, true })
            {
                foreach (bool raiseViewportEvents in new[] { false, true })
                {
                    int measures = 0;
                    int viewportEvents = 0;
                    var lastWindow = new Rect();

                    RunOnUIThread.Execute(() =>
                    {
                        var layout = new MockVirtualizingLayout
                        {
                            MeasureLayoutFunc = (availableSize, context) =>
                            {
                                if (context.RealizationRect.Width > 0 && context.RealizationRect.Height > 0)
                                {
                                    measures++;
                                    lastWindow = context.RealizationRect;
                                    double flushOrigin = measures <= 2 ? -40.0 : 0.0;
                                    double insetOrigin = measures == 1 ? 0.0 : -40.0;
                                    context.LayoutOrigin = transpose ? new Point(insetOrigin, flushOrigin) : new Point(flushOrigin, insetOrigin);
                                }
                                // Growing past the viewport edge and back changes the bring-into-view distance, which raises
                                // EffectiveViewportChanged after each measure although the viewport does not move.
                                double extraLength = raiseViewportEvents && measures % 2 == 1 ? 20.0 : 0.0;
                                return transpose ? new Size(170 + extraLength, 290) : new Size(190, 270 + extraLength);
                            },
                            ArrangeLayoutFunc = (finalSize, context) => finalSize,
                        };
                        var repeater = new ItemsRepeater
                        {
                            HorizontalCacheLength = 0,
                            VerticalCacheLength = 0,
                            Layout = layout,
                            HorizontalAlignment = HorizontalAlignment.Left,
                            VerticalAlignment = VerticalAlignment.Top,
                            Margin = transpose ? new Thickness(20, 0, 0, 0) : new Thickness(0, 20, 0, 0),
                        };
                        repeater.EffectiveViewportChanged += (_, _) => viewportEvents++;
                        var panel = new Grid { Width = 700, Height = 700 };
                        panel.Children.Add(repeater);
                        Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel, UseLayoutRounding = false };
                        Content.UpdateLayout();

                        var visibleWindow = transpose ? new Rect(-60, 0, 200, 300) : new Rect(0, -60, 200, 300);
                        string variant = $"transpose={transpose}, raiseViewportEvents={raiseViewportEvents}, {measures} measures, {viewportEvents} viewport events";
                        Verify.AreEqual(raiseViewportEvents, viewportEvents > measures,
                            $"EffectiveViewportChanged must follow every measure only when requested ({variant}).");
                        Verify.IsTrue(lastWindow.Left <= visibleWindow.Left + 1.0 && lastWindow.Right >= visibleWindow.Right - 1.0,
                            $"The last realization rectangle must cover {visibleWindow} horizontally (observed {lastWindow}, {variant}).");
                        Verify.IsTrue(lastWindow.Top <= visibleWindow.Top + 1.0 && lastWindow.Bottom >= visibleWindow.Bottom - 1.0,
                            $"The last realization rectangle must cover {visibleWindow} vertically (observed {lastWindow}, {variant}).");
                    });
                }
            }
        }

        // Scenario: a repeater without cache in a viewport of 300 DIPs, at its top or 20 DIPs below it. Its layout realizes the
        //           items in the realization rectangle. Its origin moves back and forth, also far away and without an end, or it
        //           moves in ten steps in one direction. The shifts are handled once in LayoutUpdated and once in
        //           EffectiveViewportChanged.
        // Expected: the layout settles, all items in the viewport exist, and the realization rectangle stays small. The origin
        //           that moves in one direction gets to its end. Only if the origin never stops moving far away and back, the
        //           last measure can be one with the other window. The work that the repeater queues does not begin a cycle again.
        // A failure means: a layout cycle error, blank space where items should be, far too many realized items, or an app that is
        //                  never idle.
        [TestMethod]
        [TestProperty("Description", "Verifies that all visible items are realized after the layout origin has moved back and forth.")]
        public void AllVisibleItemsAreRealizedAfterLayoutOriginMovesBackAndForth()
        {
            const int itemCount = 100;
            const double itemHeight = 20.0;
            const double firstItemTop = -500.0;
            const int maximumMeasures = 40;
            const double farAway = -1000000.0;
            const double end = -400.0;
            const string tenSteps = "in ten steps to the end";
            const string withoutEnd = "without an end";
            const string farAwayWithoutEnd = "far away and back " + withoutEnd;
            const string nineDirectionChanges = "nine direction changes";
            var threePositions = new[] { -40.0, 40.0, 0.0 };
            var fourPositions = new[] { -20.0, 40.0, -40.0, 0.0 };
            var samePositionTwice = new[] { -60.0, -60.0, 60.0, 20.0, 0.0 };
            var smallSteps = new[] { -3.0, -2.0, -1.0, 0.0 };
            var tenPositions = new[] { -90.0, 80.0, -70.0, 60.0, -50.0, 40.0, -30.0, 20.0, -10.0, 40.0 };
            var getOrigin = new Dictionary<string, Func<int, double, double>>
            {
                ["back to 0 after two measures"] = (measure, windowTop) => measure <= 2 ? -40.0 : 0.0,
                ["three positions " + withoutEnd] = (measure, windowTop) => threePositions[(measure - 1) % threePositions.Length],
                ["four positions " + withoutEnd] = (measure, windowTop) => fourPositions[(measure - 1) % fourPositions.Length],
                ["the same position twice " + withoutEnd] = (measure, windowTop) => samePositionTwice[(measure - 1) % samePositionTwice.Length],
                ["small steps back and forth"] = (measure, windowTop) => smallSteps[(measure - 1) % smallSteps.Length],
                [nineDirectionChanges] = (measure, windowTop) => tenPositions[Math.Min(measure, tenPositions.Length) - 1],
                ["depends on the first realized item"] = (measure, windowTop) => windowTop >= -10.0 ? -40.0 : 0.0,
                [tenSteps] = (measure, windowTop) => Math.Max(measure * end / 10.0, end),
                ["far away and back to 0 after two measures"] = (measure, windowTop) => measure <= 2 ? farAway : 0.0,
                [farAwayWithoutEnd] = (measure, windowTop) => measure % 2 == 1 ? farAway : 0.0,
            };

            foreach (string origins in getOrigin.Keys)
            {
                foreach (var (raiseViewportEvents, inset) in new[] { (false, 0.0), (false, 20.0), (true, 0.0), (true, 20.0) })
                {
                    int measures = 0;
                    int lastMovingMeasure = maximumMeasures;
                    int viewportEvents = 0;
                    double origin = 0.0;
                    double originBefore = 0.0;
                    double largestWindowHeight = 0.0;
                    ItemsRepeater repeater = null;

                    double GetTop(int index) => firstItemTop + index * itemHeight;

                    void VerifyVisibleItemsAreRealized(string when)
                    {
                        // An inset repeater pretends to its layout that the scroller made the shift, so the layout uses another window there.
                        // Only the end of a cycle drops that, not a layout that returns the same origin twice.
                        bool isCycle = origins == nineDirectionChanges || (origins.EndsWith(withoutEnd) && origin != originBefore);
                        if ((inset == 0.0 || isCycle) && origins != farAwayWithoutEnd)
                        {
                            double visibleTop = origin - inset;
                            var missingItems = Enumerable.Range(0, itemCount).Where(i =>
                                GetTop(i) < visibleTop + 300.0 && GetTop(i) + itemHeight > visibleTop && repeater.TryGetElement(i) == null).ToList();
                            Verify.AreEqual(0, missingItems.Count,
                                $"All items from {visibleTop} to {visibleTop + 300.0} must be realized {when}, but {string.Join(", ", missingItems)} are missing " +
                                $"({origins}, raiseViewportEvents={raiseViewportEvents}, inset={inset}, {measures} measures).");
                        }
                    }

                    RunOnUIThread.Execute(() =>
                    {
                        var realizedItems = new List<int>();
                        var layout = new MockVirtualizingLayout
                        {
                            MeasureLayoutFunc = (availableSize, context) =>
                            {
                                realizedItems.Clear();
                                Rect window = context.RealizationRect;
                                if (window.Width > 0 && window.Height > 0)
                                {
                                    measures++;
                                    largestWindowHeight = Math.Max(largestWindowHeight, window.Height);
                                    for (int i = 0; i < context.ItemCount; i++)
                                    {
                                        if (GetTop(i) < window.Bottom && GetTop(i) + itemHeight > window.Top)
                                        {
                                            context.GetOrCreateElementAt(i).Measure(new Size(170, itemHeight));
                                            realizedItems.Add(i);
                                        }
                                    }
                                    // The origin stays where it is after some measures, so that a cycle fails this test instead of ending the test process.
                                    originBefore = origin;
                                    origin = measures < lastMovingMeasure ? getOrigin[origins](measures, window.Top + inset) : origin;
                                    context.LayoutOrigin = new Point(0, origin);
                                }
                                // Growing past the right viewport edge and back raises EffectiveViewportChanged after each measure although the viewport does not move.
                                return new Size(raiseViewportEvents && measures % 2 == 1 ? 190 : 170, 290);
                            },
                            ArrangeLayoutFunc = (finalSize, context) =>
                            {
                                foreach (int i in realizedItems)
                                {
                                    context.GetOrCreateElementAt(i).Arrange(new Rect(0, GetTop(i) - origin, 170, itemHeight));
                                }
                                return finalSize;
                            },
                        };
                        repeater = new ItemsRepeater
                        {
                            HorizontalCacheLength = 0,
                            VerticalCacheLength = 0,
                            Layout = layout,
                            ItemsSource = Enumerable.Range(0, itemCount).Select(i => $"Item {i}").ToList(),
                            HorizontalAlignment = HorizontalAlignment.Left,
                            VerticalAlignment = VerticalAlignment.Top,
                            Margin = new Thickness(20, inset, 0, 0),
                        };
                        repeater.EffectiveViewportChanged += (_, _) => viewportEvents++;
                        var panel = new Grid { Width = 700, Height = 700 };
                        panel.Children.Add(repeater);
                        Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel, UseLayoutRounding = false };
                        Content.UpdateLayout();

                        string variant = $"{origins}, raiseViewportEvents={raiseViewportEvents}, inset={inset}, {measures} measures, {viewportEvents} viewport events";
                        Verify.AreEqual(raiseViewportEvents, viewportEvents > 1,
                            $"EffectiveViewportChanged must follow the measures only when requested ({variant}).");
                        Verify.IsGreaterThan(measures, 1, $"The first shift must get its follow-up measure ({variant}).");
                        Verify.IsLessThan(measures, maximumMeasures, $"The layout must settle ({variant}).");
                        Verify.IsLessThanOrEqual(largestWindowHeight, 4 * 300.0 + 1.0, $"The realization rectangle must stay small ({variant}).");
                        if (origins == tenSteps)
                        {
                            Verify.AreEqual(end, origin, $"An origin that moves in one direction must get to its end ({variant}).");
                        }
                        VerifyVisibleItemsAreRealized("after the layout pass");
                        lastMovingMeasure = int.MaxValue;
                    });

                    // The repeater queues work that measures again, for example to register scroll anchors. That happens at the same viewport.
                    bool isIdle = false;
                    int measuresAfterLayout = measures;
                    for (int round = 0; round < 5 && !isIdle; round++)
                    {
                        int measuresBefore = measures;
                        IdleSynchronizer.Wait();
                        isIdle = measures == measuresBefore;
                    }
                    Verify.IsTrue(isIdle, $"The repeater must get idle ({origins}, raiseViewportEvents={raiseViewportEvents}, inset={inset}, " +
                        $"{measures - measuresAfterLayout} more measures after the layout pass).");
                    RunOnUIThread.Execute(() => VerifyVisibleItemsAreRealized("when the repeater is idle"));
                }
            }
        }

        // Scenario: a layout cycle has ended and nothing moves anymore. The repeater keeps the items of both windows of the cycle. Then the app
        //           changes the cache length, the layout or the item template, or it scrolls, or the layout origin moves for another reason.
        // Expected: all visible items are scroll anchor candidates after the cycle. Every change of the app and every scroll ends the state, so the
        //           realization window gets its normal size again, with the new cache, and new items become candidates too. If only the layout
        //           origin moves, the state stays and the window covers the visible items.
        // A failure means: the repeater does not leave the state in which it ended the cycle, or it does not register new items.
        [TestMethod]
        [TestProperty("Description", "Verifies that the repeater reacts to changes after it has ended a layout cycle.")]
        public void RepeaterReactsToChangesAfterLayoutCycle()
        {
            const int itemCount = 200;
            const double itemHeight = 20.0;
            const double firstItemTop = -500.0;

            foreach (var (change, expectedWindowHeight) in new[]
            {
                ("cache length", 900.0), ("layout", 300.0), ("item template", 300.0), ("viewport", 300.0), ("layout origin", 400.0),
            })
            {
                // Like an estimated item size: the origin that one item causes moves this item out of the window.
                Func<double, double> getOrigin = windowTop => windowTop >= -10.0 ? -40.0 : 0.0;
                double origin = 0.0;
                double windowHeight = 0.0;
                ScrollPresenter scrollPresenter = null;
                ItemsRepeater repeater = null;
                MockVirtualizingLayout layout = null;

                RunOnUIThread.Execute(() =>
                {
                    var realizedItems = new List<int>();
                    layout = new MockVirtualizingLayout
                    {
                        MeasureLayoutFunc = (availableSize, context) =>
                        {
                            realizedItems.Clear();
                            Rect window = context.RealizationRect;
                            if (window.Height > 0)
                            {
                                windowHeight = window.Height;
                                for (int i = 0; i < context.ItemCount; i++)
                                {
                                    double top = firstItemTop + i * itemHeight;
                                    if (top < window.Bottom && top + itemHeight > window.Top)
                                    {
                                        context.GetOrCreateElementAt(i).Measure(new Size(200, itemHeight));
                                        realizedItems.Add(i);
                                    }
                                }
                                origin = getOrigin(window.Top);
                                context.LayoutOrigin = new Point(0, origin);
                            }
                            return new Size(200, 900);
                        },
                        ArrangeLayoutFunc = (finalSize, context) =>
                        {
                            foreach (int i in realizedItems)
                            {
                                context.GetOrCreateElementAt(i).Arrange(new Rect(0, firstItemTop + i * itemHeight - origin, 200, itemHeight));
                            }
                            return finalSize;
                        },
                    };
                    repeater = new ItemsRepeater
                    {
                        HorizontalCacheLength = 0,
                        VerticalCacheLength = 0,
                        Layout = layout,
                        ItemsSource = Enumerable.Range(0, itemCount).Select(i => $"Item {i}").ToList(),
                    };
                    scrollPresenter = new ScrollPresenter { Width = 200, Height = 300, Content = repeater };
                    Content = scrollPresenter;
                    Content.UpdateLayout();
                });
                WaitForQueuedMeasures();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(340.0, windowHeight, $"Precondition: the repeater has ended a cycle and keeps the items of both windows ({change}).");
                    VerifyVisibleItemsAreAnchorCandidates("after the cycle");
                    getOrigin = _ => change == "layout origin" ? -100.0 : 0.0;
                    switch (change)
                    {
                        case "cache length":
                            repeater.VerticalCacheLength = 2;
                            break;
                        case "layout":
                            layout.InvalidateMeasure();
                            break;
                        case "item template":
                            repeater.ItemTemplate = (DataTemplate)XamlReader.Load("<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock/></DataTemplate>");
                            break;
                        case "viewport":
                            scrollPresenter.ScrollTo(0, 100, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                            break;
                        default:
                            repeater.InvalidateMeasure();
                            break;
                    }
                });
                WaitForQueuedMeasures();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(change == "viewport" ? 100.0 : 0.0, scrollPresenter.VerticalOffset);
                    Verify.AreEqual(expectedWindowHeight, windowHeight, $"The height of the realization window ({change}).");
                    if (change != "layout origin")
                    {
                        VerifyVisibleItemsAreAnchorCandidates("after the change");
                    }
                });

                void VerifyVisibleItemsAreAnchorCandidates(string when)
                {
                    double visibleTop = origin + scrollPresenter.VerticalOffset;
                    var otherItems = Enumerable.Range(0, itemCount).Where(i =>
                    {
                        double top = firstItemTop + i * itemHeight;
                        return top < visibleTop + 300.0 && top + itemHeight > visibleTop && repeater.TryGetElement(i)?.CanBeScrollAnchor != true;
                    });
                    Verify.AreEqual("", string.Join(", ", otherItems), $"All visible items should be scroll anchor candidates {when} ({change}).");
                }
            }

            // The cache grows by 40 on each side per measure.
            void WaitForQueuedMeasures()
            {
                for (int i = 0; i < 12; i++)
                {
                    IdleSynchronizer.Wait();
                }
            }
        }

        // Scenario: a list with the default cache length stays at an offset where the edge of its cache is at the first item. The estimated layout
        //           origin depends on whether that item is realized, and the scroller does not follow it because scroll anchoring is turned off.
        // Expected: the list gets idle.
        // A failure means: the work that the list queues after a layout pass begins the same cycle again and again.
        [TestMethod]
        [TestProperty("Description", "Verifies that a repeater with the default cache length gets idle after it has ended a layout cycle.")]
        public void RepeaterWithDefaultCacheIsIdleAfterLayoutCycle()
        {
            VerifyListIsIdleAfterLayoutCycle(itemContent: "");
        }

        // Scenario: the same list, but each item has a nested repeater. No repeater has a Layout, so all share the default one, and a nested repeater
        //           loses its items when its item is recycled.
        // Expected: the list still ends the cycle and gets idle.
        // A failure means: the changes of the nested repeaters make the list forget the cycle while it is measured. That ends with a layout cycle error.
        [TestMethod]
        [TestProperty("Description", "Verifies that nested repeaters without a Layout do not reset the layout cycle detection of their list.")]
        public void RepeaterWithNestedRepeatersIsIdleAfterLayoutCycle()
        {
            VerifyListIsIdleAfterLayoutCycle(itemContent: "<ItemsRepeater ItemsSource='{Binding Details}'/>");
        }

        private void VerifyListIsIdleAfterLayoutCycle(string itemContent)
        {
            int layoutPasses = 0;
            int clearsOfFirstItem = 0;
            ScrollPresenter scrollPresenter = null;
            var scrollCompleted = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                var repeater = new ItemsRepeater
                {
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                            $"<Border Height='{{Binding Height}}' MinWidth='{{Binding DesiredWidth}}'>{itemContent}</Border>" +
                        "</DataTemplate>"),
                    ItemsSource = CreateVariableHeightStackItems(),
                };
                repeater.LayoutUpdated += (_, _) => layoutPasses++;
                repeater.ElementClearing += (_, args) => clearsOfFirstItem += repeater.GetElementIndex(args.Element) == 0 ? 1 : 0;

                scrollPresenter = new ScrollPresenter
                {
                    Width = 1183,
                    Height = 566,
                    VerticalAnchorRatio = double.NaN,
                    Content = repeater,
                };
                scrollPresenter.ScrollCompleted += (_, _) => scrollCompleted.Set();
                Content = scrollPresenter;
                Content.UpdateLayout();
            });
            Verify.IsTrue(WaitUntilIdle(), "The list should get idle at the top.");

            foreach (double offset in new[] { 716.0, 724.0, 732.0, 740.0 })
            {
                RunOnUIThread.Execute(() =>
                {
                    clearsOfFirstItem = 0;
                    scrollPresenter.ScrollTo(0, offset, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });
                Verify.IsTrue(scrollCompleted.WaitOne(DefaultWaitTimeInMS), "The jump should complete.");

                bool isIdle = WaitUntilIdle();
                Verify.IsGreaterThan(clearsOfFirstItem, 0, $"Precondition: the first item is at the edge of the cache (offset={offset}).");
                Verify.IsTrue(isIdle, $"The list should get idle (offset={offset}, first item recycled {clearsOfFirstItem} times).");
            }

            // The cache needs up to 15 passes to grow.
            bool WaitUntilIdle()
            {
                for (int round = 0; round < 40; round++)
                {
                    int layoutPassesBefore = layoutPasses;
                    IdleSynchronizer.Wait();
                    if (layoutPasses == layoutPassesBefore)
                    {
                        return true;
                    }
                }
                return false;
            }
        }

        private sealed class RecordingStackLayout : StackLayout
        {
            public int Measures { get; private set; }
            public double LastWindowHeight { get; private set; }
            public List<double> Origins { get; } = new List<double>();

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                Size desiredSize = base.MeasureOverride(context, availableSize);
                Measures++;
                LastWindowHeight = context.RealizationRect.Height;
                Origins.Add(context.LayoutOrigin.Y);
                return desiredSize;
            }
        }

        // Scenario: a long jump in a list with items of different heights, with scroll anchoring turned off. While the cache grows again, new items
        //           change the average height, so the estimated layout origin moves back and forth.
        // Expected: the cache gets complete, with the default length one viewport height on each side.
        // A failure means: the list treats that as a cycle and stops its cache until the next change.
        [TestMethod]
        [TestProperty("Description", "Verifies that the cache gets complete although the layout origin moves back and forth while it grows.")]
        public void CacheGetsCompleteAlthoughLayoutOriginMovesBackAndForth()
        {
            const double viewportHeight = 566.0;

            foreach (double offset in new[] { 3120.0, 3160.0, 3192.0 })
            {
                RecordingStackLayout layout = null;
                ScrollPresenter scrollPresenter = null;
                int measuresBeforeJump = 0;
                var scrollCompleted = new AutoResetEvent(false);

                RunOnUIThread.Execute(() =>
                {
                    layout = new RecordingStackLayout();
                    scrollPresenter = new ScrollPresenter
                    {
                        Width = 1183,
                        Height = viewportHeight,
                        VerticalAnchorRatio = double.NaN,
                        Content = new ItemsRepeater
                        {
                            Layout = layout,
                            ItemTemplate = (DataTemplate)XamlReader.Load(
                                "<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>" +
                                    "<Border Height='{Binding Height}' MinWidth='{Binding DesiredWidth}'/>" +
                                "</DataTemplate>"),
                            ItemsSource = Enumerable.Range(0, 3).SelectMany(_ => CreateVariableHeightStackItems()).ToList(),
                        },
                    };
                    scrollPresenter.ScrollCompleted += (_, _) => scrollCompleted.Set();
                    Content = scrollPresenter;
                    Content.UpdateLayout();
                });
                WaitUntilIdle();

                RunOnUIThread.Execute(() =>
                {
                    measuresBeforeJump = layout.Measures;
                    scrollPresenter.ScrollTo(0, offset, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });
                Verify.IsTrue(scrollCompleted.WaitOne(DefaultWaitTimeInMS), "The jump should complete.");
                WaitUntilIdle();

                RunOnUIThread.Execute(() =>
                {
                    var origins = layout.Origins.Skip(measuresBeforeJump).ToList();
                    var moves = origins.Zip(origins.Skip(1), (before, after) => Math.Sign(after - before)).Where(move => move != 0).ToList();
                    string observed = $"offset={offset}, origins {string.Join(", ", origins)}";
                    Verify.IsTrue(moves.Contains(1) && moves.Contains(-1), $"Precondition: the layout origin moves back and forth ({observed}).");
                    Verify.AreEqual(3 * viewportHeight, layout.LastWindowHeight, $"The cache should get complete ({observed}).");
                });

                // The cache needs up to 15 passes to grow.
                void WaitUntilIdle()
                {
                    int measuresBefore = -1;
                    for (int round = 0; round < 40 && measuresBefore != layout.Measures; round++)
                    {
                        measuresBefore = layout.Measures;
                        IdleSynchronizer.Wait();
                    }
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing the first item at VerticalOffset 0 still triggers the follow-up measure pass to fill the viewport.")]
        public void RemovingFirstItemAtTopOfScrollPresenterStillFillsViewport()
        {
            ScrollPresenter scrollPresenter = null;
            ItemsRepeater repeater = null;
            var items = new ObservableCollection<string>(Enumerable.Range(0, 20).Select(i => $"Item {i}"));

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater
                {
                    HorizontalCacheLength = 0,
                    VerticalCacheLength = 0,
                    Layout = new StackLayout { Orientation = Orientation.Vertical },
                    ItemTemplate = (DataTemplate)XamlReader.Load(
                        @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                            <Border Height='100' Width='200'>
                                <TextBlock Text='{Binding}' />
                            </Border>
                        </DataTemplate>"),
                    ItemsSource = items,
                };

                scrollPresenter = new ScrollPresenter
                {
                    Width = 200,
                    Height = 300,
                    Content = repeater,
                };
                Content = scrollPresenter;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, scrollPresenter.VerticalOffset);
                Verify.IsNotNull(repeater.TryGetElement(0));
                Verify.IsNotNull(repeater.TryGetElement(2));
                items.RemoveAt(0);
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0.0, scrollPresenter.VerticalOffset);
                Verify.IsNotNull(repeater.TryGetElement(0), "New first item must be realized.");
                Verify.IsNotNull(repeater.TryGetElement(1), "New second item must be realized.");
                Verify.IsNotNull(repeater.TryGetElement(2), "New third item must be realized to fill the 300px viewport.");
            });
        }

        private static VirtualizingLayout GetMonitoringLayout(Size desiredSize, List<Rect> realizationRects)
        {
            return new MockVirtualizingLayout
            {
                MeasureLayoutFunc = (availableSize, context) =>
                {
                    var ctx = (VirtualizingLayoutContext)context;
                    realizationRects.Add(ctx.RealizationRect);
                    return desiredSize;
                },

                ArrangeLayoutFunc = (finalSize, context) => finalSize
            };
        }
    }
}
