// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using System;
using System.Collections.Generic;
using System.Globalization;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.NavigationView41BTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class NavigationView41BPaneLayoutTests : ApiTestBase
    {
        [TestMethod]
        public void PaneModeRoundTripKeepsSelectionAndContent()
        {
            var states = new List<(NavigationViewDisplayMode Mode, bool NavOpen, bool SplitOpen, bool SelectedItemMatches,
                bool ItemSelected, bool ContentMatches, string Article, bool ArticlePresented, bool ArticleHit,
                bool DestinationRealized, bool DestinationInViewport)>();
            ObservePaneModeRoundTrip(states);
            Verify.AreEqual(3, states.Count, "Observe the initial, minimal and restored states.");
            if (states.Count != 3)
            {
                return;
            }
            Verify.AreEqual(NavigationViewDisplayMode.Expanded, states[0].Mode);
            Verify.IsTrue(states[0].NavOpen);
            Verify.IsTrue(states[0].DestinationRealized, "The initial open menu must realize the exact selected destination.");
            Verify.IsTrue(states[0].DestinationInViewport, "The entire selected destination must fit in the initial menu viewport, within one physical pixel of edge rounding.");
            Verify.AreEqual(NavigationViewDisplayMode.Minimal, states[1].Mode);
            Verify.IsFalse(states[1].NavOpen, "Entering LeftMinimal should close the open pane.");
            Verify.IsFalse(states[1].SplitOpen);
            Verify.AreEqual(NavigationViewDisplayMode.Expanded, states[2].Mode);
            Verify.IsTrue(states[2].NavOpen, "Entering Left from LeftMinimal should reopen the pane.");
            Verify.IsTrue(states[2].SplitOpen);
            Verify.IsTrue(states[2].DestinationRealized, "The reopened menu must realize the same selected destination.");
            Verify.IsTrue(states[2].DestinationInViewport, "The entire selected destination must fit in the reopened menu viewport, within one physical pixel of edge rounding.");
            for (int i = 0; i < states.Count; i++)
            {
                Verify.IsTrue(states[i].ArticlePresented, "The article must be attached, visible and arranged in the live content region in " +
                    states[i].Mode + ".");
                Verify.IsTrue(states[i].ArticleHit, "The article interior must be hit-testable through the SplitView clip in " +
                    states[i].Mode + ".");
                Verify.IsTrue(states[i].SelectedItemMatches, "The destination must remain SelectedItem in " + states[i].Mode + ".");
                Verify.IsTrue(states[i].ItemSelected, "The destination container must be selected in " + states[i].Mode + ".");
                Verify.IsTrue(states[i].ContentMatches);
            }
            Verify.AreEqual("Current article", states[2].Article);
        }

        private void ObservePaneModeRoundTrip(List<(NavigationViewDisplayMode Mode, bool NavOpen, bool SplitOpen, bool SelectedItemMatches,
            bool ItemSelected, bool ContentMatches, string Article, bool ArticlePresented, bool ArticleHit,
            bool DestinationRealized, bool DestinationInViewport)> states)
        {
            NavigationView nav = null;
            NavigationViewItem destination = null;
            Border article = null;
            TextBlock body = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    nav = CreateLeftNavigation();
                    nav.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftCompact;
                    nav.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                    destination = new NavigationViewItem { Content = "Selected destination" };
                    body = new TextBlock { Text = "Current article" };
                    article = new Border
                    {
                        // This visible backing fits the article label instead of filling the pane.
                        Background = new SolidColorBrush(global::Windows.UI.Color.FromArgb(255, 0, 75, 120)),
                        HorizontalAlignment = HorizontalAlignment.Left,
                        VerticalAlignment = VerticalAlignment.Top,
                        Margin = new Thickness(12),
                        Child = body
                    };
                    body.Foreground = new SolidColorBrush(global::Windows.UI.Color.FromArgb(255, 255, 255, 255));
                    nav.MenuItems.Add(destination);
                    nav.SelectedItem = destination;
                    nav.Content = article;
                    Content = nav;
                    nav.UpdateLayout();
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    CapturePaneMode(nav, destination, article, body, states);
                    nav.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal;
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    CapturePaneMode(nav, destination, article, body, states);
                    nav.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => CapturePaneMode(nav, destination, article, body, states));
                VerifyPaneModeChangeWhileHidden(nav, destination, article, body);
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        private static void VerifyPaneModeChangeWhileHidden(
            NavigationView nav, NavigationViewItem destination, Border article, TextBlock body)
        {
            RunOnUIThread.Execute(() =>
            {
                nav.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal;
                nav.IsPaneVisible = false;
            });
            IdleSynchronizer.Wait();

            SplitView split = null;
            FrameworkElement pane = null;
            RunOnUIThread.Execute(() =>
            {
                split = VisualTreeUtils.FindVisualChildByName(nav, "RootSplitView") as SplitView;
                pane = split?.Pane as FrameworkElement;
                Verify.IsNotNull(pane, "The loaded fixture must have an actual pane to hide.");
                if (pane == null)
                {
                    return;
                }

                Verify.AreEqual(NavigationViewDisplayMode.Minimal, nav.DisplayMode);
                Verify.IsFalse(nav.IsPaneOpen, "Start the hidden transition with the pane logically closed.");
                Verify.IsFalse(split.IsPaneOpen, "The actual split pane must also be closed.");
                VerifyPanePresentation(nav, split, pane, destination, article, body, visible: false);

                // The runtime mode switch requests expansion independently of whether the pane is shown.
                // Observe the logical change before restoring visibility, which can open the pane itself.
                var openChanges = new List<bool>();
                long callback = nav.RegisterPropertyChangedCallback(NavigationView.IsPaneOpenProperty,
                    (_, _) => openChanges.Add(nav.IsPaneOpen));
                try
                {
                    nav.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                    Verify.AreEqual(NavigationViewDisplayMode.Expanded, nav.DisplayMode);
                    Verify.IsFalse(nav.IsPaneVisible, "The mode setter must not show the hidden pane.");
                    Verify.IsTrue(nav.IsPaneOpen, "The runtime LeftMinimal to Left switch must open the pane logically before it is shown.");
                    Verify.AreEqual(1, openChanges.Count, "The mode setter must report the single logical opening.");
                    if (openChanges.Count == 1)
                    {
                        Verify.IsTrue(openChanges[0], "The property observer must see the open state during the mode change.");
                    }
                }
                finally
                {
                    nav.UnregisterPropertyChangedCallback(NavigationView.IsPaneOpenProperty, callback);
                }
            });
            if (pane == null)
            {
                return;
            }

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(nav.IsPaneOpen, "The logical opening must survive layout while the pane stays hidden.");
                VerifyPanePresentation(nav, split, pane, destination, article, body, visible: false);
                nav.IsPaneVisible = true;
            });
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(NavigationViewDisplayMode.Expanded, nav.DisplayMode);
                Verify.IsTrue(nav.IsPaneOpen, "Showing the pane must retain the logical open state.");
                Verify.IsTrue(split.IsPaneOpen, "The shown split pane must present the open state.");
                VerifyPanePresentation(nav, split, pane, destination, article, body, visible: true);
                Verify.IsTrue(IsVisibleDescendant(destination, pane),
                    "Showing the pane must restore presentation of the same selected destination.");
            });
        }

        private static void VerifyPanePresentation(NavigationView nav, SplitView split, FrameworkElement pane,
            NavigationViewItem destination, Border article, TextBlock body, bool visible)
        {
            Verify.AreEqual(visible, nav.IsPaneVisible);
            Verify.AreEqual(visible ? Visibility.Visible : Visibility.Collapsed, pane.Visibility,
                "The actual pane must follow the independent visibility setting.");
            Verify.AreEqual(1, nav.MenuItems.Count, "Pane transitions must not add or remove destinations.");
            Verify.AreEqual(destination, nav.SelectedItem);
            Verify.IsTrue(destination.IsSelected);
            Verify.AreEqual(article, nav.Content);
            Verify.AreEqual(body, article.Child);
            Verify.AreEqual("Current article", body.Text);
            Verify.IsTrue(IsArticleHit(nav, split, article), "The same article must remain visible and hit-testable.");
        }

        private static void CapturePaneMode(NavigationView nav, NavigationViewItem destination, Border article, TextBlock body,
            List<(NavigationViewDisplayMode Mode, bool NavOpen, bool SplitOpen, bool SelectedItemMatches,
                bool ItemSelected, bool ContentMatches, string Article, bool ArticlePresented, bool ArticleHit,
                bool DestinationRealized, bool DestinationInViewport)> states)
        {
            var split = VisualTreeUtils.FindVisualChildByName(nav, "RootSplitView") as SplitView;
            Verify.IsNotNull(split, "The live NavigationView template must expose its split pane.");
            if (split == null)
            {
                return;
            }
            var region = split.Content as FrameworkElement;
            bool presented = false;
            if (IsVisibleDescendant(body, region) && IsVisibleDescendant(region, nav) &&
                region.ActualWidth > 0 && region.ActualHeight > 0)
            {
                var bounds = GetBoundsRelativeTo(body, region);
                presented = bounds.Width > 0 && bounds.Height > 0 &&
                    bounds.Right > 0 && bounds.Bottom > 0 && bounds.Left < region.ActualWidth && bounds.Top < region.ActualHeight;
            }
            bool destinationRealized = false;
            bool destinationInViewport = false;
            if (nav.IsPaneOpen && split.IsPaneOpen)
            {
                var host = VisualTreeUtils.FindVisualChildByName(nav, "MenuItemsHost") as ItemsRepeater;
                var live = nav.ContainerFromMenuItem(destination) as NavigationViewItem;
                if (live == destination && IsVisibleDescendant(live, host))
                {
                    var index = host.GetElementIndex(live);
                    if (index >= 0 && host.TryGetElement(index) as NavigationViewItem == destination &&
                        nav.MenuItemFromContainer(live) as NavigationViewItem == destination)
                    {
                        destinationRealized = true;
                        var viewer = VisualTreeUtils.FindVisualChildByName(nav, "MenuItemsScrollViewer") as ScrollViewer;
                        var viewport = viewer == null ? null : VisualTreeUtils.FindVisualChildByType<ScrollContentPresenter>(viewer);
                        if (IsVisibleDescendant(host, viewport) && IsVisibleDescendant(viewport, viewer) &&
                            IsVisibleDescendant(viewer, split) && IsVisibleDescendant(split, nav))
                        {
                            var bounds = GetBoundsRelativeTo(live, viewport);
                            double width = Math.Min(viewer.ViewportWidth, viewport.ActualWidth);
                            double height = Math.Min(viewer.ViewportHeight, viewport.ActualHeight);
                            double tolerance = GetLayoutRoundingTolerance(viewport);
                            destinationInViewport = double.IsFinite(tolerance) && FitsWithin(bounds, width, height, tolerance) &&
                                bounds.Right > 0 && bounds.Bottom > 0 &&
                                bounds.Left < width && bounds.Top < height;
                        }
                    }
                }
            }
            states.Add((nav.DisplayMode, nav.IsPaneOpen, split.IsPaneOpen, Equals(destination, nav.SelectedItem),
                destination.IsSelected, article == nav.Content as Border && body == article.Child as TextBlock,
                body.Text, presented, presented && IsArticleHit(nav, split, article), destinationRealized, destinationInViewport));
        }

        private static bool IsArticleHit(NavigationView nav, SplitView split, Border article)
        {
            var root = article.XamlRoot;
            if (root == null || !IsVisibleDescendant(article, split) || article.ActualWidth <= 0 || article.ActualHeight <= 0)
            {
                return false;
            }

            // Probe the visible backing at the leading edge of the label itself,
            // inset from the content's rounded corner and below the separate header.
            var point = article.TransformToVisual(null).TransformPoint(
                new Point((float)(Math.Min(4, article.ActualWidth * 0.25)), (float)(article.ActualHeight * 0.5)));
            if (!(point.X > 0 && point.X < root.Size.Width && point.Y > 0 && point.Y < root.Size.Height))
            {
                return false;
            }

            // Use host coordinates and start above the SplitView so its clip applies.
            // Check membership, not hit order: an overlay is not part of this contract.
            foreach (var hit in VisualTreeHelper.FindElementsInHostCoordinates(point, nav))
            {
                if (hit == article)
                {
                    return true;
                }
            }
            return false;
        }

        [TestMethod]
        public void ContentOnlyTemplateStillClosesAndReopensTheLogicalPane()
        {
            Exception failure = null;
            (bool NoSplitView, bool InitialOpen, bool MinimalOpen, bool RestoredOpen, bool ContentStaysPresented) state = default;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    try
                    {
                        var nav = CreateLeftNavigation();
                        nav.Template = (ControlTemplate)XamlReader.Load(@"
                            <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='NavigationView'>
                                <ContentPresenter Content='{TemplateBinding Content}'/>
                            </ControlTemplate>");
                        var article = new TextBlock { Text = "Current article" };
                        // The control's Loaded event can still be pending in this synchronous callback.
                        bool IsArticlePresented() => (nav.Content as TextBlock) == article && article.IsLoaded &&
                            article.ActualWidth > 0 && article.ActualHeight > 0 && HasVisibleVisualPath(article, nav);
                        nav.Content = article;
                        nav.IsPaneOpen = true;
                        Content = nav;
                        nav.UpdateLayout();
                        bool noSplitView = VisualTreeUtils.FindVisualChildByName(nav, "RootSplitView") == null;
                        bool initiallyPresented = IsArticlePresented();
                        bool initialOpen = nav.IsPaneOpen;
                        nav.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal;
                        nav.UpdateLayout();
                        bool minimalOpen = nav.IsPaneOpen;
                        bool presentedInMinimal = IsArticlePresented();
                        nav.PaneDisplayMode = NavigationViewPaneDisplayMode.Left;
                        nav.UpdateLayout();
                        state = (noSplitView, initialOpen, minimalOpen, nav.IsPaneOpen,
                            initiallyPresented && presentedInMinimal && IsArticlePresented());
                    }
                    finally
                    {
                        Content = null;
                    }
                }
                catch (Exception ex)
                {
                    failure = ex;
                }
            });

            Verify.IsNull(failure, "A content-only template must support pane mode changes without a SplitView.");
            Verify.IsTrue(state.NoSplitView, "The applied content-only template must not provide a RootSplitView part.");
            Verify.IsTrue(state.InitialOpen, "The fixture must start with the logical pane open.");
            Verify.IsFalse(state.MinimalOpen, "Switching to LeftMinimal must close the logical pane.");
            Verify.IsTrue(state.RestoredOpen, "Switching back to Left must reopen the logical pane.");
            Verify.IsTrue(state.ContentStaysPresented, "Pane mode changes must leave the same article visible and arranged.");
        }

        [TestMethod]
        public void LegacyOverlayPaneTitleLeavesRoomForVisibleBackButton()
        {
            var observed = new List<(Visibility BackVisibility, double BackRight, double BackWidth, double TitleLeft,
                double TitleWidth, double Tolerance, string Title)>();
            Exception failure = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    foreach (var backVisibility in new[] { NavigationViewBackButtonVisible.Collapsed, NavigationViewBackButtonVisible.Visible })
                    {
                        try
                        {
                            var nav = CreateLeftNavigation();
                            nav.PaneDisplayMode = NavigationViewPaneDisplayMode.LeftMinimal;
                            nav.IsPaneOpen = false;
                            nav.IsBackButtonVisible = backVisibility;
                            nav.PaneTitle = "Destinations";
                            nav.Template = (ControlTemplate)XamlReader.Load(@"
                                <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                                 xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                                 TargetType='NavigationView'>
                                    <SplitView x:Name='RootSplitView'>
                                        <Grid>
                                            <Button x:Name='NavigationViewBackButton' Content='Back' Width='40'
                                                    HorizontalAlignment='Left' VerticalAlignment='Top'/>
                                            <TextBlock x:Name='PaneTitleTextBlock' Text='{TemplateBinding PaneTitle}'
                                                       HorizontalAlignment='Left' VerticalAlignment='Top'/>
                                        </Grid>
                                    </SplitView>
                                </ControlTemplate>");
                            Content = nav;
                            nav.UpdateLayout();
                            var split = VisualTreeUtils.FindVisualChildByName(nav, "RootSplitView") as SplitView;
                            var back = VisualTreeUtils.FindVisualChildByName(nav, "NavigationViewBackButton") as Button;
                            var title = VisualTreeUtils.FindVisualChildByName(nav, "PaneTitleTextBlock") as TextBlock;
                            if (split?.DisplayMode != SplitViewDisplayMode.Overlay || back == null || title == null)
                            {
                                return;
                            }
                            Rect backBounds = back.Visibility == Visibility.Visible ? GetBoundsRelativeTo(back, nav) : default;
                            Rect titleBounds = GetBoundsRelativeTo(title, nav);
                            observed.Add((back.Visibility, backBounds.Right, backBounds.Width, titleBounds.Left,
                                titleBounds.Width, GetLayoutRoundingTolerance(title), title.Text));
                        }
                        finally
                        {
                            Content = null;
                        }
                    }
                }
                catch (Exception ex)
                {
                    failure = ex;
                }
            });

            Verify.IsNull(failure, "Legacy overlay templates must lay out without throwing.");
            Verify.AreEqual(2, observed.Count, "Both legacy overlay templates must arrange a back button and title.");
            if (observed.Count != 2)
            {
                return;
            }
            Verify.AreEqual(Visibility.Collapsed, observed[0].BackVisibility);
            Verify.AreEqual(Visibility.Visible, observed[1].BackVisibility);
            foreach (var layout in observed)
            {
                Verify.AreEqual("Destinations", layout.Title);
                Verify.IsGreaterThan(layout.TitleWidth, 0.0, "The title must remain readable in both layouts.");
            }
            Verify.IsGreaterThan(observed[1].BackRight, 0.0, "The visible back button must occupy space.");
            Verify.IsGreaterThan(observed[1].TitleLeft, observed[0].TitleLeft, "The title must make room for the visible back button.");
            Verify.IsGreaterThanOrEqual(observed[1].TitleLeft, observed[1].BackRight, "The arranged title must not overlap the back button.");
            Verify.IsGreaterThan(observed[1].BackWidth, 0.0, "A visible back button must have an arranged width.");
            double shift = observed[1].TitleLeft - observed[0].TitleLeft;
            const double geometryPrecisionInPixels = 0.0001;
            double shiftErrorInPixels = Math.Abs(shift - observed[1].BackWidth) / observed[1].Tolerance;
            Verify.IsTrue(shiftErrorInPixels <= 1.0 + geometryPrecisionInPixels,
                "The title must shift by the full arranged back button width, within one physical pixel.");
        }

        [TestMethod]
        public void CustomPaneWithoutMenuRepeaterAllocatesSpaceForContentAndFooter()
        {
            var observed = new List<(double RowHeight, double MenuLimit, double FooterLimit, double FooterRepeaterHeight,
                string FooterItem, bool FooterLoaded, double MenuViewportHeight, double MenuScrollableHeight, bool HasSelection,
                FooterPresentation PresentedFooter)>();
            var scrolled = new List<(bool RequestAccepted, double InitialOffset, double FinalOffset, double ScrollableHeight,
                bool ReachedLastFooterItem, FooterPresentation PresentedLastItem, double MenuViewportHeight, double MenuOffset, bool HasSelection)>();
            ObserveCustomPaneAllocation(observed, scrolled);
            Verify.AreEqual(3, observed.Count, "Observe an app-supplied footer, a short repeater, and an oversized repeater.");
            if (observed.Count != 3)
            {
                return;
            }
            var contentFooter = observed[0];
            var repeaterFooter = observed[1];
            var oversizedFooter = observed[2];
            foreach (var pane in observed)
            {
                Verify.IsTrue(double.IsFinite(pane.PresentedFooter.LayoutTolerance) && pane.PresentedFooter.LayoutTolerance > 0,
                    "An attached pane must expose a finite layout rounding tolerance.");
                Verify.IsTrue(Math.Abs(pane.RowHeight - 300.0) <= pane.PresentedFooter.LayoutTolerance,
                    "The custom pane is arranged at its finite height within one physical pixel.");
                Verify.IsGreaterThan(pane.MenuViewportHeight, 0.0);
                Verify.IsGreaterThan(pane.MenuScrollableHeight, 0.0, "The article must still scroll.");
                Verify.IsFalse(pane.HasSelection, "Custom pane layout must not change selection.");
                Verify.IsGreaterThan(pane.PresentedFooter.ViewportWidth, 0.0, "The footer needs a visible horizontal viewport.");
                Verify.IsGreaterThan(pane.PresentedFooter.ViewportHeight, 0.0, "The footer needs a visible vertical viewport.");
                Verify.IsTrue(pane.PresentedFooter.FitsInViewport, "The actual footer element must fit in the scroll viewport.");
                Verify.IsTrue(pane.PresentedFooter.FitsInPane, "The arranged footer must also fit within the finite pane.");
            }
            Verify.AreEqual(contentFooter.RowHeight / 2, contentFooter.MenuLimit,
                "Without a footer repeater, use a fair fallback for the menu region.");
            Verify.AreEqual(contentFooter.RowHeight / 2, contentFooter.FooterLimit,
                "Both regions must share the same fallback limit.");
            Verify.IsTrue(contentFooter.FooterLoaded, "The app's custom footer must remain in the live template.");
            Verify.IsGreaterThan(repeaterFooter.FooterRepeaterHeight, 0.0);
            Verify.IsLessThan(repeaterFooter.FooterRepeaterHeight, repeaterFooter.RowHeight);
            Verify.IsTrue(repeaterFooter.MenuLimit > 0 && repeaterFooter.MenuLimit < repeaterFooter.RowHeight,
                "The short footer must leave the menu a positive height below the full pane height.");
            double expectedResidual = repeaterFooter.RowHeight - repeaterFooter.FooterRepeaterHeight;
            // MaxHeight stores a float but exposes it as a double.
            Verify.AreEqual((double)(float)expectedResidual, repeaterFooter.MenuLimit,
                "The stored menu limit must equal the independently measured residual rounded to float precision.");
            Verify.AreEqual("Profile", repeaterFooter.FooterItem);
            Verify.AreEqual("Profile", oversizedFooter.FooterItem, "The leading footer item starts visible.");
            Verify.IsGreaterThan(oversizedFooter.FooterRepeaterHeight, oversizedFooter.RowHeight,
                "The arranged repeater must exceed the finite pane to exercise the guarded fallback.");
            Verify.AreEqual(oversizedFooter.RowHeight / 2, oversizedFooter.MenuLimit, "The oversized footer must leave the menu a usable share.");
            Verify.AreEqual(oversizedFooter.RowHeight / 2, oversizedFooter.FooterLimit, "The oversized footer viewport must be bounded.");
            double layoutTolerance = oversizedFooter.PresentedFooter.LayoutTolerance;
            Verify.IsTrue(oversizedFooter.MenuViewportHeight <= oversizedFooter.MenuLimit + layoutTolerance,
                "The arranged article viewport must fit within the allocated menu limit, allowing one physical pixel of rounding.");
            Verify.IsTrue(oversizedFooter.PresentedFooter.ViewportHeight <= oversizedFooter.FooterLimit + layoutTolerance,
                "The arranged footer viewport must fit within the allocated footer limit, allowing one physical pixel of rounding.");
            Verify.AreEqual(1, scrolled.Count, "Only the oversized variant needs an end-of-footer observation.");
            if (scrolled.Count != 1)
            {
                return;
            }
            var bottom = scrolled[0];
            Verify.AreEqual(0.0, bottom.InitialOffset, "The footer should start at the leading item.");
            Verify.IsGreaterThan(bottom.ScrollableHeight, 0.0, "The bounded footer must remain scrollable.");
            Verify.IsTrue(bottom.RequestAccepted, "The footer must accept a scroll to its last item.");
            Verify.AreEqual(bottom.ScrollableHeight, bottom.FinalOffset, "The footer must reach the end of its scroll range.");
            Verify.IsTrue(bottom.ReachedLastFooterItem, "The last source item must be the realized destination.");
            Verify.IsTrue(bottom.PresentedLastItem.FitsInViewport, "The last item must fit in the scrolled footer viewport.");
            Verify.IsTrue(bottom.PresentedLastItem.FitsInPane, "The last item must remain within the finite pane.");
            Verify.AreEqual(oversizedFooter.MenuViewportHeight, bottom.MenuViewportHeight, "Scrolling the footer must leave the menu viewport usable and unchanged.");
            Verify.AreEqual(0.0, bottom.MenuOffset, "Scrolling the footer must not scroll the article.");
            Verify.IsFalse(bottom.HasSelection, "Scrolling the footer must not select a menu item.");
        }

        private void ObserveCustomPaneAllocation(List<(double RowHeight, double MenuLimit, double FooterLimit, double FooterRepeaterHeight,
            string FooterItem, bool FooterLoaded, double MenuViewportHeight, double MenuScrollableHeight, bool HasSelection,
            FooterPresentation PresentedFooter)> observed,
            List<(bool RequestAccepted, double InitialOffset, double FinalOffset, double ScrollableHeight,
                bool ReachedLastFooterItem, FooterPresentation PresentedLastItem, double MenuViewportHeight, double MenuOffset, bool HasSelection)> scrolled)
        {
            foreach (int footerItemCount in new[] { 0, 1, 8 })
            {
                NavigationView nav = null;
                TextBlock footerText = null;
                ScrollViewer menu = null;
                ScrollViewer footer = null;
                Grid grid = null;
                ItemsRepeater repeater = null;
                NavigationViewItem lastFooterItem = null;
                double initialOffset = 0;
                bool scrollAccepted = false;
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        nav = CreateLeftNavigation();
                        nav.Height = 300;
                        var footerHost = footerItemCount > 0
                            ? "<controls:ItemsRepeater x:Name='FooterMenuItemsHost'/>"
                            : "<ContentPresenter Content='{TemplateBinding PaneFooter}'/>";
                        nav.Template = (ControlTemplate)XamlReader.Load(@"
                            <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                             xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                             xmlns:controls='using:Microsoft.UI.Xaml.Controls' TargetType='NavigationView'>
                                <Grid x:Name='RootGrid'>
                                    <Grid.RowDefinitions>
                                        <RowDefinition x:Name='ItemsContainerRow' Height='*'/>
                                    </Grid.RowDefinitions>
                                    <StackPanel>
                                        <ScrollViewer x:Name='MenuItemsScrollViewer' VerticalScrollBarVisibility='Auto'>
                                            <ContentPresenter Content='{TemplateBinding Content}'/>
                                        </ScrollViewer>
                                        <ScrollViewer x:Name='FooterItemsScrollViewer' VerticalScrollBarVisibility='Auto'>
                                            " + footerHost + @"
                                        </ScrollViewer>
                                    </StackPanel>
                                </Grid>
                            </ControlTemplate>");
                        nav.Content = new Border { Height = 450, Child = new TextBlock { Text = "Scrollable article" } };
                        for (int i = 0; i < footerItemCount; i++)
                        {
                            lastFooterItem = new NavigationViewItem { Content = i == 0 ? "Profile" : "Footer destination " + i.ToString(CultureInfo.InvariantCulture) };
                            if (footerItemCount > 1)
                            {
                                lastFooterItem.Height = 64;
                            }
                            nav.FooterMenuItems.Add(lastFooterItem);
                        }
                        footerText = new TextBlock { Text = "App footer", Height = 40 };
                        nav.PaneFooter = footerText;
                        Content = nav;
                        nav.UpdateLayout();
                    });
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        grid = VisualTreeUtils.FindVisualChildByName(nav, "RootGrid") as Grid;
                        menu = VisualTreeUtils.FindVisualChildByName(nav, "MenuItemsScrollViewer") as ScrollViewer;
                        footer = VisualTreeUtils.FindVisualChildByName(nav, "FooterItemsScrollViewer") as ScrollViewer;
                        Verify.IsTrue(grid != null && grid.RowDefinitions.Count == 1 && menu != null && footer != null,
                            "The custom template must expose its arranged row and both scroll viewers.");
                        if (grid == null || grid.RowDefinitions.Count != 1 || menu == null || footer == null)
                        {
                            return;
                        }
                        var rowHeight = grid.RowDefinitions[0].ActualHeight;
                        double repeaterHeight = 0;
                        string footerItem = null;
                        FrameworkElement actualFooter = footerText;
                        if (footerItemCount > 0)
                        {
                            repeater = VisualTreeUtils.FindVisualChildByName(nav, "FooterMenuItemsHost") as ItemsRepeater;
                            Verify.IsNotNull(repeater, "The repeater template must expose its footer items host.");
                            if (repeater == null)
                            {
                                return;
                            }
                            repeaterHeight = repeater.ActualHeight;
                            var profile = repeater.TryGetElement(0) as NavigationViewItem;
                            Verify.IsNotNull(profile, "The profile footer must be realized.");
                            footerItem = profile?.Content as string;
                            actualFooter = profile;
                        }
                        observed.Add((rowHeight, menu.MaxHeight, footer.MaxHeight, repeaterHeight, footerItem,
                            footerText.IsLoaded, menu.ViewportHeight, menu.ScrollableHeight, nav.SelectedItem != null,
                            CaptureFooterPresentation(actualFooter, footer, grid, rowHeight)));
                        if (footerItemCount > 1)
                        {
                            initialOffset = footer.VerticalOffset;
                            scrollAccepted = ScrollFooterToEnd(footer);
                        }
                    });
                    if (footerItemCount > 1 && repeater is not null)
                    {
                        IdleSynchronizer.Wait();
                        RunOnUIThread.Execute(() =>
                        {
                            var last = repeater.TryGetElement(footerItemCount - 1) as NavigationViewItem;
                            scrolled.Add((scrollAccepted, initialOffset, footer.VerticalOffset, footer.ScrollableHeight,
                                last == lastFooterItem, CaptureFooterPresentation(last, footer, grid, grid.RowDefinitions[0].ActualHeight),
                                menu.ViewportHeight, menu.VerticalOffset, nav.SelectedItem != null));
                        });
                    }
                }
                finally
                {
                    RunOnUIThread.Execute(() => Content = null);
                }
            }
        }

        private static bool ScrollFooterToEnd(ScrollViewer footer) =>
            footer.ChangeView(null, footer.ScrollableHeight, null, disableAnimation: true);

        [TestMethod]
        public void CustomPaneWithoutFooterBorderKeepsBothMenusVisible()
        {
            Exception failure = null;
            NavigationView nav = null;
            NavigationViewItem main = null;
            NavigationViewItem profile = null;
            (bool FooterFits, bool FooterMatches, bool MenuStartsVisible, double MenuRange) state = default;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    try
                    {
                        nav = CreateLeftNavigation();
                        nav.Height = 300;
                        nav.Template = (ControlTemplate)XamlReader.Load(@"
                            <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                             xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                             xmlns:controls='using:Microsoft.UI.Xaml.Controls' TargetType='NavigationView'>
                                <Grid x:Name='RootGrid'>
                                    <Grid.RowDefinitions>
                                        <RowDefinition x:Name='ItemsContainerRow' Height='*'/>
                                    </Grid.RowDefinitions>
                                    <StackPanel x:Name='ItemsContainerGrid'>
                                        <ScrollViewer x:Name='MenuItemsScrollViewer' VerticalScrollBarVisibility='Auto'>
                                            <controls:ItemsRepeater x:Name='MenuItemsHost'/>
                                        </ScrollViewer>
                                        <ScrollViewer x:Name='FooterItemsScrollViewer' VerticalScrollBarVisibility='Auto'>
                                            <controls:ItemsRepeater x:Name='FooterMenuItemsHost'/>
                                        </ScrollViewer>
                                    </StackPanel>
                                </Grid>
                            </ControlTemplate>");
                        main = new NavigationViewItem { Content = "First destination", Height = 180 };
                        nav.MenuItems.Add(main);
                        for (int i = 0; i < 5; i++)
                        {
                            nav.MenuItems.Add(new NavigationViewItem { Content = "Destination " + i.ToString(CultureInfo.InvariantCulture), Height = 64 });
                        }
                        profile = new NavigationViewItem { Content = "Profile", Height = 48 };
                        nav.FooterMenuItems.Add(profile);
                        Content = nav;
                        nav.UpdateLayout();
                    }
                    catch (Exception ex)
                    {
                        failure = ex;
                    }
                });
                if (failure == null)
                {
                    IdleSynchronizer.Wait();
                    RunOnUIThread.Execute(() =>
                    {
                        try
                        {
                            var pane = VisualTreeUtils.FindVisualChildByName(nav, "RootGrid") as Grid;
                            var menu = VisualTreeUtils.FindVisualChildByName(nav, "MenuItemsScrollViewer") as ScrollViewer;
                            var footer = VisualTreeUtils.FindVisualChildByName(nav, "FooterItemsScrollViewer") as ScrollViewer;
                            if (pane != null && menu != null && footer != null &&
                                (nav.ContainerFromMenuItem(main) as NavigationViewItem) == main)
                            {
                                var footerVisibility = CaptureFooterPresentation(profile, footer, pane, pane.ActualHeight);
                                var menuVisibility = CaptureFooterPresentation(main, menu, pane, pane.ActualHeight);
                                state = (footerVisibility.FitsInPane && footerVisibility.FitsInViewport,
                                    (nav.ContainerFromMenuItem(profile) as NavigationViewItem) == profile,
                                    menuVisibility.FitsInViewport, menu.ScrollableHeight);
                            }
                        }
                        catch (Exception ex)
                        {
                            failure = ex;
                        }
                    });
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }

            Verify.IsNull(failure, "A finite pane with no optional footer border must still arrange both menus.");
            Verify.IsTrue(state.FooterMatches, "The displayed profile must be the footer menu item.");
            Verify.IsTrue(state.FooterFits, "The entire short footer item must be visible within the pane.");
            Verify.IsTrue(state.MenuStartsVisible, "The first menu item must be visible above the footer.");
            Verify.IsGreaterThan(state.MenuRange, 0.0, "The remaining long menu must be scrollable instead of clipping the footer.");
        }

        private sealed class FooterPresentation
        {
            public FooterPresentation(double viewportWidth, double viewportHeight, double layoutTolerance, bool fitsInViewport, bool fitsInPane)
            {
                ViewportWidth = viewportWidth;
                ViewportHeight = viewportHeight;
                LayoutTolerance = layoutTolerance;
                FitsInViewport = fitsInViewport;
                FitsInPane = fitsInPane;
            }

            public double ViewportWidth { get; }
            public double ViewportHeight { get; }
            public double LayoutTolerance { get; }
            public bool FitsInViewport { get; }
            public bool FitsInPane { get; }
        }

        private static FooterPresentation CaptureFooterPresentation(FrameworkElement element, ScrollViewer footer, FrameworkElement pane,
            double rowHeight)
        {
            // The public viewport size describes the scrollable region. The
            // presenter gives its actual arranged origin, inset from the viewer.
            var viewport = VisualTreeUtils.FindVisualChildByType<ScrollContentPresenter>(footer);
            var width = Math.Min(footer.ViewportWidth, viewport?.ActualWidth ?? 0);
            var height = Math.Min(footer.ViewportHeight, viewport?.ActualHeight ?? 0);
            var tolerance = GetLayoutRoundingTolerance(pane);
            if (!IsVisibleDescendant(element, viewport) || !IsVisibleDescendant(viewport, pane))
            {
                return new FooterPresentation(width, height, tolerance, false, false);
            }
            return new FooterPresentation(width, height, tolerance,
                FitsWithin(GetBoundsRelativeTo(element, viewport), width, height, tolerance),
                FitsWithin(GetBoundsRelativeTo(element, pane), pane.ActualWidth, rowHeight, tolerance));
        }

        private static bool IsVisibleDescendant(FrameworkElement element, FrameworkElement ancestor)
        {
            return element?.IsLoaded == true && ancestor?.IsLoaded == true && HasVisibleVisualPath(element, ancestor);
        }

        private static bool HasVisibleVisualPath(FrameworkElement element, FrameworkElement ancestor)
        {
            for (var current = (DependencyObject)element; current != null; current = VisualTreeHelper.GetParent(current))
            {
                if (current is UIElement visual && (visual.Visibility != Visibility.Visible || visual.Opacity <= 0))
                {
                    return false;
                }
                if (current == ancestor)
                {
                    return true;
                }
            }
            return false;
        }

        private static Rect GetBoundsRelativeTo(FrameworkElement element, FrameworkElement ancestor)
        {
            return element.TransformToVisual(ancestor).TransformBounds(new Rect(0, 0, (float)element.ActualWidth, (float)element.ActualHeight));
        }

        private static double GetLayoutRoundingTolerance(FrameworkElement element)
        {
            // Layout rounds edges in physical pixels; convert one pixel to DIPs.
            double scale = element.XamlRoot?.RasterizationScale ?? double.NaN;
            return double.IsFinite(scale) && scale > 0 ? 1.0 / scale : double.NaN;
        }

        private static bool FitsWithin(Rect bounds, double width, double height, double tolerance)
        {
            return width > 0 && height > 0 && bounds.Width > 0 && bounds.Height > 0 &&
                bounds.Left >= -tolerance && bounds.Top >= -tolerance &&
                bounds.Right <= width + tolerance && bounds.Bottom <= height + tolerance;
        }
    }
}
