// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Threading;
using Common;
using Microsoft.UI.Private.Controls;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using Windows.Foundation;
using Windows.UI.ViewManagement;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using TeachingTipClosingHandler = global::System.EventHandler<TeachingTip, TeachingTipClosingEventArgs>;
    using TeachingTipClosedHandler = global::System.EventHandler<TeachingTip, TeachingTipClosedEventArgs>;
    using TeachingTipObjectHandler = global::System.EventHandler<TeachingTip, object>;
    using TeachingTipOpenedHandler = global::System.EventHandler<TeachingTip, TeachingTipOpenedEventArgs>;
#else
    using TeachingTipClosingHandler = global::Windows.Foundation.TypedEventHandler<TeachingTip, TeachingTipClosingEventArgs>;
    using TeachingTipClosedHandler = global::Windows.Foundation.TypedEventHandler<TeachingTip, TeachingTipClosedEventArgs>;
    using TeachingTipObjectHandler = global::Windows.Foundation.TypedEventHandler<TeachingTip, object>;
    using TeachingTipOpenedHandler = global::Windows.Foundation.TypedEventHandler<TeachingTip, TeachingTipOpenedEventArgs>;
#endif

    // API tests for TeachingTip open/close sequencing, animation-free opening and closing, placement fallbacks and
    // custom templates without tail parts. TeachingTip applies IsOpen changes on a later CompositionTarget.Rendering
    // tick, so state is observed per rendered frame (bounded waits) rather than right after setting IsOpen.
    [TestClass]
    public class TeachingTipCoverageTests : ApiTestBase
    {
        private const int WaitTimeoutInMS = 10000;
        private const double TargetSize = 40;
        private const double AmpleSpace = 2000;
        private const double OffsetTolerance = 0.5;

        // Scenario: open a tip and let it settle; in one UI turn set IsOpen=false and then IsOpen=true. Then close it and,
        //           in one UI turn, set IsOpen=true and then IsOpen=false.
        // Expected: both changes are applied on the next rendering tick to the final value, so the open tip stays open
        //           (popup open at the same position, idle) and the closed tip stays closed, with no Opened, Closing or
        //           Closed event. On debug builds the hook reports one opened-status update per IsOpen change.
        // A failure means: toggling IsOpen within one UI turn closes/reopens the tip, raises lifecycle events for a
        //                  state that never became visible, or leaves the tip busy (not idle).
        [TestMethod]
        public void ClosingAndReopeningInOneFrameKeepsTipOpenWithoutEvents()
        {
            var tip = CreateUntargetedTip();
            OpenTip(tip);

            var events = new List<string>();
            int openedStatusUpdates = 0;
            TeachingTipClosingHandler onClosing = (s, a) => events.Add("Closing");
            TeachingTipClosedHandler onClosed = (s, a) => events.Add("Closed");
            TeachingTipObjectHandler onOpenedStatus = (s, a) => { if (ReferenceEquals(s, tip)) { openedStatusUpdates++; } };
#if MUX_PRERELEASE
            TeachingTipOpenedHandler onOpened = (s, a) => events.Add("Opened");
#endif
            Point offsetBefore = default;
            RunOnUIThread.Execute(() =>
            {
                offsetBefore = GetPopupOffset(tip);
                tip.Closing += onClosing;
                tip.Closed += onClosed;
#if MUX_PRERELEASE
                tip.Opened += onOpened;
#endif
                TeachingTipTestHooks.OpenedStatusChanged += onOpenedStatus;

                tip.IsOpen = false;
                tip.IsOpen = true;
            });

            try
            {
                Verify.IsTrue(WaitForFrameCondition(() => openedStatusUpdates >= 2 || !PlatformConfiguration.IsDebugBuildConfiguration()),
                    "Both IsOpen changes should be processed on the next rendering tick");
                Verify.IsTrue(WaitForTipState(tip, isOpen: true), "The tip should still be open and idle");
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(string.Empty, string.Join(",", events), "No lifecycle event for closing and reopening within one UI turn");
                    var offsetAfter = GetPopupOffset(tip);
                    VerifyOffset(offsetBefore.X, offsetAfter.X, "HorizontalOffset is unchanged");
                    VerifyOffset(offsetBefore.Y, offsetAfter.Y, "VerticalOffset is unchanged");
                    if (PlatformConfiguration.IsDebugBuildConfiguration())
                    {
                        Verify.AreEqual(2, openedStatusUpdates, "One opened-status update per IsOpen change");
                    }
                });

                RunOnUIThread.Execute(() =>
                {
                    TeachingTipTestHooks.OpenedStatusChanged -= onOpenedStatus;
                    tip.Closing -= onClosing;
                    tip.Closed -= onClosed;
                });
                CloseTip(tip);

                RunOnUIThread.Execute(() =>
                {
                    events.Clear();
                    openedStatusUpdates = 0;
                    tip.Closing += onClosing;
                    tip.Closed += onClosed;
                    TeachingTipTestHooks.OpenedStatusChanged += onOpenedStatus;

                    tip.IsOpen = true;
                    tip.IsOpen = false;
                });

                Verify.IsTrue(WaitForFrameCondition(() => openedStatusUpdates >= 2 || !PlatformConfiguration.IsDebugBuildConfiguration()),
                    "Both IsOpen changes should be processed on the next rendering tick");
                Verify.IsTrue(WaitForTipState(tip, isOpen: false), "The tip should still be closed and idle");
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(string.Empty, string.Join(",", events), "No lifecycle event for opening and closing within one UI turn");
                    if (PlatformConfiguration.IsDebugBuildConfiguration())
                    {
                        Verify.AreEqual(2, openedStatusUpdates, "One opened-status update per IsOpen change");
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    TeachingTipTestHooks.OpenedStatusChanged -= onOpenedStatus;
                    tip.Closing -= onClosing;
                    tip.Closed -= onClosed;
#if MUX_PRERELEASE
                    tip.Opened -= onOpened;
#endif
                });
            }
        }

        // Scenario: a RightToLeft targeted tip with ample space opens once with PreferredPlacement=Auto and once with an
        //           undefined PreferredPlacement value (99); each is repositioned with PlacementMargin=1 after opening.
        // Expected: the undefined value is treated like Auto: the tip opens (no crash), its effective placement is Top
        //           like Auto in RightToLeft, and the popup sits at the same position as with Auto.
        // A failure means: an out-of-range placement crashes or misplaces right-to-left tips.
        [TestMethod]
        public void UndefinedPreferredPlacementInRightToLeftOpensLikeAuto()
        {
            const TeachingTipPlacementMode undefinedPlacement = (TeachingTipPlacementMode)99;
            var tip = CreateTargetedTip(TeachingTipPlacementMode.Auto, t => t.FlowDirection = FlowDirection.RightToLeft);
            UseWindowBoundsAroundTarget(tip, AmpleSpace, AmpleSpace, AmpleSpace, AmpleSpace);

            OpenTip(tip);
            var (autoPlacement, autoOffset) = RepositionAndReadPlacement(tip);
            Verify.AreEqual(TeachingTipPlacementMode.Top, autoPlacement, "Precondition: Auto opens Top in RightToLeft with ample space");
            CloseTip(tip);

            RunOnUIThread.Execute(() =>
            {
                tip.PlacementMargin = new Thickness(0);
                tip.PreferredPlacement = undefinedPlacement;
                Verify.AreEqual(undefinedPlacement, tip.PreferredPlacement, "PreferredPlacement stores the undefined value");
            });
            OpenTip(tip);
            var (placement, offset) = RepositionAndReadPlacement(tip);

            Verify.AreEqual(autoPlacement, placement, "An undefined placement in RightToLeft is placed like Auto");
            VerifyOffset(autoOffset.X, offset.X, "HorizontalOffset matches Auto");
            VerifyOffset(autoOffset.Y, offset.Y, "VerticalOffset matches Auto");
            RunOnUIThread.Execute(() => Verify.IsTrue(TeachingTipTestHooks.GetPopup(tip).IsOpen, "The tip is open"));
            CloseTip(tip);
        }

        // Scenario: runs isolated (IsolationLevel=Method). Open BottomRight and BottomLeft targeted tips with ample space and
        //           reposition them with PlacementMargin=1, once with a template that has only Container and ContentRootGrid
        //           (160x80; no TailOcclusionGrid, no TailPolygon) and once with a reference template whose tail parts exist
        //           but contribute nothing: a single-column TailOcclusionGrid (no tail edge margin) and a 0x0 TailPolygon
        //           (no tail length).
        // Expected: without tail parts the placement is kept, the popup origin is the target's bottom center moved down by
        //           the margin (zero-size tip, no tail-center distance), and the top highlight margins equal the reference
        //           tip's: a missing TailOcclusionGrid counts as no tail edge margin and a missing TailPolygon as a tail of
        //           length 0. BottomRight and BottomLeft margins mirror each other.
        // A failure means: the highlight margins of a tip without tail parts read a missing part or use a non-zero tail
        //                  edge margin or tail length.
        [TestMethod]
        [TestProperty("IsolationLevel", "Method")] // A custom template reaches missing-part fallbacks; isolated so a crash cannot affect other tests.
        public void BottomCornerTipWithoutTailPartsMatchesEmptyTailHighlightMargins()
        {
            var missingParts = new Dictionary<TeachingTipPlacementMode, (Thickness topRight, Thickness topLeft)>();
            foreach (var placement in new[] { TeachingTipPlacementMode.BottomRight, TeachingTipPlacementMode.BottomLeft })
            {
                Log.Comment("PreferredPlacement = " + placement + ", template without tail parts");
                var tip = CreateTargetedTip(placement, t => t.Template = LoadTemplateWithoutTailOcclusionGridOrPolygon());
                Rect target = UseWindowBoundsAroundTarget(tip, AmpleSpace, AmpleSpace, AmpleSpace, AmpleSpace);
                OpenTip(tip);

                const double margin = 1;
                RunOnUIThread.Execute(() => tip.PlacementMargin = new Thickness(margin));
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(placement, TeachingTipTestHooks.GetEffectivePlacement(tip), "Effective placement");
                    var popup = TeachingTipTestHooks.GetPopup(tip);
                    Verify.IsNull(VisualTreeUtils.FindVisualChildByName(popup.Child, "TailOcclusionGrid"), "Precondition: no TailOcclusionGrid");
                    Verify.IsNull(VisualTreeUtils.FindVisualChildByName(popup.Child, "TailPolygon"), "Precondition: no TailPolygon");
                    var contentRootGrid = VisualTreeUtils.FindVisualChildByName(popup.Child, "ContentRootGrid") as FrameworkElement;
                    Verify.IsNotNull(contentRootGrid, "ContentRootGrid");
                    Verify.AreEqual(160.0, contentRootGrid.ActualWidth, "Precondition: ContentRootGrid is measured");

                    VerifyOffset(target.X + target.Width / 2, popup.HorizontalOffset, placement + " HorizontalOffset (target center)");
                    VerifyOffset(target.Y + target.Height + margin, popup.VerticalOffset, placement + " VerticalOffset (target bottom plus margin)");
                    missingParts[placement] = (tip.TemplateSettings.TopRightHighlightMargin, tip.TemplateSettings.TopLeftHighlightMargin);
                });

                CloseTip(tip);
            }

            foreach (var placement in new[] { TeachingTipPlacementMode.BottomRight, TeachingTipPlacementMode.BottomLeft })
            {
                Log.Comment("PreferredPlacement = " + placement + ", reference template with empty tail parts");
                var tip = CreateTargetedTip(placement, t => t.Template = LoadTemplateWithEmptyTailParts());
                UseWindowBoundsAroundTarget(tip, AmpleSpace, AmpleSpace, AmpleSpace, AmpleSpace);
                OpenTip(tip);
                RunOnUIThread.Execute(() => tip.PlacementMargin = new Thickness(1));
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(placement, TeachingTipTestHooks.GetEffectivePlacement(tip), "Reference effective placement");
                    var popup = TeachingTipTestHooks.GetPopup(tip);
                    var tailOcclusionGrid = VisualTreeUtils.FindVisualChildByName(popup.Child, "TailOcclusionGrid") as Grid;
                    Verify.IsNotNull(tailOcclusionGrid, "Precondition: the reference template has a TailOcclusionGrid");
                    Verify.AreEqual(1, tailOcclusionGrid.ColumnDefinitions.Count, "Precondition: the reference TailOcclusionGrid has a single column");
                    var tailPolygon = VisualTreeUtils.FindVisualChildByName(popup.Child, "TailPolygon") as FrameworkElement;
                    Verify.IsNotNull(tailPolygon, "Precondition: the reference template has a TailPolygon");
                    Verify.AreEqual(0.0, Math.Max(tailPolygon.ActualWidth, tailPolygon.ActualHeight), "Precondition: the reference TailPolygon has no size");
                    var contentRootGrid = VisualTreeUtils.FindVisualChildByName(popup.Child, "ContentRootGrid") as FrameworkElement;
                    Verify.AreEqual(160.0, contentRootGrid.ActualWidth, "Precondition: the reference ContentRootGrid has the same width");

                    VerifyThickness(tip.TemplateSettings.TopRightHighlightMargin, missingParts[placement].topRight, placement + " TopRightHighlightMargin without tail parts equals the empty-tail reference");
                    VerifyThickness(tip.TemplateSettings.TopLeftHighlightMargin, missingParts[placement].topLeft, placement + " TopLeftHighlightMargin without tail parts equals the empty-tail reference");
                });

                CloseTip(tip);
            }

            // The highlight is split around the tail: BottomRight's right segment starts where BottomLeft's left segment ends.
            var bottomRight = missingParts[TeachingTipPlacementMode.BottomRight];
            var bottomLeft = missingParts[TeachingTipPlacementMode.BottomLeft];
            VerifyOffset(bottomRight.topRight.Left, bottomLeft.topLeft.Right, "BottomRight TopRight.Left mirrors BottomLeft TopLeft.Right");
            VerifyOffset(bottomRight.topLeft.Right, bottomLeft.topRight.Left, "BottomRight TopLeft.Right mirrors BottomLeft TopRight.Left");
        }

        // Scenario (needs the system "Animation effects" setting to be changeable): with system animations off, open an
        //           untargeted tip and close it. Each IsOpen change and a per-frame observer are started in the same UI-thread
        //           action, so the first frames after the change are sampled.
        // Expected: in the first sampled frame in which the popup is open the tip is already idle (no expand animation) and,
        //           in prerelease builds, Opened has been raised once; in the first sampled frame after Closing the popup is
        //           already closed and the tip is idle (no contract animation). Closed (raised asynchronously from the popup's
        //           Closed event) then arrives once, with reason Programmatic.
        // A failure means: with animations off the tip waits for animations that never run, stays busy, or does not raise
        //                  Opened/Closed.
        [TestMethod]
        public void TipOpensAndClosesWithoutAnimationWhenSystemAnimationsAreOff()
        {
            using (SystemAnimationsScope.TurnOff())
            {
                var tip = CreateUntargetedTip();
                int closingCount = 0;
                var closedReasons = new List<TeachingTipCloseReason>();
                var closedRaised = new ManualResetEvent(false);
                int openedCount = 0;
                TeachingTipClosingHandler onClosing = (s, a) => closingCount++;
                TeachingTipClosedHandler onClosed = (s, a) => { closedReasons.Add(a.Reason); closedRaised.Set(); };
#if MUX_PRERELEASE
                TeachingTipOpenedHandler onOpened = (s, a) => openedCount++;
#endif
                bool idleWhenOpened = false;
                int openedWhenOpened = -1;
                var openObserver = new FrameObserver(() =>
                {
                    var popup = TeachingTipTestHooks.GetPopup(tip);
                    if (popup == null || !popup.IsOpen)
                    {
                        return false;
                    }
                    idleWhenOpened = TeachingTipTestHooks.GetIsIdle(tip);
                    openedWhenOpened = openedCount;
                    return true;
                });

                bool popupOpenAfterClosing = true;
                bool idleAfterClosing = false;
                var closeObserver = new FrameObserver(() =>
                {
                    if (closingCount == 0)
                    {
                        return false;
                    }
                    popupOpenAfterClosing = TeachingTipTestHooks.GetPopup(tip).IsOpen;
                    idleAfterClosing = TeachingTipTestHooks.GetIsIdle(tip);
                    return true;
                });

                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        tip.Closing += onClosing;
                        tip.Closed += onClosed;
#if MUX_PRERELEASE
                        tip.Opened += onOpened;
#endif
                        // TeachingTip queues its own rendering callback when IsOpen changes; the observer is attached after it.
                        tip.IsOpen = true;
                        openObserver.Start();
                    });

                    Verify.IsTrue(openObserver.Wait(), "The tip's popup should open");
                    Verify.IsTrue(idleWhenOpened, "Without animations the tip is idle as soon as its popup is open");
