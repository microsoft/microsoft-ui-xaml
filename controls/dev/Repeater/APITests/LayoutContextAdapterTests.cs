// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;
using System;
using Windows.Foundation;
using Microsoft.UI.Xaml.Controls;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.HResults;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests.Common.RepeaterApiTestGuard;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.RepeaterTests
{
    // A VirtualizingLayout initialized with a NonVirtualizingLayoutContext receives a VirtualizingLayoutContext that adapts
    // the NonVirtualizingLayoutContext (LayoutContextAdapter). These tests cover that adapter's lifetime.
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
        //           The ItemsRepeater route is not used: its RepeaterLayoutContext and adapters form a reference cycle once
        //           the adapter's Children are read, so the adapted context never sees its context collected there
        //           (PC-ADAPTER-CONTEXT-CYCLE).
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

            IdleSynchronizer.Wait();
            for (int i = 0; i < 10 && appContextRef.IsAlive; i++)
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                IdleSynchronizer.Wait();
            }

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