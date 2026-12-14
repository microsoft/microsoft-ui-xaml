// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Runtime.InteropServices;
using System.Threading;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Windows.Foundation;

using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class LayoutDepthRecoveryTests : ApiTestBase
    {
        // Exceeds CLayoutManager::MaxLayoutDepth (250) while remaining shallow enough to unwind cleanly
        // on debug x64 stacks without overflowing the thread stack during Enter/Leave.
        private const int ExceedingTreeDepth = 255;

        // Number of native Borders placed between ArrangeDepthPanel barriers in the Arrange-depth test.
        // Keeping each Measure sub-pass at 50 elements (< MaxLayoutDepth = 250) ensures EnterMeasure
        // succeeds while crossing the managed/native ArrangeOverride ABI boundary only ~5 times total
        // (avoiding managed+native stack overflow if GC triggers during exception unwinding).
        private const int ArrangeChunkSize = 50;

        // Skips measuring children during MeasureOverride so Measure finishes shallowly, then recurses
        // through ArrangeOverride to hit CLayoutManager::EnterArrange's MaxLayoutDepth guard.
        private sealed partial class ArrangeDepthPanel : Panel
        {
            protected override Size MeasureOverride(Size availableSize)
            {
                return new Size(10, 10);
            }

            protected override Size ArrangeOverride(Size finalSize)
            {
                if (Children.Count > 0)
                {
                    Children[0].Arrange(new Rect(0, 0, finalSize.Width, finalSize.Height));
                }
                return finalSize;
            }
        }

        [ClassInitialize]
        [TestProperty("Classification", "Integration")]
        public static void ClassSetup(TestContext context) { }

        [TestMethod]
        public void LayoutRecoversAfterMaxMeasureDepthExceeded()
        {
            bool threwDepthFailure = false;

            RunOnUIThread.Execute(() =>
            {
                var root = new Border();
                Border cursor = root;
                for (int d = 0; d < ExceedingTreeDepth; d++)
                {
                    var next = new Border();
                    cursor.Child = next;
                    cursor = next;
                }
                cursor.Child = new TextBlock() { Text = "leaf" };

                try
                {
                    Content = root;
                    root.UpdateLayout();
                }
                catch (COMException ex) when (ex.HResult == unchecked((int)0x80004005))
                {
                    threwDepthFailure = true;
                }
                finally
                {
                    Content = null;
                }
            });

            Verify.IsTrue(threwDepthFailure, "Expected UpdateLayout on a 255-deep Border tree to fail at MaxLayoutDepth.");
            VerifyLayoutAndLoadedRecover();
        }

        [TestMethod]
        public void LayoutRecoversAfterMaxArrangeDepthExceeded()
        {
            bool threwDepthFailure = false;

            RunOnUIThread.Execute(() =>
            {
                // Alternate one ArrangeDepthPanel barrier with ArrangeChunkSize native Borders so each
                // measure-during-arrange pass in CUIElement::ArrangeInternal stays well under MaxLayoutDepth
                // (50 < 250) while the live Arrange call stack accumulates past 250 with only ~5 managed frames.
                var root = new ArrangeDepthPanel();
                ArrangeDepthPanel currentPanel = root;
                int depth = 1;
                while (depth < ExceedingTreeDepth)
                {
                    var firstBorder = new Border();
                    currentPanel.Children.Add(firstBorder);
                    Border borderCursor = firstBorder;
                    depth++;

                    for (int i = 1; i < ArrangeChunkSize && depth < ExceedingTreeDepth; i++)
                    {
                        var nextBorder = new Border();
                        borderCursor.Child = nextBorder;
                        borderCursor = nextBorder;
                        depth++;
                    }

                    var nextPanel = new ArrangeDepthPanel();
                    borderCursor.Child = nextPanel;
                    currentPanel = nextPanel;
                    depth++;
                }

                try
                {
                    Content = root;
                    root.UpdateLayout();
                }
                catch (COMException ex) when (ex.HResult == unchecked((int)0x80004005))
                {
                    threwDepthFailure = true;
                }
                finally
                {
                    Content = null;
                }
            });

            Verify.IsTrue(threwDepthFailure, "Expected UpdateLayout on a 255-deep ArrangeDepthPanel tree to fail at MaxLayoutDepth.");
            VerifyLayoutAndLoadedRecover();
        }

        private void VerifyLayoutAndLoadedRecover()
        {
            var probeLoaded = new ManualResetEvent(false);
            double actualWidth = 0;
            double actualHeight = 0;

            RunOnUIThread.Execute(() =>
            {
                var probe = new Border() { Width = 120, Height = 40, UseLayoutRounding = false };
                probe.Loaded += (s, e) => probeLoaded.Set();
                Content = probe;
                probe.UpdateLayout();
                actualWidth = probe.ActualWidth;
                actualHeight = probe.ActualHeight;
            });

            Verify.IsTrue(probeLoaded.WaitOne(DefaultWaitTimeInMS),
                "Loaded must still fire on subsequent trees after a MaxLayoutDepth failure.");
            Verify.AreEqual(120.0, actualWidth,
                "UpdateLayout must continue measuring and arranging elements after a MaxLayoutDepth failure.");
            Verify.AreEqual(40.0, actualHeight,
                "UpdateLayout must continue measuring and arranging elements after a MaxLayoutDepth failure.");
        }
    }
}
