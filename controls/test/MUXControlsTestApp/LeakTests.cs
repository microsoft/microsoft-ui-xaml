// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;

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
    public class LeakTests : ApiTestBase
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

        private sealed class MeasuringPage : Page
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
            var reusedObjects = new Dictionary<string, WeakReference>();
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

            WaitAndGCWithRetries(reusedObjects);
            RunOnUIThread.Execute(() => CheckLeaks(reusedObjects));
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

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateActivateAndCloseWindowWithContent(
            Func<UIElement> createContent,
            Dictionary<string, WeakReference> objects)
        {
            Window window = null;
            UIElement content = null;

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

                window.Close();
                window = null;
                content = null;
            });

            IdleSynchronizer.Wait();
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        private void CreateActivateAndCloseWindowWithExistingContent(
            MeasuringPage content,
            string prefix,
            Dictionary<string, WeakReference> objects,
            bool verifyLayoutBoundsResubscribed)
        {
            Window window = null;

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

                RunOnUIThread.Execute(() =>
                {
                    var xamlRoot = content.XamlRoot;
                    Verify.IsNotNull(xamlRoot, "Expected XamlRoot on reused Page in second Window.");
                    xamlRoot.Changed += (s, e) => xamlRootChangedCount++;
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

                window.Close();
                window = null;
            });

            IdleSynchronizer.Wait();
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
