// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.RepeaterApiTestGuard;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    // A VirtualizingLayout initialized with a NonVirtualizingLayoutContext receives a VirtualizingLayoutContext that adapts
    // the NonVirtualizingLayoutContext (LayoutContextAdapter). A NonVirtualizingLayout initialized with a
    // VirtualizingLayoutContext, such as the one of an ItemsRepeater, receives the opposite adapter
    // (VirtualLayoutContextAdapter). These tests cover the lifetime of both adapters.
    [TestClass]
    public partial class LayoutContextAdapterTests : ApiTestBase
    {
        // Scenario: initialize two custom VirtualizingLayouts with the same app-defined NonVirtualizingLayoutContext (each
        //           layout keeps the VirtualizingLayoutContext it receives), then drop the app context and let it be collected.
        // Expected: both layouts receive the same adapter, which has the non-virtualizing geometry (infinite realization and
        //           visible rects at the origin, no recommended anchor, LayoutOrigin fixed at (0,0)). After the app context
        //           is collected, the adapter kept by the layout reports no items (ItemCount 0), no item or element for any
        //           index and no LayoutState (also after a write) instead of failing, and keeps its geometry.
        //           Nothing that forwards to the app context is called while it lives: it has no children of its own and the
        //           NonVirtualizingLayoutContext ignores app overrides of its properties (PC-CONTEXT-PROPERTY-OVERRIDES).
        // A failure means: a virtualizing layout that outlives the non-virtualizing context it was initialized with could
        //                  crash or hand out stale items when it is used again.
        [TestMethod]
        [TestProperty("Description", "Verifies the VirtualizingLayoutContext adapter of an app-defined NonVirtualizingLayoutContext reports no items/elements/state once that context has been collected, and keeps its non-virtualizing geometry.")]
        public void VerifyAdaptedContextOfAppNonVirtualizingContextReportsNothingAfterCollection()
        {
            ContextCapturingVirtualizingLayout layout = null;
            ContextCapturingVirtualizingLayout secondLayout = null;
            WeakReference appContextRef = null;

            RunGuarded("Initialize", () =>
            {
                layout = new ContextCapturingVirtualizingLayout();
                secondLayout = new ContextCapturingVirtualizingLayout();
                appContextRef = InitializeWithAppNonVirtualizingContext(layout, secondLayout);

                var adapter = layout.InitializedContext;
                Verify.IsNotNull(adapter, "The layout received a virtualizing context.");
                Verify.AreEqual(1, layout.InitializeCount, "The layout was initialized once.");
                Verify.AreEqual(1, secondLayout.InitializeCount, "The second layout was initialized once.");
                Verify.AreSame(adapter, secondLayout.InitializedContext, "Both layouts received the app context's one virtualizing adapter.");
                VerifyNonVirtualizingGeometry(adapter, "While the app context lives");
            });

            CollectWhile(() => appContextRef.IsAlive);

            // Only call into the adapter's forwarding members once the app context is proven gone.
            Verify.IsFalse(appContextRef.IsAlive, "The app-defined NonVirtualizingLayoutContext was collected.");
            if (appContextRef.IsAlive)
            {
                return;
            }

            RunGuarded("After collection", () =>
            {
                var adapter = layout.InitializedContext;
                Verify.AreEqual(0, adapter.ItemCount, "No items without the NonVirtualizingLayoutContext.");
                Verify.IsNull(adapter.GetItemAt(0), "GetItemAt(0) returns null.");
                Verify.IsNull(adapter.GetItemAt(2), "GetItemAt(2) returns null.");
                Verify.IsNull(adapter.GetOrCreateElementAt(0), "GetOrCreateElementAt(0) returns null.");
                Verify.IsNull(adapter.GetOrCreateElementAt(1, ElementRealizationOptions.ForceCreate), "GetOrCreateElementAt(1, ForceCreate) returns null.");
                Verify.IsNull(adapter.GetOrCreateElementAt(3, ElementRealizationOptions.SuppressAutoRecycle), "GetOrCreateElementAt(3, SuppressAutoRecycle) returns null.");
                Verify.IsNull(adapter.LayoutState, "No LayoutState without the NonVirtualizingLayoutContext.");

                // Writing the state is ignored and does not fail either.
                adapter.LayoutState = new object();
                Verify.IsNull(adapter.LayoutState, "LayoutState stays null after a write.");
                Verify.AreEqual(0, adapter.ItemCount, "Still no items after the state write.");

                // The parts that do not depend on the adapted context keep their non-virtualizing values.
                VerifyNonVirtualizingGeometry(adapter, "After the app context was collected");
                Verify.AreSame(adapter, secondLayout.InitializedContext, "The second layout still holds the same adapter.");
            });
        }

        // Scenario: show ItemsRepeaters with a NonVirtualizingLayout that reads NonVirtualizingLayoutContext.Children, then
        //           remove them. The layout itself stays alive, but keeps neither the contexts nor their children.
        // Expected: the native contexts are destroyed together with their ItemsRepeaters.
        // A failure means: every ItemsRepeater with a NonVirtualizingLayout leaks its layout contexts and their children
        //                  collection.
        [TestMethod]
        [TestProperty("Description", "Verifies the native layout context given to a NonVirtualizingLayout is destroyed with its ItemsRepeater after the layout has read Children.")]
        public void VerifyNonVirtualizingContextIsDestroyedWithRepeater()
        {
            const int repeaterCount = 3;
            ChildrenReadingNonVirtualizingLayout layout = null;
            var repeaterRefs = new List<NativeWeakReference>();
            var contextRefs = new List<NativeWeakReference>();

            try
            {
                RunGuarded("Layout", () =>
                {
                    layout = new ChildrenReadingNonVirtualizingLayout();
                    layout.Initialized = context => contextRefs.Add(new NativeWeakReference(context));
                    ShowRepeaters(layout, repeaterCount, repeaterRefs);

                    Verify.AreEqual(repeaterCount, contextRefs.Count, "Each ItemsRepeater has its own context.");
                    Verify.IsTrue(contextRefs.All(contextRef => contextRef.IsAlive), "The contexts live while their ItemsRepeaters do.");
                });

                RemoveContentAndCollect(repeaterRefs.Concat(contextRefs));

                RunGuarded("After collection", () =>
                {
                    Verify.AreEqual(0, repeaterRefs.Count(repeaterRef => repeaterRef.IsAlive), "Native ItemsRepeaters still alive.");
                    Verify.AreEqual(0, contextRefs.Count(contextRef => contextRef.IsAlive), "Native layout contexts still alive.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => repeaterRefs.Concat(contextRefs).ToList().ForEach(reference => reference.Dispose()));
            }
            GC.KeepAlive(layout);
        }

        // Scenario: a NonVirtualizingLayout keeps its context, the context's Children and an iterator that is in the middle of
        //           the children, and uses them after the ItemsRepeater is gone. Do it again while also keeping the
        //           VirtualizingLayoutContext that the children come from, which an earlier VirtualizingLayout has received.
        // Expected: they report no children, and calls that need a child fail with an out of bounds error.
        // A failure means: a layout that outlives its ItemsRepeater, for example because the app shares it, could crash.
        [TestMethod]
        [TestProperty("Description", "Verifies NonVirtualizingLayoutContext.Children and its iterators kept by a layout are empty once their ItemsRepeater is gone.")]
        public void VerifyChildrenKeptByLayoutAreEmptyAfterRepeaterIsCollected()
        {
            foreach (bool keepVirtualizingContext in new[] { false, true })
            {
                Log.Comment($"Keep the VirtualizingLayoutContext: {keepVirtualizingContext}");
                var kept = new KeptChildren();
                var repeaterRefs = new List<NativeWeakReference>();
                ContextCapturingVirtualizingLayout earlierLayout = null;

                try
                {
                    RunGuarded("Layout", () =>
                    {
                        if (keepVirtualizingContext)
                        {
                            earlierLayout = new ContextCapturingVirtualizingLayout();
                        }
                        ShowRepeaters(new ChildrenReadingNonVirtualizingLayout() { Measuring = kept.Capture }, 1, repeaterRefs, earlierLayout);
                        kept.VerifyHasTwoChildren();
                    });

                    RemoveContentAndCollect(repeaterRefs);

                    RunGuarded("After collection", () =>
                    {
                        Verify.IsFalse(repeaterRefs[0].IsAlive, "The native ItemsRepeater was destroyed.");
                        kept.VerifyIsEmpty();
                        if (earlierLayout != null)
                        {
                            Verify.AreEqual(0, earlierLayout.InitializedContext.ItemCount, "The kept context has no items.");
                        }
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        repeaterRefs.ForEach(repeaterRef => repeaterRef.Dispose());
                        kept.Dispose();
                    });
                }
            }
        }

        // Scenario: measure a NonVirtualizingLayout with an app-defined VirtualizingLayoutContext, keep the context's Children,
        //           then drop the app context.
        // Expected: the app context is collected, and the kept children are empty.
        // A failure means: a layout that outlives the app-defined context it was used with could call into a context that no
        //                  longer exists.
        [TestMethod]
        [TestProperty("Description", "Verifies NonVirtualizingLayoutContext.Children and its iterators kept by a layout are empty once the app-defined VirtualizingLayoutContext they come from has been collected.")]
        public void VerifyChildrenKeptByLayoutAreEmptyAfterAppContextIsCollected()
        {
            var kept = new KeptChildren();
            WeakReference appContextRef = null;

            try
            {
                RunGuarded("Measure", () =>
                {
                    appContextRef = MeasureWithAppVirtualizingContext(new ChildrenReadingNonVirtualizingLayout() { Measuring = kept.Capture }, kept);
                });

                CollectWhile(() => appContextRef.IsAlive);

                Verify.IsFalse(appContextRef.IsAlive, "The app-defined VirtualizingLayoutContext was collected.");
                RunGuarded("After collection", kept.VerifyIsEmpty);
            }
            finally
            {
                RunOnUIThread.Execute(kept.Dispose);
            }
        }

        // Kept out of the callers so that no local keeps the ItemsRepeaters alive.
        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private void ShowRepeaters(Layout layout, int count, List<NativeWeakReference> repeaterRefs, Layout earlierLayout = null)
        {
            var panel = new StackPanel();
            for (int i = 0; i < count; i++)
            {
                var repeater = new ItemsRepeater()
                {
                    ItemsSource = new[] { "Item 0", "Item 1" }
                };
                if (earlierLayout != null)
                {
                    repeater.Layout = earlierLayout;
                }
                repeater.Layout = layout;
                panel.Children.Add(repeater);
                repeaterRefs.Add(new NativeWeakReference(repeater));
            }
            Content = panel;
            Content.UpdateLayout();

            foreach (ItemsRepeater repeater in panel.Children)
            {
                Verify.IsNotNull(repeater.TryGetElement(1), "The layout read the children of the ItemsRepeater.");
            }
        }

        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private static WeakReference MeasureWithAppVirtualizingContext(NonVirtualizingLayout layout, KeptChildren kept)
        {
            var appContext = new TwoElementVirtualizingLayoutContext();
            layout.Measure(appContext, new Size(100, 100));
            kept.VerifyHasTwoChildren();
            return new WeakReference(appContext);
        }

        // Collects until the native objects are gone, not only their C# wrappers.
        private void RemoveContentAndCollect(IEnumerable<NativeWeakReference> references)
        {
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() => Content = null);

            CollectWhile(() =>
            {
                bool isAnyAlive = false;
                RunOnUIThread.Execute(() => isAnyAlive = references.Any(reference => reference.IsAlive));
                return isAnyAlive;
            });
        }

        private static void CollectWhile(Func<bool> condition)
        {
            IdleSynchronizer.Wait();
            for (int i = 0; i < 10 && condition(); i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }
        }

        private static void VerifyNonVirtualizingGeometry(VirtualizingLayoutContext adapter, string context)
        {
            foreach (var rect in new[] { adapter.RealizationRect, adapter.VisibleRect })
            {
                Verify.AreEqual(0.0, rect.X, context + ": rect X.");
                Verify.AreEqual(0.0, rect.Y, context + ": rect Y.");
                Verify.AreEqual(double.PositiveInfinity, rect.Width, context + ": rect Width is infinite.");
                Verify.AreEqual(double.PositiveInfinity, rect.Height, context + ": rect Height is infinite.");
            }
            Verify.AreEqual(-1, adapter.RecommendedAnchorIndex, context + ": no recommended anchor.");
            Verify.AreEqual(new Point(0, 0), adapter.LayoutOrigin, context + ": LayoutOrigin is (0,0).");

            adapter.LayoutOrigin = new Point(0, 0);
            Verify.AreEqual(new Point(0, 0), adapter.LayoutOrigin, context + ": (0,0) is accepted.");

            int hresult = 0;
            try
            {
                adapter.LayoutOrigin = new Point(5, 0);
            }
            catch (Exception e)
            {
                hresult = e.HResult;
            }
            Verify.AreEqual(E_INVALIDARG, hresult, context + ": a LayoutOrigin other than (0,0) is rejected with E_INVALIDARG.");
            Verify.AreEqual(new Point(0, 0), adapter.LayoutOrigin, context + ": LayoutOrigin stays (0,0).");
        }

        // Kept out of the caller so that no local keeps the app context alive.
        [global::System.Runtime.CompilerServices.MethodImpl(global::System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        private static WeakReference InitializeWithAppNonVirtualizingContext(ContextCapturingVirtualizingLayout layout, ContextCapturingVirtualizingLayout secondLayout)
        {
            var appContext = new EmptyNonVirtualizingLayoutContext();
            layout.InitializeForContext(appContext);
            secondLayout.InitializeForContext(appContext);
            return new WeakReference(appContext);
        }

        private partial class EmptyNonVirtualizingLayoutContext : NonVirtualizingLayoutContext
        {
        }

        private partial class TwoElementVirtualizingLayoutContext : VirtualizingLayoutContext
        {
            private readonly UIElement[] _elements = { new Border(), new Border() };

            protected override int ItemCountCore()
            {
                return _elements.Length;
            }

            protected override UIElement GetOrCreateElementAtCore(int index, ElementRealizationOptions options)
            {
                return _elements[index];
            }
        }

        private partial class ChildrenReadingNonVirtualizingLayout : NonVirtualizingLayout
        {
            public Action<NonVirtualizingLayoutContext> Initialized { get; set; }
            public Action<NonVirtualizingLayoutContext> Measuring { get; set; }

            protected override void InitializeForContextCore(NonVirtualizingLayoutContext context)
            {
                Initialized?.Invoke(context);
            }

            protected override void UninitializeForContextCore(NonVirtualizingLayoutContext context)
            {
            }

            protected override Size MeasureOverride(NonVirtualizingLayoutContext context, Size availableSize)
            {
                Measuring?.Invoke(context);
                foreach (var child in context.Children)
                {
                    child.Measure(availableSize);
                }
                return new Size(10, 10);
            }

            protected override Size ArrangeOverride(NonVirtualizingLayoutContext context, Size finalSize)
            {
                foreach (var child in context.Children)
                {
                    child.Arrange(new Rect(0, 0, 10, 10));
                }
                return finalSize;
            }
        }

        // The objects that a layout can keep from a NonVirtualizingLayoutContext. Use it on the UI thread.
        private sealed class KeptChildren : IDisposable
        {
            private NonVirtualizingLayoutContext _context;
            private IReadOnlyList<UIElement> _children;
            private IntPtr _iterator;

            public void Capture(NonVirtualizingLayoutContext context)
            {
                if (_context == null)
                {
                    _context = context;
                    _children = context.Children;
                    _iterator = NativeIterator.First(_children);
                    Verify.AreEqual(0, NativeIterator.MoveNext(_iterator, out bool hasCurrent), "MoveNext HRESULT");
                    Verify.IsTrue(hasCurrent, "The iterator is at the second child.");
                }
            }

            public void VerifyHasTwoChildren()
            {
                Verify.AreEqual(2, _children.Count, "The kept children while their context lives.");
                Verify.IsNotNull(_children[1], "The second child.");
                Verify.IsTrue(NativeIterator.HasCurrent(_iterator), "The iterator has a current child.");
            }

            public void VerifyIsEmpty()
            {
                foreach (var children in new[] { _children, _context.Children })
                {
                    Verify.AreEqual(0, children.Count, "No children.");
                    Verify.AreEqual(0, children.Count(), "Nothing to enumerate.");
                    Verify.Throws<ArgumentOutOfRangeException>(() => { var child = children[0]; }, "There is no first child.");
                }

                Verify.IsFalse(NativeIterator.HasCurrent(_iterator), "The kept iterator has no current child.");
                Verify.IsNull(NativeIterator.Current<UIElement>(_iterator, out int hr), "The kept iterator returns no child.");
                Verify.AreEqual(E_BOUNDS, hr, "Current HRESULT");
                Verify.AreEqual(E_BOUNDS, NativeIterator.MoveNext(_iterator, out _), "MoveNext HRESULT");
                Verify.AreEqual(0, NativeIterator.GetMany(_iterator, 2, new List<UIElement>(), out hr), "GetMany returns no children.");
                Verify.AreEqual(0, hr, "GetMany HRESULT");
            }

            public void Dispose()
            {
                if (_iterator != IntPtr.Zero)
                {
                    Marshal.Release(_iterator);
                    _iterator = IntPtr.Zero;
                }
            }
        }

        private partial class ContextCapturingVirtualizingLayout : VirtualizingLayout
        {
            public VirtualizingLayoutContext InitializedContext { get; private set; }
            public int InitializeCount { get; private set; }

            protected override void InitializeForContextCore(VirtualizingLayoutContext context)
            {
                InitializeCount++;
                InitializedContext = context;
            }

            protected override void UninitializeForContextCore(VirtualizingLayoutContext context)
            {
            }

            protected override Size MeasureOverride(VirtualizingLayoutContext context, Size availableSize)
            {
                return new Size(0, 0);
            }

            protected override Size ArrangeOverride(VirtualizingLayoutContext context, Size finalSize)
            {
                return finalSize;
            }
        }
    }
}