// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
#if CSWINRT3_0
using WindowsRuntime.InteropServices;
#else
using System.Runtime.InteropServices.WindowsRuntime;
#endif
using System.Threading;
using System.Threading.Tasks;
using Common;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Hosting;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using Windows.Foundation;
using Windows.Graphics;
using Windows.Security.Cryptography;
using Windows.Storage.Streams;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using CoreInputDeviceTypes = global::Windows.UI.Core.CoreInputDeviceTypes;
using WinInk = global::Windows.UI.Input.Inking;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
#if CSWINRT3_0
    using ScrollPresenterObjectHandler = global::System.EventHandler<ScrollPresenter, object>;
#else
    using ScrollPresenterObjectHandler = global::Windows.Foundation.TypedEventHandler<ScrollPresenter, object>;
#endif

    // In-process tests for the InkCanvas attach/detach lifecycle and automation bounds that the existing tests do not
    // reach: a canvas that is moved between parents or windows, reloaded, and clipped in ways the peer has to account for.
    // The canvas draws through a composition visual that it attaches to its host window when it loads, so what these
    // tests observe is that the canvas stays loaded, attached to the right window, reports the right bounds and keeps
    // a working ink presenter through those transitions.
    [TestClass]
    public class InkCanvasCoverageTests : ApiTestBase
    {
        [TestMethod]
        public void InkCanvasMovedBetweenParentsInOneTickStaysAttachedAndReloads()
        {
            InkCanvas inkCanvas = null;
            Grid first = null;
            Grid second = null;
            var events = new List<string>();
            RoutedEventHandler onLoaded = (s, e) => events.Add("Loaded");
            RoutedEventHandler onUnloaded = (s, e) => events.Add("Unloaded");
            var loaded = new ManualResetEvent(false);
            RoutedEventHandler onFirstLoaded = (s, e) => loaded.Set();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    inkCanvas = new InkCanvas { Width = 200, Height = 100, HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
                    inkCanvas.InkPresenter.InputDeviceTypes = CoreInputDeviceTypes.Mouse | CoreInputDeviceTypes.Pen;
                    inkCanvas.Loaded += onFirstLoaded;
                    inkCanvas.Loaded += onLoaded;
                    inkCanvas.Unloaded += onUnloaded;

                    first = new Grid { Width = 300, Height = 150 };
                    second = new Grid { Width = 300, Height = 150 };
                    first.Children.Add(inkCanvas);

                    var root = new StackPanel();
                    root.Children.Add(first);
                    root.Children.Add(second);
                    Content = root;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(loaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the canvas to load in its first parent.");
                IdleSynchronizer.Wait();

                Rect firstBounds = default(Rect);
                double scale = 0;
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should be loaded in its first parent.");
                    firstBounds = FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle();
                    Verify.IsGreaterThan((double)firstBounds.Width, 0.0, "The loaded canvas should report bounds.");
                    VerifyHasChildVisual(inkCanvas, "The loaded canvas should host its ink visual in its first parent.");
                    scale = firstBounds.Width / 200.0;
                    inkCanvas.InkPresenter.StrokeContainer.AddStroke(CreateStroke(10, 10, 150, 10));
                    Verify.AreEqual(1, inkCanvas.InkPresenter.StrokeContainer.GetStrokes().Count, "The presenter should hold the added stroke.");
                    events.Clear();

                    // Detach from the first parent and attach to the second one in the same UI tick, before XAML can
                    // deliver any Unloaded in between.
                    first.Children.Remove(inkCanvas);
                    second.Children.Add(inkCanvas);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Events after the move: " + string.Join(",", events));
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should still be loaded after it moved to the second parent.");
                    Verify.AreSame(second, VisualTreeHelper.GetParent(inkCanvas), "The canvas should be a child of the second parent.");
                    VerifyHasChildVisual(inkCanvas, "The canvas should host its ink visual again after it moved to the second parent.");

                    var moved = FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle();
                    VerifyNear(firstBounds.Width, moved.Width, 1.0, "The canvas keeps its size when it moves.");
                    VerifyNear(firstBounds.Height, moved.Height, 1.0, "The canvas keeps its height when it moves.");
                    VerifyNear(firstBounds.Y + (150.0 * scale), moved.Y, 1.5, "The canvas should be reported one parent-height further down after the move.");

                    var presenter = inkCanvas.InkPresenter;
                    Verify.AreEqual(CoreInputDeviceTypes.Mouse | CoreInputDeviceTypes.Pen, presenter.InputDeviceTypes, "The presenter configuration survives the move.");
                    Verify.AreEqual(1, presenter.StrokeContainer.GetStrokes().Count, "The presenter keeps its strokes across the move.");
                    presenter.StrokeContainer.AddStroke(CreateStroke(10, 30, 150, 30));
                    Verify.AreEqual(2, presenter.StrokeContainer.GetStrokes().Count, "The presenter accepts strokes after the move.");

                    // Unload: the canvas leaves the tree, so it is not loaded any more and reports nothing on screen.
                    events.Clear();
                    second.Children.Remove(inkCanvas);
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Events after the removal: " + string.Join(",", events));
                    Verify.IsFalse(inkCanvas.IsLoaded, "The canvas should not be loaded after it left the tree.");
                    Verify.IsTrue(events.Contains("Unloaded"), "The canvas should have been unloaded after it left the tree.");
                    Verify.IsNull(ElementCompositionPreview.GetElementChildVisual(inkCanvas), "An unloaded canvas should no longer host its ink visual.");
                    Verify.AreEqual(2, inkCanvas.InkPresenter.StrokeContainer.GetStrokes().Count, "Detaching the canvas keeps its strokes.");

                    // Reload the same instance (the presenter and its subscriptions exist already).
                    events.Clear();
                    first.Children.Add(inkCanvas);
                    first.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Events after the reload: " + string.Join(",", events));
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should be loaded again after it re-entered the tree.");
                    VerifyHasChildVisual(inkCanvas, "The reloaded canvas should host its ink visual again (it re-attached to its window).");
                    var reloaded = FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle();
                    VerifyNear(firstBounds.X, reloaded.X, 1.5, "The reloaded canvas is back at its first position (x).");
                    VerifyNear(firstBounds.Y, reloaded.Y, 1.5, "The reloaded canvas is back at its first position (y).");
                    Verify.AreEqual(2, inkCanvas.InkPresenter.StrokeContainer.GetStrokes().Count, "The presenter keeps its strokes across the reload.");
                    inkCanvas.InkPresenter.StrokeContainer.AddStroke(CreateStroke(10, 50, 150, 50));
                    Verify.AreEqual(3, inkCanvas.InkPresenter.StrokeContainer.GetStrokes().Count, "The presenter accepts strokes after the reload.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (inkCanvas != null)
                    {
                        inkCanvas.Loaded -= onFirstLoaded;
                        inkCanvas.Loaded -= onLoaded;
                        inkCanvas.Unloaded -= onUnloaded;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();

                // The handlers that signal the event are unsubscribed and the UI thread is idle.
                loaded.Dispose();
            }
        }

        [TestMethod]
        public void InkCanvasMovedToAnotherWindowFollowsItsNewHost()
        {
            InkCanvas inkCanvas = null;
            Window window = null;
            Grid windowRoot = null;
            var windowLoaded = new AutoResetEvent(false);
            var canvasLoaded = new AutoResetEvent(false);
            RoutedEventHandler onWindowRootLoaded = (s, e) => windowLoaded.Set();
            RoutedEventHandler onCanvasLoaded = (s, e) => canvasLoaded.Set();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    inkCanvas = new InkCanvas();
                    inkCanvas.Loaded += onCanvasLoaded;
                    Content = inkCanvas;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the canvas to load in the main window.");
                IdleSynchronizer.Wait();

                XamlRoot mainRoot = null;
                RunOnUIThread.Execute(() =>
                {
                    mainRoot = inkCanvas.XamlRoot;
                    Verify.IsNotNull(mainRoot, "The loaded canvas should have a XamlRoot.");
                    Verify.IsGreaterThan((double)(FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle().Width), 0.0, "The canvas should report bounds in the main window.");
                    VerifyHasChildVisual(inkCanvas, "The canvas should host its ink visual in the main window.");

                    windowRoot = new Grid();
                    windowRoot.Loaded += onWindowRootLoaded;
                    window = new Window { Content = windowRoot };
                    window.Activate();
                });
                Verify.IsTrue(windowLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the second window's content to load.");
                IdleSynchronizer.Wait();

                // Move the canvas into the second window in one UI tick.
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreNotSame(mainRoot, windowRoot.XamlRoot, "The second window has its own XamlRoot.");
                    Content = null;
                    windowRoot.Children.Add(inkCanvas);
                });
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the canvas to load in the second window.");
                IdleSynchronizer.Wait();

                double widthBefore = 0;
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should be loaded in the second window.");
                    Verify.AreSame(windowRoot.XamlRoot, inkCanvas.XamlRoot, "The canvas should belong to the second window's XamlRoot.");
                    Verify.AreNotSame(mainRoot, inkCanvas.XamlRoot, "The canvas should have left the main window's XamlRoot.");
                    widthBefore = inkCanvas.ActualWidth;
                    Verify.IsGreaterThan(widthBefore, 0.0, "The canvas should fill the second window's content.");
                    var bounds = FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle();
                    Verify.IsGreaterThan((double)bounds.Width, 0.0, "The canvas should report bounds in the second window.");
                    VerifyHasChildVisual(inkCanvas, "The canvas should host its ink visual in the second window.");
                    inkCanvas.InkPresenter.StrokeContainer.AddStroke(CreateStroke(10, 10, 100, 10));
                    Verify.AreEqual(1, inkCanvas.InkPresenter.StrokeContainer.GetStrokes().Count, "The presenter should accept a stroke in the second window.");

                    // Resizing the window changes the XamlRoot size, which the canvas must follow.
                    window.AppWindow.Resize(new SizeInt32 { Width = 640, Height = 480 });
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var rootSize = inkCanvas.XamlRoot.Size;
                    Log.Comment("Second window XamlRoot size " + rootSize.Width.ToString(CultureInfo.InvariantCulture) + "x" + rootSize.Height.ToString(CultureInfo.InvariantCulture));
                    VerifyNear(rootSize.Width, inkCanvas.ActualWidth, 1.0, "The canvas fills the resized window (width).");
                    VerifyNear(rootSize.Height, inkCanvas.ActualHeight, 1.0, "The canvas fills the resized window (height).");
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should stay loaded across the window resize.");
                    VerifyHasChildVisual(inkCanvas, "The canvas should keep hosting its ink visual across the window resize.");
                    Verify.AreEqual(1, inkCanvas.InkPresenter.StrokeContainer.GetStrokes().Count, "The presenter keeps its stroke across the resize.");

                    // And back into the main window.
                    windowRoot.Children.Remove(inkCanvas);
                    Content = inkCanvas;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the canvas to load in the main window again.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should be loaded in the main window again.");
                    Verify.AreSame(mainRoot, inkCanvas.XamlRoot, "The canvas should belong to the main window's XamlRoot again.");
                    VerifyHasChildVisual(inkCanvas, "The canvas should host its ink visual in the main window again.");
                    Verify.IsGreaterThan((double)(FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle().Width), 0.0, "The canvas should report bounds in the main window again.");
                    Verify.AreEqual(1, inkCanvas.InkPresenter.StrokeContainer.GetStrokes().Count, "The presenter keeps its stroke when it returns to the main window.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (inkCanvas != null)
                    {
                        inkCanvas.Loaded -= onCanvasLoaded;
                    }
                    if (windowRoot != null)
                    {
                        windowRoot.Loaded -= onWindowRootLoaded;
                    }
                    Content = null;
                    window?.Close();
                    MUXControlsTestApp.App.CurrentWindow.Activate();
                });
                IdleSynchronizer.Wait();

                // The handlers that signal the events are unsubscribed and the UI thread is idle.
                windowLoaded.Dispose();
                canvasLoaded.Dispose();
            }
        }

        [TestMethod]
        public void InkCanvasAutomationBoundsFollowClipTransformAndEmptySize()
        {
            RunOnUIThread.Execute(() =>
            {
                var plain = new InkCanvas { Width = 400, Height = 300 };
                Content = plain;
                Content.UpdateLayout();
                var full = FrameworkElementAutomationPeer.CreatePeerForElement(plain).GetBoundingRectangle();
                Verify.IsGreaterThan((double)full.Width, 0.0, "The unclipped canvas should report bounds.");
                double scale = full.Width / 400.0;

                // The clip geometry's own transform applies before the intersection: a translation moves the visible part.
                var translated = new InkCanvas
                {
                    Width = 400,
                    Height = 300,
                    Clip = new RectangleGeometry
                    {
                        Rect = new Rect(0, 0, 100, 80),
                        Transform = new TranslateTransform { X = 150, Y = 120 },
                    },
                };
                Content = translated;
                Content.UpdateLayout();
                var translatedPeer = FrameworkElementAutomationPeer.CreatePeerForElement(translated);
                var translatedBounds = translatedPeer.GetBoundingRectangle();
                VerifyNear(full.X + (150 * scale), translatedBounds.X, 1.5, "Translated clip x.");
                VerifyNear(full.Y + (120 * scale), translatedBounds.Y, 1.5, "Translated clip y.");
                VerifyNear(100 * scale, translatedBounds.Width, 1.5, "Translated clip width.");
                VerifyNear(80 * scale, translatedBounds.Height, 1.5, "Translated clip height.");
                Verify.IsFalse(translatedPeer.IsOffscreen(), "A canvas with a visible clipped part is on screen.");

                // A clip transform that moves the clip off the canvas leaves nothing visible.
                var movedAway = new InkCanvas
                {
                    Width = 400,
                    Height = 300,
                    Clip = new RectangleGeometry
                    {
                        Rect = new Rect(0, 0, 100, 80),
                        Transform = new TranslateTransform { X = 600, Y = 0 },
                    },
                };
                Content = movedAway;
                Content.UpdateLayout();
                var movedAwayPeer = FrameworkElementAutomationPeer.CreatePeerForElement(movedAway);
                var movedAwayBounds = movedAwayPeer.GetBoundingRectangle();
                Verify.AreEqual(0.0, movedAwayBounds.Width, "No width when the clip is off the canvas.");
                Verify.AreEqual(0.0, movedAwayBounds.Height, "No height when the clip is off the canvas.");
                Verify.IsTrue(movedAwayPeer.IsOffscreen(), "A canvas whose clip is off it is offscreen.");

                // A canvas without width or without height has nothing to show.
                foreach (var size in new[] { new Size(0, 300), new Size(400, 0) })
                {
                    string sizeText = size.Width.ToString(CultureInfo.InvariantCulture) + "x" + size.Height.ToString(CultureInfo.InvariantCulture);
                    var empty = new InkCanvas { Width = size.Width, Height = size.Height };
                    Content = empty;
                    Content.UpdateLayout();
                    var emptyPeer = FrameworkElementAutomationPeer.CreatePeerForElement(empty);
                    Verify.IsNotNull(emptyPeer, "InkCanvas should create an automation peer.");
                    var emptyBounds = emptyPeer.GetBoundingRectangle();
                    Verify.AreEqual(0.0, emptyBounds.Width, "No width for a " + sizeText + " canvas.");
                    Verify.AreEqual(0.0, emptyBounds.Height, "No height for a " + sizeText + " canvas.");
                    Verify.IsTrue(emptyPeer.IsOffscreen(), "A " + sizeText + " canvas is offscreen.");
                }

                Content = null;
            });
        }

        [TestMethod]
        public void InkCanvasAutomationBoundsFollowAncestorsAndPopupPlacement()
        {
            RunOnUIThread.Execute(() =>
            {
                // A canvas that stays Visible under an ancestor that gets collapsed has no bounds either.
                var canvas = new InkCanvas { Width = 400, Height = 300 };
                var host = new Grid();
                host.Children.Add(canvas);
                Content = host;
                Content.UpdateLayout();

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(canvas);
                Verify.IsNotNull(peer, "InkCanvas should create an automation peer.");
                var visible = peer.GetBoundingRectangle();
                Verify.IsGreaterThan((double)visible.Width, 0.0, "The canvas reports bounds while its ancestor is visible.");
                Verify.IsFalse(peer.IsOffscreen(), "The canvas is on screen while its ancestor is visible.");

                host.Visibility = Visibility.Collapsed;
                Content.UpdateLayout();
                Verify.AreEqual(Visibility.Visible, canvas.Visibility, "The canvas itself is still Visible.");
                var collapsed = peer.GetBoundingRectangle();
                Verify.AreEqual(0.0, collapsed.Width, "No width under a collapsed ancestor.");
                Verify.AreEqual(0.0, collapsed.Height, "No height under a collapsed ancestor.");
                Verify.IsTrue(peer.IsOffscreen(), "A canvas under a collapsed ancestor is offscreen.");

                host.Visibility = Visibility.Visible;
                Content.UpdateLayout();
                VerifyNear(visible.Width, peer.GetBoundingRectangle().Width, 0.5, "The bounds come back with the ancestor.");
                Verify.IsFalse(peer.IsOffscreen(), "The canvas is on screen again with its ancestor.");
                Content = null;

                // In an open popup there is no clipping ancestor, so only the root bounds decide whether it is visible.
                var popupCanvas = new InkCanvas { Width = 400, Height = 300 };
                var popup = new Popup { Child = popupCanvas };
                Content = popup;
                Content.UpdateLayout();
                try
                {
                    popup.IsOpen = true;
                    Content.UpdateLayout();
                    var popupPeer = FrameworkElementAutomationPeer.CreatePeerForElement(popupCanvas);
                    Verify.IsNotNull(popupPeer, "A canvas in an open popup should create an automation peer.");
                    Verify.IsGreaterThan((double)(popupPeer.GetBoundingRectangle().Width), 0.0, "A popup canvas inside the root reports bounds.");
                    Verify.IsFalse(popupPeer.IsOffscreen(), "A popup canvas inside the root is on screen.");

                    popup.HorizontalOffset = 20000;
                    popup.VerticalOffset = 20000;
                    Content.UpdateLayout();
                    var outside = popupPeer.GetBoundingRectangle();
                    Verify.AreEqual(0.0, outside.Width, "No width outside the root.");
                    Verify.AreEqual(0.0, outside.Height, "No height outside the root.");
                    Verify.IsTrue(popupPeer.IsOffscreen(), "A popup canvas outside the root is offscreen.");
                }
                finally
                {
                    popup.IsOpen = false;
                    Content = null;
                }
            });
        }

        // A ScrollPresenter clips its content to the viewport without setting UIElement.Clip, so the peer has to apply the
        // viewport itself (unlike a ScrollViewer, whose ScrollContentPresenter ancestor is clipped elsewhere too). The
        // reference rectangle is the peer rectangle of a canvas that exactly fills an identical presenter, so no clipping
        // is needed there and the comparison is independent of the display scale and window position.
        [TestMethod]
        public void InkCanvasAutomationBoundsClipToScrollPresenterViewport()
        {
            const double viewportWidth = 200;
            const double viewportHeight = 150;
            ScrollPresenter scrollPresenter = null;
            InkCanvas bigCanvas = null;
            var viewChanged = new ManualResetEvent(false);
            ScrollPresenterObjectHandler onViewChanged = (sender, args) =>
            {
                if (sender.HorizontalOffset == 300 && sender.VerticalOffset == 200)
                {
                    viewChanged.Set();
                }
            };

            try
            {
                Rect reference = default(Rect);
                RunOnUIThread.Execute(() =>
                {
                    var fitting = new InkCanvas { Width = viewportWidth, Height = viewportHeight };
                    var referencePresenter = new ScrollPresenter { Width = viewportWidth, Height = viewportHeight, Content = fitting };
                    Content = referencePresenter;
                    Content.UpdateLayout();
                    reference = FrameworkElementAutomationPeer.CreatePeerForElement(fitting).GetBoundingRectangle();
                    Log.Comment("Reference viewport bounds " + reference.X.ToString(CultureInfo.InvariantCulture) + "," + reference.Y.ToString(CultureInfo.InvariantCulture) + " " + reference.Width.ToString(CultureInfo.InvariantCulture) + "x" + reference.Height.ToString(CultureInfo.InvariantCulture));
                    Verify.IsGreaterThan((double)reference.Width, 0.0, "The canvas that fills its scroll presenter should report bounds.");
                    Content = null;

                    // A canvas far larger than the viewport.
                    bigCanvas = new InkCanvas { Width = 800, Height = 600 };
                    scrollPresenter = new ScrollPresenter { Width = viewportWidth, Height = viewportHeight, Content = bigCanvas };
                    scrollPresenter.ViewChanged += onViewChanged;
                    Content = scrollPresenter;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0.0, scrollPresenter.HorizontalOffset, "The presenter starts unscrolled.");
                    Verify.IsGreaterThan(bigCanvas.ActualWidth, viewportWidth, "The canvas should be wider than the viewport.");
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(bigCanvas);
                    Verify.IsNotNull(peer, "InkCanvas should create an automation peer.");
                    var bounds = peer.GetBoundingRectangle();
                    VerifyNear(reference.X, bounds.X, 1.5, "The clipped canvas starts at the viewport's x.");
                    VerifyNear(reference.Y, bounds.Y, 1.5, "The clipped canvas starts at the viewport's y.");
                    VerifyNear(reference.Width, bounds.Width, 1.5, "The reported width is the viewport width, not the canvas width.");
                    VerifyNear(reference.Height, bounds.Height, 1.5, "The reported height is the viewport height, not the canvas height.");
                    Verify.IsFalse(peer.IsOffscreen(), "A canvas that fills the viewport is on screen.");

                    // Scroll so that the canvas's top-left part is outside the viewport.
                    scrollPresenter.ScrollTo(300, 200, new ScrollingScrollOptions(ScrollingAnimationMode.Disabled, ScrollingSnapPointsMode.Ignore));
                });
                Verify.IsTrue(viewChanged.WaitOne(DefaultWaitTimeInMS), "Waiting for the scroll presenter to reach offset 300,200.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(300.0, scrollPresenter.HorizontalOffset, "The presenter should be scrolled horizontally.");
                    Verify.AreEqual(200.0, scrollPresenter.VerticalOffset, "The presenter should be scrolled vertically.");
                    var peer = FrameworkElementAutomationPeer.CreatePeerForElement(bigCanvas);
                    var bounds = peer.GetBoundingRectangle();
                    VerifyNear(reference.X, bounds.X, 1.5, "The scrolled canvas is still clipped to the viewport's x.");
                    VerifyNear(reference.Y, bounds.Y, 1.5, "The scrolled canvas is still clipped to the viewport's y.");
                    VerifyNear(reference.Width, bounds.Width, 1.5, "The scrolled canvas is still clipped to the viewport width.");
                    VerifyNear(reference.Height, bounds.Height, 1.5, "The scrolled canvas is still clipped to the viewport height.");
                    Verify.IsFalse(peer.IsOffscreen(), "A canvas that fills the viewport is on screen after scrolling.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (scrollPresenter != null)
                    {
                        scrollPresenter.ViewChanged -= onViewChanged;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
                viewChanged.Dispose();
            }
        }

        // XAML raises Loaded for every element that entered the tree in one batch and keeps raising it for elements that
        // a Loaded handler adds while it does so, but it raises Unloaded later, asynchronously. An app that moves an
        // already loaded canvas from another element's Loaded handler therefore sees the canvas loaded in its new place
        // before the Unloaded for its old place arrives. The canvas must stay attached through that late Unloaded.
        [TestMethod]
        public void InkCanvasMovedByAnotherElementsLoadedHandlerStaysAttached()
        {
            InkCanvas inkCanvas = null;
            Grid first = null;
            Grid second = null;
            StackPanel root = null;
            Border trigger = null;
            Exception moveError = null;
            var events = new List<string>();
            var canvasLoaded = new AutoResetEvent(false);
            var canvasUnloaded = new ManualResetEvent(false);
            var triggerLoaded = new ManualResetEvent(false);
            RoutedEventHandler onCanvasLoaded = (s, e) => { events.Add("Loaded"); canvasLoaded.Set(); };
            RoutedEventHandler onCanvasUnloaded = (s, e) => { events.Add("Unloaded"); canvasUnloaded.Set(); };
            RoutedEventHandler onTriggerLoaded = (s, e) =>
            {
                try
                {
                    events.Add("TriggerLoaded");
                    first.Children.Remove(inkCanvas);
                    second.Children.Add(inkCanvas);
                }
                catch (Exception ex)
                {
                    moveError = ex;
                }
                finally
                {
                    triggerLoaded.Set();
                }
            };

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    inkCanvas = new InkCanvas { Width = 200, Height = 100, HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
                    inkCanvas.Loaded += onCanvasLoaded;
                    inkCanvas.Unloaded += onCanvasUnloaded;
                    first = new Grid { Width = 300, Height = 150 };
                    second = new Grid { Width = 300, Height = 150 };
                    first.Children.Add(inkCanvas);
                    root = new StackPanel();
                    root.Children.Add(first);
                    root.Children.Add(second);
                    Content = root;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the canvas to load in its first parent.");
                IdleSynchronizer.Wait();

                Rect firstBounds = default(Rect);
                double scale = 0;
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should be loaded in its first parent.");
                    VerifyHasChildVisual(inkCanvas, "The loaded canvas should host its ink visual in its first parent.");
                    firstBounds = FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle();
                    Verify.IsGreaterThan((double)firstBounds.Width, 0.0, "The loaded canvas should report bounds.");
                    scale = firstBounds.Width / 200.0;
                    inkCanvas.InkPresenter.StrokeContainer.AddStroke(CreateStroke(10, 10, 150, 10));
                    events.Clear();
                    canvasUnloaded.Reset();

                    // The trigger's Loaded handler moves the canvas while XAML raises Loaded events.
                    trigger = new Border { Width = 10, Height = 10 };
                    trigger.Loaded += onTriggerLoaded;
                    root.Children.Add(trigger);
                });
                Verify.IsTrue(triggerLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the trigger element to load.");
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the moved canvas to load in its second parent.");
                Verify.IsTrue(canvasUnloaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the late Unloaded from the canvas's first parent.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Log.Comment("Events after the move: " + string.Join(",", events));
                    Verify.IsNull(moveError, "Moving the canvas from a Loaded handler should not throw: " + moveError);
                    Verify.IsTrue(events.Contains("Unloaded"), "The late Unloaded from the first parent should have been delivered before the attachment is checked.");
                    Verify.IsTrue(inkCanvas.IsLoaded, "The moved canvas should be loaded.");
                    Verify.AreSame(second, VisualTreeHelper.GetParent(inkCanvas), "The canvas should be a child of the second parent.");
                    VerifyHasChildVisual(inkCanvas, "The moved canvas should still host its ink visual after every Unloaded/Loaded of the move was delivered.");

                    var moved = FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle();
                    VerifyNear(firstBounds.Width, moved.Width, 1.0, "The canvas keeps its size when it moves.");
                    VerifyNear(firstBounds.Y + (150.0 * scale), moved.Y, 1.5, "The canvas should be reported one parent-height further down after the move.");

                    var container = inkCanvas.InkPresenter.StrokeContainer;
                    Verify.AreEqual(1, container.GetStrokes().Count, "The presenter keeps its stroke across the move.");
                    container.AddStroke(CreateStroke(10, 30, 150, 30));
                    Verify.AreEqual(2, container.GetStrokes().Count, "The presenter accepts strokes after the move.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (inkCanvas != null)
                    {
                        inkCanvas.Loaded -= onCanvasLoaded;
                        inkCanvas.Unloaded -= onCanvasUnloaded;
                    }
                    if (trigger != null)
                    {
                        trigger.Loaded -= onTriggerLoaded;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();

                // The handlers that signal the events are unsubscribed and the UI thread is idle.
                canvasLoaded.Dispose();
                canvasUnloaded.Dispose();
                triggerLoaded.Dispose();
            }
        }

        // Same late-Unloaded ordering as above, but the Loaded handler moves the canvas into another window on the same
        // thread, so the canvas has to leave the first window's composition target for the second window's.
        [TestMethod]
        public void InkCanvasMovedToAnotherWindowByALoadedHandlerFollowsItsNewHost()
        {
            InkCanvas inkCanvas = null;
            Window window = null;
            Grid windowRoot = null;
            StackPanel mainRoot = null;
            Border trigger = null;
            Exception moveError = null;
            var windowLoaded = new ManualResetEvent(false);
            var canvasLoaded = new AutoResetEvent(false);
            var canvasUnloaded = new ManualResetEvent(false);
            var triggerLoaded = new ManualResetEvent(false);
            RoutedEventHandler onWindowRootLoaded = (s, e) => windowLoaded.Set();
            RoutedEventHandler onCanvasLoaded = (s, e) => canvasLoaded.Set();
            RoutedEventHandler onCanvasUnloaded = (s, e) => canvasUnloaded.Set();
            RoutedEventHandler onTriggerLoaded = (s, e) =>
            {
                try
                {
                    mainRoot.Children.Remove(inkCanvas);
                    windowRoot.Children.Add(inkCanvas);
                }
                catch (Exception ex)
                {
                    moveError = ex;
                }
                finally
                {
                    triggerLoaded.Set();
                }
            };

            try
            {
                XamlRoot mainXamlRoot = null;
                RunOnUIThread.Execute(() =>
                {
                    inkCanvas = new InkCanvas { Width = 200, Height = 100 };
                    inkCanvas.Loaded += onCanvasLoaded;
                    inkCanvas.Unloaded += onCanvasUnloaded;
                    mainRoot = new StackPanel();
                    mainRoot.Children.Add(inkCanvas);
                    Content = mainRoot;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the canvas to load in the main window.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    mainXamlRoot = inkCanvas.XamlRoot;
                    VerifyHasChildVisual(inkCanvas, "The canvas should host its ink visual in the main window.");
                    inkCanvas.InkPresenter.StrokeContainer.AddStroke(CreateStroke(10, 10, 150, 10));

                    windowRoot = new Grid();
                    windowRoot.Loaded += onWindowRootLoaded;
                    window = new Window { Content = windowRoot };
                    window.Activate();
                });
                Verify.IsTrue(windowLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the second window's content to load.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreNotSame(mainXamlRoot, windowRoot.XamlRoot, "The second window has its own XamlRoot.");
                    canvasUnloaded.Reset();
                    trigger = new Border { Width = 10, Height = 10 };
                    trigger.Loaded += onTriggerLoaded;
                    mainRoot.Children.Add(trigger);
                });
                Verify.IsTrue(triggerLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the trigger element to load.");
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the canvas to load in the second window.");
                Verify.IsTrue(canvasUnloaded.WaitOne(DefaultWaitTimeInMS), "Waiting for the late Unloaded from the main window.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsNull(moveError, "Moving the canvas from a Loaded handler should not throw: " + moveError);
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should be loaded in the second window after the late Unloaded.");
                    Verify.AreSame(windowRoot.XamlRoot, inkCanvas.XamlRoot, "The canvas should belong to the second window's XamlRoot.");
                    VerifyHasChildVisual(inkCanvas, "The canvas should host its ink visual in the second window.");
                    Verify.IsGreaterThan((double)(FrameworkElementAutomationPeer.CreatePeerForElement(inkCanvas).GetBoundingRectangle().Width), 0.0, "The canvas should report bounds in the second window.");
                    var container = inkCanvas.InkPresenter.StrokeContainer;
                    Verify.AreEqual(1, container.GetStrokes().Count, "The presenter keeps its stroke across the move.");
                    container.AddStroke(CreateStroke(10, 30, 150, 30));
                    Verify.AreEqual(2, container.GetStrokes().Count, "The presenter accepts strokes in the second window.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (inkCanvas != null)
                    {
                        inkCanvas.Loaded -= onCanvasLoaded;
                        inkCanvas.Unloaded -= onCanvasUnloaded;
                    }
                    if (trigger != null)
                    {
                        trigger.Loaded -= onTriggerLoaded;
                    }
                    if (windowRoot != null)
                    {
                        windowRoot.Loaded -= onWindowRootLoaded;
                        windowRoot.Children.Clear();
                    }
                    Content = null;
                    window?.Close();
                    MUXControlsTestApp.App.CurrentWindow.Activate();
                });
                IdleSynchronizer.Wait();

                // The handlers that signal the events are unsubscribed and the UI thread is idle.
                windowLoaded.Dispose();
                canvasLoaded.Dispose();
                canvasUnloaded.Dispose();
                triggerLoaded.Dispose();
            }
        }

        // The ink thread is shared by the canvases of a UI thread and runs their work in order, so a canvas's attach work
        // can still be queued behind a long ink operation when the app releases the canvas. Here a load from a stream that
        // the test holds back keeps the ink thread busy while the canvas loads, unloads and is collected. The presenter the
        // app kept must finish the load once the stream is released, and the next canvas on the thread must work.
        [TestMethod]
        public void InkCanvasReleasedWhileItsInkThreadIsBusyLeavesPresenterAndNextCanvasWorking()
        {
            byte[] savedInk = SaveStrokeToBytes(CreateStroke(20, 20, 180, 20));
            var readStarted = new ManualResetEvent(false);
            var gate = new ManualResetEvent(false);
            var stream = new InkCanvasCoverageGatedInputStream(savedInk, readStarted, gate);
            InkCanvas inkCanvas = null;
            InkCanvas nextCanvas = null;
            InkPresenter presenter = null;
            IAsyncAction load = null;
            var loadEnded = new ManualResetEvent(false);
            AsyncStatus loadStatus = AsyncStatus.Started;
            WeakReference weakCanvas = null;
            var canvasLoaded = new AutoResetEvent(false);
            RoutedEventHandler onCanvasLoaded = (s, e) => canvasLoaded.Set();

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    inkCanvas = new InkCanvas { Width = 200, Height = 100 };
                    presenter = inkCanvas.InkPresenter;
                    load = presenter.StrokeContainer.LoadAsync(stream);
                    load.Completed = (operation, status) =>
                    {
                        loadStatus = status;
                        loadEnded.Set();
                    };
                });
                Verify.IsTrue(readStarted.WaitOne(DefaultWaitTimeInMS), "The ink thread should start reading the held-back stream.");

                RunOnUIThread.Execute(() =>
                {
                    inkCanvas.Loaded += onCanvasLoaded;
                    Content = inkCanvas;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "The canvas should load while its ink thread is busy.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(inkCanvas.IsLoaded, "The canvas should be loaded.");
                    VerifyHasChildVisual(inkCanvas, "The canvas should host its ink visual while its ink thread is busy.");
                    Verify.AreEqual(AsyncStatus.Started, load.Status, "The load should still wait for the held-back stream.");
                    inkCanvas.Loaded -= onCanvasLoaded;
                    Content = null;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(inkCanvas.IsLoaded, "The removed canvas should not be loaded.");
                    Verify.IsNull(ElementCompositionPreview.GetElementChildVisual(inkCanvas), "The removed canvas should no longer host its ink visual.");
                    weakCanvas = new WeakReference(inkCanvas);
                    inkCanvas = null;
                });
                for (int i = 0; i < 2; i++)
                {
                    RunOnUIThread.Execute(() =>
                    {
                        GC.Collect();
                        GC.WaitForPendingFinalizers();
                        GC.Collect();
                    });
                    IdleSynchronizer.Wait();
                }
                Log.Comment("Canvas wrapper collected before the stream was released: " + (!weakCanvas.IsAlive).ToString(CultureInfo.InvariantCulture));

                gate.Set();
                Verify.IsTrue(loadEnded.WaitOne(DefaultWaitTimeInMS), "The load should end once the stream is released.");
                Verify.AreEqual(AsyncStatus.Completed, loadStatus, "The load should succeed although its canvas is gone.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(1, presenter.StrokeContainer.GetStrokes().Count, "The presenter the app kept should hold the loaded stroke.");

                    nextCanvas = new InkCanvas { Width = 200, Height = 100 };
                    nextCanvas.Loaded += onCanvasLoaded;
                    Content = nextCanvas;
                    Content.UpdateLayout();
                });
                Verify.IsTrue(canvasLoaded.WaitOne(DefaultWaitTimeInMS), "A new canvas should load after the previous one was released.");
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(nextCanvas.IsLoaded, "The new canvas should be loaded.");
                    VerifyHasChildVisual(nextCanvas, "The new canvas should host its ink visual.");
                    var container = nextCanvas.InkPresenter.StrokeContainer;
                    container.AddStroke(CreateStroke(10, 10, 150, 10));
                    Verify.AreEqual(1, container.GetStrokes().Count, "The new canvas's presenter should accept a stroke.");
                    Verify.AreEqual(1, presenter.StrokeContainer.GetStrokes().Count, "The kept presenter is independent of the new canvas.");
                });
            }
            finally
            {
                // Never leave the shared ink thread blocked in the load.
                gate.Set();
                RunOnUIThread.Execute(() =>
                {
                    if (inkCanvas != null)
                    {
                        inkCanvas.Loaded -= onCanvasLoaded;
                    }
                    if (nextCanvas != null)
                    {
                        nextCanvas.Loaded -= onCanvasLoaded;
                    }
                    Content = null;
                });
                IdleSynchronizer.Wait();
                bool released = load == null || loadEnded.WaitOne(DefaultWaitTimeInMS);

                // The handler that signals canvasLoaded is unsubscribed and the UI thread is idle. The load's events are
                // only released once the load has ended, so no read or completion can still use them.
                canvasLoaded.Dispose();
                if (released)
                {
                    readStarted.Dispose();
                    gate.Dispose();
                    loadEnded.Dispose();
                }
                GC.KeepAlive(presenter);
            }
        }

        private static byte[] SaveStrokeToBytes(WinInk.InkStroke stroke)
        {
            var container = new WinInk.InkStrokeContainer();
            container.AddStroke(stroke);
            using (var memory = new InMemoryRandomAccessStream())
            {
                Verify.IsTrue(container.SaveAsync(memory).AsTask().Wait(DefaultWaitTimeInMS), "Saving the stroke should complete.");
                var bytes = new byte[memory.Size];
                using (var input = memory.GetInputStreamAt(0))
                using (var reader = new DataReader(input))
                {
                    Verify.IsTrue(reader.LoadAsync((uint)bytes.Length).AsTask().Wait(DefaultWaitTimeInMS), "Reading the saved stroke should complete.");
                    reader.ReadBytes(bytes);
                }
                Verify.IsGreaterThan(bytes.Length, 0, "The saved stroke should produce data.");
                return bytes;
            }
        }

        private static void VerifyHasChildVisual(UIElement element, string message)
        {
            Verify.IsNotNull(ElementCompositionPreview.GetElementChildVisual(element), message);
        }

        private static void VerifyNear(double expected, double actual, double tolerance, string message)
        {
            Verify.IsLessThanOrEqual(Math.Abs(expected - actual), tolerance, message + " Expected " + expected.ToString(CultureInfo.InvariantCulture) + " but was " + actual.ToString(CultureInfo.InvariantCulture) + ".");
        }

        private static WinInk.InkStroke CreateStroke(double x1, double y1, double x2, double y2)
        {
            var builder = new WinInk.InkStrokeBuilder();
            builder.SetDefaultDrawingAttributes(new WinInk.InkDrawingAttributes { Size = new Size(4, 4), FitToCurve = false, IgnorePressure = true });

            var points = new List<Point>();
            for (int i = 0; i <= 10; i++)
            {
                points.Add(new Point((float)(x1 + ((x2 - x1) * i / 10)), (float)(y1 + ((y2 - y1) * i / 10))));
            }
            return builder.CreateStroke(points);
        }
    }

    // An input stream whose reads wait until the test sets the gate, so that an ink-thread load from it stays in
    // progress for as long as the test needs. The test owns (and disposes) the two events.
    internal sealed partial class InkCanvasCoverageGatedInputStream : IInputStream
    {
        private const int GateTimeoutInMS = 60000;
        private readonly byte[] _data;
        private readonly ManualResetEvent _readStarted;
        private readonly ManualResetEvent _gate;
        private readonly object _lock = new object();
        private int _position;

        public InkCanvasCoverageGatedInputStream(byte[] data, ManualResetEvent readStarted, ManualResetEvent gate)
        {
            _data = data;
            _readStarted = readStarted;
            _gate = gate;
        }

        // Blocks the reading thread (the ink thread) itself and then returns an already completed read, so that the reader
        // never has to wait for a completion delivered on another thread.
        public IAsyncOperationWithProgress<IBuffer, uint> ReadAsync(IBuffer buffer, uint count, InputStreamOptions options)
        {
            _readStarted.Set();
            if (!_gate.WaitOne(GateTimeoutInMS))
            {
                throw new TimeoutException("The test never released the stream.");
            }

            byte[] chunk;
            lock (_lock)
            {
                int length = Math.Min((int)count, _data.Length - _position);
                chunk = new byte[length];
                Array.Copy(_data, _position, chunk, 0, length);
                _position += length;
            }
            IBuffer result = CryptographicBuffer.CreateFromByteArray(chunk);
            return AsyncInfo.Run<IBuffer, uint>((token, progress) => Task.FromResult(result));
        }

        // The reader may close the stream when it is done; the data stays readable for the test's lifetime.
        public void Dispose()
        {
        }
    }
}
