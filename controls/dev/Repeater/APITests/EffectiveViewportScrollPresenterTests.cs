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
                    (float)(-cacheLength / 2 * scrollPresenter.Width),
                    (float)(-cacheLength / 2 * scrollPresenter.Height),
                    (float)((1 + cacheLength) * scrollPresenter.Width),
                    (float)((1 + cacheLength) * scrollPresenter.Height));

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
                            new Rect(0, (float)(-cacheLength / 2 * scrollPresenter.Height), (float)scrollPresenter.Width, (float)((1 + cacheLength) * scrollPresenter.Height)),
                            measureRealizationRects.Last(),
                            "The window grows to its full height and not sideways.");
                        Verify.IsTrue(measureRealizationRects.All(rect => rect.X >= 0 && rect.Width <= scrollPresenter.Width), "Never wider than the viewport.");
                    }
                    else
                    {
                        Verify.AreEqual(new Rect(0, 0, (float)scrollPresenter.Width, (float)scrollPresenter.Height), measureRealizationRects.Last(),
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
                            new Rect(0, (float)(-cacheLength / 2 * scrollPresenter.Height), (float)scrollPresenter.Width, (float)((1 + cacheLength) * scrollPresenter.Height)),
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

                var items = Enumerable.Range(0, 400).Select(i => string.Format("{0}: {1}", i, lorem.Substring(0, 250))).ToList();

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
