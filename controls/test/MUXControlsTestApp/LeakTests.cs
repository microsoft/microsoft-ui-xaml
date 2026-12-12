// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Threading;

using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

using Common;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Media;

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
