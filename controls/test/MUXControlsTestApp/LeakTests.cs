// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

using Common;
using Microsoft.UI.Xaml;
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

                if (objects.Values.All(r => !r.IsAlive))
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

    // Isolated, not ApiTestBase: after XAML shuts down on a second thread the shared Setup/Cleanup would hang.
    [TestClass]
    public class ReleaseAfterThreadExitTests
    {
        // Holds the controls past their thread's shutdown, like an app view model would.
        private static object[] s_keepAlive;

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [TestProperty("Description", "Verifies controls are destroyed, not leaked, when the finalizer releases them after their UI thread shut down its DispatcherQueue and exited.")]
        public void VerifyControlsReleasedAfterTheirThreadExitedAreDestroyed()
        {
            var tracked = new TrackedObjects();
            var queue = RunOnUIThreadThatExits(dispatcherQueue =>
            {
                CreateControls(tracked);

                // Let the work XAML posted while starting on this thread run before the queue shuts down.
                dispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () => dispatcherQueue.EnqueueEventLoopExit());
            });

            ReleaseAndVerifyDestroyed(queue, tracked, () => s_keepAlive = null);
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [TestProperty("Description", "Verifies loaded controls whose destructors unhook from core XAML (routed event handlers, property callbacks, timers, backdrops) are destroyed without crashing when the finalizer releases them after their UI thread exited.")]
        public void VerifyLoadedControlsReleasedAfterTheirThreadExitedAreDestroyed()
        {
            var tracked = new TrackedObjects();
            bool shown = false;
            var queue = RunOnUIThreadThatExits(dispatcherQueue => ShowControls(dispatcherQueue, tracked, () => shown = true));

            Verify.IsTrue(shown, "Precondition: the controls should load and the flyout should open.");
            ReleaseAndVerifyDestroyed(queue, tracked, () => s_keepAlive = null);
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [TestProperty("Description", "Verifies a control released off-thread is kept alive, not destroyed, while its UI thread has shut down its DispatcherQueue but is still running.")]
        public void VerifyControlReleasedWhileItsThreadStillRunsIsKept()
        {
            var tracked = new TrackedObjects();
            var queueShutDown = new ManualResetEventSlim();
            var mayExit = new ManualResetEventSlim();
            Microsoft.UI.Dispatching.DispatcherQueue queue = null;
            Exception failure = null;

            var thread = new global::System.Threading.Thread(() =>
            {
                try
                {
                    var controller = Microsoft.UI.Dispatching.DispatcherQueueController.CreateOnCurrentThread();
                    var xaml = Microsoft.UI.Xaml.Hosting.WindowsXamlManager.InitializeForCurrentThread();
                    queue = controller.DispatcherQueue;
                    CreateInfoBar(tracked);
                    queue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () => queue.EnqueueEventLoopExit());
                    queue.RunEventLoop();

                    controller.ShutdownQueue();
                    xaml.Dispose();
                }
                catch (Exception ex)
                {
                    failure = ex;
                }
                finally
                {
                    queueShutDown.Set();
                }

                // The thread keeps running, with its queue shut down, until the test has checked the control.
                mayExit.Wait(TimeSpan.FromSeconds(60));
            });
            thread.SetApartmentState(global::System.Threading.ApartmentState.STA);
            thread.Start();

            try
            {
                Verify.IsTrue(queueShutDown.Wait(TimeSpan.FromSeconds(60)), "The secondary UI thread should shut down its queue.");
                Verify.IsNull(failure, $"Secondary UI thread failed: {failure}");
                Verify.IsFalse(queue.TryEnqueue(() => { }), "Precondition: the control's DispatcherQueue must reject work once it has shut down.");

                // The finalizer releases the control while its thread is still running. Destroying it there could race
                // with that thread, so it must be kept.
                s_keepAlive = null;
                GC.Collect();
                GC.WaitForPendingFinalizers();
                GC.Collect();

                Verify.IsFalse(tracked.ManagedWeakReferences[0].IsAlive, "Precondition: the InfoBar RCW should be collected.");
                Verify.IsTrue(IsAlive(tracked.NativeWeakReferences[0]), "The InfoBar must not be destroyed while its UI thread is still running.");
            }
            finally
            {
                mayExit.Set();
                thread.Join(TimeSpan.FromSeconds(60));
                foreach (IntPtr weakReference in tracked.NativeWeakReferences)
                {
                    if (weakReference != IntPtr.Zero)
                    {
                        Marshal.Release(weakReference);
                    }
                }
            }
        }

        [TestMethod]
        [TestProperty("IsolationLevel", "Method")]
        [TestProperty("Description", "Verifies loaded controls whose destructors unhook from the core XAML parts of their template are destroyed without crashing when another XAML thread drops their last reference after their own UI thread exited.")]
        public void VerifyLoadedControlsReleasedOnAnotherXamlThreadAreDestroyed()
        {
            var tracked = new TrackedObjects();
            bool shown = false;
            var queue = RunOnUIThreadThatExits(dispatcherQueue => ShowControlsHeldNatively(dispatcherQueue, tracked, () => shown = true));
            Verify.IsTrue(shown, "Precondition: the controls should load.");

            try
            {
                Verify.IsFalse(queue.TryEnqueue(() => { }), "Precondition: the controls' DispatcherQueue must reject work once it has shut down.");

                // Collect the RCWs, so the test's native references are the last ones. Unlike a release by the
                // finalizer, the template parts the destructors unhook from are then still alive.
                for (int round = 0; round < 3; round++)
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();
                }

                for (int i = 0; i < tracked.Names.Count; i++)
                {
                    Verify.IsFalse(tracked.ManagedWeakReferences[i].IsAlive, $"Precondition: the {tracked.Names[i]} RCW should be collected.");
                    Verify.IsTrue(IsAlive(tracked.NativeWeakReferences[i]), $"Precondition: the {tracked.Names[i]} should still be held by the test's native reference.");
                }

                // A second XAML thread, like another window's, drops the last references.
                Exception failure = null;
                var thread = new global::System.Threading.Thread(() =>
                {
                    try
                    {
                        var controller = Microsoft.UI.Dispatching.DispatcherQueueController.CreateOnCurrentThread();
                        var xaml = Microsoft.UI.Xaml.Hosting.WindowsXamlManager.InitializeForCurrentThread();
                        var nativeReferences = s_nativeKeepAlive;
                        s_nativeKeepAlive = null;
                        foreach (IntPtr nativeReference in nativeReferences)
                        {
                            Marshal.Release(nativeReference);
                        }

                        controller.ShutdownQueue();
                        xaml.Dispose();
                    }
                    catch (Exception ex)
                    {
                        failure = ex;
                    }
                });
                thread.SetApartmentState(global::System.Threading.ApartmentState.STA);
                thread.Start();
                Verify.IsTrue(thread.Join(TimeSpan.FromSeconds(60)), "The second XAML thread should release the controls and shut down.");
                Verify.IsNull(failure, $"Second XAML thread failed: {failure}");

                for (int i = 0; i < tracked.Names.Count; i++)
                {
                    Verify.IsFalse(IsAlive(tracked.NativeWeakReferences[i]), $"{tracked.Names[i]} should be destroyed once its last reference is released.");
                }
            }
            finally
            {
                foreach (IntPtr weakReference in tracked.NativeWeakReferences)
                {
                    if (weakReference != IntPtr.Zero)
                    {
                        Marshal.Release(weakReference);
                    }
                }
            }
        }

        // Native references to controls, like a C++ app holds, so a test decides which thread drops the last one.
        private static IntPtr[] s_nativeKeepAlive;

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void ShowControlsHeldNatively(Microsoft.UI.Dispatching.DispatcherQueue dispatcherQueue, TrackedObjects tracked, Action onShown)
        {
            var refreshContent = new ScrollViewer { Content = new Border { Width = 200, Height = 2000 }, Height = 100 };
            var parallaxSource = new ScrollViewer { Content = new Border { Width = 200, Height = 2000 }, Height = 100 };

            // Their destructors, or those of the helpers they own, unhook from parts of their template or content.
            var controls = new (string Name, FrameworkElement Control)[]
            {
                // Removes handlers from its scroll bars.
                ("ScrollView", new ScrollView { Content = new Border { Width = 2000, Height = 2000 }, Height = 100 }),
                // Its adapter removes a handler from the ScrollViewer it contains.
                ("RefreshContainer", new RefreshContainer { Content = refreshContent, Height = 100 }),
                // It and its scroll input helper unregister property callbacks on its child and its source.
                ("ParallaxView", new ParallaxView { Source = parallaxSource, Child = new Border { Width = 200, Height = 400 }, VerticalShift = 100, Height = 100 }),
            };

            var panel = new StackPanel();
            foreach (var (_, control) in controls)
            {
                panel.Children.Add(control);
            }
            panel.Children.Add(parallaxSource);

            var window = new Window { Content = panel };
            s_nativeKeepAlive = controls.Select(c => GetNativeReference(c.Control)).ToArray();
            foreach (var (name, control) in controls)
            {
                tracked.Add(name, control);
            }

            window.Closed += (sender, args) => dispatcherQueue.EnqueueEventLoopExit();
            panel.Loaded += (sender, args) =>
            {
                dispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () =>
                {
                    onShown();
                    window.Close();
                });
            };
            window.Activate();
        }

        private static IntPtr GetNativeReference(object control)
        {
            Guid iidInspectable = new Guid("AF86E2E0-B12D-4C6A-9C5A-D7AA65101E90");
            int hr = Marshal.QueryInterface(((WinRT.IWinRTObject)control).NativeObject.ThisPtr, ref iidInspectable, out IntPtr nativeReference);
            Verify.AreEqual(0, hr, "QI IInspectable");
            return nativeReference;
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void CreateInfoBar(TrackedObjects tracked)
        {
            var infoBar = new InfoBar { Title = "Info" };
            s_keepAlive = new object[] { infoBar };
            tracked.Add("InfoBar", infoBar);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void CreateControls(TrackedObjects tracked)
        {
            // The flyout's destructor calls into its command vectors, which belong to the same thread.
            var commandBarFlyout = new CommandBarFlyout();
            commandBarFlyout.PrimaryCommands.Add(new AppBarButton { Label = "Copy" });
            // An app handler: the InfoBar keeps it in a tracker handle, which its destructor releases.
            int closedCount = 0;
            var infoBar = new InfoBar { Title = "Info" };
            infoBar.Closed += (sender, args) => closedCount++;
            s_keepAlive = new object[] { commandBarFlyout, infoBar };

            tracked.Add("CommandBarFlyout", commandBarFlyout);
            tracked.Add("InfoBar", infoBar);
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private static void ShowControls(Microsoft.UI.Dispatching.DispatcherQueue dispatcherQueue, TrackedObjects tracked, Action onShown)
        {
            var flyoutTarget = new Button { Content = "Flyout target" };
            var commandBarFlyout = new CommandBarFlyout();
            commandBarFlyout.PrimaryCommands.Add(new AppBarButton { Label = "Copy" });
            var selectorBar = new SelectorBar();
            selectorBar.Items.Add(new SelectorBarItem { Text = "One" });
            selectorBar.Items.Add(new SelectorBarItem { Text = "Two" });

            // Their destructors, or those of the parts their templates create, unhook from core XAML.
            var controls = new (string Name, FrameworkElement Control)[]
            {
                ("ScrollView", new ScrollView { Content = new Border { Width = 2000, Height = 2000 }, Height = 100 }),
                ("ItemsView", new ItemsView { ItemsSource = Enumerable.Range(0, 20).Select(i => $"Item {i}").ToList(), Layout = new LinedFlowLayout(), Height = 150 }),
                ("BreadcrumbBar", new BreadcrumbBar { ItemsSource = new[] { "Home", "Documents", "Folder" } }),
                ("SwipeControl", new SwipeControl { Content = new TextBlock { Text = "Swipe" } }),
                ("RadioButtons", new RadioButtons { ItemsSource = new[] { "One", "Two", "Three" } }),
                ("TitleBar", new TitleBar { Title = "Title" }),
                ("NavigationView", new NavigationView { MenuItemsSource = new[] { "One", "Two" } }),
                ("TabView", new TabView { TabItemsSource = new[] { "Tab 1", "Tab 2" } }),
                ("NumberBox", new NumberBox()),
                ("RatingControl", new RatingControl()),
                ("PipsPager", new PipsPager { NumberOfPages = 5 }),
                ("SplitButton", new SplitButton { Content = "Split" }),
                ("SelectorBar", selectorBar),
                ("Expander", new Expander { Header = "Header", Content = "Content", IsExpanded = true }),
                ("InfoBar", new InfoBar { Title = "Info", IsOpen = true }),
            };

            var panel = new StackPanel();
            panel.Children.Add(flyoutTarget);
            foreach (var (_, control) in controls)
            {
                panel.Children.Add(control);
            }

            var window = new Window { Content = new ScrollViewer { Content = panel } };
            s_keepAlive = controls.Select(c => (object)c.Control).Append(commandBarFlyout).ToArray();
            foreach (var (name, control) in controls)
            {
                tracked.Add(name, control);
            }
            tracked.Add("CommandBarFlyout", commandBarFlyout);

            window.Closed += (sender, args) => dispatcherQueue.EnqueueEventLoopExit();
            panel.Loaded += (sender, args) =>
            {
                // The flyout creates its command bar, and registers it with the system backdrop, when it opens.
                commandBarFlyout.ShowAt(flyoutTarget);
                dispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () =>
                {
                    onShown();
                    window.Close();
                });
            };
            window.Activate();
        }

        // Native and managed weak references to the objects a test checks.
        internal sealed class TrackedObjects
        {
            public List<string> Names { get; } = new List<string>();
            public List<IntPtr> NativeWeakReferences { get; } = new List<IntPtr>();
            public List<WeakReference> ManagedWeakReferences { get; } = new List<WeakReference>();

            public void Add(string name, object value)
            {
                Names.Add(name);
                NativeWeakReferences.Add(GetNativeWeakReference(value));
                ManagedWeakReferences.Add(new WeakReference(value));
            }
        }

        // Runs 'start' on a new UI thread with its own DispatcherQueue and XAML, runs the event loop until 'start' or
        // the code it sets up exits it, then shuts the queue and XAML down so the thread exits. Returns that thread's
        // DispatcherQueue.
        internal static Microsoft.UI.Dispatching.DispatcherQueue RunOnUIThreadThatExits(Action<Microsoft.UI.Dispatching.DispatcherQueue> start)
        {
            Microsoft.UI.Dispatching.DispatcherQueue queue = null;
            Exception failure = null;

            var thread = new global::System.Threading.Thread(() =>
            {
                try
                {
                    var controller = Microsoft.UI.Dispatching.DispatcherQueueController.CreateOnCurrentThread();
                    var xaml = Microsoft.UI.Xaml.Hosting.WindowsXamlManager.InitializeForCurrentThread();
                    queue = controller.DispatcherQueue;

                    start(controller.DispatcherQueue);
                    controller.DispatcherQueue.RunEventLoop();

                    controller.ShutdownQueue();
                    xaml.Dispose();
                }
                catch (Exception ex)
                {
                    failure = ex;
                }
            });
            thread.SetApartmentState(global::System.Threading.ApartmentState.STA);
            thread.Start();

            Verify.IsTrue(thread.Join(TimeSpan.FromSeconds(60)), "The secondary UI thread should finish shutting down XAML.");
            Verify.IsNull(failure, $"Secondary UI thread failed: {failure}");
            return queue;
        }

        // Drops the test's last references with 'release', lets the finalizer thread release the objects, and checks
        // that each one is destroyed.
        internal static void ReleaseAndVerifyDestroyed(Microsoft.UI.Dispatching.DispatcherQueue queue, TrackedObjects tracked, Action release)
        {
            try
            {
                Verify.IsFalse(queue.TryEnqueue(() => { }), "Precondition: the objects' DispatcherQueue must reject work once it has shut down.");

                // The finalizer thread releases the last references, after the objects' thread has exited. An object
                // can be released by another one's finalizer (an open flyout by its presenter's, for example), so run
                // a few rounds until nothing tracked is left.
                release();
                for (int round = 1; round <= 5; round++)
                {
                    GC.Collect();
                    GC.WaitForPendingFinalizers();
                    GC.Collect();

                    var alive = Enumerable.Range(0, tracked.Names.Count).Where(i => IsAlive(tracked.NativeWeakReferences[i])).Select(i => tracked.Names[i]).ToList();
                    Log.Comment($"After collection round {round}, still alive: [{string.Join(", ", alive)}]");
                    if (alive.Count == 0)
                    {
                        break;
                    }
                }

                for (int i = 0; i < tracked.Names.Count; i++)
                {
                    Verify.IsFalse(tracked.ManagedWeakReferences[i].IsAlive, $"Precondition: the {tracked.Names[i]} RCW should be collected.");
                    Verify.IsFalse(IsAlive(tracked.NativeWeakReferences[i]), $"{tracked.Names[i]} should be destroyed once its last reference is released.");
                }
            }
            finally
            {
                foreach (IntPtr weakReference in tracked.NativeWeakReferences)
                {
                    if (weakReference != IntPtr.Zero)
                    {
                        Marshal.Release(weakReference);
                    }
                }
            }
        }

        // A native weak reference does not keep the object alive, and stops resolving once the object is destroyed.
        private static unsafe IntPtr GetNativeWeakReference(object control)
        {
            Guid iidWeakReferenceSource = new Guid("00000038-0000-0000-C000-000000000046");
            int hr = Marshal.QueryInterface(((WinRT.IWinRTObject)control).NativeObject.ThisPtr, ref iidWeakReferenceSource, out IntPtr weakReferenceSource);
            Verify.AreEqual(0, hr, "QI IWeakReferenceSource");

            try
            {
                // IWeakReferenceSource::GetWeakReference is vtable slot 3.
                IntPtr weakReference = IntPtr.Zero;
                void** weakSourceVtbl = *(void***)weakReferenceSource;
                hr = ((delegate* unmanaged[Stdcall]<IntPtr, IntPtr*, int>)weakSourceVtbl[3])(weakReferenceSource, &weakReference);
                Verify.AreEqual(0, hr, "IWeakReferenceSource::GetWeakReference");
                return weakReference;
            }
            finally
            {
                Marshal.Release(weakReferenceSource);
            }
        }

        private static unsafe bool IsAlive(IntPtr weakReference)
        {
            // IWeakReference::Resolve is vtable slot 3.
            Guid iidInspectable = new Guid("AF86E2E0-B12D-4C6A-9C5A-D7AA65101E90");
            IntPtr target = IntPtr.Zero;
            void** weakRefVtbl = *(void***)weakReference;
            ((delegate* unmanaged[Stdcall]<IntPtr, Guid*, IntPtr*, int>)weakRefVtbl[3])(weakReference, &iidInspectable, &target);
            if (target == IntPtr.Zero)
            {
                return false;
            }

            Marshal.Release(target);
            return true;
        }
    }
}
