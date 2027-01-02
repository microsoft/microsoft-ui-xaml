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
        [TestProperty("BVT", "True")]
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
                // Header + spacing + padding = 64 DIP, leaving 502 DIP for items; items 0..6 start at 0..468 DIP.
                for (int i = 0; i <= 6; i++)
                {
                    Verify.IsNotNull(repeater.TryGetElement(i), $"Visible item {i} must be realized at offset 0.");
                }
                // Extent must stay bounded by the pre-scroll height rather than spiking via the 60-measure shortcut.
                Verify.IsLessThanOrEqual(maxExtentDuringTopScroll, preScrollExtent + 0.5, $"Extent must not spike above pre-scroll height {preScrollExtent} (observed {maxExtentDuringTopScroll}).");
                // Counted between two LayoutUpdated events. The item at the edge is cleared at every second non-progressing
                // direction change of the layout origin, and the repeater stops after 14 changes. Without the fix the item is cleared about 20 times.
                Verify.IsLessThanOrEqual(maxSameItemClearsInLayoutPass, 10, $"Same item must not oscillate prepare/clear in one layout pass (observed {maxSameItemClearsInLayoutPass} clears).");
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

        // Scenario: a repeater that is the direct child of a ScrollPresenter, first without a cache. Its layout origin alternates between -27 and 0 from
        //           one measure to the next. Then with a cache: the thirteenth change of direction is a jump to a place that the last measure did not
        //           touch, so the repeater measures there without its cache, and in that measure the origin comes back a little.
        // Expected: the repeater stops measuring, and the last measure covers the visible window.
        // A failure means: every measure asks for another one, and the app ends with a layout cycle error. Or the repeater stops too early, and items
        //                  are missing at the edge of the viewport until the next scroll.
        [TestMethod]
        [TestProperty("Description", "Verifies a direct-child repeater settles when its layout origin alternates by measure count.")]
        public void AlternatingLayoutOriginOfDirectChildSettles()
        {
            // Stops alternating after 20 measures, so that a cycle fails this test instead of ending the test process.
            double GetAlternatingOrigin(int measure) => measure % 2 == 1 && measure < 20 ? -27.0 : 0.0;
            // Alternates for thirteen measures, jumps in the next one (tripping the cycle check and resetting the cache),
            // and comes back a little in measure 15 so IsVisibleWindowRealized must check the post-reset measured window.
            double GetJumpingOrigin(int measure) => measure > 14 ? -980.0 : measure > 13 ? -1000.0 : measure % 2 == 1 ? 10.0 : -10.0;

            foreach (var (horizontal, cacheLength) in new[] { (false, 0.0), (true, 0.0), (false, 2.0), (true, 2.0) })
            {
                int measures = 0;
                double origin = 0.0;
                Rect lastWindow = default;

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
                                origin = cacheLength == 0.0 ? GetAlternatingOrigin(measures) : GetJumpingOrigin(measures);
                                context.LayoutOrigin = horizontal ? new Point(origin, 0) : new Point(0, origin);
                            }
                            return new Size(600, 600);
                        },
                        ArrangeLayoutFunc = (finalSize, context) => finalSize,
                    };
                    var repeater = new ItemsRepeater { HorizontalCacheLength = cacheLength, VerticalCacheLength = cacheLength, Layout = layout };
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = repeater };
                    Content.UpdateLayout();

                    string variant = $"horizontal={horizontal}, cacheLength={cacheLength}, {measures} measures";
                    // The first move of the origin needs another measure. With a cache, the post-reset move in measure 15 needs measure 16.
                    int minimum = cacheLength == 0.0 ? 2 : 16;
                    Verify.IsGreaterThanOrEqual(measures, minimum, $"The repeater must not stop before measure {minimum} ({variant}).");
                    Verify.IsLessThan(measures, 20, $"An alternating origin must be stopped ({variant}).");

                    double windowStart = horizontal ? lastWindow.Left : lastWindow.Top;
                    double windowEnd = horizontal ? lastWindow.Right : lastWindow.Bottom;
                    double visibleEnd = origin + (horizontal ? 200.0 : 300.0);
                    Verify.IsTrue(windowStart < origin + 1.5 && windowEnd > visibleEnd - 1.5,
                        $"The last measure must cover the visible window from {origin} to {visibleEnd}, but it was for {windowStart} to {windowEnd} ({variant}).");
                    Verify.IsTrue(cacheLength > 0.0 || windowStart > origin - 1.5,
                        $"Without a cache the last measure must start at the visible window at {origin}, but it started at {windowStart} ({variant}).");
                });
            }
        }

        // Scenario: a repeater without cache in a viewport of 300 DIPs, at its top or 20 DIPs below it. Its layout realizes the items in the
        //           realization rectangle, but it also moves its origin, and the scroller does not follow. The repeater learns that once from
        //           LayoutUpdated and once from EffectiveViewportChanged.
        // Expected: an origin that settles gets to its end. One that moves back and forth without an end is stopped. After that all visible items
        //           exist, the realization rectangle is small, and the repeater gets idle with all visible items as scroll anchor candidates.
        // A failure means: a layout cycle error, blank space where items should be, far too many realized items, or an app that is never idle.
        [TestMethod]
        [TestProperty("Description", "Verifies that all visible items are realized after the layout origin has moved back and forth.")]
        public void AllVisibleItemsAreRealizedAfterLayoutOriginMovesBackAndForth()
        {
            const int itemCount = 100;
            const double itemHeight = 20.0;
            const double firstItemTop = -500.0;
            const int maximumMeasures = 50;
            const string farAway = "far away and back without an end";
            var threePositions = new[] { -40.0, 40.0, 0.0 };
            var smallSteps = new[] { -6.0, -4.0, -2.0, 0.0 };

            // -65, 60, -55, 50 and so on until -5: the direction changes twelve times.
            Func<int, double> getSettlingOrigin = measure => (measure % 2 == 1 ? -1.0 : 1.0) * (70.0 - 5.0 * measure);

            // -150, 140, -130, 120, ..., -10, 0: strictly shrinking finite sequence with fifteen direction changes.
            var shrinkingToZero = new[] { -150.0, 140.0, -130.0, 120.0, -110.0, 100.0, -90.0, 80.0, -70.0, 60.0, -50.0, 40.0, -30.0, 20.0, -10.0, 0.0 };

            // The origin for the number of the measure and the top of the realization rectangle, and where it ends.
            var moves = new (string Name, Func<int, double, double> GetOrigin, double? End)[]
            {
                ("three positions without an end", (measure, windowTop) => threePositions[(measure - 1) % threePositions.Length], null),
                ("small steps without an end", (measure, windowTop) => smallSteps[(measure - 1) % smallSteps.Length], null),
                (farAway, (measure, windowTop) => measure % 2 == 1 ? -1000000.0 : 0.0, null),
                ("depends on the first realized item", (measure, windowTop) => windowTop >= -10.0 ? -40.0 : 0.0, null),
                ("twelve changes of direction", (measure, windowTop) => getSettlingOrigin(Math.Min(measure, 13)), -5.0),
                ("fifteen shrinking changes of direction", (measure, windowTop) => shrinkingToZero[Math.Min(measure - 1, shrinkingToZero.Length - 1)], 0.0),
                ("shrinking then oscillating without an end", (measure, windowTop) => measure <= 15 ? shrinkingToZero[measure - 1] : (windowTop >= -10.0 ? -40.0 : 0.0), null),
                ("ten steps in one direction", (measure, windowTop) => Math.Max(measure * -40.0, -400.0), -400.0),
            };

            foreach (var (name, getOrigin, end) in moves)
            {
                foreach (var (raiseViewportEvents, inset) in new[] { (false, 0.0), (false, 20.0), (true, 0.0), (true, 20.0) })
                {
                    if (raiseViewportEvents && name == farAway)
                    {
                        // With viewport events, two far moves cancel each other out before the repeater is arranged, so the layout pass is no cycle.
                        // But the origin also moves in every measure that the repeater queues after that, so this layout can never get idle.
                        continue;
                    }

                    int measures = 0;
                    int lastMovingMeasure = maximumMeasures;
                    int viewportEvents = 0;
                    double origin = 0.0;
                    double windowTop = 0.0;
                    double largestWindowHeight = 0.0;
                    ItemsRepeater repeater = null;

                    double GetTop(int index) => firstItemTop + index * itemHeight;

                    void VerifyVisibleItems(string expectation, Func<UIElement, bool> isAsExpected)
                    {
                        // Without viewport events, an inset repeater keeps the rectangle from before the last move of its origin, unless it was stopped.
                        bool isStopped = getOrigin(measures + 1, windowTop) != origin;
                        if (name != farAway && (inset == 0.0 || raiseViewportEvents || isStopped))
                        {
                            double visibleTop = origin - inset;
                            var otherItems = Enumerable.Range(0, itemCount).Where(i =>
                                GetTop(i) < visibleTop + 300.0 && GetTop(i) + itemHeight > visibleTop && !isAsExpected(repeater.TryGetElement(i))).ToList();
                            Verify.AreEqual(0, otherItems.Count,
                                $"All items from {visibleTop} to {visibleTop + 300.0} must {expectation}, but {string.Join(", ", otherItems)} do not " +
                                $"({name}, raiseViewportEvents={raiseViewportEvents}, inset={inset}, {measures} measures).");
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
                                    windowTop = window.Top + inset;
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
                                    origin = measures < lastMovingMeasure ? getOrigin(measures, windowTop) : origin;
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

                        string variant = $"{name}, raiseViewportEvents={raiseViewportEvents}, inset={inset}, {measures} measures, {viewportEvents} viewport events";
                        Verify.AreEqual(raiseViewportEvents, viewportEvents > 1,
                            $"EffectiveViewportChanged must follow the measures only when requested ({variant}).");
                        Verify.IsGreaterThan(measures, 1, $"The first shift must get its follow-up measure ({variant}).");
                        Verify.IsLessThan(measures, maximumMeasures, $"The layout must settle ({variant}).");
                        Verify.IsLessThanOrEqual(largestWindowHeight, 2 * 300.0 + 1.0, $"The realization rectangle must stay small ({variant}).");
                        if (end != null)
                        {
                            Verify.AreEqual(end.Value, origin, $"An origin that settles must get to its end ({variant}).");
                        }
                        VerifyVisibleItems("exist after the layout pass", item => item != null);
                        lastMovingMeasure = int.MaxValue;
                    });

                    // The repeater queues work that can measure again at the same viewport, and that registers the scroll anchor candidates.
                    bool isIdle = false;
                    int measuresAfterLayout = measures;
                    for (int round = 0; round < 5 && !isIdle; round++)
                    {
                        int measuresBefore = measures;
                        IdleSynchronizer.Wait();
                        isIdle = measures == measuresBefore;
                    }
                    Verify.IsTrue(isIdle, $"The repeater must get idle ({name}, raiseViewportEvents={raiseViewportEvents}, inset={inset}, " +
                        $"{measures - measuresAfterLayout} more measures after the layout pass).");
                    RunOnUIThread.Execute(() => VerifyVisibleItems("be scroll anchor candidates", item => item != null && item.CanBeScrollAnchor));
                }
            }
        }

        // Scenario: a repeater at the top of its ScrollPresenter or 20 DIPs below it stays at the same offset. In 20 separate layout passes its layout
        //           origin moves by 40 DIPs, in turn up and down, and then in 20 passes by half a DIP.
        // Expected: every pass with a large move measures again because the scroller does not follow, the last one too. The small moves are tolerated.
        // A failure means: the changes of direction add up over the layout passes, so the repeater stops measuring although nothing cycles. Or
        //                  small moves cause measures that they did not cause before, which can become a layout cycle of its own.
        [TestMethod]
        [TestProperty("Description", "Verifies that opposite moves of the layout origin in separate layout passes get a follow-up measure if they are larger than 1 DIP.")]
        public void OppositeOriginMovesInSeparateLayoutPassesAllGetFollowUpMeasure()
        {
            RunOnUIThread.Execute(() =>
            {
                foreach (double inset in new[] { 0.0, 20.0 })
                {
                    int measures = 0;
                    double origin = 0.0;
                    var repeater = new ItemsRepeater
                    {
                        HorizontalCacheLength = 0,
                        VerticalCacheLength = 0,
                        Margin = new Thickness(0, inset, 0, 0),
                        Layout = new MockVirtualizingLayout
                        {
                            MeasureLayoutFunc = (availableSize, context) =>
                            {
                                measures++;
                                context.LayoutOrigin = new Point(0, origin);
                                return new Size(200, 600);
                            },
                            ArrangeLayoutFunc = (finalSize, context) => finalSize,
                        },
                    };
                    var panel = new Grid { Width = 200, Height = 700 };
                    panel.Children.Add(repeater);
                    Content = new ScrollPresenter { Width = 200, Height = 300, Content = panel };
                    Content.UpdateLayout();

                    foreach (double distance in new[] { 40.0, 0.5 })
                    {
                        for (int pass = 1; pass <= 20; pass++)
                        {
                            measures = 0;
                            origin = pass % 2 == 1 ? -distance : 0.0;
                            repeater.InvalidateMeasure();
                            Content.UpdateLayout();
                            Verify.AreEqual(distance > 1.0, measures > 1,
                                $"Only a move of more than 1 DIP must be followed by another measure (move to {origin} in pass {pass}, inset={inset}, {measures} measures).");
                        }
                    }
                }
            });
        }

        // Scenario: a list with the default cache length stays at an offset where the edge of its cache is at the first item. The estimated layout
        //           origin depends on whether that item is realized, and the scroller does not follow it because scroll anchoring is turned off.
        // Expected: the list gets idle, and after the next scroll its cache is complete.
        // A failure means: a layout cycle error, or the work that the list queues after a layout pass begins the same cycle again and again.
        [TestMethod]
        [TestProperty("Description", "Verifies that a repeater with the default cache length gets idle after it has ended a layout cycle.")]
        public void RepeaterWithDefaultCacheIsIdleAfterLayoutCycle()
        {
            VerifyListIsIdleAfterLayoutCycle(itemContent: "");
        }

        // Scenario: the same list, but each item has a nested repeater. No repeater has a Layout, so all share the default one, and the nested
        //           repeaters get and lose their items while the list is measured.
        // Expected: the list gets idle all the same, and after the next scroll its cache is complete.
        // A failure means: the nested repeaters keep the list from ending the cycle.
        [TestMethod]
        [TestProperty("Description", "Verifies that a repeater with nested repeaters gets idle after it has ended a layout cycle.")]
        public void RepeaterWithNestedRepeatersIsIdleAfterLayoutCycle()
        {
            VerifyListIsIdleAfterLayoutCycle(itemContent: "<ItemsRepeater ItemsSource='{Binding Details}'/>");
        }

        private void VerifyListIsIdleAfterLayoutCycle(string itemContent)
        {
            int layoutPasses = 0;
            int clearsOfFirstItem = 0;
            ItemsRepeater repeater = null;
            ScrollPresenter scrollPresenter = null;
            var scrollCompleted = new AutoResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                repeater = new ItemsRepeater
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
                clearsOfFirstItem = 0;
                JumpTo(offset);

                bool isIdle = WaitUntilIdle();
                Verify.IsGreaterThan(clearsOfFirstItem, 0, $"Precondition: the first item is at the edge of the cache (offset={offset}).");
                Verify.IsTrue(isIdle, $"The list should get idle (offset={offset}, first item recycled {clearsOfFirstItem} times).");
            }

            JumpTo(0.0);
            Verify.IsTrue(WaitUntilIdle(), "The list should get idle at the top again.");
            RunOnUIThread.Execute(() =>
            {
                // The viewport ends at 566 DIPs, its cache at 1132 DIPs, and item 11 starts at 1021 DIPs.
                Verify.IsNotNull(repeater.TryGetElement(11), "The cache should be complete after the next scroll.");
            });

            void JumpTo(double offset)
            {
                RunOnUIThread.Execute(() =>
                {
                    scrollPresenter.ScrollTo(0, offset, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });
                Verify.IsTrue(scrollCompleted.WaitOne(DefaultWaitTimeInMS), "The jump should complete.");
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