#if MUX_PRERELEASE
                    Verify.AreEqual(1, openedWhenOpened, "Without animations Opened is raised when the popup opens");
#endif

                    RunOnUIThread.Execute(() =>
                    {
                        tip.IsOpen = false;
                        closeObserver.Start();
                    });

                    Verify.IsTrue(closeObserver.Wait(), "Closing should be raised");
                    Verify.IsFalse(popupOpenAfterClosing, "Without animations the popup is closed in the same frame as Closing");
                    Verify.IsTrue(idleAfterClosing, "Without animations the tip is idle right after closing");

                    Verify.IsTrue(closedRaised.WaitOne(WaitTimeoutInMS), "Closed should be raised");
                    Verify.IsTrue(WaitForTipState(tip, isOpen: false), "The tip should stay closed and idle");
                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(1, closingCount, "Closing count");
                        Verify.AreEqual(1, closedReasons.Count, "Closed count");
                        Verify.AreEqual(TeachingTipCloseReason.Programmatic, closedReasons[0], "Closed reason");
#if MUX_PRERELEASE
                        Verify.AreEqual(1, openedCount, "Opened count");
#endif
                    });
                }
                finally
                {
                    RunOnUIThread.Execute(() =>
                    {
                        openObserver.Stop();
                        closeObserver.Stop();
                        tip.Closing -= onClosing;
                        tip.Closed -= onClosed;
#if MUX_PRERELEASE
                        tip.Opened -= onOpened;
#endif
                    });
                }
            }
        }

        // Scenario: open a tip whose Closing handler sets Cancel=true, set IsOpen=false, then remove the tip from the tree.
        // Expected: Closing is raised once (Programmatic) and, because it was canceled, IsOpen is set back to true, Closed is
        //           not raised and the popup stays open showing the tip; removing the tip from the tree then closes the popup.
        //           The final IsOpen value and the idle state after the cancel are not asserted: see product concern C5 (the
        //           canceled tip later flips IsOpen to false again and ignores later closes).
        // A failure means: canceling Closing does not keep the tip visible, or Closed is raised for a canceled close.
        [TestMethod]
        public void CanceledClosingKeepsPopupOpenWithoutClosed()
        {
            var tip = CreateUntargetedTip();
            OpenTip(tip);

            var closingReasons = new List<TeachingTipCloseReason>();
            int closedCount = 0;
            TeachingTipClosingHandler onClosing = (s, a) => { closingReasons.Add(a.Reason); a.Cancel = true; };
            TeachingTipClosedHandler onClosed = (s, a) => closedCount++;
            var isOpenValues = new List<bool>();
            long isOpenToken = 0;
            Popup popup = null;
            RunOnUIThread.Execute(() =>
            {
                popup = TeachingTipTestHooks.GetPopup(tip);
                tip.Closing += onClosing;
                tip.Closed += onClosed;
                isOpenToken = tip.RegisterPropertyChangedCallback(TeachingTip.IsOpenProperty, (s, dp) => isOpenValues.Add(((TeachingTip)s).IsOpen));
                tip.IsOpen = false;
            });

            try
            {
                Verify.IsTrue(WaitForFrameCondition(() => closingReasons.Count > 0), "Closing should be raised");
                // Let the canceled close settle for a few frames before observing.
                int frames = 0;
                Verify.IsTrue(WaitForFrameCondition(() => ++frames >= 5), "Frames should keep rendering");
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, closingReasons.Count, "Closing is raised once");
                    Verify.AreEqual(TeachingTipCloseReason.Programmatic, closingReasons[0], "Closing reason");
                    Verify.AreEqual(0, closedCount, "Closed is not raised for a canceled close");
                    Verify.IsTrue(popup.IsOpen, "The popup stays open after Closing was canceled");
                    Verify.IsNotNull(popup.Child, "The popup still shows the tip");

                    // Canceling the close sets IsOpen back to true. Only that revert is asserted, not the final value: the
                    // tip later flips IsOpen to false again while staying visible (product concern C5).
                    string sequence = string.Join(",", isOpenValues);
                    Log.Comment("IsOpen changes after IsOpen=false: " + sequence);
                    Verify.IsTrue(isOpenValues.Count > 0 && !isOpenValues[0], "The first IsOpen change is the requested close (" + sequence + ")");
                    Verify.IsTrue(isOpenValues.IndexOf(true, 1) > 0, "Canceling Closing sets IsOpen back to true (" + sequence + ")");
                    tip.UnregisterPropertyChangedCallback(TeachingTip.IsOpenProperty, isOpenToken);
                    isOpenToken = 0;
                    tip.Closing -= onClosing;
                    Content = null;
                });

                Verify.IsTrue(WaitForFrameCondition(() => !popup.IsOpen), "Removing the tip from the tree should close its popup");
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (isOpenToken != 0)
                    {
                        tip.UnregisterPropertyChangedCallback(TeachingTip.IsOpenProperty, isOpenToken);
                    }
                    tip.Closing -= onClosing;
                    tip.Closed -= onClosed;
                });
            }
        }

        // ------------------------------------------------------------------------------------------------
        // Helpers
        // ------------------------------------------------------------------------------------------------

        // Creates a tip targeting a centered button. 'configure' runs before the tip enters the tree.
        private TeachingTip CreateTargetedTip(TeachingTipPlacementMode preferredPlacement, Action<TeachingTip> configure = null)
        {
            TeachingTip tip = null;
            RunOnUIThread.Execute(() =>
            {
                var target = new Button
                {
                    Content = "Target",
                    Width = TargetSize,
                    Height = TargetSize,
                    HorizontalAlignment = HorizontalAlignment.Center,
                    VerticalAlignment = VerticalAlignment.Center,
                };
                tip = new TeachingTip
                {
                    Title = "Title",
                    Content = new Border { Width = 200, Height = 150 },
                    Target = target,
                    PreferredPlacement = preferredPlacement,
                };
                configure?.Invoke(tip);

                var root = new Grid();
                root.Children.Add(target);
                root.Children.Add(tip);
                Content = root;
                Content.UpdateLayout();
            });
            return tip;
        }

        private TeachingTip CreateUntargetedTip()
        {
            TeachingTip tip = null;
            RunOnUIThread.Execute(() =>
            {
                tip = new TeachingTip
                {
                    Title = "Title",
                    Content = new Border { Width = 200, Height = 150 },
                };
                Content = tip;
                Content.UpdateLayout();
            });
            return tip;
        }

        // Simulates the window around the tip's target so placement decisions do not depend on the test window.
        private static Rect UseWindowBoundsAroundTarget(TeachingTip tip, double left, double top, double right, double bottom)
        {
            Rect targetBounds = default;
            RunOnUIThread.Execute(() =>
            {
                var target = (FrameworkElement)tip.Target;
                targetBounds = target.TransformToVisual(null).TransformBounds(new Rect(0, 0, (float)target.ActualWidth, (float)target.ActualHeight));
                TeachingTipTestHooks.SetUseTestWindowBounds(tip, true);
                TeachingTipTestHooks.SetTestWindowBounds(tip, new Rect(
                    (float)(targetBounds.X - left),
                    (float)(targetBounds.Y - top),
                    (float)(targetBounds.Width + left + right),
                    (float)(targetBounds.Height + top + bottom)));
            });
            return targetBounds;
        }

        // Repositions the open tip with its layout settled (PlacementMargin=1) and returns its placement and popup offset.
        private static (TeachingTipPlacementMode placement, Point offset) RepositionAndReadPlacement(TeachingTip tip)
        {
            RunOnUIThread.Execute(() => tip.PlacementMargin = new Thickness(1));
            IdleSynchronizer.Wait();
            TeachingTipPlacementMode placement = TeachingTipPlacementMode.Auto;
            Point offset = default;
            RunOnUIThread.Execute(() =>
            {
                placement = TeachingTipTestHooks.GetEffectivePlacement(tip);
                offset = GetPopupOffset(tip);
            });
            return (placement, offset);
        }

        private static Point GetPopupOffset(TeachingTip tip)
        {
            var popup = TeachingTipTestHooks.GetPopup(tip);
            return new Point((float)popup.HorizontalOffset, (float)popup.VerticalOffset);
        }

        private static void OpenTip(TeachingTip tip)
        {
            RunOnUIThread.Execute(() => tip.IsOpen = true);
            Verify.IsTrue(WaitForTipState(tip, isOpen: true), "TeachingTip should open and become idle");
            IdleSynchronizer.Wait();
        }

        private static void CloseTip(TeachingTip tip)
        {
            RunOnUIThread.Execute(() => tip.IsOpen = false);
            Verify.IsTrue(WaitForTipState(tip, isOpen: false), "TeachingTip should close and become idle");
            IdleSynchronizer.Wait();
        }

        private static bool WaitForTipState(TeachingTip tip, bool isOpen)
        {
            return WaitForFrameCondition(() =>
            {
                var popup = TeachingTipTestHooks.GetPopup(tip);
                return TeachingTipTestHooks.GetIsIdle(tip) && popup != null && popup.IsOpen == isOpen && tip.IsOpen == isOpen;
            });
        }

        // Evaluates 'condition' on the UI thread once per rendered frame until it is true (bounded by WaitTimeoutInMS).
        private static bool WaitForFrameCondition(Func<bool> condition)
        {
            var satisfied = new ManualResetEvent(false);
            EventHandler<object> onRendering = null;
            onRendering = (s, e) =>
            {
                if (condition())
                {
                    CompositionTarget.Rendering -= onRendering;
                    satisfied.Set();
                }
            };
            RunOnUIThread.Execute(() => CompositionTarget.Rendering += onRendering);
            bool result = satisfied.WaitOne(WaitTimeoutInMS);
            if (!result)
            {
                RunOnUIThread.Execute(() => CompositionTarget.Rendering -= onRendering);
            }
            return result;
        }

        private static void VerifyOffset(double expected, double actual, string what)
        {
            Verify.IsTrue(Math.Abs(expected - actual) <= OffsetTolerance,
                string.Format(CultureInfo.InvariantCulture, "{0}: expected {1}, actual {2}", what, expected, actual));
        }

        private static void VerifyThickness(Thickness expected, Thickness actual, string what)
        {
            Verify.IsTrue(
                Math.Abs(expected.Left - actual.Left) <= OffsetTolerance &&
                Math.Abs(expected.Top - actual.Top) <= OffsetTolerance &&
                Math.Abs(expected.Right - actual.Right) <= OffsetTolerance &&
                Math.Abs(expected.Bottom - actual.Bottom) <= OffsetTolerance,
                string.Format(CultureInfo.InvariantCulture, "{0}: expected {1}, actual {2}", what, expected, actual));
        }

        // Only the parts TeachingTip requires (Container and ContentRootGrid); TailOcclusionGrid, TailPolygon,
        // TailEdgeBorder and the buttons are deliberately missing.
        private static ControlTemplate LoadTemplateWithoutTailOcclusionGridOrPolygon()
        {
            return (ControlTemplate)XamlReader.Load(
                @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                   xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                   TargetType='controls:TeachingTip'>
                    <Border x:Name='Container'>
                        <Grid x:Name='TemplateRoot'>
                            <Grid x:Name='ContentRootGrid' Width='160' Height='80'>
                                <ContentPresenter Content='{TemplateBinding Content}' />
                            </Grid>
                        </Grid>
                    </Border>
                </ControlTemplate>");
        }

        // Reference template: TailOcclusionGrid with a single column (no tail edge margin) and a 0x0 TailPolygon (no tail
        // length) around the same 160x80 ContentRootGrid.
        private static ControlTemplate LoadTemplateWithEmptyTailParts()
        {
            return (ControlTemplate)XamlReader.Load(
                @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                   xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                   xmlns:controls='using:Microsoft.UI.Xaml.Controls'
                                   TargetType='controls:TeachingTip'>
                    <Border x:Name='Container'>
                        <Grid x:Name='TemplateRoot'>
                            <Grid x:Name='TailOcclusionGrid'>
                                <Grid.ColumnDefinitions>
                                    <ColumnDefinition Width='Auto' />
                                </Grid.ColumnDefinitions>
                                <Grid x:Name='ContentRootGrid' Width='160' Height='80'>
                                    <ContentPresenter Content='{TemplateBinding Content}' />
                                </Grid>
                                <Polygon x:Name='TailPolygon' Width='0' Height='0' />
                            </Grid>
                        </Grid>
                    </Border>
                </ControlTemplate>");
        }

        // Samples 'condition' once per rendered frame on the UI thread. Start/Stop must be called on the UI thread; Start in
        // the same UI-thread action as the state change to observe the frames right after it.
        private sealed class FrameObserver
        {
            private readonly Func<bool> _condition;
            private readonly ManualResetEvent _satisfied = new ManualResetEvent(false);
            private bool _active;

            public FrameObserver(Func<bool> condition)
            {
                _condition = condition;
            }

            public void Start()
            {
                _active = true;
                CompositionTarget.Rendering += OnRendering;
            }

            public void Stop()
            {
                if (_active)
                {
                    _active = false;
                    CompositionTarget.Rendering -= OnRendering;
                }
            }

            public bool Wait()
            {
                return _satisfied.WaitOne(WaitTimeoutInMS);
            }

            private void OnRendering(object sender, object e)
            {
                if (_active && _condition())
                {
                    Stop();
                    _satisfied.Set();
                }
            }
        }

        // Turns the system "Animation effects" setting (SPI_SETCLIENTAREAANIMATION, read by UISettings.AnimationsEnabled)
        // off for the current session and restores the original value on Dispose.
        private sealed class SystemAnimationsScope : IDisposable
        {
            private const uint SPI_GETCLIENTAREAANIMATION = 0x1042;
            private const uint SPI_SETCLIENTAREAANIMATION = 0x1043;
            private const uint SPIF_SENDCHANGE = 0x2;

            [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
            [return: MarshalAs(UnmanagedType.Bool)]
            private static extern bool SystemParametersInfoGet(uint action, uint param, ref int value, uint winIni);

            [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
            [return: MarshalAs(UnmanagedType.Bool)]
            private static extern bool SystemParametersInfoSet(uint action, uint param, IntPtr value, uint winIni);

            private readonly bool _originalEnabled;

            private SystemAnimationsScope(bool originalEnabled)
            {
                _originalEnabled = originalEnabled;
            }

            public static SystemAnimationsScope TurnOff()
            {
                int enabled = 0;
                Verify.IsTrue(SystemParametersInfoGet(SPI_GETCLIENTAREAANIMATION, 0, ref enabled, 0), "SPI_GETCLIENTAREAANIMATION");
                var scope = new SystemAnimationsScope(enabled != 0);
                try
                {
                    Set(false);
                    Verify.IsFalse(new UISettings().AnimationsEnabled, "Precondition: UISettings.AnimationsEnabled should be false after turning animation effects off");
                }
                catch
                {
                    // The caller never gets the scope, so restore the original setting here before failing.
                    SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(scope._originalEnabled ? 1 : 0), SPIF_SENDCHANGE);
                    throw;
                }
                return scope;
            }

            public void Dispose()
            {
                Set(_originalEnabled);
                Verify.AreEqual(_originalEnabled, new UISettings().AnimationsEnabled, "System animation effects are restored");
            }

            private static void Set(bool enabled)
            {
                Verify.IsTrue(SystemParametersInfoSet(SPI_SETCLIENTAREAANIMATION, 0, new IntPtr(enabled ? 1 : 0), SPIF_SENDCHANGE),
                    "SPI_SETCLIENTAREAANIMATION " + enabled);
            }
        }
    }
}
