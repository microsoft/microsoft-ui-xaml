// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Threading;
using Common;
using MUXControlsTestApp.Utilities;
using Windows.Foundation;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Media;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    partial class ScrollPresenterTests : ApiTestBase
    {
        // Scenario: a vertical ScrollPresenter whose Content is a Border around a StackPanel of 16 rectangles (the default
        //           bring-into-view UI). StartBringIntoView on the 13th rectangle (1) while that rectangle is Collapsed,
        //           (2) while the rectangle is visible but the ScrollPresenter's Content (the Border) is Collapsed, and
        //           (3) with everything visible again.
        // Expected: (1) and (2) are ignored: no ScrollPresenter.BringingIntoView event and the view stays at offset 0;
        //           (3) raises BringingIntoView once and scrolls to vertical offset 1083 (the same position as
        //           BringElementIntoVerticalScrollPresenterViewFromNearEdge), with the rectangle inside the viewport.
        // A failure means: the ScrollPresenter scrolls to (or announces) a target that is effectively collapsed inside
        //           its content (SharedHelpers::IsAncestor with checkVisibility), or no longer brings visible targets into view.
        [TestMethod]
        [TestProperty("Description", "Verifies bring-into-view requests for a collapsed target or a collapsed ScrollPresenter content are ignored, while a visible target is brought into view.")]
        public void BringIntoViewIgnoresCollapsedTargetAndCollapsedContent()
        {
            ScrollPresenter scrollPresenter = null;
            Border content = null;
            FrameworkElement target = null;
            int bringingIntoViewCount = 0;
            int bringIntoViewRequestedCount = 0;
            AutoResetEvent scrollPresenterLoadedEvent = new AutoResetEvent(false);
            AutoResetEvent bringIntoViewRequestedEvent = new AutoResetEvent(false);
            AutoResetEvent scrollPresenterViewChangedEvent = new AutoResetEvent(false);
            TypedEventHandler<UIElement, BringIntoViewRequestedEventArgs> bringIntoViewRequestedHandler = (sender, args) =>
            {
                bringIntoViewRequestedCount++;
                bringIntoViewRequestedEvent.Set();
            };
            TypedEventHandler<ScrollPresenter, ScrollingBringingIntoViewEventArgs> bringingIntoViewHandler = (sender, args) =>
            {
                bringingIntoViewCount++;
            };
            TypedEventHandler<ScrollPresenter, object> viewChangedHandler = (sender, args) =>
            {
                scrollPresenterViewChangedEvent.Set();
            };

            RunOnUIThread.Execute(() =>
            {
                scrollPresenter = new ScrollPresenter();
                SetupDefaultBringIntoViewUI(Orientation.Vertical, scrollPresenter, scrollPresenterLoadedEvent);
            });

            WaitForEvent("Waiting for Loaded event", scrollPresenterLoadedEvent);
            IdleSynchronizer.Wait();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        content = scrollPresenter.Content as Border;
                        Verify.IsNotNull(content, "Precondition: the ScrollPresenter content is the Border");
                        target = ((StackPanel)content.Child).Children[12] as FrameworkElement;
                        Verify.IsNotNull(target, "Precondition: the 13th child of the StackPanel");
                        Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "Precondition: the view starts at the top");

                        // ScrollPresenter hooks BringIntoViewRequested in its constructor, so this handler runs
                        // strictly after ScrollPresenter::OnBringIntoViewRequestedHandler for each request.
                        scrollPresenter.AddHandler(UIElement.BringIntoViewRequestedEvent, bringIntoViewRequestedHandler, true);
                        scrollPresenter.BringingIntoView += bringingIntoViewHandler;
                        scrollPresenter.ViewChanged += viewChangedHandler;

                        Log.Comment("(1) StartBringIntoView on a Collapsed target.");
                        target.Visibility = Visibility.Collapsed;
                        scrollPresenter.UpdateLayout();
                        bringIntoViewRequestedEvent.Reset();
                        target.StartBringIntoView(new BringIntoViewOptions() { AnimationDesired = false });
                    }
                    catch (Exception e)
                    {
                        Verify.Fail("Unexpected exception on the UI thread: " + e);
                    }
                });
                // Wait for the async BringIntoViewRequested event to actually be delivered to ScrollPresenter
                // while the target is still Collapsed (IdleSynchronizer.Wait alone can return before
                // CXcpDispatcher drains the queued WM_SCRIPT_CALL_BACK behind WM_INTERNAL_TICK).
                WaitForEvent("Waiting for (1) ScrollPresenter.BringIntoViewRequested event", bringIntoViewRequestedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        Verify.AreEqual(1, bringIntoViewRequestedCount, "(1) BringIntoViewRequested reached ScrollPresenter while target was collapsed");
                        Verify.AreEqual(0, bringingIntoViewCount, "(1) A collapsed target raises no BringingIntoView event");
                        Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "(1) The view does not move for a collapsed target");

                        Log.Comment("(2) StartBringIntoView on a visible target inside a Collapsed ScrollPresenter.Content.");
                        target.Visibility = Visibility.Visible;
                        content.Visibility = Visibility.Collapsed;
                        scrollPresenter.UpdateLayout();
                        bringIntoViewRequestedEvent.Reset();
                        target.StartBringIntoView(new BringIntoViewOptions() { AnimationDesired = false });
                    }
                    catch (Exception e)
                    {
                        Verify.Fail("Unexpected exception on the UI thread: " + e);
                    }
                });
                WaitForEvent("Waiting for (2) ScrollPresenter.BringIntoViewRequested event", bringIntoViewRequestedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        Verify.AreEqual(2, bringIntoViewRequestedCount, "(2) BringIntoViewRequested reached ScrollPresenter while content was collapsed");
                        Verify.AreEqual(0, bringingIntoViewCount, "(2) A target inside collapsed content raises no BringingIntoView event");
                        Verify.AreEqual(0.0, scrollPresenter.VerticalOffset, "(2) The view does not move for a target inside collapsed content");

                        Log.Comment("(3) StartBringIntoView on the visible target with visible content.");
                        content.Visibility = Visibility.Visible;
                        scrollPresenter.UpdateLayout();
                        bringIntoViewRequestedEvent.Reset();
                        scrollPresenterViewChangedEvent.Reset();
                        target.StartBringIntoView(new BringIntoViewOptions() { AnimationDesired = false });
                    }
                    catch (Exception e)
                    {
                        Verify.Fail("Unexpected exception on the UI thread: " + e);
                    }
                });

                // BringingIntoView is raised asynchronously after StartBringIntoView returns and before the view starts to move, so
                // it is counted once both BringIntoViewRequested and ViewChanged of (3) arrived.
                WaitForEvent("Waiting for (3) ScrollPresenter.BringIntoViewRequested event", bringIntoViewRequestedEvent);
                WaitForEvent("Waiting for ScrollPresenter.ViewChanged event", scrollPresenterViewChangedEvent);
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        Log.Comment("Final view - VerticalOffset={0}", scrollPresenter.VerticalOffset);
                        Verify.AreEqual(3, bringIntoViewRequestedCount, "(3) All three BringIntoViewRequested events reached ScrollPresenter");
                        Verify.AreEqual(1, bringingIntoViewCount, "(3) Exactly one BringingIntoView event in total");
                        Verify.AreEqual(1083.0, scrollPresenter.VerticalOffset, "(3) The visible target is brought into view");
                        Verify.AreEqual(0.0, scrollPresenter.HorizontalOffset, "(3) The horizontal offset does not change");
                        Rect bounds = target.TransformToVisual(scrollPresenter).TransformBounds(
                            new Rect(0, 0, target.ActualWidth, target.ActualHeight));
                        Verify.IsTrue(bounds.Top >= -0.5 && bounds.Bottom <= scrollPresenter.ActualHeight + 0.5,
                            $"(3) The target ({bounds.Top}..{bounds.Bottom}) is inside the viewport (0..{scrollPresenter.ActualHeight})");
                    }
                    catch (Exception e)
                    {
                        Verify.Fail("Unexpected exception on the UI thread: " + e);
                    }
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (scrollPresenter != null)
                    {
                        scrollPresenter.RemoveHandler(UIElement.BringIntoViewRequestedEvent, bringIntoViewRequestedHandler);
                        scrollPresenter.BringingIntoView -= bringingIntoViewHandler;
                        scrollPresenter.ViewChanged -= viewChangedHandler;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
            }
        }
    }
}
