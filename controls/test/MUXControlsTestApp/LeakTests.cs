// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Numerics;
using System.Runtime.CompilerServices;
using System.Threading;

using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

using Common;
using Microsoft.UI.Composition;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using System.Linq;
using Microsoft.UI.Xaml.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class LeakTests : ApiTestBase
    {
        private sealed class SelfHandlingWindow : Window
        {
            public SelfHandlingWindow()
            {
                Closed += OnClosed;
            }

            private void OnClosed(object sender, WindowEventArgs args)
            {
            }
        }

        private sealed partial class DerivedDispatcherTimer : DispatcherTimer
        {
        }

        private sealed partial class DispatcherTimerOwner : Grid
        {
            public DerivedDispatcherTimer Timer { get; }
            private readonly ManualResetEvent _tickEvent;
            private readonly bool _stopOnTick;

            public DispatcherTimerOwner(ManualResetEvent tickEvent, bool stopOnTick = false)
            {
                _tickEvent = tickEvent;
                _stopOnTick = stopOnTick;
                Timer = new DerivedDispatcherTimer { Interval = TimeSpan.FromMilliseconds(15) };
                Timer.Tick += OnTick;
            }

            private void OnTick(object sender, object e)
            {
                if (_stopOnTick)
                {
                    Timer.Stop();
                }

                _tickEvent.Set();
            }
        }

        private sealed class RunningTimerState
        {
            public ManualResetEvent Ticked { get; } = new ManualResetEvent(false);
            public ManualResetEvent Stopped { get; } = new ManualResetEvent(false);
            public volatile bool StopOnNextTick;

            public void OnTick(object sender, object e)
            {
                Ticked.Set();
                if (StopOnNextTick && sender is DispatcherTimer timer)
                {
                    timer.Stop();
                    Stopped.Set();
                }
            }
        }

        void CheckLeaks(Dictionary<string, WeakReference> objects)
        {
            foreach (var pair in objects)
            {
                Log.Comment("Checking if object {0} has been collected", pair.Key);
                object target = pair.Value.Target;
                if (target != null)
                {
                    Verify.DisableVerifyFailureExceptions = true; // throwing exceptions makes running this in TDP harder
                    Verify.Fail(String.Format("Object {0} is still alive when it should not be.", target));
                    Verify.DisableVerifyFailureExceptions = false;
                }
            }
            objects.Clear();
        }

        [TestMethod]
        public void VerifySimpleCollectionScenario()
        {
            // This test caught bug 6578691 in the past, but we didn't notice for a while because the repro rate was relatively
            // low and it often was marked as "pass" after re-runs.  So, we run 100 iterations to help us catch an issue like this
            // more reliably in the future.
            for (int i = 0; i < 100; ++i)
            {
                Log.Comment("Iteration {0}...", i);

                var objects = new Dictionary<string, WeakReference>();

                RunOnUIThread.Execute(() =>
                {
                    var rating = new RatingControl();
                    objects["Rating"] = new WeakReference(rating);

                    var colorPicker = new ColorPicker();
                    objects["ColorPicker"] = new WeakReference(colorPicker);

                    var navigationView = new NavigationView();
                    objects["NavigationView"] = new WeakReference(navigationView);

                    var parallaxView = new ParallaxView();
                    objects["ParallaxView"] = new WeakReference(parallaxView);

                    var scrollPresenter = new ScrollPresenter();
                    objects["ScrollPresenter"] = new WeakReference(scrollPresenter);

                    var scrollView = new ScrollView();
                    objects["ScrollView"] = new WeakReference(scrollView);
                });

                WaitAndGC();
                RunOnUIThread.Execute(() => CheckLeaks(objects));
                IdleSynchronizer.Wait();
            }
        }


        [TestMethod]
        [TestProperty("Ignore", "True")]    // Task 27843113: DCPP: LeakTests.VerifyEventCycleScenario and ValidateCollectionApisWithResourceDictionary are unreliable
        public void VerifyEventCycleScenario()
        {
            var objects = new Dictionary<string, WeakReference>();

            // Create EventCycle but don't add it to the tree. Demonstrates cycle with Events.
            Log.Comment("Create EventCycle but don't add it to the tree. Demonstrates cycle with Events");
            RunOnUIThread.Execute(() =>
            {
                var eventCycle = new MUXControlsTestApp.EventCycleTest(false);
                objects["EventCycle"] = new WeakReference(eventCycle);
            });
            IdleSynchronizer.Wait();

            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();

            Log.Comment("Verify that EventCycleTest object got collected.");
            // Verify that EventCycle got collected.
            RunOnUIThread.Execute(() => CheckLeaks(objects));
            IdleSynchronizer.Wait();

            // Now make another EventCycle object but this time add it to the tree.
            Log.Comment("Now make another EventCycle object but this time add it to the tree.");
            RunOnUIThread.Execute(() =>
            {
                var eventCycle = new MUXControlsTestApp.EventCycleTest();
                Content = eventCycle;
                objects["EventCycle"] = new WeakReference(eventCycle);
                Content.UpdateLayout();
                // After templates have been expanded, now remove it. After the dust has settled we expect that things have been GC'd.
                Log.Comment("After templates have been expanded, now remove it. After the dust has settled we expect that things have been GC'd.");
                Content = null;
            });

            WaitAndGC();
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        [TestMethod]
        public void VerifyClosedWindowWithSelfHandlerDoesNotLeak()
        {
            var objects = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                objects["Window"] = CreateAndCloseSelfHandlingWindow();
            });

            WaitAndGC();
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        [TestMethod]
        public void VerifyReleaseQueueDuringBackgroundGC()
        {
            Microsoft.UI.Dispatching.DispatcherQueue dispatcher = null;
            RunOnUIThread.Execute(() => dispatcher = Microsoft.UI.Dispatching.DispatcherQueue.GetForCurrentThread());
            ReleaseQueueTestHelper.RunBackgroundGCAsync(dispatcher).GetAwaiter().GetResult();
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference CreateAndCloseSelfHandlingWindow()
        {
            var window = new SelfHandlingWindow();
            var windowReference = new WeakReference(window);
            window.Content = new Grid();
            window.Activate();
            window.Close();
            return windowReference;
        }

        private sealed partial class MeasuringPage : Page
        {
            public int MeasureCount { get; private set; }

            protected override global::Windows.Foundation.Size MeasureOverride(global::Windows.Foundation.Size availableSize)
            {
                MeasureCount++;
                return base.MeasureOverride(availableSize);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that closing a Window containing a Page after reading XamlRoot does not resurrect a pegged XamlRoot on the shut-down VisualTree, and reusing a Page across Windows still re-subscribes to LayoutBoundsChangedHelper and cleans up.")]
        public void VerifyClosedWindowWithPageAfterXamlRootReadDoesNotLeak()
        {
            var objects = new Dictionary<string, WeakReference>();

            CreateActivateAndCloseWindowWithContent(
                () => new Page() { Content = new TextBlock() { Text = "PageLeakRepro" } },
                objects);

            WaitAndGCWithRetries(objects);
            RunOnUIThread.Execute(() => CheckLeaks(objects));

            // Reuse the same Page across two sequential Windows to ensure Page's
            // LayoutBoundsChangedHelper cleanup resets its token, subscribes to Window2's
            // XamlRoot.Changed notifications, and does not leak either Window.
            // Keep the strong MeasuringPage reference isolated inside a NoInlining helper
            // so Debug/x86chk JIT frames cannot keep it rooted during WaitAndGCWithRetries.
            var reusedObjects = new Dictionary<string, WeakReference>();
            CreateAndReusePageAcrossTwoWindows(reusedObjects);

            WaitAndGCWithRetries(reusedObjects);
            RunOnUIThread.Execute(() => CheckLeaks(reusedObjects));
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateAndReusePageAcrossTwoWindows(Dictionary<string, WeakReference> reusedObjects)
        {
            MeasuringPage sharedPage = null;

            RunOnUIThread.Execute(() =>
            {
                sharedPage = new MeasuringPage() { Content = new TextBlock() { Text = "ReusedPage" } };
            });

            CreateActivateAndCloseWindowWithExistingContent(sharedPage, "Window1", reusedObjects, verifyLayoutBoundsResubscribed: false);
            CreateActivateAndCloseWindowWithExistingContent(sharedPage, "Window2", reusedObjects, verifyLayoutBoundsResubscribed: true);

            RunOnUIThread.Execute(() =>
            {
                reusedObjects["SharedPage"] = new WeakReference(sharedPage);
                sharedPage = null;
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that reading UIElement.XamlRoot inside an Unloaded handler during Window close returns null after VisualTree::Shutdown and does not resurrect a leaked XamlRoot.")]
        public void VerifyClosedWindowWithUnloadedReadingXamlRootDoesNotLeak()
        {
            var objects = new Dictionary<string, WeakReference>();
            bool unloadedFired = false;
            bool xamlRootWasNullInUnloaded = false;

            CreateActivateAndCloseWindowWithContent(
                () =>
                {
                    var grid = new Grid();
                    grid.Unloaded += (sender, args) =>
                    {
                        unloadedFired = true;
                        var xamlRootInUnloaded = grid.XamlRoot;
                        xamlRootWasNullInUnloaded = (xamlRootInUnloaded == null);
                        if (xamlRootInUnloaded != null)
                        {
                            objects["ResurrectedXamlRoot"] = new WeakReference(xamlRootInUnloaded);
                        }
                    };
                    return grid;
                },
                objects);

            WaitAndGCWithRetries(objects);
            Verify.IsTrue(unloadedFired, "Expected Unloaded to fire when closing Window.");
            RunOnUIThread.Execute(() => CheckLeaks(objects));
            Verify.IsTrue(xamlRootWasNullInUnloaded, "Expected UIElement.XamlRoot to be null in Unloaded after VisualTree::Shutdown.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that closing a Window containing a CommandBar, AppBar, and SplitView after reading XamlRoot does not leak.")]
        public void VerifyClosedWindowWithAppBarAndSplitViewAfterXamlRootReadDoesNotLeak()
        {
            var objects = new Dictionary<string, WeakReference>();

            CreateActivateAndCloseWindowWithContent(
                () =>
                {
                    var panel = new StackPanel();
                    panel.Children.Add(new CommandBar());
                    panel.Children.Add(new AppBar());
                    panel.Children.Add(new SplitView());
                    return panel;
                },
                objects);

            WaitAndGCWithRetries(objects);
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        private sealed partial class WindowClosingAppBar : AppBar
        {
            public Window TargetWindow { get; set; }
            public bool XamlRootWasNullBeforeBase { get; private set; }
            public bool BaseOnOpeningCompleted { get; private set; }

            protected override void OnOpening(object e)
            {
                TargetWindow?.Close();
                TargetWindow = null;
                XamlRootWasNullBeforeBase = (XamlRoot == null);
                base.OnOpening(e);
                BaseOnOpeningCompleted = true;
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that a delayed FlyoutBase.ShowAt call on an element from a closed Window whose old XamlRoot is still held does not fail-fast and does not poison the Flyout for reuse.")]
        public void VerifyClosedWindowDelayedFlyoutShowAtDoesNotFailFast()
        {
            Window window1 = null;
            Window window2 = null;
            Button closedButton = null;
            Button liveButton = null;
            XamlRoot heldOldXamlRoot = null;
            Flyout flyout = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    window1 = new Window();
                    closedButton = new Button() { Content = "Closed" };
                    window1.Content = closedButton;
                    window1.Activate();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    heldOldXamlRoot = closedButton.XamlRoot;
                    Verify.IsNotNull(heldOldXamlRoot, "Expected XamlRoot on open Window.");
                    window1.Close();
                    window1 = null;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    flyout = new Flyout() { Content = new TextBlock() { Text = "Delayed" } };
                    flyout.ShowAt(closedButton);
                    Verify.IsFalse(flyout.IsOpen, "Flyout should not open on a closed window's element.");

                    // Reusing the same Flyout on a live Window must still succeed.
                    window2 = new Window();
                    liveButton = new Button() { Content = "Live" };
                    window2.Content = liveButton;
                    window2.Activate();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    flyout.ShowAt(liveButton);
                    Verify.IsTrue(flyout.IsOpen, "Flyout should open normally on a live Window after a skipped ShowAt on a closed Window.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    flyout?.Hide();
                    window1?.Close();
                    window2?.Close();
                    window1 = null;
                    window2 = null;
                    closedButton = null;
                    liveButton = null;
                    heldOldXamlRoot = null;
                    flyout = null;
                });

                IdleSynchronizer.Wait();
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that clearing Page.TopAppBar after Window close resets the AppBar to inline mode so reusing it inline in another Window opens via the inline overlay path.")]
        public void VerifyClosedWindowClearedPageTopAppBarReusedInlineOpensInline()
        {
            Window window1 = null;
            Window window2 = null;
            Page page1 = null;
            AppBar reusedBar = null;
            bool inlineOverlayInserted = false;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    reusedBar = new AppBar() { Content = new TextBlock() { Text = "ReusedBar" } };
                    page1 = new Page()
                    {
                        TopAppBar = reusedBar,
                        Content = new Grid(),
                    };
                    window1 = new Window() { Content = page1 };
                    window1.Activate();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    window1.Close();
                    window1 = null;
                    page1.TopAppBar = null;
                    page1 = null;
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var panel = new StackPanel();
                    panel.Children.Add(reusedBar);
                    window2 = new Window() { Content = panel };
                    window2.Activate();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    reusedBar.IsOpen = true;
                    reusedBar.UpdateLayout();

                    // AppBar::SetupOverlayState runs only in AppBarMode_Inline and inserts a 1x1
                    // light-dismiss Rectangle at index 0 of its LayoutRoot Grid.
                    var layoutRoot = VisualTreeHelper.GetChildrenCount(reusedBar) > 0
                        ? VisualTreeHelper.GetChild(reusedBar, 0) as Grid
                        : null;
                    inlineOverlayInserted = layoutRoot != null &&
                        layoutRoot.Children.Count > 0 &&
                        layoutRoot.Children[0] is Rectangle;
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (reusedBar != null)
                    {
                        reusedBar.IsOpen = false;
                    }
                    if (page1 != null)
                    {
                        page1.TopAppBar = null;
                        page1 = null;
                    }
                    window1?.Close();
                    window2?.Close();
                    window1 = null;
                    window2 = null;
                    reusedBar = null;
                });

                IdleSynchronizer.Wait();
            }

            Verify.IsTrue(inlineOverlayInserted,
                "Expected reused AppBar cleared from Page.TopAppBar after Window close to reset to AppBarMode_Inline and create its inline overlay.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that closing the Window inside an AppBar.OnOpening override before calling base does not crash when ClosedDisplayMode is Hidden.")]
        public void VerifyClosedWindowHiddenTopAppBarOnOpeningDoesNotCrash()
        {
            Window window = null;
            WindowClosingAppBar bar = null;
            bool xamlRootWasNullBeforeBase = false;
            bool baseCompleted = false;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    bar = new WindowClosingAppBar()
                    {
                        ClosedDisplayMode = AppBarClosedDisplayMode.Hidden,
                        Content = new TextBlock() { Text = "HiddenBar" },
                    };
                    var page = new Page()
                    {
                        TopAppBar = bar,
                        Content = new Grid(),
                    };
                    window = new Window() { Content = page };
                    bar.TargetWindow = window;
                    window.Activate();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    bar.IsOpen = true;
                    xamlRootWasNullBeforeBase = bar.XamlRootWasNullBeforeBase;
                    baseCompleted = bar.BaseOnOpeningCompleted;
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (bar != null)
                    {
                        bar.TargetWindow = null;
                        bar = null;
                    }
                    window?.Close();
                    window = null;
                });

                IdleSynchronizer.Wait();
            }

            Verify.IsTrue(xamlRootWasNullBeforeBase,
                "Expected AppBar.XamlRoot to be null after closing Window inside OnOpening before calling base.");
            Verify.IsTrue(baseCompleted,
                "Expected AppBar.OnOpening base call to complete without crashing when the Window closes before base.OnOpening.");
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that TopAppBar and BottomAppBar on a non-full-window Page resize when the Window resizes even when no Page has previously unloaded or registered with LayoutBoundsChangedHelper.")]
        public void VerifyNonFullWindowPageTopBottomAppBarsResizeWithWindow()
        {
            Window window = null;
            CommandBar topBar = null;
            CommandBar bottomBar = null;
            double initialTopWidth = 0;
            double initialBottomWidth = 0;
            double resizedTopWidth = 0;
            double resizedBottomWidth = 0;
            using var topLoaded = new global::System.Threading.AutoResetEvent(false);
            using var topResized = new global::System.Threading.AutoResetEvent(false);
            using var bottomResized = new global::System.Threading.AutoResetEvent(false);
            RoutedEventHandler onTopLoaded = (s, e) => topLoaded.Set();
            SizeChangedEventHandler onTopSizeChanged = null;
            SizeChangedEventHandler onBottomSizeChanged = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    topBar = new CommandBar();
                    bottomBar = new CommandBar();
                    topBar.Loaded += onTopLoaded;

                    var page = new Page()
                    {
                        TopAppBar = topBar,
                        BottomAppBar = bottomBar,
                        Content = new Grid(),
                    };

                    // Host the Page in a sub-region of the Window (like a shell with top chrome)
                    // so Page.CalculateUpdatedBounds does not apply full-window layout bounds.
                    var shell = new Grid();
                    shell.RowDefinitions.Add(new RowDefinition() { Height = new GridLength(64) });
                    shell.RowDefinitions.Add(new RowDefinition() { Height = new GridLength(1, GridUnitType.Star) });
                    Grid.SetRow(page, 1);
                    shell.Children.Add(page);

                    window = new Window() { Content = shell };
                    window.AppWindow.Resize(new global::Windows.Graphics.SizeInt32(800, 600));
                    window.Activate();
                });

                Verify.IsTrue(topLoaded.WaitOne(TimeSpan.FromSeconds(5)), "Expected TopAppBar to load.");

                RunOnUIThread.Execute(() =>
                {
                    topBar.UpdateLayout();
                    bottomBar.UpdateLayout();
                    initialTopWidth = topBar.ActualWidth;
                    initialBottomWidth = bottomBar.ActualWidth;
                    Log.Comment("Initial AppBar widths: top={0}, bottom={1}", initialTopWidth, initialBottomWidth);

                    onTopSizeChanged = (s, e) =>
                    {
                        if (Math.Abs(e.NewSize.Width - initialTopWidth) > 50.0)
                        {
                            topResized.Set();
                        }
                    };
                    onBottomSizeChanged = (s, e) =>
                    {
                        if (Math.Abs(e.NewSize.Width - initialBottomWidth) > 50.0)
                        {
                            bottomResized.Set();
                        }
                    };
                    topBar.SizeChanged += onTopSizeChanged;
                    bottomBar.SizeChanged += onBottomSizeChanged;

                    window.AppWindow.Resize(new global::Windows.Graphics.SizeInt32(520, 600));
                });

                Verify.IsTrue(topResized.WaitOne(TimeSpan.FromSeconds(5)), "Expected TopAppBar SizeChanged after Window resize.");
                Verify.IsTrue(bottomResized.WaitOne(TimeSpan.FromSeconds(5)), "Expected BottomAppBar SizeChanged after Window resize.");

                RunOnUIThread.Execute(() =>
                {
                    resizedTopWidth = topBar.ActualWidth;
                    resizedBottomWidth = bottomBar.ActualWidth;
                    Log.Comment("Resized AppBar widths: top={0}, bottom={1}", resizedTopWidth, resizedBottomWidth);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (topBar != null)
                    {
                        topBar.Loaded -= onTopLoaded;
                        if (onTopSizeChanged != null)
                        {
                            topBar.SizeChanged -= onTopSizeChanged;
                        }
                    }
                    if (bottomBar != null && onBottomSizeChanged != null)
                    {
                        bottomBar.SizeChanged -= onBottomSizeChanged;
                    }
                    window?.Close();
                    window = null;
                    topBar = null;
                    bottomBar = null;
                });

                IdleSynchronizer.Wait();
            }

            Verify.IsGreaterThan(initialTopWidth, 0.0, "Expected non-zero initial TopAppBar width.");
            Verify.IsGreaterThan(initialBottomWidth, 0.0, "Expected non-zero initial BottomAppBar width.");
            Verify.IsLessThan(resizedTopWidth, initialTopWidth - 50.0,
                string.Format("Expected TopAppBar width to shrink after Window resize (initial={0}, resized={1}).", initialTopWidth, resizedTopWidth));
            Verify.IsLessThan(resizedBottomWidth, initialBottomWidth - 50.0,
                string.Format("Expected BottomAppBar width to shrink after Window resize (initial={0}, resized={1}).", initialBottomWidth, resizedBottomWidth));
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateActivateAndCloseWindowWithContent(
            Func<UIElement> createContent,
            Dictionary<string, WeakReference> objects)
        {
            Window window = null;
            UIElement content = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    window = new Window();
                    content = createContent();
                    window.Content = content;
                    window.Activate();
                });

                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var xamlRoot = content.XamlRoot;
                    Verify.IsNotNull(xamlRoot, "Expected XamlRoot to be created while Window is open.");

                    objects["Window"] = new WeakReference(window);
                    objects["Content"] = new WeakReference(content);
                    objects["XamlRoot"] = new WeakReference(xamlRoot);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    window?.Close();
                    window = null;
                    content = null;
                });

                IdleSynchronizer.Wait();
            }
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateActivateAndCloseWindowWithExistingContent(
            MeasuringPage content,
            string prefix,
            Dictionary<string, WeakReference> objects,
            bool verifyLayoutBoundsResubscribed)
        {
            Window window = null;
            global::Windows.Foundation.TypedEventHandler<XamlRoot, XamlRootChangedEventArgs> onXamlRootChanged = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    window = new Window();
                    window.Content = content;
                    window.Activate();
                });

                IdleSynchronizer.Wait();

                if (verifyLayoutBoundsResubscribed)
                {
                    int measureCountBefore = 0;
                    int xamlRootChangedCount = 0;
                    onXamlRootChanged = (s, e) => xamlRootChangedCount++;

                    RunOnUIThread.Execute(() =>
                    {
                        var xamlRoot = content.XamlRoot;
                        Verify.IsNotNull(xamlRoot, "Expected XamlRoot on reused Page in second Window.");
                        xamlRoot.Changed += onXamlRootChanged;
                        measureCountBefore = content.MeasureCount;
                        window.AppWindow.Hide();
                    });

                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        window.AppWindow.Show();
                    });

                    IdleSynchronizer.Wait();

                    RunOnUIThread.Execute(() =>
                    {
                        var xamlRoot = content.XamlRoot;
                        if (xamlRoot != null)
                        {
                            // Unsubscribe so the nested closure (which references the outer display class
                            // holding `content`) cannot keep the reused MeasuringPage alive.
                            xamlRoot.Changed -= onXamlRootChanged;
                            onXamlRootChanged = null;
                        }
                        Verify.IsGreaterThan(xamlRootChangedCount, 0, "Expected XamlRoot.Changed to fire when toggling Window visibility.");
                        Verify.IsGreaterThan(content.MeasureCount, measureCountBefore,
                            "Expected reused Page to re-subscribe to Window2's LayoutBoundsChangedHelper and invalidate measure on XamlRoot.Changed.");
                    });
                }

                RunOnUIThread.Execute(() =>
                {
                    var xamlRoot = content.XamlRoot;
                    Verify.IsNotNull(xamlRoot, "Expected XamlRoot to be created while Window is open.");

                    objects[prefix] = new WeakReference(window);
                    objects[prefix + "_XamlRoot"] = new WeakReference(xamlRoot);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (onXamlRootChanged != null && content?.XamlRoot != null)
                    {
                        content.XamlRoot.Changed -= onXamlRootChanged;
                        onXamlRootChanged = null;
                    }
                    window?.Close();
                    window = null;
                });

                IdleSynchronizer.Wait();
            }
        }

        private void WaitAndGCWithRetries(Dictionary<string, WeakReference> objects)
        {
            for (int pass = 0; pass < 5; pass++)
            {
                WaitAndGC();
                RunOnUIThread.Execute(() => { });
                IdleSynchronizer.Wait();

                // Check Target, like CheckLeaks does. It can still return an object when IsAlive is false, because
                // the native object may be released a bit later than its managed wrapper.
                bool allCollected = false;
                RunOnUIThread.Execute(() => allCollected = objects.Values.All(r => r.Target == null));
                if (allCollected)
                {
                    break;
                }
            }
        }

        [TestMethod]
        public void VerifySubclassedDispatcherTimerDoesNotLeak()
        {
            var objects = new Dictionary<string, WeakReference>();

            using (var ownerTickEvent = new ManualResetEvent(false))
            using (var stopInTickEvent = new ManualResetEvent(false))
            {
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        objects["NeverStartedDerivedTimer"] = CreateNeverStartedDerivedTimer();
                    });

                    RunDerivedTimerReattachCycle(ownerTickEvent, objects, "Owner", "DerivedTimer");

                    RunOnUIThread.Execute(() =>
                    {
                        CreateAndAttachDerivedTimerOwner(stopInTickEvent, objects, "SelfStoppingOwner", "SelfStoppingDerivedTimer", stopOnTick: true);
                    });

                    Verify.IsTrue(stopInTickEvent.WaitOne(TimeSpan.FromSeconds(5)), "Self-stopping derived timer should tick and stop.");

                    RunOnUIThread.Execute(() => Content = null);
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (Content is DispatcherTimerOwner remainingOwner)
                        {
                            remainingOwner.Timer.Stop();
                            Content = null;
                        }
                    });
                }
            }

            WaitAndGC();
            WaitAndGC();
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void RunDerivedTimerReattachCycle(
            ManualResetEvent tickEvent,
            Dictionary<string, WeakReference> objects,
            string ownerKey,
            string timerKey)
        {
            DispatcherTimerOwner owner = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    owner = CreateAndAttachDerivedTimerOwner(tickEvent, objects, ownerKey, timerKey);
                });

                Verify.IsTrue(tickEvent.WaitOne(TimeSpan.FromSeconds(5)), "Derived timer should tick after initial attachment.");

                // Detach and flush so Unloaded fires before reattaching.
                RunOnUIThread.Execute(() =>
                {
                    owner.Timer.Stop();
                    Content = null;
                });
                IdleSynchronizer.Wait();

                // Reattach and verify the timer ticks again after Loaded.
                RunOnUIThread.Execute(() =>
                {
                    Content = owner;
                    tickEvent.Reset();
                    owner.Timer.Start();
                });
                IdleSynchronizer.Wait();

                Verify.IsTrue(tickEvent.WaitOne(TimeSpan.FromSeconds(5)), "Derived timer should tick again after reattachment.");
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    owner?.Timer.Stop();
                    Content = null;
                });
            }
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference CreateNeverStartedDerivedTimer()
        {
            return new WeakReference(new DerivedDispatcherTimer());
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private DispatcherTimerOwner CreateAndAttachDerivedTimerOwner(
            ManualResetEvent tickEvent,
            Dictionary<string, WeakReference> objects,
            string ownerKey,
            string timerKey,
            bool stopOnTick = false)
        {
            var owner = new DispatcherTimerOwner(tickEvent, stopOnTick);
            objects[ownerKey] = new WeakReference(owner);
            objects[timerKey] = new WeakReference(owner.Timer);
            Content = owner;
            owner.Timer.Start();
            return owner;
        }

        [TestMethod]
        public void VerifyRunningSubclassedDispatcherTimerSurvivesGC()
        {
            var objects = new Dictionary<string, WeakReference>();
            var derivedState = new RunningTimerState();
            var plainState = new RunningTimerState();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    objects["RunningDerivedTimer"] = StartUnreferencedTimer(isDerived: true, derivedState);
                    objects["RunningPlainTimer"] = StartUnreferencedTimer(isDerived: false, plainState);
                });

                Verify.IsTrue(derivedState.Ticked.WaitOne(TimeSpan.FromSeconds(5)), "Running derived timer should tick before GC.");
                Verify.IsTrue(plainState.Ticked.WaitOne(TimeSpan.FromSeconds(5)), "Running plain timer should tick before GC.");

                // Force GC while no managed references are held to either running timer.
                WaitAndGC();
                WaitAndGC();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNotNull(objects["RunningDerivedTimer"].Target, "Running subclassed DispatcherTimer should survive GC.");
                    Verify.IsNotNull(objects["RunningPlainTimer"].Target, "Running plain DispatcherTimer should survive GC.");
                });

                derivedState.Ticked.Reset();
                plainState.Ticked.Reset();
                Verify.IsTrue(derivedState.Ticked.WaitOne(TimeSpan.FromSeconds(5)), "Running derived timer should keep ticking after GC.");
                Verify.IsTrue(plainState.Ticked.WaitOne(TimeSpan.FromSeconds(5)), "Running plain timer should keep ticking after GC.");

                derivedState.StopOnNextTick = true;
                plainState.StopOnNextTick = true;
                Verify.IsTrue(derivedState.Stopped.WaitOne(TimeSpan.FromSeconds(5)), "Running derived timer should stop on next tick.");
                Verify.IsTrue(plainState.Stopped.WaitOne(TimeSpan.FromSeconds(5)), "Running plain timer should stop on next tick.");

                WaitAndGC();
                WaitAndGC();
                RunOnUIThread.Execute(() => CheckLeaks(objects));
            }
            finally
            {
                // Ensure timers stop even if an assertion failed before normal teardown.
                derivedState.StopOnNextTick = true;
                plainState.StopOnNextTick = true;
                RunOnUIThread.Execute(() =>
                {
                    (objects.TryGetValue("RunningDerivedTimer", out var dw) ? dw.Target as DispatcherTimer : null)?.Stop();
                    (objects.TryGetValue("RunningPlainTimer", out var pw) ? pw.Target as DispatcherTimer : null)?.Stop();
                });
                derivedState.Ticked.Dispose();
                derivedState.Stopped.Dispose();
                plainState.Ticked.Dispose();
                plainState.Stopped.Dispose();
            }
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static WeakReference StartUnreferencedTimer(bool isDerived, RunningTimerState state)
        {
            DispatcherTimer timer = isDerived ? new DerivedDispatcherTimer() : new DispatcherTimer();
            timer.Interval = TimeSpan.FromMilliseconds(15);
            timer.Tick += state.OnTick;
            timer.Start();
            return new WeakReference(timer);
        }

        // The handler on Source references the panel, so Source can reach Target, like elements of the same control usually can.
        private sealed partial class AnimatedPanel : StackPanel
        {
            public Border Source { get; } = new Border { Width = 50, Height = 50 };
            public Border Target { get; } = new Border { Width = 50, Height = 50 };

            public AnimatedPanel()
            {
                Children.Add(Source);
                Children.Add(Target);
                Source.SizeChanged += OnSourceSizeChanged;
            }

            private void OnSourceSizeChanged(object sender, SizeChangedEventArgs e)
            {
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that UIElement.StartAnimation doesn't keep an element referenced by the animation alive after it leaves the tree.")]
        public void VerifyElementAnimationReferencingElementDoesNotLeak()
        {
            VerifyRemovedAnimatedPanelIsCollected(panel => panel.Target.StartAnimation(CreateOpacityAnimation(panel.Source)));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that Visual.StartAnimation doesn't keep an element referenced by the animation alive after it leaves the tree.")]
        public void VerifyVisualAnimationReferencingElementDoesNotLeak()
        {
            VerifyRemovedAnimatedPanelIsCollected(panel =>
                ElementCompositionPreview.GetElementVisual(panel.Target).StartAnimation("Opacity", CreateOpacityAnimation(panel.Source)));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that UIElement.StartAnimation doesn't keep an element alive when the animation references its Visual.")]
        public void VerifyElementAnimationReferencingVisualDoesNotLeak()
        {
            VerifyRemovedAnimatedPanelIsCollected(panel =>
            {
                var animation = CompositionTarget.GetCompositorForCurrentThread().CreateExpressionAnimation("source.Size.X / 100");
                animation.SetReferenceParameter("source", ElementCompositionPreview.GetElementVisual(panel.Source));
                animation.Target = "Opacity";
                panel.Target.StartAnimation(animation);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that an element referenced only by a running animation is collected, and that the animation keeps its value.")]
        public void VerifyRunningElementAnimationDoesNotKeepReferencedElementAlive()
        {
            var objects = new Dictionary<string, WeakReference>();
            Border target = null;

            RunOnUIThread.Execute(() =>
            {
                target = new Border { Width = 50, Height = 50 };
                var panel = new StackPanel();
                panel.Children.Add(target);
                Content = panel;

                AddAnimationSource(panel, target, objects);
                panel.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => ((StackPanel)Content).Children.RemoveAt(1));
            WaitAndGCWithRetries(objects);
            RunOnUIThread.Execute(() => CheckLeaks(objects));

            // Stopping the animation writes its current value back to the property, when the compositor reports the completion.
            var opacityChanged = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1.0, target.Opacity);
                target.RegisterPropertyChangedCallback(UIElement.OpacityProperty, (sender, property) => opacityChanged.Set());

                var animation = CompositionTarget.GetCompositorForCurrentThread().CreateExpressionAnimation();
                animation.Target = "Opacity";
                target.StopAnimation(animation);
            });
            Verify.IsTrue(opacityChanged.WaitOne(TimeSpan.FromSeconds(5)), "Expected the final value after stopping the animation.");
            RunOnUIThread.Execute(() => Verify.AreEqual(0.5, target.Opacity));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies which animations can take over from a running one, given that XAML only remembers the target that was started.")]
        public void VerifyElementAnimationHandsOffByStartedTarget()
        {
            Border target = null;

            RunOnUIThread.Execute(() =>
            {
                target = new Border { Width = 50, Height = 50 };
                Content = target;
                target.UpdateLayout();

                var animation = CreateSubChannelAnimation("Translation.X", 40);
                target.StartAnimation(animation);
                Verify.Throws<ArgumentException>(() => target.StartAnimation(CreateSubChannelAnimation("Translation.Y", 60)));

                // Changing the target of the animation object doesn't affect the animation that's already running.
                animation.Target = "Translation.Y";
                Verify.Throws<ArgumentException>(() => target.StartAnimation(CreateSubChannelAnimation("Translation.Y", 60)));
                target.StartAnimation(CreateSubChannelAnimation("translation.x", 60));
                GC.KeepAlive(animation);
            });
            WaitForTranslation(target, new Vector3(60, 0, 0));

            RunOnUIThread.Execute(() =>
            {
                target.Translation = Vector3.Zero;

                // The same animation can be started again on another sub-channel.
                var animation = CreateSubChannelAnimation("Translation.X", 40);
                target.StartAnimation(animation);
                animation.Target = "Translation.Y";
                target.StartAnimation(animation);
            });
            WaitForTranslation(target, new Vector3(40, 40, 0));

            RunOnUIThread.Execute(() =>
            {
                target.StartAnimation(CreateSubChannelAnimation("Translation.X", 60));

                // An animation of the whole property replaces the one of a sub-channel.
                var animation = CompositionTarget.GetCompositorForCurrentThread().CreateVector3KeyFrameAnimation();
                animation.InsertKeyFrame(1, new Vector3(10, 20, 30));
                animation.Duration = TimeSpan.FromMilliseconds(100);
                animation.Target = "Translation";
                target.StartAnimation(animation);
            });
            WaitForTranslation(target, new Vector3(10, 20, 30));

            RunOnUIThread.Execute(() =>
            {
                var animation = CreateSubChannelAnimation("Translation.X", 60);
                target.StartAnimation(animation);

                // So does a transition. It only runs if animations are enabled in the system.
                animation.Target = "Translation";
                target.TranslationTransition = new Vector3Transition();
                target.Translation = new Vector3(0, 60, 0);
                GC.KeepAlive(animation);
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Verify.AreEqual(new Vector3(0, 60, 0), target.Translation));
        }

        private static ScalarKeyFrameAnimation CreateSubChannelAnimation(string target, float value)
        {
            var animation = CompositionTarget.GetCompositorForCurrentThread().CreateScalarKeyFrameAnimation();
            animation.InsertKeyFrame(1, value);
            animation.Duration = TimeSpan.FromMilliseconds(100);
            animation.Target = target;
            return animation;
        }

        // XAML updates the property when the compositor reports that the animation completed.
        private static void WaitForTranslation(UIElement element, Vector3 expected)
        {
            Vector3 actual = default;
            for (int i = 0; i < 100 && actual != expected; i++)
            {
                Thread.Sleep(50);
                RunOnUIThread.Execute(() => actual = element.Translation);
            }
            Verify.AreEqual(expected, actual);
        }

        private void VerifyRemovedAnimatedPanelIsCollected(Action<AnimatedPanel> startAnimation)
        {
            var objects = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() => AddAnimatedPanel(startAnimation, objects));
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() => Content = null);
            WaitAndGCWithRetries(objects);
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void AddAnimatedPanel(Action<AnimatedPanel> startAnimation, Dictionary<string, WeakReference> objects)
        {
            var panel = new AnimatedPanel();
            objects["Panel"] = new WeakReference(panel);
            objects["Source"] = new WeakReference(panel.Source);
            objects["Target"] = new WeakReference(panel.Target);

            Content = panel;
            panel.UpdateLayout();
            startAnimation(panel);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void AddAnimationSource(StackPanel panel, UIElement target, Dictionary<string, WeakReference> objects)
        {
            // Without layout rounding ActualSize is exactly 50 at any display scale.
            var source = new Border { Width = 50, Height = 50, UseLayoutRounding = false, Tag = new object() };
            objects["Source"] = new WeakReference(source);

            // A second check, in case the weak reference to the element is cleared while the native element is still alive.
            objects["SourceTag"] = new WeakReference(source.Tag);

            panel.Children.Add(source);
            target.StartAnimation(CreateOpacityAnimation(source));
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static ExpressionAnimation CreateOpacityAnimation(UIElement source)
        {
            var animation = CompositionTarget.GetCompositorForCurrentThread().CreateExpressionAnimation("source.ActualSize.X / 100");
            animation.SetExpressionReferenceParameter("source", source);
            animation.Target = "Opacity";
            return animation;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that re-entering a cached Page whose ControlTemplate uses compiled StateTriggers does not leak prior deferred triggers while preserving binding and AdaptiveTrigger visual state evaluation.")]
        public void VerifyCachedPageStateTriggersDoNotLeakOnReenter()
        {
            MUXControlsTestApp.TrackingStateTrigger.ResetTracking();
            var staleTriggers = new Dictionary<string, WeakReference>();
            var cleanupObjects = new Dictionary<string, WeakReference>();

            try
            {
                RunCachedPageStateTriggerNavigationRounds(staleTriggers, cleanupObjects);

                WaitAndGCWithRetries(cleanupObjects);
                RunOnUIThread.Execute(() => CheckLeaks(cleanupObjects));
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
                MUXControlsTestApp.TrackingStateTrigger.ResetTracking();
            }
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void RunCachedPageStateTriggerNavigationRounds(
            Dictionary<string, WeakReference> staleTriggers,
            Dictionary<string, WeakReference> cleanupObjects)
        {
            Window window = null;
            Frame frame = null;
            MUXControlsTestApp.CachedStateTriggerLeakTestPage cachedPage = null;
            double scale = 1.0;

            try
            {
                var frameLoaded = new ManualResetEvent(false);
                RunOnUIThread.Execute(() =>
                {
                    frame = new Frame() { ContentTransitions = new Microsoft.UI.Xaml.Media.Animation.TransitionCollection() };
                    RoutedEventHandler onFrameLoaded = null;
                    onFrameLoaded = (_, _) =>
                    {
                        frame.Loaded -= onFrameLoaded;
                        frameLoaded.Set();
                    };
                    frame.Loaded += onFrameLoaded;
                    window = new Window() { Content = frame };
                    window.AppWindow.Resize(new global::Windows.Graphics.SizeInt32(900, 600));
                    window.Activate();
                });
                Verify.IsTrue(frameLoaded.WaitOne(TimeSpan.FromSeconds(5)), "Expected dedicated test Window Frame to load.");

                // Ensure the window starts above the 640 DIP AdaptiveTrigger threshold regardless of display DPI.
                ResizeWindowAndWait(window, frame, targetDipWidth: 800, expectAtLeast: true, thresholdDip: 640, ref scale);

                const int totalRounds = 6;
                int priorTriggerCount = 0;

                for (int round = 0; round < totalRounds; round++)
                {
                    bool expectedSpecial = (round % 2) == 0;

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.IsTrue(frame.Navigate(
                            typeof(MUXControlsTestApp.CachedStateTriggerLeakTestPage),
                            null,
                            new Microsoft.UI.Xaml.Media.Animation.SuppressNavigationTransitionInfo()));
                        var page = frame.Content as MUXControlsTestApp.CachedStateTriggerLeakTestPage;
                        Verify.IsNotNull(page, "Expected CachedStateTriggerLeakTestPage.");
                        if (cachedPage == null)
                        {
                            cachedPage = page;
                        }
                        else
                        {
                            Verify.AreSame(cachedPage, page, "Expected NavigationCacheMode=Required to reuse the cached Page.");
                        }

                        page.RowControl.IsSpecial = expectedSpecial;
                        frame.UpdateLayout();

                        string expectedStateText = expectedSpecial ? "Special" : "Regular";
                        Verify.AreEqual(expectedStateText, cachedPage.RowControl.SpecialIndicatorText,
                            string.Format("Round {0}: TrackingStateTrigger binding visual state mismatch.", round));
                        Verify.AreEqual(expectedStateText, cachedPage.RowControl.BuiltInIndicatorText,
                            string.Format("Round {0}: built-in StateTrigger binding visual state mismatch.", round));
                        Verify.AreEqual("Wide", cachedPage.RowControl.AdaptiveIndicatorText,
                            string.Format("Round {0}: AdaptiveTrigger visual state should be Wide above 640 DIP.", round));
                    });

                    var snapshot = MUXControlsTestApp.TrackingStateTrigger.SnapshotCreated();
                    Verify.IsGreaterThan(snapshot.Length, priorTriggerCount,
                        string.Format("Round {0}: expected a newly materialized TrackingStateTrigger instance.", round));

                    if (round < totalRounds - 1)
                    {
                        for (int idx = priorTriggerCount; idx < snapshot.Length; idx++)
                        {
                            staleTriggers[string.Format("Round{0}_Trigger{1}", round, idx)] = snapshot[idx];
                        }
                    }
                    else
                    {
                        for (int idx = priorTriggerCount; idx < snapshot.Length; idx++)
                        {
                            cleanupObjects[string.Format("FinalRound_Trigger{0}", idx)] = snapshot[idx];
                        }
                    }

                    priorTriggerCount = snapshot.Length;

                    if (round < totalRounds - 1)
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            Verify.IsTrue(frame.Navigate(
                                typeof(Page),
                                null,
                                new Microsoft.UI.Xaml.Media.Animation.SuppressNavigationTransitionInfo()));
                            frame.UpdateLayout();
                        });
                    }
                }

                // After cached re-entry, cross the nonzero 640 DIP threshold down and back up to verify
                // AdaptiveTrigger both deactivates and reactivates on the reused Page.
                ResizeWindowAndWait(window, frame, targetDipWidth: 500, expectAtLeast: false, thresholdDip: 640, ref scale);
                RunOnUIThread.Execute(() =>
                {
                    frame.UpdateLayout();
                    Verify.AreEqual("Narrow", cachedPage.RowControl.AdaptiveIndicatorText,
                        "AdaptiveTrigger should deactivate when resizing below 640 DIP after cached re-entry.");
                });

                ResizeWindowAndWait(window, frame, targetDipWidth: 800, expectAtLeast: true, thresholdDip: 640, ref scale);
                RunOnUIThread.Execute(() =>
                {
                    frame.UpdateLayout();
                    Verify.AreEqual("Wide", cachedPage.RowControl.AdaptiveIndicatorText,
                        "AdaptiveTrigger should reactivate when resizing back above 640 DIP after cached re-entry.");
                });

                // While the cached Page is still live on the final visit, all deferred triggers from
                // earlier visits must already be unreferenced and collectable.
                WaitAndGCWithRetries(staleTriggers);
                RunOnUIThread.Execute(() => CheckLeaks(staleTriggers));
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (cachedPage != null)
                    {
                        cleanupObjects["CachedPage"] = new WeakReference(cachedPage);
                        cachedPage.NavigationCacheMode = Microsoft.UI.Xaml.Navigation.NavigationCacheMode.Disabled;
                    }
                    if (frame != null)
                    {
                        frame.CacheSize = 0;
                        frame.BackStack.Clear();
                        frame.Content = null;
                    }
                    if (window != null)
                    {
                        window.Content = null;
                        window.Close();
                    }
                    cachedPage = null;
                    frame = null;
                    window = null;
                });
            }
        }

        private static void ResizeWindowAndWait(
            Window window,
            Frame frame,
            int targetDipWidth,
            bool expectAtLeast,
            double thresholdDip,
            ref double scale)
        {
            var resized = new ManualResetEvent(false);
            SizeChangedEventHandler onSizeChanged = null;
            double currentScale = scale;

            RunOnUIThread.Execute(() =>
            {
                currentScale = frame.XamlRoot != null ? frame.XamlRoot.RasterizationScale : 1.0;
                double currentWidth = frame.XamlRoot != null ? frame.XamlRoot.Size.Width : frame.ActualWidth;
                if (expectAtLeast ? currentWidth >= thresholdDip : currentWidth < thresholdDip)
                {
                    resized.Set();
                    return;
                }

                onSizeChanged = (_, _) =>
                {
                    double w = frame.XamlRoot != null ? frame.XamlRoot.Size.Width : frame.ActualWidth;
                    if (expectAtLeast ? w >= thresholdDip : w < thresholdDip)
                    {
                        resized.Set();
                    }
                };
                frame.SizeChanged += onSizeChanged;

                int physicalWidth = (int)Math.Ceiling(targetDipWidth * currentScale);
                int physicalHeight = (int)Math.Ceiling(600 * currentScale);
                window.AppWindow.Resize(new global::Windows.Graphics.SizeInt32(physicalWidth, physicalHeight));
            });
            scale = currentScale;

            try
            {
                Verify.IsTrue(resized.WaitOne(TimeSpan.FromSeconds(5)),
                    string.Format("Timed out resizing test window across {0} DIP threshold (target={1} DIP).", thresholdDip, targetDipWidth));
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (onSizeChanged != null)
                    {
                        frame.SizeChanged -= onSizeChanged;
                    }
                });
            }
        }

        [TestMethod]
        public void VerifyTreeViewHasNoLeak()
        {
            var objects = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                var tree = new TreeView();
                objects["Tree"] = new WeakReference(tree);

                for (int i = 1; i <= 3; i++)
                {
                    var parentName = "Node " + i;
                    var parentNode = new TreeViewNode() { Content = parentName };
                    objects[parentName] = new WeakReference(parentNode);

                    var childName = "Node " + i + ".1";
                    var childNode = new TreeViewNode() { Content = childName };
                    objects[childName] = new WeakReference(childNode);

                    parentNode.Children.Add(childNode);
                    tree.RootNodes.Add(parentNode);
                }

                Content = tree;
                Content.UpdateLayout();
                objects["TreeViewList"] = new WeakReference(FindVisualChildByName(tree, "ListControl"));
                tree = null;
                Content = null;
            });

            WaitAndGC();
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        [TestMethod]
        public void VerifyListViewIsLeakFree()
        {
            var objects = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                var listView = new ListView();
                objects["ListView"] = new WeakReference(listView);

                listView.ItemsSource = Enumerable.Range(0, 1000);

                Content = listView;
                Content.UpdateLayout();
                listView = null;
                Content = null;
            });

            WaitAndGC();
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // This is still leaking. Bug 41475047 (likely)
        public void VerifyListViewWithContainerAsRootOfTemplateIsLeakFree()
        {
            var objects = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            { 
                var listView = new ListView();
                objects["ListView"] = new WeakReference(listView);

                listView.ItemsSource = Enumerable.Range(0, 1000);
                listView.ItemTemplate = (DataTemplate)XamlReader.Load(
                       @"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>
                           <ListViewItem>
                            <TextBlock Text='{Binding}'/>
                           </ListViewItem>
                        </DataTemplate>");

                Content = listView;
                Content.UpdateLayout();
                listView = null;
                Content = null;
            });

            WaitAndGC();
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        [TestMethod]
        [TestProperty("Ignore", "True")] // This is still leaking.Bug 39415078
        public void VerifyTreeViewIsLeakFree()
        {
            var objects = new Dictionary<string, WeakReference>();

            RunOnUIThread.Execute(() =>
            {
                var treeView = new TreeView();
                objects["TreeView"] = new WeakReference(treeView);

                treeView.ItemsSource = Enumerable.Range(0, 1000);

                Content = treeView;
                Content.UpdateLayout();
                treeView = null;
                Content = null;
            });

            WaitAndGC();
            RunOnUIThread.Execute(() => CheckLeaks(objects));
        }

        private void WaitAndGC()
        {
            IdleSynchronizer.Wait();
            GC.Collect();
            GC.WaitForPendingFinalizers();
            GC.Collect();

            // The finalizers queue the release of the native objects to the UI thread. Until it has processed them, those objects
            // are alive, and WeakReference.Target creates a new wrapper for them.
            IdleSynchronizer.Wait();
        }

        public static DependencyObject FindVisualChildByName(FrameworkElement parent, string name)
        {
            if (parent.Name == name)
            {
                return parent;
            }

            int childrenCount = VisualTreeHelper.GetChildrenCount(parent);

            for (int i = 0; i < childrenCount; i++)
            {
                FrameworkElement childAsFE = VisualTreeHelper.GetChild(parent, i) as FrameworkElement;

                if (childAsFE != null)
                {
                    DependencyObject result = FindVisualChildByName(childAsFE, name);

                    if (result != null)
                    {
                        return result;
                    }
                }
            }

            return null;
        }
    }
}
